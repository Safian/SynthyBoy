#!/usr/bin/env bash
# SynthyBoy - all-pass chain of an isolated source phaser at chosen settings: a noise capture at Wet 0 (dry) and at Wet 100 (wet) per setting, the chain response, and the fitted pole corner frequencies.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-phaser-poles.sh PRESET.SerumPreset OUTDIR RACK SLOT "LABEL fit=N kParamX=v kParamY=v ..." ["LABEL ..." ...]
#   RACK / SLOT name the phaser of the template (for example FXRack0 3). For every quoted line: the unit alone behind the noise probe (scripts/serum-fx-unit-probe.sh --clean --noise --sustain, 4 s) with
#   the given settings and Wet 100, Depth 0 and Feedback 0 unless the line sets them; the dry capture (Wet 0) is made once. The chain response P = (H - 0.75) / 0.5 of the full wet output
#   (the imported phaser's direct and chain gains) goes to OUTDIR/LABEL.csv (scripts/serum-tf-table.py --chain) and `fit=N` first order all-pass sections (no delay) are fitted to its phase
#   (scripts/serum-allpass-fit.py, 20 Hz .. 18 kHz; `fit=0` skips it); prints `LABEL poles Hz ...`, the delay and the rms phase error, then the phase and gain difference of the imported unit (rendered ours, same chain extraction, scripts/serum-chain-compare.py) against the source. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,9p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; rack="$3"; slot="$4"; shift 4
mkdir -p "$dir"
common=(--clean --noise --sustain)
bash "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" dry "$rack" "$slot" 60:127:0.1:3.6 4 --set kParamWet=0 "${common[@]}" > /dev/null
for line in "$@"; do
    read -r -a words <<< "$line"
    label="${words[0]}"; fit=8; sets=(--set kParamWet=100 --set kParamDepth=0 --set kParamFeedback=0)
    for w in "${words[@]:1}"; do
        case "$w" in fit=*) fit="${w#fit=}" ;; *) sets+=(--set "$w") ;; esac
    done
    bash "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" "$label" "$rack" "$slot" 60:127:0.1:3.6 4 "${sets[@]}" "${common[@]}" > /dev/null
    python3 "$root/scripts/serum-tf-table.py" "$dir/ref/dry.wav" "$dir/ref/$label.wav" --chain 0.75,0.5 --csv "$dir/$label.csv" --start 0.5 > /dev/null
    ours=""
    if [ -f "$dir/rep-high/$label.wav" ] && [ -f "$dir/rep-high/dry.wav" ]; then
        python3 "$root/scripts/serum-tf-table.py" "$dir/rep-high/dry.wav" "$dir/rep-high/$label.wav" --chain 0.75,0.5 --csv "$dir/$label-ours.csv" --start 0.5 > /dev/null
        ours="ours vs source: $(python3 "$root/scripts/serum-chain-compare.py" "$dir/$label.csv" "$dir/$label-ours.csv")"
    fi
    fitted=""
    if [ "$fit" != 0 ]; then fitted="$(python3 "$root/scripts/serum-allpass-fit.py" "$dir/$label.csv" --n "$fit" --fmin 20 --fmax 18000 --start-lo 150 --start-hi 6000 2>&1 | tr '\n' ' ')"; fi
    echo "$label $fitted $ours"
done
