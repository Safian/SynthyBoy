#!/usr/bin/env bash
# SynthyBoy - level change of one rack module fed from the FX buses, in the source instrument and in our render, for one source preset and a list of top-level settings.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-bus-probe.sh PRESET.SerumPreset OUTDIR NAME [--rack FXRackN] [--slot N] [--set kParam=V ...] [--no-mod] [-- TopKey.kParam=V ...]
#   Builds NAME-ut (only slot N of the rack kept in place, with the --set values; default rack FXRack1, slot 2) and NAME-none (every FX off) from PRESET with the --set-top settings,
#   captures both with the source runner, imports and renders both with our engine (serum-fx-probe.py rescore, tier high) and prints the level of ut minus none (L R dB, 0.3 .. 2.5 s) and the absolute left levels
#   for the source and for ours. --no-mod drops the modulation routes of both. Needs SERUM_REFERENCE_RUNNER and SERUM_ROOT. Quiet apart from the result line; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; name="$3"; shift 3
rack=FXRack1; slot=2; sets=(); tops=(); nomod=()
while [ $# -gt 0 ]; do
    case "$1" in
        --rack) rack="$2"; shift 2 ;;
        --slot) slot="$2"; shift 2 ;;
        --set) sets+=(--set "$2"); shift 2 ;;
        --no-mod) nomod=(--no-mod); shift ;;
        --) shift; for t in "$@"; do tops+=(--set-top "$t"); done; break ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
probe="$root/scripts/serum-fx-probe.py"
mkdir -p "$dir/ref"
python3 "$probe" isolate --preset "$preset" --rack "$rack" --in-place --only-slot "$slot" ${sets[@]+"${sets[@]}"} ${nomod[@]+"${nomod[@]}"} ${tops[@]+"${tops[@]}"} --out "$dir/$name-ut.SerumPreset" > /dev/null
python3 "$probe" isolate --preset "$preset" --rack "$rack" --in-place --only-slot 99 ${nomod[@]+"${nomod[@]}"} ${tops[@]+"${tops[@]}"} --out "$dir/$name-none.SerumPreset" > /dev/null
notes="48:64:0.1:0.5,60:96:0.7:0.65,64:84:0.7:0.65,67:112:1.2:0.45,72:76:1.9:0.3"
python3 "$probe" capture "$dir/$name-ut.SerumPreset" "$dir/$name-none.SerumPreset" --out "$dir/ref" --notes "$notes" --duration 4 > /dev/null 2>&1
python3 "$probe" rescore "$dir" --only "$name-" --notes "$notes" --duration 4 > /dev/null
lv() { python3 "$probe" stereo-stats "$1" --start 0.3 --end 2.5 | awk '{print $3, $5}'; }
read -r sl sr <<< "$(lv "$dir/ref/$name-ut.wav")"; read -r nl nr <<< "$(lv "$dir/ref/$name-none.wav")"
read -r ol or_ <<< "$(lv "$dir/rep-high/$name-ut.wav")"; read -r pl pr <<< "$(lv "$dir/rep-high/$name-none.wav")"
awk -v n="$name" -v a="$sl" -v b="$sr" -v c="$nl" -v d="$nr" -v e="$ol" -v f="$or_" -v g="$pl" -v h="$pr" 'BEGIN { printf "%s source dL %+.2f dR %+.2f | ours dL %+.2f dR %+.2f | abs source ut %.2f none %.2f ours ut %.2f none %.2f (L dBFS)\n", n, a - c, b - d, e - g, f - h, a, c, e, g }'
