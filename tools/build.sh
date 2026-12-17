#!/usr/bin/env bash
# Build The Bouncer — Recompiled from your own USA disc image, in Git Bash.
#
#   bash tools/build.sh "/c/path/to/Bouncer, The (USA) (En,Ja).iso"
#
# 1. fetches the pinned ps2-native-recomp submodule and applies patches/;
# 2. downloads the toolkit's portable Windows build tools (first run only);
# 3. translates the game code from your disc, runs the exploration pass and
#    builds ps2-native-recomp/build/native-bouncer/ps2run.exe;
# 4. builds the launcher when hub/ exists.
#
# Play.cmd and the launcher do it in two parts, so that the launcher can show the long one: "--launcher" stops after the build tools
# and the launcher, "--game <disc>" does the rest without the launcher, which is running then.
#
# Everything taken from the disc stays in ps2-native-recomp/games/ and
# ps2-native-recomp/generated/, which are git-ignored.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
part=all
case "${1:-}" in --launcher|--game) part=${1#--}; shift ;; esac
iso=${1:-}
if [ "$part" = launcher ]; then iso=
elif [ -z "$iso" ] || [ ! -f "$iso" ]; then
  echo "usage: bash tools/build.sh <your The Bouncer (USA) disc: .iso, .zip or .7z>" >&2
  exit 2
else
  # C:/... and not /c/...: Git Bash does not translate that one for Python when it has an apostrophe
  iso=$(cd "$(dirname "$iso")" && pwd -W)/$(basename "$iso")
fi

bash "$here/tools/patch_kit.sh"

cd "$here/ps2-native-recomp"
# Without unzip (new versions of Git for Windows have none) the toolkit unpacks with tar; only Windows' own can read a zip, not Git Bash's.
if ! command -v unzip > /dev/null; then
  tar() { "$SYSTEMROOT/System32/tar.exe" "$@"; }
  export -f tar
fi
bash scripts/setup.sh --native-only
if [ "$part" = launcher ]; then exec bash "$here/hub/build.sh"; fi
# the addresses src/pcsettings hooks; the translator reads them from the game folder
mkdir -p games/bouncer
cp "$here/src/pcsettings/probes.txt" games/bouncer/probes.txt
bash scripts/port.sh bouncer "$iso" --native-only

# A formatted 8 MB memory card so the game's SAVE flow works on first run.
if [ ! -f "$here/ps2-native-recomp/games/bouncer/bouncer.ps2" ]; then
  python scripts/mcformat.py games/bouncer/bouncer.ps2
fi

if [ "$part" = all ] && [ -f "$here/hub/build.sh" ]; then
  bash "$here/hub/build.sh"
fi

echo
echo "Done. Run the built game:"
echo "  cd \"$here/ps2-native-recomp\" && ./build/native-bouncer/ps2run.exe games/bouncer/disc/SLUS_200.69 --disc games/bouncer/disc.iso --window --game-dir games/bouncer --memcard games/bouncer/bouncer.ps2"
