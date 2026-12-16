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

## Iteration 6 - P0 real-time pacing baseline and gate table

- Added `docs/PORT_GOALS.md` with the G1-G5 table, evidence and next gaps.
- Added `tools/realtime_report.py` (frame-log p50/p95/p99, late/missed
  intervals, game-picture cadence from `PS2_WAIT_STATS`, per-segment) and
  `tools/rtbench.py` (windowed boot->brawl real-time runner).
- Real-time windowed 1x D3D12 run (30,000 frames from boot): first brawl
  frames 27301-30000 hold 59.94 fps, p50/p95/p99 16.68/16.73/16.74 ms, worst
  16.91 ms, 0 late intervals, 60.16 native pictures/s (ratio 1.00), 60.00
  presented/s, 0 skipped. Cutscene section is natively ~30 pictures/s
  (31.07 flips/s); menus ~59 pictures/s. Boot had 14/2999 intervals >33 ms
  during startup. Details in `docs/PERF_BASELINE.md`.
- Audio device log: 500.50 s played in 501.04 s, 0 queue-dry, 0 dropped
  samples; stretcher reports 8.23 s stretched (slowest x5.00) - investigate
  under G4.
- Note: desktop `CopyFromScreen` screenshots grabbed the user's other windows
  and were deleted; use runtime frame capture for scene proof.

## Iteration 7 - P1 one-click Play.cmd, disc validation, release docs/guards

- Added `Play.cmd` (first-run disc picker -> `tools/build.sh` -> launcher; later
  runs open launcher; drag/drop or `--rebuild` accepted).
- Launcher: reads `SYSTEM.CNF` from ISO9660 `.iso` and verifies `SLUS_200.69`
  before PLAY, always uses the picked disc (no silent fallback to local
  `disc.iso`), shows verified/wrong/archive/missing status, single-instance
  mutex, and `--selftest` (synthetic ISO: verified/wrong serial/archive/missing
  cases pass; `--check-disc` on the retail working image returns
  `Verified: The Bouncer (USA), SLUS-20069.`).
- Added `docs/PLAYTEST.md`, `docs/PORT_GOALS.md` updates, issue templates,
  README controls/settings/saves/known-issues/reporting/art-policy sections,
  screenshots exclusion in LICENSE, and private-path/e-mail check in
  `tools/check_repo.py`.
- Removed the private Downloads path from current `docs/FINDINGS.md`; old
  history blobs still contain it and need owner-approved history rewrite
  before a public push.
- Fixed `patches/0001-pc-settings-overlay.patch` encoding from UTF-16LE BOM
  (which made `git apply` say "No valid patches") to UTF-8 LF; forward check
  against clean `ps2-native-recomp` `host/quickmenu.cpp` and reverse check on
  the working copy both pass. `.gitattributes` keeps `*.patch` LF.
- CI now compiles `tools/realtime_report.py`/`rtbench.py`, builds the launcher
  and runs its selftest. `docs/PORT_GOALS.md` remains the gate tracker.

## Iteration 8 - P0 4x failure, fast state route, save-resume route

- Real-time 4x run (34,500 frames from boot, D3D12) failed G1: gameplay
  7200 frames at 20.28 fps, p50/p99 49.44/57.21 ms, window thread busy 100%,
  emulation waits 42.64 ms/frame for present. 3x state test ~41.9 fps; 1x/2x
  hold ~60 fps. `PS2_GPU_HW=1` wide Vulkan ~21.8 fps (208M px write-backs);
  Vulkan painter ~19 fps; strips worse; submit thread no change;
  `PS2_GPU_SKIP=raster` diagnostic 60.35 fps. 4x is raster/compute-bound.
- Captured a fresh headless state at frame 28600 (`work/g1_brawl.state`);
  loading to frame 28700 shows the brawl HUD/enemy (unlike the old bad
  `work/gameplay.state`). `rtbench.py --load-state` now drives fast brawl
  comparisons.
- Scripted title LOAD GAME route: START at 3500, Cross at 4200, Down at 4550
  (LOAD GAME selected), Cross at 4900, Cross at 5200 (ensure card SLOT 1).
  `bouncer.ps2` reports no save data for the title; a copy of `testcard.ps2`
  shows save slot `01` with Play Time `0:02`, Clear `0`. Confirmation/loading
  was not reached yet; save-resume remains open under G4.
- Launcher gained save-card backup before/after runs (newest 30 in
  `saves-backup/`); rebuilt and selftest still passes.

## Iteration 9 - P0 Auto scale default + G4 story save-resume

- Added Auto resolution (`scale = auto`, now the `keys.ini`/launcher default):
  starts at 2x, precompiles 2x and 1x pipelines, steps down to 1x after three
  consecutive frames below ~82 % of 59.94 fps. The launcher and F1 overlay
  expose Auto plus fixed 1x-4x; fixed 4x remains explicit and failing.
- `gpu.cpp` caches compiled pipelines per scale (scale-specialised shader
  constants otherwise took ~1.3 s per live switch) and supports
  `PS2_GPU_PRECOMPILE=2,1`. Auto state test (299 frames, `work/g1_brawl.state`):
  60.16 fps p50/p99 16.63/16.70 ms, 0 late/0 missed, holds 2x; default-keys
  Auto 60.23 fps, 0/0. Fixed 4x re-test: 19.03 fps, 297 late/294 missed.
