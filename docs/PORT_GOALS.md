# Port goals and gate status

_Last updated: 2026-12-16 (PC SETTINGS entry in the game Options page, Auto hardening + 2-minute evidence, G4 story save-resume, G6 output upscaler first slice, G5 zip guard)._

Work loop: record the gates, pick the biggest gap, make one change, test the
real gate, write down the evidence (or why the attempt failed), re-check gates
that the change could break, repeat.

| Gate | Status | Evidence | Next gap |
|---|---|---|---|
| **G1. 60 fps** | **Fail (Auto/1x/2x pass, fixed 4x fails)** | Real-time windowed 1x D3D12 run, 30,000 frames from boot: first brawl (frames 27301-30000) holds **59.94 fps**, p50/p95/p99 **16.68/16.73/16.74 ms**, worst 16.91 ms, 0 intervals >25 ms, 60.16 native game pictures/s (ratio 1.00), 60.00 presented/s, 0 skipped; steady brawl 27601-30000 same 0 late. 2x holds 60.28 fps in a 299-frame brawl state test. Cutscenes/movies are natively ~30 pictures/s; menus ~59. Boot has startup hitches (14/2999 >33 ms at 1x). Audio device 0 dry/0 dropped at 1x. **Auto/default scale added:** `keys.ini` default / launcher default is now Auto (starts at 2x, precompiles 2x+1x pipelines, steps down to 1x only if 20 of the last 30 frames miss 60, i.e. sustained below ~56.5 fps; transient stalls do not trigger it); launcher and F1 overlay expose Auto plus fixed 1x-4x. With `work/g1_brawl.state` (299 frames, windowed D3D12): Auto via `PS2_SCALE=auto` **60.19 fps**, p50/p95/p99 **16.62/16.67/16.69 ms**, worst 16.75 ms, 0 late/0 missed, 61.00 game pictures/s (ratio 1.00), settles at 2x; default keys.ini Auto (no `PS2_SCALE`) **60.23 fps**, p50/p95/p99 16.61/16.66/16.67 ms, worst 16.68 ms, 0 late/0 missed, ratio 1.00; **2-minute Auto brawl slice** (7199 frames, 120.075 s): **59.95 fps**, p50/p99 **16.68/16.78 ms**, worst 16.95 ms, **0 late/0 missed**, 60.02 game pictures/s (ratio 0.9983), 59.95 presented/s; audio 120.12 s in 120.02 s, **0 dry/0 dropped/0 stretched**, in-engine WAV `audio_gaps.py` 1 gap of 1.0 ms in 120 s. **Fixed 4x still fails:** same 299-frame state test now **19.03 fps**, p50/p99 53.60/61.54 ms, 297 late/294 missed; original 34,500-frame real-time run at 4x was 20.28 fps gameplay and GPU/raster-bound (3x ~42 fps). Hardware wide routing/vulkan/strips/submit-thread did not fix it; `PS2_GPU_SKIP=raster` diagnostic reaches 60.35 fps, confirming raster cost. Details/tables in `docs/PERF_BASELINE.md`. | Fixed 4x still fails: profile/optimise the compute raster shader for 3x/4x (currently ~3x too slow at 4x) or get owner decision on max offered scale (Auto default now holds 60 at 2x without hiding fixed 4x); runtime screenshot proof for the measured brawl; in-game Play Time vs wall clock over 2 min; heaviest later scene. Native upscaling plan is G6 (`docs/UPSCALING_PLAN.md`). |
| **G2. Native settings menu** | **Partial** | **PC SETTINGS is now reachable from the game's own Options screen** (`patches/0004-pc-settings-in-options.patch`). The runtime detects the game's Options top page from its menu-state globals (found by save-state diffs: screen `0x391308==4`, sub-page `0x391318==-1`, selected tile `0x390fb0`), filters pad input in `set_pad_buttons`, and lets Down from the bottom row move to a host-drawn game-styled `PC SETTINGS` tile in the empty lower-left of the Options page; Cross/Enter opens the PC SETTINGS page from that tile (window-thread request). Windowed scripted run from `work/g2_opt.state` (Options top, frame 5100): Down 5200 -> game bottom-left, Down 5400 -> PC SETTINGS tile focused, Cross 5900 -> log `[menu] the quick menu opens (PC SETTINGS from the game Options) at frame 5900; the game waits`; screenshots `work/g2_window_shots2/tile_focused.png` and `menu_open.png` show the game Options page with the extra tile and the opened PC SETTINGS page. Launcher and F1 still share resolution/upscaler via `keys.ini`; existing PC SETTINGS page rows are System/Display/Controls (Resume, Quick save/load, Picture look, Output upscaler, Resolution, Text and menus, Overscan, Full screen, Show/Change keys, Quit). | Still host-drawn tile/page (not game-engine textures/fonts): hook or replace with the game's own MenuObj pages; fill the full categories (Audio volumes/device, Graphics/effects, Performance/telemetry, monitor/vsync/aspect, pointer/deadzone, System/log path/about/reset); add mouse click on the tile and rebinding capture; unify remaining launcher.ini/keys.ini settings; add memory-card hash isolation regression test. |
| **G3. Launcher** | **Partial / Fail** | `TheBouncerRecomp.exe` is a Win32/GDI+ launcher with mouse, keyboard and XInput navigation, 1x-4x scale, fullscreen/widescreen, DPI awareness and a title-screen art panel. Added `Play.cmd` as a one-file double-click wrapper that picks a disc, runs `tools/build.sh` in Git Bash and starts the launcher on later runs; added content validation of `SYSTEM.CNF` for SLUS-20069 (with wrong-serial/archive/missing messages; real retail ISO reports `Verified: The Bouncer (USA), SLUS-20069.`), always use the picked disc, single-instance mutex and launcher `--selftest` (synthetic ISO passes). Added automatic 30-generation save-card backup before/after launcher runs (`saves-backup/`). Still no in-launcher setup/progress UI, no drag/drop/archive unpack in the launcher itself, and settings remain split between `launcher.ini` and `keys.ini`. | Test `Play.cmd` + launcher on a clean clone and a path with spaces/accents; move setup progress/status into the player flow; add save-card backups and unify settings storage. |
| **G4. Ready to playtest** | **Fail (scripted save-resume now passes)** | Scripted runs prove build/boot/title/main menu/Options/Story/gameplay/Pause/save/load-slot flows on scratch cards (`docs/FINDINGS.md`). **Save -> quit -> load -> continue playing now verified by script:** finished the first brawl from `work/g1_brawl.state` (Square attacks), pressed OK on Points Exchange, saved on a fresh formatted scratch card at the story Save screen (`Bar - "Fate"`), copied the card, quit, booted a new process and used Title > STORY MODE > LOAD GAME > SLOT 1 > 01 > YES: list showed icons + `Play Time 0:07` + `Bar - "Fate"`, `Loading complete.` appeared, and after OK the game resumed the bar scene/story (frames 9000-14400 show Sion in the bar and dialogue, not the title); continuing Cross presses every 600 frames from 15000-27800 advanced into the next playable plaza fight (frames 19500-23500 show the HUD/enemies/attacks) and Points Exchange at 25000-30000, proving it stays playable after the resumed cutscene. Card reads 311 pages, 0 writes on load. Old `testcard.ps2` is a main-menu Options save (slot shows `Not Applicable` in Story LOAD GAME and cannot be selected there; Options LOAD & SAVE reaches `Loading complete.` only). Audio evidence on the 2-minute Auto brawl state slice: 120.12 s sound in 120.02 s, 0 dry/0 dropped/0 stretched, in-engine WAV `audio_gaps.py` 1 gap of 1.0 ms (0.01/s). Not played by a person; no clean-clone test in a path with a space/accents; full boot-route audio/video with the new default settings not yet captured; no 60-minute soak. | Run a clean-clone build and longer scripted route with audio/video evidence on Auto default, and ask the owner for a human playtest using `docs/PLAYTEST.md`. |
| **G5. Ready for GitHub** | **Partial** | `tools/check_repo.py` passes current tracked files and now rejects private home paths and non-noreply e-mails. `repo_guard.py` found a private path in `docs/FINDINGS.md` (fixed in this change); its `--history` scan still finds the old path in 7 historical blobs, which needs owner approval before rewriting history. Added issue templates, screenshots/game-art policy, README controls/settings/saves/known-issues/reporting sections, launcher build + `--selftest` in CI, and `Play.cmd`. `tools/package.py` now writes and immediately verifies the source zip (`--verify` also works standalone): 42 entries, no game extensions/names, no work/disc/ps2-native-recomp/build/generated/saves folders, no private home paths or non-noreply e-mails; CI runs the guard after the launcher build. | Run UI/CI checks on a clean clone; get user approval for history rewrite before any push. |
| **G6. Native upscaling** | **Partial** | Plan in `docs/UPSCALING_PLAN.md`; first slice implemented in `patches/0003-output-upscaler.patch`. Separate `upscaler` setting (`off`/`auto`/`spatial`/`sharp`) in `keys.ini`, launcher SETTINGS row and F1 overlay row; `PS2_UPSCALER`/`PS2_WINDOW_SIZE=WxH` test hooks; video-options bits 3-4 select the present-pass upscaler. `spatial` is a Lanczos2 + contrast-adaptive sharpen (RCAS-style) pass in `blit.wgsl`; `auto` uses it when enlarging with the sharp look. Real-time state tests at 2x internal, 299 frames, sequential runs: 1080p auto **60.29 fps** p50/p99 16.59/16.67 ms 0/0, 1080p spatial 60.23 fps p50/p99 16.61/16.69 ms 0/0, 1440p auto 60.20 fps 0/0, 3440x1440 auto 60.25 fps 0/0, 4K auto 60.27 fps 0/0 (all p50 ~16.60 ms, worst <=16.72 ms, ratio 1.00). Launcher/runner rebuilt; launcher selftest still passes. Still open: present-output visual screenshots (the `--frames-dir` capture returns the internal 1280x896 picture, not the upscaled window output), 720p/pillarbox/aspect checks, explicit spatial-vs-off image comparison, and full-route audio/video proof. | Capture the actual presented window output (or add a present-output capture hook), compare spatial/off/sharp at 720p/1080p/1440p/4K/3440x1440 for seams/text/HUD/aspect, and verify launcher/F1 row switching persists in `keys.ini`; then finish G6 acceptance criteria in `docs/UPSCALING_PLAN.md`. |

