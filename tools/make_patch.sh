#!/usr/bin/env bash
# Writes patches/0006-port-settings.patch again: what the ps2-native-recomp working tree has on top of the other patches.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
kit=$here/ps2-native-recomp
clone=$(mktemp -d); trap 'rm -rf "$clone"' EXIT
git clone -q --no-checkout "$kit" "$clone"
cd "$clone"
git config core.autocrlf false
git checkout -q "$(git -C "$kit" rev-parse HEAD)"
for patch in "$here"/patches/*.patch; do
  case $patch in *0006-*) ;; *) git apply "$patch" ;; esac
done
git add -A
git -C "$kit" ls-files -m -o --exclude-standard | tr -d '\r' | while read -r file; do tr -d '\r' < "$kit/$file" > "$file"; done
git add -N .
git diff > "$here/patches/0006-port-settings.patch"
git diff --stat
