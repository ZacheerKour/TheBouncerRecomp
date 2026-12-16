#!/usr/bin/env bash
# Build TheBouncerRecomp.exe (the launcher) with the toolkit's portable LLVM-MinGW.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
bin="$here/ps2-native-recomp/tools/portable/llvm-mingw/bin"
if [ ! -x "$bin/clang++.exe" ]; then
  echo "portable LLVM-MinGW not found; run ps2-native-recomp/scripts/setup.sh --native-only first" >&2
  exit 1
fi
"$bin/clang++.exe" --target=x86_64-w64-mingw32 -municode -mwindows -O2 -std=c++17 \
  "$here/hub/launcher.cpp" -o "$here/TheBouncerRecomp.exe" \
  -lgdiplus -lcomdlg32 -lole32 -lshlwapi -lshell32 -lxinput -static
echo "Built $here/TheBouncerRecomp.exe"
