#!/usr/bin/env bash
# SynthyBoy - band gains of a source module capture and of our imported module on the same input, for a set of probes.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-band-probe.sh DIR TAG... [--slot N] [--from S] [--to S] [--bands LO:HI,...] [--win S]
#   DIR holds in<TAG>.SerumPreset / ref/in<TAG>.wav (module off = input) and mb<TAG>.SerumPreset / ref/mb<TAG>.wav (module on, the source capture).
#   Each mb<TAG> is imported (needs SERUM_ROOT), the input is replayed through slot N (default 4) with synthyboy_fx_replay (SERUM_FX_REPLAY or build-dev), results go to DIR/out/.
#   Prints per TAG the band levels of the input and the gain (output minus input, dB) of the source (s) and of ours (o) in the window --from..--to (default 1.0..3.4, windows of 2 s).
#   Quiet apart from the table; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; shift
tags=(); slot=4; from=1.0; to=3.4; bands="40:160,160:640,640:2560,2560:10240"; win=""
while [ $# -gt 0 ]; do
    case "$1" in
        --slot) slot="$2"; shift 2 ;;
        --from) from="$2"; shift 2 ;;
        --to) to="$2"; shift 2 ;;
        --bands) bands="$2"; shift 2 ;;
        --win) win="$2"; shift 2 ;;
        *) tags+=("$1"); shift ;;
    esac
done
[ -n "$win" ] || win=2.0
out="$dir/out"; mkdir -p "$out"
for t in "${tags[@]}"; do
    imp="$out/imp-mb$t"; rm -rf "$imp"; mkdir -p "$imp"
    "$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$dir/mb$t.SerumPreset" --out "$imp" --content-dir "$imp/content" --serum-root "${SERUM_ROOT:?}" > /dev/null
    sb="$(ls "$imp"/*.sbpreset | head -1)"
    rm -f -- "$out/mb$t.wav"
    "${SERUM_FX_REPLAY:-$root/build-dev/tools/preset-render/synthyboy_fx_replay}" "$sb" "$slot" "$dir/ref/in$t.wav" "$out/mb$t.wav" --bpm 120 --content-dir "$imp/content" > /dev/null
    rm -rf "$imp/content"
    printf '%s\n' "== $t"
    python3 "$root/scripts/serum-band-gain-series.py" "$dir/ref/in$t.wav" "$dir/ref/mb$t.wav" "$out/mb$t.wav" --win "$win" --start "$from" --end "$to" --bands "$bands" | tail -n 1
done
