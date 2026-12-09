#!/usr/bin/env bash
# SynthyBoy - level and spectrum of a source filter over Drive x Resonance x oscillator volume, native minus reference.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-phaser-drive-grid.sh OUT_DIR CASE OSC FILTER_MODULE "RESO..." "VOLUME..." "DRIVE..." [ENV=VALUE ...]
#   One serum-variants.py call per (reso, volume): the oscillator OSC (0, 1 or 2) alone, filter 1 off, FILTER_MODULE (VoiceFilter0) with Reso r, the oscillator
#   volume v and Drive d of the lists. Prints `reso volume drive: lvl spec env sm`. The ENV=VALUE words are exported to the native render (experiment switches).
#   Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and built tools of build-dev; the reference captures are cached in OUT_DIR/cache. Exit 0 / 1.
set -euo pipefail
if [[ "${1:-}" == "--help" || $# -lt 7 ]]; then sed -n 5,9p "$0"; [[ $# -ge 1 ]] && exit 0 || exit 1; fi
out=$1 case_id=$2 osc=$3 module=$4 resos=$5 volumes=$6 drives=$7
shift 7
for kv in "$@"; do export "${kv?}"; done
here=$(cd "$(dirname "$0")" && pwd)
other=1; [[ "$module" == "VoiceFilter1" ]] && other=0
for r in $resos; do
    for v in $volumes; do
        args=()
        for d in $drives; do
            args+=("d${d/./_}=only:osc$osc;nofilter$other;set:Oscillator$osc.kParamVolume=$v;set:$module.kParamReso=$r;set:$module.kParamDrive=$d")
        done
        python3 "$here/serum-variants.py" "$case_id" "$out/r${r/./_}v${v/./_}" --cache "$out/cache" "${args[@]}" \
            | sed -n 's/^  d\([0-9_]*\) *lvl= *\([-+0-9.]*\) *spec= *\([0-9.]*\) *env= *\([0-9.]*\) *sm= *\([-+0-9.]*\).*/\1 \2 \3 \4 \5/p' \
            | while read -r dd lv sp en sm; do echo "reso $r vol $v drive ${dd/_/.}: $lv $sp $en $sm"; done
    done
done
