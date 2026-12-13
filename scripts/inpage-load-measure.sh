#!/bin/bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# usage: scripts/inpage-load-measure.sh [--device xl|k61] LABEL OUT_DIR [RUNS] [SWITCHES]
# The load-time measurement of ONE installed probe variant (the caller installed it and holds the device lock): RUNS (default 8) restarts of the app with project open and first plugin page
# (scripts/inpage-open-timing.py), then SWITCHES (default 12) tab switches on each of three pairs (play1,osca  env1,lfo1  osca,env1: the same pairs for every variant) with
# .agents/skills/mpc-tab-latency (tap, poll the plugin status until it names the new view; median and p90 per pair). Output: OUT_DIR/LABEL-open.txt and OUT_DIR/LABEL-switch-<pair>.txt, one line
# per pair on stdout (the "median"/"p90" lines of the tool). MPC_TOOLS must name the folder with devices.env when this runs from a worktree.
set -u
case ${1:-} in -h|--help|"") sed -n '5,10p' "$0"; exit 0 ;; esac
device=xl
if [ "${1:-}" = "--device" ]; then device=$2; shift 2; fi
[ $# -ge 2 ] || { sed -n '5,5p' "$0" >&2; exit 2; }
label=$1; out=$2; runs=${3:-8}; switches=${4:-12}
REPO=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$out"
python3 "$REPO/scripts/inpage-open-timing.py" --device "$device" --restart --runs "$runs" --out "$out/$label-open.txt" | tail -n 2 | sed "s/^/$label open: /"
for pair in play1,osca env1,lfo1 osca,env1; do
  f="$out/$label-switch-${pair/,/_}.txt"
  python3 "$REPO/.agents/skills/mpc-tab-latency/mpc-switch-latency.py" --device "$device" --no-lock --between "$pair" --count "$switches" > "$f" 2>&1
  echo "$label switch $pair: $(grep -i 'median\|p90' "$f" | tr '\n' ' ')"
done
