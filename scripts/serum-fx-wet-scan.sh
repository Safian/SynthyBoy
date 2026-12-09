#!/usr/bin/env bash
# SynthyBoy - level of an isolated source effect against ours over a list of Wet values (the wet law of one module).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-wet-scan.sh OUTDIR TEMPLATE.SerumPreset RACK SLOT (position in the rack, 0 based; the replay slot is SLOT + 1 of the isolated import) WET1,WET2,... ["kParamX=v kParamY=w"] [--window 1.0:2.5] [--notes 60:100:0.2:3.5] [--osc-volume 0.5]
#   For every Wet (source percent) the effect in RACK (FXRack0 / FXRack1) SLOT of the template is isolated with kParamWet=WET and the fixed parameters, captured on a sustained note
#   (OUTDIR/ref/wet<WET>.wav), its input (effect off) is replayed through the imported effect (OUTDIR/ours/wet<WET>.wav), and one line gives the RMS level (dBFS, mid) of the input, the
#   source, ours and ours minus source over the window. A capture that exists is reused (delete OUTDIR/ref to capture again). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
out="$1"; tpl="$2"; rack="$3"; slot="$4"; wets="$5"; fixed="${6:-}"
[ $# -ge 6 ] && shift 6 || shift 5
window="1.0:2.5"; notes="60:100:0.2:3.5"; vol="0.5"
while [ $# -gt 0 ]; do
    case "$1" in
        --window) window="$2"; shift 2;;
        --notes) notes="$2"; shift 2;;
        --osc-volume) vol="$2"; shift 2;;
        *) echo "unknown argument $1" >&2; exit 1;;
    esac
done
probe="$root/scripts/serum-fx-probe.py"
mkdir -p "$out/ref" "$out/ours"
sets=()
for kv in $fixed; do sets+=(--set "$kv"); done
IFS=',' read -r -a list <<< "$wets"
for w in "${list[@]}"; do
    base="$out/wet$w"
    python3 "$probe" make-clean --template "$tpl" --rack "$rack" --only-slot "$slot" --sustain --osc-volume "$vol" ${sets[@]+"${sets[@]}"} --set "kParamWet=$w" --out "$base.SerumPreset" > /dev/null
    python3 "$probe" make-clean --template "$tpl" --rack "$rack" --only-slot "$slot" --sustain --osc-volume "$vol" ${sets[@]+"${sets[@]}"} --set "kParamWet=$w" --set kParamEnable=0 --out "$base-in.SerumPreset" > /dev/null
    [ -f "$out/ref/wet$w.wav" ] || python3 "$probe" capture --out "$out/ref" --notes "$notes" --duration 4.5 --force "$base.SerumPreset" > /dev/null
    [ -f "$out/ref/wet$w-in.wav" ] || python3 "$probe" capture --out "$out/ref" --notes "$notes" --duration 4.5 --force "$base-in.SerumPreset" > /dev/null
    imp="$out/imp-wet$w"
    rm -rf "$imp"; mkdir -p "$imp"
    "$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$base.SerumPreset" --out "$imp" --content-dir "$imp/content" --serum-root "$SERUM_ROOT" > /dev/null
    sb="$(ls "$imp"/*.sbpreset | head -1)"
    rm -f "$out/ours/wet$w.wav"
    "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$((slot + 1))" "$out/ref/wet$w-in.wav" "$out/ours/wet$w.wav" --bpm 120 --content-dir "$imp/content" > /dev/null
    rm -rf "$imp/content"
    python3 "$root/scripts/serum-wav-levels.py" "$out/ref/wet$w-in.wav" "$out/ref/wet$w.wav" "$out/ours/wet$w.wav" --window "$window" --channels M | awk -v w="$w" '{ v[NR] = $NF } END { printf "Wet %-5s input %7.2f source %7.2f ours %7.2f ours-source %+6.2f dB\n", w, v[1], v[2], v[3], v[3] - v[2] }'
done
