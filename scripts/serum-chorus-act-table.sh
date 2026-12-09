#!/usr/bin/env bash
# SynthyBoy - score of every capture of a list against a grid of one environment variable: one row per capture, one column per value (rms of ours minus source, ms).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-chorus-act-table.sh OUTDIR TAG1,TAG2,... VAR V1,V2,... ["FIXED=1 OTHER=2"]
#   Every tag of OUTDIR (scripts/serum-chorus-act.py captures) is replayed once per value of the environment variable VAR (read by a temporary hook in the code under test; the fixed settings are
#   added) and scored with scripts/serum-chorus-act.py score (SCORE_ARGS, for example --taps, is passed on). Prints a header with the values and one row per tag with the rms in ms and the value
#   with the smallest rms at the end. Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; tags="$2"; var="$3"; values="$4"; fixed="${5:-}"
IFS=',' read -r -a tl <<< "$tags"
IFS=',' read -r -a vl <<< "$values"
printf '%-12s' tag; for v in "${vl[@]}"; do printf '%9s' "$v"; done; printf '   best\n'
for t in "${tl[@]}"; do
    printf '%-12s' "$t"
    best=""; bestv=999999
    for v in "${vl[@]}"; do
        envs=(X=1 "$var=$v")
        for w in $fixed; do envs+=("$w"); done
        env "${envs[@]}" python3 "$root/scripts/serum-chorus-act.py" replay "$dir" --tag "$t" > /dev/null
        r=$(python3 "$root/scripts/serum-chorus-act.py" score "$dir" --tags "$t" ${SCORE_ARGS:-} | tail -n 1 | sed 's/sum of rms //; s/ ms//')
        printf '%9s' "$r"
        if awk -v a="$r" -v b="$bestv" 'BEGIN { exit !(a + 0 < b + 0) }'; then bestv="$r"; best="$v"; fi
    done
    printf '   %s\n' "$best"
done
