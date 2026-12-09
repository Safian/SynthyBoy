#!/usr/bin/env bash
# SynthyBoy - identical-input comparison of every stage of a cumulative stages directory (prefx, up-to-0-*, up-to-1-*, ... or up-to-R0-0-*, up-to-R1-0-*): each capture replayed through the next stage.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-chain.sh STAGES_DIR [--slots S1,S2,...] [--from K] [--to K] [--set-at K:module.key=value ...]
#   STAGES_DIR holds prefx.SerumPreset and the up-to-* presets with their ref/ captures (scripts/serum-fx-probe.py stages + capture). Stage K (counted from 0 in the order rack, index) is replayed through
#   the replay slot S(K+1) of --slots (default 1,2,3, ...; the first Convolution of the rack is slot 0, which takes the following units one place down) with the capture of stage K - 1 as input.
#   --set-at K:key=value passes a replay override (for example --set-at 3:--script --set-at 3:fxfilter.cutoff=FILE) to stage K only. One line per stage: spectrum, envelope, level and side-mid difference
#   (ours - source, dB). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 1 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; shift
from=0; to=99; sets=(); slots=""
while [ $# -gt 0 ]; do
    case "$1" in
        --from) from="$2"; shift 2 ;;
        --to) to="$2"; shift 2 ;;
        --slots) slots="$2"; shift 2 ;;
        --set-at) sets+=("$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
IFS=',' read -r -a slotList <<< "$slots"
prev="prefx"; k=0
for f in $(ls "$dir"/up-to-*.SerumPreset | sed -E 's/.*up-to-(R([0-9])-)?([0-9]+)-.*/\2 \3 &/' | sort -k1,1n -k2,2n | cut -d' ' -f3); do
    name="$(basename "$f" .SerumPreset)"
    if [ "$k" -ge "$from" ] && [ "$k" -le "$to" ]; then
        slot="$((k + 1))"
        [ -z "$slots" ] || slot="${slotList[$k]}"
        extra=()
        for s in ${sets[@]+"${sets[@]}"}; do [ "${s%%:*}" = "$k" ] && extra+=(--set "${s#*:}"); done
        printf '%-28s ' "$name"
        bash "$root/scripts/serum-stage-iso.sh" "$dir" "$prev" "$name" "$slot" ${extra[@]+"${extra[@]}"} 2>&1 | sed -E 's/ [^ ]*-in L .*//; s/spectrum_db:/spec /; s/,envelope_db:/ env /; s/,level_delta_db:/ lvl /; s/,side_mid_delta_db:/ s\/m /; s/^[^ ]* //' | cut -c1-120
    fi
    prev="$name"; k=$((k + 1))
done