## Gate notes

- **Build/boot status wording:** builds -> boots -> renders -> reaches
  gameplay (scripted) -> played by a person -> finished by a person. Current:
  **reaches gameplay (scripted)**.
- Machine for measurements: Windows 11 desktop, AMD Ryzen 7 7800X3D, 31 GB
  RAM, NVIDIA GeForce RTX 4070 SUPER, Direct3D 12, audio device SteelSeries
  Sonar - Gaming (96000 Hz, 8 channels; 48 kHz stereo game mix).
- Legal rule: the player supplies the disc; no disc image, extracted file,
  generated C/C++, game exe, BIOS or save is tracked. Game screenshots in
  `docs/screenshots/` are captures from the owner's own disc; keep the
  screenshots policy explicit and ask the owner before publishing them as
  repo art.

## Dead ends / rejected measurements

- Saving a state at frame 28,500 and benchmarking from `work/gameplay.state`
  loads back to the title screen, not gameplay. All state-loaded "gameplay"
  numbers from Iterations 1 and 4 were invalid and were removed. A fresh
  capture `work/g1_brawl.state` at frame 28600 was verified to resume the
  brawl (frame 28700 screenshot shows the Sion/Volt/Kou HUD and enemy), so
  fast state-based brawl benchmarks are valid again; do not use the old file.
