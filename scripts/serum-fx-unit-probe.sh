#!/usr/bin/env bash
# SynthyBoy - one FX unit of a source preset isolated with chosen settings, captured with the source runner and rendered with ours (tier high).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-unit-probe.sh PRESET.SerumPreset OUTDIR NAME RACK SLOT NOTES DURATION [--set kParam=V ...] [--clean [--osc-volume V] [--table REL] [--embed WAV] [--env kParamX=V ...] [--global kParamX=V ...] [--fresh] [--bare] [--keep-mod] [--noise] [--sustain]]
#   Builds OUTDIR/NAME.SerumPreset (only unit SLOT of RACK, for example FXRack1 1, kept in place and on, the settings --set applied, no modulation routes, every other module off; with --clean the unit sits behind the probe oscillator of scripts/serum-fx-probe.py make-clean, volume V, default 0.5, in rack 0), captures it
#   (NOTES: note:velocity:start:length,... , DURATION seconds) into OUTDIR/ref/NAME.wav and renders ours into OUTDIR/rep-high/NAME.wav. Prints the two paths. Needs SERUM_REFERENCE_RUNNER
#   and SERUM_ROOT. --env sets a parameter of the probe envelope (for example kParamAttack=3: a level ramp); --embed WAV: the probe oscillator plays a one-frame table of that WAV (a clean sine); --fresh deletes ref/NAME.* and rep-high/NAME.* first (captures are reused by name otherwise). Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,10p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; name="$3"; rack="$4"; slot="$5"; notes="$6"; dur="$7"; shift 7
sets=()
clean=0; fresh=0; vol=0.5; keepmod=; extra=()
while [ $# -gt 0 ]; do
    case "$1" in
        --set) sets+=(--set "$2"); shift 2 ;;
        --clean) clean=1; shift ;;
        --keep-mod) keepmod="--keep-fx-mod"; shift ;;
        --noise) extra+=(--noise); shift ;;
        --bare) extra+=(--bare); shift ;;
        --sustain) extra+=(--sustain); shift ;;
        --osc-volume) vol="$2"; shift 2 ;;
        --table) extra+=(--table "$2"); shift 2 ;;
        --embed) extra+=(--embed "$2"); shift 2 ;;
        --env) extra+=(--env "$2"); shift 2 ;;
        --global) extra+=(--global "$2"); shift 2 ;;
        --fresh) fresh=1; shift ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
probe="$root/scripts/serum-fx-probe.py"
mkdir -p "$dir/ref"
if [ "$fresh" = 1 ]; then rm -f "$dir/ref/$name".* "$dir/rep-high/$name".*; fi
if [ "$clean" = 1 ]; then
    python3 "$probe" make-clean --template "$preset" --rack "$rack" --only-slot "$slot" --osc-volume "$vol" $keepmod ${extra[@]+"${extra[@]}"} ${sets[@]+"${sets[@]}"} --out "$dir/$name.SerumPreset" > /dev/null
else
    python3 "$probe" isolate --preset "$preset" --rack "$rack" --in-place --only-slot "$slot" --no-mod ${sets[@]+"${sets[@]}"} --out "$dir/$name.SerumPreset" > /dev/null
fi
python3 "$probe" capture "$dir/$name.SerumPreset" --out "$dir/ref" --notes "$notes" --duration "$dur" > /dev/null 2>&1
python3 "$probe" rescore "$dir" --only "$name" --notes "$notes" --duration "$dur" > /dev/null
echo "$dir/ref/$name.wav $dir/rep-high/$name.wav"
