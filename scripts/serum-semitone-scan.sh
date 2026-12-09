#!/usr/bin/env bash
# SynthyBoy - scan a corner parameter of the imported unit in semitone offsets around a per probe base frequency and print the score of every offset (ours - source, dB).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-semitone-scan.sh PROBE_DIR OUT_DIR SLOT module.key SEMITONES NAME=BASE_HZ...
#   For every NAME=BASE_HZ and every offset d of the comma list SEMITONES, the probe NAME (PROBE_DIR/NAME.SerumPreset, ref/NAME.wav, ref/NAME-in.wav) is replayed through the imported slot SLOT with
#   module.key = BASE_HZ x 2^(d / 12) (scripts/serum-iso-replay.sh) and the line "NAME d level spectrum envelope" is printed; the best offset of each NAME is printed last as "best NAME d". Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; out="$2"; slot="$3"; key="$4"; semis="$5"; shift 5
IFS=',' read -r -a ds <<< "$semis"
for pair in "$@"; do
    n="${pair%%=*}"; base="${pair#*=}"; best=""; bestv=999
    for d in "${ds[@]}"; do
        hz="$(awk -v b="$base" -v d="$d" 'BEGIN { printf "%.3f", b * 2 ^ (d / 12) }')"
        line="$(bash "$root/scripts/serum-iso-replay.sh" "$dir" "$out" "$n" --slot "$slot" --set "$key=$hz" 2>&1 | grep -E "^$n +spectrum_db" | head -1)"
        sp="$(echo "$line" | sed 's/.*spectrum_db:\([0-9.]*\).*/\1/')"; en="$(echo "$line" | sed 's/.*envelope_db:\([0-9.]*\).*/\1/')"; lv="$(echo "$line" | sed 's/.*level_delta_db:\(-*[0-9.]*\).*/\1/')"
        echo "$n $d level $lv spectrum $sp envelope $en"
        if awk -v a="$sp" -v b="$bestv" 'BEGIN { exit !(a < b) }'; then best="$d"; bestv="$sp"; fi
    done
    echo "best $n $best"
done
