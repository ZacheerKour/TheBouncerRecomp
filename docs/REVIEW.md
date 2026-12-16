# Repository review and path to a fully native, modern-resolution, 60 fps port

Date: 2026-12-15
Reviewed commit: `9b5e3eb` on `ZacheerKour/TheBouncerRecomp`
Scope: repository, pinned `ps2-native-recomp` submodule, build scripts, launcher,
runtime architecture, current evidence from scripted runs, and the gaps against
the original requirements.

> Correction log: an earlier pass reported windowed mode as fixed-size/non-resizable and fullscreen as absent; source inspection of `host/window.cpp` shows resizable/high-DPI windowed mode and borderless desktop fullscreen already exist and the launcher exposes fullscreen. The remaining window gaps are monitor selection, persistence and verified aspect behavior.

## Verdict

The project is a working **early native recompilation bring-up**, not yet a
fully native Windows game release. It statically recompiles the EE (R5900)
code, reaches the title, menus, story intro, gameplay, Pause Menu, saves and
loads on a scratch card, and has a working custom launcher. The remaining gaps
are substantial and fall into four groups:

1. **Architecture:** the runtime still reproduces PS2 hardware with a wgpu
   compute-shader GS, an interpreted IOP, an SPU2 model, an IPU model and
   fallback VU executors. "Fully native" in the strict sense is not true yet.
2. **Resolution/widescreen:** `PS2_SCALE` is an internal scale of the PS2
   framebuffer, not a modern native-resolution renderer. The launcher exposes
   1x-3x while the runtime supports 4x, has no DPI awareness, fixed window
   size, no borderless/fullscreen mode selection, no true 16:9 geometry/HUD/FMV
   work, and no ultra-wide/HDR support.
3. **60 fps minimum:** there is no automated performance measurement, no
   frame-time budget, and no evidence yet that gameplay holds 60 fps at 1x,
   let alone at 1440p/4K scales. The base toolkit itself says it is slower than
   PCSX2 today.
4. **Product/settings:** the PC Settings overlay is host-drawn (F1 quick menu
   rebranded) and not inside the game's own Options menu. The launcher and
   quick menu keep separate settings; the launcher locks the quick menu's
   resolution through `PS2_SCALE`. No release packaging, installer, CI tests,
   audio verification or end-to-end playthrough exist.

No game data, disc image, ELF, generated C++ or memory card is tracked in the
repository. That rule must remain enforced.

## 1. Repository and build review

### Good

- Public MIT repository with clear separation: own code (`hub/`, `tools/`,
  `patches/`, `docs/`), pinned submodule, game data ignored.
- `tools/build.sh` applies all `patches/*.patch`, runs the toolkit setup and
  translation, builds `ps2run.exe`, creates a formatted 8 MB card if missing,
  and builds `TheBouncerRecomp.exe`.
- `patches/0001-pc-settings-overlay.patch` is tracked and the submodule is
  pinned at `be84718`, so a clean clone can reproduce the current state.
- `.recomp.json`, `LICENSE`, `THIRD_PARTY.md`, `docs/FINDINGS.md` and
  screenshots give a useful audit trail.

### Issues to fix

- **Submodule dirty state:** the working copy shows `M host/quickmenu.cpp`
  because patch 0001 is applied. That is expected during development, but the
  documented reset/build flow should be tested from a clean clone before a
  release.
- **Toolchain pin is manual:** the pinned commit is in git and docs, not in a
  version file; add an update checklist and a CI check that the submodule SHA
  matches the expected pin.
- **No release packaging:** the launcher exe is git-ignored and the game is
  built only on the developer's machine. A player needs Git Bash, Python,
  LLVM-MinGW and the toolkit download. Add a `tools/package.ps1`/release
  workflow that produces a portable folder/installer **without** any disc
  data, checks for accidental game files, and generates checksums.
