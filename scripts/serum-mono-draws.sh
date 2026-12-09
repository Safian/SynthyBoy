#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-mono-draws.sh OUT_DIR BASE_PRESET NOTES MODE LFO_COUNT... [-- extra serum-lane-draws.py arguments]
#   RandomPhase start draw (Q0.16 turns) per note of one isolated sine oscillator (unison 1) on the reference runner, one line per routed-LFO count.
#   MODE: mono (monophonic legato voice) or poly (polyphony 8). NOTES: key:velocity:start:length,... (see scripts/serum-lane-draws.py).
#   Captures land in OUT_DIR/<mode><count>/. Prints `mode count: draw draw ...`. Exit 0 / 1.
set -euo pipefail
if [[ "${1:-}" == "--help" || $# -lt 5 ]]; then sed -n 4,8p "$0"; exit 0; fi
out=$1 base=$2 notes=$3 mode=$4
shift 4
counts=()
while [[ $# -gt 0 && "$1" != "--" ]]; do counts+=("$1"); shift; done
[[ "${1:-}" == "--" ]] && shift
here=$(cd "$(dirname "$0")" && pwd)
mono=1; poly=()
if [[ "$mode" == "poly" ]]; then mono=0; poly=(--poly 8); fi
last=$(echo "$notes" | tr ',' '\n' | awk -F: '{ e = $3 + $4 } e > m { m = e } END { print m + 0.8 }')
for n in "${counts[@]}"; do
    line=$(python3 "$here/serum-lane-draws.py" "$out/$mode$n" --base "$base" --osc 0 --unison 1 --mono "$mono" ${poly[@]+"${poly[@]}"} --routed-lfos "$n" \
        --notes "$notes" --length "$last" "$@" | sed 's/^ *[0-9]*  L+0= *\([0-9]*\).*/\1/' | tr '\n' ' ')
    echo "$mode $n: $line"
done
