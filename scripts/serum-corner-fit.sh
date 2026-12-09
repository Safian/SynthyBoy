#!/usr/bin/env bash
# SynthyBoy - corner frequency and Q of the filter that a unit applies to a noise probe: transfer table of the capture against the dry capture, fitted with one second order section.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-corner-fit.sh PROBE_DIR DRY_NAME lowpass|highpass NAME... [--fmin HZ] [--fmax HZ] [--free-gain]
#   PROBE_DIR/ref/DRY_NAME.wav is the noise capture with the unit off, PROBE_DIR/ref/NAME.wav the capture with it on (same notes). For each NAME the third-octave-spaced transfer table
#   (scripts/serum-tf-table.py, 120 points between --fmin 30 and --fmax 18000) is fitted by an RBJ biquad (scripts/serum-fit-biquad.py) and one line is printed:
#   "NAME corner Hz, Q, rms dB" as the fit tool reports them. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; dry="$2"; kind="$3"; shift 3
names=(); fmin=30; fmax=18000; fit=()
while [ $# -gt 0 ]; do
    case "$1" in
        --fmin) fmin="$2"; shift 2 ;;
        --fmax) fmax="$2"; shift 2 ;;
        --free-gain) fit+=(--free-gain); shift ;;
        *) names+=("$1"); shift ;;
    esac
done
for n in "${names[@]}"; do
    pts="$(python3 "$root/scripts/serum-tf-table.py" "$dir/ref/$dry.wav" "$dir/ref/$n.wav" --start 1 --end 3.5 --points 120 --fmin "$fmin" --fmax "$fmax" | awk '{ printf "%s:%s ", $1, $3 }')"
    printf '%s ' "$n"; python3 "$root/scripts/serum-fit-biquad.py" --kind "$kind" --points "$pts" ${fit[@]+"${fit[@]}"} | tr '\n' ' '; echo
done