- **No single entry point for players:** README asks for two steps; the
  ClockTower reference had `Play.exe`/`Play.cmd` which finds a disc, builds,
  and opens the launcher. Add a one-click starter or document the launcher as
  post-build only.
- **Launcher rebuild path coupling:** `hub/build.sh` depends on the portable
  LLVM-MinGW installed by `ps2-native-recomp/scripts/setup.sh`. That works
  after `tools/build.sh`, but a clean launcher-only build should print that
  prerequisite clearly (it does) and use a CMake target/resource manifest.
- **No CI/tests:** add at least (a) launcher compile, (b) Python/shell lint or
  `bash -n`, (c) patch apply/reverse check, (d) tracked-files guard against
  `*.iso`, `*.bin`, `SLUS_200.69`, `*.ps2`, `generated/`, and (e) a smoke test
  driver that runs scripted frames and checks screenshots exist.
- **Docs wording:** `docs/FINDINGS.md` correctly calls the F1 panel an overlay
  and says the game-drawn PC Settings entry is missing. Keep that distinction
  visible in README until it is actually in the Options menu.
- **Launcher usage text:** `tools/build.sh` says `.iso` but the README says
  `.zip`/`.7z` too; the script accepts any existing file and lets `port.sh`
  decide. Align the message and add a clear error if the file is not a valid
  PS2 disc.

## 2. What "fully native" means for this port

Current truth (from the submodule README and source layout):

| Component | Current implementation | Native? |
|---|---|---|
| EE / R5900 game code | Statically recompiled to C++ from the user's ELF and compiled into `ps2run.exe` | Yes, for code reached at build time; unseen code is translated at run time on first use |
| VU1/VU0 microcode | 427 VU programs recorded and compiled at build (69 from boot ELF), fallback interpreter/JIT for unknown programs | Partial |
| Graphics Synthesizer | wgpu compute-shader GS model in `runtime/src/gs/gpu/*.wgsl` on D3D12/Vulkan; experimental hardware triangle path behind `PS2_GPU_HW=1` | No |
| IOP | Interpreter running original IRX modules plus rebuilt kernel/IO (`runtime/src/iop/*`), with HLE for some services | No |
| SPU2 / audio | Reconstructed SPU2 core and voices in `iop/spu2.cpp` | No (and unverified in this port) |
| IPU / FMV | Reconstructed MPEG-2 decoder in `runtime/src/ipu/*` | No |
| Kernel/syscalls | Rebuilt C++ threads/semaphores/etc. | Rebuilt, no BIOS image |

The static recompilation of EE code is real and the resulting executable is a
normal Windows program, not an emulator launching a PS2 image. But the
original requirement "fully native Windows game" should be read strictly: the
GS, IOP, audio and fallback VU paths must be replaced or reduced to thin
native platform services before that claim is honest.

### Required steps for the strict goal

1. **Decide the acceptance definition** with the owner: (a) "no emulator; EE
   recompiled + native Windows front-end" is already met; or (b) "no PS2
   hardware interpreters/models in the player build." The roadmap below
   assumes (b), because the request says "fully native".
2. **Native graphics path:** make the hardware triangle/draw path
   (`runtime/src/gs/gpu/hwdraw.cpp` / `PS2_GPU_HW=1`) the default and extend it
   to cover effects the compute GS handles; or write a D3D12-native renderer
   that consumes translated VU1/VIF display packets and emits modern GPU
   pipelines. Keep the compute GS only as a reference oracle/test mode.
   Measure correctness against reference frames and frame-time on D3D12 and
   Vulkan.
3. **VU microcode ahead-of-time:** expand `tools/vu1gen`/VU0 recording coverage
   so every program used by story mode/gameplay (not just boot/early scenes)
   is compiled to C++/shaders; remove runtime microcode interpretation from the
   shipping path or keep it behind a developer flag.
4. **IOP replacement:** replace interpreter execution of CDVD/PAD/MC/audio IRX
   with native HLE services: direct disc file reads, XInput/SDL pad, memory
   card file, native audio; keep the interpreter only as a debug oracle.
