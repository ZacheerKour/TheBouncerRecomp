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
main menu, a movie with its Pause menu, loading. The shape changes while the screen is black. Nobody has played with it.

## Tools

`work/w.py <name> <aspect> <scene or state:frame> "<offsets>" [offset:button ...]` makes a sheet with each picture in its shape; `work/story.py` plays on and makes
sheets; `work/wide/wide_debug.cpp` is `wide.cpp` with logs of places, callers and tasks (`PCS_WIDE_LOG`, `PCS_WIDE_STACK`, `PCS_TASKS`; needs the probe `10d8b4`).
