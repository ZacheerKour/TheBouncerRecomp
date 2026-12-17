# The Bouncer (SLUS_200.69) Options menu: reverse engineering notes

Conventions: vaddr = ELF file offset + 0xFF000. gp = 0x396e70 (set at 0x10005c; gp-relative globals are `gp + simm16`).
RAM of a save state starts at file offset 0x5c4 of `work/*.state` (`ram.py` does this). CONFIRMED = checked against
save-state RAM or a headless run with `PS2_TRACE_DRAWS` / `PS2_TRACE_GSSEQ` / `PS2_DUMP_TEXAT`. INFERRED = read from code only.

## 0. Method and reusable scripts (all in work/re/)
- `ram.py` (state to RAM), `adis.py A B` (annotated disassembly: gp globals, lui+addiu pairs; capstone skipdata), `fext.py` (rough function end),
  `xref.py` / `gpx.py` (lui/lo16 and gp-relative xrefs), `fn.py` (function lookup in functions.csv, which has holes), `strs.py` (decode game text),
  `ents.py STATE ADDR N` (dump 0x3C-byte layout entries), `glyphs.py` (parse GSSEQ log into sprites), `run.sh STATE ABS_FRAMES VAR=..` (headless run).
- Headless runs use `bin/ps2run.exe` (copy) and `scratch.ps2` (copy of games/bouncer/g2_state.ps2). NOTE `--frames N` is an absolute frame
  number: a state saved at frame 5700 needs `--frames 5706`. `PS2_TRACE_DRAWS=5703,1 PS2_ONE_THREAD=1` prints every GS draw of frame 5703 with TEX0.
  `PS2_DUMP_TEXAT=40,<prefix>` dumps the texture of draw #40 (`tex40.png` = the font atlas). `PS2_TRACE_GSSEQ=1` dumps raw GS register writes.

## 1. Architecture (CONFIRMED unless marked)
The menu is native code in the ELF that builds GS (GIF A+D) packets itself into a `pktbuffer` (pktbuffer.h asserts, fn 0x104a10 = assert, 0x105150 = size()).
`this` (MenuObj*, a0 everywhere): `this[0]` = pktbuffer*, `this[1]` = current GIF tag ptr. pktbuffer: +8 write ptr, +0xC capacity (16-byte units).
No bytecode interpreter in the draw path; the `_MENU.*` script API (registered at 0x1d34a0.. 0x1d3860) only starts/stops the menu and polls it.

| Role | Address | Signature | Evidence |
|---|---|---|---|
| Menu mode dispatcher (per frame) | 0x20d9f8 | `int MenuObj_Run(MenuObj *this /*a0*/, int mode /*a1*/)`; calls `table[0x346f20 + 4*mode](this)`, nonzero return = finished | CONFIRMED (code). Table in RAM: 0x346f20=0x228270, 24=0x23b008, 28=0x23b2d0, 2c=0x2108e0, 30=0x23c248, 34=0x240058, 38=0x224810, 3c=0x2290b0, 40=0x20da60 |
| Screen switch (screen id 0x391308: 0 main,1 load list,2,3,4 options) | 0x23c248 | `int MenuScreen(MenuObj*)`; jump table 0x382cb0 -> 0x23c3f8, 0x245bf0, 0x249910, 0x255ad0, 0x240058 | CONFIRMED (table read from RAM) |
| **Options screen update+draw, once per frame** | **0x240058** | `int OptionsScreen(MenuObj *this /*a0*/)`; returns 0 = stay, nonzero = leave (screen exit code in v0) | CONFIRMED: only reader/writer of 0x391340/0x391318 resets; jump table 0x382f40 |
| Options page selector | 0x391340 (gp-0x5b30) | int: 0 top, 1 Controller, 2 Sound, 3 Load&Save, 4 Language (= 0x391318 + 1) | CONFIRMED (sound state: 0x391318=1; code stores v0+1 at 0x240170) |
| Page handlers (jump table 0x382f40) | top 0x2401b8, Controller 0x265218, Sound 0x242d58, Load&Save 0x2290b0, Language 0x224810 | each `int Page(MenuObj*)`, update + draw in one call, 0 = stay | CONFIRMED (table read from RAM). Sub-page ends: 0x2405b8 (top draw), 0x240a38 (sub-page draw), ends 0x243680/0x243ff0 (sound content draws) |

Shared per-frame page state (CONFIRMED in code, values for g2_opt/g2_sound/g2_ctrl read from RAM):
`0x390fb0` cursor row/tile (NOT only the top-page tile; same global on every page, reset to 0 on page entry),
`0x390fb4` cursor count / last row index, `0x390fb8` phase (0 intro anim, 1 idle, others outro; jump table 0x382f60),
`0x346f70` page-initialised flag, `0x346f74` animation frame counter (counts up to 10 on top, 11 on sub-pages; counts down when 0x39131c != 0 = closing),
`0x3dcbb0[row]` chosen value per row on Sound page (row 2 = DEFAULT/OK/CANCEL button 0/1/2), `0x391134` active pad index (read via 0x20ae60).
Top-page tile cursor: INFERRED to be 0x390fb0 (0 TL, 1 BL, 2 TR, 3 BR as you reported; it is 0 in all states).

