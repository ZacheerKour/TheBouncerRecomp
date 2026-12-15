# The Bouncer — bring-up and Options menu findings

Date started: 2026-12-15
Status: the port builds from the retail USA disc and boots natively to the
title screen, main menu and the game's own OPTIONS screen. PC Settings pages
and the launcher are not implemented yet.

## The disc

- Input zip: (the developer's own disc copy)
- Contains one ISO: `Bouncer, The (USA) (En,Ja).iso` (2,550,333,440 bytes, PS2
  DVD image). Working copy: `disc/Bouncer, The (USA) (En,Ja).iso`.
- `SYSTEM.CNF`: `BOOT2 = cdrom0:\SLUS_200.69;1`, `VER = 1.00`, `VMODE = NTSC`.
- Boot ELF: `SLUS_200.69`, 2,770,924 bytes, MIPS R5900 little-endian, entry
  `0x00100008`, one load segment at `0x00100000`, stripped (no `.symtab`).
- PCSX2 patch-file CRC suffix for this executable: `FEE23E8F`.
- Large archive: `BOUNCER.BIN`, 859,967,488 bytes. It must be read from the
  disc at run time; it is never committed.

## Areas already visible in the running port

Screenshots in `docs/screenshots/` are 640x448 captures from the native port
on the developer's own disc copy.

| Screen | What is on it |
|---|---|
| Boot / opening | Square Electronic Arts, Square, DreamFactory logos, then the opening movie montage |
| Title | `Press START button`, The Bouncer logo, copyright line |
| Main menu (`title-main-menu.png`) | City/airship background; right-hand vertical list: `STORY MODE`, `VERSUS MODE`, `SURVIVAL MODE`, `OPTIONS` |
| Options (`options-menu.png`) | Header `OPTIONS` top-left; 2x2 tiles: `CONTROLLER SETTINGS` (gamepad icon), `LOAD & SAVE` (memory-card icon), `SOUND SETTINGS` (speaker icon), `LANGUAGE SELECTION` (`En/Jp` icon); `EXIT` button lower right; prompt bar `× : Confirm   △ : Exit` |
| Controller Settings (`controller-settings.png`) | Header `OPTIONS` + `CONTROLLER SETTINGS` + gamepad icon; one row `Controller` with choices `1 2 3 4` (choice 1 highlighted); `EXIT` button; prompt bar `× : Confirm   △ : Exit` |
| Sound Settings (`sound-settings.png`) | Header `OPTIONS` + `SOUND SETTINGS` + speaker icon; rows `Sound Mode` (`Stereo` / `Monaural`) and `5.1 Channel / Dolby Digital` (`Off` / `On(Selected movies only)`), selected values framed; bottom buttons `DEFAULT`, `OK`, `CANCEL`; prompt bar `× : Confirm   △ : Cancel` |
| Language Selection (`language-selection.png`) | Header `OPTIONS` + `LANGUAGE SELECTION` + `En/Jp` icon; rows `Subtitles` (`English` / `Japanese` / `Off`), `Dialog` (`English` / `Japanese`), `Menus` (`English` / `Japanese`); bottom buttons `DEFAULT`, `OK`, `CANCEL`; same prompt bar |

Options sub-page layout pattern: a dark header strip with the bold grey `OPTIONS`
title at the left and the page name plus a matching icon at the right; below it
a row-label column and a wider column of segmented option buttons with a
brighter border on the chosen value. Toggle/choice pages end with a
`DEFAULT | OK | CANCEL` button row and `× : Confirm   △ : Cancel` in the prompt
bar. `OPTIONS` uses a blocky all-caps face for headers and tile labels, and a
softer mixed-case face for row labels and option values. Exact glyph coverage
and the VRAM font pages still need to be dumped and checked.

Observed input/timing notes (development build, scripted pad):

- The title accepts START only after its fade-in has settled; a press during
  the fade or the opening movie is ignored. START at about frame 3200 opened
  the main menu by frame 3400 (60 Hz frames from the scripted run).
- On the main menu, three DOWN presses move from `STORY MODE` to `OPTIONS`;
  Cross opens the Options screen.
- The Options screen highlights `CONTROLLER SETTINGS` first, with a brighter
  border. The bottom prompt bar uses PlayStation glyphs with this pad setup.

These observations are from scripted-input screenshots, not a human
play-through. The rest of the Options sub-pages and the pause menu are still
to be explored.

## How the game builds its Options menu (static evidence so far)

1. The menu is implemented in the main ELF, not as plain data-only UI. The
   ELF's read-only data contains the C++ class name `MenuObj`
   (`OBJNEW(MenuObj)`) and the script-facing menu API strings:
   `_MENU.load_title`, `_MENU.load_option`, `_MENU.load_batsel`,
   `_MENU.set_title`, `_MENU.set_bpex`, `_MENU.set_stchsel`,
   `_MENU.set_logo1`, `_MENU.set_logo2`, `_MENU.set_mdsel`,
   `_MENU.set_start_mcchk`, `_MENU.set_name_entry`, `_MENU.reset`,
   `_MENU.start`, `_MENU.dispose`, `_MENU.get_menu_status`,
   `_MENU.get_last_menu_status`, `_MENU.is_loaded`, `_MENU.bpsave_off`,
   `_MENU.get_pad_off`, `_MENU.get_pad_now`, `_MENU.set_nowload`,
   `_MENU.ascii_reload`.
   File offsets in `SLUS_200.69`: script API block around `0x27a0d0`;
   menu-related strings around `0x27e958`.

2. `BOUNCER.BIN` starts with a header that indexes 102 small script/code `.bin`
   files (offsets at `0x0c`, names at `0x998`) and 148 layout/resource files
   (148 names from `0x1a50`, indexed by an offset table at `0x17fc`).
   Among the 148 resources:

   | Index | Resource |
   |---|---|
   | 127 | `op_pnl.ltx` |
   | 128 | `option.ltx` |
   | 129 | `option2.ltx` |
   | 130 | `panel.ltx` |
   | 121 | `logo.ltx` |
   | 140 | `title.ltx` |

   The 102 script files include `TITLE.bin`, `BOOT.bin`, `script.bin`,
   `allbin.bin`, `story.bin` and `battle.bin`. The script files are custom
   bytecode, not text.

3. Working hypothesis: the Options screen is built by the `MenuObj` / `_MENU`
   scripted-menu subsystem loading the `option.ltx` / `option2.ltx` layouts and
   the `op_pnl.ltx` panel resource. The `.ltx` resource area and the exact
   per-frame draw/input functions have not been decoded yet.

4. Ghidra 12.1.4 with the EmotionEngine Reloaded extension was run headless on
   `SLUS_200.69`; it exported 6,090 functions plus 9,117 executable labels to
   `work/functions.csv` (local, not committed). The built-in `ps2_analyzer`
   exported 7,450 functions and a config with 216 runtime-handled stubs.

## What was tried before choosing the base

- A direct PS2Recomp bring-up was attempted: `ps2_analyzer` found 7,450
  functions and `ps2_recomp` successfully recompiled 7,295 functions (2.8 MB
  ELF) with 216 stubs. The runtime/wasm bring-up needed per-game patches and
  had not booted the game when it was checked.
- Existing PS2 recomp repositories were reviewed instead
  (see `../THIRD_PARTY.md`). A scratch build with
  `exoteric33/ps2-native-recomp` compiled the same ELF into 131 code units,
  built the native runner with Direct3D 12 on an RTX 4070 SUPER, and ran
  3,600 headless frames with zero new entry points needed. The title screen
  was reached on the first round, and the Options screen with scripted input.
  The project is therefore based on ps2-native-recomp (MIT).

## Still open

- Decode where the Options tile menu lives and how it draws text/icons; find
  hook points for adding PC Settings without writing into the game's save or
  config data.
- Explore Controller Settings, Sound Settings, Language Selection, Load & Save
  and the pause menu in the running port.
- Build the in-game PC Settings pages (Display, Graphics, Performance, Audio,
  Controls, Buttons and keys, System) with on/off, choices, sliders, section
  headers, greyed-out rows, long scrolling lists, reset, and rebinding.
- Launcher with game art, disc detection and settings; modern-resolution and
  window options; keyboard, mouse and gamepad; tests on a copy of the disc and
  memory card.