5. **Native audio mixer:** feed decoded BGM/SE/voice streams directly into
   WASAPI (with a small software mixer for SPU2 voices if required), and verify
   audio output, sync, latency and volume controls. Audio is currently
   unverified in any test.
6. **FMV/IPU:** either decode the movies with a native codec path (FFmpeg or
   equivalent, guarded by licence review) or keep the reconstructed IPU only
   if the "native" definition excludes codec hardware. Test aspect ratio,
   subtitle sync and frame pacing in all opening movies.
7. **Remove remaining emulator-style knobs** from the player experience:
   PCSX2 `.pnach`/toggle plumbing can stay as build inputs, but no runtime
   `--patches` interpreter/embedded emulator concepts should be required for
   the shipping game.

## 3. Modern resolutions and display

### Current state

- Internal scale only: `PS2_SCALE` (runtime supports 1..4; `host/window.cpp`
  clamps 1..4; quick menu labels 1x 480p, 2x 720p, 3x 1080p, 4x 4K). The
  launcher offers only 1x/2x/3x and sets `PS2_SCALE`, which **locks** the
  quick menu's own Resolution entry (`g_scale_locked`), so the two UIs
  disagree about who owns resolution.
- The game picture is still a 640x448 PS2 framebuffer scaled to the window;
  internal scale increases GS raster resolution, it does not make the game
  render native 16:9 geometry or native-resolution UI/movies.
- `--widescreen` and the launcher Widescreen setting exist, but there is no
  evidence that gameplay, HUD, menus and FMVs were tested at 16:9; no
  ultra-wide handling; no display/monitor picker; no refresh-rate or VRR
  control. Correction after inspecting `host/window.cpp`: the windowed SDL
  window is already `SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI`, and
  `--fullscreen` uses `SDL_WINDOW_FULLSCREEN_DESKTOP` (borderless desktop
  fullscreen). What is missing is monitor selection, persisted window
  size/position, and an explicit borderless-windowed option.
- Launcher window: raw Win32/GDI+, fixed 1040x650 logical size, no
  per-monitor DPI awareness manifest, art panel is a 640x448 game screenshot
  (blurry at high DPI/4K), no high-DPI icon.
- `look` (crisp/soft/sharp edge filters), 2D sharpness `PS2_SHARP_2D`, and
  overscan exist in the quick menu but are not exposed in the launcher or a
  unified settings store.

### Required steps

1. **Unify settings:** one settings model (JSON/TOML) owned by the launcher
   and shared with `ps2run`/quick menu; remove launcher-vs-quick-menu conflicts
   (do not set `PS2_SCALE` when the user wants the in-game menu to own it, or
   make the launcher the sole owner and grey out/remove the quick-menu copy).
2. **Real windowing:** keep the existing resizable windowed mode and
   borderless desktop fullscreen, add monitor selection, remembered window
   size/position, exclusive fullscreen on request, per-monitor DPI awareness v2
   in the launcher (done), Alt+Enter/F11, correct aspect handling (4:3, 16:9,
   16:10, ultra-wide pillarbox), loss of focus handling.
3. **Output scaling:** separate "internal render scale" (1x..4x/auto) from
   "output resolution" (native desktop resolution). Render at desktop res with
   good upscaling/AA (bilinear/sharp/FSR1 or similar), test 720p, 1080p, 1440p,
   4K and 3440x1440 on the RTX 4070 SUPER and at least one weaker GPU.
4. **Widescreen as a project:** add/verify a The Bouncer 16:9 patch (PCSX2
   community patch or own), fix HUD/menu anchoring, camera FOV, FMV aspect,
   and particle/UI elements; test all menus and story cutscenes at 16:9 and
   21:9 before exposing it as default.
5. **Native-resolution UI/launcher:** redraw the launcher at vector/high-res
   with DPI-aware GDI+/Direct2D, add a high-res icon and optional art loaded
   from user-supplied/generated files; use at least a 1920-wide art asset or
   render the game logo/title scene natively; expose all 1x-4x scales and look
   options.
