#!/usr/bin/env python3
"""Local test bench: build, drive and check the port without touching the player's window, memory card or keys.ini.

  python tools/devtest.py build        rebuild the runner after a source change (no new translation), log in build/devtest/build.log
  python tools/devtest.py check        run the regression checks, exit 1 on a failure
  python tools/devtest.py shot <name> "<frames>" <frame:button> ...
                                       start in the game's Options screen, press buttons, and put the frames in shots/<name>.png
                                       (frames count from the start of the Options screen; --boot: from power-on instead)
  python tools/devtest.py window       a visible window for a person: starts in the Options screen, with its own card and keys.ini,
                                       both kept for the next run

Everything it writes stays in build/devtest (ignored by git); results.log has one line per check run. Needs Pillow.
"check" runs the real window code twice: on SDL's dummy drivers (pad presses at exact frames), and as a real window with real keys on a
Windows desktop of its own (hidden_desktop.py; pictures of that window in shots/window_*.png). Nothing on screen and no sound.
"""
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image, ImageChops

import hidden_desktop

ROOT = Path(__file__).resolve().parent.parent
KIT, WORK = ROOT / "ps2-native-recomp", ROOT / "build/devtest"
GAME, SHOTS = KIT / "games/bouncer", WORK / "shots"
EXE = KIT / "build/native-bouncer/ps2run.exe"
CARD, STATE = WORK / "card.ps2", WORK / "options.state"
OPTIONS = 3950  # the frame of STATE: power-on to the Options screen, cursor on CONTROLLER SETTINGS
TO_OPTIONS = ["3200:start", "3420:start", "3590:down", "3650:down", "3710:down", "3770:cross"]
TO_DISPLAY = ["10:down", "40:down", "90:cross", "170:cross"]  # from the Options screen; the page takes input from about frame 200
SETTINGS = ("fullscreen", "scale", "upscaler", "look", "overscan")
DEFAULTS = {"fullscreen": "off", "scale": "auto", "upscaler": "auto", "look": "sharp_edges", "overscan": "0"}


def later(presses, start):
    return [f"{int(p.split(':', 1)[0]) + start}:{p.split(':', 1)[1]}" for p in presses]


def game_args(card):
    return [str(EXE), "games/bouncer/disc/SLUS_200.69", "--disc", "games/bouncer/disc.iso", "--game-dir", "games/bouncer", "--memcard", str(card), "--no-record"]


def run(name, frames, presses, *extra, keys=None, boot=False):
    """One run to the given frame on a fresh card; returns its log. With keys (a file) the window code runs, hidden."""
    card = WORK / "cards" / f"{name}.ps2"
    card.parent.mkdir(parents=True, exist_ok=True)
    if not CARD.exists():
        subprocess.run([sys.executable, str(KIT / "scripts/mcformat.py"), str(CARD)], check=True)
    shutil.copy(CARD, card)
    start = 0 if boot else OPTIONS
    args = game_args(card) + ["--frames", str(start + frames), *extra]
    if not boot:
        args += ["--load-state", str(make_state())]
    for p in later(presses, start):
        args += ["--press", p + ":4"]
    env = {k: v for k, v in os.environ.items() if not k.startswith("PS2_")}
    if keys:
        args.append("--window")
        env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", PS2_SDL_RENDERER="1", PS2_KEYS=str(keys))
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
    """The game in a real window on the hidden desktop, from the Options screen on, driven with keys. Use with "with"."""
    KEYS = {"left": 0x25, "up": 0x26, "right": 0x27, "down": 0x28, "enter": 0x0D, "e": 0x45}

    def __init__(self, name, keys):
        hidden_desktop.move_thread_there()
        state, card, self.log = make_state(), WORK / "cards" / f"{name}.ps2", WORK / f"{name}.log"
        shutil.copy(CARD, card)
        env = {k: v for k, v in os.environ.items() if not k.startswith("PS2_")}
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

    def picture(self, name):
        w, h, data = hidden_desktop.picture(self.hwnd)
        image = Image.frombuffer("RGB", (w, h), data, "raw", "BGRX", 0, 1)
        SHOTS.mkdir(parents=True, exist_ok=True)
        image.save(SHOTS / f"window_{name}.png")
        return image


def saved(keys):
    lines = (line.split("=", 1) for line in keys.read_text(encoding="utf-8").splitlines() if "=" in line and not line.startswith("#"))
    values = {k.strip(): v.strip() for k, v in lines}
    return {s: values.get(s) for s in SETTINGS}


