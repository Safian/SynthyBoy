#!/usr/bin/env bash
# SynthyBoy - stage spread constants K of the imported phaser for every pole count of a capture directory (scripts/serum-phaser-poles.sh captures nNdD.csv).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-phaser-kfit-all.sh DIR N_FIRST N_LAST [D2 ...]
#   DIR holds nNdD.csv (pole count N, Depth 2 D) for D = 0.25 0.5 0.75 1 (or the given list; the first fit start is the capture of Depth 2 0.5, which must be in the list). For every N it fits
#   2 N first order all-pass sections to the Depth 2 0.5 capture (scripts/serum-allpass-fit.py) and then the joint spread constants (scripts/serum-phaser-kfit.py). Prints per N: the line
#   `N <n> K ...` and the worst rms phase error over the captures in degrees; writes DIR/kN.json. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,8p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; first="$2"; last="$3"; shift 3
ds=("$@"); [ ${#ds[@]} -gt 0 ] || ds=(0.25 0.5 0.75 1)
for n in $(seq "$first" "$last"); do
    python3 "$root/scripts/serum-allpass-fit.py" "$dir/n${n}d0.5.csv" --n $((2 * n)) --fmin 20 --fmax 18000 --start-lo 150 --start-hi 6000 --json "$dir/n${n}d0.5.json" > /dev/null
    caps=(); for d in "${ds[@]}"; do caps+=("$d:$dir/n${n}d$d.csv"); done
    out="$(python3 "$root/scripts/serum-phaser-kfit.py" "${caps[@]}" --init "$dir/n${n}d0.5.json" --init-d2 0.5 --json "$dir/k$n.json")"
    echo "N $n $(echo "$out" | sed -n 1p) | worst rms $(echo "$out" | awk '/rms/ {if ($4 > m) m = $4} END {print m}') deg"
done
