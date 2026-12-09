#!/usr/bin/env bash
# SynthyBoy - route law probe of one FX parameter: a macro route onto it on an isolated unit with noise input, source capture against the imported replay, per macro value and route amount.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-route-law-probe.sh TEMPLATE.SerumPreset OUTDIR --rack FXRack0 --slot N --dest-type FXEQ --dest-id ID --param kParamFreq1 --replay-slot P
#            [--in-place] [--macros 0,50,100] [--amounts 50] [--set kParamName=value ...] [--free-slot 40]
#   The unit at position N of --rack is isolated with a noise oscillator (scripts/serum-fx-probe.py make-clean, Wet 100 unless --set says otherwise). Every variant sets Macro 8 to
#   a macro value and writes one route of amount `amount` percent from Macro 8 (plain curve) onto --param of the unit (the destination is found by name and id by the reference instrument;
#   ID is the position of the unit in its rack, 100 + position in rack 1). The source captures go to OUTDIR/ref/, the replays through the imported unit (instance slot P) to OUTDIR/out/;
#   one line per variant: name and the score of ours - source (spectrum, envelope, level, side-mid, dB). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 8 ]; then sed -n '2,10p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
tpl="$1"; out="$2"; shift 2
rack=FXRack0; slot=""; dtype=""; did=""; param=""; rslot=""; inplace=(); macros="0,50,100"; amounts="50"; sets=(); free=40
while [ $# -gt 0 ]; do
    case "$1" in
        --rack) rack="$2"; shift 2 ;;
        --slot) slot="$2"; shift 2 ;;
        --dest-type) dtype="$2"; shift 2 ;;
        --dest-id) did="$2"; shift 2 ;;
        --param) param="$2"; shift 2 ;;
        --replay-slot) rslot="$2"; shift 2 ;;
        --in-place) inplace=(--in-place); shift ;;
        --macros) macros="$2"; shift 2 ;;
        --amounts) amounts="$2"; shift 2 ;;
        --set) sets+=(--set "$2"); shift 2 ;;
        --free-slot) free="$2"; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
for v in slot dtype did param rslot; do [ -n "${!v}" ] || { echo "missing --$v" >&2; exit 1; }; done
mkdir -p "$out/ref" "$out/out"
base="$out/base.SerumPreset"
python3 "$root/scripts/serum-fx-probe.py" make-clean --template "$tpl" --rack "$rack" --only-slot "$slot" ${inplace[@]+"${inplace[@]}"} --noise --sustain --set kParamWet=100 ${sets[@]+"${sets[@]}"} --out "$base" > /dev/null
spec="$out/spec.txt"; : > "$spec"
IFS=',' read -r -a ms <<< "$macros"; IFS=',' read -r -a as <<< "$amounts"
for a in "${as[@]}"; do
    for m in "${ms[@]}"; do
        echo "m${m}a${a} Macro7.kParamValue=$m ModSlot${free}:source=[32,0] ModSlot${free}:destModuleTypeString=\"$dtype\" ModSlot${free}:destModuleID=$did ModSlot${free}:destModuleParamName=\"$param\" ModSlot${free}:destModuleParamID=1 ModSlot${free}.kParamAmount=$a ModSlot${free}.kParamBypass=0" >> "$spec"
    done
done
bash "$root/scripts/serum-route-variants.sh" "$base" "$spec" "$out" --notes 60:100:0.5:5 --duration 6.2 > /dev/null
# the input of every variant: the capture of the isolated unit switched off
python3 "$root/scripts/serum-fx-probe.py" make-clean --template "$tpl" --rack "$rack" --only-slot "$slot" ${inplace[@]+"${inplace[@]}"} --noise --sustain --set kParamEnable=0 --out "$out/in.SerumPreset" > /dev/null
names=()
while read -r name _; do names+=("$name"); done < "$spec"
python3 "$root/scripts/serum-fx-probe.py" capture "$out/in.SerumPreset" --out "$out/ref" --notes 60:100:0.5:5 --duration 6.2 > /dev/null
for n in "${names[@]}"; do ln -sf "in.wav" "$out/ref/$n-in.wav"; done
bash "$root/scripts/serum-iso-replay.sh" "$out" "$out/out" "${names[@]}" --slot "$rslot" --set --routes --set 60:100:0.5:5 --set 6.2 2>&1 | grep -v "^route" | sed -E 's/relative_rms.*//; s/(spectrum|envelope|level_delta|side_mid_delta)_db://g' | cut -c1-120
