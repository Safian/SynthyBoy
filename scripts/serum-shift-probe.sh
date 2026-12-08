#!/usr/bin/env bash
# SynthyBoy - fundamental of the left and right channel of a source frequency shifter (rack slot) for a list of parameter sets, on a sustained 261.6 Hz saw.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-shift-probe.sh PRESET.SerumPreset OUTDIR SLOT "kParamA=1 kParamB=2" ["kParamA=3" ...]
#   For every parameter set builds a clean single-oscillator probe with only rack-0 slot SLOT (0 based) and those kParam values (kParamWet=100 is added unless the set names
#   kParamWet), captures it with the source runner and prints `set | L Hz | R Hz | shift of L / R against 261.6256 Hz`. Needs SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,6p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; slot="$3"; shift 3
mkdir -p "$dir/ref"
probe="$root/scripts/serum-fx-probe.py"
i=0
for set in "$@"; do
    i=$((i + 1)); name="sp$i"
    args=(); case "$set" in *kParamWet*) ;; *) args+=(--set kParamWet=100) ;; esac
    for kv in $set; do args+=(--set "$kv"); done
    python3 "$probe" make-clean --template "$preset" --only-slot "$slot" "${args[@]}" --sustain --out "$dir/$name.SerumPreset" > /dev/null
    python3 "$probe" capture "$dir/$name.SerumPreset" --out "$dir/ref" --notes "60:100:0.1:2.0" --duration 3 --force > /dev/null 2>&1
    l="$(python3 "$root/scripts/serum-spectrum-peaks.py" "$dir/ref/$name.wav" --top 1 --start 0.5 --len 1 --fmin 20 --fmax 2000 --channel L | awk '{print $1}')"
    r="$(python3 "$root/scripts/serum-spectrum-peaks.py" "$dir/ref/$name.wav" --top 1 --start 0.5 --len 1 --fmin 20 --fmax 2000 --channel R | awk '{print $1}')"
    printf '%s | %s | %s | %+.2f / %+.2f\n' "$set" "$l" "$r" "$(echo "$l - 261.6256" | bc -l)" "$(echo "$r - 261.6256" | bc -l)"
done
