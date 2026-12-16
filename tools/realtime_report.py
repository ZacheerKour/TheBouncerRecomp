#!/usr/bin/env python3
"""Summarise a real-time ps2run windowed session from its frame log and stats.

Inputs are produced by ps2run with:
  PS2_FRAME_LOG=<frames.csv>
  PS2_WAIT_STATS=1
  PS2_PRESENT_LOG=1
The stats lines are normally in the log copy under games/bouncer/logs/.

Example:
  python tools/realtime_report.py --frames work/g1_1x_frames.csv \
    --log ps2-native-recomp/games/bouncer/logs/ps2run_....log
"""
import argparse
import json
import math
import re
import sys
from pathlib import Path

PERIOD_MS = 1000.0 / (60000.0 / 1001.0)  # NTSC PS2 field: 59.94 Hz


def percentile(values, p):
    if not values:
        return None
    xs = sorted(values)
    k = (len(xs) - 1) * p
    lo, hi = math.floor(k), math.ceil(k)
    if lo == hi:
        return xs[int(k)]
    return xs[lo] * (hi - k) + xs[hi] * (k - lo)


def read_frames(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        header = f.readline().strip().replace(",", " ").split()
        if "frame" not in header or "wall_ms" not in header:
            raise SystemExit(f"{path}: not a PS2_FRAME_LOG CSV (header: {header[:4]})")
        for line in f:
            parts = line.strip().split()
            if len(parts) < 8:
                continue
            try:
                rows.append({
                    "frame": int(parts[0]), "wall_ms": float(parts[1]), "cpu_ms": float(parts[2]),
                    "wait_window_ms": float(parts[3]), "wait_sound_ms": float(parts[4]),
                    "shapes": int(parts[5]), "interpreted": int(parts[6]), "audio_ms": float(parts[7]),
                })
            except ValueError:
                continue
    return rows


WAIT_RE = re.compile(
    r"\[wait-stats\] f(?P<frame>\d+) (?P<fps>[\d.]+) frames/s, "
    r"game pictures (?P<pictures>\d+) of (?P<refreshes>\d+) refreshes(?: \(copied\))?"
    r".*?window thread busy (?P<busy>-?[\d.]+) %"
)
PRESENT_RE = re.compile(
    r"\[present\] (?P<count>\d+) pictures in (?P<seconds>[\d.]+) s "
    r"\((?P<skipped>\d+) not presented, nothing had changed\)"
)


def read_log(path):
    waits, presents = [], []
    with open(path, encoding="utf-8", errors="replace") as f:
        last_frame = None
        for line in f:
            m = WAIT_RE.search(line)
            if m:
                last_frame = int(m.group("frame"))
                waits.append({
                    "frame": last_frame, "fps": float(m.group("fps")),
                    "pictures": int(m.group("pictures")), "refreshes": int(m.group("refreshes")),
                    "busy": float(m.group("busy")),
                })
                continue
            m = PRESENT_RE.search(line)
            if m:
                presents.append({
                    "frame": last_frame if last_frame is not None else 0,
                    "count": int(m.group("count")), "seconds": float(m.group("seconds")),
                    "skipped": int(m.group("skipped")),
                })
    return waits, presents


def summarize(rows, waits, presents, start, end, label):
    seg = [r for r in rows if start <= r["frame"] <= end]
    out = {"name": label, "start": start, "end": end, "frames": len(seg)}
    if seg:
        wall = [r["wall_ms"] for r in seg]
        total_s = sum(wall) / 1000.0
        out.update({
            "wall_s": round(total_s, 3),
            "fps": round(len(seg) / total_s, 3) if total_s else None,
            "speed_vs_59_94": round((len(seg) / total_s) / (60000.0 / 1001.0), 4) if total_s else None,
            "p50_ms": round(percentile(wall, 0.50), 3),
            "p95_ms": round(percentile(wall, 0.95), 3),
            "p99_ms": round(percentile(wall, 0.99), 3),
            "worst_ms": round(max(wall), 3),
            "late_gt_25ms": sum(1 for x in wall if x > 25.0),
            "missed_gt_33ms": sum(1 for x in wall if x > 33.37),
            "mean_cpu_ms": round(sum(r["cpu_ms"] for r in seg) / len(seg), 3),
            "p99_cpu_ms": round(percentile([r["cpu_ms"] for r in seg], 0.99), 3),
            "mean_wait_window_ms": round(sum(r["wait_window_ms"] for r in seg) / len(seg), 3),
            "mean_wait_sound_ms": round(sum(r["wait_sound_ms"] for r in seg) / len(seg), 3),
            "shapes": sum(r["shapes"] for r in seg),
            "interpreted": sum(r["interpreted"] for r in seg),
        })
    ws = [w for w in waits if start <= w["frame"] <= end]
    if ws:
        flips = sum(w["pictures"] for w in ws)
        refreshes = sum(w["refreshes"] for w in ws)
        out["game_pictures"] = flips
        out["game_refreshes"] = refreshes
        out["game_pictures_per_s"] = round(flips / len(ws), 2)
        out["game_pictures_ratio"] = round(flips / refreshes, 4) if refreshes else None
        out["seconds"] = len(ws)
        out["wait_stats_fps_mean"] = round(sum(w["fps"] for w in ws) / len(ws), 2)
        out["window_busy_mean_pct"] = round(sum(w["busy"] for w in ws) / len(ws), 1)
        out["window_busy_max_pct"] = round(max(w["busy"] for w in ws), 1)
    ps = [p for p in presents if start <= p["frame"] <= end]
    if ps:
        # Each [present] line counts refreshes handled ("N pictures in S s") and
        # how many of those were skipped because the content had not changed.
        seen = sum(p["count"] for p in ps)
        skipped = sum(p["skipped"] for p in ps)
        out["present_attempts"] = seen
        out["pictures_repeated_not_presented"] = skipped
        out["pictures_presented"] = seen - skipped
        out["present_seconds"] = round(sum(p["seconds"] for p in ps), 3)
        out["presented_per_s"] = round(out["pictures_presented"] / out["present_seconds"], 2) if out["present_seconds"] else None
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--frames", required=True)
    ap.add_argument("--log", required=True)
    ap.add_argument("--segment", action="append", default=[], metavar="NAME:START:END",
                    help="repeatable; default: whole run")
    ap.add_argument("--out", default="")
    a = ap.parse_args()
    rows = read_frames(a.frames)
    waits, presents = read_log(a.log)
    if not rows:
        raise SystemExit("no frame rows parsed")
    segments = []
    for spec in a.segment:
        name, start, end = spec.rsplit(":", 2)
        segments.append((name, int(start), int(end)))
    if not segments:
        segments = [("all", rows[0]["frame"], rows[-1]["frame"])]
    report = {
        "frames_csv": str(Path(a.frames)),
        "log": str(Path(a.log)),
        "period_ms": round(PERIOD_MS, 4),
        "frame_rows": len(rows), "wait_stat_lines": len(waits), "present_lines": len(presents),
        "segments": [summarize(rows, waits, presents, s, e, n) for n, s, e in segments],
    }
    text = json.dumps(report, indent=2)
    if a.out:
        Path(a.out).write_text(text + "\n", encoding="utf-8")
    print(f"{'segment':18} {'frames':>6} {'fps':>7} {'p50':>7} {'p95':>7} {'p99':>7} {'worst':>8} {'late':>5} {'miss':>5} {'pics/s':>7} {'ratio':>6}")
    for s in report["segments"]:
        print(f"{s['name']:18} {s['frames']:6d} {s.get('fps', 0) or 0:7.2f} {s.get('p50_ms', 0) or 0:7.2f} "
              f"{s.get('p95_ms', 0) or 0:7.2f} {s.get('p99_ms', 0) or 0:7.2f} {s.get('worst_ms', 0) or 0:8.2f} "
              f"{s.get('late_gt_25ms', 0):5d} {s.get('missed_gt_33ms', 0):5d} "
              f"{s.get('game_pictures_per_s', 0) or 0:7.2f} {s.get('game_pictures_ratio', 0) or 0:6.2f}")
    if a.out:
        print(f"wrote {a.out}")


if __name__ == "__main__":
    sys.exit(main())
