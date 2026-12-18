#!/usr/bin/env python3
"""Local test bench: build, drive and check the port without touching the player's window, memory card or keys.ini.

  python tools/devtest.py build        rebuild the runner after a source change (no new translation), log in build/devtest/build.log
  python tools/devtest.py check        run the regression checks, exit 1 on a failure
  python tools/devtest.py shot <name> "<frames>" <frame:button> ...
                                       start in the game's Options screen, press buttons, and put the frames in shots/<name>.png
                                       (frames count from the start of the scene; --boot: from power-on instead; --fight, --movie, --survival,
                                       --versus: from a scene where start opens the game's Pause menu 1, 2, 3 and 3; --select: the story's
                                       character selection; --japanese: with Japanese menus,
                                       not with --boot)
  python tools/devtest.py upscalers [<part of a name>] ...
                                       pictures of every output upscaler at 720p to 4K, 3440x1440 and 16:9, in the title, a menu and a fight
  python tools/devtest.py setup [<disc>]
                                       a first build from a clean clone in the temp folder, through Play.cmd and the launcher (minutes; downloads)
  python tools/devtest.py launcher     the launcher's Aspect ratio and Textures rows alone (part of check); pictures in shots/launcher_*.png
  python tools/devtest.py switch [<minutes>]
                                       changes the aspect ratio until the game crashes or the time (10) is over
  python tools/devtest.py window       a visible window for a person: starts in the Options screen, with its own card and keys.ini,
                                       both kept for the next run

Everything it writes stays in build/devtest (ignored by git); results.log has one line per check run. Needs Pillow.
"check" runs the real window code twice: on SDL's dummy drivers (pad presses at exact frames), and as a real window with real keys on a
Windows desktop of its own (hidden_desktop.py; pictures of that window in shots/window_*.png). Nothing on screen and no sound.
"""
import array
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

import hidden_desktop

ROOT = Path(__file__).resolve().parent.parent
KIT, WORK = ROOT / "ps2-native-recomp", ROOT / "build/devtest"
GAME, SHOTS = KIT / "games/bouncer", WORK / "shots"
EXE = KIT / "build/native-bouncer/ps2run.exe"
CARD = WORK / "card.ps2"
# where a run can start: the frame of its save state, and the presses that lead there from power-on, or what to write into the RAM of the Options scene
TITLE = ["3200:start", "3420:start"]
# the check of the memory card in place of the Options, past its check and showing a message; no presses lead there (docs/OPTIONS_MENU_RE.md section 14)
CARD_CHECK = {0x346F30: 0x228270, 0x39129C: 0, 0x346F70: 1, 0x346F80: 1, 0x346F8C: 0}
SCENES = {
    "boot": (0, None),
    "title": (3150, []),  # "Press START button", the end of the opening movie
    "options": (3950, [*TITLE, "3590:down", "3650:down", "3710:down", "3770:cross"]),  # the Options screen, cursor on CONTROLLER SETTINGS
    "fight": (28600, None),  # work/g1_brawl.state, in the first fight: Pause menu 1
    "movie": (6000, [*TITLE, "3650:cross", "3900:cross"]),  # the first movie of the story: Pause menu 2, with SKIP
    "select": (6300, [*TITLE, "3650:cross", "3900:cross", "6020:start", "6050:down", "6070:cross"]),  # that movie skipped: the story's character selection
    "survival": (4700, [*TITLE, "3590:down", "3650:down", *(f"{f}:cross" for f in (3760, 3950, 4070, 4190))]),  # Pause menu 3
    "versus": (5700, [*TITLE, "3590:down", *(f"{f}:cross" for f in (3700, 3900, 4020)), *(f"{f}:down" for f in range(4150, 4290, 20)),
                      *(f"{f}:cross" for f in range(4320, 5200, 120))]),  # 3 too
    "card_full": (3950, {**CARD_CHECK, 0x390FB8: 0}),  # "Do you want to commence the game anyway?"
    "card_none": (3950, {**CARD_CHECK, 0x390FB8: 1}),  # "To commence the game anyway, press the START button"
}
DEFAULTS = {"fullscreen": "off", "window_height": "720", "aspect": "0", "vsync": "2", "overscan": "0", "scale": "auto", "upscaler": "auto", "look": "sharp_edges", "sharp_2d": "sharp",
            "show_fps": "0", "graphics_api": "0", "volume": "100", "mute_in_background": "0", "rumble": "100", "stick_deadzone": "0",
            "mouse_stick": "off", "mouse_speed": "1", "mouse_invert": "off", "textures": "0"}
TO_MENU = "down down cross"  # from the Options screen to the top page of PC SETTINGS
# one step on every row, from that page; Full Screen comes last on its page, because it greys out Window Size
CHANGE_ALL = ("cross down right down right down right down right up up up up right triangle "
              "down cross right down right down right down right down right triangle "
              "down cross right down right triangle "
              "down cross left down right triangle "
              "down cross left down right down right down right down right triangle")
CHANGED = {"fullscreen": "on", "window_height": "480", "aspect": "1", "vsync": "0", "overscan": "3", "scale": "1", "upscaler": "spatial", "look": "crisp", "sharp_2d": "sharpest",
           "show_fps": "1", "graphics_api": "1", "volume": "95", "mute_in_background": "1", "rumble": "90", "stick_deadzone": "5",
           "mouse_stick": "left", "mouse_speed": "1.1", "mouse_invert": "x", "textures": "1"}


def timed(words, at=10):
    """Pad presses for run(), with time for a page to open; returns them and the frame after the last."""
    presses = []
    for word in words.split():
        presses.append(f"{at}:{word}")
        at += {"cross": 80 if len(presses) < 4 else 40, "triangle": 40}.get(word, 14)
    return presses, at


def later(presses, start):
    return [f"{int(p.split(':', 1)[0]) + start}:{p.split(':', 1)[1]}" for p in presses]


def game_args(card):
    return [str(EXE), "games/bouncer/disc/SLUS_200.69", "--disc", "games/bouncer/disc.iso", "--game-dir", "games/bouncer", "--memcard", str(card), "--no-record"]


