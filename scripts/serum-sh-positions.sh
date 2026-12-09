#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-sh-positions.sh BASE.SerumPreset OUT_DIR --positions 1,2,3 [--duration 130] [--notes LIST] [--lfo-from 0] [--lfo-preset FILE] [--aux ID] [--set MODULE.PARAM=JSON]...
#   Builds one probe per LFO position: BASE has a sample and hold LFO at position --lfo-from (default 0, slot 0 routes it to the oscillator Coarse; with --lfo-preset the module is taken from that preset, e.g. a Path LFO of a factory preset); the probe copies
#   that LFO module to position N and points slot 0 at it (the source id is 6 + N, the aux source --aux, default 0; --set changes plain parameters of the probe, e.g. a macro value), writes OUT_DIR/manifest.json (one case pN, notes `48:100:0.1:DURATION-1` unless
#   --notes) and renders reference and native through scripts/serum-run-manifest.sh. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Quiet on success (the manifest run prints
#   one line per case). Read the steps with scripts/serum-sh-steps.py OUT_DIR/run-high/pN. OUT_DIR must be new or empty. Exit 0 / 1.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
base="$1"; out="$2"; shift 2
positions=""; duration=130; notes=""; from=0; lfosrc=""; aux=0; sets=()
while [ $# -gt 0 ]; do
    case "$1" in
        --positions) positions="$2"; shift 2 ;;
        --duration) duration="$2"; shift 2 ;;
        --notes) notes="$2"; shift 2 ;;
        --lfo-from) from="$2"; shift 2 ;;
        --lfo-preset) lfosrc="$2"; shift 2 ;;
        --aux) aux="$2"; shift 2 ;;
        --set) sets+=(--set "$2"); shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
[ -n "$positions" ] || { echo "--positions is required" >&2; exit 1; }
if [ -d "$out" ] && [ -n "$(ls -A "$out")" ]; then echo "$out is not empty" >&2; exit 1; fi
mkdir -p "$out/presets"
[ -n "$notes" ] || notes="48:100:0.1:$((duration - 1))"
cd "$root" || exit 1
cases=""
IFS=',' read -ra pl <<< "$positions"
for n in "${pl[@]}"; do
    python3 scripts/serum-graft.py "$base" "$out/presets/p$n.SerumPreset" --from "${lfosrc:-$base}" --copy "LFO$n=LFO$from" --key "ModSlot0.source=[$((6 + n)),$aux]" ${sets[@]+"${sets[@]}"} > /dev/null || exit 1
    cases="$cases{\"id\":\"p$n\",\"preset\":\"presets/p$n.SerumPreset\",\"notes\":\"$notes\",\"duration\":$duration,\"phase\":\"stochastic\",\"cohort\":\"calibration\"},"
done
printf '{"default_thresholds":{},"cases":[%s]}\n' "${cases%,}" > "$out/manifest.json"
bash scripts/serum-run-manifest.sh "$out/manifest.json" "$out" --tier high
