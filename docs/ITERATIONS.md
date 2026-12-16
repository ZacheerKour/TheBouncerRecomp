# Priority iterations

## Iteration 1 — P0 performance baseline (`6b4d6ce`)

- Added `tools/bench.py`; recorded `work/gameplay.state` at frame 28500.
- First baseline at the Story Mode brawl, 600 frames from the state:
  windowed 1x/2x/4x = 11.81 / 12.04 / 12.07 s; headless = 2.70 / 2.81 / 2.87 s.
- Runner reported 371 new pictures in 600 refreshes at every scale.
- Wall time does not change with scale; headless host runs 3.5-3.7x the 60 Hz
  target. Steady 60 fps and the 371/600 picture cadence are not yet explained.
- Details: `docs/PERF_BASELINE.md`.

## Iteration 2 — P0 launcher DPI + 4x (`d3c35bb`)

- Launcher opts into per-monitor DPI awareness v2 at startup.
- Launcher exposes 1x-4x internal scale, matching the runtime range; keyboard,
  mouse and XInput paths updated; rebuilt `TheBouncerRecomp.exe`.

## Iteration 3 — P0 unified resolution ownership (this commit)

- Problem: the launcher set `PS2_SCALE` in the child environment, which made
  the runtime lock the F1 PC Settings overlay's Resolution entry while the
  launcher kept its own separate copy in `launcher.ini`.
- Fix: `hub/launcher.cpp` now treats
  `ps2-native-recomp/games/bouncer/keys.ini` as the source of truth for the
  resolution scale. On load it reads the `scale` line if present; whenever the
  launcher saves settings it also updates/inserts the `scale = N` line in
  `keys.ini`; on PLAY it clears any inherited `PS2_SCALE` environment override
  so the runtime reads `keys.ini` and the F1 overlay shows the same value
  unlocked.
- Build: launcher recompiled with the portable LLVM-MinGW toolchain.
- Still open (next iteration): picture look, 2D sharpness and overscan live
  only in `keys.ini`; fullscreen/widescreen/monitor are launcher CLI flags and
  edge/pacing remain separate. A single structured config file shared by both
  front-ends is still the target.
