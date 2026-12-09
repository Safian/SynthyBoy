#!/usr/bin/env bash
# SynthyBoy - identical-input stage replay with the routes onto the stage's parameters replayed by the engine.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-routes.sh RUN_ROOT STAGES_DIR CASE TAKE PREV STAGE SLOT [--work DIR] [--nodirect [--osc 0,1,2]] [--no-routes] [--tier high] [--set ARG ...]
#   RUN_ROOT is a cohort run directory (calibration directory) holding <tier>/take-TAKE/CASE/native.tsv: the note script and the length of that take. STAGES_DIR holds the cumulative stage
#   presets and ref/ captures of that take (scripts/serum-stage-takes.py: OUT/CASE/take-N). The capture of PREV is replayed through replay slot SLOT of the imported STAGE preset with
#   synthyboy_fx_replay --routes: the preset's mod slots, macros, LFOs, envelopes and velocity that move a parameter of the slot are evaluated by the engine on the note script and applied per
#   control period (a parameter given with --set module.key=value is not routed). --no-routes replays the static values only (the comparison line). --nodirect subtracts the oscillators that
#   bypass the racks (scripts/serum-stage-nodirect.sh). The work files go to --work DIR (a clone of STAGES_DIR, default STAGES_DIR-routes) so that the captured directory is not written.
#   Prints the iso line (ours - source: spectrum, envelope, level, side-mid dB). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,12p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
run="$1"; dir="$2"; case_id="$3"; take="$4"; prev="$5"; stage="$6"; slot="$7"; shift 7
work=""; nodirect=0; oscs="0,1,2"; routes=1; tier=high; extra=()
while [ $# -gt 0 ]; do
    case "$1" in
        --work) work="$2"; shift 2 ;;
        --nodirect) nodirect=1; shift ;;
        --osc) oscs="$2"; shift 2 ;;
        --no-routes) routes=0; shift ;;
        --tier) tier="$2"; shift 2 ;;
        --set) extra+=(--set "$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
tsv="$run/$tier/take-$take/$case_id/native.tsv"
notes="$(cut -f3 "$tsv")"
dur="$(cut -f4 "$tsv")"
[ -n "$work" ] || work="${dir%/}-routes"
if [ ! -d "$work" ]; then
    mkdir -p "$work"
    cp -Rc "$dir"/. "$work"/
    rm -rf "$work/iso"
fi
if [ "$routes" = 1 ]; then extra+=(--set --routes --set "$notes" --set "$dur"); fi
if [ "$nodirect" = 1 ]; then
    bash "$root/scripts/serum-stage-nodirect.sh" "$work" "$work/nd" "$prev" "$stage" "$slot" "$notes" "$dur" --osc "$oscs" ${extra[@]+"${extra[@]}"}
else
    bash "$root/scripts/serum-stage-iso.sh" "$work" "$prev" "$stage" "$slot" ${extra[@]+"${extra[@]}"}
fi
