#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-cohort-refs.sh COHORT_RUN_DIR DEST_DIR
#   Collects the reference captures of a scripts/serum-fxoff-cases.py --takes run (COHORT_RUN_DIR/take-N/ID/reference.wav, e.g. .../run/high) into the layout the tool
#   reads with --ref-dir: DEST_DIR/ID/take-N.wav. Existing files are kept. One summary line. Exit 0 / 1.
set -u
if [ "${1:-}" = "--help" ] || [ $# -ne 2 ]; then sed -n '3,7p' "$0"; exit 0; fi
src="$1"; dest="$2"; n=0
for t in "$src"/take-*; do
    [ -d "$t" ] || continue
    take="$(basename "$t")"
    for c in "$t"/*/; do
        id="$(basename "$c")"
        [ -f "$c/reference.wav" ] || continue
        mkdir -p "$dest/$id"
        [ -f "$dest/$id/$take.wav" ] || { cp "$c/reference.wav" "$dest/$id/$take.wav"; n=$((n + 1)); }
    done
done
echo "$n reference captures copied into $dest"
