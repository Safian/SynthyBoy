#!/usr/bin/env bash
# SynthyBoy - build the import and render tools, run one cohort of the factory parity manifest and print its table.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-cohort-run.sh COHORT OUTDIR [--tier high|low|both] [--manifest FILE] [--no-build]
#   COHORT is calibration, holdout or survey (survey takes --manifest tools/preset-render/serum-factory-survey.json). Results go to OUTDIR/COHORT, the parity log to OUTDIR/COHORT.log,
#   the build log to OUTDIR/COHORT.build.log. Prints the table of scripts/serum-parity-table.py.
#   Needs SERUM_ROOT (the source preset folder; its Presets/Factory holds the manifest presets) and
#   SERUM_REFERENCE_RUNNER in the environment. Exit 0 when the run completed, 1 otherwise.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n "2,9p" "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root"
cohort="$1"; out="$2"; shift 2
tier=both; manifest=tools/preset-render/serum-factory-holdout.json; build=1
while [ $# -gt 0 ]; do
    case "$1" in
        --tier) tier="$2"; shift 2 ;;
        --manifest) manifest="$2"; shift 2 ;;
        --no-build) build=0; shift ;;
        *) echo "unknown argument: $1" >&2; exit 1 ;;
    esac
done
: "${SERUM_ROOT:?set SERUM_ROOT}" "${SERUM_REFERENCE_RUNNER:?set SERUM_REFERENCE_RUNNER}"
mkdir -p "$out"
slot="${BUILDSLOT:-$root/../.hw-local/tools/buildslot.sh}"
if [ "$build" = 1 ]; then
    bash "$slot" cmake --build --preset dev -j4 --target synthyboy_serum_import synthyboy_ref_render > "$out/$cohort.build.log" 2>&1 \
        || { echo "build failed, see $out/$cohort.build.log" >&2; exit 1; }
fi
bash "$slot" python3 scripts/serum-parity.py "$manifest" --preset-root "$SERUM_ROOT/Presets/Factory" --serum-root "$SERUM_ROOT" \
    --native build-dev/tools/preset-render/synthyboy_ref_render --importer build-dev/tools/serum-import/synthyboy_serum_import \
    --reference-runner "$SERUM_REFERENCE_RUNNER" --tier "$tier" --cohort "$cohort" --out "$out/$cohort" > "$out/$cohort.log" 2>&1 || true
python3 scripts/serum-parity-table.py "$out/$cohort" "$out/$cohort.log"
