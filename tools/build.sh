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
# Everything taken from the disc stays in ps2-native-recomp/games/ and
# ps2-native-recomp/generated/, which are git-ignored.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
iso=${1:-}
if [ -z "$iso" ] || [ ! -f "$iso" ]; then
  echo "usage: bash tools/build.sh <your The Bouncer (USA) disc: .iso, .zip or .7z>" >&2
  exit 2
fi
iso=$(cd "$(dirname "$iso")" && pwd)/$(basename "$iso")

cd "$here"
git submodule update --init ps2-native-recomp

cd "$here/ps2-native-recomp"
shopt -s nullglob
for patch_file in "$here"/patches/*.patch; do
  name=$(basename "$patch_file")
  if git apply --check "$patch_file" 2> /dev/null; then
    git apply "$patch_file"
    echo "applied patches/$name"
  elif git apply --reverse --check "$patch_file" 2> /dev/null; then
    echo "patches/$name already applied"
  else
    echo "ps2-native-recomp has changes that do not match patches/$name" >&2
    echo "reset it with: git -C ps2-native-recomp checkout . && git -C ps2-native-recomp clean -fd" >&2
    exit 1
  fi
done
shopt -u nullglob

bash scripts/setup.sh --native-only
# the addresses src/pcsettings hooks; the translator reads them from the game folder
mkdir -p games/bouncer
cp "$here/src/pcsettings/probes.txt" games/bouncer/probes.txt
bash scripts/port.sh bouncer "$iso" --native-only

# A formatted 8 MB memory card so the game's SAVE flow works on first run.
if [ ! -f "$here/ps2-native-recomp/games/bouncer/bouncer.ps2" ]; then
  python scripts/mcformat.py games/bouncer/bouncer.ps2
fi

if [ -f "$here/hub/build.sh" ]; then
  bash "$here/hub/build.sh"
fi

echo
echo "Done. Run the built game:"
echo "  cd \"$here/ps2-native-recomp\" && ./build/native-bouncer/ps2run.exe games/bouncer/disc/SLUS_200.69 --disc games/bouncer/disc.iso --window --game-dir games/bouncer --memcard games/bouncer/bouncer.ps2"
