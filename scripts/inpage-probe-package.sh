#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: scripts/inpage-probe-package.sh SRC_BUILD NAME SKIN_DIR
# A probe package variant: copies the saved build SRC_BUILD (a folder name under $MPC_BUILDS, built with build-xl.sh / build-k61.sh --inpage-list-probe) to NAME and replaces its
# "Plugin Skins" folder by SKIN_DIR (a probe skin from sync-skin-from-components.py --inpage-list-tabs none|2|all --out-dir). The plugin binary is the same in every variant, so only
# the skin differs between the A / B / C packages of the load-time comparison. MPC_BUILDS defaults to .hw-local/mpc-builds next to the main checkout (set it when this runs from a
# worktree). Quiet on success (one line); safe to run twice (NAME is replaced).
set -eu
case "${1-}" in -h|--help|"") sed -n '5,10p' "$0"; exit 0 ;; esac
[ $# -eq 3 ] || { sed -n '5,5p' "$0" >&2; exit 2; }
src=$1; name=$2; skin=$3
builds=${MPC_BUILDS:-/Users/szabi/Documents/Projects/Safian/.hw-local/mpc-builds}
pkg="Safian - VST - SynthyBoy"
[ "$src" != "$name" ] || { echo "inpage-probe-package: NAME must differ from SRC_BUILD" >&2; exit 2; }
[ -d "$builds/$src/$pkg" ] || { echo "inpage-probe-package: no $builds/$src/$pkg" >&2; exit 1; }
[ -f "$skin/TUI.json" ] || { echo "inpage-probe-package: $skin has no TUI.json" >&2; exit 1; }
rm -rf "${builds:?}/$name"
mkdir -p "$builds/$name"
cp -R "$builds/$src/$pkg" "$builds/$name/$pkg"
rm -rf "$builds/$name/$pkg/Plugin Skins"
cp -R "$skin" "$builds/$name/$pkg/Plugin Skins"
echo "inpage-probe-package: $builds/$name ($(basename "$skin"))"
