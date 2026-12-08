#!/usr/bin/env bash
# SynthyBoy - build clean single-oscillator probe presets from a spec file and capture each with the reference runner.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-sweep.sh SPEC.txt OUTDIR [--notes NOTES] [--duration SEC] [--force] [--define NAME=VALUE ...]
#   SPEC.txt: one probe per line, `NAME make-clean-arguments...` (for example `u4-d60 --template T.SerumPreset --only-slot 0 --sustain --set kParamUnison=4`);
#   blank lines and lines starting with # are skipped. Presets are written to OUTDIR/NAME.SerumPreset, captures to OUTDIR/ref/NAME.wav.
#   --define NAME=VALUE replaces every @NAME@ in the spec lines (a template path without spaces, a shared setting).
#   Needs SERUM_REFERENCE_RUNNER (see scripts/serum-fx-probe.py --help). Existing captures are kept unless --force. Quiet: one summary line; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n "2,9p" "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
spec="$1"; out="$2"; shift 2
cap=(); defs=()
while [ $# -gt 0 ]; do
    case "$1" in
        --notes) cap+=(--notes "$2"); shift 2 ;;
        --duration) cap+=(--duration "$2"); shift 2 ;;
        --force) cap+=(--force); shift ;;
        --define) defs+=("$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
mkdir -p "$out"
n=0
presets=()
while IFS= read -r line; do
    case "$line" in ''|'#'*) continue ;; esac
    name="${line%% *}"; rest="${line#* }"
    for d in "${defs[@]+"${defs[@]}"}"; do rest="${rest//@${d%%=*}@/${d#*=}}"; done
    # shellcheck disable=SC2086
    python3 "$root/scripts/serum-fx-probe.py" make-clean $rest --out "$out/$name.SerumPreset" > /dev/null
    presets+=("$out/$name.SerumPreset"); n=$((n + 1))
done < "$spec"
python3 "$root/scripts/serum-fx-probe.py" capture "${presets[@]}" --out "$out/ref" ${cap[@]+"${cap[@]}"} > /dev/null
echo "captured $n probes in $out/ref"
