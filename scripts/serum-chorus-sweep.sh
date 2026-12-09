#!/usr/bin/env bash
# SynthyBoy - tap positions of the source chorus against ours on a regular click train, one line per capture.
# Copyright (C) 2026 Safian Szabolcs
# Usage: scripts/serum-chorus-sweep.sh PROBE_DIR NAME... [--slot 1] [--first 0.05] [--period 0.05] [--series]
# SPDX-License-Identifier: AGPL-3.0-or-later
#   PROBE_DIR holds NAME.SerumPreset (the chorus probe) and ref/NAME.wav (its capture of the click train), ref/in.wav (the clicks with the chorus off). Every NAME is imported, the dry capture is
#   replayed through the slot into PROBE_DIR/out/NAME.wav (scripts/serum-iso-replay.sh) and scripts/serum-chorus-track.py prints the centre, half range and slopes of the two taps of the source
#   and the mean / rms of ours - source per tap (--series: every click). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,10p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; shift
names=(); slot=1; first=0.05; period=0.05; series=()
while [ $# -gt 0 ]; do
    case "$1" in
        --slot) slot="$2"; shift 2 ;;
        --first) first="$2"; shift 2 ;;
        --period) period="$2"; shift 2 ;;
        --series) series=(--series); shift ;;
        *) names+=("$1"); shift ;;
    esac
done
for n in "${names[@]}"; do
    cp -c "$dir/ref/in.wav" "$dir/ref/$n-in.wav" 2>/dev/null || cp "$dir/ref/in.wav" "$dir/ref/$n-in.wav"
    bash "$root/scripts/serum-iso-replay.sh" "$dir" "$dir/out" "$n" --slot "$slot" > /dev/null
    echo "== $n"
    python3 "$root/scripts/serum-chorus-track.py" "$dir/ref/in.wav" "$dir/ref/$n.wav" --first "$first" --period "$period" --vs "$dir/out/$n.wav" ${series[@]+"${series[@]}"}
done
