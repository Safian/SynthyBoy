#!/usr/bin/env bash
# SynthyBoy - release trajectory of the multiband compressor after a level step down: source capture against our replay, level difference per window.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-comp-step.sh TEMPLATE.SerumPreset OUTDIR --slot N --replay-slot P --sustains "0.1 0.01" [--note 36] [--hold 0.15] [--vol 0.5] [--step-ms 100] [--set kParamX=V ...] [--rset module.key=V ...]
#   The unit at position N of FXRack0 is isolated (scripts/serum-fx-probe.py make-clean, sustained saw on --note) with Env0 held --hold seconds at full level and then falling in 10 ms to each
#   sustain level (0.1 is -20 dB, 0.01 is -40 dB). Every probe is captured with the unit on (source output) and off (its input); the input is replayed through the imported unit (instance slot P,
#   --rset overrides of the replay) and printed per --step-ms window with scripts/serum-gain-curve.py --series (input level, source gain, our gain). Needs SERUM_ROOT
#   and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 8 ]; then sed -n "2,9p" "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
tpl="$1"; out="$2"; shift 2
slot=""; rslot=""; sustains="0.1 0.01"; note=36; hold=0.15; vol=0.5; stepms=100; sets=(); rsets=()
while [ $# -gt 0 ]; do
    case "$1" in
        --slot) slot="$2"; shift 2 ;;
        --replay-slot) rslot="$2"; shift 2 ;;
        --sustains) sustains="$2"; shift 2 ;;
        --note) note="$2"; shift 2 ;;
        --hold) hold="$2"; shift 2 ;;
        --vol) vol="$2"; shift 2 ;;
        --step-ms) stepms="$2"; shift 2 ;;
        --set) sets+=("--set $2"); shift 2 ;;
        --rset) rsets+=(--set "$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
[ -n "$slot" ] && [ -n "$rslot" ] || { echo "missing --slot or --replay-slot" >&2; exit 1; }
mkdir -p "$out/ref" "$out/out"
spec="$out/spec.txt"; : > "$spec"; names=()
for s in $sustains; do
    n="S$s"
    env="--env kParamAttack=0.0 --env kParamHold=$hold --env kParamDecay=0.01 --env kParamSustain=$s --env kParamRelease=0.01"
    echo "$n --template $tpl --rack FXRack0 --only-slot $slot --osc-volume $vol $env ${sets[*]-}" >> "$spec"
    echo "$n-off --template $tpl --rack FXRack0 --only-slot $slot --osc-volume $vol $env --set kParamEnable=0" >> "$spec"
    names+=("$n")
done
bash "$root/scripts/serum-fx-sweep.sh" "$spec" "$out" --notes "$note:100:0.2:3.0" --duration 3.6 > /dev/null
for n in "${names[@]}"; do cp "$out/ref/$n-off.wav" "$out/ref/$n-in.wav"; done
for n in "${names[@]}"; do
    imp="$out/imp-$n"; rm -rf "$imp"; mkdir -p "$imp"
    "$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$out/$n.SerumPreset" --out "$imp" --content-dir "$imp/content" --serum-root "${SERUM_ROOT:?}" > /dev/null
    sb="$(ls "$imp"/*.sbpreset | head -1)"
    rm -f "$out/out/$n.wav"
    "${SERUM_FX_REPLAY:-$root/build-dev/tools/preset-render/synthyboy_fx_replay}" "$sb" "$rslot" "$out/ref/$n-in.wav" "$out/out/$n.wav" --bpm 120 --content-dir "$imp/content" ${rsets[@]+"${rsets[@]}"} > /dev/null
    rm -rf "$imp/content"
    echo "$n"
    python3 "$root/scripts/serum-gain-curve.py" "$out/ref/$n-in.wav" "$out/ref/$n.wav" "$out/out/$n.wav" --win-ms "$stepms" --from-s 0.1 --to-s 3.5 --series
done
