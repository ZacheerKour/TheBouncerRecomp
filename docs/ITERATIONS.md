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


## Iteration 4 ? P0 renderer comparison / startup-excluded timing (this batch)

- Extended `tools/bench.py` with `--extra-env` and `--subtract-startup`.
- 300-frame window runs from the gameplay state at 1x: Direct3D 12 steady 4.90 s
  (ratio 1.02 vs 10 s/600 Hz target scaled to 300 frames), Vulkan 3.49 s,
  hardware draw 5.33 s; all report 221/300 pictures/refreshes.
- Results appended to `docs/PERF_BASELINE.md`.

## Iteration 5 ? P0 release guard + CI (this batch)

- Added `tools/check_repo.py`: fails if game files, disc images, generated
  code, saves or local work paths are tracked; validates `.recomp.json` and
  screenshot references.
- Added `tools/package.py`: builds `dist/TheBouncerRecomp-<version>-source.zip`
  from tracked files plus the locally built launcher exe, refusing banned
  extensions.
- Added `VERSION` (0.1.0) and `.github/workflows/ci.yml` (hygiene guard,
  Python syntax, shell syntax, patch-applies check against the pinned
  submodule).
- Local checks passed: `repository check ok: 28 tracked entries`; shell syntax
  ok; source zip built (1,233,210 bytes, 28 files).


## Correction ? state-loaded benchmark invalidated (this batch)

- The `work/gameplay.state` save state recorded at frame 28500 does not resume
  in gameplay on load; it returns to the title screen. All 300/600-frame
  "gameplay" timings in Iterations 1 and 4 therefore measured the title
  screen, not the brawl, and the widescreen state check was invalid for the
  same reason.
- `tools/bench.py` was rewritten to benchmark from boot with the scripted
  Story Mode path. Valid headless baseline: 30,000 frames in 135.09 s (3.70x
  the 500 s 60 Hz target), 17,695 new pictures in 30,000 refreshes.
- `docs/PERF_BASELINE.md` was corrected; no renderer or widescreen conclusion
  is drawn from the invalid state runs.
