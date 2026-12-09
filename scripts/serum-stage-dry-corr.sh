#!/usr/bin/env bash
# SynthyBoy - waveform correlation of consecutive stage captures: shows where the voice of the source differs between two captures of one case (unison phase draw), so a stage comparison there is not a law error.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-stage-dry-corr.sh STAGES_DIR [--start 3] [--end 5] [--win 1.0] [--max-lag 20]
#   STAGES_DIR holds prefx.SerumPreset and the up-to-* stage presets with ref/<name>.wav (scripts/serum-stage-takes.py, scripts/serum-stage-capture.sh). For every stage K the capture is
#   compared with the capture of stage K - 1 over the window (scripts/serum-xcorr-lag.py: lag, correlation, gain, residual per channel). A stage that only adds a wet part keeps a correlation near
#   1.0 with the dry part of the stage before; a correlation of 0.1 to 0.5 means the voice itself differs between the two captures. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 1 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; shift
start=3; end=5; win=1.0; lag=20
while [ $# -gt 0 ]; do
    case "$1" in
        --start) start="$2"; shift 2 ;;
        --end) end="$2"; shift 2 ;;
        --win) win="$2"; shift 2 ;;
        --max-lag) lag="$2"; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
prev="prefx"
for f in $(ls "$dir"/up-to-*.SerumPreset | sed -E 's/.*up-to-(R([0-9])-)?([0-9]+)-.*/\2 \3 &/' | sort -k1,1n -k2,2n | cut -d' ' -f3); do
    name="$(basename "$f" .SerumPreset)"
    echo "== $prev -> $name"
    python3 "$root/scripts/serum-xcorr-lag.py" "$dir/ref/$prev.wav" "$dir/ref/$name.wav" --start "$start" --end "$end" --win "$win" --max-lag "$lag" | cut -c1-100
    prev="$name"
done
