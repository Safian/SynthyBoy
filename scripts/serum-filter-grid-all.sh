#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-filter-grid-all.sh BASE.SerumPreset OUT_ROOT TYPE[,TYPE...] [--freqs 0,0.25,0.5,0.75,1] [--reso 0,50,100] [--var 50] [--params K=V] [--tier high|low]
#   One scripts/serum-eq-grid.sh run per type into OUT_ROOT/TYPE (reference and native gain tables per cutoff, resonance and Var), then one scripts/serum-filter-grid-summary.py line per type.
#   Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. A type whose directory exists is skipped (safe to run twice); the run directories stay (--rerun-native needs the reference WAVs). Exit 0 / 1.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,6p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
base="$1"; out="$2"; types="$3"; shift 3
freqs=0,0.25,0.5,0.75,1; reso=0,50,100; var=50; rest=()
while [ $# -gt 0 ]; do
    case "$1" in
        --freqs) freqs="$2"; shift 2 ;;
        --reso) reso="$2"; shift 2 ;;
        --var) var="$2"; shift 2 ;;
        *) rest+=("$1"); shift ;;
    esac
done
IFS=',' read -ra tl <<< "$types"
for t in "${tl[@]}"; do
    [ -d "$out/$t" ] && continue
    bash "$root/scripts/serum-eq-grid.sh" "$base" "$out/$t" --types "$t" --freqs "$freqs" --reso "$reso" --var "$var" "${rest[@]+"${rest[@]}"}" > "$out/$t.log" 2>&1 || echo "$t: run failed (see $out/$t.log)"
    python3 "$root/scripts/serum-filter-grid-summary.py" "$out/$t"
done
