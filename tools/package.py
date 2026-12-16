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
sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_repo import BANNED_EXT, BANNED_NAMES, HOME_OK, HOME_RE, MAIL_OK, MAIL_RE  # noqa: E402

VERSION = (ROOT / "VERSION").read_text(encoding="utf-8").strip() if (ROOT / "VERSION").exists() else "0.0.0"
BANNED = (".iso", ".bin", ".chd", ".cue", ".img", ".elf", ".ps2", ".zip", ".7z", ".state", ".sstate", ".mcd", ".mcr", ".psu")
TEXT_EXT = {".md", ".txt", ".py", ".sh", ".cmd", ".cpp", ".hpp", ".h", ".c", ".json", ".yml", ".yaml", ".patch", ".ini", ""}


def guard_name(name: str):
    parts = Path(name).parts
    if len(parts) < 2 or parts[0] != f"TheBouncerRecomp-{VERSION}":
        return f"entry outside release folder: {name}"
    for part in parts[1:]:
        if part in BANNED_NAMES:
            return f"banned game file in zip: {name}"
        if part.lower() in {"work", "disc", "_trial", "_ref", "_local", "ps2-native-recomp", "generated", "build", "saves-backup", "dist"}:
            return f"local/private folder in zip: {name}"
    if Path(name).suffix.lower() in BANNED_EXT or Path(name).name.lower().endswith(BANNED):
        return f"banned extension in zip: {name}"
    return None


def verify_zip(path: Path):
    problems = []
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        if not names:
            problems.append("zip is empty")
        for info in z.infolist():
            name = info.filename
            why = guard_name(name)
            if why:
                problems.append(why)
                continue
            if name.endswith("/") or info.file_size > 2_000_000:
                continue
            if Path(name).suffix.lower() not in TEXT_EXT and Path(name).name not in {"VERSION", ".gitignore", ".gitattributes"}:
                continue
            try:
                text = z.read(info).decode("utf-8")
            except Exception:
                continue
            for m in HOME_RE.finditer(text):
                if m.group(1).lower() not in HOME_OK:
                    problems.append(f"private home path in {name}: {m.group()}")
            for m in MAIL_RE.finditer(text):
                if not m.group().lower().endswith(MAIL_OK):
                    problems.append(f"e-mail address in {name}: {m.group()}")
    if problems:
        for p in problems:
            print("release zip check FAILED:", p)
        raise SystemExit(1)
    print(f"release zip check ok: {len(names)} entries, no game data, local folders or private paths")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--verify":
        verify_zip(Path(sys.argv[2]))
        return 0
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
            arc = f"TheBouncerRecomp-{VERSION}/{f}"
            why = guard_name(arc)
            if why:
                raise SystemExit(f"refusing file: {f} ({why})")
            z.write(p, arc)
            count += 1
        exe = ROOT / "TheBouncerRecomp.exe"
        if exe.exists():
            z.write(exe, f"TheBouncerRecomp-{VERSION}/TheBouncerRecomp.exe")
            count += 1
    print(f"wrote {out} ({out.stat().st_size} bytes, {count} files)")
    verify_zip(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
