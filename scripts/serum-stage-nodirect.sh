#!/usr/bin/env bash
# SynthyBoy - identical-input stage comparison with the direct-routed sources subtracted: the stage capture and the capture of its input both contain the oscillators that bypass the FX racks.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-nodirect.sh STAGES_DIR OUT_DIR PREV_NAME STAGE_NAME SLOT NOTES DURATION [--osc 0,1,2] [--set ARG ...]
#   STAGES_DIR holds prefx.SerumPreset and the up-to-* presets with their ref/ captures (scripts/serum-stage-capture.sh). Oscillators routed Direct (RoutingSlot dest Direct) skip the FX racks; their
#   signal is in every capture and an identical-input replay would run it through the stage. The oscillators in --osc (default 0,1,2: the ones that go through the racks) are switched off in a copy of
#   prefx and captured with NOTES / DURATION (OUT_DIR/direct/ref/direct.wav, kept when present), subtracted from the input and the stage capture (OUT_DIR/ref), and the stage is replayed through
#   slot SLOT with the remaining --set arguments (each passed as `--set ARG`, for example --set --script --set chorus.mix=FILE) by scripts/serum-stage-iso.sh. Prints the iso line (ours - source:
#   spectrum, envelope, level, side-mid dB). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,11p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; out="$2"; prev="$3"; stage="$4"; slot="$5"; notes="$6"; dur="$7"; shift 7
oscs="0,1,2"; extra=()
while [ $# -gt 0 ]; do
    case "$1" in
        --osc) oscs="$2"; shift 2 ;;
        --set) extra+=(--set "$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
mkdir -p "$out/ref" "$out/direct/ref"
cp "$dir/$stage.SerumPreset" "$out/$stage.SerumPreset"
if [ ! -f "$out/direct/ref/direct.wav" ]; then
    sets=(--set-top Global0.kParamFXBus1Vol=0 --set-top Global0.kParamFXBus2Vol=0)
    IFS=',' read -r -a ol <<< "$oscs"
    for o in "${ol[@]}"; do sets+=(--set-top "Oscillator$o.kParamEnable=0"); done
    python3 "$root/scripts/serum-fx-probe.py" isolate --preset "$dir/prefx.SerumPreset" --only-slot 0 "${sets[@]}" --out "$out/direct/direct.SerumPreset" > /dev/null
    python3 "$root/scripts/serum-fx-probe.py" capture --out "$out/direct/ref" --notes "$notes" --duration "$dur" --force "$out/direct/direct.SerumPreset" > /dev/null
fi
for s in "$prev" "$stage"; do
    python3 "$root/scripts/serum-fx-probe.py" wav-sub "$dir/ref/$s.wav" "$out/direct/ref/direct.wav" "$out/ref/$s.wav" > /dev/null
done
bash "$root/scripts/serum-stage-iso.sh" "$out" "$prev" "$stage" "$slot" ${extra[@]+"${extra[@]}"}
