#!/usr/bin/env bash
# SynthyBoy - the level at the input of the effect rack: source and ours, from a hard clipper behind a clean sine.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-rack-level.sh PRESET.SerumPreset OUTDIR RACK SLOT "VOLUMES" "MASTERS" ["kParamX=v ..."]
#   The unit (RACK, SLOT of the template; default settings Stomp Box, Drive 100, Wet 100) behind the embedded sine (amplitude 1) at each oscillator volume and master volume. Prints, per pair, the
#   fundamental amplitude of the source and of ours divided by the master volume (a rack that sits before the master gives the same number at every master value) and the ratio ours / source.
#   NOTES overrides the note list (default 45:127:0.1:1.0). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 6 ]; then sed -n "2,9p" "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; rack="$3"; slot="$4"; vols="$5"; masters="$6"; sets="${7:-kParamMode=kStompBox kParamDrive=100}"
mkdir -p "$dir"
[ -f "$dir/sine1.wav" ] || python3 "$root/scripts/serum-make-table.py" "$dir/sine1.wav" --shape sine --amp 1.0
amp() { python3 "$root/scripts/serum-harmonics.py" "$1" --f0 110.001 --start 0.5 --length 0.3 --harmonics 3 | grep -o "amp [0-9.]*" | head -1 | cut -d' ' -f2; }
for m in $masters; do
    for v in $vols; do
        name="v${v}m${m}"
        args=()
        for s in $sets; do args+=(--set "$s"); done
        bash "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" "$name" "$rack" "$slot" "${NOTES:-45:127:0.1:1.0}" 1.2 --set kParamWet=100 "${args[@]}" --clean --sustain --embed "$dir/sine1.wav" --osc-volume "$v" --global kParamMasterVolume="$m" > /dev/null
        r=$(amp "$dir/ref/$name.wav")
        o=$(amp "$dir/rep-high/$name.wav")
        awk -v v="$v" -v m="$m" -v r="$r" -v o="$o" 'BEGIN { printf "vol %s master %s: source %.4f ours %.4f ratio %.4f (per master: %.4f %.4f)\n", v, m, r, o, o / r, r / m, o / m }'
    done
done
