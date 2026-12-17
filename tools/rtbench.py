#!/usr/bin/env python3
"""Run one real-time windowed ps2run session from boot and summarise pacing.

  python tools/rtbench.py --scale 1 --frames 34500 --label g1_1x

The window opens in front of the player: ask first, or use --hidden, which runs it on the hidden desktop of devtest.py without
sound and takes work/<label>_start.png and _end.png of the window (look at them: an old state once loaded to the title). There
no screen shows the pictures, so it proves that they are ready in time, not how the player's screen takes them.

Writes work/<label>.log (runner stderr with [wait-stats]/[present]/[waits]),
work/<label>_frames.csv (PS2_FRAME_LOG) and work/<label>_report.json.
The default scripted presses follow tools/bench.py's boot -> title -> Story
Mode -> first brawl route. Screenshots should be captured separately with the
runtime frame capture route (see docs/PLAYTEST.md); do not use desktop grabs.
"""
import argparse
import json
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLKIT = ROOT / "ps2-native-recomp"
RUNNER = TOOLKIT / "build" / "native-bouncer" / "ps2run.exe"
sys.path.insert(0, str(Path(__file__).resolve().parent))
from bench import PRESS_STORY  # noqa: E402
from realtime_report import read_frames, read_log, summarize  # noqa: E402

DEFAULT_SEGMENTS = "boot:1:3000,title:3001:3390,menu:3391:4400,cutscene:4401:27000,gameplay:27300:50000"


def card_before():
    """How busy the graphics card is before the run. Something else on it once made every scene look three times too slow (2026-12-17)."""
    time.sleep(2)  # the reading is an average: a run that just ended still counts
    try:
        out = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu,clocks.gr,pstate", "--format=csv,noheader,nounits"],
                             capture_output=True, text=True, timeout=10).stdout.splitlines()[0].split(", ")
    except (OSError, IndexError, subprocess.TimeoutExpired):
        return None  # no NVIDIA card: nothing to say
    if int(out[0]) > 20:
        print(f"WARNING: the graphics card is already {out[0]} % busy: this run measures that program too")
    return {"busy_percent": int(out[0]), "clock_mhz": int(out[1]), "pstate": out[2]}


