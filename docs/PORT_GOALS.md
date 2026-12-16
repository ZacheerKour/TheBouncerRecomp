# Port goals and gate status

_Last updated: 2026-12-15, commit `ca0c269` + local working changes._

Work loop: record the gates, pick the biggest gap, make one change, test the
real gate, write down the evidence (or why the attempt failed), re-check gates
that the change could break, repeat.

| Gate | Status | Evidence | Next gap |
|---|---|---|---|
| **G1. 60 fps** | **Fail (1x/2x pass, 4x fails)** | Real-time windowed 1x D3D12 run, 30,000 frames from boot: first brawl (frames 27301-30000) holds **59.94 fps**, p50/p95/p99 **16.68/16.73/16.74 ms**, worst 16.91 ms, 0 intervals >25 ms, 60.16 native game pictures/s (ratio 1.00), 60.00 presented/s, 0 skipped; steady brawl 27601-30000 same 0 late. 2x holds 60.28 fps in a 299-frame brawl state test. Cutscenes/movies are natively ~30 pictures/s; menus ~59. Boot has startup hitches (14/2999 >33 ms at 1x). Audio device 0 dry/0 dropped at 1x. **4x fails:** 34,500-frame real-time run at 4x got 20.28 fps in gameplay (7200 frames, p50 49.44/p99 57.21 ms, window thread busy 100%, 42.6 ms/frame present wait) and is GPU/raster-bound; 3x is ~42 fps. Hardware wide routing/vulkan/strips/submit-thread did not fix it; `PS2_GPU_SKIP=raster` diagnostic reaches 60.35 fps, confirming raster cost. Fast verified brawl state `work/g1_brawl.state` at frame 28600 enables quick comparisons. Details/tables in `docs/PERF_BASELINE.md`. | Make default/auto scale hold 60 (2x on this GPU) without hiding fixed-4x failure; profile/optimise the compute raster shader for 3x/4x (currently ~3x too slow at 4x) or get owner decision on max offered scale; runtime screenshot proof; in-game Play Time vs wall clock over 2 min; heaviest later scene. |
| **G2. Native settings menu** | **Fail** | Game's own Options still has only the four original tiles; `patches/0001-pc-settings-overlay.patch` only rebrands the host F1 overlay ("PC SETTINGS - game pauses (overlay)") and is not drawn by the game. The launcher and runtime share `keys.ini` for resolution only; fullscreen/widescreen live in `launcher.ini`; look/sharpness/overscan/keys live in `keys.ini`. No menu-card isolation test. | Hook the real Options menu (or step down: draw a game-styled page from the game's own Options entry using its fonts/panel textures), then unify one settings store and add all required rows. |
| **G3. Launcher** | **Partial / Fail** | `TheBouncerRecomp.exe` is a Win32/GDI+ launcher with mouse, keyboard and XInput navigation, 1x-4x scale, fullscreen/widescreen, DPI awareness and a title-screen art panel. Added `Play.cmd` as a one-file double-click wrapper that picks a disc, runs `tools/build.sh` in Git Bash and starts the launcher on later runs; added content validation of `SYSTEM.CNF` for SLUS-20069 (with wrong-serial/archive/missing messages; real retail ISO reports `Verified: The Bouncer (USA), SLUS-20069.`), always use the picked disc, single-instance mutex and launcher `--selftest` (synthetic ISO passes). Added automatic 30-generation save-card backup before/after launcher runs (`saves-backup/`). Still no in-launcher setup/progress UI, no drag/drop/archive unpack in the launcher itself, and settings remain split between `launcher.ini` and `keys.ini`. | Test `Play.cmd` + launcher on a clean clone and a path with spaces/accents; move setup progress/status into the player flow; add save-card backups and unify settings storage. |
| **G4. Ready to playtest** | **Fail** | Scripted runs prove build/boot/title/main menu/Options/Story/gameplay/Pause/save/load-slot flows on scratch cards (`docs/FINDINGS.md`). Added draft `docs/PLAYTEST.md` (route, what to look at, known issues, scripted-only list). Title LOAD GAME route now reaches save list: `testcard.ps2` shows slot `01` Play Time `0:02`; confirmation/load resume not completed yet. Not played by a person; no clean-clone test in a path with a space/accents; real audio (`audio_gaps.py`) and full-save resume unverified; no 60-minute soak. | Finish G1 first, then run a clean-clone build and a scripted route with audio/video evidence, finish save -> quit -> load -> continue playing (use `testcard.ps2`), and ask the owner for a human playtest using `docs/PLAYTEST.md`. |
| **G5. Ready for GitHub** | **Partial** | `tools/check_repo.py` passes current tracked files and now rejects private home paths and non-noreply e-mails. `repo_guard.py` found a private path in `docs/FINDINGS.md` (fixed in this change); its `--history` scan still finds the old path in 7 historical blobs, which needs owner approval before rewriting history. Added issue templates, screenshots/game-art policy, README controls/settings/saves/known-issues/reporting sections, launcher build + `--selftest` in CI, and `Play.cmd`. | Run UI/CI checks on a clean clone; guard the release zip contents; get user approval for history rewrite before any push. |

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
- Headless throughput (30,000 frames in 135 s) is not frame pacing and must
  not be reported as fps.
- `PS2_SCALE` passed by the launcher used to lock the F1 resolution row; the
  launcher now clears it and writes `keys.ini`, but full settings unification
  is still open.
