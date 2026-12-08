#!/usr/bin/env bash
# SynthyBoy - replay isolated noise probes through the imported module, extract the impulse responses of source and engine and print the sub-sample tap lags.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-ir-lags.sh PROBE_DIR OUT_DIR NAME... [--slot N] [--len-ms N] [--max-ms T] [--channels "0 2"] [--top N] [--thresh A] [--early N]
#   PROBE_DIR as for serum-iso-replay.sh (NAME.SerumPreset, ref/NAME.wav, ref/NAME-in.wav). Per NAME and channel the taps of the source IR with their lag of the engine IR
#   (scripts/serum-ir-taplags.py; positive = engine later) are printed; the IRs are kept in OUT_DIR/NAME-src.wav and NAME-our.wav. Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; out="$2"; shift 2
names=(); slot=1; len=1500; maxms=300; chans="0 2"; top=40; thresh=0.03; early=0
while [ $# -gt 0 ]; do
    case "$1" in
        --slot) slot="$2"; shift 2 ;;
        --len-ms) len="$2"; shift 2 ;;
        --max-ms) maxms="$2"; shift 2 ;;
        --channels) chans="$2"; shift 2 ;;
        --top) top="$2"; shift 2 ;;
        --early) early="$2"; shift 2 ;;
        --thresh) thresh="$2"; shift 2 ;;
        *) names+=("$1"); shift ;;
    esac
done
mkdir -p "$out"
bash "$root/scripts/serum-iso-replay.sh" "$dir" "$out" "${names[@]}" --slot "$slot" > /dev/null
for n in "${names[@]}"; do
    rm -f -- "$out/$n-src.wav" "$out/$n-our.wav"
    python3 "$root/scripts/serum-ir-extract.py" extract "$dir/ref/$n-in.wav" "$dir/ref/$n.wav" "$out/$n-src.wav" --len-ms "$len" --cross > /dev/null
    python3 "$root/scripts/serum-ir-extract.py" extract "$dir/ref/$n-in.wav" "$out/$n.wav" "$out/$n-our.wav" --len-ms "$len" --cross > /dev/null
    for c in $chans; do
        echo "== $n channel $c"
        python3 "$root/scripts/serum-ir-taplags.py" "$out/$n-src.wav" "$out/$n-our.wav" --channel "$c" --max-ms "$maxms" --top "$top" --thresh "$thresh" --early "$early"
    done
done
