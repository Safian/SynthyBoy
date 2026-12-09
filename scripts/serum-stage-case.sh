#!/usr/bin/env bash
# SynthyBoy - stage table of one survey case: cumulative source captures of its rack, then every stage replayed on the capture before it, static and with the routes replayed.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-case.sh CASE_ID PRESET_REL OUTROOT RUN_ROOT [--rack FXRack0]  (default: every rack)
#   CASE_ID is the id in tools/preset-render/serum-factory-survey.json, PRESET_REL the preset below $SERUM_ROOT/Presets/Factory, OUTROOT the evidence directory (OUTROOT/CASE_ID holds the stage presets and
#   captures of take 1 under OUTROOT/stages/CASE_ID/take-1), RUN_ROOT the saved run of the cohort (its high/take-1/CASE_ID/native.tsv gives the note script). The note script and duration are those of the
#   manifest. Existing captures are reused. Prints one line per stage and mode (scripts/serum-stage-routes-table.sh: ours - source spectrum, envelope, level, side-mid) and the routes of each stage.
#   Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
id="$1"; rel="$2"; out="$3"; run="$4"; shift 4
rack=""
while [ $# -gt 0 ]; do
    case "$1" in
        --rack) rack="$2"; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
manifest="$root/tools/preset-render/serum-factory-survey.json"
notes="$(grep -A8 "\"id\": \"$id\"" "$manifest" | grep '"notes"' | head -1 | sed -E 's/.*"notes": "([^"]*)".*/\1/')"
dur="$(grep -A8 "\"id\": \"$id\"" "$manifest" | grep '"duration"' | head -1 | sed -E 's/[^0-9.]//g')"
dir="$out/$id"
mkdir -p "$dir" "$out/stages/$id"
if [ ! -f "$dir/prefx.SerumPreset" ]; then
    bash "$root/scripts/serum-stage-capture.sh" "$SERUM_ROOT/Presets/Factory/$rel" "$dir" "$notes" "$dur" ${rack:+--rack "$rack"} > /dev/null
fi
ln -sfn "../../$id" "$out/stages/$id/take-1"
table="$dir/table.txt"; : > "$table"
prev=prefx; k=0
for f in $(ls "$dir"/up-to-*.SerumPreset | sed -E 's/.*up-to-(R([0-9])-)?([0-9]+)-.*/\2 \3 &/' | sort -k1,1n -k2,2n | cut -d' ' -f3); do
    name="$(basename "$f" .SerumPreset)"
    echo "$id $prev $name $((k + 1))" >> "$table"
    prev="$name"; k=$((k + 1))
done
bash "$root/scripts/serum-stage-routes-table.sh" "$run" "$out/stages" "$out/work" "$table" 2>&1 | grep -v "^routes:"
rm -rf "$dir/iso" "$dir/imp" 2>/dev/null || true
