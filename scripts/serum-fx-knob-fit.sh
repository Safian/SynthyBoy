#!/usr/bin/env bash
# SynthyBoy - find the value of one imported FX key that makes an identical-input stage replay match a source capture best.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-knob-fit.sh SBPRESET SLOT IN.wav REF.wav module.key LO HI STEP [--metric spectrum|level] [-- extra synthyboy_fx_replay arguments, e.g. module.key=value overrides]
#   Replays IN.wav through FX instance slot SLOT of SBPRESET (0 = the fixed Convolve instance, as in scripts/serum-fx-stage.sh) with module.key = LO, LO+STEP .. HI, scores every replay
#   against REF.wav (spectrum / envelope / level / side-mid, dB) and prints one line per value plus the value with the lowest spectrum error (--metric level: the lowest absolute level error, for a probe whose wet signal alone is compared: the spectrum score is normalised and blind to gain). The content directory next to SBPRESET is passed
#   when it exists. Quiet apart from the table; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 8 ]; then sed -n "2,8p" "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
sb="$1"; slot="$2"; in="$3"; ref="$4"; key="$5"; lo="$6"; hi="$7"; step="$8"; shift 8
metric=spectrum_db
if [ "${1:-}" = "--metric" ]; then case "$2" in level) metric=level_delta_db ;; spectrum) metric=spectrum_db ;; *) echo "unknown metric $2" >&2; exit 1 ;; esac; shift 2; fi
[ "${1:-}" = "--" ] && shift
content=()
[ -d "$(dirname "$sb")/content" ] && content=(--content-dir "$(dirname "$sb")/content")
tmp="$(mktemp -d)"
best=""; bests=999999
v="$lo"
while awk -v v="$v" -v h="$hi" 'BEGIN{exit !(v<=h+1e-9)}'; do
    rm -f "$tmp/o.wav"
    "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$slot" "$in" "$tmp/o.wav" --bpm 120 ${content[@]+"${content[@]}"} "$@" "$key=$v" > /dev/null
    line="$(python3 "$root/scripts/serum-fx-probe.py" compare "$ref" "$tmp/o.wav" | grep -E "spectrum_db|envelope_db|level_delta|side_mid_delta" | tr -d ' \n"')"
    s="$(echo "$line" | sed "s/.*${metric}:\([-0-9.]*\).*/\\1/" | tr -d "-")"
    echo "$key=$v $line"
    if awk -v a="$s" -v b="$bests" 'BEGIN{exit !(a<b)}'; then bests="$s"; best="$v"; fi
    v="$(awk -v v="$v" -v s="$step" 'BEGIN{printf "%.6g", v+s}')"
done
echo "best $key=$best ($metric $bests dB)"
rm -rf "$tmp"
