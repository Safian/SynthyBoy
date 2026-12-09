#!/bin/bash
# SynthyBoy - rebuild the import and render tools and re-score saved reference captures with them.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-rescore.sh MANIFEST RUNDIR OUTDIR [--no-build] [--ids a,b,...] [--tier high|low] [--preset-root DIR]
#   MANIFEST  a parity manifest whose cases carry a "reference" WAV (the saved capture of the source instrument)
#   RUNDIR    the run directory serum-rerun-native.py reads the import side data from
#   OUTDIR    results; the per-case line (level / spectrum / envelope / side-mid) goes to stdout and to OUTDIR.log
#   --no-build  use the binaries of build-dev as they are
# The reference runner is not needed: only the saved WAVs are compared. Builds through the build slot (-j4). Exit 0 / 1.
set -e
if [ "$1" = "--help" ] || [ "$1" = "-h" ] || [ $# -lt 3 ]; then
    sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'
    [ "$1" = "--help" ] || [ "$1" = "-h" ] && exit 0
    exit 1
fi
MANIFEST=$1; RUNDIR=$2; OUT=$3; shift 3
BUILD=1; EXTRA=()
while [ $# -gt 0 ]; do
    case "$1" in
        --no-build) BUILD=0 ;;
        --ids) EXTRA+=(--ids "$2"); shift ;;
        --tier) EXTRA+=(--tier "$2"); shift ;;
        --preset-root) EXTRA+=(--preset-root "$2"); shift ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
    shift
done
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
if [ "$BUILD" = 1 ]; then
    bash /Users/szabi/Documents/Projects/Safian/.hw-local/tools/buildslot.sh cmake --build --preset dev -j4 --target synthyboy_ref_render synthyboy_serum_import > "$OUT.build.log" 2>&1 \
        || { tail -20 "$OUT.build.log"; exit 1; }
fi
python3 scripts/serum-rerun-native.py "$MANIFEST" "$RUNDIR" "$OUT" \
    --importer build-dev/tools/serum-import/synthyboy_serum_import --native build-dev/tools/preset-render/synthyboy_ref_render "${EXTRA[@]}" | tee "$OUT.log"
