# Native 16:9 (bouncer-7sw)

Asked for by the owner on 2026-12-17: more of the scene at 16:9, not a stretched picture. Addresses are of `SLUS_200.69` (CRC FEE23E8F).
The code is `src/pcsettings/wide.cpp`, its hooks are at the end of `probes.txt`.

## How it works

- Setting: `aspect` in `keys.ini` (0 = 4:3, the default; 1 = 16:9), "Aspect Ratio" on the Display page and in the launcher. The window gets
  the width that belongs to it.
- Scene: `0x110FE8` makes the game's matrices from the horizontal scale at `0x3923BC` (1.0; vertical `0x3923C0` = 0.46, distance `0x3923C4`,
  angle `0x3923C8`). The hook there writes 0.75. The frame buffer stays 640 x 224 and is shown at 16:9, so full-screen effects still cover it.
  The PCSX2 community patch for this CRC (author: Hyakki) changes the same scale.
- When: the game runs `0x110FE8` in flat screens too, and Points Exchange and the story's character selection keep the stage loaded. So a frame is 16:9
  when a stage is there (`0x1DD310` runs), no menu that fills the screen was hooked (`flat_menu` in `bouncer_menu.cpp`) and no movie gave a picture
  (`0x29BF90`) in the last 5 frames. Everything else is 4:3 with bars. Behind a Pause menu the game makes no new picture: the shape stays as it was,
  so a change of the setting there is only complete once the game goes on.
- 2D: the game's two small drawing libraries turn x into GS units at 34 places, all `addiu r, r, 0x6C00`, with r = x in 1/16 pixel. The hook
  squeezes r around the middle (x at or beyond 0 and 640 stays, so full-width boxes stay full). `10CC84` and `1C6A98` have the same constant and are
  something else.
- Fight HUD: everything between `0x2D6880` and `0x2D6888` (one call that draws the HUD of every kind of fight, text included). There x below 284
  keeps its distance from the left edge, x above 356 from the right one; the timer is in the middle.
- Window: the game's thread sets `g_options.wide_picture` at each vertical blank; it travels with the display registers to the window's
  thread, which shows that picture in that shape. The log says `the picture is 16:9 from frame N` at each change.
- Mouse: the squeezed menu is where a 4:3 picture would be; `port_point` in `window.cpp` undoes the squeeze.

## 2026-12-17 What was looked at

Pictures from scripted runs, of the shape the window gives them: the four fights, Survival, Versus from its menus on, a story scene with a
subtitle, "RECEIVED n BP!", "ROUND 1", "FIGHT!", Pause with STATUS, EXTRA SKILLS and PC SETTINGS, Points Exchange, saving, character selection, title,
main menu, a movie with its Pause menu, loading. Nobody has played with it.

## 2026-12-17 Where the shape changes, picture by picture

Story after the first fight at 16:9, every frame around each change (brightness of the whole picture, highest value of 255):

| Change | Frame | What is on the screen |
|---|---|---|
| saving -> scene | 24092 | fade: at most 15 from four frames before to two after |
| scene -> first movie | 24345 | black from 24331 to 24353; the movie's first picture, 24354, is 4:3 |
| movie -> scene | 26881 | black from 26874 to 26884; the scene fades in at 16:9 |

No movie at 16:9, no scene at 4:3 and no stretched picture there. From a fight to Points Exchange the shape goes to 4:3, after three frames back to 16:9 for one frame, then 4:3
again (station and train roof): black too, then one 4:3 frame with a ghost of the station fight, at most 15 of 255. Only this first movie was looked at, in pictures the runner writes with the shape
from its log, not in a real window.

## 2026-12-17 Speed

`rtbench.py --hidden`, window 1920x1080, RTX 4070 SUPER, nothing else on the card, only the frames of the fight, fixed 2x:

| Fight | 4:3 fps | 16:9 fps | 16:9 p99 ms | 16:9 worst ms |
|---|---|---|---|---|
| First brawl | 60.20 | 59.89 | 17.67 | 19.35 |
| Versus, four fighters | 60.23 | 59.88 | 18.06 | 23.79 |
| Station | 59.97 | 60.08 | 16.69 | 17.12 |
| Train roof | 59.95 | 60.02 | 16.74 | 16.77 |

No frame over 25 ms, a new picture of the game in every frame. With Auto also 59.6 to 60.2 at both shapes, but there some runs (4:3 and 16:9 alike) fell to 1x just after the
state was loaded, so only the fixed 2x compares the shapes.

## 2026-12-17 Checks

`devtest.py check` 50/50 on a free card (2026-12-17 12:16), seven of them new with 16:9. The launcher's "Aspect ratio" row (`devtest.py launcher`, now part of `check`): right arrow and
click write `aspect` 1 and 0 to a copy's `keys.ini` and leave the other lines; pictures `build/devtest/shots/launcher_*.png`.

## 2026-12-17 Switching until it crashes

`python tools/devtest.py switch 30`: 3165 changes of Aspect Ratio with real keys in 30 minutes, some with full screen and the window size changed right after, in the
Options and in the Pause menu of a fight, Versus and a movie with play in between. No crash, every press taken, 29 clean exits (each scene runs for up to a minute, then the game starts
again). Memory stays level (the movie takes 70 MB once, at its start, with or without a change). Hidden desktop, Direct3D 12, resolution 2x.

## Tools

`work/w.py <name> <aspect> <scene or state:frame> "<offsets>" [offset:button ...]` makes a sheet with each picture in its shape; `work/story.py` plays on and makes
sheets; `work/wide/wide_debug.cpp` is `wide.cpp` with logs of places, callers and tasks (`PCS_WIDE_LOG`, `PCS_WIDE_STACK`, `PCS_TASKS`; needs the probe `10d8b4`). `work/cuts.sh`
makes the pictures around the movie, `work/bench169_2x.sh` the speed table.
