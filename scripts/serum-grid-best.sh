#!/usr/bin/env bash
# SynthyBoy - which static value of a parameter a routed source capture equals: best match of each capture against a geometric grid of static captures.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-grid-best.sh GRIDSPEC GRIDDIR CAPTURE.wav [CAPTURE.wav ...]
#   GRIDSPEC is the spec file given to scripts/serum-fx-sweep.sh (probe names g0 g1 ... with --set PARAM=VALUE), GRIDDIR its output directory (GRIDDIR/ref/gN.wav).
#   One line per capture: name, the value of the best grid probe (the last --set value of its spec line), the rms and the mean band difference (scripts/serum-band-match.py), dB. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,7p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
spec="$1"; grid="$2"; shift 2
for cap in "$@"; do
    line="$(python3 "$root/scripts/serum-band-match.py" "$cap" "$grid"/ref/g*.wav | grep -E '^g[0-9]+\.wav' | sort -k3 -n | head -1)"
    probe="$(echo "$line" | awk '{print $1}')"; probe="${probe%.wav}"
    value="$(grep -E "^$probe " "$spec" | sed -E 's/.*--set [A-Za-z]+=([^ ]+)$/\1/')"
    echo "$(basename "$cap" .wav) value $value $(echo "$line" | awk '{print "rms", $3, "mean", $5}')"
done
