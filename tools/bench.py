#!/usr/bin/env python3
"""Benchmark The Bouncer — Recompiled from boot through Story Mode into gameplay.

  python tools/bench.py --frames 30000 --scales 1

Drives the title -> main menu -> OPTIONS-independent Story Mode -> New Game
path with scripted pad presses (the same timings used by the bring-up tests),
measures wall time and parses the runner's [pace] line. This is an
end-to-end throughput benchmark; it is not a per-frame frame-time profiler.

Note: loading the `work/gameplay.state` save state was tested and did NOT
resume gameplay (it returned to the title screen), so state-load benchmarking
was removed. Do not use save states to measure gameplay performance.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLKIT = ROOT / "ps2-native-recomp"
RUNNER = TOOLKIT / "build" / "native-bouncer" / "ps2run.exe"

# Frame timings that take the USA disc from boot to the first Story Mode brawl.
PRESS_STORY = ["3200:start:20", "3900:cross:15", "4400:cross:15"] + [
    f"{f}:cross:10" for f in range(5200, 27000, 600)
]


def parse_pace(text: str):
    m = re.search(r"\[pace\] (\d+) new pictures in (\d+) refreshes \(one every ([\d.]+)\); gaps of 1 refresh (\d+), 2 (\d+), 3 (\d+), 4 or more (\d+); held (\d+) times", text)
    if not m:
        return None
    return {"pictures": int(m.group(1)), "refreshes": int(m.group(2)), "every": float(m.group(3)),
            "gap1": int(m.group(4)), "gap2": int(m.group(5)), "gap3": int(m.group(6)),
            "gap4plus": int(m.group(7)), "held": int(m.group(8))}


def run_one(frames: int, scale: int, window: bool, extra_env: dict, timeout_s: int):
    env = os.environ.copy()
    env.update(extra_env)
    env["PS2_SCALE"] = str(scale)
    args = [str(RUNNER), "games/bouncer/disc/SLUS_200.69", "--disc", "games/bouncer/disc.iso",
            "--game-dir", "games/bouncer", "--memcard", "games/bouncer/bench.ps2",
            "--frames", str(frames)]
    for p in PRESS_STORY:
        args += ["--press", p]
    if window:
        args += ["--window", "--no-record"]
    t0 = time.perf_counter()
    try:
        proc = subprocess.run(args, cwd=TOOLKIT, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              text=True, errors="replace", timeout=timeout_s)
        wall = time.perf_counter() - t0
        err = proc.stderr or ""
        pace = parse_pace(err)
        return {"scale": scale, "mode": "window" if window else "headless", "extra_env": extra_env,
                "frames": frames, "wall_s": round(wall, 3), "timeout": False,
                "emulated_60hz_wall_s": round(frames / 60.0, 3),
                "host_ratio_vs_60000": round((frames / 60.0) / wall, 4),
                "exit_code": proc.returncode, "pace": pace}
    except subprocess.TimeoutExpired as e:
        wall = time.perf_counter() - t0
        return {"scale": scale, "mode": "window" if window else "headless", "extra_env": extra_env,
                "frames": frames, "wall_s": round(wall, 3), "timeout": True, "exit_code": None, "pace": None}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--frames", type=int, default=30000, help="frames from boot (30000 reaches gameplay)")
    ap.add_argument("--scales", default="1")
    ap.add_argument("--window", action="store_true", help="also run a real-time window session (long)")
    ap.add_argument("--extra-env", action="append", default=[], metavar="KEY=VALUE")
    ap.add_argument("--timeout", type=int, default=900)
    ap.add_argument("--out", default=str(ROOT / "work" / "bench_results.json"))
    a = ap.parse_args()
    if not RUNNER.exists():
        raise SystemExit(f"runner not built: {RUNNER}")
    extra_env = {}
    for kv in a.extra_env:
        if "=" not in kv:
            raise SystemExit(f"--extra-env expects KEY=VALUE, got {kv!r}")
        k, v = kv.split("=", 1); extra_env[k] = v
    scales = [int(x) for x in a.scales.split(",") if x.strip()]
    report = {"frames": a.frames, "extra_env": extra_env, "runs": []}
    for window in ([False, True] if a.window else [False]):
        for scale in scales:
            r = run_one(a.frames, scale, window, extra_env, a.timeout)
            report["runs"].append(r)
            pace = r["pace"]
            print(f"{scale}x {r['mode']:8} wall={r['wall_s']:7.2f}s target60={r['emulated_60hz_wall_s']:6.1f}s "
                  f"ratio={r['host_ratio_vs_60000']:.2f} " +
                  (f"pictures={pace['pictures']}/{pace['refreshes']} (every {pace['every']})" if pace else "no pace line"))
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
