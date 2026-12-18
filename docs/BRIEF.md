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
  0004 any more. The submodule's working tree must equal all patches applied. To write
  0006 again after a change there: `bash tools/make_patch.sh`.
- `tools/patch_kit.sh` (called by `build.sh`) brings the submodule to the pin plus `patches/` from any state: it compares git
  trees, and puts older patches or edits in a `git stash` there. So write 0006 before running `build.sh` here. `tools/test_patch_kit.sh` checks it.
- `src/pcsettings` is our menu, drawn by the game's own functions. `menu.cpp` is the model
  (pages, rows, cursor) and knows nothing about the game. `bouncer_menu.cpp` hooks the
  Options screen and the three Pause menus at the addresses in `probes.txt` and draws. `game_text.hpp` turns text into
  the game's two-byte characters. Addresses and structures: `OPTIONS_MENU_RE.md`; section 10
  is what calling the game's code proved, sections 11 (Options) and 12 (Pause) are the menu as built.
- Options: the game has cursors 0 to 3 for its tiles and 4 for EXIT; ours is 5 and opens page 6.
- Pause: three menus (fight, scene with SKIP, plain) that are copies of the same code; `kPauses` has
  the addresses of each, `pause_probe` the one set of handlers. `g_paused` says which art is loaded.
  Our drawing uses guest RAM at `0xE0000`, which was zero in every save state looked at.
- `host/port_settings.hpp` (patch 0006) is the only way from the menu to a setting. The game
  thread asks, and the window thread applies it (`port_apply` in `window.cpp`) and writes
  `keys.ini`. New whole-number settings are one line in `kOptions` (`keymap.cpp`), one in the
  enum, `port_option` and `PortSettings`, and one each in `menu.cpp` and `devtest.py`. `keys.ini` owns these settings; the launcher reads and writes the same file.
  Without a window (headless) a value is only remembered for the run.
- Keys and controller buttons: `keymap::Config` (`inputs`, `pad`; `pad_cross = a` lines in
  `keys.ini`). The menu calls `port_settings::bind(action)`; the next press goes to
  `port_bind_event` and nowhere else, and the game gets no input until it is let go.
- `port_settings::menu_frame()` is called once a frame while a menu of the game shows (probe
  `0x240058`). While it is, arrows, Enter = Cross and Esc = Triangle work whatever the keys
  are, the pointer shows, and left and right click confirm and go back. `follows_pointer`
  means that our code places the clicks itself (`pointer()`, `press_confirm()`).
- Prompts: `write_prompts` changes the game's own prompt entries in guest RAM, with
  `port_settings::prompt()`. An empty prompt (PlayStation pad, or no window) keeps the symbols.
- The game's other screens: hooks where each has chosen its prompt bar put one of ours in the register (`device_bar`, `kBarHooks`; `OPTIONS_MENU_RE.md`
  section 14). They call `menu_frame` too. In a menu, Square is Tab or a middle click.
  The title's "Press START button" is part of a film and names no key; Enter is START there (`title_frame`).
- Japanese menus draw other prompt entries: `write_japanese` (`OPTIONS_MENU_RE.md` section 13).
- Where the Pause menus are used: 1 story fights, 2 (SKIP) story movies, 3 Survival and Versus.
- Native 16:9 (`aspect` in `keys.ini`, default 4:3): `src/pcsettings/wide.cpp` and `WIDESCREEN.md`. The game's projection is widened, its 2D layer squeezed, the fight HUD kept at the edges; flat screens and movies are 4:3 with bars.
  The Display page's new row sits between Window Size and VSync.
- Sharp textures (`textures` in `keys.ini`, default 0 Original; Graphics page and launcher; used at the next start, as `PS2_TEX_SHARP`): `sharp_tex` in `gpu.cpp` (patch 0006)
  hooks the toolkit's .png override path. A texture drawn unchanged for 8 frames is copied at 1x and sent to a worker thread (Catmull-Rom, linear alpha, unsharp 0.5);
  the copy is uploaded at a frame's end, 4M texels a frame at most, and drawn from then on. 4x up to 128x128, 2x above. Movies' pictures change too fast and stay 1x.
- Layout units are not picture lines: picture y = layout y * 11 / 12 - 3, of 448.

