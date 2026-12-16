# The Bouncer — bring-up and Options menu findings

Date started: 2026-12-15
Status: the port builds from the retail USA disc and boots natively to the
title screen, main menu and the game's own OPTIONS screen. PC Settings pages
and the launcher are not implemented yet.

## The disc

- Input archive: the developer's own `Bouncer The (USA) (EnJa).zip` in their
  Downloads folder (not tracked).
- Contains one ISO: `Bouncer, The (USA) (En,Ja).iso` (2,550,333,440 bytes, PS2
  DVD image). Local working copy: `disc/Bouncer, The (USA) (En,Ja).iso`
  (ignored by git).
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

## Story mode, pause menu, saving and launcher (verified on the native port)

All checks below are scripted pad runs on the developer's own disc copy with a
scratch memory card, not a human play-through.

| Check | Evidence |
|---|---|
| Main menu to Story Mode | START on the title -> main menu; Cross on `STORY MODE` opens a sub-menu with `NEW GAME`, `LOAD GAME`, `EXTRA GAME`, `EXIT` and a description box (`story-mode-menu.png`) |
| New Game | Cross on `NEW GAME` starts the opening news broadcast and cut-scenes; frames ~4800-25000 show DFBC news, satellite briefing, Mikado briefing, Sion arriving at the bar |
| Gameplay reached | By frame ~28000 the 3D bar brawl is running with the party HUD (Sion / Volt / Kou) (`story-gameplay.png`) |
| Pause menu | START during gameplay at frame 29000 opens the Pause Menu over the dimmed game (`pause-menu.png`): red-bordered window, title `PAUSE`, label `MENU`, tiles `STATUS`, `TITLE SCREEN`, `EXTRA SKILLS`, `EXIT`; description box (`STAGE OF FAR: Defeat all enemies.`); prompt `START button : Exit` |
| Save | Options > `LOAD & SAVE` > `SAVE` > `SLOT 1` > save area `01` writes the card and shows `Saving complete.` with slot 01 populated, character icons, Play Time and Clear count (`save-complete.png`). Runtime log: `card use so far: 397 page reads, 1030 page writes, 88 block erases`; the card file's mtime changed |
| Load | Choosing `LOAD` with an empty formatted card reports `No save data for this title exists on the selected memory card(8MB)(for PlayStation 2)!` under `MEMORY CARD slot 1` |
| Load saved slot | With slot 01 from the save test on the card: `LOAD` > `SLOT 1` > slot `01` > confirmation prompt (Left to `YES`, Cross) shows `Loading complete.` and returns to the Options screen (`load-complete.png`). An empty card instead reports `No save data for this title exists...` |
| Launcher | `TheBouncerRecomp.exe` (Win32 + GDI+): game-art panel from the title/main-menu capture, `PLAY`, `SETTINGS`, `QUIT`, disc path and memory-card status, settings for Fullscreen / Widescreen 16:9 / 1x-2x-3x resolution saved in `launcher.ini` (`launcher.png`) |

Notes for input timing: the title screen ignores START during its fade-in; the
main menu opens after START is pressed once it is fully shown. `LOAD & SAVE`
starts with `LOAD` focused; `SAVE` is one Right press away. A formatted 8 MB
card is needed before saving; the launcher/build creates
`games/bouncer/bouncer.ps2` with the toolkit's `mcformat.py`.

The launcher is per-monitor DPI aware (v2) and exposes 1x/2x/3x/4x internal
scale matching the runtime's 1..4 range; it uses the title/main-menu capture checked in under
`docs/screenshots/title-main-menu.png` as its art panel (or `launcher-art.png`
beside the exe if supplied). It launches `ps2-native-recomp`'s `ps2run.exe`
with the disc, `--window`/`--fullscreen`, `--widescreen` and the shared memory
card path, and clears any inherited `PS2_SCALE` (resolution lives in
`keys.ini`). It validates the picked ISO by reading `SYSTEM.CNF` and checking
for `SLUS_200.69`; `Play.cmd` provides the one-file first-run build wrapper.
`TheBouncerRecomp.exe --selftest selftest.txt` tests the disc validator with a
synthetic ISO and passes (`selftest ok`); `--check-disc` against the retail
working image returns `Verified: The Bouncer (USA), SLUS-20069.`.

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

