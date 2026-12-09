#!/usr/bin/env bash
# SynthyBoy - the start draws of every unison lane of one oscillator in the three takes of the cohort (no lead-in, one lead-in note, two lead-in notes).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-takes-draws.sh OUT_DIR PRESET OSC UNISON [serum-lane-draws.py options]
#   Runs scripts/serum-lane-draws.py three times (take 1, 2, 3 with the lead-in notes of tools/preset-render/serum-factory-holdout.json) and prints, per take and
#   note, the lane draws as Q0.16 turns (`tN key cells`). Captures stay in OUT_DIR/tN, the cells of take N are also written to OUT_DIR/tN.json.
#   Needs SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n "5,8p" "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
out="$1"; preset="$2"; osc="$3"; unison="$4"; shift 4
leadins=("" "48:48:0.05:0.1" "48:48:0.05:0.15,55:64:0.12:0.15")
for t in 0 1 2; do
    args=()
    [ -n "${leadins[$t]}" ] && args+=(--lead-in "${leadins[$t]}")
    python3 "$root/scripts/serum-lane-draws.py" "$out/t$((t + 1))" --base "$preset" --osc "$osc" --unison "$unison" --json "$out/t$((t + 1)).json" ${args[@]+"${args[@]}"} "$@" | sed "s/^/t$((t + 1)) /"
done
