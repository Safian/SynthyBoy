#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-gain-grid-diff.sh DIR TYPE RESO VAR FREQ... [--floor DB]
#   rms of native against reference gain (scripts/serum-gain-diff.py) of the tables DIR/g_TYPE_fNN_rRESO_vVAR_{reference,native}.txt of scripts/serum-eq-grid.sh,
#   one value per FREQ (NN = knob x 100); one line "TYPE rRESO vVAR: fNN rms ...". Default floor -30 dB. Exit 0.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,6p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; type="$2"; reso="$3"; var="$4"; shift 4
floor=-30; freqs=()
while [ $# -gt 0 ]; do
    case "$1" in --floor) floor="$2"; shift 2 ;; *) freqs+=("$1"); shift ;; esac
done
line="$type r$reso v$var:"
for f in "${freqs[@]}"; do
    n="g_${type}_f${f}_r${reso}_v${var}"
    v=$(python3 "$root/scripts/serum-gain-diff.py" --floor "$floor" "$dir/${n}_reference.txt" "$dir/${n}_native.txt" 2>/dev/null | awk '{print $5}')
    line="$line f$f $v"
done
echo "$line"