## 2. Text (the key question)
**Labels are NOT textures. They are 2-byte-coded strings in the ELF data, drawn glyph-by-glyph as GS sprites from a font atlas.**
- Atlas CONFIRMED by `PS2_DUMP_TEXAT`: GS tbp 0x3E00, PSMT4, 512x512, three stacked fonts (v offset 0 / 168 / 336), 7 rows x 24 px, cell = 24x24,
  glyph u = 1 + 24*col, v = 1 + 24*row + 168*font (tex40.png). Loaded from ascii.ltx / ascii2.ltx / ascii3.ltx by the initialiser around 0x1fd7a0..0x1fd960
  (`0x208440/0x208a30(name, 0x390e78)`). Font id 0 = ascii.ltx (thin), 1 = ascii2 (bold), 2 = ascii3 (medium, used for page titles and row labels), 3 = alias of 0, 4 = button glyph set (INFERRED).
- Draw function: **0x204870 `void DrawString(TextState *ts /*a0*/, Ctx *ctx /*a1*/, const u8 *str /*a2*/, float x /*f12*/, float y /*f13*/)`**
  (strlen via 0x3000fc; CONFIRMED prologue/loop). `ts` is the 0x3C-byte layout entry after `0x20ae78(entry)` converted it (INFERRED; this is exactly the sequence
  in the layout drawer 0x20b820 at 0x20bdb8..0x20bf04). Colour setup is `0x205470(buf, n, rgba[])` (gradient, up to 4 corner colours; alpha = entry alpha * f12 via 0x2fbf98).
  Per-glyph sprite: 0x206bb8 (set uv/size), 0x206c08, 0x206c18 (scale), 0x2071e8 (emit). The glyph CLUT base (cbp) varies per glyph in the trace (colour ramp), INFERRED to be generated at 0x205470/0x209fc8.
- Encoding CONFIRMED (decoded the Sound page strings and matched them to the traced glyph cells for "Controller", "Confirm", "Exit"):
  a string is an array of 16-bit units `[lead, trail]`, **0x0000 terminates**. Lead 0xA0..0xCF = ascii-atlas row `lead-0xA0`, trail = column `trail-0xA0`
  (so `A0 A0` is the space cell, `A3 A0` = 'A', `A5 B3` = 't'). Lead 0xD0..0xDF = kanji page (kanji.ltx), 0xE0..0xEF = 2nd kanji set (ES_KANJI), >=0xF0 other; there are no single-byte control codes in the ASCII path (no newline; wrap by placing separate entries). Width is per glyph from the table at 0x3443a0[font] (21 bytes per row, rows 0..6, in pixels at scale 1); 0 = cell absent. Row/column letters: row 3 A..U (cols 0..20), row 4 V,W,(blank),X,Y,Z = cols 0,1,3,4,5; row 5 a..u, row 6 v,w,(blank),x,y,z.
  Helper: `strs.py` `dec()` decodes them; the game's whole message pool is at 0x3817a0..0x38a000 (`python strs.py`).
- Where the Sound page strings come from (CONFIRMED): char* table at **0x350690** = {"SOUND SETTINGS" 0x382d68, "Sound Mode" 0x382d88, "Stereo" 0x382da0,
  "Monaural" 0x382db0, "5.1 Channel" 0x382dc8 ("5<1,8>1" = "5" "." "1"), "Dolby Digital" 0x382de0, then two runtime buffers 0x391320, 0x391328} and the layout entries that point at them (see 3).
  Language page strings at 0x3817d8.. ("English" 0x3817d8, "Japanese" 0x3817e8, "Subtitles" 0x381800, "Dialog" 0x381818, "Menus" 0x381828, "DEFAULT" 0x381838, "CANCEL" 0x381848); prompt "× : Confirm" = 0x3817a8 `[A1 AA]`..., "Cancel" 0x3817c0, "Exit" 0x382e58.
  The prompt glyph "×" is NOT in the string: it is a separate sprite entry (see 4).

