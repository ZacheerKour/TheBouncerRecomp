# Third-party components and prior art

This repository's own code is MIT licensed (see `LICENSE`). It builds on
separate open-source projects and learned its structure from existing PS2
recompilation projects; none of their game data is included here.

## Runtime and recompiler

- [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) by
  exoteric33 and Samir Nuri (MIT): the universal PS2 static recompiler and
  native runtime used as the `ps2-native-recomp/` submodule (pinned commit in
  the git tree). It began as
  [ps2-web-recomp](https://github.com/snuri00/ps2-web-recomp) (MIT).
- It downloads/builds its own dependencies under their licences: SDL2 (zlib),
  wgpu-native (MIT/Apache-2.0), DXC (MIT), LLVM-MinGW (Apache-2.0 with LLVM
  exceptions), CMake, Ninja, Python and ccache.

## PS2 recompilation projects checked before starting

These were reviewed for structure, build scripts, launcher patterns and
in-game PC settings approaches. No code or game data from them is included
unless credited below.

- [jcoker85/MC2Recomp](https://github.com/jcoker85/MC2Recomp) (MIT): a
  game-specific repository on ps2-native-recomp, with a native launcher hub.
- [joaodvalexandre/wushi-recomp](https://github.com/joaodvalexandre/wushi-recomp)
  (GPL-3.0, based on PS2Recomp): launcher, settings and patch pipeline.
- [KevinL50-sysadmin/F1-06-PC](https://github.com/KevinL50-sysadmin/F1-06-PC)
  (GPL-3.0): reference for PC option pages living inside the game's own menus.
- [TheBozos/TMB_Recomp](https://github.com/TheBozos/TMB_Recomp) and
  [victor-takai/rogue-galaxy-recomp](https://github.com/victor-takai/rogue-galaxy-recomp):
  reference for launcher and packaging layout.
- [ran-j/PS2Recomp](https://github.com/ran-j/PS2Recomp) (GPL-3.0): the
  function-level PS2 static recompiler; an earlier direct attempt used it.
  The Bouncer booted to the title screen and Options menu with
  ps2-native-recomp's universal runtime, so that is the base kept here.
