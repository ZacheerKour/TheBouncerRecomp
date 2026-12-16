#!/usr/bin/env python3
"""Baseline benchmark for The Bouncer — Recompiled.

Runs the built native runner from a gameplay save state for a fixed number of
frames at each internal scale and records wall time + the runner's [pace] line.

  python tools/bench.py --state work/gameplay.state --frames 600 --scales 1,2,4

If --state is missing and --make-state is given, a fresh state is recorded at
frame 28500 by driving the scripted title -> Story Mode -> New Game path.
No game data is written into the repository by this script.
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

PRESS_STORY = ["3200:start:20", "3900:cross:15", "4400:cross:15"] + [
    f"{f}:cross:10" for f in range(5200, 28000, 600)
]


def make_state(state: Path, state_frame: int) -> None:
    if state.exists():
        return
    state.parent.mkdir(parents=True, exist_ok=True)
    if not RUNNER.exists():
        raise SystemExit(f"runner not built: {RUNNER}")
    args = [str(RUNNER), "games/bouncer/disc/SLUS_200.69", "--disc", "games/bouncer/disc.iso",
            "--game-dir", "games/bouncer", "--memcard", "games/bouncer/bench.ps2", "--frames",
            str(state_frame + 100), "--save-state", f"{state_frame}:{state.as_posix()}"]
    for p in PRESS_STORY:
        args += ["--press", p]
    print(f"recording gameplay state at frame {state_frame} (about a minute)...")
    subprocess.run(args, cwd=TOOLKIT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
    if not state.exists():
        raise SystemExit("state recording did not produce a file")


def parse_state_frame(stderr: str, fallback: int) -> int:
    m = re.search(r"\[state\] loaded frame (\d+)", stderr)
    return int(m.group(1)) if m else fallback


def parse_pace(stderr: str):
    m = re.search(r"\[pace\] (\d+) new pictures in (\d+) refreshes \(one every ([\d.]+)\); gaps of 1 refresh (\d+), 2 (\d+), 3 (\d+), 4 or more (\d+); held (\d+) times", stderr)
    if not m:
        return None
    return {"pictures": int(m.group(1)), "refreshes": int(m.group(2)), "every": float(m.group(3)),
            "gap1": int(m.group(4)), "gap2": int(m.group(5)), "gap3": int(m.group(6)),
            "gap4plus": int(m.group(7)), "held": int(m.group(8))}


def run_bench(state: Path, frames: int, scales, window: bool, state_frame: int, extra_env=None, subtract_startup=False):
    results = []
    base_frame = None
    extra_env = extra_env or {}
    for scale in scales:
        env = os.environ.copy()
        env.update(extra_env)
        env["PS2_SCALE"] = str(scale)
        label = f"{scale}x"
        # First run loads the state; parse its frame so the frame limit is state+frames.
        args = [str(RUNNER), "games/bouncer/disc/SLUS_200.69", "--disc", "games/bouncer/disc.iso",
                "--game-dir", "games/bouncer", "--memcard", "games/bouncer/bench.ps2",
                "--load-state", state.as_posix(), "--no-record"]
        if window:
            args += ["--window"]
        startup = 0.0
        if subtract_startup:
            p0 = time.perf_counter()
            subprocess.run(args + ["--frames", str(state_frame + 1)], cwd=TOOLKIT, env=env,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
            startup = time.perf_counter() - p0
        args += ["--frames", str(state_frame + frames)]
        t0 = time.perf_counter()
        proc = subprocess.run(args, cwd=TOOLKIT, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, errors="replace")
        wall = time.perf_counter() - t0
        err = proc.stderr or ""
        sf = parse_state_frame(err, state_frame)
        pace = parse_pace(err)
        steady = max(wall - startup, 1e-6)
        result = {
            "scale": scale, "label": label, "mode": "window" if window else "headless",
            "extra_env": extra_env,
            "wall_s": round(wall, 3), "startup_s": round(startup, 3), "steady_wall_s": round(steady, 3),
            "frames_requested": frames,
            "state_frame": sf, "exit_code": proc.returncode,
            "emulated_60hz_wall_s": round(frames / 60.0, 3),
            "steady_ratio_vs_60000": round((frames / 60.0) / steady, 4),
            "pace": pace,
        }
        results.append(result)
        print(f"{label:>3} {result['mode']:8} wall={wall:6.2f}s startup={startup:5.2f}s steady={steady:6.2f}s  "
              f"target60={result['emulated_60hz_wall_s']:5.2f}s ratio={result['steady_ratio_vs_60000']:.2f}  " +
              (f"pictures={pace['pictures']}/{pace['refreshes']} (every {pace['every']})" if pace else "no pace line"))
    return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--state", default=str(ROOT / "work" / "gameplay.state"))
    ap.add_argument("--state-frame", type=int, default=28500)
    ap.add_argument("--frames", type=int, default=600, help="frames to run after the state frame")
    ap.add_argument("--scales", default="1,2,4")
    ap.add_argument("--make-state", action="store_true")
    ap.add_argument("--headless", action="store_true", help="also run headless timings")
    ap.add_argument("--extra-env", action="append", default=[], metavar="KEY=VALUE", help="environment override for ps2run")
    ap.add_argument("--subtract-startup", action="store_true", help="measure a 1-frame run and subtract it")
    ap.add_argument("--out", default=str(ROOT / "work" / "bench_results.json"))
    a = ap.parse_args()
    state = Path(a.state)
    if not state.is_absolute():
        state = (ROOT / state).resolve()
    if not RUNNER.exists():
        raise SystemExit(f"runner not built: {RUNNER} (run tools/build.sh first)")
    if not state.exists():
        if a.make_state:
            make_state(state, a.state_frame)
        else:
            raise SystemExit(f"state not found: {state}; pass --make-state to record it")
    scales = [int(x) for x in a.scales.split(",") if x.strip()]
    extra_env = {}
    for kv in a.extra_env:
        if "=" not in kv:
            raise SystemExit(f"--extra-env expects KEY=VALUE, got {kv!r}")
        k, v = kv.split("=", 1); extra_env[k] = v
    report = {"state": str(state), "state_frame": a.state_frame, "frames": a.frames,
              "extra_env": extra_env, "subtract_startup": a.subtract_startup, "runs": []}
    report["runs"] += run_bench(state, a.frames, scales, True, a.state_frame, extra_env, a.subtract_startup)
    if a.headless:
        report["runs"] += run_bench(state, a.frames, scales, False, a.state_frame, extra_env, a.subtract_startup)
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
