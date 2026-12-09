#!/usr/bin/env bash
# SynthyBoy - cumulative stage presets of a source preset with the FX bus outputs off, captured with the reference runner.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-capture.sh PRESET OUTDIR NOTES DURATION [--bus-on] [--rack FXRack0]
#   PRESET is the .SerumPreset file (path), NOTES the note list of scripts/serum-fx-probe.py capture, DURATION in seconds. Writes prefx and up-to-* presets to OUTDIR and their captures to
#   OUTDIR/ref (scripts/serum-fx-probe.py stages and capture). The bus outputs (Global0.kParamFXBus1Vol and kParamFXBus2Vol) are set to 0 unless --bus-on, because a send into a parallel rack puts a dry
#   copy of the voice into every stage capture (docs/dsp-knowledge/fx-modulation.md "Stage comparison of a preset with a bus send"). --rack limits the stages to one rack (default all racks).
#   Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Quiet: one summary line; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; out="$2"; notes="$3"; dur="$4"; shift 4
bus=(--set-top Global0.kParamFXBus1Vol=0 --set-top Global0.kParamFXBus2Vol=0); racks=(--all-racks)
while [ $# -gt 0 ]; do
    case "$1" in
        --bus-on) bus=(); shift ;;
        --rack) racks=(--rack "$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
mkdir -p "$out"
python3 "$root/scripts/serum-fx-probe.py" stages --preset "$preset" ${racks[@]+"${racks[@]}"} ${bus[@]+"${bus[@]}"} --out "$out" > /dev/null
python3 "$root/scripts/serum-fx-probe.py" capture --out "$out/ref" --notes "$notes" --duration "$dur" "$out"/prefx.SerumPreset "$out"/up-to-*.SerumPreset > /dev/null
echo "captured $(ls "$out"/ref/*.wav | wc -l | tr -d ' ') stages in $out"
