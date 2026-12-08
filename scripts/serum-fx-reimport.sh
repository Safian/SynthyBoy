#!/usr/bin/env bash
# SynthyBoy - re-import the factory cases of the holdout manifest with the current importer into SERUM_FX_WORK_DIR/baseline-imports/<case>.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-reimport.sh [CASE ...]   (default: pad keys bass bell chord pluck lead brass)
#   Replaces the .sbpreset and the report of each case (the stage replays of serum-fx-probe.py score-rack read them). Needs SERUM_ROOT and SERUM_FX_WORK_DIR. Quiet; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ]; then sed -n '2,6p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
cases=("$@"); [ ${#cases[@]} -gt 0 ] || cases=(pad keys bass bell chord pluck lead brass)
for c in "${cases[@]}"; do
    rel="$(jq -r --arg c "$c" '.cases[] | select(.id==$c) | .preset' "$root/tools/preset-render/serum-factory-holdout.json")"
    out="${SERUM_FX_WORK_DIR:?}/baseline-imports/$c"
    rm -f "$out"/*.sbpreset "$out"/*.report.json
    "$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "${SERUM_ROOT:?}/Presets/Factory/$rel" --out "$out" --content-dir "$out/content" --report --serum-root "$SERUM_ROOT" > /dev/null
done
echo "re-imported ${#cases[@]} cases"
