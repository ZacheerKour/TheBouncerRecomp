# Brief: The Bouncer port

What a new session needs to pick up as the same developer. Rewrite it at each
handoff; keep it under two pages. Open work is in beads (`bd ready`), not here.

## How the port works

- `ps2-native-recomp` (submodule, pinned at `be84718`) translates the disc's program
  `SLUS_200.69` to C++ and supplies the PS2 hardware. `tools/build.sh <disc>` applies
  `patches/` in order, translates and builds `build/native-bouncer/ps2run.exe` in the
  submodule, then the launcher (`hub/launcher.cpp`, `TheBouncerRecomp.exe`).
- `patches/`: 0001 F1 overlay; 0002 Auto scale and pipeline cache; 0003 output upscaler;
  0005 hooks and calls into game code; 0006 settings for a port's own menu. There is no
  0004 any more. The submodule's working tree must equal all patches applied. To make a
  patch, diff against a clean clone.
- `src/pcsettings` is our menu, drawn by the game's own functions. `menu.cpp` is the model
  (pages, rows, cursor) and knows nothing about the game. `bouncer_menu.cpp` hooks the
  Options screen at the addresses in `probes.txt` and draws. `game_text.hpp` turns text into
  the game's two-byte characters. Addresses and structures: `OPTIONS_MENU_RE.md`; section 10
  is what calling the game's code proved, section 11 is the menu as built.
- The game has cursors 0 to 3 for its tiles and 4 for EXIT; ours is 5 and opens page 6.
  Our drawing uses guest RAM at `0xE0000`, which was zero in every save state looked at.
- `host/port_settings.hpp` (patch 0006) is the only way from the menu to a setting. The game
  thread asks, and the window thread applies it the way the F1 menu does and writes
  `keys.ini`. `keys.ini` owns these settings; the launcher reads and writes the same file.
  Without a window (headless) a value is only remembered for the run.
- Default keys: arrows, Enter or Space = Cross, E = Circle, right click = Triangle (back),
  left click = Square. So left click does not confirm in menus yet.

## Goals (2026-12-16; full evidence in `PORT_GOALS.md`)

| Goal | Status | Next gap |
|---|---|---|
| G1 60 fps | Auto, 1x and 2x hold 59.9 to 60.3 fps in the first brawl (RTX 4070 SUPER); 4x is 19 fps | `bouncer-boq`; game clock against a wall clock; a heavier scene |
| G2 Settings menu | Partial: Display page, `devtest.py check` 7/7 | `bouncer-hs6.3`, then `bouncer-hs6.4` |
| G3 Launcher | Partial | setup progress in the launcher; spaces and accents in paths |
| G4 Playtest-ready | Partial: save, quit, load and play on works by script; no person has played it | `bouncer-c3t` |
| G5 GitHub-ready | Partial: a private path in old history | `bouncer-dd3` (owner) |
| G6 Upscaling | Partial | `bouncer-b8r`: no picture of the presented window yet |

## Decisions by the owner

- The PC Settings menu comes before every other goal. It must be drawn by the game's code,
  like Clock Tower II's, in the Options and the Pause menu.
- Categories, each its own page: Display, Graphics, Performance, Audio, Controls, Buttons
  and Keys, System.
- It needs on/off, choices, sliders, section headers, greyed-out rows, scrolling, reset to
  default and rebinding; pad, keyboard and mouse. Left click confirms, right click goes
  back, and the prompts match the device in use.
- Changes apply at once where possible and are saved. Rows that need a restart say so.
- One category first, shown to the owner with screenshots, then the rest. The Display page
  screenshots were sent on 2026-12-16; no comment on the look yet.
- Never write our settings into the game's save. A rebind press must not also move or close
  the menu. Check that the fonts have every character used, in every language.
- Test from the title and the Pause menu on copies, then say what was and was not tested.
- Sessions keep going on their own and chain; tests are tracked and stay in the repo.
- Waiting for an answer: rewriting the old history and pushing (local `main` is ahead of
  `origin`; don't push before that), and whether 3x and 4x may stay offered below 60 fps.

## Testing

- `python tools/devtest.py build`, then `check`. Results build up in
  `build/devtest/results.log`; logs and captures are beside it. It makes its own card, its
  own `keys.ini` and its own save state (Options screen, about 15 s after each build).
- `check` runs the real window code on SDL's dummy drivers, with no GPU window and no sound.
  It proves that the rows apply, save, load again and reset. It does not prove the picture
  in a window, the keyboard or the sounds.
- `python tools/devtest.py shot <name> "<frames>" <frame:button> ...` gives a picture sheet.
  `--boot` starts at power-on. Example, the Display page: `shot display "250" 10:down
  40:down 90:cross 170:cross`.
- `python tools/devtest.py window` is a visible window for a person. Ask the owner first.
- After changing `probes.txt`: copy it to `ps2-native-recomp/games/bouncer/`, then run
  `bash scripts/port.sh bouncer games/bouncer/disc.iso --native-only --no-explore` in the
  submodule.
- Speed is only measured in a real window: `tools/rtbench.py`, `tools/realtime_report.py`.
- `work/` is ignored and large (3.6 GB): old states, logs and the reverse-engineering
  scripts in `work/re/` (`adis.py` disassembles, `ram.py` reads a state, `ents.py` dumps
  layout entries). Never search it whole. `work/g1_brawl.state` is the first fight.

## Dead ends

- Layout entries of type 4 at height 88 show a seam (they are 48 high). Use type 3.
- Fonts 1, 3 and 4 draw garbage through layout entries. The pressed glow needs the text
  style directly (`glowing_text`).
- The game resets page numbers of 5 and up each frame; the hooks at `0x240104` and
  `0x240108` handle that.
- A patch made from `git archive` has CRLF changes in every line; use a clone.
- `work/gameplay.state` loads to the title screen, not gameplay: every number from it was
  wrong. Headless speed is not a frame rate.
- Auto scale starting at 4x: each live change recompiled the shaders (1.3 s). It starts at
  2x now and drops to 1x only when 20 of 30 frames are late.
- More about speed and saves: end of `PORT_GOALS.md`.

## Next step

`bouncer-hs6.3`, to finish without the owner's screen:
1. Copy `tools/hidden_desktop.py` from Clock Tower II (`~/Projects/ClockTower2Recomp-ElectricBoogalo`).
   It starts a real window on a Windows desktop of its own. Use it for a `check` that sends
   real keys (arrows, Enter, E) and turns full screen on and off, with the sound off.
2. Capture the presented window there. That also answers `bouncer-b8r`.
3. Close the bead with that evidence. Left for the owner: how the sounds sound and how it
   feels (`devtest.py window`). Don't wait for it.

Then `bouncer-hs6.4`. Take sliders, headers, scrolling, restart marks and binding rows from
Clock Tower's `src/pcsettings/pcs_ui.c`. Make the Graphics page first. The Pause menu's
functions are unknown: start from `work/g1_brawl.state` and `OPTIONS_MENU_RE.md` section 7.