6. **Visual regression suite:** capture title, Options, each settings page,
   story intro, gameplay and Pause Menu at 4:3/16:9 and 1x/2x/4x; compare
   against reference frames (SSIM/tolerance) so resolution and widescreen
   work cannot silently break menus/text.

## 4. 60 fps minimum

### Current state and evidence gap

- The game is an NTSC PS2 title (60 Hz video), but a real-time 60 fps
  frame-time measurement of this port has not been done. Headless scripted
  runs only prove reachability; they do not prove real-time pacing.
- `ps2-native-recomp`'s own README states it is **not faster than PCSX2 yet**
  and that the compute-shader GS is the main cost; users report some games at
  30-60 fps depending on scene and GPU.
- `PS2_PACE`/`pace = 30, 20, 15, 60 or off` in `keys.ini` can alter picture
  pacing; it must not be used to hide an underlying sub-60 fps game unless the
  original game itself is 30 fps and the owner explicitly accepts 30.
- No GPU/CPU frame-time logging, PresentMon/ETW capture, shader-cache warm-up
  test, or in-repo benchmark exists. No test has been run with the experimental
  hardware draw path (`PS2_GPU_HW=1`) or `PS2_GPU_BACKEND=vulkan` on this
  machine for comparison.
- The opening movie and first gameplay scene were run only headless/scripted;
  a long real-time gameplay soak (combo combat, multiple enemies, cutscene
  transitions, Pause Menu open/close, save/load) is still missing.

### Required steps

1. **Add a benchmark harness** (`tools/bench.ps1`/`.py`): launch the built
   game windowed with a fixed scripted replay on the developer's disc copy,
   record wall-clock frame times via PresentMon/ETW or an in-runtime
   `--telemetry` counter, and emit p50/p95/p99 frame time, 1% low, dropped
   refreshes and GPU/CPU usage. Run at 1080p, 1440p, 4K and 1x/2x/3x/4x.
2. **Measure baseline** on the RTX 4070 SUPER:
   - title/Options (should be 60),
   - opening cutscenes/FMV,
   - Story Mode gameplay first brawl and later enemy-heavy scenes,
   - Pause Menu, Load & Save, memory-card writes.
   Establish whether gameplay is 60 fps at 1x and at what internal scale it
   drops below 60.
3. **Profile the hot paths:** compute GS passes (upload, draw, resolve,
   readback), VU execution (interpreter vs compiled), IOP work, audio mixing,
   and the host present path. Use `PS2_GPU_HW=1`, `hwdraw.cpp`, shader
   specialisation, pipeline caching, async texture uploads, and compiled VU1.
4. **Performance targets:** 60 fps minimum at 1080p on the reference GPU and
   a documented minimum GPU; 60 fps at 1440p/4K with automatic internal scale
   fallback if the target is not achievable at 4x. Add a frame limiter/pacer
   that holds a steady 60 Hz (or 60/120 on high-refresh displays via VRR
   without changing game speed) and reports when the game is behind.
5. **Gate releases on performance:** no "playable" label until benchmark p99
   frame time is within budget across the tested scenes and the intro/gameplay
   transitions. If The Bouncer's logic is 30 fps by design, document that
   explicitly with frame-count evidence and treat 60 fps presentation as a
   separate goal rather than claiming 60 fps gameplay.
6. **No hidden dynamic-resolution/CPU regressions:** keep auto-scale policy
   user-visible in Graphics settings and log the chosen scale to the same
   settings/diagnostic file.

## 5. Launcher and player experience

### Findings in `hub/launcher.cpp`

- Good: self-contained Win32/GDI+ launcher, static build, game-art panel,
  disc path display, memory-card path display, `PLAY`/`SETTINGS`/`QUIT`,
  keyboard arrows + Enter/S/Esc, mouse clicks, XInput D-pad/A/B (compiled;
  not physically tested), settings saved in `launcher.ini`.
