#!/usr/bin/env python3
"""Local test bench: build, drive and check the port without touching the player's window, memory card or keys.ini.

  python tools/devtest.py build        rebuild the runner after a source change (no new translation), log in build/devtest/build.log
  python tools/devtest.py check        run the regression checks, exit 1 on a failure
  python tools/devtest.py shot <name> "<frames>" <frame:button> ...
                                       start in the game's Options screen, press buttons, and put the frames in shots/<name>.png
                                       (frames count from the start of the Options screen; --boot: from power-on instead; --fight: from a
                                       fight, where start opens the Pause menu; --fight2, --fight3: the game's other two Pause menus;
                                       --japanese: with Japanese menus, not with --boot)
  python tools/devtest.py window       a visible window for a person: starts in the Options screen, with its own card and keys.ini,
                                       both kept for the next run

Everything it writes stays in build/devtest (ignored by git); results.log has one line per check run. Needs Pillow.
"check" runs the real window code twice: on SDL's dummy drivers (pad presses at exact frames), and as a real window with real keys on a
Windows desktop of its own (hidden_desktop.py; pictures of that window in shots/window_*.png). Nothing on screen and no sound.
"""
import array
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

import hidden_desktop

ROOT = Path(__file__).resolve().parent.parent
KIT, WORK = ROOT / "ps2-native-recomp", ROOT / "build/devtest"
GAME, SHOTS = KIT / "games/bouncer", WORK / "shots"
EXE = KIT / "build/native-bouncer/ps2run.exe"
CARD, STATE = WORK / "card.ps2", WORK / "options.state"
OPTIONS = 3950  # the frame of STATE: power-on to the Options screen, cursor on CONTROLLER SETTINGS
FIGHT = 28600  # the frame of work/g1_brawl.state, in the first fight
TO_OPTIONS = ["3200:start", "3420:start", "3590:down", "3650:down", "3710:down", "3770:cross"]
DEFAULTS = {"fullscreen": "off", "window_height": "720", "vsync": "2", "overscan": "0", "scale": "auto", "upscaler": "auto", "look": "sharp_edges", "sharp_2d": "sharp",
            "show_fps": "0", "graphics_api": "0", "volume": "100", "mute_in_background": "0", "rumble": "100", "stick_deadzone": "0",
            "mouse_stick": "off", "mouse_speed": "1", "mouse_invert": "off"}
TO_MENU = "down down cross"  # from the Options screen to the top page of PC SETTINGS
# one step on every row, from that page; Full Screen comes last on its page, because it greys out Window Size
CHANGE_ALL = ("cross down right down right down right up up up right triangle "
              "down cross right down right down right down right triangle "
              "down cross right down right triangle "
              "down cross left down right triangle "
              "down cross left down right down right down right down right triangle")
CHANGED = {"fullscreen": "on", "window_height": "480", "vsync": "0", "overscan": "3", "scale": "1", "upscaler": "spatial", "look": "crisp", "sharp_2d": "sharpest",
           "show_fps": "1", "graphics_api": "1", "volume": "95", "mute_in_background": "1", "rumble": "90", "stick_deadzone": "5",
           "mouse_stick": "left", "mouse_speed": "1.1", "mouse_invert": "x"}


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


def fight_state(kind=1):
    """The first fight, with one of the game's three Pause menus: 1 its own, 2 the one with SKIP, 3 the plain one."""
    state = ROOT / "work/g1_brawl.state"
    if kind == 1:
        return state
    data = bytearray(state.read_bytes())
    data[0x5C4 + 0x3918FC] = kind  # (the console's memory starts at 0x5C4)
    copy = WORK / f"fight{kind}.state"
    copy.write_bytes(data)
    return copy


def japanese(state):
    """A copy of a state with the game's menus in Japanese."""
    data = bytearray(state.read_bytes())
    data[0x5C4 + 0x3DAAC4] |= 8
    if state == STATE:
        data[0x5C4 + 0x346F78] = 1  # the Options screen has already read it
    copy = WORK / f"japanese_{state.name}"
    copy.write_bytes(data)
    return copy


