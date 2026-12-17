#!/usr/bin/env bash
# Brings ps2-native-recomp to its pinned commit with every file of patches/ applied, whatever state it is in.
# Edits and older patches found there go to a git stash; ignored files (games/ with the memory card and keys.ini) are not touched.
set -euo pipefail
# relative paths from here on: Git Bash does not translate an absolute one with an apostrophe for git.exe
cd "$(dirname "$0")/.."
kit=ps2-native-recomp
pin=$(git rev-parse :ps2-native-recomp)

put_aside() {
  [ -n "$(git status --porcelain)" ] || return 0
  git stash push -q --include-untracked -m "before tools/patch_kit.sh"
  echo "ps2-native-recomp held older patches or edits. They are kept; to see them:"
  echo "  git -C ps2-native-recomp stash show -p --include-untracked"
}

# .git is tested first: without it git would work on this repository instead
if [ -e "$kit/.git" ] && [ "$(git -C "$kit" rev-parse HEAD)" != "$pin" ]; then (cd "$kit" && put_aside); fi
git submodule update --init "$kit"

cd "$kit"
index=$(git rev-parse --absolute-git-dir)/patch-kit-index
trap 'rm -f "$index"' EXIT
export GIT_INDEX_FILE=$index
git read-tree "$pin"
for patch in ../patches/*.patch; do
  git apply --cached "$patch" || { echo "patches/$(basename "$patch") does not fit ps2-native-recomp $pin" >&2; exit 1; }
done
want=$(git write-tree)
git -c core.safecrlf=false add -A
have=$(git write-tree)
unset GIT_INDEX_FILE

if [ "$have" = "$want" ]; then echo "patches already applied"; exit 0; fi
put_aside
git restore --source="$want" -- .
echo "patches applied"
