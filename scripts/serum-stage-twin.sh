#!/usr/bin/env bash
# SynthyBoy - run the same imported stage over the source capture and over our own render of the stage before, and score the two outputs against each other.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-twin.sh STAGES_DIR PREV_NAME STAGE_NAME SLOT [--set module.key=value ...] [--routes NOTES DURATION]
#   STAGES_DIR is one take of scripts/serum-stage-takes.py (OUT/CASE/take-N: ref/, rep-high/). Our imported STAGE is replayed through replay slot SLOT with ref/PREV_NAME.wav (the source's stage
#   before) and with rep-high/PREV_NAME.wav (ours). Prints three lines (spectrum, envelope, level, side-mid, ours - source, dB): "in" the two inputs against each other, "twin" the two replay outputs
#   against each other (the part of the error that the stage carries over from its input), "full" the replay of our input against the source capture of the stage. Work files go to STAGES_DIR/twin/;
#   the import content copy is not kept. Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; prev="$2"; stage="$3"; slot="$4"; shift 4
sets=(); routes=()
while [ $# -gt 0 ]; do
    case "$1" in
        --set) sets+=("$2"); shift 2 ;;
        --routes) routes=(--routes "$2" "$3"); shift 3 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
tw="$dir/twin"; mkdir -p "$tw"
imp="$tw/imp"; rm -rf -- "${imp:?}"; mkdir -p "$imp"
"$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$dir/$stage.SerumPreset" --out "$imp" --content-dir "$imp/content" --serum-root "${SERUM_ROOT:?}" > /dev/null
sb="$(ls "$imp"/*.sbpreset | head -1)"
rp="${SERUM_FX_REPLAY:-$root/build-dev/tools/preset-render/synthyboy_fx_replay}"
for k in src our; do
    out="$tw/$k.wav"; [ ! -e "$out" ] || rm -f -- "$out"
    inp="$dir/ref/$prev.wav"; [ "$k" = our ] && inp="$dir/rep-high/$prev.wav"
    "$rp" "$sb" "$slot" "$inp" "$out" --bpm 120 --content-dir "$imp/content" ${routes[@]+"${routes[@]}"} ${sets[@]+"${sets[@]}"} > /dev/null
done
rm -rf -- "${imp:?}/content"
cmpl() { python3 "$root/scripts/serum-fx-probe.py" compare "$1" "$2" | grep -E "spectrum_db|envelope_db|level_delta|side_mid_delta" | tr -d ' \n"'; echo; }
echo "in   $(cmpl "$dir/ref/$prev.wav" "$dir/rep-high/$prev.wav")"
echo "twin $(cmpl "$tw/src.wav" "$tw/our.wav")"
echo "full $(cmpl "$dir/ref/$stage.wav" "$tw/our.wav")"