def japanese(scene):
    """A copy of a scene's state with the game's menus in Japanese."""
    state = scene_state(scene)
    data = bytearray(state.read_bytes())
    data[0x5C4 + 0x3DAAC4] |= 8
    if scene == "options":
        data[0x5C4 + 0x346F78] = 1  # the Options screen has already read it
    copy = WORK / f"japanese_{state.name}"
    copy.write_bytes(data)
    return copy


def run(name, frames, presses, *extra, keys=None, scene="options", sound=None, pad=(), in_japanese=False):
    """One run to the given frame of a scene on a fresh card; returns its log. With keys (a file) the window code runs, hidden; sound is a file for what the
    sound device gets (raw 16-bit samples); pad has steps for a virtual controller, such as "40 button 0 a 4"."""
    card = WORK / "cards" / f"{name}.ps2"
    card.parent.mkdir(parents=True, exist_ok=True)
    if not CARD.exists():
        subprocess.run([sys.executable, str(KIT / "scripts/mcformat.py"), str(CARD)], check=True)
    shutil.copy(CARD, card)
    start = SCENES[scene][0]
    args = game_args(card) + ["--frames", str(start + frames), *extra]
    if start:
        args += ["--load-state", str((japanese if in_japanese else scene_state)(scene))]
    for p in later(presses, start):
        args += ["--press", p + ":4"]
    env = {k: v for k, v in os.environ.items() if not k.startswith("PS2_") or k == "PS2_PAD_LOG"}
    if keys:
        args.append("--window")
        env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", PS2_SDL_RENDERER="1", PS2_KEYS=str(keys))
        if pad:
            script = WORK / f"{name}.pad"
            script.write_text("".join(f"{int(s.split(' ', 1)[0]) + start} {s.split(' ', 1)[1]}\n" for s in ("0 plug 0", *pad)), encoding="utf-8")
            env.update(PS2_PAD_SCRIPT=str(script), PS2_PAD_NO_HARDWARE="1")
        if sound:
            env.update(SDL_AUDIODRIVER="disk", SDL_DISKAUDIOFILE=str(sound))
    log = WORK / f"{name}.log"
    with open(log, "wb") as out:
        code = subprocess.run(args, cwd=KIT, env=env, stdout=out, stderr=subprocess.STDOUT, timeout=300).returncode
    text = log.read_text(encoding="utf-8", errors="replace")
    if code:
        sys.exit(f"devtest: {name} ended with {code}, see {log}")
    return text


def scene_state(scene="options"):
    """The save state of a scene, made again after a build (about 15 s)."""
    if scene == "fight":
        return ROOT / "work/g1_brawl.state"
    state, (frame, presses) = WORK / f"{scene}.state", SCENES[scene]
    if isinstance(presses, dict):
        data = bytearray(scene_state().read_bytes())
        for address, value in presses.items():
            data[0x5C4 + address:0x5C8 + address] = value.to_bytes(4, "little")
        state.write_bytes(data)
    elif not state.exists() or state.stat().st_mtime < EXE.stat().st_mtime:
        run(scene, frame + 10, presses, "--save-state", f"{frame}:{state}", scene="boot")
    return state


class Window:
    """The game in a real window on the hidden desktop, from a scene on, driven with keys. Use with "with"."""
    KEYS = {"left": 0x25, "up": 0x26, "right": 0x27, "down": 0x28, "enter": 0x0D, "e": 0x45, "k": 0x4B, "esc": 0x1B, "tab": 0x09, "f1": 0x70, "f2": 0x71}

    def __init__(self, name, keys, scene="options", *extra, **more):
        """extra: arguments for the game; more: variables for its environment."""
        hidden_desktop.move_thread_there()
        state, card, self.log = scene_state(scene), WORK / "cards" / f"{name}.ps2", WORK / f"{name}.log"
        shutil.copy(CARD, card)
        env = {k: v for k, v in os.environ.items() if not k.startswith("PS2_") or k == "PS2_PAD_LOG"}
        # no sound, and no pad: the player may be using it in another game
        env.update(SDL_AUDIODRIVER="dummy", PS2_KEYS=str(keys), SDL_XINPUT_ENABLED="0", SDL_DIRECTINPUT_ENABLED="0", SDL_JOYSTICK_HIDAPI="0", SDL_JOYSTICK_RAWINPUT="0", **more)
        with open(self.log, "wb") as out:
            self.process = hidden_desktop.Process(game_args(card) + ["--window", "--load-state", state, *extra], KIT, env, out)

    def __enter__(self):
        if not self.wait("[state] loaded", 60):
            self.process.kill()
            sys.exit(f"devtest: the window run did not start, see {self.log}")
        self.hwnd = hidden_desktop.find_window(self.process.pid)
        time.sleep(2)
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        """The window's own close button; returns the exit code."""
        if self.process.poll() is None:
            hidden_desktop.u32.PostMessageW(self.hwnd, 0x10, 0, 0)
            try:
                self.process.wait(20)
            except subprocess.TimeoutExpired:
                self.process.kill()
        return self.process.poll()

    def text(self):
        return self.log.read_text(encoding="utf-8", errors="replace")

    def wait(self, line, seconds=10):
        end = time.time() + seconds
        while line not in self.text():
            if time.time() > end or self.process.poll() is not None:
                return False
            time.sleep(0.1)
        return True

    def press(self, *names, then=0.4):
        for name in names:
            arrow = self.KEYS[name] in range(0x25, 0x29)
            hidden_desktop.key(self.hwnd, self.KEYS[name], True, arrow)
            time.sleep(0.1)
            hidden_desktop.key(self.hwnd, self.KEYS[name], False, arrow)
            time.sleep(then)

    def place(self, x, y):
        """A place in the units of the game's menus (640 across, 11 lines of the picture are 12 of them) as one in the window."""
        w, h = hidden_desktop.client_size(self.hwnd)
        shown = min(w, h * 4 / 3)
        at = round((w - shown) / 2 + x * shown / 640), round((h - shown * 3 / 4) / 2 + (y * 11 / 12 - 3) * shown * 3 / 4 / 448)
        return at

    def click(self, x=320, y=20, button=0, then=0.4):
        """button: 0 left, 1 right, 2 middle. A move alone does not arrive: the player's pointer is elsewhere, so Windows takes it back at once.
        Stay inside: (0, 0) is above the window, and a click there holds the game up for a second."""
        at = self.place(x, y)
        hidden_desktop.mouse(self.hwnd, None, False, *at)
        hidden_desktop.mouse(self.hwnd, button, True, *at)
        if button:
            time.sleep(0.1)
        hidden_desktop.mouse(self.hwnd, button, False, *at)
        time.sleep(then)

    def picture(self, name):
        w, h, data = hidden_desktop.picture(self.hwnd)
        image = Image.frombuffer("RGB", (w, h), data, "raw", "BGRX", 0, 1)
        SHOTS.mkdir(parents=True, exist_ok=True)
        image.save(SHOTS / f"window_{name}.png")
        return image


