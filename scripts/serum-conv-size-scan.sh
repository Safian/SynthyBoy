#!/usr/bin/env bash
# SynthyBoy - the time scale of the source convolution impulse against ours, per Size knob value (noise through a lone Convolution, impulse extracted from both renders).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-conv-size-scan.sh BASE.SerumPreset DIR SIZE... [-- --set kParamX=V ...]
#   BASE is a noise probe whose FXRack0 slot 0 is the Convolution (for example round9/conv-noise/n81.SerumPreset). For every SIZE: DIR/nSIZE.SerumPreset (isolate --set kParamSize=SIZE and the extra
#   --set values), capture with the source runner, import and render with ours (rescore), extract both impulses (serum-ir-extract.py) and print the duration of ours over the source (1.0 = same, from the drift of the lag between the two impulses) and the offset
#   in samples. DIR/none.SerumPreset is the dry noise. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
base="$1"; dir="$2"; shift 2
sizes=(); extra=()
while [ $# -gt 0 ]; do
    if [ "$1" = "--" ]; then shift; extra=("$@"); break; fi
    sizes+=("$1"); shift
done
probe="$root/scripts/serum-fx-probe.py"; ir="$root/scripts/serum-ir-extract.py"
mkdir -p "$dir/ref"
sets=()
for e in ${extra[@]+"${extra[@]}"}; do sets+=(--set "$e"); done
python3 "$probe" isolate --preset "$base" --rack FXRack0 --in-place --only-slot 99 --out "$dir/none.SerumPreset" > /dev/null
new=("$dir/none.SerumPreset")
for s in "${sizes[@]}"; do
    python3 "$probe" isolate --preset "$base" --rack FXRack0 --in-place --only-slot 0 --set "kParamSize=$s" ${sets[@]+"${sets[@]}"} --out "$dir/n$s.SerumPreset" > /dev/null
    new+=("$dir/n$s.SerumPreset")
done
python3 "$probe" capture "${new[@]}" --out "$dir/ref" --duration 4 > /dev/null
python3 "$probe" rescore "$dir" --duration 4 > /dev/null
for s in "${sizes[@]}"; do
    python3 "$ir" extract "$dir/ref/none.wav" "$dir/ref/n$s.wav" "$dir/ir-src-n$s.wav" > /dev/null
    python3 "$ir" extract "$dir/ref/none.wav" "$dir/rep-high/n$s.wav" "$dir/ir-our-n$s.wav" > /dev/null
    echo "size $s: $(python3 "$ir" lags "$dir/ir-src-n$s.wav" "$dir/ir-our-n$s.wav" --win-ms 30 --max-ms 320 | grep duration | head -1)"
done
