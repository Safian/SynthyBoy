#!/usr/bin/env bash
# SynthyBoy - replay a click train through one imported chorus slot for a grid of depth and sweep phase and print the tap delay error against a reference capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-chorus-grid.sh DRY.wav SBPRESET SLOT REF.wav OUTDIR DEPTH1,DEPTH2,... PHASE1,PHASE2,... [--first N]
#   For every depth (chorus.depth plain value) and phase (chorus.classic_phase degrees) the replay is written to OUTDIR/d<depth>-p<phase>.wav and
#   scripts/serum-chorus-taps.py --vs prints the first tap rms difference (L, R) in ms against REF.wav over the first N clicks (default 14, first click skipped).
#   Quiet apart from one line per grid point. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dry="$1"; sb="$2"; slot="$3"; ref="$4"; out="$5"; depths="$6"; phases="$7"; shift 7
first=14
[ "${1:-}" = "--first" ] && first="$2"
mkdir -p "$out"
IFS=',' read -r -a dl <<< "$depths"
IFS=',' read -r -a pl <<< "$phases"
for d in "${dl[@]}"; do
    for p in "${pl[@]}"; do
        f="$out/d$d-p$p.wav"
        rm -f "$f"
        "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$slot" "$dry" "$f" --bpm 120 "chorus.depth=$d" "chorus.classic_phase=$p" > /dev/null
        printf "depth %-7s phase %-5s " "$d" "$p"
        python3 "$root/scripts/serum-chorus-taps.py" "$dry" "$ref" --vs "$f" --first "$first" | sed -E 's/ clicks, rms ([0-9.]+) ms, mean ([-+0-9.]+) ms.*/ rms \1 mean \2/' | tr '\n' ' '
        echo
    done
done
