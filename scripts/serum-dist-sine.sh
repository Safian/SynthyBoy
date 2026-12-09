#!/usr/bin/env bash
# SynthyBoy - harmonics of an isolated source unit (and of ours) at constant sine levels: the transfer curve of a memoryless stage from Fourier coefficients.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-dist-sine.sh PRESET.SerumPreset OUTDIR RACK SLOT "LABEL kParamX=v ..." ["LABEL ..." ...] [-- [--note 45] [--levels "-48 -42 ..."] [--harmonics 10] [--no-ours] [--redo-ours]]
#   The unit (RACK, SLOT of the template) alone behind a one-oscillator probe playing an embedded sine (scripts/serum-make-table.py, amplitude 1, master volume 1: the output peak is 1.4185 times the
#   oscillator volume, so volume = peak / 1.4185) at constant peak levels LEVELS (dBFS, default -48 .. +3 in 17 steps). One dry capture (Wet 0, volume 1: the phase of the input) and, per settings line,
#   one capture per level (Wet 100, the line's settings) of the source and of ours (--no-ours: source only; --redo-ours: render ours again from the current importer and engine, the source captures are kept), analysed with scripts/serum-sine-harmonics.py between 0.4 s and the end of the note (the windows from 0.9 s on are kept: the unit has settled):
#   OUTDIR/LABEL-ref.csv and LABEL-ours.csv (t,A,k,re,im; the rotation of the small signal fundamental removed). Prints one summary line per label and engine. Captures are reused by name
#   (delete OUTDIR/ref/NAME.* to repeat one). Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 5 ]; then sed -n "2,11p" "$0"; [ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
preset="$1"; dir="$2"; rack="$3"; slot="$4"; shift 4
lines=(); note=45; nh=10; ours=1; redo=0
levels="-48 -42 -36 -30 -24 -20 -16 -13 -10 -8 -6 -4 -3 -2 -1 0 3"
while [ $# -gt 0 ]; do
    if [ "$1" = "--" ]; then
        shift
        while [ $# -gt 0 ]; do
            case "$1" in
                --note) note="$2"; shift 2 ;; --levels) levels="$2"; shift 2 ;; --harmonics) nh="$2"; shift 2 ;;
                --no-ours) ours=0; shift ;; --redo-ours) redo=1; shift ;;
                *) echo "unknown option $1" >&2; exit 1 ;;
            esac
        done
        break
    fi
    lines+=("$1"); shift
done
mkdir -p "$dir"
# the played pitch of the reference runner is 9.1e-6 above the equal tempered note (measured on a clean sine at note 45)
f0=$(awk -v n="$note" 'BEGIN { printf "%.4f", 440.0 * 2 ^ ((n - 69) / 12.0) * 1.0000091 }')
notes="$note:127:0.1:1.3"
[ -f "$dir/sine1.wav" ] || python3 "$root/scripts/serum-make-table.py" "$dir/sine1.wav" --shape sine --amp 1.0
capture() {
    local name="$1" vol="$2"; shift 2
    if [ "${redo_now:-0}" = 1 ] || [ ! -f "$dir/ref/$name.wav" ]; then
        bash "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" "$name" "$rack" "$slot" "$notes" 1.5 "$@" --clean --sustain --embed "$dir/sine1.wav" --osc-volume "$vol" --global kParamMasterVolume=1 > /dev/null
    fi
}
capture dry 1 --set kParamWet=0
for line in "${lines[@]}"; do
    read -r -a words <<< "$line"
    label="${words[0]}"; sets=(--set kParamWet=100)
    for w in "${words[@]:1}"; do sets+=(--set "$w"); done
    for eng in ref rep-high; do
        [ "$eng" = rep-high ] && [ "$ours" = 0 ] && continue
        tag=ref; [ "$eng" = rep-high ] && tag=ours
        redo_now=0; [ "$eng" = rep-high ] && redo_now=$redo
        : > "$dir/$label-$tag.csv"
        rho=""
        for db in $levels; do
            vol=$(awk -v d="$db" 'BEGIN { printf "%.6f", 10 ^ (d / 20.0) / 1.4185 }')
            amp=$(awk -v v="$vol" 'BEGIN { printf "%.6f", v * 1.4185 }')
            name="$label-$db"
            capture "$name" "$vol" "${sets[@]}"
            if [ -z "$rho" ]; then
                rho=$(python3 "$root/scripts/serum-sine-harmonics.py" "$dir/$eng/dry.wav" "$dir/$eng/$name.wav" --f0 "$f0" --start 0.4 --end 1.3 --min-amp 0 --amp "$amp" --angles | sed -n '1p' | sed 's/.*ang=//')
            fi
            python3 "$root/scripts/serum-sine-harmonics.py" "$dir/$eng/dry.wav" "$dir/$eng/$name.wav" --f0 "$f0" --start 0.4 --end 1.3 --min-amp 0 --amp "$amp" --harmonics "$nh" --rho-deg "$rho" --csv "$dir/tmp.csv" > /dev/null
            tail -n +2 "$dir/tmp.csv" | awk -F, '$1 >= 0.9' >> "$dir/$label-$tag.csv"
        done
        sed -i '' '1i\
t,A,k,re,im
' "$dir/$label-$tag.csv"
        echo "$tag $label: levels=$(echo $levels | wc -w | tr -d ' ') small-signal rotation=$rho deg"
    done
done
rm -f "$dir/tmp.csv"
