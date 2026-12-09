#!/usr/bin/env bash
# SynthyBoy - write the routed parameter scripts of one stage (the values the engine gives the routes onto the stage's parameters over the note script of a take).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-route-dump.sh RUN_ROOT WORK_DIR CASE TAKE STAGE SLOT OUT_PREFIX [--tier high] [--in-name NAME]
#   WORK_DIR is the work directory of scripts/serum-stage-routes.sh (iso/out/imp-STAGE holds the imported stage, iso/ref/STAGE-in.wav its input; with --nodirect the same below nd/).
#   Writes OUT_PREFIX.<module.key>.txt ("seconds plain-value" lines, one per control period) for every parameter of the slot that a route moves, and prints the first, minimum and
#   maximum value of each. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
run="$1"; work="$2"; cid="$3"; take="$4"; stage="$5"; slot="$6"; prefix="$7"; shift 7
tier=high
while [ $# -gt 0 ]; do
    case "$1" in
        --tier) tier="$2"; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
tsv="$run/$tier/take-$take/$cid/native.tsv"
notes="$(cut -f3 "$tsv")"
dur="$(cut -f4 "$tsv")"
iso="$work/iso"
[ -d "$work/nd/iso" ] && iso="$work/nd/iso"
imp="$(ls -d "$iso"/out/imp-"$stage" | head -1)"
tmp="$(mktemp -d)"
"$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$(ls "$imp"/*.sbpreset | head -1)" "$slot" "$iso/ref/$stage-in.wav" "$tmp/out.wav" --routes "$notes" "$dur" --routes-dump "$prefix" --content-dir "$imp/content" 2>&1
rm -rf "$tmp"
for f in "$prefix".*.txt; do
    printf '%s first %s min %s max %s\n' "$f" "$(head -1 "$f" | cut -d' ' -f2)" "$(cut -d' ' -f2 "$f" | sort -g | head -1)" "$(cut -d' ' -f2 "$f" | sort -g | tail -1)"
done
