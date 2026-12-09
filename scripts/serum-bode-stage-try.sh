#!/usr/bin/env bash
# SynthyBoy - write a Bode corner fit into the header, rebuild the replay tool and score the first stage of a stages directory with the Bode Wet routed to 100 percent.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-bode-stage-try.sh FIT.txt STAGES_DIR [--no-write]
#   FIT.txt has the lines "in-phase:" and "quadrature:" each followed by one comma list of corners (scripts/serum-bode-write-header.py; --no-write keeps the header as it is).
#   STAGES_DIR is a scripts/serum-stage-capture.sh directory whose first stage is a Bode. Prints the identical-input score of that stage (spectrum, envelope, level, side-mid; ours - source)
#   and the left channel level of source and ours after the notes (1.7 .. 3.7 s), where the tail of the in-phase cascade shows. Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,8p' "$0"; [ $# -ge 1 ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root"
fit="$1"; dir="$2"
if [ "${3:-}" != "--no-write" ]; then python3 scripts/serum-bode-write-header.py "$fit" > /dev/null; fi
bash "${BUILDSLOT:-/Users/szabi/Documents/Projects/Safian/.hw-local/tools/buildslot.sh}" cmake --build --preset dev -j4 --target synthyboy_fx_replay > "$dir.try-build.log" 2>&1 || { tail -5 "$dir.try-build.log"; exit 1; }
bash scripts/serum-stage-chain.sh "$dir" --to 0 --set-at 0:bode.mix=100 2>&1 | cut -c1-150
stage="$(ls "$dir"/up-to-*.SerumPreset | head -1)"; name="$(basename "$stage" .SerumPreset)"
python3 scripts/serum-wav-levels.py "$dir/iso/ref/$name.wav" "$dir/iso/out/$name.wav" --channels L --window 1.7:1.8 --window 2.6:2.7 --window 2.8:2.9 --window 3.2:3.3 --window 3.6:3.7