## PC Settings overlay (interim)

- The toolkit's in-game F1 panel is now rebranded and grouped as **PC SETTINGS**
  (`patches/0001-pc-settings-overlay.patch`), with rows grouped under System
  (Resume, Quick save, Quick load, Quit), Display (Picture look, Resolution,
  Text and menus, Overscan crop, Full screen) and Controls (Show keys,
  Change keys). It is a host-drawn overlay painted over the game picture while
  the game waits; it is **not** drawn by the game's own menu engine yet.
- `tools/build.sh` now applies every `patches/*.patch` to the submodule.
- Verified only that the toolkit rebuilds cleanly and the exploration round
  still reaches the end (`work/port_overlay.log`). The overlay's new labels
  have not yet been screenshot-tested in a window run.

## PC SETTINGS entry in the game's own Options screen (2026-12-16)

- `patches/0004-pc-settings-in-options.patch` adds a host-drawn game-styled
  **PC SETTINGS** tile to the empty lower-left of the game's Options top page
  (640x448 rect x 32..320, y 256..336). The game itself still draws its four
  original tiles; the tile is laid over the present pass.
- Screen detection uses the game's menu-state globals found from save-state
  diffs (`work/g2_*.state`): `0x391308` is the screen id (`4` on Options,
  `0` main menu/title menu, `1` load list, `-1` gameplay/title), `0x391318` is
  the Options sub-page (`-1` top page, `0` Controller, `1` Sound, `2` Load &
  Save, `3` Language) and `0x390fb0` is the highlighted tile on the top page
  (`0` top-left, `1` bottom-left, `2` top-right, `3` bottom-right).
- `runtime/src/system.cpp` filters port-1 pad input in `set_pad_buttons`:
  Down from the bottom row (`1` or `3`) moves focus to the extra tile and is
  swallowed; while focused, Up/Back returns to the game's row, Cross/Start
  raises a window-thread request, and game buttons are swallowed until then.
  The window thread watches the request/state and opens the existing PC
  SETTINGS page through `open_menu`; closing the page paints the tile again.
- Verified in a windowed run from `work/g2_opt.state` (frame 5100, Options
  top) with scripted presses: Down 5200 moved the game to Sound Settings,
  Down 5400 focused the PC SETTINGS tile, Cross 5900 opened the page; log:
  `[menu] the quick menu opens (PC SETTINGS from the game Options) at frame
  5900; the game waits`. Local screenshots: `work/g2_window_shots2/tile_focused.png`
  (Options page with focused PC SETTINGS tile) and
  `work/g2_window_shots2/menu_open.png` (opens
  PC SETTINGS: System/Display/Controls rows). Not yet a game-engine-drawn
  page, no mouse click on the tile, and full category/isolation tests remain.

## Still open

- PC Settings is reachable from the game's own Options screen through the
  host-drawn `PC SETTINGS` tile (2026-12-16, patch 0004), and from the F1
  overlay fallback, but the page itself is still host-drawn (not the game's
  MenuObj/font/panel renderer); a real game-engine-drawn entry and the full
  category list remain open.
- Controller Settings, Sound Settings, Language Selection, Load & Save and the
  Pause Menu have been observed; their deeper sub-pages and rebinding flows
  have not all been exercised.
- The launcher supports mouse, keyboard (arrows, Enter, S, Esc) and XInput
  gamepad navigation (D-pad, A, B); gamepad navigation was compiled in but not
  exercised with a physical pad in this session. It assumes the game has
  already been built with `tools/build.sh`; `PLAY` launches `ps2run.exe`.
