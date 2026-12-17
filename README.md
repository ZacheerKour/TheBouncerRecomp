# The Bouncer — Recompiled

A native Windows port of *The Bouncer* (PlayStation 2, USA, SLUS-20069), built
by static recompilation of the game's MIPS R5900 code to C++ on
[ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp).

This repository contains **no game code, no game data and no BIOS**. The
recompiled C++ and built game program are generated on your own machine from
**your own disc** and are ignored by git.

> Status (2026-12-15): playable early build. The port builds from the retail
> disc, boots natively (Direct3D 12 / Vulkan), reaches the title, main menu,
> the game's own OPTIONS pages, starts Story Mode, reaches gameplay, opens the
> Pause Menu, and saves/loads through the game's memory-card flow on a scratch
> card. The custom launcher (`TheBouncerRecomp.exe`) is built. PC Settings
> inside the game's own Options menu is **not** implemented yet; only the
> host-drawn F1 overlay exists. See [docs/FINDINGS.md](docs/FINDINGS.md) and
> the gate table in [docs/PORT_GOALS.md](docs/PORT_GOALS.md).
>
> All gameplay checks so far are **scripted pad runs**, not a human
> play-through. Real-time 60 fps pacing, audio quality and a clean-clone build
> are still open gates.

## Requirements

- Windows 10/11 x64, Git for Windows, Python 3
- A graphics card with Direct3D 12 or Vulkan
- Your own copy of *The Bouncer* (USA, SLUS-20069) as an `.iso` (or `.zip`/`.7z`
  holding an `.iso`). The disc is never copied into this repository.
- Disk space: about 3 GB for the disc image and local build output.

The toolkit's Windows build tools (LLVM-MinGW, CMake, Ninja, ccache, Python,
BusyBox) download once into `ps2-native-recomp/tools/portable` the first time
you build.

## Build and play

The easiest route is to double-click **`Play.cmd`** in the repository root.
On the first run it opens a file picker for your own disc (`.iso`, `.zip` or
`.7z`), gets the build tools and builds the launcher in a console window; the
launcher then builds the game from your disc and shows how far it is. Later runs
open the launcher directly. You can also drag a disc onto `Play.cmd` or run
`Play.cmd --rebuild <disc>`.

The same build from Git Bash in the repository root:

```bash
bash tools/build.sh "/c/path/to/your/Bouncer, The (USA) (En,Ja).iso"
```

`tools/build.sh`:

1. fetches the pinned `ps2-native-recomp` submodule and applies this project's
   changes from `patches/` (`tools/patch_kit.sh`). Run it again after an update:
   your memory card and `keys.ini` stay, and edits found in the submodule are
   kept in a `git stash` there;
2. runs the toolkit setup and translates the game's code from your disc into
   C++ (anything the first pass did not see is translated on first use and
   cached for next time);
3. builds the native runner `ps2-native-recomp/build/native-bouncer/ps2run.exe`
   and the launcher `TheBouncerRecomp.exe`.

`Play.cmd` does the same in two parts, the second one inside the launcher (its
messages go to `build/setup.log`). Requirements:
Git Bash, Python 3, and your own disc. The build takes a while on the first
run while the portable toolchain is downloaded and the game is translated.

For quick development without the launcher, the built game runs directly:

```bash
cd ps2-native-recomp
./build/native-bouncer/ps2run.exe games/bouncer/disc/SLUS_200.69 \
  --disc games/bouncer/disc.iso --window --game-dir games/bouncer \
  --memcard games/bouncer/bouncer.ps2
```

## Controls

