#!/usr/bin/env bash
# SynthyBoy - per case change of the FIDELITY lines of two scoring runs (spectrum, envelope, level, side-mid p90).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fidelity-diff.sh BEFORE.txt AFTER.txt
#   Both files hold the FIDELITY lines of scripts/serum-score-saved.sh. Prints one line per case: "case before -> after (change)" for each of the four measures; a measure that changes by
#   less than 0.0005 is shown as "=". Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,6p' "$0"; exit 0; fi
awk 'NR == FNR { if ($1 == "FIDELITY") { a[$5] = $9 " " $11 " " $13 " " $15 } next }
     $1 == "FIDELITY" {
         split (a[$5], b, " "); split ($9 " " $11 " " $13 " " $15, c, " "); line = sprintf ("%-8s", $5)
         for (i = 1; i <= 4; i++) { d = c[i] - b[i]; line = line (d > -0.0005 && d < 0.0005 ? sprintf (" %6s", "=") : sprintf (" %6.3f(%+.3f)", c[i], d)) }
         print line }' "$1" "$2"
