# Native 16:9 (bouncer-7sw)

Asked for on 2026-12-17: more of the scene at 16:9, not a stretched picture. Addresses are of `SLUS_200.69` (CRC FEE23E8F).

## 2026-12-17 What is proven

- `0x3923BC` is the horizontal scale of the game's projection: 1.0, written only at start (`0x11159C`). `0x3923C0` is the vertical one
  (0.46), `0x3923C4` the distance (895.69), `0x3923C8` the angle (0.5236). `0x110FE8` gives them to Sony's view-screen matrix (`0x2C7F28`)
  and builds the clipping matrix from them too. `0x111888` returns vertical / horizontal for other code.
- The value 0.75 there is native 16:9 when the picture is then shown at 16:9. The PCSX2 community patch for this CRC does the same and
  nothing else (author: Hyakki). Written every vertical blank with `--patches` (a line `1 3923BC 4 3F400000`), headless, one picture each of
  the first brawl, Versus, the station and the train roof: more at both sides, people in the right proportions, edges filled (no holes from
  culling seen). One picture per scene: motion, story scenes and other stages were not looked at.
- The frame buffer keeps its 640 x 224 grid, so full-screen effects (blur, glow, fades) still cover it. Only the 2D layer is wrong: the HUD
  is stretched by a third.
- The 2D layer is drawn by two small libraries in the game: menus and text `0x2071E8` and its neighbours (`0x1FE9F0` to `0x209F00`), HUD
  sprites and boxes `0x2D7C28`, `0x2D7EE0`, `0x2D8408`, `0x2D88C0`. Each turns x into GS units with `addiu r, r, 0x6C00`, where r is x in
  1/16 pixel (0 to 640 pixels) just before. All 34 places:
  `1FF548 1FF610 1FF784 1FF848 1FF9DC 1FFA4C 2005F8 2006C4 200838 200900 200CCC 200D3C 20792C 207AB4 207C34 207DB8 20805C 208170 208290
  2083B0 2097CC 20983C 209C20 209D08 209DF0 209ED8 2D7C88 2D7CC4 2D7F5C 2D7F98 2D8488 2D84C4 2D8944 2D8980`.
  (`10CC84` and `1C6A98` have the same constant and are something else.) The blur and glow strips do not come through here, as far as the
  code shows; not yet confirmed in a run.

## Design (not built yet)

1. One setting, `aspect` in `keys.ini` (0 = 4:3, 1 = 16:9), as a row of the Display page and in the launcher, in place of the launcher's
   `--widescreen` (a stretch). Default 4:3.
2. A probe at `0x110FE8` writes 0.75 or 1.0 and tells the window that this frame is a 16:9 scene. Without such a frame for 10 frames
   (movies, title, flat menus) the picture is 4:3 with bars. Check first how often `0x110FE8` runs in each scene: `0x390074` may select a kept matrix.
3. A probe at the 34 places squeezes x to `320 + (x - 320) * 0.75` while the picture is 16:9. x at or beyond 0 and 640 stays, so full-width
   boxes stay full. The register is the instruction's own (`ld32(pc) >> 16 & 31`).
4. Then the fight HUD to the edges: left parts (x up to about 284) to `x * 0.75`, right parts (from about 356) to `640 - (640 - x) * 0.75`,
   the timer in the middle; only inside the HUD's own functions.
5. The mouse in the Pause menu must use the same squeeze (`port_point` in `window.cpp`, the boxes in `bouncer_menu.cpp`).
6. Look at: all four fights, Survival, story scenes with subtitles, Pause menus, Points Exchange, character selection, title, a movie, loading;
   add a check to `devtest.py` (people as wide as at 4:3, HUD in shape, a movie with bars).

Started host side (not in the patches, not compiled): `work/wide/wide_wip.patch`, for `ps2-native-recomp/host`. It adds the option, the setting
`kAspect`, `wide_scene()` and `wide()`. Still missing there: `g_stretch` has to be read after the command line, `g_options.widescreen` has to follow
`wide()` each frame (the GPU code reads it for the picture's shape), the window has to change its width with the setting, and `menu.cpp`'s row and value.
Tools: `work/wide.py <name> 0|1 <state>:<frame>:<offset>` makes a sheet, `work/tr.py` runs with trace variables, `work/dr.py` lists a frame's draws.