Default keyboard and mouse bindings (from `games/bouncer/keys.ini`, editable
in that file or through the F1 overlay's Controls page):

| Action | Default |
|---|---|
| D-pad | Arrow keys |
| Left stick | `W` `A` `S` `D` |
| Right stick | `I` `J` `K` `L` |
| Cross / Circle / Square / Triangle | `Space` or `Enter` / `E` or Middle Mouse / Left Mouse / Right Mouse |
| L1 / R1 / L2 / R2 | `Left Shift` or Mouse X2 / `F` / `Q` / `R` |
| L3 / R3 | `X` / `C` |
| Start / Select | `Esc` (on the title `Enter` too) / `Tab` or `Backspace` |
| Fullscreen | `F11` (also in the launcher) |
| Quick menu (interim PC Settings overlay) | `F1`; on a controller hold Select then Start |
| Picture look | `F2` |
| Quick save / Quick load | `F5` / `F8` |

The launcher supports mouse, arrow keys, Enter, `S` (settings), Esc and XInput
gamepads (D-pad, A, B). Gamepad navigation in the launcher was compiled but
has not been exercised with a physical pad yet.

## Settings and performance

- Launcher `SETTINGS`: Fullscreen, Aspect ratio (4:3 or native 16:9), **Output upscaler**
  (Off / Auto / Spatial FSR-style / Sharp cubic), and internal render scale
  **Auto** (default: starts at 2x, precompiles 2x/1x, steps down to 1x only
  if sustained frames miss 60, i.e. 20 of the last 30, and tries 2x again
  after 30 seconds) or fixed 1x–4x. These
  are saved in `launcher.ini`; the
  resolution and upscaler choices are also written to
  `games/bouncer/keys.ini` (`scale`, `upscaler`), which the runtime uses as
  the source of truth. `PS2_UPSCALER` and `PS2_WINDOW_SIZE=WxH` are developer
  overrides for tests. Fixed 4x is available but still below 60 fps on the
  reference RTX 4070 SUPER.
- F1 overlay: interim **PC SETTINGS** grouping for System, Display and Controls
  rows (resolution, picture look, 2D text sharpness, overscan, fullscreen,
  keys, quick save/load, quit). It is host-drawn over the paused game, **not**
  drawn by the game's own menu engine.
- 60 fps: not yet passed as a gate. Auto/1x/2x hold 60 fps on the reference
  RTX 4070 SUPER in the measured first brawl, but a later fight (train roof) runs
  at about 50 fps; fixed 4x is still below 60. No
  60 fps patch or interpolation is enabled. Measurements are in
  [docs/PERF_BASELINE.md](docs/PERF_BASELINE.md) and
  [docs/PORT_GOALS.md](docs/PORT_GOALS.md).
- Native upscaling: first slice exists — separate `upscaler` setting
  (Off/Auto/Spatial/Sharp) in launcher and F1 overlay, and an
  edge-directed (FSR 1 style) present pass; 1080p/1440p/3440x1440/4K state tests hold
  60 fps on the reference GPU. The choices were compared in pictures of the
  window at these sizes; see [docs/UPSCALING_PLAN.md](docs/UPSCALING_PLAN.md)
  (G6).
- Aspect ratio 16:9 is native: the scene shows more at both sides, the fight
  HUD sits at the edges, and text and menus keep their shape. Movies and
  full-screen menus stay 4:3 with bars. The default is 4:3
  ([docs/WIDESCREEN.md](docs/WIDESCREEN.md)).

## Saves

- The game's own memory-card file is `ps2-native-recomp/games/bouncer/bouncer.ps2`
  (8 MB, created formatted by `tools/build.sh` if missing). It is scratch/test
  data and ignored by git.
- Tested flow: at the post-battle story Save screen (`SAVE` / `CONTINUE`),
  save to `SLOT 1` / save area `01` -> `Saving complete.`; quit, restart,
  then Story Mode -> `LOAD GAME` -> `SLOT 1` -> `01` -> `YES` ->
  `Loading complete.` resumes the bar story scene (scripted, 2026-12-16).
  A save made from the main-menu Options screen (including the old
  `testcard.ps2`) shows `Not Applicable` in Story Mode `LOAD GAME`; use a
  save made at the post-battle Save screen to continue playing.
- When started from the launcher, `bouncer.ps2` is copied before launch and
  after exit to `saves-backup/` (newest 30 kept); direct `ps2run` runs do not
  back up the card.

## Known issues and reporting

Known issues are tracked honestly in [docs/PORT_GOALS.md](docs/PORT_GOALS.md)
and [docs/FINDINGS.md](docs/FINDINGS.md). The main ones are:

- PC Settings is reachable from the game's own Options screen (new
  `PC SETTINGS` tile in the lower-left of the Options page) and from the F1
  overlay. The game draws the tile and the Display, Graphics, Performance,
  Audio, Controls, Buttons and Keys (rebinding) and System pages, and takes the
  mouse; the pause menu entry is not made yet.
- `Play.cmd` and the launcher have been run from a clean clone in a path with a
  space, an accent and an apostrophe by a script, not by a person yet. The
  download of the build tools shows its progress only in the console.
- Fixed 4x remains below 60 fps (Auto/1x/2x hold 60 on the reference GPU);
  audio output, a clean-clone build and a long human play session are still
  unverified. Scripted story save-resume passes, but no person has played yet.
- Native output upscaling (separate output resolution/upscaler, spatial
  FSR1/NIS-style pass, 720p-4K/ultrawide matrix) is planned but not yet
  implemented; see [docs/UPSCALING_PLAN.md](docs/UPSCALING_PLAN.md) and gate G6
  in [docs/PORT_GOALS.md](docs/PORT_GOALS.md).
- The source history still contains one old documentation path with the
  developer's Windows user name; rewriting history needs owner approval
  before any public push.

For a bug report, use the GitHub issue templates and attach the newest log
from `ps2-native-recomp/games/bouncer/logs/` plus your GPU, driver, Windows
version, renderer and settings. Do not attach the disc image, BIOS, game
executable or memory card.

## Screenshots and game art

`docs/screenshots/` contains gameplay captures taken from the developer's own
disc for documentation. They are game art, not original project code, and are
**not** covered by the MIT licence; replace or remove them if you redistribute
the repository without permission to show that art. The launcher can use a
player-supplied `launcher-art.png` beside the executable, otherwise it falls
back to `docs/screenshots/title-main-menu.png`.

## How this project is organised

- `ps2-native-recomp/` — pinned toolkit submodule (MIT). Its `games/bouncer/`,
  `generated/bouncer/`, `build/`, `tools/` and `third_party/` folders stay
  local (git-ignored).
- `patches/` — our changes to the toolkit, applied by `tools/patch_kit.sh`.
- `hub/` — the launcher source (`launcher.cpp`, `build.sh`).
- `docs/` — reverse-engineering, performance and gate records, playtest pack
  and screenshots.
- `tools/` — build, test (`devtest.py`), benchmark, report and repository-guard scripts.
- `.github/` — CI and issue templates.

## Why ps2-native-recomp

Before starting, the existing PS2 recompilation projects were checked
(see [THIRD_PARTY.md](THIRD_PARTY.md)). A direct PS2Recomp bring-up was tried
first; a field test with ps2-native-recomp booted The Bouncer to the title and
the in-game OPTIONS screen out of the box on this machine, so the project is
based on it.

## Legal

*The Bouncer* is a trademark of its owners. This project is not affiliated with
or endorsed by Square Enix, DreamFactory, Sony, or the authors of
ps2-native-recomp. It is a free, non-commercial fan project for people who own
the game. Our own code is MIT licensed (see `LICENSE`); see
[THIRD_PARTY.md](THIRD_PARTY.md) for separate components. Game images in
`docs/screenshots/` are excluded from the MIT licence.