- Auto started at 4x and stepped down live, but each live scale change
  recompiled the scale-specialised pipelines (~1.3 s per scale, 1.6 s + 0.1 s
  hitches in a 299-frame brawl test, 55 fps overall). Fixed by caching one
  compiled pipeline set per scale and precompiling 2x+1x for Auto; Auto now
  starts at 2x and only steps to 1x if frames miss 60 (2x holds 60 on the
  RTX 4070 SUPER, so no switch occurs there). Fixed 3x/4x remain explicit and
  still compile on a live switch if selected manually.
- The first Auto detector (3 consecutive slow frames) was too eager: a
  background boot run with an 80 ms stall dropped to 1x for the rest of the
  session. It now requires 20 of the last 30 frames below ~56.5 fps; the
  2-minute Auto brawl slice stayed at 2x with 0 late frames. That background
  `--frames-dir` run also hit external 2-3 s `SDL_PollEvent` stalls and is
  not used for pacing; `--frames-dir` forces the single-thread capture route,
  so capture screenshots separately from real-time pacing runs.
- `testcard.ps2`'s slot 01 (`Play Time 0:02`) is a save written from the
  main-menu Options screen before real story data existed. Title > Story >
  LOAD GAME displays it as `Not Applicable` and Cross is ignored (only Down/
  Triangle respond); it loads via Options > LOAD & SAVE only. A real story
  save requires the post-battle Save screen (`Bar - "Fate"`).
- Headless throughput (30,000 frames in 135 s) is not frame pacing and must
  not be reported as fps.
- `PS2_SCALE` passed by the launcher used to lock the F1 resolution row; the
  launcher now clears it and writes `keys.ini`, but full settings unification
  is still open.
