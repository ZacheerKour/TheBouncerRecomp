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

## 7. Pause menu (brief, mostly INFERRED)
Strings "SKIP", "CONTINUE", "END GAME", "LOAD", "SAVE?"(SAVE) live in the same message pool (pointer pool 0x34cd00..0x34ce70). Code that references that pool: 0x234bc0 (~0x850 bytes, text-item draw using
0x20ae78/0x205470/0x204870, reads 0x391248), 0x2302c4, 0x231db4, 0x2338c8, 0x2345ec, 0x235c48, 0x236368, 0x2380cc (all in the 0x22xxxx..0x238xxx range = Load/Save/memory-card messaging). I did not identify the pause menu's tile functions or cursor global; `work/g1_brawl.state` was not analysed.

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