def check():
    results = []

    def expect(what, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {what}" + ("" if got == want else f": got {got}, expected {want}"))

    git_bash = Path(os.environ.get("ProgramFiles", "")) / "Git/bin/bash.exe"  # plain "bash" can be WSL's
    unit = subprocess.run([str(git_bash) if git_bash.exists() else "bash", "tests/run.sh"], cwd=ROOT, capture_output=True)
    expect("menu model unit test", unit.returncode, 0)

    mine = [p for p in (GAME / "bouncer.ps2", GAME / "keys.ini") if p.exists()]
    before = [p.read_bytes() for p in mine]
    keys = WORK / "keys.ini"
    keys.unlink(missing_ok=True)
    changed = {"fullscreen": "on", "scale": "1", "upscaler": "spatial", "look": "crisp", "overscan": "3"}
    log = run("change", 400, TO_DISPLAY + ["210:right", "240:down", "260:right", "290:down", "310:right", "340:down", "360:right", "380:down", "392:right"],
              keys=keys)
    expect("each Display row applies at once",
           [w in log for w in ("[window] full screen on", "switched live to 1x", "upscaler: spatial (2)", "picture look 0", "overscan crop: 3%")], [True] * 5)
    expect("each Display row is saved", saved(keys), changed)
    log = run("default", 320, TO_DISPLAY + ["215:up", "235:left", "265:cross"], keys=keys)
    expect("saved settings load at the next start", ["upscaler: spatial (2) from keys.ini" in log, "resolution 1x from" in log, "full screen off" in log], [True] * 3)
    expect("DEFAULT resets and saves every row", saved(keys), DEFAULTS)
    card = (WORK / "cards/default.ps2").read_bytes()
    expect("changing settings leaves the memory card alone", card == CARD.read_bytes(), True)
    keys.unlink()
    with Window("window", keys) as w:
        w.press("down", "down")
        w.press("enter", "enter", then=1.5)
        windowed = w.picture("display")
        expect("the window shows the Display page", max(high for _, high in windowed.getextrema()) > 100, True)
        w.press("right")
        on = w.wait("[window] full screen on")
        time.sleep(1)
        full = w.picture("fullscreen")
        size = tuple(hidden_desktop.u32.GetSystemMetrics(i) for i in (0, 1))
        expect("Full Screen fills the screen", [on, full.size == size, max(high for _, high in full.getextrema()) > 100], [True] * 3)
        # the DEFAULT and BACK buttons do not change by themselves; full screen, since a small window shrinks the picture and no upscaler runs then
        def buttons(name):
            image = w.picture(name)
            return image.crop((0, image.height * 3 // 4, image.width, image.height * 9 // 10))

        w.press("down", "down", "down", then=0.6)
        sharp = buttons("look_sharp")
        w.press("right", then=1)
        crisp = buttons("look_crisp")
        w.press("up", "right", then=1)
        spatial = buttons("upscaler_spatial")
        w.press("right", then=1)
        cubic = buttons("upscaler_cubic")
        most = [max(high for _, high in ImageChops.difference(x, y).getextrema()) for x, y in ((sharp, crisp), (crisp, spatial), (crisp, cubic))]
        print(f"     largest difference of 255: look sharp to crisp {most[0]}, crisp to spatial upscaler {most[1]}, to cubic {most[2]}")
        expect("Picture Look and Upscaler change the presented picture", [n > 10 for n in most], [True] * 3)
        w.press("up", "up", "left")
        off = w.wait("[window] full screen off")
        time.sleep(1)
        expect("Full Screen off gives the window back", [off, w.picture("again").size], [True, windowed.size])
        w.press("e", then=1)
        w.press("e", then=1)
        expect("the close button ends the game", w.close(), 0)
    values = saved(keys)
    expect("the window's changes are saved", [values["fullscreen"], values["upscaler"], values["look"]], ["off", "sharp", "crisp"])

    expect("the player's card and keys.ini are untouched", [p.read_bytes() for p in mine] == before, True)

    line = f"{time.strftime('%Y-%m-%d %H:%M')} check {sum(results)}/{len(results)}"
    with open(WORK / "results.log", "a", encoding="utf-8") as f:
        f.write(line + "\n")
    print(line)
    return 0 if all(results) else 1


def shot(name, frames, *presses):
    boot = "--boot" in presses
    presses = [p for p in presses if p != "--boot"]
    frames = [int(f) + (0 if boot else OPTIONS) for f in frames.split()]
    folder = SHOTS / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    at = [a for f in frames for a in ("--frame-at", str(f))]
    run(name, max(frames) + 2 - (0 if boot else OPTIONS), presses, "--frames-dir", str(folder), *at, boot=boot)
    pictures = [Image.open(folder / f"frame_{f:05d}.ppm") for f in frames]
    w, h = pictures[0].size
    columns = min(3, len(pictures))
    sheet = Image.new("RGB", (w * columns, h * -(-len(pictures) // columns)))
    for i, p in enumerate(pictures):
        sheet.paste(p, (i % columns * w, i // columns * h))
    sheet.save(SHOTS / f"{name}.png")
    print(SHOTS / f"{name}.png")


def build():
    portable = KIT / "tools/portable"
    path = os.pathsep.join([os.environ["PATH"], *(str(portable / p) for p in ("llvm-mingw/bin", "cmake/bin", "ninja", "python"))])
    log = WORK / "build.log"
    with open(log, "wb") as out:
        code = subprocess.run([str(portable / "ninja/ninja.exe"), "-C", "build/native-bouncer", "ps2run"], cwd=KIT, env={**os.environ, "PATH": path},
                              stdout=out, stderr=subprocess.STDOUT).returncode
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
