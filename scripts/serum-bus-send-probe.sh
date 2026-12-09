#!/usr/bin/env bash
# SynthyBoy - source against ours for one variant of a preset's bus sends with every rack module off: per octave band mid and side level of both renders.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-bus-send-probe.sh PRESET.SerumPreset OUTDIR NAME NOTES DURATION [--no-mod] [-- TopKey.kParam=V ...]
#   Builds NAME.SerumPreset from PRESET with every FX module of every rack off and the top-level settings given after "--" (for example RoutingSlot1.kParamFXBus1Level=49.56 or
#   Global0.kParamFXBus1Vol=0), captures it with the source runner (NOTES: note:velocity:start:length,... , DURATION seconds), imports and renders it with our engine (tier high) and prints the
#   total level and the octave band table of both (scripts/serum-fx-probe.py bands, source = ref, ours = test). Needs SERUM_REFERENCE_RUNNER and SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; name="$3"; notes="$4"; dur="$5"; shift 5
tops=(); nomod=()
while [ $# -gt 0 ]; do
    case "$1" in
        --no-mod) nomod=(--no-mod); shift ;;
        --) shift; for t in "$@"; do tops+=(--set-top "$t"); done; break ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
probe="$root/scripts/serum-fx-probe.py"
mkdir -p "$dir/ref"
python3 "$probe" isolate --preset "$preset" --rack FXRack1 --in-place --only-slot 99 ${nomod[@]+"${nomod[@]}"} ${tops[@]+"${tops[@]}"} --out "$dir/$name.SerumPreset" > /dev/null
python3 "$probe" capture "$dir/$name.SerumPreset" --out "$dir/ref" --notes "$notes" --duration "$dur" > /dev/null 2>&1
python3 "$probe" rescore "$dir" --only "$name" --notes "$notes" --duration "$dur" > /dev/null
python3 "$probe" bands "$dir/ref/$name.wav" "$dir/rep-high/$name.wav"
