#!/usr/bin/env bash
# SynthyBoy - level of a clean single-oscillator probe against its Bus 1 send and the Bus 1 destination, in the source instrument and in our render.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-bus-law-probe.sh TEMPLATE.SerumPreset OUTDIR [--sends "0 25 50 75 100"] [--dests "0 1 2"] [--route kParamX=V ...] [--global kParamX=V ...] [--noise] [--rack FXRackN SLOT] [--slot RoutingSlotN [--keep-mod] [--only N]] [--notes LIST]
#   For every Bus 1 send level S (percent) and every Bus 1 destination D (0 Main, 1 Direct, 2 Bus 2) builds a clean one-oscillator probe from TEMPLATE (empty racks, routing slot of oscillator 1
#   with kParamFXBus1Level=S, Global kParamFXBus1Dest=D; --route / --global add settings to every probe, --rack keeps slot SLOT of that rack in place; --slot RoutingSlotN instead takes the whole TEMPLATE with its modulation off and every FX off, and sets the send of that routing slot; --only N keeps FX slot N of rack 0 instead of none), captures them with the source runner, imports and renders them with our engine (tier high)
#   and prints one line per probe: left level (0.3 .. 2.5 s) of the source and of ours, and ours minus source. Needs SERUM_REFERENCE_RUNNER and SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
template="$1"; dir="$2"; shift 2
sends="0 25 50 75 100"; dests="0 1 2"; routes=(); globals=(); noise=(); rack=(); slot=""; nomod=(--no-mod); only=99; notes="60:100:0.1:1.5"
while [ $# -gt 0 ]; do
    case "$1" in
        --sends) sends="$2"; shift 2 ;;
        --dests) dests="$2"; shift 2 ;;
        --route) routes+=(--route "$2"); shift 2 ;;
        --global) globals+=(--global "$2"); shift 2 ;;
        --noise) noise=(--noise); shift ;;
        --slot) slot="$2"; shift 2 ;;
        --keep-mod) nomod=(); shift ;;
        --only) only="$2"; shift 2 ;;
        --notes) notes="$2"; shift 2 ;;
        --rack) rack=(--rack "$2" --only-slot "$3" --in-place); shift 3 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
probe="$root/scripts/serum-fx-probe.py"
mkdir -p "$dir/ref"
names=()
for d in $dests; do
    for s in $sends; do
        n="d${d}-s${s}"
        if [ -n "$slot" ]; then
            python3 "$probe" isolate --preset "$template" --only-slot "$only" ${nomod[@]+"${nomod[@]}"} --set-top "$slot.kParamFXBus1Level=$s" --set-top "Global0.kParamFXBus1Dest=$d" --out "$dir/$n.SerumPreset" > /dev/null
        else
        python3 "$probe" make-clean --template "$template" --sustain ${noise[@]+"${noise[@]}"} ${rack[@]+"${rack[@]}"} --route "kParamFXBus1Level=$s" --global "kParamFXBus1Dest=$d" \
            ${routes[@]+"${routes[@]}"} ${globals[@]+"${globals[@]}"} --out "$dir/$n.SerumPreset" > /dev/null
        fi
        names+=("$n")
    done
done

files=(); for n in "${names[@]}"; do files+=("$dir/$n.SerumPreset"); done
python3 "$probe" capture "${files[@]}" --out "$dir/ref" --notes "$notes" --duration 2.5 > /dev/null 2>&1
python3 "$probe" rescore "$dir" --only "d" --notes "$notes" --duration 2.5 > /dev/null
lv() { python3 "$probe" stereo-stats "$1" --start 0.3 --end 1.5 | awk '{print $3}'; }
for n in "${names[@]}"; do
    s=$(lv "$dir/ref/$n.wav"); o=$(lv "$dir/rep-high/$n.wav")
    awk -v n="$n" -v a="$s" -v b="$o" 'BEGIN { printf "%s source %.2f ours %.2f diff %+.2f\n", n, a, b, b - a }'
done
