#!/usr/bin/env python3
"""Plays the story on by itself, headless, to reach later scenes: attacks all the time, and confirms films, Points Exchange and saving.

  python tools/play_on.py <state> <its frame> <to frame>       e.g. work/g1_brawl.state 28600 148600

Writes to work/play_on: a picture every 600 frames, and a save state every 30,000 frames and at the end (at_<frame>.state). The same state
and frames give the same game, so a scene seen in a picture is cut out by a second run that ends there. From the first fight it got to
the first boss (about frame 97000) without a loss on 2026-12-17. Uses a memory card of its own. Headless runs take gigabytes of RAM.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

import devtest

PATTERN = [(50, 0, "square"), (1200, 25, "left"), (1200, 60, "cross"), (1200, 650, "cross")]  # every n frames, at, button
SEGMENT = 30000  # a command line holds about 1,300 presses


def main(state, start, end):
    state, start, end = Path(state).resolve(), int(start), int(end)
    out = devtest.ROOT / "work/play_on"
    out.mkdir(parents=True, exist_ok=True)
    card = out / "card.ps2"
    shutil.copy(devtest.CARD, card)
    env = {k: v for k, v in os.environ.items() if not k.startswith("PS2_")} | {"PS2_SCALE": "1"}
    while start < end:
        stop = min(start + SEGMENT, end)
        after = out / f"at_{stop}.state"
        args = devtest.game_args(card) + ["--frames", str(stop + 5), "--load-state", str(state), "--save-state", f"{stop}:{after}",
                                          "--frames-dir", str(out), "--frame-every", "600", "--frame-at", str(stop)]
        for frame, button in sorted((base + at, button) for every, at, button in PATTERN for base in range((start // every + 1) * every, stop, every)):
            if frame < stop:
                args += ["--press", f"{frame}:{button}:6"]
        with open(out / f"log_{stop}.txt", "wb") as log:
            code = subprocess.run(args, cwd=devtest.KIT, env=env, stdout=log, stderr=subprocess.STDOUT).returncode
        print(stop, "exit", code, flush=True)
        if code or not after.exists():
            return 1
        start, state = stop, after
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]) if len(sys.argv) == 4 else __doc__)