def run(name, frames, presses, *extra, keys=None, boot=False, fight=0, sound=None, pad=(), in_japanese=False):
    """One run to the given frame on a fresh card; returns its log. fight: start in a fight with that Pause menu, not in the Options screen. With keys (a file) the window code runs, hidden; sound is a file for what the
    sound device gets (raw 16-bit samples); pad has steps for a virtual controller, such as "40 button 0 a 4"."""
    card = WORK / "cards" / f"{name}.ps2"
    card.parent.mkdir(parents=True, exist_ok=True)
    if not CARD.exists():
        subprocess.run([sys.executable, str(KIT / "scripts/mcformat.py"), str(CARD)], check=True)
    shutil.copy(CARD, card)
    start = 0 if boot else FIGHT if fight else OPTIONS
    args = game_args(card) + ["--frames", str(start + frames), *extra]
    if not boot:
        state = fight_state(fight) if fight else make_state()
        args += ["--load-state", str(japanese(state) if in_japanese else state)]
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


def make_state():
    if not STATE.exists() or STATE.stat().st_mtime < EXE.stat().st_mtime:
        run("options", OPTIONS + 10, TO_OPTIONS, "--save-state", f"{OPTIONS}:{STATE}", boot=True)
    return STATE


class Window:
    """The game in a real window on the hidden desktop, from the Options screen or the first fight on, driven with keys. Use with "with"."""
    KEYS = {"left": 0x25, "up": 0x26, "right": 0x27, "down": 0x28, "enter": 0x0D, "e": 0x45, "k": 0x4B, "esc": 0x1B, "f2": 0x71}

    def __init__(self, name, keys, fight=False):
        hidden_desktop.move_thread_there()
        state, card, self.log = fight_state() if fight else make_state(), WORK / "cards" / f"{name}.ps2", WORK / f"{name}.log"
        shutil.copy(CARD, card)
        env = {k: v for k, v in os.environ.items() if not k.startswith("PS2_") or k == "PS2_PAD_LOG"}
        # no sound, and no pad: the player may be using it in another game
        env.update(SDL_AUDIODRIVER="dummy", PS2_KEYS=str(keys), SDL_XINPUT_ENABLED="0", SDL_DIRECTINPUT_ENABLED="0", SDL_JOYSTICK_HIDAPI="0", SDL_JOYSTICK_RAWINPUT="0")
        with open(self.log, "wb") as out:
            self.process = hidden_desktop.Process(game_args(card) + ["--window", "--load-state", state], KIT, env, out)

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


def pictures(name, frames, presses, fight=0, boot=False, **more):
    """One run as in run(); returns its pictures at these frames."""
    start, folder = 0 if boot else FIGHT if fight else OPTIONS, SHOTS / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    at = [a for f in frames for a in ("--frame-at", str(start + f))]
    run(name, max(frames) + 2, presses, "--frames-dir", str(folder), *at, boot=boot, fight=fight, **more)
    return [Image.open(folder / f"frame_{start + f:05d}.ppm").convert("RGB") for f in frames]


