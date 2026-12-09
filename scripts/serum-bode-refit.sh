#!/usr/bin/env bash
# SynthyBoy - joint refit of both Bode cascades from an in-phase corner list, written into the header, then the stage and the case score of the new corners.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-bode-refit.sh OUTDIR INPHASE_FILE QUADRATURE_FILE STAGES_DIR MANIFEST [--n 30] [--joint 0.3] [--min-corner 1.4] [--min-corner-quad 0] [--iters 3] [--seed 1] [--no-score]
#   INPHASE_FILE / QUADRATURE_FILE hold one comma list of corners (Hz), the start of the joint fit (scripts/serum-bode-quadrature-fit.py --inphase / --quadrature).
#   The fit text goes to OUTDIR/fit.txt, the corners into core/fx-extra-b/bode_classic.h (scripts/serum-bode-write-header.py), the replay tool and the importer are rebuilt through the build slot, then
#   scripts/serum-bode-stage-try.sh prints the identical-input score of the first stage of STAGES_DIR and scripts/serum-score-saved.sh the case score of MANIFEST (a subset manifest with saved source takes).
#   Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n '2,9p' "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root"
out="$1"; ipf="$2"; qf="$3"; stages="$4"; manifest="$5"; shift 5
n=30; joint=0.3; minc=1.4; minq=0; iters=3; seed=1; score=1
while [ $# -gt 0 ]; do
    case "$1" in
        --n) n="$2"; shift 2 ;;
        --joint) joint="$2"; shift 2 ;;
        --min-corner) minc="$2"; shift 2 ;;
        --min-corner-quad) minq="$2"; shift 2 ;;
        --iters) iters="$2"; shift 2 ;;
        --seed) seed="$2"; shift 2 ;;
        --no-score) score=0; shift ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
mkdir -p "$out"
python3 scripts/serum-bode-quadrature-fit.py --inphase "$(tr -d ' \n' < "$ipf")" --quadrature "$(tr -d ' \n' < "$qf")" --n "$n" --joint "$joint" --min-corner "$minc" --min-corner-quad "$minq" \
    --iters "$iters" --rounds 14 --seed "$seed" --cpp 2>&1 | grep -v "Warn\|return " > "$out/fit.raw.txt"
grep -E "sections|moved" "$out/fit.raw.txt"
grep -A1 -E '^(in-phase|quadrature):' "$out/fit.raw.txt" | grep -v '^--' > "$out/fit.txt"
python3 scripts/serum-bode-write-header.py "$out/fit.txt"
bash scripts/serum-bode-stage-try.sh "$out/fit.txt" "$stages" --no-write
if [ "$score" = 1 ]; then
    bash "${BUILDSLOT:-/Users/szabi/Documents/Projects/Safian/.hw-local/tools/buildslot.sh}" cmake --build --preset dev -j4 --target synthyboy_serum_import synthyboy_ref_render > "$out/build.log" 2>&1 || { tail -5 "$out/build.log"; exit 1; }
    bash scripts/serum-score-saved.sh "$manifest" "$out/score" --continuity
fi
