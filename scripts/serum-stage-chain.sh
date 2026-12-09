#!/usr/bin/env bash
# SynthyBoy - identical-input comparison of every stage of a cumulative stages directory (prefx, up-to-0-*, up-to-1-*, ...): each capture replayed through the next stage.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-chain.sh STAGES_DIR [--from N] [--to N] [--set-at N:module.key=value ...]
#   STAGES_DIR holds prefx.SerumPreset and up-to-<N>-<Unit>.SerumPreset with their ref/ captures (scripts/serum-fx-probe.py stages + capture); the stage <N> is replayed at slot N + 1 with the capture of stage N - 1 as input.
#   --set-at N:key=value passes a replay override to the stage N only. One line per stage: spectrum, envelope, level and side-mid difference (ours - source, dB). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 1 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; shift
from=0; to=99; sets=()
while [ $# -gt 0 ]; do
    case "$1" in
        --from) from="$2"; shift 2 ;;
        --to) to="$2"; shift 2 ;;
        --set-at) sets+=("$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
prev="prefx"
for f in $(ls "$dir"/up-to-*.SerumPreset | sed -E 's/.*up-to-([0-9]+)-.*/\1 &/' | sort -n | cut -d' ' -f2); do
    name="$(basename "$f" .SerumPreset)"
    n="$(echo "$name" | sed -E 's/up-to-([0-9]+)-.*/\1/')"
    if [ "$n" -ge "$from" ] && [ "$n" -le "$to" ]; then
        extra=()
        for s in ${sets[@]+"${sets[@]}"}; do [ "${s%%:*}" = "$n" ] && extra+=(--set "${s#*:}"); done
        printf '%-26s ' "$name"
        bash "$root/scripts/serum-stage-iso.sh" "$dir" "$prev" "$name" "$((n + 1))" ${extra[@]+"${extra[@]}"} | sed -E 's/ [^ ]*-in L .*//; s/spectrum_db:/spec /; s/,envelope_db:/ env /; s/,level_delta_db:/ lvl /; s/,side_mid_delta_db:/ s\/m /; s/^[^ ]* //' | cut -c1-120
    fi
    prev="$name"
done