- **No DPI awareness manifest** and fixed 1040x650 window: at 125%/150%
  scaling Windows may bitmap-stretch the UI; the art panel is only 640x448.
- **No disc validation:** it accepts any file and does not check SLUS-20069 or
  hash; it may silently use `games/bouncer/disc.iso` even after the user picks
  another image if that copy exists. Validate the disc, show verified/unknown
  state, and always honour the user's chosen path explicitly.
- **No build state check beyond exe existence:** does not check for
  `games/bouncer/disc/SLUS_200.69`, missing generated data, or first-run build
  progress; error is only a message box from `launchGame`.
- **Settings split:** `launcher.ini` (fullscreen/widescreen/scale) and
  `keys.ini` (quick menu: scale/look/sharp/overscan/keys/pace) are separate
  and conflict on resolution. Move to one config and re-use it everywhere.
- **Only 1x-3x scale in launcher; runtime supports 4x.** Add 4x and
  auto/dynamic scale, plus look/sharpness/overscan/fullscreen mode/monitor.
- **No release packaging or uninstaller:** no Start menu shortcut, icon, version
  resource, installer, or log viewer. Build output exe is ignored; release
  needs reproducible portable and installer artifacts with checksums and a
  guard that rejects game files.
- **No crash/log/crash-report flow:** `ps2run` logs should be surfaced from the
  launcher or written to a known `logs/` folder for bug reports.
- **Controller support in launcher untested on hardware:** test Xbox,
  DualSense/DualShock (XInput vs SDL mapping), hot-plug, and keyboard/mouse
  focus behavior; document how to open the game's Options with a controller.
- **Art and trademarks:** art panel currently uses a game screenshot committed
  under `docs/screenshots/`; verify the owner accepts distributing that capture
  in the repo (it is game art), or load art only from the player's own disc or
  user-supplied file.

## 6. PC Settings and menus

### What exists

- In-game original Options pages explored and documented: Controller Settings,
  Sound Settings, Language Selection, Load & Save, Pause Menu.
- F1 host overlay rebranded `PC SETTINGS` with System / Display / Controls
  groupings and existing quick-save/load, scale, look, sharpness, overscan,
  fullscreen, show/change keys.
- **Not present:** a `PC SETTINGS` tile inside the game's own Options menu with
  Display, Graphics, Performance, Audio, Controls, Buttons and keys, System
  pages drawn by the game itself.

### Required steps

1. **Hook the real Options screen:** identify the Options tile menu
   input/draw code in the recompiled game, add a `PC SETTINGS` tile with the
   game's own fonts/icons/highlight/prompts, and route it to pages using the
   game's own row/button rendering (the observed sub-pages use a
   header strip + label column + segmented option buttons +
   `DEFAULT/OK/CANCEL` footer). This is the core missing requirement.
2. **Reuse game assets at run time:** load page textures/fonts from the player's
   copy; prove glyph coverage for every character used in every language
   (English/Japanese menus and future PC labels) before shipping.
3. **Isolation:** store PC settings only in our own file; never write them to
   the game's memory-card save or game config. Add a regression test that
   diffs the memory card before/after changing PC settings.
4. **Input model:** controller, keyboard and mouse with left-click confirm,
   right-click back, active-device-specific prompts; ensure a rebinding press
   is captured and does not also activate/close the menu; test scroll,
   greyed-out rows, reset-to-default and restart notices.
5. **Fill all pages:** Display (resolution/mode/monitor/vsync/aspect/UI
   sharpness), Graphics (render scale/auto, filtering, widescreen, effects),
   Performance (frame limit/telemetry/auto-scale), Audio (master/BGM/SE/voice,
   output device), Controls (keyboard/pad bindings, deadzone, pointer),
   Buttons and keys (rebinding UI), System (about/report/log path/reset/quit).