def light(image):
    """How bright a picture is, of 255: the Pause menu darkens the game behind it."""
    return ImageStat.Stat(image.convert("L")).mean[0]


def saved(keys, names=DEFAULTS):
    lines = (line.split("=", 1) for line in keys.read_text(encoding="utf-8").splitlines() if "=" in line and not line.startswith("#"))
    values = {k.strip(): v.strip() for k, v in lines}
    return {s: values.get(s) for s in names}


def pictures(name, frames, presses, scene="options", **more):
    """One run as in run(); returns its pictures at these frames."""
    start, folder = SCENES[scene][0], SHOTS / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    at = [a for f in frames for a in ("--frame-at", str(start + f))]
    if (keys := more.get("keys")) and not keys.exists():
        keys.write_text("scale = 2\n", encoding="utf-8")  # Auto goes to 1x on a busy PC, and then no picture is like another
    run(name, max(frames) + 2, presses, "--frames-dir", str(folder), *at, scene=scene, **more)
    return [Image.open(folder / f"frame_{start + f:05d}.ppm").convert("RGB") for f in frames]


def check():
    results = []

    def expect(what, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {what}" + ("" if got == want else f": got {got}, expected {want}"))

    git_bash = Path(os.environ.get("ProgramFiles", "")) / "Git/bin/bash.exe"  # plain "bash" can be WSL's
    bash = str(git_bash) if git_bash.exists() else "bash"
    unit = subprocess.run([bash, "tests/run.sh"], cwd=ROOT, capture_output=True)
    expect("unit tests (menu model, Auto scale)", unit.returncode, 0)
    kit = subprocess.run([bash, "tools/test_patch_kit.sh"], cwd=ROOT, stdout=subprocess.DEVNULL)
    expect("patches go on a clean, a patched and an older toolkit folder", kit.returncode, 0)

    mine = [p for p in (GAME / "bouncer.ps2", GAME / "keys.ini") if p.exists()]
    players = [p.read_bytes() for p in mine]
    keys = WORK / "keys.ini"
    keys.unlink(missing_ok=True)
    presses, end = timed(f"{TO_MENU} {CHANGE_ALL}")
    log = run("change", end + 20, presses, keys=keys)
    expect("the changes of the picture apply at once",
           [w in log for w in ("[window] full screen on", "switched live to 1x", "upscaler: spatial (2)", "picture look 0", "overscan crop: 3%")], [True] * 5)
    expect("a change on every row is saved", saved(keys), CHANGED)
    presses, end = timed(f"{TO_MENU} up up cross cross cross")  # System, Reset All Settings, twice
    log = run("default", end + 20, presses, keys=keys)
    expect("saved settings load at the next start",
           [w in log for w in ("upscaler: spatial (2) from keys.ini", "resolution 1x from", "mouse stick left", "full screen off")], [True] * 4)
    expect("Reset All Settings resets and saves every row", saved(keys), DEFAULTS)
    card = (WORK / "cards/default.ps2").read_bytes()
    expect("changing settings leaves the memory card alone", card == CARD.read_bytes(), True)
    # Buttons and Keys with a controller: the press that chooses a button does only that, and the new button works at once
    steps, at = [], 10
    for word in "dpdown dpdown a dpdown dpdown dpdown dpdown dpdown a a b dpdown b righttrigger dpdown dpdown a x".split():
        steps.append(f"{at} axis 0 {word} 32767 6" if word.endswith("trigger") else f"{at} button 0 {word} 6")
        at += 80 if word == "a" and len(steps) < 10 else 24
    keys.unlink()
    log = run("rebind", at + 20, [], keys=keys, pad=steps)
    expect("controller buttons can be changed, and swap", saved(keys, ["pad_cross", "pad_circle", "pad_r2", "pad_square", "pad_triangle"]),
           {"pad_cross": "b", "pad_circle": "righttrigger", "pad_r2": "a", "pad_square": "x", "pad_triangle": "y"})
    keys.unlink()

    # the mouse picks what it is over: the tile, the Audio page and a row of it, each then pressed with the controller
    steps = []
    for at, y in ((20, 320), (110, 198), (150, 130)):
        steps += [f"{at} mouse 150 {round((y * 11 / 12 - 3) * 720 / 448)}", f"{at + 10} button 0 a 6"]
    run("hover", 180, [], keys=keys, pad=steps)
    expect("the mouse chooses what it is over", saved(keys, ["mute_in_background", "volume"]), {"mute_in_background": "1", "volume": "100"})
    keys.unlink()

    # each Pause menu: our page, a change, START resumes; paused again, the top page is back; a change there, and back out with Triangle
    presses, at = [], 20
    for word in "start left down cross down down down cross left start start left down cross down cross down right triangle triangle triangle".split():
        presses.append(f"{at}:{word}")
        at += {"start": 40, "cross": 40, "triangle": 40}.get(word, 14)
    for scene in ("fight", "movie", "survival"):
        dark, resumed = map(light, pictures(f"pause_{scene}", (44, at + 20), presses, scene, keys=keys))
        expect(f"PC SETTINGS in the Pause menu of a {scene} scene: changes on two visits, and the game goes on",
               [saved(keys, ["volume", "upscaler"]), resumed > 1.5 * dark], [{"volume": "95", "upscaler": "spatial"}, True])
        keys.unlink()

    # Japanese menus: the game's top page, then PC SETTINGS and its Graphics page, which have to look as they do in English
    for scene, top, to_menu in (("options", 5, ["10:down", "24:down", "40:cross"]), ("fight", 45, ["20:start", "50:down", "65:cross"])):
        presses = [*to_menu, "120:down", "135:cross"]
        english, theirs = (pictures(f"{'japanese' if j else 'english'}_{scene}", (top, 110, 160), presses, scene, keys=keys, in_japanese=j) for j in (False, True))
        strips = [p.crop((0, p.height * 415 // 448, *p.size)).tobytes() for p in (english[0], theirs[0])]
        expect(f"Japanese menus, {scene} scene: the prompts name the keys, and our pages are as in English",
               [english[0].tobytes() != theirs[0].tobytes(), strips[0] == strips[1], *(x.tobytes() == y.tobytes() for x, y in zip(english[1:], theirs[1:]))], [True] * 4)
        keys.unlink(missing_ok=True)

    # the game's other screens: the line of LOAD & SAVE is that of SOUND SETTINGS (whose bar is written another way), those of the Survival menus are as in the Options
    def strip(picture):  # compare even frames with even ones: the odd ones are a line lower
        return picture.crop((0, picture.height * 415 // 448, *picture.size)).tobytes()

    def area(picture, box):  # the box is for a picture of 640x448
        w, h = picture.size
        return picture.crop((box[0] * w // 640, box[1] * h // 448, box[2] * w // 640, box[3] * h // 448))

    def coloured(picture, box=(0, 415, 640, 448)):  # the symbols are, the words are grey
        red, green, blue = area(picture, box).split()
        return max(ImageChops.difference(green, other).getextrema()[1] for other in (red, blue)) > 20

    to_load = ["10:right", "40:cross"]
    load = pictures("load_keys", (150,), to_load, keys=keys)[0]
    keys.unlink()
    symbols = pictures("load_symbols", (150,), to_load)[0]
    menu, sound = pictures("sound_keys", (6, 150), ["10:down", "40:cross"], keys=keys)
    keys.unlink()
    expect("LOAD & SAVE names the keys, and shows the console's symbols without them",
           [strip(load) == strip(sound), coloured(load), coloured(symbols)], [True, False, True])
    modes, fighters = pictures("survival_keys", (3940, 4060), SCENES["survival"][1][:-1], "boot", keys=keys)
    keys.unlink()
    expect("so do the menus of Survival Mode", [strip(modes) == strip(menu), strip(fighters) == strip(load)], [True] * 2)
    device = pictures("load_devices", (150, 260, 450), [], keys=keys, pad=["10 button 0 dpright 6", "40 button 0 a 6", "200 mouse 300 300", "210 mouse 340 320", "400 button 0 dpleft 6"])
    keys.unlink()
    expect("and the line changes with the device: controller, mouse, controller", [strip(device[0]) != strip(load), strip(device[0]) != strip(device[1]), strip(device[0]) == strip(device[2])], [True] * 3)

    for scene in ("card_full", "card_none"):  # the last line has the names, the message above it is the same for all
        pad, keyboard = (pictures(scene, (40,), [], scene, keys=keys, **more)[0] for more in ({"pad": ["20 button 0 dpup 4"]}, {}))
        keys.unlink()
        expect(f"the memory card message {scene} names the button of the device",
               [coloured(pad, (40, 80, 600, 270)), *(area(pad, box).tobytes() == area(keyboard, box).tobytes() for box in ((0, 80, 640, 300), (0, 300, 640, 360)))], [True, True, False])

    # "Test sensitivity" in CONTROLLER SETTINGS has a symbol of its own
    row, gauge = (228, 206, 430, 230), (436, 218, 588, 226)
    to_row = ["10:cross", "120:cross", "220:down"]
    symbols = pictures("row_symbols", (270,), to_row)[0]
    named = pictures("row_devices", (270, 330, 390), to_row, keys=keys, pad=["280 mouse 300 600", "290 mouse 340 620", "340 button 0 dpleft 6"])
    keys.unlink()
    words = [area(p, row).tobytes() for p in named]
    expect("the row Test sensitivity names the button of the device, and has the symbol without one",
           [coloured(symbols, row), [coloured(p, row) for p in named], words[0] != words[1], words[0] == words[2]], [True, [False] * 3, True, True])

    loudness = []  # of the sounds of moving through the menu: the Options screen has no music
    presses, end = timed(TO_MENU + " down" * 12)
    for volume in (100, 50):
        keys.write_text(f"volume = {volume}\n", encoding="utf-8")
        sound = WORK / "sound.raw"
        run("volume", end, presses, keys=keys, sound=sound)
        samples = array.array("h", sound.read_bytes())
        loudness.append((sum(v * v for v in samples) / len(samples)) ** 0.5)
    expect("the menu's sounds are heard, at Volume 50 half as loud", loudness[0] > 50 and 0.45 < loudness[1] / loudness[0] < 0.55, True)
    print(f"     loudness {loudness[0]:.0f} and {loudness[1]:.0f}")

    keys.write_text("scale = 4\n", encoding="utf-8")
    expect("a 4x from an older version starts at 2x", "resolution 2x from" in run("old_scale", 3, [], keys=keys), True)
    keys.unlink()
    with Window("window", keys) as w:
        w.press("down", "down")
        w.press("enter", "enter", then=1.5)  # the Display page
        windowed = w.picture("display")
        expect("the window shows the Display page", max(high for _, high in windowed.getextrema()) > 100, True)
        w.press("down", "right", then=1)
        larger = w.picture("larger").size
        w.press("left", then=1)
        expect("Window Size changes the window", [larger, w.picture("again").size], [(1280, 960), windowed.size])
        w.press("down", "right", then=1)
        wide = w.picture("aspect").size
        w.press("left", then=1)
        expect("Aspect Ratio changes the window", [wide, w.picture("aspect_back").size], [(1280, 720), windowed.size])
        w.press("down", "right")
        expect("VSync changes how pictures are presented", w.wait("presenting with Immediate"), True)
        w.press("up", "up", "up", "right")
        on = w.wait("[window] full screen on")
        time.sleep(1)
        full = w.picture("fullscreen")
        size = tuple(hidden_desktop.u32.GetSystemMetrics(i) for i in (0, 1))
        expect("Full Screen fills the screen", [on, full.size == size, max(high for _, high in full.getextrema()) > 100], [True] * 3)

        # the DEFAULT and BACK buttons do not change by themselves; full screen, since a small window shrinks the picture and no upscaler runs then
        def part(name, top, bottom):
            image = w.picture(name)
            return image.crop((0, int(image.height * top), image.width, int(image.height * bottom)))

        def difference(x, y):
            return max(high for _, high in ImageChops.difference(x, y).getextrema())

        w.press("e", "down", "enter", then=0.8)  # Graphics
        w.press("down", "down", then=0.6)
        sharp = part("look_sharp", 0.75, 0.9)
        w.press("right", then=1)
        crisp = part("look_crisp", 0.75, 0.9)
        w.press("up", "right", then=1)
        spatial = part("upscaler_spatial", 0.75, 0.9)
        w.press("right", then=1)
        cubic = part("upscaler_cubic", 0.75, 0.9)
        most = [difference(sharp, crisp), difference(crisp, spatial), difference(crisp, cubic), difference(spatial, cubic)]
        print(f"     largest difference of 255: look sharp to crisp {most[0]}, crisp to spatial upscaler {most[1]}, to cubic {most[2]}, spatial to cubic {most[3]}")
        expect("Picture Look and Upscaler change the presented picture", [n > 10 for n in most], [True] * 4)
        w.press("e", "down", "enter", then=0.8)  # Performance
        without = part("no_fps", 0, 0.13)
        w.press("right", then=2.5)
        expect("Show Frame Rate puts a number over the picture", difference(without, part("fps", 0, 0.13)) > 50, True)
        typed = part("prompt_keys", 0.9, 1)
        w.press("esc", then=0.8)
        w.click(300, 80 + 36 * 3 + 16, then=0.8)  # Audio
        clicked = part("prompt_mouse", 0.9, 1)
        w.click(272 + 336 / 4, 96)  # a quarter along the Volume slider
        w.click(450, 132)  # Mute in Background: on
        w.click(290, 132)  # its left arrow: off
        w.click(450, 132)
        w.click(500, 300)  # nothing is there
        expect("clicks move a slider and change a row, in full screen", saved(keys, ["volume", "mute_in_background"]), {"volume": "25", "mute_in_background": "1"})
        expect("the prompts change with the device in use", difference(typed, clicked) > 50, True)
        w.click(100, 400)  # DEFAULT
        w.click(button=1, then=0.8)
        w.click(300, 96, then=0.8)  # right click went back, so this is Display
        w.press("left")
        off = w.wait("[window] full screen off")
        time.sleep(1)
        expect("Full Screen off gives the window back", [off, w.picture("again").size], [True, windowed.size])
        w.press("e", *["down"] * 5, "enter", then=0.8)  # Buttons and Keys
        w.press("enter", "k", "k", "f2", "esc")  # Cross = K; K asks again, F2 is refused, Esc leaves it
        w.picture("keys")
        expect("a key can be changed, works at once, and the program's keys are refused",
               [saved(keys, ["cross"])["cross"], "picture look" in w.text().split("Cross: K")[-1]], ["K", False])
        w.press("down", "k")  # Circle
        w.click(button=2)
        w.press("down", "k", "e")  # Square = E, so Circle (now only the middle button) keeps it
        expect("a mouse button can be chosen, and a swap gives the other action the old keys", saved(keys, ["circle", "square"]), {"circle": "Middle Mouse", "square": "E"})
        w.press(*["up"] * 4, "k")  # past the header to BACK, then DEFAULT
        expect("DEFAULT gives every key back", saved(keys, ["cross", "circle", "square"]),
               {"cross": "Space, Enter, Keypad Enter", "circle": "E, Middle Mouse", "square": "Left Mouse"})
        w.click(620, 316)  # the sign for more rows, below R1
        w.press("enter", "k")
        expect("a click on the sign for more rows goes to the next one", saved(keys, ["l2"])["l2"], "K")
        w.click(100, 400)
        w.press("e", "e", then=1)
        expect("the close button ends the game", w.close(), 0)
    values = saved(keys)
    expect("the window's changes are saved", [values["fullscreen"], values["upscaler"], values["look"]], ["off", "sharp", "crisp"])

    keys.unlink()
    with Window("pause_window", keys, "fight") as w:
        playing = light(w.picture("fight"))
        w.press("esc", then=1)  # Esc is Start in play and goes back in a menu: one press must not do both
        paused = light(w.picture("pause"))
        w.press("down", "enter", then=0.8)
        w.press("down", "down", "down")
        w.press("enter", then=0.8)  # Audio
        w.press("left")
        w.picture("pause_audio")
        w.press("esc", "esc", then=0.8)
        w.click(320, 272, then=0.8)  # the tile
        w.click(300, 80 + 36 * 2 + 16, then=0.8)  # Performance
        w.click(450, 96)
        w.picture("pause_performance")
        expect("the Pause menu's pages work with keys and with the mouse", saved(keys, ["volume", "show_fps"]), {"volume": "95", "show_fps": "1"})
        w.click(button=1, then=0.8)
        w.click(button=1, then=0.8)
        still = light(w.picture("pause_back"))
        w.click(416, 208, then=1)  # EXIT
        clicked = light(w.picture("resumed"))
        w.press("esc", then=1)
        again = light(w.picture("pause_again"))
        w.press("esc", then=1)
        back = light(w.picture("resumed_again"))
        print("     brightness " + " ".join(f"{n:.0f}" for n in (playing, paused, still, clicked, again, back)))
        expect("Esc and EXIT pause and resume the fight", [n * 1.5 < playing for n in (paused, still, clicked, again, back)], [True, True, False, True, False])

    # native 16:9: the same moment at 4:3 and at 16:9, whose middle three quarters must be the 4:3 picture
    open_display, _ = timed("start down down down down cross cross", 70)
    shapes = {}
    for aspect in (0, 1):
        keys.write_text(f"scale = 2\naspect = {aspect}\n", encoding="utf-8")
        shapes[aspect] = pictures(f"aspect_{aspect}", [60, 330], open_display, "fight", keys=keys)
    (fight, page), (wide_fight, wide_page) = shapes[0], shapes[1]
    size = fight.size

    def off(narrow, wide, box, wide_box):  # the mean difference, of 255
        return sum(ImageStat.Stat(ImageChops.difference(area(narrow, box).resize(size), area(wide, wide_box).resize(size))).mean) / 3

    middle, stretched = (off(fight, wide_fight, (0, 120, 640, 448), box) for box in ((80, 120, 560, 448), (0, 120, 640, 448)))
    left, right = off(fight, wide_fight, (16, 18, 64, 66), (12, 18, 48, 66)), off(fight, wide_fight, (576, 18, 624, 50), (592, 18, 628, 50))
    menu = off(page, wide_page, (16, 30, 624, 420), (92, 30, 548, 420))
    print(f"     16:9 against 4:3: middle of the scene {middle:.1f} (stretched it would be {stretched:.1f}), faces of the HUD {left:.1f} and {right:.1f}, Display page {menu:.1f}")
    expect("at 16:9 the scene shows more at both sides, and the HUD and the menu keep their shape", [middle < stretched / 2, left < 8, right < 8, menu < 4], [True] * 4)
    expect("a movie stays 4:3", "the picture is 16:9" in run("aspect_movie", 120, [], keys=keys, scene="movie"), False)

    # Sharp textures (used from the start): the runtime makes its copies in a fight and draws them, and leaves a movie's pictures alone
    looks = {}
    for textures in (0, 1):
        keys.write_text(f"scale = 2\ntextures = {textures}\n", encoding="utf-8")
        looks[textures] = pictures(f"textures_{textures}", [400], [], "fight", keys=keys)[0]
    made = re.findall(r"sharp textures: (\d+) made", (WORK / "textures_1.log").read_text(encoding="utf-8", errors="replace"))
    changed = sum(ImageStat.Stat(ImageChops.difference(looks[0], looks[1])).mean) / 3
    movie = re.findall(r"sharp textures: (\d+) made", run("textures_movie", 600, [], keys=keys, scene="movie"))
    print(f"     Sharp textures: {made[-1] if made else 0} copies in the fight, the picture {changed:.2f} of 255 from Original; {movie[-1] if movie else 0} in 10 s of a movie")
    expect("Sharp textures are made in a fight and change its picture, and none for a movie", [len(made) > 0 and int(made[-1]) > 50, changed > 0.3, movie], [True, True, []])
    keys.write_text("scale = 2\naspect = 1\n", encoding="utf-8")
    with Window("wide_options", keys) as w:
        flat = w.picture("wide_options")
        expect("and so does a screen without a scene", [flat.size, bars(flat)], [(1280, 720), 0])
    with Window("wide_fight", keys, "fight") as w:
        expect("a fight fills the 16:9 window", bars(w.picture("wide_fight")) > 20, True)
        w.press("esc", then=2)  # 1 s was too short while another program kept the graphics card busy (2026-12-17)
        w.click(320, 272, then=0.8)  # the tile
        w.click(300, 80 + 36 * 2 + 16, then=0.8)  # Performance
        w.click(450, 96)
        w.picture("wide_performance")
        expect("the mouse hits the rows of the Pause menu at 16:9", saved(keys, ["show_fps"]), {"show_fps": "1"})
    keys.unlink()

    up = upscaler_pictures("fight", "3840x2160")
    (most, pixels), *same = (beside_menu(up[x], up[y]) for x, y in (("off", "auto"), ("auto", "spatial"), ("off", "sharp"), ("off", "off_again")))
    print(f"     upscaler Auto against Off in a fight at 4K: up to {most} of 255, {pixels} pixels over 8")
    expect("at 4K the upscaler changes the picture of a fight, and the bars beside it stay black", [most > 20, same, max(map(bars, up.values()))], [True, [(0, 0)] * 3, 0])

    # Square in a menu is Tab or the middle mouse button: the gauge of Test sensitivity fills, and the story's character selection shows its EXTRA SKILLS
    with Window("square_window", keys) as w:
        w.press("enter", "enter", then=1.5)
        w.press("down")

        def fills():  # within a few pictures: a click is a press of a tenth of a second
            return any([coloured(w.picture(f"square_gauge_{i}"), gauge) for i in range(8)])

        idle = fills()
        w.press("tab", then=0)
        tab = fills()
        time.sleep(0.5)
        between = fills()
        w.click(button=2, then=0)
        expect("Tab and the middle mouse button are Square in Test sensitivity", [idle, tab, between, fills()], [False, True, False, True])
    with Window("title_window", keys, "title") as w:
        w.press("enter", then=3)
        # the menu that follows has a blue sky behind its words; the title is black there, and so is a movie that only went on
        expect("Enter is START on the title", max(ImageStat.Stat(area(w.picture("title_enter"), (400, 200, 620, 320))).mean) > 5, True)
    with Window("square_select", keys, "select") as w:
        def skills(name):
            image = w.picture(name)
            return image.crop((image.width // 2, 0, image.width, image.height * 9 // 10))

        before = skills("select")
        w.press("tab", then=1)
        shown = skills("select_tab")
        w.press("tab", then=1)
        hidden = skills("select_tab_again")
        w.click(button=2, then=1)
        clicked = skills("select_click")
        expect("and in the story's character selection", [difference(before, x) > 50 for x in (shown, hidden, clicked)], [True, False, True])

    expect("the launcher's Aspect ratio and Textures rows write keys.ini, with a key and with the mouse", launcher(), True)
    expect("the player's card and keys.ini are untouched", [p.read_bytes() for p in mine] == players, True)

    line = f"{time.strftime('%Y-%m-%d %H:%M')} check {sum(results)}/{len(results)}"
    with open(WORK / "results.log", "a", encoding="utf-8") as f:
        f.write(line + "\n")
    print(line)
    return 0 if all(results) else 1


def shot(name, frames, *presses):
    flags = [p[2:] for p in presses if p.startswith("--")]
    scene = next((f for f in flags if f != "japanese"), "options")
    presses = [p for p in presses if not p.startswith("--")]
    sheets = pictures(name, [int(f) for f in frames.split()], presses, scene, in_japanese="japanese" in flags)
    w, h = sheets[0].size
    columns = min(3, len(sheets))
    sheet = Image.new("RGB", (w * columns, h * -(-len(sheets) // columns)))
    for i, p in enumerate(sheets):
        sheet.paste(p, (i % columns * w, i // columns * h))
    sheet.save(SHOTS / f"{name}.png")
    print(SHOTS / f"{name}.png")


def upscaler_pictures(scene, size, scale=2, wide=False):
    """Every output upscaler on the same picture of the game, which the F1 menu holds still; saved as shots/window_up_<scene>_<size>_<scale>x_<upscaler>.png."""
    name, keys = f"up_{scene}_{size}_{scale}x" + "_wide" * wide, WORK / "upscalers.ini"
    keys.write_text(f"scale = {scale}\nupscaler = off\n", encoding="utf-8")
    shots = {}
    with Window("upscalers", keys, scene, *["--widescreen"] * wide, PS2_WINDOW_SIZE=size) as w:
        w.press("f1", *["down"] * 4, then=0.2)
        for mode in ("off", "auto", "spatial", "sharp", "off_again"):
            time.sleep(0.5)
            if saved(keys, ["upscaler"])["upscaler"] != mode.split("_")[0]:
                sys.exit(f"devtest: {name} is not at {mode}")
            shots[mode] = w.picture(f"{name}_{mode}")
            w.press("right")
    return shots


def beside_menu(x, y):
    """The largest difference of two pictures above and below the F1 menu, of 255, and how many pixels differ by more than 8."""
    w, h = x.size
    both = [ImageChops.difference(x.crop(box), y.crop(box)).convert("L").histogram() for box in ((0, 0, w, h * 18 // 100), (0, h * 82 // 100, w, h))]
    return max(i for part in both for i, n in enumerate(part) if n), sum(sum(part[9:]) for part in both)


def bars(image):
    """The brightest value in the bars beside a 4:3 picture, in the top and bottom tenth: at 1440 lines the F1 menu is wider than the picture."""
    w, h = image.size
    x = (w - h * 4 // 3) // 2
    return max(high for left in (0, w - x) for top in (0, h - h // 10) for _, high in image.crop((left, top, left + x, top + h // 10)).getextrema())


def upscalers(*only):
    for scene in ("title", "options", "fight"):
        for size, scale, wide in (("1280x720", 1, False), ("1280x720", 2, False), ("1920x1080", 2, False), ("2560x1440", 2, False), ("3440x1440", 2, False), ("3840x2160", 2, False),
                                  ("1920x1080", 2, True)):
            name = f"{scene}_{size}_{scale}x" + "_wide" * wide
            if only and not any(o in name for o in only):
                continue
            shots = upscaler_pictures(scene, size, scale, wide)
            print(name, "largest difference from Off and pixels over 8:", {m: beside_menu(shots["off"], p) for m, p in shots.items() if m != "off"},
                  "" if wide else f"side bars {max(map(bars, shots.values()))}", flush=True)


def setup(disc=str(GAME / "disc.iso")):
    """Play.cmd and the launcher on the hidden desktop, from a clean clone (with the edits of this folder) to a built game."""
    clone = Path(tempfile.mkdtemp(prefix="bouncer clone é's "))
    subprocess.run(["git", "clone", "-q", str(ROOT), str(clone)], check=True)
    for name in subprocess.run(["git", "diff", "--name-only", "--ignore-submodules", "HEAD"], cwd=ROOT, check=True, capture_output=True, text=True).stdout.split():
        shutil.copy(ROOT / name, clone / name)
    hidden_desktop.move_thread_there()
    start, window = time.time(), None
    with open(WORK / "setup_console.log", "wb") as out:
        play = hidden_desktop.Process([os.environ["COMSPEC"], "/c", clone / "Play.cmd", disc], clone, dict(os.environ), out)
        while not window and time.time() - start < 1200:
            time.sleep(1)
            window = hidden_desktop.u32.FindWindowW("TheBouncerRecompLauncher", None)
            if play.poll():
                break
    if not window:
        sys.exit(f"devtest: Play.cmd opened no launcher, see {WORK / 'setup_console.log'}")
    print(f"{time.time() - start:.0f} s: the launcher is open, in {clone}", flush=True)
    log, steps, n = clone / "build/setup.log", {}, 0
    while time.time() - start < 2400:
        text = log.read_text(encoding="utf-8", errors="replace") if log.exists() else ""
        for line in text.splitlines():
            if line.startswith("== [") and line not in steps:
                steps[line] = round(time.time() - start)
                print(f"{steps[line]} s: {line}", flush=True)
        ended = "Done. Run the built game" in text
        w, h, data = hidden_desktop.picture(window)
        SHOTS.mkdir(parents=True, exist_ok=True)
        Image.frombuffer("RGB", (w, h), data, "raw", "BGRX", 0, 1).save(SHOTS / f"setup_{n:02}.png")
        n += 1
        if ended:
            break
        time.sleep(10)
    time.sleep(3)
    w, h, data = hidden_desktop.picture(window)
    Image.frombuffer("RGB", (w, h), data, "raw", "BGRX", 0, 1).save(SHOTS / "setup_end.png")
    hidden_desktop.u32.PostMessageW(window, 0x10, 0, 0)
    built = (clone / "ps2-native-recomp/build/native-bouncer/ps2run.exe").exists() and (clone / "launcher.ini").exists()
    print(f"{time.time() - start:.0f} s: {'the game is built and the disc is remembered' if built else 'NO GAME, or no launcher.ini'}; pictures in {SHOTS}/setup_*.png; delete {clone} when done")
    return 0 if built else 1


def switch(minutes="10"):
    """Changes the aspect ratio with real keys until the game crashes, stops answering, or the time is over: in the Options, and from the Pause menu of a
    fight, Versus and a movie with play in between. Now and then also full screen, the window size and the resolution. After every burst keys.ini must
    have the value that the presses lead to: that shows that the game still runs and took each one."""
    keys, end, total, luck = WORK / "switch.ini", time.time() + float(minutes) * 60, 0, random.Random(1)

    def tap(w, name, seconds=0.05):  # three frames down, three up: the game needs one of each
        arrow = w.KEYS[name] in range(0x25, 0x29)
        for down in (True, False):
            hidden_desktop.key(w.hwnd, w.KEYS[name], down, arrow)
            time.sleep(seconds)

    def memory(w):
        line = subprocess.run(["tasklist", "/fi", f"pid eq {w.process.pid}", "/fo", "csv", "/nh"], capture_output=True, text=True, errors="replace").stdout
        return int("0" + re.sub(r"\D", "", line.strip().rsplit('","', 1)[-1])) // 1024

    while time.time() < end:
        for scene in ("options", "fight", "versus", "movie"):
            aspect, done, left = 0, 0, min(end, time.time() + 60)
            keys.write_text("scale = 2\naspect = 0\n", encoding="utf-8")
            with Window("switch", keys, scene) as w:
                before = memory(w)
                if scene == "options":
                    w.press("down", "down", "enter", "enter")
                while time.time() < left:
                    if scene != "options":
                        w.press("esc", "left", "down", "enter", "enter", then=0.6)
                    w.press("down", "down", then=0.1)  # from Full Screen to Aspect Ratio
                    for _ in range(luck.randint(1, 60 if scene == "options" else 8)):
                        tap(w, "left" if aspect else "right")
                        aspect, done = 1 - aspect, done + 1
                    if luck.random() < 0.3:  # a change of the window on top of one of the shape
                        w.press("up", "right", "left", "down", then=0.05)
                    if luck.random() < 0.2:
                        w.press("up", "up", "right", "left", "down", "down", then=0.3)
                    w.press("up", "up", then=0.1)
                    time.sleep(0.3)
                    got = saved(keys, ["aspect"])["aspect"]
                    if w.process.poll() is not None or got != str(aspect):
                        w.picture("switch_failed") if w.process.poll() is None else None
                        shutil.copy(w.log, WORK / "switch_failed.log")
                        sys.exit(f"devtest: after {total + done} changes, {done} of them in this {scene} scene: exit code {w.process.poll()}, aspect {got}, expected {aspect}; "
                                 f"see {WORK / 'switch_failed.log'} and {SHOTS / 'window_switch_failed.png'}")
                    if scene != "options":
                        w.press("esc", "esc", "esc", then=0.6)  # a page back each, then on with the game
                        time.sleep(luck.uniform(0.1, 1.5))
                after = memory(w)
                w.picture(f"switch_{scene}")
                code = w.close()
            total += done
            print(f"{scene}: {done} changes, {total} in all, memory {before} to {after} MB, exit code {code}", flush=True)
            if code:
                sys.exit(f"devtest: the game ended badly, see {w.log}")
            if time.time() >= end:
                break
    return 0


def launcher():
    """The launcher's "Aspect ratio" and "Textures" rows, on the hidden desktop. A copy in a folder of its own: it reads and writes the keys.ini beside itself."""
    folder = WORK / "launcher"
    shutil.rmtree(folder, ignore_errors=True)
    keys = folder / "ps2-native-recomp/games/bouncer/keys.ini"
    keys.parent.mkdir(parents=True)
    shutil.copy(ROOT / "TheBouncerRecomp.exe", folder)
    keys.write_text("volume = 70\naspect = 0\n", encoding="utf-8")
    hidden_desktop.move_thread_there()
    with open(WORK / "launcher.log", "wb") as out:
        process = hidden_desktop.Process([folder / "TheBouncerRecomp.exe"], folder, dict(os.environ), out)
    time.sleep(2)
    hwnd, seen = hidden_desktop.find_window(process.pid), []

    def press(*names):
        for name in names:
            for down in (True, False):
                hidden_desktop.key(hwnd, Window.KEYS[name], down)
            time.sleep(0.2)

    def look(name):
        w, h, data = hidden_desktop.picture(hwnd)
        Image.frombuffer("RGB", (w, h), data, "raw", "BGRX", 0, 1).save(SHOTS / f"launcher_{name}.png")
        seen.append(saved(keys, ["aspect", "volume", "textures"]))

    SHOTS.mkdir(parents=True, exist_ok=True)
    press("down", "enter", "down")  # Settings, then the second row
    look("4_3")
    press("right")
    look("16_9")
    hidden_desktop.mouse(hwnd, 0, True, 780, 265)
    hidden_desktop.mouse(hwnd, 0, False, 780, 265)
    time.sleep(0.2)
    look("clicked")
    press("down", "down", "enter")  # Textures, two rows down
    look("sharp")
    hidden_desktop.mouse(hwnd, 0, True, 780, 369)
    hidden_desktop.mouse(hwnd, 0, False, 780, 369)
    time.sleep(0.2)
    look("original")
    hidden_desktop.u32.PostMessageW(hwnd, 0x10, 0, 0)
    process.wait(10)
    return ([line["aspect"] for line in seen] == ["0", "1", "0", "0", "0"] and [line["textures"] for line in seen][2:] == ["0", "1", "0"]
            and all(line["volume"] == "70" for line in seen))


def build():
    portable = KIT / "tools/portable"
    path = os.pathsep.join([os.environ["PATH"], *(str(portable / p) for p in ("llvm-mingw/bin", "cmake/bin", "ninja", "python"))])
    log = WORK / "build.log"
    with open(log, "wb") as out:
        # the runtime library is a build of its own, whose folder the game's build names
        runtime = re.search(r"runtime-native-\w+", (KIT / "build/native-bouncer/build.ninja").read_text(encoding="utf-8"))[0]
        for folder, target in ((runtime, "all"), ("native-bouncer", "ps2run")):
            code = subprocess.run([str(portable / "ninja/ninja.exe"), "-C", f"build/{folder}", target], cwd=KIT, env={**os.environ, "PATH": path},
                                  stdout=out, stderr=subprocess.STDOUT).returncode
            if code:
                break
    print("build ok" if code == 0 else f"build failed, see {log}")
    return code


def window():
    card = WORK / "window.ps2"
    state = scene_state()
    if not card.exists():
        shutil.copy(CARD, card)
    env = {**os.environ, "PS2_KEYS": str(WORK / "window_keys.ini")}
    with open(WORK / "window.log", "wb") as out:
        return subprocess.run(game_args(card) + ["--window", "--load-state", str(state)], cwd=KIT, env=env, stdout=out, stderr=subprocess.STDOUT).returncode


if __name__ == "__main__":
    commands = {"build": build, "check": check, "shot": shot, "upscalers": upscalers, "setup": setup, "switch": switch, "launcher": lambda: 0 if launcher() else "devtest: the Aspect ratio or Textures row does not write keys.ini", "window": window}
    if len(sys.argv) < 2 or sys.argv[1] not in commands or (sys.argv[1] == "shot" and len(sys.argv) < 4):
        sys.exit(__doc__)
    WORK.mkdir(parents=True, exist_ok=True)
    sys.exit(commands[sys.argv[1]](*sys.argv[2:]))
