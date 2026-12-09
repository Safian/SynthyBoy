#!/usr/bin/env bash
# SynthyBoy - static gain curve of an FX unit against the input level: sustained probe notes at a series of oscillator volumes through the isolated unit, source capture against our replay.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-comp-static.sh TEMPLATE.SerumPreset OUTDIR --rack FXRack0 --slot N --replay-slot P [--note 36] [--steps 20] [--step-db 3] [--top-vol 0.5] [--from-s 1.5] [--to-s 3.0] [--set kParamX=V ...] [--off-from DIR] [--notes NOTES]
#   --set sets a parameter of the isolated unit on the unit-on probes (repeatable); --off-from DIR copies the unit-off captures ref/L*-off.wav of an earlier run (same template, note and volumes), so only the unit-on captures are made. --notes replaces the note list of the capture (NOTE:VEL:START:LENGTH,...).
#   The unit at position N of --rack is isolated (scripts/serum-fx-probe.py make-clean, sustained saw on --note) at --steps oscillator volumes, --top-vol falling by --step-db each step; every volume is
#   captured with the unit on (source output) and off (its input); the replay of the input through the imported unit (instance slot P) is scored. One line per step:
#   the iso line of scripts/serum-iso-replay.sh: the scores of ours against the source and the levels (dB RMS) of the input, the source output and our output. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 8 ]; then sed -n "2,10p" "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
tpl="$1"; out="$2"; shift 2
notes=""; sets=(); offfrom=""; rack=FXRack0; slot=""; rslot=""; note=36; steps=20; stepdb=3; top=0.5; from=1.5; to=3.0
while [ $# -gt 0 ]; do
    case "$1" in
        --rack) rack="$2"; shift 2 ;;
        --slot) slot="$2"; shift 2 ;;
        --replay-slot) rslot="$2"; shift 2 ;;
        --note) note="$2"; shift 2 ;;
        --steps) steps="$2"; shift 2 ;;
        --step-db) stepdb="$2"; shift 2 ;;
        --top-vol) top="$2"; shift 2 ;;
        --from-s) from="$2"; shift 2 ;;
        --to-s) to="$2"; shift 2 ;;
        --set) sets+=("--set $2"); shift 2 ;;
        --off-from) offfrom="$2"; shift 2 ;;
        --notes) notes="$2"; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
[ -n "$slot" ] && [ -n "$rslot" ] || { echo "missing --slot or --replay-slot" >&2; exit 1; }
mkdir -p "$out/ref" "$out/out"
spec="$out/spec.txt"; : > "$spec"; names=()
i=0
while [ "$i" -lt "$steps" ]; do
    vol="$(awk -v t="$top" -v s="$stepdb" -v i="$i" 'BEGIN { printf "%.6f", t * 10 ^ (-s * i / 20) }')"
    echo "L$i --template $tpl --rack $rack --only-slot $slot --sustain --osc-volume $vol ${sets[*]-}" >> "$spec"
    echo "L$i-off --template $tpl --rack $rack --only-slot $slot --sustain --osc-volume $vol --set kParamEnable=0" >> "$spec"
    names+=("L$i")
    i=$((i + 1))
done
if [ -n "$offfrom" ]; then mkdir -p "$out/ref"; for n in "${names[@]}"; do cp "$offfrom/ref/$n-off.wav" "$out/ref/"; done; fi
dur="$(awk -v t="$to" 'BEGIN { printf "%.1f", t + 0.6 }')"
bash "$root/scripts/serum-fx-sweep.sh" "$spec" "$out" --notes "${notes:-$note:100:0.2:$dur}" --duration "$dur" > /dev/null
for n in "${names[@]}"; do cp "$out/ref/$n-off.wav" "$out/ref/$n-in.wav"; done
bash "$root/scripts/serum-iso-replay.sh" "$out" "$out/out" "${names[@]}" --slot "$rslot" 2>&1 | grep -E "^L[0-9]+ " | sed -E "s/spectrum_db:([-0-9.e]+),envelope_db:([-0-9.e]+),level_delta_db:([-0-9.e]+),side_mid_delta_db:[-0-9.e]+,/spectrum \1 envelope \2 level(ours-source) \3 |/" | cut -c1-420
