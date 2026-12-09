#!/usr/bin/env bash
# SynthyBoy - the Hall impulse response of the source and of ours at several settings (sustained noise, identical input), with the tap table of each.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-hall-ir-grid.sh PRESET.SerumPreset OUTDIR RACK SLOT POINT... [--seconds 6]
#   POINT = NAME,kParamSize=V[,kParamDelay=V][,kParamWidth=V]... (Wet is 100 at every point). For each POINT the unit SLOT of RACK is isolated behind a noise probe
#   (scripts/serum-fx-unit-probe.sh --clean --noise --sustain), captured with the source runner (the dry capture of the same noise once as OUTDIR/ref/dry.wav), the dry capture is replayed
#   through our imported slot (scripts/serum-iso-replay.sh) and the impulse responses of both are extracted (OUTDIR/ir/NAME-src.wav, NAME-our.wav). Prints per POINT the score of ours
#   against the source (spectrum / envelope / level) and the tap table of scripts/serum-hall-gfit.py (source row, then ours). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; rack="$3"; slot="$4"; shift 4
secs=6; points=()
while [ $# -gt 0 ]; do
    case "$1" in
        --seconds) secs="$2"; shift 2 ;;
        *) points+=("$1"); shift ;;
    esac
done
dur=$((secs + 2)); notes="60:100:0.1:$secs"
mkdir -p "$dir/ir" "$dir/ref"
if [ ! -f "$dir/ref/dry.wav" ]; then
    "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" dry "$rack" "$slot" "$notes" "$dur" --set kParamWet=0 --clean --noise --sustain > /dev/null
fi
for p in "${points[@]}"; do
    IFS=',' read -r -a parts <<< "$p"
    name="${parts[0]}"; sets=(--set kParamWet=100); size=
    for kv in "${parts[@]:1}"; do
        sets+=(--set "$kv"); case "$kv" in kParamSize=*) size="${kv#kParamSize=}" ;; esac
    done
    [ -n "$size" ] || { echo "$name: kParamSize is required" >&2; exit 1; }
    "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" "$name" "$rack" "$slot" "$notes" "$dur" "${sets[@]}" --clean --noise --sustain > /dev/null
    cp "$dir/ref/dry.wav" "$dir/ref/$name-in.wav"
    sc="$("$root/scripts/serum-iso-replay.sh" "$dir" "$dir/iso" "$name" --slot 1 | sed -E 's/spectrum_db:([0-9.-]+),envelope_db:([0-9.-]+),level_delta_db:([0-9.-]+).*/spec \1 env \2 level \3/' | cut -c1-120)"
    python3 "$root/scripts/serum-ir-extract.py" extract "$dir/ref/dry.wav" "$dir/ref/$name.wav" "$dir/ir/$name-src.wav" --len-ms 2500 > /dev/null
    python3 "$root/scripts/serum-ir-extract.py" extract "$dir/ref/dry.wav" "$dir/iso/$name.wav" "$dir/ir/$name-our.wav" --len-ms 2500 > /dev/null
    echo "$sc"
    python3 "$root/scripts/serum-hall-gfit.py" "$dir/ir/$name-src.wav" --size "$size" --ref "$dir/ir/$name-our.wav" | sed -E "s#^/[^ ]*/($name-(src|our))\.wav#\1#"
    rm -rf "$dir/iso/imp-$name"
done