- No tests yet for the game's own config/save isolation against PC Settings,
  because PC Settings does not exist yet. The memory-card save flow above is
  the game's original save path and was verified only on a scratch card.
- **Save-resume completed by script (2026-12-16).** `testcard.ps2` slot 01
  (`Play Time 0:02`) is a save written from the main-menu Options screen
  before story progress existed: Title > STORY MODE > LOAD GAME shows it as
  `Not Applicable` and Cross is ignored (Down and Triangle do respond), while
  Options > LOAD & SAVE > LOAD still reaches `Loading complete.`. A real Story
  save was made from the post-battle flow: from `work/g1_brawl.state`, Square
  attacks every 50 frames from 28700-33700 cleared the first brawl; Points
  Exchange appeared (frame ~34000), Left + Cross on OK opened the story Save
  screen showing Current Data `Play Time 0:06`, `Bar - "Fate"` (frame 34500);
  on a freshly formatted scratch card, Left + Cross on SAVE, Cross on SLOT 1,
  Cross on save area 01, then Left + Cross on the format-YES prompt (the state
  carried the old card's unformatted marker) gave `Saving complete.` and slot
  01 with icons, `Play Time 0:07`, `Bar - "Fate"` (frames 38200-41400). Card
  file `g4_fmt21.ps2` hash `F4AF1862AE85C1C864EC8F347331671AE80F16C269BF5A8760BD0E2C244F38D7`;
  runtime log showed 2734 page reads, 1362 page writes, 131 block erases.
  **Quit and resume:** copied that card to `g4_resume_story3.ps2`, booted a
  new process with no state, script: START 3500, Cross 4200 (Story sub-menu),
  Down 4550 (LOAD GAME), Cross 4900 (slot select), Cross 5200 (SLOT 1). At
  frame 6600 slot 01 lists icons, `Play Time 0:07`, `Bar - "Fate"`; Cross
  7000 opens `If you load now, your current data will be lost. Do you wish to
  continue?` (NO highlighted); Left 7500 selects YES; Cross 7900 shows
  `Loading data...` -> `Loading complete.` (frame 8300); Cross 8600 dismisses
  OK; frames 9000-14400 show the bar scene/story resuming (Sion in the bar,
  neon sign, brawl room, subtitle `Look, I'm in a hurry.`) instead of the
  title. Card use on that load: 311 page reads, 0 page writes, 0 erases.
  **Continued playing past the cutscene (`work/g4_resume5/`):** Cross every
  600 frames from 15000-27800 advanced the resumed dialogue into the next
  playable fight: frames 19500-23500 show the Sion/Volt/Kou HUD, enemies and
  attacks in the outdoor plaza, and frames 25000-30000 show Points Exchange
  with 24 Battle Pts, i.e. that fight was completed. Evidence frames/logs
  are in `work/g4_storysave_final2/`, `work/g4_resume2/`,
  `work/g4_resume3/`, `work/g4_resume4/` and `work/g4_resume5/` (local,
  ignored); the testcard finding is the Dead end recorded in
  `docs/PORT_GOALS.md`.
- 2-minute Auto brawl slice (`work/g1_auto_2min_state*`, 7199 frames, 120.075
  s): 59.95 fps, p50/p99 16.68/16.78 ms, 0 late/0 missed, stayed at 2x;
  audio device 120.12 s sound in 120.02 s, 0 dry/0 dropped/0 stretched;
  in-engine WAV `audio_gaps.py` found 1 gap of 1.0 ms in 120 s. Auto's
  step-down now requires 20 of the last 30 frames to miss 60 so transient
  desktop stalls do not lower it.
- See `docs/PORT_GOALS.md` G1/G4 and `docs/UPSCALING_PLAN.md` (G6) for the
  remaining clean-clone/human-playtest and native-upscaling gaps.
- 4x real-time failure and fast brawl state route details are in
  `docs/PERF_BASELINE.md` and `docs/PORT_GOALS.md`.
