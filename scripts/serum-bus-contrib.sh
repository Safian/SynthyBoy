#!/usr/bin/env bash
# SynthyBoy - what the FX buses add at one stage: the capture with the bus outputs on minus the capture with them off, source against ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-bus-contrib.sh BUS_ON_ROOT BUS_OFF_ROOT OUT_DIR CASE STAGE [TAKES]
#   BUS_ON_ROOT and BUS_OFF_ROOT are OUT_DIRs of scripts/serum-stage-takes.py (with and without --bus-on); each holds CASE/take-N/{ref,rep-high}/STAGE.wav. For each take (default 1,2,3) the difference
#   bus-on minus bus-off is written for the source and for ours into OUT_DIR, and one line is printed: spectrum, envelope, level, side-mid (ours - source, dB) of the two differences, then the
#   level of the source difference against the source bus-off capture (dB, 0.3 .. 6 s). Needs numpy / scipy. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
on="$1"; off="$2"; out="$3"; case_id="$4"; stage="$5"; takes="${6:-1,2,3}"
mkdir -p "$out"
IFS=, read -r -a tl <<< "$takes"
for t in "${tl[@]}"; do
    for k in ref rep-high; do
        python3 "$root/scripts/serum-fx-probe.py" wav-sub "$on/$case_id/take-$t/$k/$stage.wav" "$off/$case_id/take-$t/$k/$stage.wav" "$out/$case_id-t$t-$k.wav" > /dev/null
    done
    cmp="$(python3 "$root/scripts/serum-fx-probe.py" compare "$out/$case_id-t$t-ref.wav" "$out/$case_id-t$t-rep-high.wav" | grep -E "spectrum_db|envelope_db|level_delta|side_mid_delta" | tr -d ' \n"')"
    rel="$(python3 "$root/scripts/serum-fx-probe.py" stereo-stats "$out/$case_id-t$t-ref.wav" "$off/$case_id/take-$t/ref/$stage.wav" --start 0.3 --end 6 | tail -2 | awk '{printf "%s ", $3}')"
    echo "take $t $cmp  level(diff, bus-off source) $rel"
done
