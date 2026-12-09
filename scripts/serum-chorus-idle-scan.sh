#!/usr/bin/env bash
# SynthyBoy - replay click-train captures at several levels through one imported chorus slot, once per environment setting, and print the first tap delay error per level.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-chorus-idle-scan.sh SBPRESET SLOT LEVELDIR OUTDIR LEVEL1,LEVEL2,... "VAR=a VAR2=b" ["VAR=c" ...] [--times T1,T2,...] [--skip N]
#   LEVELDIR/o<LEVEL>/ref/cg-in.wav is the click train with the chorus off, LEVELDIR/o<LEVEL>/ref/cg.wav the source capture with the chorus on.
#   For every quoted environment setting (temporary hooks in the code under test; a word ARG:module.key=value is passed to synthyboy_fx_replay as an override) each level is replayed to OUTDIR and scripts/serum-chorus-clicks.py gives the first tap
#   delay D1 of every click; the rms of ours minus source (ms) is printed per level and the sum over the levels on one line. --times: click times in seconds
#   (default 0.05, 3.05, ... 21.05), --skip N: clicks left out at the start (default 1). Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
sb="$1"; slot="$2"; dir="$3"; out="$4"; levels="$5"; shift 5
times="0.05,3.05,6.05,9.05,12.05,15.05,18.05,21.05"
skip=1
settings=()
while [ $# -gt 0 ]; do
    case "$1" in
        --times) times="$2"; shift 2 ;;
        --skip) skip="$2"; shift 2 ;;
        *) settings+=("$1"); shift ;;
    esac
done
mkdir -p "$out"
IFS=',' read -r -a ll <<< "$levels"
for setting in "${settings[@]}"; do
    line=""
    total=0
    for lv in "${ll[@]}"; do
        f="$out/o$lv.wav"
        rm -f "$f"
        envs=(X=1); args=()
        for w in $setting; do case "$w" in ARG:*) args+=("${w#ARG:}") ;; *) envs+=("$w") ;; esac; done
        env "${envs[@]}" "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$slot" "$dir/o$lv/ref/cg-in.wav" "$f" --bpm 120 ${args[@]+"${args[@]}"} > /dev/null
        res=$(python3 "$root/scripts/serum-chorus-clicks.py" "$dir/o$lv/ref/cg-in.wav" "$dir/o$lv/ref/cg.wav" "$f" --times "$times")
        rms=$(printf '%s\n' "$res" | awk -v skip="$skip" '/^t / { n++; if (n > skip) { d = $8 - $3; s += d * d; k++ } } END { printf "%.2f", (k ? sqrt (s / k) : 0) }')
        line="$line $lv:$rms"
        total=$(awk -v a="$total" -v b="$rms" 'BEGIN { printf "%.2f", a + b }')
    done
    printf '%-44s %s  sum %s\n' "$setting" "$line" "$total"
done
