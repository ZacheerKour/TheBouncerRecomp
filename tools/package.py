#!/usr/bin/env python3
"""Make the source release zip for The Bouncer — Recompiled.

Includes only tracked repository files plus the locally built launcher exe
(if present). Never includes disc images, game files, generated C++, saves,
memory cards, screenshots from work runs, or the ps2-native-recomp checkout.
The toolkit itself is fetched by tools/build.sh from the pinned submodule.
"""
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = (ROOT / "VERSION").read_text(encoding="utf-8").strip() if (ROOT / "VERSION").exists() else "0.0.0"
BANNED = (".iso", ".bin", ".chd", ".cue", ".img", ".elf", ".ps2", ".zip", ".7z", ".state")


def main():
    tracked = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.splitlines()
    out_dir = ROOT / "dist"
    out_dir.mkdir(exist_ok=True)
    out = out_dir / f"TheBouncerRecomp-{VERSION}-source.zip"
    count = 0
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for f in tracked:
            p = ROOT / f
            if not p.is_file() or f == "ps2-native-recomp":
                continue
            if f.lower().endswith(BANNED):
                raise SystemExit(f"refusing banned file: {f}")
            z.write(p, f"TheBouncerRecomp-{VERSION}/{f}")
            count += 1
        exe = ROOT / "TheBouncerRecomp.exe"
        if exe.exists():
            z.write(exe, f"TheBouncerRecomp-{VERSION}/TheBouncerRecomp.exe")
            count += 1
    print(f"wrote {out} ({out.stat().st_size} bytes, {count} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
