#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-graft-bisect.sh BASE.SerumPreset SRC.SerumPreset OUT_DIR --notes NOTES --duration SEC [--period SEC --to SEC --rows N --span-st ST] NAME=MOD,MOD,... ...
#   For every group NAME=MOD,... : copies the modules MOD of SRC over BASE (scripts/serum-graft.py --copy MOD=MOD; a MOD ending in `*` copies every top-level module
#   of SRC that starts with the prefix), renders reference and native (scripts/serum-run-manifest.sh, high tier) and prints the first --rows held pitch values of the
#   sample and hold steps (scripts/serum-sh-steps.py, reference then native). `base=` (an empty group) renders BASE itself. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER.
#   Use it to find which module of a preset changes the first value a sample and hold LFO holds. OUT_DIR must be new or empty. Exit 0 / 1.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root" || exit 1
base="$1"; src="$2"; out="$3"; shift 3
period=1.0; to=7.8; notes="48:100:0.1:7.8"; duration=8; rows=4; span=12; groups=()
while [ $# -gt 0 ]; do
    case "$1" in
        --period) period="$2"; shift 2 ;;
        --to) to="$2"; shift 2 ;;
        --notes) notes="$2"; shift 2 ;;
        --duration) duration="$2"; shift 2 ;;
        --rows) rows="$2"; shift 2 ;;
        --span-st) span="$2"; shift 2 ;;
        *) groups+=("$1"); shift ;;
    esac
done
if [ -d "$out" ] && [ -n "$(ls -A "$out")" ]; then echo "$out is not empty" >&2; exit 1; fi
mkdir -p "$out/presets"
mods=$(python3 scripts/serum-dump.py "$src" | tr -d '[]," ')
cases=""
for g in "${groups[@]}"; do
    name="${g%%=*}"; list="${g#*=}"; args=(); items=()
    IFS=',' read -ra items <<< "$list"
    for m in ${items[@]+"${items[@]}"}; do
        [ -n "$m" ] || continue
        if [ "${m%\*}" != "$m" ]; then
            for x in $(echo "$mods" | grep "^${m%\*}"); do args+=(--copy "$x=$x"); done
        else
            args+=(--copy "$m=$m")
        fi
    done
    python3 scripts/serum-graft.py "$base" "$out/presets/$name.SerumPreset" --from "$src" ${args[@]+"${args[@]}"} > /dev/null || exit 1
    cases="$cases{\"id\":\"$name\",\"preset\":\"presets/$name.SerumPreset\",\"notes\":\"$notes\",\"duration\":$duration,\"phase\":\"stochastic\",\"cohort\":\"calibration\"},"
done
printf '{"default_thresholds":{},"cases":[%s]}\n' "${cases%,}" > "$out/manifest.json"
bash scripts/serum-run-manifest.sh "$out/manifest.json" "$out" --tier high > /dev/null || exit 1
for g in "${groups[@]}"; do
    name="${g%%=*}"
    echo "$name"
    python3 scripts/serum-sh-steps.py "$out/run-high/$name" --period "$period" --origin 0.1 --from 0.1 --to "$to" --fit-edge --span-st "$span" 2>/dev/null | sed -n "2,$((rows + 1))p" | awk '{print "   " $2, $4, $6}'
done
