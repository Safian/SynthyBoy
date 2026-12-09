#!/usr/bin/env bash
# SynthyBoy - which value of a cut parameter of the imported unit gives the corner that the source shows: measured corner of ours at several multiples of a guess, per probe.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-cut-law-scan.sh PROBE_DIR OUT_DIR SLOT module.key BASE NAME=GUESS_HZ,... MULTS [--kind highpass|lowpass] [--order N]
#   PROBE_DIR holds the probes of a cut sweep (NAME.SerumPreset, ref/NAME.wav, ref/NAME-in.wav; BASE is the probe with the cut open). For each multiple in MULTS (comma list) every NAME is replayed with
#   module.key = multiple x GUESS_HZ (imported slot SLOT) and scripts/serum-cut-ratio.py prints the corner of the source and the corner of ours: lines "MULT NAME ref HZ ours HZ ...". The value
#   whose "ours" equals "ref" is the law value of that position (interpolate between neighbouring multiples in the log domain). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 7 ]; then sed -n '2,8p' "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; out="$2"; slot="$3"; key="$4"; base="$5"; guesses="$6"; mults="$7"; shift 7
IFS=',' read -r -a gs <<< "$guesses"
IFS=',' read -r -a ms <<< "$mults"
for m in "${ms[@]}"; do
    names=()
    bash "$root/scripts/serum-iso-replay.sh" "$dir" "$out" "$base" --slot "$slot" > /dev/null 2>&1
    for g in "${gs[@]}"; do
        n="${g%%=*}"; hz="$(awk -v h="${g#*=}" -v m="$m" 'BEGIN { printf "%.3f", h * m }')"
        bash "$root/scripts/serum-iso-replay.sh" "$dir" "$out" "$n" --slot "$slot" --set "$key=$hz" > /dev/null 2>&1 || echo "value $hz refused for $n" >&2
        names+=("$n")
    done
    python3 "$root/scripts/serum-cut-ratio.py" "$dir" "$out" "$base" "${names[@]}" "$@" 2>&1 | sed "s/^/$m /"
done
