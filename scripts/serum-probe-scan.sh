#!/usr/bin/env bash
# SynthyBoy - scan one parameter of the imported unit over a list of values on a set of probe captures (ours - source level and spectrum per probe and value).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-probe-scan.sh PROBE_DIR OUT_DIR SLOT module.key V1,V2,... NAME [NAME ...]
#   PROBE_DIR is a probe directory of scripts/serum-comp-static.sh (NAME.SerumPreset, ref/NAME.wav, ref/NAME-in.wav). For every value the replay of scripts/serum-iso-replay.sh is run with
#   module.key=value and one line per NAME is printed: "module.key=value NAME level(ours-source) spectrum" (dB). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n '2,7p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; out="$2"; slot="$3"; key="$4"; values="$5"; shift 5
IFS=',' read -r -a vs <<< "$values"
for v in "${vs[@]}"; do
    bash "$root/scripts/serum-iso-replay.sh" "$dir" "$out" "$@" --slot "$slot" --set "$key=$v" 2>&1 | grep -E "^[A-Za-z0-9_-]+ +spectrum_db" \
        | sed -E "s/^([A-Za-z0-9_-]+) +spectrum_db:([-0-9.e]+),envelope_db:[-0-9.e]+,level_delta_db:([-0-9.e]+),.*/$key=$v \1 level \3 spectrum \2/"
done
