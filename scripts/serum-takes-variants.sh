#!/usr/bin/env bash
# SynthyBoy - score isolated variants of one case on the three takes of the cohort.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-takes-variants.sh CASE OUT_DIR [--takes 1,2,3] NAME=OPS ...
#   Runs scripts/serum-variants.py once per take with the lead-in note script of that take (`lead_ins` of
#   tools/preset-render/serum-factory-holdout.json); output lines are prefixed `tN`. Captures are cached in OUT_DIR/cache.
#   Needs SERUM_ROOT, SERUM_REFERENCE_RUNNER and jq. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n "5,9p" "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
case_id="$1"; out="$2"; shift 2
takes="1,2,3"
if [ "${1:-}" = "--takes" ]; then takes="$2"; shift 2; fi
for t in ${takes//,/ }; do
    leadin=$(jq -r ".lead_ins.notes[$((t - 1))]" "$root/tools/preset-render/serum-factory-holdout.json")
    args=()
    [ -n "$leadin" ] && args+=(--lead-in "$leadin")
    python3 "$root/scripts/serum-variants.py" "$case_id" "$out/t$t" --cache "$out/cache" ${args[@]+"${args[@]}"} "$@" | sed "s/^/t$t /"
done
