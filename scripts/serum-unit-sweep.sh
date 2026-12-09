#!/usr/bin/env bash
# SynthyBoy - one parameter of an isolated FX unit swept over values: source capture and ours per value, with the onset delay of each (the time of the first sample above a threshold after the note start).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-unit-sweep.sh PRESET.SerumPreset OUTDIR NAME RACK SLOT NOTES DURATION PARAM v1,v2,... AFTER [THRESH_DB] [probe args of scripts/serum-fx-unit-probe.sh ...]
#   Runs scripts/serum-fx-unit-probe.sh once per value (captures OUTDIR/ref/NAME-<param>-<value>.wav, renders ours into OUTDIR/rep-high/) with `--set PARAM=value` added to the probe arguments
#   (for example `--clean --set kParamWet=100 --set kParamPreDelayBeatSync=1`) and prints one line per value: `value source_onset_s ours_onset_s` (delay after AFTER seconds; default threshold -60 dBFS).
#   The onset search window is 1.5 s (SWEEP_WINDOW=S sets another). Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and the built renderer / importer of build-dev. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 9 ]; then sed -n '2,8p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; name="$3"; rack="$4"; slot="$5"; notes="$6"; dur="$7"; param="$8"; values="$9"; after="${10}"; shift 10
thresh=-60
if [ $# -gt 0 ] && [[ "$1" =~ ^-?[0-9.]+$ ]]; then thresh="$1"; shift; fi
IFS=',' read -r -a vs <<< "$values"
for v in "${vs[@]}"; do
    n="$name-$param-$v"
    bash "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" "$n" "$rack" "$slot" "$notes" "$dur" --set "$param=$v" "$@" > /dev/null
    s="$(python3 "$root/scripts/serum-onset-times.py" "$dir/ref/$n.wav" --after "$after" --thresh-db "$thresh" --window "${SWEEP_WINDOW:-1.5}" | sed -E 's/.*delay ([0-9.]+|none).*/\1/;s/.*none.*/none/')"
    o="$(python3 "$root/scripts/serum-onset-times.py" "$dir/rep-high/$n.wav" --after "$after" --thresh-db "$thresh" --window "${SWEEP_WINDOW:-1.5}" | sed -E 's/.*delay ([0-9.]+|none).*/\1/;s/.*none.*/none/')"
    echo "$v $s $o"
done
