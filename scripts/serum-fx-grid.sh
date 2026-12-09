#!/usr/bin/env bash
# SynthyBoy - replay a dry capture through one imported FX slot for a grid of one or two parameters and score each result against a reference.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-grid.sh DRY.wav SBPRESET SLOT KEY[+KEY2] V1,V2,... OUTDIR [-- score-script args...]
#   KEY is a module key (e.g. delay.filter_spread); two keys joined with + take values written A+B (e.g. hyperdim.mix+hyperdim.dim_mix 40+90,52+90).
#   For every value the replay is written to OUTDIR/KEY=V.wav; the files are then handed to
#   scripts/serum-delay-band-fit.py (the arguments after `--`, e.g. --ref REF.wav; or `compare REF.wav` to score each with serum-fx-probe.py compare).
#   Quiet apart from that script's lines. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dry="$1"; sb="$2"; slot="$3"; key="$4"; values="$5"; out="$6"; shift 6
[ "${1:-}" = "--" ] && shift
mkdir -p "$out"
files=()
IFS='+' read -r -a keys <<< "$key"
IFS=',' read -r -a list <<< "$values"
for v in "${list[@]}"; do
    f="$out/$key=$v.wav"
    rm -f "$f"
    IFS='+' read -r -a vals <<< "$v"
    over=()
    for i in "${!keys[@]}"; do over+=("${keys[$i]}=${vals[$i]}"); done
    content=()
    [ -d "$(dirname "$sb")/content" ] && content=(--content-dir "$(dirname "$sb")/content")
    "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$slot" "$dry" "$f" --bpm 120 ${content[@]+"${content[@]}"} "${over[@]}" > /dev/null
    files+=("$f")
done
if [ "${1:-}" = "compare" ]; then
    for f in "${files[@]}"; do
        printf "%-48s " "$(basename "$f")"
        python3 "$root/scripts/serum-fx-probe.py" compare "$2" "$f" | grep -E "spectrum_db|envelope_db|level_delta|side_mid_delta|aligned_rms" | tr -d ' \n"'
        echo
    done
else
    python3 "$root/scripts/serum-delay-band-fit.py" "$dry" "${files[@]}" "$@"
fi
