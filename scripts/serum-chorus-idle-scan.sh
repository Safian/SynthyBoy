#!/usr/bin/env bash
# SynthyBoy - score the chorus pause rule variants against source click captures (needs a replay binary that reads SB_IL, SB_HOLD, SB_MODE).
# Usage: scripts/serum-chorus-idle-scan.sh PROBE_DIR NAME SLOT TIMES "IL:HOLD:MODE ..." [DRY_SUB]
#   PROBE_DIR/NAME.SerumPreset, PROBE_DIR/ref/NAME.wav and ref/NAME-in.wav as for scripts/serum-iso-replay.sh; TIMES is the comma list of click times (s);
#   each variant is IL (level), HOLD (s), MODE (0 input or taps, 1 input only, 2 taps only). Prints one line per variant: the rms of D1 / D2 of ours minus source.
#   Needs SERUM_ROOT. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n "2,7p" "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; name="$2"; slot="$3"; times="$4"; variants="$5"
out="$dir/scan-out"
for v in $variants; do
    IFS=: read -r il hold mode <<< "$v"
    SB_IL="$il" SB_HOLD="$hold" SB_MODE="$mode" bash "$root/scripts/serum-iso-replay.sh" "$dir" "$out" "$name" --slot "$slot" > /dev/null
    line="$(python3 "$root/scripts/serum-chorus-clicks.py" "$dir/ref/$name-in.wav" "$dir/ref/$name.wav" "$out/$name.wav" --times "$times" --score | sed 's#^[^:]*: ##')"
    echo "IL $il HOLD $hold MODE $mode: $line"
done
