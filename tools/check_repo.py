#!/usr/bin/env python3
"""Repository hygiene guard: no game data or generated code in tracked files."""
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BANNED_EXT = {".iso", ".bin", ".chd", ".cue", ".img", ".cso", ".elf", ".ps2", ".mcd", ".mcr", ".psu", ".state", ".sstate", ".dmp", ".zip", ".7z", ".rar"}
BANNED_NAMES = {"SLUS_200.69", "BOUNCER.BIN"}
ALLOW_EXT = {".png", ".jpg"}  # docs/screenshots only
HOME_RE = re.compile(r"(?i)(?:[a-z]:[\\/]+Users|(?<![\w.~-])/(?:[a-z]/)?(?:Users|home))[\\/]+([^\\/\s'\"`<>*%$:;,)\]]+)")
HOME_OK = {"public", "default", "you", "me", "user", "username", "name", "yourname", "runner"}
MAIL_RE = re.compile(r"(?<![A-Za-z0-9._%+-])[A-Za-z0-9._%+-]{1,64}@[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)+")
MAIL_OK = ("noreply.github.com", "noreply@github.com", "noreply@anthropic.com", "git@github.com", "example.com", "example.org")


def main():
    tracked = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.splitlines()
    problems = []
    for f in tracked:
        p = Path(f)
        if f == "ps2-native-recomp":
            continue  # submodule gitlink
        if p.name in BANNED_NAMES:
            problems.append(f"banned game file tracked: {f}")
        if p.suffix.lower() in BANNED_EXT and not (f.startswith("docs/screenshots/") and p.suffix.lower() in ALLOW_EXT):
            problems.append(f"banned binary/data extension tracked: {f}")
        if f.startswith(("work/", "_trial/", "_ref/", "disc/", "build/", "ps2-native-recomp/games/", "ps2-native-recomp/generated/")):
            problems.append(f"ignored/local path tracked: {f}")
        if p.suffix.lower() in {".png", ".jpg"} or f.endswith(".gitlink"):
            continue
        try:
            text = (ROOT / f).read_text(encoding="utf-8")
        except Exception:
            continue
        for m in HOME_RE.finditer(text):
            if m.group(1).lower() not in HOME_OK:
                problems.append(f"private home path in {f}: {m.group()}")
        for m in MAIL_RE.finditer(text):
            if not m.group().lower().endswith(MAIL_OK):
                problems.append(f"e-mail address in {f}: {m.group()}")
    # JSON configs
    try:
        json.loads((ROOT / ".recomp.json").read_text(encoding="utf-8"))
    except Exception as e:
        problems.append(f".recomp.json invalid: {e}")
    # screenshots referenced by docs must exist
    for m in re.finditer(r"`([A-Za-z0-9_-]+\.png)`", (ROOT / "docs" / "FINDINGS.md").read_text(encoding="utf-8")):
        name = m.group(1)
        if name == "launcher-art.png":
            continue
        if not (ROOT / "docs" / "screenshots" / name).exists():
            problems.append(f"docs/FINDINGS.md references missing screenshot: {name}")
    if problems:
        print("repository check FAILED:")
        for p in problems:
            print(" -", p)
        return 1
    print(f"repository check ok: {len(tracked)} tracked entries, no game data or generated code tracked")
    return 0


if __name__ == "__main__":
    sys.exit(main())
