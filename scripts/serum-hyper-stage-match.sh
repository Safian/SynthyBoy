#!/usr/bin/env bash
# SynthyBoy - identical-input replay of an isolated Hyper stage and the tap-position match of its voices against the source capture.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-hyper-stage-match.sh STAGE_DIR TIMES_FILE [SLOT] [--set module.key=value ...] [--channel left|right|both]
#   STAGE_DIR holds hd.SerumPreset, ref/hd.wav (source, stage on) and ref/hdin.wav (input, stage off) of a click train; TIMES_FILE one comma separated list of click times (seconds). The stage is replayed
#   through SLOT (default 3) with serum-stage-iso.sh; printed: the stage score line and, per channel, the rms distance of our voice taps to the nearest source voice tap
#   (scripts/serum-hyper-taps.py --match). Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; times="$(cat "$2")"; shift 2
slot=3; sets=(); chan=both
case "${1:-}" in ''|--*) ;; *) slot="$1"; shift ;; esac
while [ $# -gt 0 ]; do
    case "$1" in
        --set) sets+=(--set "$2"); shift 2 ;;
        --channel) chan="$2"; shift 2 ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
bash "$root/scripts/serum-stage-iso.sh" "$dir" hdin hd "$slot" ${sets[@]+"${sets[@]}"} 2>&1 | sed -E 's/ hd-in L .*//; s/spectrum_db:/spec /; s/,envelope_db:/ env /; s/,level_delta_db:/ lvl /; s/,side_mid_delta_db:/ s\/m /' | cut -c1-110
rm -rf "$dir/iso/out/imp-hd/content"
python3 "$root/scripts/serum-hyper-taps.py" "$dir/ref/hdin.wav" "$dir/ref/hd.wav" "$dir/iso/out/hd.wav" --times "$times" --channel "$chan" --taps 6 --match --quiet
