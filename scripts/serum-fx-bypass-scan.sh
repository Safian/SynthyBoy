#!/usr/bin/env bash
# SynthyBoy - render an imported preset with each enabled FX unit bypassed in turn and score every render against a source capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-bypass-scan.sh SBPRESET USERDIR REF.wav [--tier low|medium|high] [--notes SPEC] [--duration SEC] [--out DIR] [--combo KEY,KEY ...]
#   --combo fxi02.on,fxi04.on additionally renders those units off together (repeatable).
#   SBPRESET is an imported preset (the content directory next to it, or USERDIR/content, is used), REF.wav the source capture of the whole rack for the same notes. Renders the preset
#   unchanged ("none") and once per enabled unit (fxiNN.on, and convolve.on) with that unit switched off, with the render tool at the given tier (FX budget unlimited, so the scan shows
#   the cost of leaving the unit out and nothing else), and prints spectrum / envelope / level / side-mid (dB) of every render against REF.wav. Needs build-dev/tools/preset-render/synthyboy_ref_render. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
sb="$1"; user="$2"; ref="$3"; shift 3
tier=high; notes="48:64:0.1:0.5,60:96:0.7:0.65,64:84:0.7:0.65,67:112:1.2:0.45,72:76:1.9:0.3"; dur=4; out="$(mktemp -d)"; combos=()
while [ $# -gt 0 ]; do
    case "$1" in
        --tier) tier="$2"; shift 2 ;;
        --notes) notes="$2"; shift 2 ;;
        --duration) dur="$2"; shift 2 ;;
        --out) out="$2"; shift 2 ;;
        --combo) combos+=("$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
mkdir -p "$out"
units=(none)
while IFS= read -r k; do units+=("$k"); done < <(jq -r '.state.params | to_entries[] | select(((.key|test("^fxi[0-9]+\\.on$")) or (.key=="convolve.on")) and .value==1) | .key' "$sb")
for c in ${combos[@]+"${combos[@]}"}; do units+=("$c"); done
for u in "${units[@]}"; do
    name="$(echo "$u" | tr ., __)"
    variant="$out/$name.sbpreset"
    if [ "$u" = none ]; then cp "$sb" "$variant"; else jq --arg k "$u" '($k | split(",")) as $ks | reduce $ks[] as $x (.; .state.params[$x]=0)' "$sb" > "$variant"; fi
    printf '%s\t%s\t%s\t%s\t%s\n' "$name" "$variant" "$notes" "$dur" "$out/$name.wav" > "$out/$name.tsv"
    "$root/build-dev/tools/preset-render/synthyboy_ref_render" --manifest "$out/$name.tsv" --user-dir "$user" --tier "$tier" --fx-budget 0 --sr 48000 --bpm 120 > /dev/null
    echo -n "bypass $u: "
    python3 "$root/scripts/serum-fx-probe.py" compare "$ref" "$out/$name.wav" | grep -E "spectrum_db|envelope_db|level_delta|side_mid_delta" | tr -d ' \n"'
    echo
done
