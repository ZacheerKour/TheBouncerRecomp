# The Bouncer — Recompiled

A native Windows port of *The Bouncer* (PlayStation 2, USA, SLUS-20069), built
by static recompilation of the game's MIPS R5900 code to C++ on
[ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp).

This repository contains **no game code, no game data and no BIOS**. The
recompiled C++ and built game program are generated on your own machine from
**your own disc** and are ignored by git.

> Status: playable early build. The port builds from the retail disc, boots
> natively (Direct3D 12 / Vulkan), reaches the title, main menu, the game's
> own OPTIONS pages, starts Story Mode, reaches gameplay, opens the Pause
> Menu, and saves/loads through the game's memory-card flow on a scratch card.
> The custom launcher (`TheBouncerRecomp.exe`) is built. PC Settings inside the
> game's Options menu is not implemented yet. See
> [docs/FINDINGS.md](docs/FINDINGS.md).

## Requirements

- Windows 10/11 x64, Git for Windows, Python 3
- A graphics card with Direct3D 12 or Vulkan
- Your own copy of *The Bouncer* (USA, SLUS-20069) as an `.iso` (or `.zip`/`.7z`
  holding an `.iso`). The disc is never copied into this repository.

The toolkit's Windows build tools (LLVM-MinGW, CMake, Ninja, ccache, Python,
BusyBox) download once into `ps2-native-recomp/tools/portable` the first time
you build.

## Build and play

From Git Bash in the repository root:

```bash
git submodule update --init ps2-native-recomp
bash tools/build.sh "/c/path/to/your/Bouncer, The (USA) (En,Ja).iso"
```

`tools/build.sh`:

1. applies this project's changes from `patches/` on top of the pinned
   `ps2-native-recomp` submodule;
2. runs the toolkit setup and translates the game's code from your disc into
   C++ (anything the first pass did not see is translated on first use and
   cached for next time);
3. builds the native runner `ps2-native-recomp/build/native-bouncer/ps2run.exe`
   and the launcher.

For quick development without the launcher, the built game runs directly:

```bash
cd ps2-native-recomp
./build/native-bouncer/ps2run.exe games/bouncer/disc/SLUS_200.69 \
  --disc games/bouncer/disc.iso --window --game-dir games/bouncer \
  --memcard games/bouncer/bouncer.ps2
```

## How this project is organised

- `ps2-native-recomp/` — pinned toolkit submodule (MIT). Its `games/bouncer/`,
  `generated/bouncer/`, `build/`, `tools/` and `third_party/` folders stay
  local (git-ignored).
- `patches/` — our changes to the toolkit, applied by `tools/build.sh`.
- `src/` — our game-specific code (launcher integration, PC Settings overlay).
- `docs/` — reverse-engineering and options-menu notes, screenshots and
  design records.
- `tools/` — build and test scripts.
- `bouncer-options/` — runtime patches/pnach data added for PC options.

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
[THIRD_PARTY.md](THIRD_PARTY.md) for separate components.
