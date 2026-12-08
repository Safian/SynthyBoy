#!/usr/bin/env bash
# SynthyBoy - replay a set of probes once per environment setting and print the mean score of each run.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-scan.sh REFDIR SBPRESET SLOT ITEMS.txt OUTDIR GLOB "VAR=a VAR2=b" ["VAR=c VAR2=d" ...]
#   For every quoted setting the items of ITEMS.txt (see serum-fx-replay-set.sh) are replayed with those environment variables set, the
#   replays in OUTDIR are scored against REFDIR/<name>.wav for the files matching GLOB and the mean line is printed after the setting.
#   For parameter scans with temporary environment hooks in the code under test; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
ref="$1"; sb="$2"; slot="$3"; items="$4"; out="$5"; glob="$6"; shift 6
for setting in "$@"; do
    # shellcheck disable=SC2086
    env $setting bash "$root/scripts/serum-fx-replay-set.sh" "$sb" "$slot" "$out" "@$items" > /dev/null
    printf '%-60s ' "$setting"
    python3 "$root/scripts/serum-fx-probe.py" score-set "$ref" "$out" --glob "$glob" --quiet
done
