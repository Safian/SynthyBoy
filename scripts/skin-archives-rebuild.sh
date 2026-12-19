#!/bin/sh
# SynthyBoy - skin-archives-rebuild.sh: rebuild the committed skin archives from the skin of the checkout.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Usage: scripts/skin-archives-rebuild.sh
# Regenerates the skin from the components (scripts/sync-skin-from-components.py), builds every palette variant with
# scripts/build-studio-skin.py into a temporary folder and copies the archives over mpc-package/skins/*.zip. Use it after a skin or
# component change and to settle a merge conflict in the archives (they are binary: rebuild, never pick a side).
# Prints one summary line; exit 1 when a step fails.
set -eu
[ "$#" -eq 0 ] || { sed -n 6,10p "$0"; exit 1; }
root=$(cd "$(dirname "$0")/.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
python3 "$root/scripts/sync-skin-from-components.py" >/dev/null
python3 "$root/scripts/build-studio-skin.py" --all --zip "$out/skins" >"$out/build.log" 2>&1 || { tail -5 "$out/build.log"; exit 1; }
cp "$out"/skins/*.zip "$root/mpc-package/skins/"
echo "skin-archives-rebuild: $(ls "$out"/skins/*.zip | wc -l | tr -d ' ') archives written to mpc-package/skins"
