#!/usr/bin/env bash
# SynthyBoy - replay a dry capture through one imported FX slot for a grid of one parameter and score each result against a reference echo.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-grid.sh DRY.wav SBPRESET SLOT KEY V1,V2,... OUTDIR [-- score-script args...]
#   KEY is a module key (e.g. delay.filter_spread). For every value the replay is written to OUTDIR/KEY=V.wav; the files are then handed to
#   scripts/serum-delay-band-fit.py (the arguments after `--`, e.g. --ref REF.wav; or `compare REF.wav` to score each with serum-fx-probe.py compare). Quiet apart from that script's lines. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dry="$1"; sb="$2"; slot="$3"; key="$4"; values="$5"; out="$6"; shift 6
[ "${1:-}" = "--" ] && shift
mkdir -p "$out"
files=()
IFS=',' read -r -a list <<< "$values"
for v in "${list[@]}"; do
    f="$out/$key=$v.wav"
    rm -f "$f"
    "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$slot" "$dry" "$f" --bpm 120 "$key=$v" > /dev/null
    files+=("$f")
done
if [ "${1:-}" = "compare" ]; then
    for f in "${files[@]}"; do
        printf "%-40s " "$(basename "$f")"
        python3 "$root/scripts/serum-fx-probe.py" compare "$2" "$f" | grep -E "spectrum_db|envelope_db|level_delta|aligned_rms|lr_corr" | tr -d ' \n'
        echo
    done
else
    python3 "$root/scripts/serum-delay-band-fit.py" "$dry" "${files[@]}" "$@"
fi
