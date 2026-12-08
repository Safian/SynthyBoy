#!/usr/bin/env bash
# SynthyBoy - re-capture source presets and find which stored captures play a convolution impulse at the wrong time scale (a race of the reference runner).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-capture-check.sh PRESET_DIR REF_DIR [--only SUBSTRING] [--tmp DIR] [--tries N] [--model DIR] [--fix] [--notes SPEC] [--duration SEC]
#   For every PRESET_DIR/NAME.SerumPreset (NAME containing SUBSTRING) that has REF_DIR/NAME.wav: captures it N times (default 1; note script and length from
#   REF_DIR/NAME.json when present, else --notes / --duration) one after the other into DIR (default: a temporary directory) and groups the results by content. The runner loads
#   the plug-in state before it prepares the plug-in, so the convolution impulse is sometimes made at the wrong rate (two outputs exist, in about half of the runs under machine
#   load). Prints per preset the number of distinct outputs and whether the stored capture equals the most frequent one. --model DIR names rendered WAVs NAME.wav of our engine for
#   the same input: with several outputs the one with the lowest spectrum error against it is chosen as the right one (the instrument resamples the impulse to the host rate),
#   without --model the most frequent one. --fix replaces a differing stored capture (WAV and JSON) by the chosen output and stores one for a preset that has none. Needs SERUM_REFERENCE_RUNNER and, for --model,
#   scripts/serum-fx-probe.py compare. Exit 0 when every stored capture equals the chosen output, 1 otherwise.
set -u
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,13p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
pdir="$1"; rdir="$2"; shift 2
only=""; tmp=""; notes="48:64:0.1:0.5,60:96:0.7:0.65,64:84:0.7:0.65,67:112:1.2:0.45,72:76:1.9:0.3"; dur=4; fix=0; tries=1; model=""
while [ $# -gt 0 ]; do
    case "$1" in
        --only) only="$2"; shift 2 ;;
        --tmp) tmp="$2"; shift 2 ;;
        --tries) tries="$2"; shift 2 ;;
        --model) model="$2"; shift 2 ;;
        --notes) notes="$2"; shift 2 ;;
        --duration) dur="$2"; shift 2 ;;
        --fix) fix=1; shift ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
runner="${SERUM_REFERENCE_RUNNER:?}"
[ -n "$tmp" ] || tmp="$(mktemp -d)"
mkdir -p "$tmp"
same=0; diff=0
for p in "$pdir"/*.SerumPreset; do
    name="$(basename "$p" .SerumPreset)"
    case "$name" in *"$only"*) ;; *) continue ;; esac
    [ -f "$rdir/$name.wav" ] || [ "$fix" = 1 ] || continue   # with --fix a preset without a stored capture is captured and stored
    n="$notes"; l="$dur"
    if [ -f "$rdir/$name.json" ]; then
        n="$(jq -r '[.noteScript[] | "\(.note):\(.velocity):\(.start):\(.hold)"] | join(",")' "$rdir/$name.json")"
        l="$(jq -r '.length' "$rdir/$name.json")"
    fi
    variants=(); counts=(); vjson=()
    for t in $(seq 1 "$tries"); do
        rm -f "$tmp/$name.try.wav"
        "$runner" --preset "$p" --out "$tmp/$name.try.wav" --id "$name" --notes "$n" --length "$l" --timeout 45 > /dev/null 2>&1 || { echo "runner failed: $name" >&2; continue; }
        found=-1
        for i in "${!variants[@]}"; do
            if cmp -s "$tmp/$name.try.wav" "${variants[$i]}"; then found=$i; break; fi
        done
        if [ "$found" -ge 0 ]; then
            counts[$found]=$((counts[$found] + 1))
        else
            k=${#variants[@]}
            cp "$tmp/$name.try.wav" "$tmp/$name.v$k.wav"; [ -f "$tmp/$name.json" ] && cp "$tmp/$name.json" "$tmp/$name.v$k.json"
            variants+=("$tmp/$name.v$k.wav"); counts+=(1)
        fi
    done
    [ ${#variants[@]} -gt 0 ] || { diff=$((diff + 1)); continue; }
    best=0
    if [ ${#variants[@]} -gt 1 ] && [ -n "$model" ] && [ -f "$model/$name.wav" ]; then
        bs=999999
        for i in "${!variants[@]}"; do
            s="$(python3 "$root/scripts/serum-fx-probe.py" compare "${variants[$i]}" "$model/$name.wav" | grep spectrum_db | tr -dc '0-9.')"
            if awk -v a="$s" -v b="$bs" 'BEGIN{exit !(a<b)}'; then bs="$s"; best=$i; fi
        done
    else
        for i in "${!counts[@]}"; do [ "${counts[$i]}" -gt "${counts[$best]}" ] && best=$i; done
    fi
    if [ -f "$rdir/$name.wav" ] && cmp -s "${variants[$best]}" "$rdir/$name.wav"; then
        same=$((same + 1)); echo "same       $name (outputs ${#variants[@]}, counts ${counts[*]})"
    else
        diff=$((diff + 1)); echo "DIFFERENT  $name (outputs ${#variants[@]}, counts ${counts[*]}, chosen $best)"
        if [ "$fix" = 1 ]; then
            cp "${variants[$best]}" "$rdir/$name.wav"
            [ -f "${variants[$best]%.wav}.json" ] && cp "${variants[$best]%.wav}.json" "$rdir/$name.json"
        fi
    fi
done
echo "same $same, different $diff"
[ "$diff" -eq 0 ]
