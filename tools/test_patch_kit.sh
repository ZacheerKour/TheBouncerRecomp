#!/usr/bin/env bash
# Checks tools/patch_kit.sh on a clone of its own in a temporary folder: needs no disc and no network, and changes nothing here.
# "devtest.py check" and the GitHub workflow run it.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
top=$(mktemp -d); trap 'cd "$here"; rm -rf "$top"' EXIT
mkdir "$top/it's a path"; cd "$top/it's a path"
repo=repo; kit=repo/ps2-native-recomp
export GIT_CONFIG_COUNT=3 GIT_CONFIG_KEY_2=core.safecrlf GIT_CONFIG_VALUE_2=false GIT_CONFIG_KEY_0=protocol.file.allow GIT_CONFIG_VALUE_0=always GIT_CONFIG_KEY_1=advice.detachedHead GIT_CONFIG_VALUE_1=false
fail() { echo "patch_kit: $1" >&2; exit 1; }

git clone -q "$here" "$repo"
rm -rf "$repo/patches"; cp -r "$here/patches" "$repo/"; cp "$here/tools/patch_kit.sh" "$repo/tools/"
pin=$(git -C "$repo" rev-parse :ps2-native-recomp)
git -C "$repo" config submodule.ps2-native-recomp.url "$here/ps2-native-recomp"

# what it should be, made the plain way
git clone -q "$here/ps2-native-recomp" "$top/want"
git -C "$top/want" checkout -q "$pin"
for patch in "$here"/patches/*.patch; do git -C "$top/want" apply "$patch"; done

run() { bash "$repo/tools/patch_kit.sh" > "$top/log" 2>&1 || { cat "$top/log" >&2; fail "$1: it failed"; }; }
good() {
  [ "$(git -C "$kit" rev-parse HEAD)" = "$pin" ] || fail "$1: not at the pinned commit"
  diff -r --strip-trailing-cr --exclude=.git --exclude=games "$top/want" "$kit" >&2 || fail "$1: not the pinned commit with the patches"
}
mine() { [ "$(cat "$kit/games/bouncer/bouncer.ps2" "$kit/games/bouncer/keys.ini")" = "card
keys" ] || fail "$1: a file of the player is lost"; }

run clean; good clean
mkdir -p "$kit/games/bouncer"; echo card > "$kit/games/bouncer/bouncer.ps2"; echo keys > "$kit/games/bouncer/keys.ini"

touch "$top/before"
run again; good again; mine again
[ -z "$(find "$kit" -newer "$top/before" -type f -not -path '*/.git/*')" ] || fail "again: files were written, so all would be built again"
[ -z "$(git -C "$kit" stash list)" ] || fail "again: the patches were put aside as if they were edits"

# only the first two patches, as after an update of this repository, and an edit by hand
older() {
  git -C "$kit" checkout -q . && git -C "$kit" clean -fdq
  for patch in "$here"/patches/000[12]-*.patch; do git -C "$kit" apply "$patch"; done
  echo "// by hand" >> "$kit/host/window.cpp"; echo "a note" > "$kit/note.txt"
}
kept() {
  git -C "$kit" show 'stash@{0}:host/window.cpp' | grep -q "// by hand" || fail "$1: an edit is lost"
  [ "$(git -C "$kit" show 'stash@{0}^3:note.txt')" = "a note" ] || fail "$1: a new file is lost"
}
older
run older; good older; mine older; kept older

# the same on another commit of the toolkit, whose own change is in a patched file
older; git -C "$kit" stash -q -u
echo "// other version" >> "$kit/host/window.cpp"
git -C "$kit" -c user.name=test -c user.email=test@example.com commit -qam other
older
run "other commit"; good "other commit"; mine "other commit"; kept "other commit"

# a patch that does not fit: nothing may be touched
older; echo "not a patch" > "$repo/patches/9999-bad.patch"
! bash "$repo/tools/patch_kit.sh" > "$top/log" 2>&1 || fail "bad patch: no error"
grep -q 9999-bad "$top/log" || fail "bad patch: the error does not name it"
grep -q "// by hand" "$kit/host/window.cpp" || fail "bad patch: the folder was changed"
mine "bad patch"
echo "patch_kit ok: clean, again, older patches, another commit, bad patch"
