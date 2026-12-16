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