6. **Decide overlay vs game-drawn:** keep the F1 overlay as a developer
   fallback, but remove it from the player-facing claim until either replaced
   by game-drawn pages or explicitly accepted by the owner as a temporary
   implementation.

## 7. Saving, loading and story reliability

- Verified on scratch card: save slot `01` write → `Saving complete.`;
  load slot `01` → `Loading complete.`; Pause Menu opens during the first
  brawl.
- Open: the `Loading complete.` test returned to the Options screen after
  loading; it did **not** yet demonstrate that the loaded save resumes in-story
  gameplay (the scripted run did not continue past the load). Add a test that
  loads the saved slot from the title `LOAD GAME` path and verifies the
  gameplay scene by screenshot.
- Only slot `01` and one save area were exercised; test all visible slots,
  overwrite confirmation, card absent, card unformatted, card full, two cards,
  card removal while in menus, and save during a later story chapter.
- `bouncer.ps2` is auto-created by `tools/build.sh`; document that enabling
  checksum/ECC checks (`scripts/mcformat.py check`) and card backups is a
  release requirement.
- Story Mode was verified through the scripted opening to the first brawl, not
  through a chapter, boss, or credits. Full story progression is still
  unproven.

## 8. Prioritized roadmap

### P0 — required before calling this "fully native, modern resolution, 60 fps"

1. Agree on strict "fully native" definition and schedule replacing/retaining
   GS compute, IOP interpreter, SPU2/IPU models and fallback VU paths.
2. Add benchmark harness + real-time frame-time baseline; make 60 fps at 1080p
   and a documented minimum GPU a measured gate. (No current evidence.)
3. Move graphics toward native GPU rendering: evaluate/enable `PS2_GPU_HW` and
   execute a D3D12-native renderer plan; compile all reached VU programs AOT.
4. Implement true display/windowing: DPI-aware launcher, borderless/resizable,
   monitor/refresh selection, unified settings store, 1x-4x/auto scale and
   output-resolution presentation; fix launcher-vs-quick-menu conflict.
5. Verify 16:9 widescreen for gameplay, HUD, menus and FMVs; add ultra-wide
   and 4K acceptance tests.
6. Add release packaging + one-click player build flow + CI/tracked-file guard.

### P1 — required for the original feature request

7. Implement `PC SETTINGS` inside the game's own Options menu with all seven
   categories and game-drawn pages, input-device prompts, rebinding,
   sliders/choices/greyed rows/reset/scrolling, and save isolation tests.
8. Verify story save/load resume-in-gameplay, all save slots, failure cases,
   and a longer real-time playthrough (audio + video + input).
9. Verify audio output (BGM/SE/voice), memory-card writes in real time, and
   controller/keyboard/mouse prompts in every menu.
10. Replace game-screenshot launcher art with either owner-approved art or
    on-disc/runtime-loaded art; test launcher gamepad navigation on hardware.

### P2 — polish

11. Add performance/telemetry/log viewer and crash reporting in the launcher.
12. Add HDR/VRR/high-refresh presentation only after 60 fps base is stable.
13. Add automated visual regression for all menus and key gameplay scenes,
    plus a clean-clone build verification job.

## 9. How this review was produced

- Inspected tracked files, git history, `.gitignore`, `.gitmodules`,
  `tools/build.sh`, `hub/build.sh`, `hub/launcher.cpp`,
  `patches/0001-pc-settings-overlay.patch` and `docs/FINDINGS.md`.
- Inspected the pinned `ps2-native-recomp` README, `host/quickmenu.*`,
  `host/window.cpp` settings/environment references, runtime source layout
  (`runtime/src/gs/**`, `runtime/src/iop/*`, `vu_*`, `ipu`) and CI/readme
  limitations.
- Relied on the repository's scripted-run evidence in `docs/FINDINGS.md` for
  the verified screens, pause menu, save/load and launcher; no new real-time
  performance capture or full-story playthrough was performed for this review.
