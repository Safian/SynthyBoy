#!/usr/bin/env bash
# SynthyBoy - replay a series of single-band compressor source presets through the imported slot and print the onset / settled gain of the source and of ours.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-comp-series.sh SERIES_DIR IN.wav OUT_DIR [NAME_GLOB] [--settle FROM:TO] [--win-ms MS]
#   SERIES_DIR holds NAME.SerumPreset (the source presets) and ref/NAME.wav (the source captures of a held note); IN.wav is the same note with the stage inactive. Each preset is
#   imported (needs SERUM_ROOT), slot 1 is replayed with IN.wav into OUT_DIR/NAME.wav, and scripts/serum-gr-onset.py prints per preset: ours, the source and the difference. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,6p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
series="$1"; in="$2"; out="$3"; shift 3
glob="*"; if [ $# -gt 0 ] && [ "${1#--}" = "$1" ]; then glob="$1"; shift; fi
mkdir -p "$out"
for p in "$series"/$glob.SerumPreset; do
  n="$(basename "$p" .SerumPreset)"
  imp="$out/imp-$n"; mkdir -p "$imp"
  "$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$p" --out "$imp" --content-dir "$imp/content" --serum-root "${SERUM_ROOT:?}" > /dev/null
  sb="$(ls "$imp"/*.sbpreset | head -1)"
  "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" 1 "$in" "$out/$n.wav" --bpm 120 --content-dir "$imp/content" > /dev/null
  python3 "$root/scripts/serum-gr-onset.py" "$in" "$out/$n.wav" --ref "$series/ref/$n.wav" "$@"
done
