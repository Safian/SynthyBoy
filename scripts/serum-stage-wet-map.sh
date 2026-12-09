#!/usr/bin/env bash
# SynthyBoy - the effective Wet the source applied per window in a stage capture, read against our own static replays of the stage at known Wet.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-wet-map.sh STAGES_DIR PREV_NAME STAGE_NAME SLOT KEY WETS WINDOWS [--band LO:HI]
#   STAGES_DIR is one take of scripts/serum-stage-takes.py. Our imported STAGE is replayed with the capture of PREV_NAME as input at each static value of KEY (a replay key such as chorus.mix, the
#   comma list WETS in the unit of that key), and scripts/serum-note-wet.py reads, per window of WINDOWS (A:B,C:D,... seconds), the Wet at which our static level equals the level of the source
#   capture of STAGE. Work files go to STAGES_DIR/wetmap/; the import content copy is not kept. Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; prev="$2"; stage="$3"; slot="$4"; key="$5"; wets="$6"; windows="$7"; shift 7
band=()
[ "${1:-}" = "--band" ] && band=(--band "$2")
wm="$dir/wetmap"; mkdir -p "$wm"
imp="$wm/imp"; rm -rf -- "${imp:?}"; mkdir -p "$imp"
"$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$dir/$stage.SerumPreset" --out "$imp" --content-dir "$imp/content" --serum-root "${SERUM_ROOT:?}" > /dev/null
sb="$(ls "$imp"/*.sbpreset | head -1)"
rp="${SERUM_FX_REPLAY:-$root/build-dev/tools/preset-render/synthyboy_fx_replay}"
map=""
IFS=, read -r -a wl <<< "$wets"
for w in "${wl[@]}"; do
    out="$wm/w$w.wav"; [ ! -e "$out" ] || rm -f -- "$out"
    "$rp" "$sb" "$slot" "$dir/ref/$prev.wav" "$out" --bpm 120 --content-dir "$imp/content" "$key=$w" > /dev/null
    map="$map${map:+,}$w=$out"
done
rm -rf -- "${imp:?}/content"
python3 "$root/scripts/serum-note-wet.py" "$dir/ref/$stage.wav" --windows "$windows" --map "$map" ${band[@]+"${band[@]}"}
