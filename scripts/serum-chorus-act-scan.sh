#!/usr/bin/env bash
# SynthyBoy - replay captures of scripts/serum-chorus-act.py once per environment setting and print the activity score of every setting.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-chorus-act-scan.sh OUTDIR TAG1,TAG2,... "VAR=a VAR2=b" ["VAR=c" ...] [--per-tag]
#   For every quoted setting (environment variables read by temporary hooks in the code under test; a word ARG:module.key=value is passed to synthyboy_fx_replay as an override) every tag is replayed
#   (serum-chorus-act.py replay) and scored against its source capture (serum-chorus-act.py score); one line per setting: the sum of the rms of ours minus source over the tags (ms).
#   --per-tag prints the score lines of every tag as well; SCORE_ARGS (environment) is passed to the score command (for example --taps). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; tags="$2"; shift 2
per=0; settings=()
while [ $# -gt 0 ]; do
    case "$1" in
        --per-tag) per=1; shift ;;
        *) settings+=("$1"); shift ;;
    esac
done
IFS=',' read -r -a tl <<< "$tags"
for setting in "${settings[@]}"; do
    envs=(X=1); args=()
    for w in $setting; do case "$w" in ARG:*) args+=(--set "${w#ARG:}") ;; *) envs+=("$w") ;; esac; done
    for t in "${tl[@]}"; do
        env "${envs[@]}" python3 "$root/scripts/serum-chorus-act.py" replay "$dir" --tag "$t" ${args[@]+"${args[@]}"} > /dev/null
    done
    out=$(python3 "$root/scripts/serum-chorus-act.py" score "$dir" --tags "$tags" ${SCORE_ARGS:-})
    [ "$per" = 1 ] && printf '%s\n' "$out" | sed '$d'
    printf '%-52s %s\n' "$setting" "$(printf '%s\n' "$out" | tail -n 1)"
done