def check():
    results = []

    def expect(what, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {what}" + ("" if got == want else f": got {got}, expected {want}"))

    git_bash = Path(os.environ.get("ProgramFiles", "")) / "Git/bin/bash.exe"  # plain "bash" can be WSL's
    unit = subprocess.run([str(git_bash) if git_bash.exists() else "bash", "tests/run.sh"], cwd=ROOT, capture_output=True)
    expect("menu model unit test", unit.returncode, 0)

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
    for kind in (1, 2, 3):
        folder = SHOTS / f"pause{kind}"
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir(parents=True)
        shown = [a for f in (44, at + 20) for a in ("--frame-at", str(FIGHT + f))]
        run(f"pause{kind}", at + 22, presses, "--frames-dir", str(folder), *shown, keys=keys, fight=kind)
        dark, resumed = (light(Image.open(folder / f"frame_{FIGHT + f:05d}.ppm")) for f in (44, at + 20))
        expect(f"PC SETTINGS in Pause menu {kind}: changes on two visits, and the game goes on", [saved(keys, ["volume", "upscaler"]), resumed > 1.5 * dark],
               [{"volume": "95", "upscaler": "spatial"}, True])
        keys.unlink()

    # Japanese menus: the game's top page, then PC SETTINGS and its Graphics page, which have to look as they do in English
    for fight, what in ((0, "Options"), (1, "Pause menu")):
        presses = ["20:start", "50:down", "65:cross", "120:down", "135:cross"] if fight else ["10:down", "24:down", "40:cross", "120:down", "135:cross"]
        shown = (45 if fight else 5, 110, 160)
        english, theirs = (pictures(f"{'japanese' if j else 'english'}{fight}", shown, presses, fight, keys=keys, in_japanese=j) for j in (False, True))
        strips = [p.crop((0, p.height * 415 // 448, *p.size)).tobytes() for p in (english[0], theirs[0])]
        expect(f"Japanese menus, {what}: the prompts name the keys, and our pages are as in English",
               [english[0].tobytes() != theirs[0].tobytes(), strips[0] == strips[1], *(x.tobytes() == y.tobytes() for x, y in zip(english[1:], theirs[1:]))], [True] * 4)
        keys.unlink(missing_ok=True)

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
        w.press("down", "right")
        expect("VSync changes how pictures are presented", w.wait("presenting with Immediate"), True)
        w.press("up", "up", "right")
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
        most = [difference(sharp, crisp), difference(crisp, spatial), difference(crisp, cubic)]
        print(f"     largest difference of 255: look sharp to crisp {most[0]}, crisp to spatial upscaler {most[1]}, to cubic {most[2]}")
        expect("Picture Look and Upscaler change the presented picture", [n > 10 for n in most], [True] * 3)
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
    with Window("pause_window", keys, fight=True) as w:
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

    expect("the player's card and keys.ini are untouched", [p.read_bytes() for p in mine] == players, True)

    line = f"{time.strftime('%Y-%m-%d %H:%M')} check {sum(results)}/{len(results)}"
    with open(WORK / "results.log", "a", encoding="utf-8") as f:
        f.write(line + "\n")
    print(line)
    return 0 if all(results) else 1


def shot(name, frames, *presses):
    fight = next((i for i, flag in enumerate(("--fight", "--fight2", "--fight3"), 1) if flag in presses), 0)
    boot, in_japanese = "--boot" in presses, "--japanese" in presses
    presses = [p for p in presses if not p.startswith("--")]
    frames = [int(f) for f in frames.split()]
    sheets = pictures(name, frames, presses, fight, boot=boot, in_japanese=in_japanese)
    w, h = sheets[0].size
    columns = min(3, len(sheets))
    sheet = Image.new("RGB", (w * columns, h * -(-len(sheets) // columns)))
    for i, p in enumerate(sheets):
        sheet.paste(p, (i % columns * w, i // columns * h))
    sheet.save(SHOTS / f"{name}.png")
    print(SHOTS / f"{name}.png")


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
    state = make_state()
    if not card.exists():
        shutil.copy(CARD, card)
    env = {**os.environ, "PS2_KEYS": str(WORK / "window_keys.ini")}
    with open(WORK / "window.log", "wb") as out:
        return subprocess.run(game_args(card) + ["--window", "--load-state", str(state)], cwd=KIT, env=env, stdout=out, stderr=subprocess.STDOUT).returncode


if __name__ == "__main__":
    commands = {"build": build, "check": check, "shot": shot, "window": window}
    if len(sys.argv) < 2 or sys.argv[1] not in commands or (sys.argv[1] == "shot" and len(sys.argv) < 4):
        sys.exit(__doc__)
    WORK.mkdir(parents=True, exist_ok=True)
    sys.exit(commands[sys.argv[1]](*sys.argv[2:]))
