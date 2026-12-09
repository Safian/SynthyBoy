#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-sh-first.sh CASE OUT_DIR --period SEC --to SEC --notes NOTES --duration SEC NAME=OPS...   (OPS as scripts/serum-variants.py)
#   Renders every variant of the manifest case through scripts/serum-variants.py and prints the first --rows (default 6) held pitch values per variant (reference
#   and native, octaves above the base pitch of scripts/serum-sh-steps.py) so the first value a sample and hold LFO holds can be compared between variants. Exit 0 / 1.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,6p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root" || exit 1
case_id="$1"; out="$2"; shift 2
period=1.0; to=7.8; notes="48:100:0.1:7.8"; duration=8; rows=6; variants=()
while [ $# -gt 0 ]; do
    case "$1" in
        --period) period="$2"; shift 2 ;;
        --to) to="$2"; shift 2 ;;
        --notes) notes="$2"; shift 2 ;;
        --duration) duration="$2"; shift 2 ;;
        --rows) rows="$2"; shift 2 ;;
        *) variants+=("$1"); shift ;;
    esac
done
python3 scripts/serum-variants.py "$case_id" "$out" --notes "$notes" --duration "$duration" "${variants[@]}" > /dev/null || exit 1
for v in "${variants[@]}"; do
    n="${v%%=*}"
    echo "$n"
    python3 scripts/serum-sh-steps.py "$out/run/$n" --period "$period" --origin 0.1 --from 0.1 --to "$to" --fit-edge --span-st 12 2>/dev/null | sed -n "2,$((rows + 1))p" | awk '{print "   " $2, $4, $6}'
done
