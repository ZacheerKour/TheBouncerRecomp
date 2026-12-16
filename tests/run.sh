#!/usr/bin/env bash
# Builds and runs the port's own small tests with the toolkit's portable compiler.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
"$here/ps2-native-recomp/tools/portable/llvm-mingw/bin/clang++.exe" -std=c++20 -Wall -Wextra -static \
  -I"$here/src/pcsettings" -I"$here/ps2-native-recomp/host" "$here/tests/pcs_menu_test.cpp" "$here/src/pcsettings/menu.cpp" -o "$out/t.exe"
"$out/t.exe"