- G4 save-resume: cleared the first brawl from `work/g1_brawl.state`, used the
  post-battle story Save screen (`Bar - "Fate"`) on a fresh formatted card,
  quit, rebooted and loaded through Title > STORY MODE > LOAD GAME > SLOT 1 >
  01 > YES: `Loading complete.` and the bar story scene resumed (frames
  9000-14400), then Cross presses advanced into the next playable plaza
  fight (frames 19500-23500) and its Points Exchange (25000-30000).
  Discovered `testcard.ps2` is a main-menu Options save: Title LOAD GAME
  lists it as `Not Applicable` and Cross is ignored; recorded as a dead end.
- New `patches/0002-auto-scale-and-pipeline-cache.patch` (applies after 0001);
  CI now checks all `patches/*.patch` in order. Launcher and runner rebuilt;
  docs updated. G1 remains Fail on fixed 4x; G4 still needs human playtest,
  clean-clone and audio evidence.

## Iteration 10 - Auto detector hardening, 2-minute Auto/audio slice, G6 plan

- Auto step-down changed from 3 consecutive slow frames to sustained slow
  pacing (20 of the last 30 frames slower than 106 % of period; >250 ms gap
  resets), after a background boot run proved a single 80 ms stall could
  wrongly drop 2x -> 1x for the whole session. Rebuilt runner and refreshed
  `patches/0002-auto-scale-and-pipeline-cache.patch` (reverse-check passes).
- Re-ran Auto state test: 299 frames 60.19 fps, p50/p99 16.62/16.69 ms,
  0 late/0 missed. 2-minute Auto brawl slice (7199 frames, 120.075 s):
  **59.95 fps**, p50/p99 16.68/16.78 ms, worst 16.95 ms, 0 late/0 missed,
  60.02 pictures/s (ratio 0.9983), stayed at 2x. Audio: 120.12 s in 120.02 s,
  0 dry/0 dropped/0 stretched; in-engine WAV `audio_gaps.py` 1 gap of 1.0 ms
  in 120 s. Evidence in `work/g1_auto_2min_state*` and
  `work/g1_auto_2min.wav` (local, ignored).
- A windowed boot-to-brawl run with `--frames-dir` was discarded for pacing:
  capture forces the single-thread route, and external 2-3 s SDL_PollEvent
  stalls / audio device events contaminated it; its screenshots are not used
  as clean proof. Recorded as a dead end in `docs/PORT_GOALS.md`.
- Added native upscaling to the plan: new gate G6 and `docs/UPSCALING_PLAN.md`
  (internal render scale vs output upscaling, spatial FSR1/NIS-style pass
  recommended first, phased settings/present-pass/test-matrix plan). Not
  implemented yet.

## Iteration 11 - G6 native upscaling first slice

- Added `upscaler = off|auto|spatial|sharp` (default `auto`) to keys/keymap,
  launcher SETTINGS (`Output upscaler`), F1 overlay (`Display / Output
  upscaler`) and `PS2_UPSCALER` override; runner logs the choice. New
  `PS2_WINDOW_SIZE=WxH` test hook sets the initial window size.
- Added a spatial Lanczos2 + contrast-adaptive sharpening (RCAS-style) path to
  the present-pass `blit.wgsl`; video options bits 3-4 select it. `auto` uses
  spatial when enlarging with the sharp look; `off` preserves the old look.
- Real-time state tests at 2x internal (299 frames each, sequential):
  1080p auto 60.29 fps, 1080p spatial 60.23 fps, 1440p auto 60.20 fps,
  3440x1440 auto 60.25 fps, 4K auto 60.27 fps; all p50 ~16.60 ms, 0 late/0
  missed, ratio 1.00. Launcher rebuilt; selftest still passes.
- New `patches/0003-output-upscaler.patch` applies after 0001+0002 (verified
  in a clean worktree). `--frames-dir` was found to capture the internal GS
  picture, not the window output, so present-output visual comparison remains
  the next G6 gap.
- G5 release guard: `tools/package.py` now validates the zip it writes (and
  supports `--verify <zip>`): entry paths, game extensions/names, excluded
  local folders, private home paths and non-noreply e-mails. Built and checked
  `dist/TheBouncerRecomp-0.1.0-source.zip`: 42 entries, check ok; CI now runs
  the package guard after the launcher selftest.

## Iteration 12 - G2 PC SETTINGS entry in the game's own Options screen

- Found the game's Options menu state from save-state diffs (`work/g2_*.state`):
  screen id `0x391308` (4 Options), sub-page `0x391318` (-1 top), tile
  selection `0x390fb0` (0/1/2/3 grid).
- Added `pc_settings_options_active`, `pc_settings_extra_focus` and
  `pc_settings_take_request` in the runtime; `set_pad_buttons` filters port-1
  input on the Options top page: Down from the bottom row focuses a new
  host-drawn game-styled PC SETTINGS tile (rect x32..320 y256..336) and is
  swallowed; Up/Back returns; Cross/Start requests the PC SETTINGS page.
  Window thread syncs state and paints the tile through the existing present
  overlay; F1 overlay remains as fallback.
- Windowed scripted verification from `work/g2_opt.state`: Down 5200, Down
  5400, Cross 5900 -> `[menu] the quick menu opens (PC SETTINGS from the game
  Options) at frame 5900`; screenshots in `work/g2_window_shots2/` show the
  Options page with focused `PC SETTINGS` tile and the opened page. New
  `patches/0004-pc-settings-in-options.patch` applies after 0001-0003;
  runner rebuilt. G2 moves to Partial; game-engine-drawn pages, full
  categories, mouse tile click and isolation test remain open.
