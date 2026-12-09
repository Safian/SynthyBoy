#!/usr/bin/env bash
# SynthyBoy - scan the joint refit of the imported Bode cascades over section counts, joint weights and seeds.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-bode-pair-scan.sh INPHASE_FILE QUADRATURE_FILE "N:JOINT:ITERS:SEED ..."
#   INPHASE_FILE / QUADRATURE_FILE hold one comma list of corners (Hz), the --cpp output of scripts/serum-bode-inphase-fit.py and of scripts/serum-bode-quadrature-fit.py.
#   Each spec runs scripts/serum-bode-quadrature-fit.py --inphase --quadrature --n N --joint JOINT --iters ITERS --seed SEED and prints its last two lines.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n 5,8p "$0"; exit 0; fi
here="$(cd "$(dirname "$0")" && pwd)"
ip="$(tr -d ' \n' < "$1")"
q="$(tr -d ' \n' < "$2")"
for spec in $3; do
    IFS=: read -r n j it sd <<< "$spec"
    echo "spec $spec"
    python3 "$here/serum-bode-quadrature-fit.py" --inphase "$ip" --quadrature "$q" --n "$n" --joint "$j" --iters "$it" --seed "$sd" --rounds 14 2>&1 | grep -v "Warn\|return -1" | tail -2 | cut -c1-160
done