def run_hidden(args, env, log_path, label, a):
    """The pictures are taken in the first 120 and the last 180 frames, which the default segment leaves out."""
    import hidden_desktop
    from PIL import Image
    env.update(SDL_AUDIODRIVER="dummy", SDL_XINPUT_ENABLED="0", SDL_DIRECTINPUT_ENABLED="0", SDL_JOYSTICK_HIDAPI="0", SDL_JOYSTICK_RAWINPUT="0")
    hidden_desktop.move_thread_there()

    def picture(name):
        w, h, data = hidden_desktop.picture(hidden_desktop.find_window(process.pid))
        Image.frombuffer("RGB", (w, h), data, "raw", "BGRX", 0, 1).save(ROOT / "work" / f"{label}_{name}.png")

    with open(log_path, "wb") as out:
        process = hidden_desktop.Process(args, TOOLKIT, env, out)
    while "[state] loaded" not in log_path.read_text(encoding="utf-8", errors="replace") and a.load_state:
        if process.poll() is not None:
            raise SystemExit(f"the run ended at once, see {log_path}")
        time.sleep(0.05)
    time.sleep(1)
    picture("start")
    time.sleep(max(0, (a.frames - (a.state_frame if a.load_state else 0)) / 59.94 - 3))
    if process.poll() is None:
        picture("end")
    return process.wait(a.timeout)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scale", default="1", choices=["1", "2", "3", "4", "auto"], help="fixed scale 1..4 or auto")
    ap.add_argument("--frames", type=int, default=34500, help="absolute guest frame limit")
    ap.add_argument("--label", default="")
    ap.add_argument("--segments", default=None)
    ap.add_argument("--load-state", default="", help="start from a saved state (fast gameplay-only tests)")
    ap.add_argument("--state-frame", type=int, default=28600, help="guest frame stored in --load-state")
    ap.add_argument("--extra-env", action="append", default=[], metavar="KEY=VALUE")
    ap.add_argument("--hidden", action="store_true", help="on the hidden desktop, without sound, with a picture at the start and the end")
    ap.add_argument("--timeout", type=int, default=1200)
    a = ap.parse_args()
    if not RUNNER.exists():
        raise SystemExit(f"runner not built: {RUNNER}")
    scale_tag = "auto" if a.scale == "auto" else f"{a.scale}x"
    label = a.label or (f"rt_state_{scale_tag}_{a.frames}" if a.load_state else f"rt_{scale_tag}_{a.frames}")
    log_path = ROOT / "work" / f"{label}.log"
    frames_path = ROOT / "work" / f"{label}_frames.csv"
    report_path = ROOT / "work" / f"{label}_report.json"
    env = os.environ.copy()
    for kv in a.extra_env:
        if "=" not in kv:
            raise SystemExit(f"--extra-env expects KEY=VALUE, got {kv!r}")
        k, v = kv.split("=", 1)
        env[k] = v
    env.update({
        "PS2_SCALE": str(a.scale),
        "PS2_WAIT_STATS": "1",
        "PS2_PRESENT_LOG": "1",
        "PS2_FRAME_LOG": str(frames_path),
        "PS2_WINDOW_TITLE": "The Bouncer",
        "PS2_KEYS": str(ROOT / "work" / "rtbench_keys.ini"),  # not the player's
    })
    args = [str(RUNNER), "games/bouncer/disc/SLUS_200.69", "--disc", "games/bouncer/disc.iso",
            "--game-dir", "games/bouncer", "--memcard", "games/bouncer/g1_bench.ps2",
            "--window", "--no-record", "--frames", str(a.frames)]
    if a.load_state:
        args += ["--load-state", str(Path(a.load_state).resolve())]
    else:
        for p in PRESS_STORY:
            frame = int(p.split(":", 1)[0])
            if frame <= a.frames:
                args += ["--press", p]
    segments_spec = a.segments if a.segments is not None else (
        f"gameplay:{a.state_frame + (120 if a.hidden else 1)}:{a.frames - (180 if a.hidden else 0)}" if a.load_state else DEFAULT_SEGMENTS)
    card = card_before()
    t0 = time.perf_counter()
    if a.hidden:
        code = run_hidden(args, env, log_path, label, a)
        log_text = log_path.read_text(encoding="utf-8", errors="replace")
    else:
        proc = subprocess.run(args, cwd=TOOLKIT, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              text=True, errors="replace", timeout=a.timeout)
        code, log_text = proc.returncode, proc.stderr or ""
        log_path.write_text(log_text, encoding="utf-8")
    wall = time.perf_counter() - t0
    rows = read_frames(frames_path)
    waits, presents = read_log(log_path)
    segments = []
    for spec in segments_spec.split(","):
        name, start, end = spec.rsplit(":", 2)
        segments.append(summarize(rows, waits, presents, int(start), int(end), name))
    auto_steps = [line.strip() for line in log_text.splitlines() if "[auto]" in line]
    report = {"label": label, "scale": a.scale, "frames_requested": a.frames, "auto_steps": auto_steps, "card_before": card,
              "load_state": a.load_state or None, "state_frame": a.state_frame if a.load_state else None,
              "wall_s": round(wall, 3), "exit_code": code,
              "frames_csv": str(frames_path), "log": str(log_path),
              "frame_rows": len(rows), "wait_stat_lines": len(waits), "present_lines": len(presents),
              "segments": segments}
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"exit={code} wall={wall:.1f}s frames={len(rows)} -> {report_path}")
    print(f"{'segment':12} {'frames':>6} {'fps':>7} {'p50':>7} {'p95':>7} {'p99':>7} {'worst':>8} {'late':>5} {'miss':>5} {'pics/s':>7} {'ratio':>6}")
    for s in segments:
        print(f"{s['name']:12} {s['frames']:6d} {s.get('fps', 0) or 0:7.2f} {s.get('p50_ms', 0) or 0:7.2f} "
              f"{s.get('p95_ms', 0) or 0:7.2f} {s.get('p99_ms', 0) or 0:7.2f} {s.get('worst_ms', 0) or 0:8.2f} "
              f"{s.get('late_gt_25ms', 0):5d} {s.get('missed_gt_33ms', 0):5d} "
              f"{s.get('game_pictures_per_s', 0) or 0:7.2f} {s.get('game_pictures_ratio', 0) or 0:6.2f}")


if __name__ == "__main__":
    sys.exit(main())
