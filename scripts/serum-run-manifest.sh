#!/usr/bin/env bash
# SynthyBoy - run a parity manifest (probe presets with saved or captured references) through the built import and render tools and print one score line per case.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-run-manifest.sh MANIFEST OUTDIR [--tier high|low] [--keep-content]
#   Uses the binaries of build-dev (build them first: synthyboy_serum_import, synthyboy_ref_render). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER in the environment
#   (the runner only for cases without a saved "reference" WAV). Results go to OUTDIR/run-TIER, the log to OUTDIR/run-TIER.log (a manifest without repeats takes one tier per call); prints per case and tier
#   level / spectrum / envelope / side-mid (native minus reference, signed; scripts/serum-run-scores.py). Exit 0 when the run completed, 1 otherwise.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,8p' "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root"
manifest="$1"; out="$2"; shift 2
tier=high; extra=()
while [ $# -gt 0 ]; do
    case "$1" in
        --tier) tier="$2"; shift 2 ;;
        --keep-content) extra+=(--keep-content); shift ;;
        *) echo "unknown argument: $1" >&2; exit 1 ;;
    esac
done
: "${SERUM_ROOT:?set SERUM_ROOT}" "${SERUM_REFERENCE_RUNNER:?set SERUM_REFERENCE_RUNNER}"
mkdir -p "$out"
slot="${BUILDSLOT:-$root/../.hw-local/tools/buildslot.sh}"; [ -f "$slot" ] || slot=
${slot:+bash "$slot"} python3 scripts/serum-parity.py "$manifest" --serum-root "$SERUM_ROOT" \
    --native build-dev/tools/preset-render/synthyboy_ref_render --importer build-dev/tools/serum-import/synthyboy_serum_import \
    --reference-runner "$SERUM_REFERENCE_RUNNER" --tier "$tier" --out "$out/run-$tier" ${extra[@]+"${extra[@]}"} > "$out/run-$tier.log" 2>&1 || true
python3 scripts/serum-run-scores.py "$out/run-$tier" --abs-levels