### Glyph coverage (widths from RAM 0x37df80 / 0x37e018 / 0x37e0b0; width > 0 means the cell exists)
Fonts 0, 1 and 3 have identical coverage; font 2 additionally has cells (2,17)=End and (2,18)=Bs. Cells by row (col index in parentheses):
- Row 0 (cols 0..15): space(0), digits 0..9 = cols 1..10, `!`(11) `#`(12) `%`(13) `&`(14) `?`(15). cols 16..20 absent.
- Row 1 (cols 0..20): `"` `'` `(` `)` `*` `+` `,` `-` `.` `/` `:` `;` `<` `=` `>` `@` `[` `]` `_` `|` `~`.
- Row 2: circle(0) cross(1) triangle(2) square(3) up-tri(4) down-tri(5) left-tri(6) right-tri(7) bullet(8) mid-dot(9) ellipsis(10) em-dash(11) infinity(12), (13 absent), copyright(14) TM(15) registered(16); font 2 only: End(17) Bs(18).
- Row 3: `A`..`U` (cols 0..20). Row 4: `V`(0) `W`(1) `X`(3) `Y`(4) `Z`(5), col 2 absent. Row 5: `a`..`u`. Row 6: `v`(0) `w`(1) `x`(3) `y`(4) `z`(5), col 2 absent.
- Gaps vs ASCII (cannot be drawn): `$ \ ^ ` { }` and accented letters. Everything else printable is present. Verified: row 0..6 widths printed from RAM; visual in tex40.png.
- Font 4 (0x37e148): 6 cols x 7 rows, widths 25..38, looks like large button/icon glyphs; its atlas was not dumped (UNPROVEN).

## 3. Layout entries: panels, tiles, buttons, text, prompt (CONFIRMED structure; field meanings partly INFERRED)
The Options pages are drawn from hard-coded **arrays of 0x3C-byte entries in the ELF .data (0x350898..0x352000)**, drawn by
**0x20b820 `void DrawLayout(MenuObj *this /*a0*/, Entry *entries /*a1*/, int count /*a2, 0 = until first entry without bit31*/, int flag /*a3*/, float alpha /*f12*/)`**
(CONFIRMED call at 0x240af0: `lui f12=1.0; a1=0x350898; a3=1; j 0x20b820`). Entry (words, byte offsets):
`+0x00` flags: bit31 valid, low nibble = type (0 sprite from op_pnl/option atlas by id in +4, 1 text, 2 gradient box via 0x209930/0x209570, 3 filled rect), 0x20 = right-aligned text (Exit/Cancel), 0x100/0x400 variants (INFERRED);
`+0x04` sprite id or style (sprites 0x0e = cross glyph, 0x0d = triangle glyph as used in the prompt bar, INFERRED; text 0x002c0000 / 0x00030004 = font+style, INFERRED);
`+0x08 x`, `+0x0C y`, `+0x10 w`, `+0x14 h/ext` (floats, virtual 640x448 coordinates), `+0x18` scale (0.8, 1.4, ...), `+0x1C` letter spacing (e.g. -2.0),
`+0x20` char* string (text entries) or 0x391330 (sprite state), `+0x24` colour count (icons: 3), `+0x28` 1 and `+0x2C` black's alpha for a type 2 shade (corrected 2026-12-16, was one word off).
Example (CONFIRMED values): header strip at 0x350898: type 3 rect x0 y0 w640 h64; second at y=448. Text at 0x3506b8: x=15 y=16 w=248 scale 1.4 spacing -2 string "SOUND SETTINGS".
Prompt bar entries at 0x3509c8: "Confirm" x=429 y=455 w=98 scale 0.8, "Exit" x=532 (right aligned flag 0x20), plus glyph entries id 0x0e at (403,453) and id 0x0d at (546,453) size 25x25.
Page-chrome helpers (called by 0x2405b8 / 0x240a38): 0x241620(this, kind) colour-ramp / background, 0x241980(this,kind), 0x242490(this,kind), 0x240af0(this) header+footer strips (0x350898), 0x240b38(this,kind,0), 0x241288(this,kind,0)
(animated tiles; tables 0x351bf0 / 0x351d40 indexed by 0x346f74). Other arrays in use: 0x3509c8 (prompt bar, Options top), 0x350af8 / 0x350c28 / 0x350d58 (prompt bars), 0x351610..0x3518a8 (Sound page rows and buttons), 0x34c458.. (Language rows).
GS trace evidence (g2_sound, frame 5703): 35 draw groups: full-screen fill, header strips (tbp 0x3980 psm 0x14 256x256), tiles (tbp 0x3B05), text glyph sprites (tbp 0x3E00), prompt glyphs (tbp 0x39CB).
NOT done: per-field decoding of every type, the tile/icon atlas ids (op_pnl.ltx / option.ltx / option2.ltx contents), highlight-frame drawing (the selected frame is some of the 0x3B05 tile draws with alpha 0x66/0x46, INFERRED).

## 4. Prompt bar
CONFIRMED visually/trace: text glyphs ("Confirm", "Exit"/"Cancel") are font 0 at y~414..436 (display line y 207..217 in the 224-line field), buttons are sprites from tbp 0x39CB (draw #198/#199 in the trace). Entries live in the arrays listed in 3.
Nothing per-frame decides its content other than which entry array the page function passes (a "Confirm/Exit" array for the top page, "Confirm/Cancel" for sub-pages).

## 5. Input (CONFIRMED)
Per-frame pad update **0x2010b0** (called by 0x200ff0/0x201018 wrappers). Four u16[4] (per port) arrays: now `0x390e68` (read by 0x2012b8), pressed-this-frame `0x390e58` (0x201288), released `0x390e60` (0x2012a0), previous `0x390e70`.
Bit layout is libpad-style: UP 0x1000, RIGHT 0x2000, DOWN 0x4000, LEFT 0x8000, CROSS 0x0040, TRIANGLE 0x0010, SQUARE 0x0080, CIRCLE 0x0020, START 0x0800.
The Options pages use: `s4 = 0x201288(*0x391134)` pressed bits (0x1000 up, 0x4000 down, 0x8000 left, 0x2000 right, CONFIRMED in Sound page at 0x24323x..0x2432bc) and two values from the pad object
(`0x10e5a0(port, ...)` then vtable +0x20 / +0x18, INFERRED = face-button edges with menu auto-repeat: `&0x40` confirm at 0x243388, `&0x10` cancel at 0x243434; the 4th vtable call at +0x10 must return 0x79 (pad id check) or the cursor state is reset).
Script side: `_MENU.get_pad_now` handler 0x1d33a0 returns 0x2012b8 (now); `get_pad_off` returns released.

## 6. Sound effects (CONFIRMED call sites in Options and Sound pages)
`0x28d3b0(a0 = 1 /*bank/channel group*/, a1 = sfx id, a2 = vol, a3 = vol2)` with a2=a3 = `*0x346f88` (= return of 0x1fd1e8(1)).
id 5 = cursor move (up/down/left/right), id 6 = confirm (cross), id 7 = cancel/back (triangle). Sites: Sound page 0x243260/0x2432a0/0x2432ec/0x243354 (id 5), 0x2433a0 (6), 0x24343c (7); Options top 0x24087c..0x2409a4.
Which id is "confirm" vs "cancel" is INFERRED from the button masks of the surrounding branch (0x40 cross vs 0x10 triangle), not heard.

## 7. Pause menu (researched 2026-12-16; picture `docs/screenshots/pause-menu.png`)

Run from `work/g1_brawl.state` (loads at frame 28600; START at 28620 opens, opening ends 28630, idle after). Helpers: `work/re/pz.py`
(headless run + pictures + one save), `pause_dump.py STATE` (layout arrays and globals), `pause_mock.py` and `pause_kind.py` (scratch
copies of a state: bigger window, other pause kind). Pause draws and input are native code on the same MenuObj as Options. CONFIRMED = seen in a run (watch, picture), INFERRED = read from code only.

**Call chain (CONFIRMED by watch + code).** Game main loop at `0x100870` (state `s0`: 0 playing, 1 paused) -> `0x2b3540` polls START and starts a pause (`0x2b3730`) -> while
paused it calls `0x2b3798` -> `0x2b33b0(kind)` builds the MenuObj on the stack (`{pktbuffer, gif tag, 0}`) -> `0x20D9F8(obj, mode)` (same dispatcher as Options, table `0x346F20`)
-> mode 0xB = `0x219DA8(obj)` = **the pause menu, once per frame, obj in a0 (saved in `s7`)**. `kind` = `*0x3918FC`, set by the script native at `0x2b36f8` (also enables the pause `0x3918F8`):
1 = mode 0xB (this brawl), 2 = mode 0xC `0x21A478`, 3 = mode 0xD `0x21AB60`. Result `0x3918E4` (1 = resume, -1 = title screen). Session flag `0x391124` (set by `0x20D950`, cleared by `0x20D9A8`).

**Page dispatcher in `0x219DA8` (CONFIRMED).** `0x390FB8` = page: 0 top, 1 STATUS `0x21E2D0`, 2 EXTRA SKILLS `0x21EAC0`, 3 "Return to title screen?" `0x21F7B0`; top page `0x21B260` (kind 2: `0x21C408`, kind 3: `0x21D3A0`).
Calls at `0x21A2DC/2EC/2FC/30C`; any other page number (4 and up) goes to `0x21A2D4`: `b 0x21A318` with `sw zero,0x390FB8` in its delay slot (the page is reset to 0, `t1` = `r9` = 0, nothing drawn).
The page's return value is in `t1` (`r9`): 0 stay; on the top page 1..3 = tile+1 opens that page (`0x21A384..0x21A3B0`: sets `0x390FB8` = value, cursor 0, count `sp[value]` = garbage for 4+), 4 = leave (resume). On a sub-page: -1 = leave to title, 4 = resume, any other = back to the top page
(`0x21A404..0x21A42C`: `0x346F78=-1`, `0x346F7C=9`, cursor = page-1 at `0x21A424`, count 3, page 0). A frame after the top page chose a page the new page starts with `0x346F78=0`, `0x346F7C=0` (reset at `0x21A31C`).

**Globals (CONFIRMED values from watch).** `0x390FB0` cursor: 0 TL STATUS, 1 BL EXTRA SKILLS, 2 TR TITLE SCREEN, 3 BR EXIT (starts 3, same grid maths as Options: up needs `cursor&1`, down `!(cursor&1)`, left `cursor&2`, right `!(cursor&2)`);
`0x390FB4` last index (3, table `0x3816D8` = 3,3,3,1); `0x346F70` page initialised; `0x346F74` input lock (0 until no button of mask 0x850 is held); `0x346F78` phase: 0 opening, 1 idle, 2 leaving (tile chosen), 3 done (return value goes out once), -1 back from a sub-page;
`0x346F7C` frame counter 0..10 (counts up when opening or leaving to a page, down from 10 for EXIT, 9 to -1 when coming back); `0x346F80` chosen = cursor+1 (4 = EXIT, also START and Triangle); `0x346F84` = `0x1FD2A0()` (0 here; 1 selects other strings and prompt arrays `0x349990/0x349AF8`, INFERRED language variant);
`0x346F88` latched button (0x40 Cross, 0x10 Triangle, acts on release); `0x346F8C` sfx volume (`0x1FD1E8(1)`). Timeline: START 28620, opening to 28630, Cross on EXIT at 28660 gives chosen at 28665, done 28676 (11 frames), result 1.

**Pad (CONFIRMED in code).** In the top page `s4` (`r20`) = `0x201288(0x20AE60())` directions pressed (0x1000 up, 0x4000 down, 0x8000 left, 0x2000 right), `s5` (`r21`) = face buttons pressed (0x40 Cross, 0x10 Triangle, 0x800 START), `0x100(sp)` held,
`0x104(sp)` released (pad vtable +0x24, +0x1C, +0x2C; vtable +0x14 must return 0x79 or all are zeroed). Idle, nothing latched, no START: `0x21B6A4` handles directions (sfx 5 move, `0x28D3B0(1,5,vol,vol)`). Cross/Triangle latch at `0x21B5CC..0x21B634`, take effect on release at `0x21B7AC`
(sfx 6 / 7), START at `0x21B64C` (chosen 4, sfx 7). Triangle also moves the cursor to the last index.

**Drawing, top page (same MenuObj and helpers as Options).** Order inside `0x21B260`: `0x220500(obj, anim)` dim overlay (array `0x3497E8`); in opening/leaving `0x209FC8` sets a zoom about (320,240) from record `0x34BA38` (opening, EXIT) or `0x34BAA8` (leaving to a page): flags 1 alpha (+8,+C), 8 and 0x10 scale x and y (+0x20..+0x2C, 0.95 to 1.0),
pivot +0x30/+0x34; `f21` = alpha for everything, and it is reset by `0x209FC8(0)` at `0x21C1EC`. Window: array `0x349DC8` (8 entries) via `0x20B820` one by one: bg 128,80 384x256 (type 3 with 0x100), header 384x32, description panel 128,240 384x96 (+ shade), text PAUSE 1.4 (+4 `0x0F0002`), MENU right aligned (`0x170002`), objective text "STAGE CLEAR :" at y 251.
Tiles: panels `0x20C0B8` from `0x34AA38` (4 type-3 entries 192x64 at (128,112) (128,176) (320,112) (320,176), pressed flag = cursor tile and latched button held), shades `0x209570` from `0x34AB28` (type 2, +0x24=1, +0x28=1, +0x2C=0x26) for the unfocused tiles, labels `0x20AE78` + `0x205470` + `0x204870` from `0x34AC18` (flags 0x11 centred, font 2 colour `0x15` grey, EXIT `0x05`, focused `0x13` white or 3 green for EXIT, y = tile y+21, spacing 1.0),
objective lines `0x34AD08/0x34AD44` (y 279, 307; text from table `0x349790`), focus frame `0x20CD00(obj, copy of the panel entry of the cursor tile, 1.0)` at `0x21C1D0` (idle, nothing held), then `0x2205C8(obj, anim)` bottom strip (`0x349860`) and `0x2206B8(obj, anim, 0)` prompt (`0x349918`: "START button : Exit" x 320 w 310 right aligned, scale 0.8, font 0 colour `0x2C`).
Strings: PAUSE `0x381598`, MENU `0x3815A8`, STAGE CLEAR `0x3815B8`, STATUS `0x3815D8`, EXTRA SKILLS `0x3815E8`, TITLE SCREEN `0x381638`, EXIT `0x381658`, SKIP `0x381668`, "Return to title screen" `0x381608`, "START button : Exit" `0x381540`, "Return to PAUSE MENU" `0x381568`. `0x20D6C8` (icons) is not used. Sub-pages draw like `0x34A150` (window 256 high, header, page name `0x170002`) with `0x2206B8(obj, anim, 1)` (prompt array `0x349A08`: START + Triangle "Return to PAUSE MENU").

**Variants (CONFIRMED by pictures, `build/devtest/pause/kinds.png`).** Kind 1 (4 tiles, description box) is what the brawl uses. Kind 2 (`0x21C408`): 5 tiles, array `0x34A678`, SKIP at (320,240) = cursor 4, empty panel at (128,240), window 224 high (`0x349BE8`), no description box. Kind 3 (`0x21D3A0`): the 4 tiles, window 160 high (`0x349FE8`), no description box.
No code path hides EXTRA SKILLS or TITLE SCREEN (loops are fixed). Which stages use kind 2 and 3 is INFERRED (scripts call the native at `0x2b36f8`; not searched). A hook for kind 1 does nothing in the others.

**Room for a fifth tile (CONFIRMED with `pause_mock.py`: window 256 -> 320, description panel, its shade and the three texts moved down 64; `build/devtest/pause/mock.png`).** The tiles end at y 240 and the description box starts there. A free row y 240..304 (128..512, any width) opens when the data in `0x349DC8` is changed once at start: `+0x14` of entry 0 = 320, `y` (+0xC) of `0x349E40` and `0x349EB8` = 304,
of `0x349F6C` = 315, of `0x34AD08` = 343, of `0x34AD44` = 371 (the window then ends at 400, the prompt strip starts at 448). Only kind 1 uses these entries. Cursor 4 would be that tile.

### Proposed hooks, kind 1 (replaced by section 12; `r` = register, `f` = FPU register, probe runs before the instruction)
| Need | Address (instruction) | Live registers / action |
|---|---|---|
| Draw the tile, every phase | `0x21BF50` (`lw a0,0xfc(sp)`, after the label loop; `0x21BF4C` is a delay slot, do not use) | obj = `r22` (s6); alpha = `f21`; phase `0x346F78`, counter `0x346F7C`; focus = cursor 4; pressed = cursor 4 and `0x346F88` != 0 and `0x100(sp)` bit set. The zoom set by `0x209FC8` is still on, so no offsets are needed. Same panel/shade/label calls as Options (`0x20C0B8`, shade, `0x20B820` text `+4 = 0x150002` normal, `0x130002` focused, flags 0x11), no icon |
| Take cursor steps | `0x21B6A4` (`andi v0,s4,0x1000`; idle, nothing latched, no START) | `r20` directions (clear it to take the step), `r21` buttons. Cursor 1 or 3 + down -> 4, sfx 5; cursor 4: up -> 1, other keys ignored and `r20` = 0 (the game's maths would make 5) |
| Skip the focus frame of the game | `0x21C130` (`bnez v0,0x21C1E4`) | if cursor == 4 set `r2` = 1 (the game would frame `0x34AB28`, the STATUS tile); draw our own frame in the tile hook |
| Open our page | `0x21A390` (`sw zero,0x390FB0`, after `move a3,t1`) | `r9` = 5 (chosen 5 from cursor 4) -> set `r7` = 4 (page 4) and `r9` stays; the game does its own leaving animation first |
| Run our page each frame | `0x21A2D4` (`b 0x21A318`) | page `r7` == 4: obj = `r23` (s7). Draw: `0x220500(obj,1)`, window entries like `0x34A150`, rows, `0x2205C8(obj,1)`, `0x2206B8(obj,1,1)`. Pad: `0x390E58/0x390E68[2*port]`, port `0x391134`. Return in `r9`: 0 stay, 1 back, 4 resume, -1 title. Set our own flag here |
| Keep page 4 | `0x21A318` (`beqz t1,0x21A430`) | when our flag is set write 4 to `0x390FB8` (the delay slot at `0x21A2D8` zeroed it); the game then returns to the top page itself when `r9` = 1 |
| Cursor on return | `0x21A424` (`sw v1,0x390FB0`) | `r7` == 4 (our page) -> `r3` = 4; clear our flag |
Our page has to leave on Triangle (`r9` = 1, sfx 7) and START (`r9` = 4); the game's top page already handles Cross and START for tile 4.

**Art and scratch (7).** `0xE0000..0xE0300` and all of `0x80000..0x100000` are zero in `play`, `open` and `pause` states of the brawl (checked with `ram.py`, not after returning from a sub-page). Fonts 0 and 2 are in VRAM (atlas tbp `0x3E00` is drawn by the pause; its labels are font 2, its prompt font 0).
The Options art is NOT loaded: a traced pause frame (`PS2_TRACE_DRAWS`) draws no tbp `0x3980`, `0x39CB`, `0x3B05`, `0x3CC0`, `0x37DF` (what the Options tiles, strips and icons use) and VRAM there holds other textures. The pause uses its own panel sheet (tbp `0x2A1D`, 256x128). So no icon from sheet 0x19 (`0x20D6C8`): a text-only tile like the game's.
UNPROVEN: every hook above (the addresses were not probed; the register choices are from the disassembly), the pad vtable meanings of `0x100(sp)`/`0x104(sp)`, kinds 2 and 3 in play and their hook addresses, whether `0x346F84` = 1 changes the tile area.

## 8. Hook points
1. **Wrap 0x240058 (`OptionsScreen`)**: once per frame while the Options screen is up (called from 0x23c320 inside 0x23c248, which 0x20d9f8 calls through table 0x346f20), on the menu/game main guest thread in the same pass that builds the frame's packets. Call the original first, then (if `*0x391340 != 0` or `==0` as needed) emit extra draw calls into `this[0]` pktbuffer: they land after all of the page's draws (on top) and before the frame is kicked. Use `0x391340` (page 0..4) to know which page is showing; use a new value >=5 would hit the `sltiu v0,a1,5` guard at 0x24008c (resets to 0), so a custom page must be hooked by wrapping, not by adding a table entry.
2. To add a page inside the native page flow: wrap 0x2401b8 (top page; tile entries 0x350690-area arrays) and intercept the `0x391340` assignment at 0x240174/0x240188 (value `0x391318 + 1`), or temporarily route page 4 (0x224810) / unused 5 to your code.
3. To draw with the game's own look: build `Entry` arrays (section 3) in guest RAM (or native copies with the same layout) and call `0x20b820(this, entries, n, 1, 1.0f)`; text strings must be in the 2-byte code in guest RAM (`strs.py` shows the encoding; a free guest buffer is needed, e.g. outside the ELF image up to memsz 0x2f69fc). Or call `0x204870` directly with a `TextState` made by `0x20ae78`.
UNPROVEN: that calling these helpers from a native hook with guest args works (not executed); the exact meaning of `flag` (a3) and of `0x206858/0x2047b0` initialisers of the stack builder used at the start of each page.

## 9. Dead ends
- ELF/BOUNCER.BIN ASCII search for "Stereo" etc.: nothing (text is 2-byte coded, not ASCII, so constant-shift searches over bytes only hit stride-2 data).
- xrefs (lui+lw) to 0x391308/0x391318/0x390fb0: none, those are gp-relative (gp = 0x396e70); 0x390fb0 has ~500 refs because it is the shared cursor/row, not a unique "tile" var.
- Capstone stops at undecodable R5900 opcodes by default; `skipdata=True` is required (adis.py).
- functions.csv function bounds are wrong for page-sized functions (Ghidra split them); `fext.py` is a heuristic.
- `--frames N` smaller than the state's frame exits immediately.

## 10. Proven by calling the game's code (2026-12-16)

Section 8's "UNPROVEN" items now work. A probe handler on `0x0023C328` (the return address of the `OptionsScreen` call in `MenuScreen`;
`this` is in `$s0`) calls the functions below through `guest_call`, and the game draws the result in the same frame.

- **A page of our own:** write 5 to `0x391340` every frame. `OptionsScreen` treats 5 and up as "no page": it draws nothing, resets the
  value to 0 and returns 0 (stay). The probe then draws the whole page and writes 5 back. No game code is replaced.
- **Page surroundings**, in this order, with `kind` 0 = idle, 1 = opening, 2 = closing (the opening and closing kinds are read from code,
  not tried): `0x241620(this, kind)` background, `0x240af0(this)` header and footer strips, `0x240b38(this, kind, 1)` title,
  `0x241288(this, kind, 1)` page name, icon and prompt bar. With `0x391318` = -1 the page name drawn is SOUND SETTINGS; how to
  change the name and icon is open (entries `0x3507a8` and `0x350820` are the likely place).
- **Text and layout entries:** `0x20b820(this, entry, count, 0, 1.0f)`.
- **Button:** `0x20c940(this, entry, pressed, 0, 1.0f)`, entry flags `0x80000004`. **Focus frame:** `0x20cd00(this, entry, 1.0f)`.
- **Coordinates** are 640x480 and are shown on 448 lines, so y on screen is smaller than y in the entry (384 shows at about 351).
  Type 4 entries are built from 48-high pieces: 48 looks right, 88 shows a seam in the middle.
- **Text entry word +4** is `colour << 16 | font`. Fonts 0 (thin) and 2 (bold) draw correctly; 1, 3 and 4 came out as garbage on this page.
  Flag `0x10` centres the text in `w`.
- **Colours** (0x00 to 0x2f tried): 00 blue, 01 red, 02 yellow, 03 green, 13 white, 15 grey, 17 dark grey, 1f bright yellow with glow,
  20 light grey, 25 orange, 29 lilac. The game uses 17 for a normal button, 07 for CANCEL, and 13 or 03 when focused.
- **Scratch memory:** 0x80000 to 0x100000 is all zero in 16 save states from the title, menus, loading and gameplay. Used so far: 0xE0000 up.

How the hook is wired: `games/bouncer/probes.txt` lists addresses (hex, one per line), `scripts/port.sh` passes it to the translator, and
the translated code calls `ps2::probe` there. `ps2::set_probe_handler` takes the port's handler. Sources in `src/` are built into `ps2run`.

## 11. The tile and page as built (2026-12-16, `src/pcsettings/bouncer_menu.cpp`)

Seen in headless runs from `g2_opt.state` with scripted pad presses (`work/exp/m2.png`, `m3.png`). The hooked addresses are in `src/pcsettings/probes.txt`.

- **Top page phases** (`0x390fb8`): 0 opening, 1 coming back from a page, 2 idle, 3 going to a page, 4 closing. After its tiles and labels it
  goes on at `0x2409D8` (idle, object in `s6`), `0x2405F0` (phases 0 and 4) and `0x240A70` (1 and 3, object in `s0`): our tile is drawn there.
- **Cursor** (`0x390fb0`): 0 to 3 tiles, 4 EXIT, 5 ours. At `0x2407AC` the pad has been read (`s4` directions, `s2` pressed, `s0` held) and
  the cursor has not moved; clearing `s4` takes the step. The game's own code handles Cross and Triangle with cursor 5.
- **Opening page 6:** at `0x240550` the game asks "chosen tile below EXIT?" (`v0 < v1`); raising `v1` to 6 makes it play its own transition and
  set `0x391340` = 6. At `0x240104` (page not known, `a1` = page, `a2` = object) our page runs; `a0` = 1 there leaves it and the game returns
  to its top page with the cursor on our tile. The game then zeroes `0x391340`, so `0x240108` writes 6 back.
- **Tile:** panel `0x20C0B8(this, type 3 entry, pressed, 0, alpha)`, shade (type 2 entry) when not focused, icon
  `0x20D6C8(this, entry, number, alpha)`, frame `0x20CD00`. Any width works, and heights 32, 64 and 96. Slide and fade: table `0x351BF0`
  (opening) or `0x351D40` (closing), first and last frame at +4 and +6, alphas at +8 and +12, x offsets at +16 and +20.
- **Icons** (number): 0 TV screen (ours), 1 pad, 2 speaker, 3 film, 4 load and save, 5 to 10 languages. Entry word +4: `0x30019` normal,
  `0x10019` focused, `0x18` pressed.
- **Thin font (0) colours:** `0x29` normal, `0x25` focused. The bold font's colours come out blue or worse in it.
- **Pressed label** (white with a blue glow): not possible with a layout entry; see `glowing_text` (text style fields 0 = 3, 8 = 1, 0x10 = 0x0B).
- **Sounds:** 5 move, 6 confirm, 7 back, volume from `0x1FD1E8(1)`. Requested, not listened to.
- **Prompt bars** (seen working): `0x3509C8` (Confirm, Exit) and `0x350C28` (Confirm, Cancel), four entries each: text, right-aligned text,
  symbol `0x0E` (Cross), symbol `0x0D` (Triangle). They can be changed in RAM; the game's Sound page follows too.

## 12. The Pause menu entry as built (2026-12-16, `kPauses` and `pause_probe` in `bouncer_menu.cpp`)

Run in all three pause menus where the game uses them, by pad, and in kind 1 by keys and mouse in a window too. The game's scripts choose the
kind with `_SYS.set_pause_mode` (seen by watching `0x3918FC`, `work/re/pause_find.py`): 2 from frame 4145 of a new story, in its movies and the
scenes up to the first fight, 1 in that fight, 3 in Survival and Versus, 0 (no pause) in the menus. Later story stages were not looked at.
It replaces the hooks proposed in section 7: fewer are needed, because the game opens page cursor + 1 and puts the cursor back by itself.

| Hook | Kind 1 (fight) | Kind 2 (SKIP) | Kind 3 (plain) | Registers and action |
|---|---|---|---|---|
| frame begins | `0x219DA8` | `0x21A478` | `0x21AB60` | `menu_frame`, prompts, room for the tile |
| labels drawn | `0x21BF50` | `0x21D0B4` | `0x21DFDC` | object `s6`; alpha `f21`, in kinds 2 and 3 `f22`: our tile |
| cursor moves | `0x21B6A4` | `0x21C814` | `0x21D7AC` | `s4` = directions, cleared to take the step; no button is held here |
| framing | `0x21C130` | `0x21D0D4` | `0x21DFFC` | `v0` = 1 skips the game's frame, which has no tile for our cursor |
| unknown page | `0x21A2D4` | `0x21A9AC` | `0x21B0AC` | object `s7`; our page runs, `t1` = 0 stay, 1 to the top page, 4 resume |
| page done | `0x21A318` | `0x21A9F0` | `0x21B0F0` | the game has put page 0 in place of ours: write it back, but not when resuming |

- **Cursor and page:** 4 and 5 in kinds 1 and 3; 5 and 6 in kind 2, whose cursor 4 is SKIP (`t1` = 5 there leaves with result 2).
- **After START on our page** `0x390FB8` must be 0. The next pause starts on the page in it, with a cursor count from beyond the table.
- **Tile:** (128, 240, 384, 64), after the window data is made 64 higher (kind 1: the list in section 7; kind 3: `0x349FE8` +0x14 = 224). Kind 2 has
  an empty place of 192x64 there.
- **Window of our page:** entry flags `0x103` with +4 = (player + 1) << 16 is a fill with a border in the player's colour. Panels (type 3) and
  shades go over it. Panels are built from pieces 32 high: 48 cuts the piece off. Buttons are panels, because the art of type 4 is not loaded.
- **Colours:** labels `0x15`, EXIT `0x05`, shade `0x26` (the Options use `0x17`, `0x07`, `0x46`).
- **Esc** is Start in play and Triangle in a menu. One press only does the first, since the game waits until no button is held (`0x346F74`).

## 13. Japanese menus (2026-12-16; the only other menu language of this disc)

- **Switch:** bit 3 of the byte at `0x3DAAC4` (read by `0x1FD2A0(2)`; bits 0 and 1 subtitles, bit 2 dialog). Setting it in a save state works for
  the next menu that opens; the Options screen on show has its copy at `0x346F78`. `devtest.py shot ... --japanese` does both. By hand:
  LANGUAGE SELECTION, Menus, Japanese, OK.
- **Glyphs:** the Latin fonts stay loaded. Our page list and Graphics page are the same to the pixel as in English, in the Options and in
  the Pause menu with keys in use (`devtest.py check`).
- **Device prompts:** the game draws other arrays, `0x350AF8` and `0x350D58` (Options), `0x349990` and `0x349AF8` (Pause), and puts its own
  words into entries 0 and 1 of its copy while drawing (`0x241548`, `0x220954`; the buffer holds 15 characters, so our line must not go through
  it). `write_japanese` needs no hook: it moves those two entries off the screen (x 1200: at 800 the end of the line for START came back in) and
  makes entry 2, a symbol, a copy of the English line. Off a device without symbols everything is put back as it was.
- **Pause top page** has one entry, and its words are the pointer `*0x345B0C` itself, not a copy, so that is pointed at our line.
- **Words** (pointers): Confirm `*0x345AE0`, Exit `*0x345AE4`, Cancel `*0x345AEC`, the colon `*0x345CD8`; many screens use these. Only the Pause
  prompts use START `*0x345B0C` and "Return to PAUSE MENU" `*0x345B20`.
- **Our Options page with symbols** shows "Confirm" and "Exit" in English: `0x346F78` is not the language there. Our pages are in English too.

## 14. Prompts of the game's other screens (2026-12-16, English only; `device_bar`, `kBarHooks` and `on_probe` in `bouncer_menu.cpp`)

A prompt bar is an array of layout entries (0x3C each): its texts, then their symbols in the same order (+4 = `0x0E` Cross, `0x0D` Triangle,
`0x0F` Square), then an entry without bit 31. A Japanese bar has flag `0x400`. Each screen chooses a bar, has its address in a register, and then
copies and draws one entry after another, every frame. The hook there puts the address of a bar of ours (`0xE0500`, its line at `0xE0700`) in the
register: the game's data stays as it is, so there is nothing to put back for a device with the symbols. The line is built from the game's own words.

| Hook | Register | Screen | Seen with keys |
|---|---|---|---|
| `0x22F604`, `0x22F748` | `s3` | LOAD & SAVE from everywhere; the second one only says Confirm | yes |
| `0x22595C` | `v1` | LANGUAGE SELECTION | yes |
| `0x225108` (list, `0x34C900`) | | the same while it opens and closes | yes |
| `0x26769C` | `s5` | CONTROLLER SETTINGS; its bar `0x3577F0` has a third text, shown with cursor 1 only, that the game fills in (`*0x35723C`) | yes |
| `0x246D38` | `a0` | Story Mode | yes |
| `0x24CB58` | `s4` | Versus Mode: multitap, modes, settings, stage | yes |
| `0x256DA8` | `a0` | Survival Mode | yes |
| `0x25C22C` | `a1` | choice of fighters in Versus and Survival | yes |
| `0x27104C` | `a0` | Survival rankings, and the name for them (Confirm, Undo) | rankings |
| `0x211A08` (list, `0x3484A4`) | | Bouncer Points Exchange | yes |
| `0x20DA60` | | the story's character selection: text `*0x346348`, symbol entry `0x346184` | yes |
| `0x2289E8`, `0x228C30` | | memory card messages: lines `*0x34CE38` (Yes, No) and `*0x34CE54` (press START) | forced |

- **Fixed counts:** some screens draw four or two entries whatever the bar has, and the controller page writes into its third. Entries 1 to 3 of ours
  are empty texts at x 1200.
- **All of these call `menu_frame`** (not the START message), so Enter, Esc and the mouse do what the line says. In a menu Square is Tab or a middle
  click: its key in play, the left button, confirms there. Esc is not Start on these screens.
- **Forced** means a copy of the Options state with another task in the slot of the active one (`0x346F30`): `work/re/prompt_find.py force_skills`.
  The table of tasks is at `0x346F20`.
  `devtest.py --select` is the real character selection: SKIP the first movie of a new story.
- **The row "Test sensitivity"** (drawn at `0x269A28`): text entry `0x35859C` with the text `*0x35723C`, symbol entry `0x358434`, gauge at x 432
  (value `0x346FA0`, filled while Square is held). `write_sensitivity_row` gives the text our line (`0xE0900`) and the symbol no size, at the bar's hook.
- **The memory card messages** (task `0x228270`): `0x390FB8` = 0 Yes or No, 1 press START, 2 checking. `0x346F8C` = 0 skips the check of the card
  (`0x23A098`) and only draws, which is how `CARD_CHECK` in `devtest.py` forces them. No route in the game has shown one.
- **The title is the end of the movie `\MOVIE1\DEMO.DAT`:** "Press START button" is in the pictures of the film, no menu task runs, and the font is not in
  RAM then. So it cannot name a key; Enter is START there instead (`title_frame`, probe `0x29BF90`, a movie's next picture). The player's data is at
  `*0x391710`: name at +`0x17E000`, picture number at +`0x17E094`, of +`0x17E0AC`; the picture is 16-bit, in blocks of 16x16, column by column.
- **Odd and even frames** of these screens are a line apart (interlaced): compare even ones with even ones.
