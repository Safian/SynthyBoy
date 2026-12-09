#!/usr/bin/env bash
# SynthyBoy - static lower (upward) gain curves of the multiband compressor over the global RatioBelow and one band's RatioBelow, source captures and the best engine lower ratio per curve.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-comp-lower-grid.sh TEMPLATE.SerumPreset OUTDIR --slot N --replay-slot P [--bands 36:0,72:1,112:2] [--globals "0 0.25 0.5 1"] [--ratios "0.25 0.5 1"] [--steps 8] [--step-db 8]
#                                         [--candidates "0 1 2 3 5 7 10 15 20 30 50 70 100"] [--base-sets "kParamX=V ..."] [--replay-only]
#   For every band NOTE:INDEX and every global / band RatioBelow pair, a neutral probe (every band gain 0, no downward ratio, Wet 100, Makeup 1, only band INDEX has a RatioBelow) is captured at --steps oscillator
#   volumes falling --step-db per step (scripts/serum-comp-static.sh), then the imported unit is replayed with each candidate lower ratio (percent) of that band and the level error rms
#   --replay-only keeps the captures of combinations whose directory exists. A candidate named imp keeps the lower ratio of the importer, so a law change is scored on the saved captures; a negative
#   candidate is a lower expansion.
#   over the steps is printed: one line "note global ratio best_candidate rms_at_best | rms per candidate". The unit-off captures are made once per note and reused. Needs SERUM_ROOT and
#   SERUM_REFERENCE_RUNNER. Results under OUTDIR/n<note>-g<global>-r<ratio>/, summary OUTDIR/summary.txt. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n '2,13p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
tpl="$1"; out="$2"; shift 2
slot=""; rslot=""; bands="36:0,72:1,112:2"; globals="0 0.25 0.5 1"; ratios="0.25 0.5 1"; steps=8; stepdb=8
cands="0 1 2 3 5 7 10 15 20 30 50 70 100"; replayonly=0
base="kParamMultiband=1 kParamWet=100 kParamMakeup=1 kParamGain0=0 kParamGain1=0 kParamGain2=0 kParamRatio0=0 kParamRatio1=0 kParamRatio2=0 kParamThresh=0.5 kParamThreshUD0=100 kParamThreshUD1=100 kParamThreshUD2=100"
while [ $# -gt 0 ]; do
    case "$1" in
        --slot) slot="$2"; shift 2 ;;
        --replay-slot) rslot="$2"; shift 2 ;;
        --bands) bands="$2"; shift 2 ;;
        --globals) globals="$2"; shift 2 ;;
        --ratios) ratios="$2"; shift 2 ;;
        --steps) steps="$2"; shift 2 ;;
        --step-db) stepdb="$2"; shift 2 ;;
        --candidates) cands="$2"; shift 2 ;;
        --base-sets) base="$2"; shift 2 ;;
        --replay-only) replayonly=1; shift ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
[ -n "$slot" ] && [ -n "$rslot" ] || { echo "missing --slot or --replay-slot" >&2; exit 1; }
mkdir -p "$out"; : > "$out/summary.txt"
bandname=(low mid high)
IFS=',' read -r -a blist <<< "$bands"
for nb in "${blist[@]}"; do
    note="${nb%%:*}"; bi="${nb#*:}"; off=""
    for g in $globals; do
        for r in $ratios; do
            dir="$out/n$note-g$g-r$r"
            sets=()
            for kv in $base; do sets+=(--set "$kv"); done
            sets+=(--set "kParamRatioBelow=$g")
            for j in 0 1 2; do
                v=0; [ "$j" = "$bi" ] && v="$r"
                sets+=(--set "kParamRatioBelow$j=$v")
            done
            extra=(); [ -n "$off" ] && extra=(--off-from "$off")
            if [ "$replayonly" = 0 ] || [ ! -d "$dir" ]; then
                bash "$root/scripts/serum-comp-static.sh" "$tpl" "$dir" --rack FXRack0 --slot "$slot" --replay-slot "$rslot" --note "$note" --steps "$steps" --step-db "$stepdb" "${sets[@]}" ${extra[@]+"${extra[@]}"} > "$dir.static.txt" 2>&1 || { echo "capture failed: $dir" >&2; exit 1; }
            fi
            [ -z "$off" ] && off="$dir"
            names="$(seq -s' ' 0 $((steps - 1)) | sed 's/\([0-9][0-9]*\)/L\1/g')"
            for c in $cands; do
                ( bash "$root/scripts/serum-iso-replay.sh" "$dir" "$dir/cand$c" $names --slot "$rslot" --reuse-import $(if [ "$c" != imp ]; then echo "--set compressor.${bandname[$bi]}.lower_ratio=$c"; fi) 2>&1 | grep -E "^L[0-9]+ " | sed -E 's/.*level_delta_db:([-0-9.e]+),.*/\1/' | awk '{ s += $1 * $1; n++ } END { if (n) printf "%.3f", sqrt(s / n) }' > "$dir/rms-$c.txt" ) &
            done
            wait
            line=""; best=""; bestv=999
            for c in $cands; do
                res="$(cat "$dir/rms-$c.txt")"
                line="$line $c:$res"
                if awk -v a="$res" -v b="$bestv" 'BEGIN { exit !(a < b) }'; then best="$c"; bestv="$res"; fi
            done
            rm -rf "$dir"/cand*
            echo "note $note g $g r $r best $best rms $bestv |$line" | tee -a "$out/summary.txt"
        done
    done
done
