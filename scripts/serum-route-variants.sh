#!/usr/bin/env bash
# SynthyBoy - build variants of one probe preset (plain parameters set per variant) and capture each with the reference runner.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-route-variants.sh TEMPLATE.SerumPreset SPEC.txt OUTDIR [--notes NOTES] [--duration SEC] [--force]
#   SPEC.txt: one variant per line, `NAME MODULE.PARAM=JSON ...` (scripts/serum-preset-set.py arguments, for example `m50 Macro7.kParamValue=50 ModSlot32.kParamBypass=1`); blank lines and
#   # lines are skipped. Presets are written to OUTDIR/NAME.SerumPreset, captures to OUTDIR/ref/NAME.wav (existing captures are kept unless --force). Needs SERUM_REFERENCE_RUNNER.
#   Quiet: one summary line. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
tpl="$1"; spec="$2"; out="$3"; shift 3
cap=()
while [ $# -gt 0 ]; do
    case "$1" in
        --notes) cap+=(--notes "$2"); shift 2 ;;
        --duration) cap+=(--duration "$2"); shift 2 ;;
        --force) cap+=(--force); shift ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
mkdir -p "$out"
presets=(); n=0
while IFS= read -r line; do
    case "$line" in ''|'#'*) continue ;; esac
    name="${line%% *}"; rest="${line#"$name"}"
    # shellcheck disable=SC2086
    python3 "$root/scripts/serum-preset-set.py" "$tpl" "$out/$name.SerumPreset" $rest > /dev/null
    presets+=("$out/$name.SerumPreset"); n=$((n + 1))
done < "$spec"
python3 "$root/scripts/serum-fx-probe.py" capture "${presets[@]}" --out "$out/ref" ${cap[@]+"${cap[@]}"} > /dev/null
echo "captured $n variants in $out/ref"