## Goals (2026-12-17; full evidence in `PORT_GOALS.md`)

| Goal | Status | Next gap |
|---|---|---|
| G1 60 fps | Partial: Auto, 1x and 2x hold 60 in all four fights measured, the train roof included, 2x also at 16:9 (RTX 4070 SUPER, hidden desktop); 3x and 4x removed, too slow | a person playing (`bouncer-c3t`) |
| G2 Settings menu | Scripted work done: all 7 pages, rebinding, mouse, device prompts in Options, all Pause menus (English and Japanese) and the game's other menus (English); `devtest.py check` 50/50 on a free card (2026-12-17 13:21), native 16:9 included | a person playing with it (`bouncer-c3t`) |
| G3 Launcher | Partial: `Play.cmd` builds the launcher, which builds the game and shows the progress; run by script from a clean clone (`devtest.py setup`) | a person clicks through it (`bouncer-c3t`) |
| G4 Playtest-ready | Partial: a clean clone builds with only Git and Python on the PC, in a folder with a space, accent and apostrophe, and runs; save, quit, load and play on works by script; no person has played it | `bouncer-c3t` |
| G5 GitHub-ready | Done as far as the owner wants: GitHub still serves the old commits by id, and the owner lets that be (`bouncer-dd3`) | - |
| G6 Upscaling | Partial: Auto and Spatial are edge-directed (FSR 1 EASU); compared with Off and Sharp at 720p to 4K and 16:9: no seams, halos or wrong bars. Sharp textures built in (2026-12-17, `bouncer-66v`): 60 fps in three fights, the train roof open | speed of the final build on a free card; movies and motion (a person) |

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
  screenshots were sent on 2026-12-16; no comment on the look yet. Resolution, Upscaler
  and Picture Look have since moved from Display to Graphics (our choice, not the owner's).
- Never write our settings into the game's save. A rebind press must not also move or close
  the menu. Check that the fonts have every character used.
- English only (2026-12-16): no more work on the game's Japanese menus. What is there (`write_japanese`, two checks) stays.
- Test from the title and the Pause menu on copies, then say what was and was not tested.
- Sessions keep going on their own and chain; tests are tracked and stay in the repo.
- Push as it is, known bugs included (2026-12-16), and take the private path out of the public history: rewritten and force-pushed the same day, so
  every commit id changed. Old ids in beads: `work/history/commit-map.txt`. Never push an old commit again. GitHub still serves the old commits by
  their id (`bouncer-dd3`). That approval was for these pushes; ask before another.
- 2026-12-17: 3x and 4x are gone: the owner played them and they were unplayable, whatever the frame counter said (it is an average over a second). An old `scale = 3`
  or `4` counts as 2. Sharper textures instead ("natively upscale the textures"): see Next step. No request to GitHub Support about the old commits. The default
  stays 4:3, 16:9 is a choice; the owner plays 16:9 later (4:3 works for them already). Brightness stays: nobody knows of a PS2 or PCSX2 to compare with.

## Testing

- `python tools/devtest.py build`, then `check`. Results build up in
  `build/devtest/results.log`; logs and captures are beside it. It makes its own card, its
  own `keys.ini` and its own save states (`SCENES`: each made from power-on, about 15 s each after a build).
- `check` has two parts. Pad presses at exact frames, with the window code on SDL's dummy
  drivers: one step on every row, saved, loaded again, reset, and the menu's sounds recorded
  at two volumes. Then a real Direct3D window with real keys on a Windows desktop of its own
  (`tools/hidden_desktop.py`, class `Window`), with pictures of what the window shows in
  `build/devtest/shots/window_*.png`: size, VSync, full screen, look, upscaler, frame rate,
  rebinding, clicks and prompts. Controller rebinding and hover run on the dummy drivers
  with a virtual controller and mouse (`run(..., pad=[...])`, `PS2_PAD_SCRIPT`).
- Not proven by it: the visible pointer (pictures do not have it), dragging a slider, the
  wheel, clicks with Overscan Crop on, a real pad of any make, Vulkan, Mute in Background, rumble and dead zone on a real pad, the memory card messages in the course of a game (they are forced), the mouse
  stick settings in play (they are only shown to be saved), and how anything sounds or feels.
- `python tools/devtest.py shot <name> "<frames>" <frame:button> ...` gives a picture sheet.
  `--boot` starts at power-on. Example, the Graphics page: `shot graphics "280"
  10:down 40:down 90:cross 205:down 220:cross`.
  `--select` is the story's character selection, `--title` the title. `--fight`, `--movie`, `--survival` and `--versus` start in play, where `start` opens the Pause menu:
  `shot p "100" --fight 20:start 50:down 65:cross`. `--japanese` has the game's menus in Japanese.
- A story run played on by script, with the picture in its real shape: `work/story.py` and `work/w.py` (see `WIDESCREEN.md`). `work/wide_try.py` runs only the 16:9 checks of `devtest.py` (1 minute).
- `python tools/devtest.py launcher`: the launcher's Aspect ratio row alone.
- `python tools/devtest.py switch [minutes]`: changes the aspect ratio with real keys until the game crashes or the time is over (not part of `check`).
- The fight checks need `work/g1_brawl.state`, which is ignored and only on this computer.
- Sharp textures: `work/tex_sharp.py` (Original and Sharp side by side, `shots/tex_ab_*.png`), `work/tex_motion.py` (16 frames in a row in the brawl and on the train roof,
  `shots/motion_*.png`), `bash work/tex_bench.sh` (rtbench, four fights at 2x, both ways; `work/tex_bench.txt`). Check the card is free first (below).
- `python tools/devtest.py upscalers [part of a name]`: every upscaler on one held picture, 720p to 4K. `setup [disc]`: a first build from a clean clone in the temp folder, through `Play.cmd` and the launcher (3 minutes).
- `python tools/play_on.py <state> <frame> <to frame>` plays the story on by itself (headless) and leaves pictures and states; that is how to reach later scenes.
- `python tools/rtbench.py --hidden ...` measures on the hidden desktop, with pictures at the start and the end. Without `--hidden` it opens a window: ask first.
- `python tools/devtest.py window` is a visible window for a person. Ask the owner first.
- After changing `probes.txt`: copy it to `ps2-native-recomp/games/bouncer/`, then run
  `bash scripts/port.sh bouncer games/bouncer/disc.iso --native-only --no-explore` in the
  submodule.
- Speed is only measured in a real window: `tools/rtbench.py`, `tools/realtime_report.py`.
- `work/` is ignored and large (3.6 GB): old states, logs and the reverse-engineering
  scripts in `work/re/` (`adis.py` disassembles, `ram.py` reads a state, `ents.py` dumps
  layout entries). Never search it whole. `work/g1_brawl.state` is the first fight.

## Dead ends

- Comparing speeds on Auto from a save state: it often drops to 1x in the first second after loading, at any shape. Fix the scale (`--scale 2`) and leave the menus after the fight out (`--segments`).
- Speed measured while something else uses the graphics card: every scene looked up to three times too slow on 2026-12-17. `rtbench.py` warns; repeat a surprising number before acting on it.
- Unpacking with Git Bash's `tar`: it cannot read a zip, and new Git for Windows has no `unzip`. `build.sh` hands the toolkit Windows' own `tar.exe`.
- An absolute path with an apostrophe as an argument of `git`, `clang` and other Windows programs in Git Bash: it is not translated. Use relative paths in scripts.
- The toolkit's `setup.sh` in the GitHub workflow: frippery.org (BusyBox) answers some of GitHub's runners with 403, and it unpacks with the wrong `tar` (above). The workflow gets the compiler only.
- Linking the launcher with `-lxinput`: that is `XINPUT1_3.dll`, which Windows 10 and 11 do not have. This PC has it, so only GitHub showed it.
- Lanczos2 as the Spatial upscaler: nearly the same curve as the Sharp look's cubic.
- Naming the key on the title: the words are in the film's pictures, and the game's font is not in RAM while a film plays.
- A crop given in 640x448 units on a picture of `pictures()`: those are 1280x896 with keys. Use `area()` in `check`.
- Comparing pictures with the render scale on Auto: a busy PC drops one run to 1x. `pictures()` pins it to 2x. Odd frames are a line lower than even ones.
- The small window cannot show the upscaler: a 2x picture is larger than 960x720 and is
  shrunk. Compare in full screen, on the DEFAULT and BACK buttons (the heading is too dark).
- The thin font has no dark colour: greyed-out values are drawn with less alpha.
- Layout entries of type 4 at height 88 show a seam (they are 48 high). Use type 3.
- Fonts 1, 3 and 4 draw garbage through layout entries. The pressed glow needs the text
  style directly (`glowing_text`).
- The game resets page numbers of 5 and up each frame; the hooks at `0x240104` and
  `0x240108` handle that.
- Hover cannot be tested with posted window messages: the player's pointer is elsewhere, so
  Windows takes each move back at once. Hence the `mouse` step of `PS2_PAD_SCRIPT`.
- `--frames-dir` also writes every 60th frame: pick pictures by name, not by order.
- A click posted at (0, 0) is above the window and stalls the game for over a second. It looked like
  a slow Pause page; it was the test. `Window.click` now stays inside.
- The presses in `tools/bench.py` (`PRESS_STORY`) never leave the title on this build: START at 3200
  is not taken. Press it at 3200 and 3420, as `TO_OPTIONS` does.
- A patch made from `git archive` has CRLF changes in every line; use a clone.
- `work/gameplay.state` loads to the title screen, not gameplay: every number from it was
  wrong. Headless speed is not a frame rate.
- Auto scale starting at 4x: each live change recompiled the shaders (1.3 s). It starts at
  2x, drops to 1x when 20 of 30 frames are late, and tries 2x again after 30 s (`host/auto_scale.hpp`).
- `work/g1_story_73600.state` is the end of the station fight: Points Exchange after about 15 s.
- More about speed and saves: end of `PORT_GOALS.md`.
- A 4x copy of every texture: in the train fight the 28M texels of room filled after 143 copies, and all went back to 1x to be made again. Textures over 128x128 get 2x now.
- `devtest.py check` while the owner plays a game (World of Warcraft took 46 % of the card on 2026-12-17 evening): the real-window checks with fixed waits fail, a
  different few each run (49/52, 51/52). The esc of the 16:9 Pause check now waits 2 s. To see what uses the card: the `\GPU Engine(*engtype_3D)` counter by pid.

## Next step

`bouncer-66v`, sharper textures, is built but not closed (2026-12-17). Done: runtime copies, the Textures row (Graphics page, `keys.ini`, launcher), checks.
Evidence: `devtest.py check` has "a change on every row is saved" and "Reset All" with `textures` (ok), Sharp makes 102 copies in the brawl and changes its picture
by 0.96 of 255 with 0 copies in 10 s of a movie (ok), the launcher's Textures row by key and click (ok). Pictures `build/devtest/shots/tex_zoom.png`, `motion_*.png`:
finer posters, walls, roof grating; fine detail changes 2.68 -> 2.98 (brawl) and 2.80 -> 3.06 (train) between frames, which more detail alone gives; no shimmer seen in 16 frames.
rtbench at a fixed 2x, 1920x1080, hidden desktop, card free (1 %), the build with 4x for every texture, Original / Sharp fps (worst ms): brawl 60.01 / 60.11 (16.81 / 16.74),
Versus 60.00 / 60.09 (17.43 / 16.98), station 60.04 / 59.97 (17.97 / 16.83), train roof 60.03 / **56.07 with one frame of 1177 ms** at frame 90398; again 59.71 (worst 18.57,
the room filled after 143 copies). Not explained; then the 2x for large textures went in.
Left: (1) `bash work/tex_bench.sh` with this build on a free card, the train roof three times; if the long frame comes back, find it (it is in the window thread:
`wait_window_ms`); (2) a full `devtest.py check` on a free card (the last two had the owner's game on the card); then close `bouncer-66v`. The default stays Original until then.
What is not pushed yet: `git log origin/main..HEAD`. Ask before the next push.
Waiting for the owner or a person:
1. `bouncer-c3t`: the playtest (`docs/PLAYTEST.md`), by the owner, with 16:9 and switching the aspect ratio, sound, feel, a real pad, and clicking through `Play.cmd` and the launcher.
2. `bouncer-oyc` (deferred): needs a PS2 or PCSX2 to compare with.
