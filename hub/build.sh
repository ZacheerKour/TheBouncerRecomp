#!/usr/bin/env bash
# Build TheBouncerRecomp.exe (the launcher) with the toolkit's portable LLVM-MinGW, or with the PC's own when the toolkit used that.
set -euo pipefail
# relative paths: Git Bash does not translate an absolute one with an apostrophe for clang
cd "$(dirname "$0")/.."
cxx="ps2-native-recomp/tools/portable/llvm-mingw/bin/clang++.exe"
[ -x "$cxx" ] || cxx=$(command -v clang++) || {
  echo "no LLVM-MinGW found; run ps2-native-recomp/scripts/setup.sh --native-only first" >&2
  exit 1
}
"$cxx" --target=x86_64-w64-mingw32 -municode -mwindows -O2 -std=c++17 \
  hub/launcher.cpp -o TheBouncerRecomp.exe \
  -lgdiplus -lcomdlg32 -lole32 -lshlwapi -lshell32 -lxinput -static
echo "Built $PWD/TheBouncerRecomp.exe"
