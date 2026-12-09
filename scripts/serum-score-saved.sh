#!/usr/bin/env bash
# SynthyBoy - score the current build against the saved source takes of a subset manifest and print the FIDELITY lines.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-score-saved.sh MANIFEST OUTDIR [--tier high|low] [--continuity]
#   MANIFEST is written by scripts/serum-manifest-subset.py with --references-from and --placeholder-holdout (calibration cases only).
#   Uses the binaries of build-dev as they are (no build); prints the FIDELITY line per case (p90 of the takes), with --continuity also each take.
#   Needs SERUM_ROOT in the environment. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n "2,8p" "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root"
manifest="$1"; out="$2"; shift 2
tier=high; pat="FIDELITY"
while [ $# -gt 0 ]; do
    case "$1" in
        --tier) tier="$2"; shift 2 ;;
        --continuity) pat="FIDELITY|CONTINUITY"; shift ;;
        *) echo "unknown argument: $1" >&2; exit 1 ;;
    esac
done
: "${SERUM_ROOT:?set SERUM_ROOT}"
python3 scripts/serum-parity.py "$manifest" --preset-root "$SERUM_ROOT/Presets/Factory" --serum-root "$SERUM_ROOT" \
    --native build-dev/tools/preset-render/synthyboy_ref_render --importer build-dev/tools/serum-import/synthyboy_serum_import \
    --tier "$tier" --cohort "${COHORT:-calibration}" --out "$out" 2>&1 | grep -E "$pat|preset parity" || true
