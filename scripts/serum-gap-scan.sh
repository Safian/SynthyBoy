#!/usr/bin/env bash
# SynthyBoy - re-render one gap probe (scripts/serum-fx-unit-probe.sh) once per environment setting and print the mean click difference against the source capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-gap-scan.sh DIR NAME NOTES DURATION "VAR=a VAR2=b" ["VAR=c" ...]
#   DIR/ref/NAME.wav is the source capture and DIR/NAME.SerumPreset the probe preset of scripts/serum-fx-unit-probe.sh. For every quoted setting (environment variables read by temporary hooks
#   in the code under test) ours is rendered again (tier high) and scripts/serum-gap-compare.py prints the mean of the click differences (dB, lower is better) over the clicks and the
#   per pair differences of the second clicks on one line. Needs the built renderer and importer of build-dev and SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; name="$2"; notes="$3"; dur="$4"; shift 4
for setting in "$@"; do
    env $setting python3 "$root/scripts/serum-fx-probe.py" rescore "$dir" --only "$name" --notes "$notes" --duration "$dur" > /dev/null
    line="$(python3 "$root/scripts/serum-gap-compare.py" "$dir/ref/$name.wav" "$dir/rep-high/$name.wav" --notes "$notes" --pairs --win 0.4 | awk '{d=$6; if ($6+0 == 0) d=$6; s+=$6; n++; second=second sprintf(" %s", $8)} END {printf "mean first %.2f dB, second:%s", s/n, second}')"
    echo "$setting | $line"
done
