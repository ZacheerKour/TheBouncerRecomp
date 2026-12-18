# Playtest pack

Status: draft for the first human playtest. Everything checked so far is a
scripted pad run on the developer's machine; no person has played this build
end to end yet.

## How to start and send feedback

1. Build from your own USA SLUS-20069 disc with `tools/build.sh` (see
   [README.md](../README.md)); the build creates an 8 MB scratch card at
   `ps2-native-recomp/games/bouncer/bouncer.ps2`.
2. Start `TheBouncerRecomp.exe`. For a logging run, the game also writes a log
   copy to `ps2-native-recomp/games/bouncer/logs/ps2run_<date>_<time>.log`.
3. Set the launcher to **1x native**, **windowed**, **aspect ratio 4:3** for the
   first pass. Leave the F1 overlay's settings at their defaults unless the
   test asks for a change.
4. If something goes wrong, record the time, what you pressed, whether it
   repeats, and keep the newest log. Use the GitHub issue templates ("Game bug
   or visual problem" or "Install or build problem"). Never upload the disc,
   BIOS, game executable or memory card.

For a performance capture, run the scripted route in a window with:

```powershell
$env:PS2_WAIT_STATS = "1"
$env:PS2_PRESENT_LOG = "1"
$env:PS2_FRAME_LOG = "C:\path\to\frames.csv"
cd ps2-native-recomp
.\build\native-bouncer\ps2run.exe games/bouncer/disc/SLUS_200.69 `
  --disc games/bouncer/disc.iso --game-dir games/bouncer `
  --memcard games/bouncer/playtest.ps2 --window --no-record --frames 30000 `
  --press 3200:start:20 --press 3900:cross:15 --press 4400:cross:15
# then add the remaining --press NNNN:cross:10 entries from tools/bench.py
```

Then summarise with `python tools/realtime_report.py --frames ... --log ...`.

## Scripted route to repeat

| Step | Input / timing (60 Hz guest frames) | Expected screen |
|---|---|---|
| Boot | none | Square/DreamFactory logos, opening montage |
| Title | START at about frame 3200 | `Press START button`, The Bouncer logo |
| Main menu | START opens menu around frame 3400 | STORY MODE, VERSUS MODE, SURVIVAL MODE, OPTIONS |
| Story sub-menu | Cross on STORY MODE at ~3900 | NEW GAME, LOAD GAME, EXTRA GAME, EXIT |
| New game | Cross on NEW GAME at ~4400 | DFBC news, satellite/Mikado briefings, bar cutscenes |
| Gameplay | Cross through cutscenes from frame 5200 every 600 | First brawl, Sion/Volt/Kou HUD |
| Pause | START during gameplay (~frame 29000) | PAUSE window: STATUS, TITLE SCREEN, EXTRA SKILLS, EXIT |
| Save | Options > LOAD & SAVE > SAVE > SLOT 1 > save area 01 | `Saving complete.` |
| Load | Story Mode > LOAD GAME > SLOT 1 > 01 > YES (`testcard.ps2` shows `Not Applicable`; use a save made at the post-battle Save screen) | `Loading complete.` then the bar story scene resumes and Cross advances into the next playable plaza fight (scripted 2026-12-16); Options > LOAD & SAVE also reaches `Loading complete.` |
| PC Settings | Options screen: Down from SOUND SETTINGS to the `PC SETTINGS` tile, Cross; Display, Graphics, Performance, Audio, Controls, Buttons and Keys, System; with a controller, the keyboard and the mouse | Each row works at once; a new key or button works and the press does nothing else; the prompts at the bottom name the device in use; Esc and right click go back; values are still set after a restart (`keys.ini`); Text and Menus, Textures and Graphics API say that they wait for the next start; Textures Sharp makes the walls and posters of a fight finer after a second or two, without a pause; F1 still opens the overlay |
| Launcher | Double-click `TheBouncerRecomp.exe` | Art panel, PLAY/SETTINGS/QUIT |

Timings are guest-frame based; the title ignores START during its fade-in.
On screen, three DOWN presses from the main menu reach OPTIONS; Cross opens
it.

## What to look at

- **Picture:** text readable and on screen long enough; no missing textures,
  black movies, misplaced HUD, wrong fade, lines/seams at 1x and 2x.
- **Speed/stutter:** does the title, menu, opening and first brawl look evenly
  paced? Does the in-game play time advance at wall-clock speed? Report any
  1–2 second stall or audio dropout.
- **Sound:** BGM, menu sounds, hits, voice and the opening movie's audio;
  crackles, silence or wrong pitch.
- **Controls/prompts:** keyboard and pad (if you have one), prompts match the
  device you used, pause open/close, no stray press after closing a menu,
  rebind a key in the F1 overlay and check it persists after restart.
- **Saves:** save, quit, reopen, load and **continue playing** for at least a
  minute. Also try an empty/unformatted card with a scratch copy, not the
  only copy of a save.
- **Settings:** change every launcher and F1 overlay row, restart, check it
  was kept; check the memory card hash is unchanged by changing PC settings.
- **Long session:** 30–60 minutes of free play, including a new scene/area if
  you can reach one: watch for crashes, memory growth and frame-time drift.

## Known issues (do not duplicate)

- PC Settings has a `PC SETTINGS` tile on the game's Options page (Down from
  the bottom row, Cross/Enter opens it) and the F1 fallback, the page is
  drawn by the game. The pause menu entry is not made yet.
- `Play.cmd` gets the tools and builds the launcher; the launcher then builds the
  game and shows the progress. Run by a script on a clean clone, not by a person.
- Real-time 60 fps pacing: Auto/1x/2x hold 60 on the reference GPU
  in the four fights measured. 3x and 4x were too slow to play and are gone.
- Scripted save-resume now passes with a story save (`Bar - "Fate"`), but
  audio output, a clean-clone build and a human play-through have not been
  verified.
- Native 16:9 (Aspect Ratio) was only checked by script. Please look for holes
  or missing people at the sides, HUD or text in a wrong shape, and a wrong
  shape of the picture when a scene, a movie or a menu begins. A change in the
  Pause menu is complete once the game goes on. Please also switch it often, in
  menus, fights and movies (PC SETTINGS, Display): 3165 changes by script did
  not crash it.
- The gamepad launcher path has not been tested with a physical pad.

## What has only been tested by script

Title, main menu, OPTIONS sub-pages (Controller, Sound, Language, Load & Save),
Story Mode intro to first brawl, Pause Menu, one save slot write and load
message, and the launcher window. No human has confirmed feel, audio, or
long-session stability.
