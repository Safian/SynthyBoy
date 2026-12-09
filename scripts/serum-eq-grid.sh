#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-eq-grid.sh BASE.SerumPreset OUT_DIR --types HEQ12,LEQ12 --freqs 0.2,0.3 [--reso 50] [--var 100] [--tier high|low] [--params K=V,K=V] [--notes LIST] [--rerun-native PREV_DIR]
#   --params adds plainParams to every case (e.g. kParamKeyTrack=1); --notes sets the note list. --reso and --var take one value or a comma list (every combination is a case).
#   One gain table (reference and native, wet against dry) per imported equaliser type and Freq knob value through scripts/serum-filter-response.py
#   (case name TYPE_fNN_rNN_vNN, e.g. HEQ12_f80_r50_v100). BASE is the dry one-oscillator preset with the filter module present and disabled.
#   Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. OUT_DIR must be new or empty. Quiet on success (the tool prints one line per case). Exit 0 / 1.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
base="$1"; out="$2"; shift 2
types=HEQ12; freqs=0.5; reso=50; var=100; extra=(); params=""
while [ $# -gt 0 ]; do
    case "$1" in
        --types) types="$2"; shift 2 ;;
        --freqs) freqs="$2"; shift 2 ;;
        --reso) reso="$2"; shift 2 ;;
        --var) var="$2"; shift 2 ;;
        --tier) extra+=(--tier "$2"); shift 2 ;;
        --notes) extra+=(--notes "$2"); shift 2 ;;
        --params) params=",$2"; shift 2 ;;
        --rerun-native) cd "$root" && exec python3 scripts/serum-filter-response.py --rerun-native "$2" "$out" "${extra[@]+"${extra[@]}"}" ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
args=()
IFS=',' read -ra tl <<< "$types"
IFS=',' read -ra fl <<< "$freqs"
IFS="," read -ra rl <<< "$reso"
IFS="," read -ra vl <<< "$var"
for t in "${tl[@]}"; do
    for f in "${fl[@]}"; do
        for r in "${rl[@]}"; do
            for v in "${vl[@]}"; do
                n="${t}_f$(printf "%.0f" "$(echo "$f * 100" | bc -l)")_r${r}_v${v}"
                args+=(--case "$n=kParamFreq=$f,kParamReso=$r,kParamVar=$v$params,kParamType='\"$t\"'")
            done
        done
    done
done
cd "$root" && python3 scripts/serum-filter-response.py "$base" "$out" --module VoiceFilter0 "${args[@]}" "${extra[@]+"${extra[@]}"}"
