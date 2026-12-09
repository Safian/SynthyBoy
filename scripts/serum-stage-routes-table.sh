#!/usr/bin/env bash
# SynthyBoy - identical-input stage replays of a list of stages, each without and with the routes replayed (scripts/serum-stage-routes.sh).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-routes-table.sh RUN_ROOT STAGES_ROOT WORK_ROOT TABLE [--take N] [--tier high]
#   TABLE has one stage per line: CASE PREV_NAME STAGE_NAME SLOT [nodirect] (blank lines and # lines are skipped). STAGES_ROOT/CASE/take-N holds the stage captures of the take
#   (scripts/serum-stage-takes.py); WORK_ROOT/CASE/take-N is the work clone (an existing direct capture under nd/direct is reused). One line per stage and mode:
#   "CASE STAGE static|routed spectrum envelope level side-mid" (ours - source, dB). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
run="$1"; stages="$2"; work="$3"; table="$4"; shift 4
take=1; tier=high
while [ $# -gt 0 ]; do
    case "$1" in
        --take) take="$2"; shift 2 ;;
        --tier) tier="$2"; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
while read -r cid prev stage slot flag; do
    case "$cid" in ''|'#'*) continue ;; esac
    nd=()
    [ "${flag:-}" = "nodirect" ] && nd=(--nodirect)
    for mode in static routed; do
        extra=()
        [ "$mode" = static ] && extra=(--no-routes)
        line="$(bash "$root/scripts/serum-stage-routes.sh" "$run" "$stages/$cid/take-$take" "$cid" "$take" "$prev" "$stage" "$slot" --tier "$tier" --work "$work/$cid/take-$take" ${nd[@]+"${nd[@]}"} ${extra[@]+"${extra[@]}"} | grep -E '^up-to|^prefx' | tail -1)"
        vals="$(printf '%s' "$line" | tr ',' '\n' | grep -E '^(.* )?(spectrum_db|envelope_db|level_delta_db|side_mid_delta_db):' | sed -E 's/^.*://' | xargs printf '%.2f ')"
        echo "$cid $stage $mode $vals"
    done
done < "$table"
