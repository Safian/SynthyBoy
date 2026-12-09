#!/usr/bin/env bash
# SynthyBoy - static transfer curve of an isolated source unit (and of ours) at chosen settings, from a slow sawtooth ramp through the unit at Wet 0 and Wet 100.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-transfer-probe.sh PRESET.SerumPreset OUTDIR RACK SLOT "LABEL kParamX=v ..." ["LABEL ..." ...] [-- OSC_VOLUME [NOTE]]
#   The unit (RACK, SLOT of the template, for example FXRack0 3) alone behind the probe oscillator (scripts/serum-fx-unit-probe.sh --clean --sustain, a sawtooth of NOTE, default MIDI note 0 = 8.2 Hz,
#   volume OSC_VOLUME, default 0.5, 3.6 s). One dry capture (Wet 0) per distinct settings line without the drive-like values is not needed: every line makes its own pair (Wet 0 and Wet 100 with the given
#   settings), so a settings line applies to both. Writes OUTDIR/LABEL-ref.csv (source) and OUTDIR/LABEL-ours.csv (ours) with scripts/serum-transfer-curve.py (columns x,y,spread) and prints one
#   line per label: the lags and the largest and mean |ours - source| of the curves in the common x range. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,8p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; rack="$3"; slot="$4"; shift 4
lines=(); vol=0.5; note=0
while [ $# -gt 0 ]; do
    if [ "$1" = "--" ]; then vol="${2:-0.5}"; note="${3:-0}"; break; fi
    lines+=("$1"); shift
done
mkdir -p "$dir"
for line in "${lines[@]}"; do
    read -r -a words <<< "$line"
    label="${words[0]}"; sets=()
    for w in "${words[@]:1}"; do sets+=(--set "$w"); done
    for wet in 0 100; do
        bash "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" "$label-w$wet" "$rack" "$slot" "$note:127:0.1:3.4" 3.6 --set "kParamWet=$wet" "${sets[@]}" --clean --sustain --osc-volume "$vol" > /dev/null
    done
    python3 "$root/scripts/serum-transfer-curve.py" "$dir/ref/$label-w0.wav" "$dir/ref/$label-w100.wav" --csv "$dir/$label-ref.csv" --start 0.6 --end 3.4 > /dev/null
    python3 "$root/scripts/serum-transfer-curve.py" "$dir/rep-high/$label-w0.wav" "$dir/rep-high/$label-w100.wav" --csv "$dir/$label-ours.csv" --start 0.6 --end 3.4 > /dev/null
    echo "$label $(python3 "$root/scripts/serum-transfer-curve.py" "$dir/ref/$label-w0.wav" "$dir/ref/$label-w100.wav" --start 0.6 --end 3.4 | head -1) | $(python3 "$root/scripts/serum-curve-compare.py" "$dir/$label-ref.csv" "$dir/$label-ours.csv")"
done
