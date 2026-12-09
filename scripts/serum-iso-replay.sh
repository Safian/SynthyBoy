#!/usr/bin/env bash
# SynthyBoy - replay the input capture of isolated single-module probes through the imported module and score it against the source capture of the module.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-iso-replay.sh PROBE_DIR OUT_DIR NAME... [--slot N] [--in-suffix -in] [--set module.key=value ...]
#   PROBE_DIR holds NAME.SerumPreset (the probe with the module on) and ref/NAME.wav (its source capture) and ref/NAME-in.wav (the capture with the module off = the input). Each NAME is imported
#   (needs SERUM_ROOT), the slot (default 1) is replayed with the input into OUT_DIR/NAME.wav, and one line per NAME is printed: spectrum / envelope / level / side-mid difference
#   (ours - source, dB) and the source and our level change of the module (dB, output minus input). The --set overrides are passed to synthyboy_fx_replay. --reuse-import keeps the import of an earlier call of the same OUT_DIR (a module without content files). Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; out="$2"; shift 2
names=(); slot=1; suffix="-in"; sets=(); reuse=0
while [ $# -gt 0 ]; do
    case "$1" in
        --slot) slot="$2"; shift 2 ;;
        --in-suffix) suffix="$2"; shift 2 ;;
        --reuse-import) reuse=1; shift ;;
        --set) sets+=("$2"); shift 2 ;;
        *) names+=("$1"); shift ;;
    esac
done
mkdir -p "$out"
for n in "${names[@]}"; do
    imp="$out/imp-$n"
    if [ "$reuse" = 1 ] && ls "$imp"/*.sbpreset > /dev/null 2>&1; then :; else rm -rf "$imp"; mkdir -p "$imp"
    "$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$dir/$n.SerumPreset" --out "$imp" --content-dir "$imp/content" --serum-root "${SERUM_ROOT:?}" > /dev/null
    fi
    sb="$(ls "$imp"/*.sbpreset | head -1)"
    in="$dir/ref/$n$suffix.wav"
    [ -f "$in" ] || in="$dir/ref/${n%%-*}-${n#*-}$suffix.wav"
    [ ! -e "$out/$n.wav" ] || rm -f -- "$out/$n.wav"   # the replay refuses to overwrite an existing output
    "${SERUM_FX_REPLAY:-$root/build-dev/tools/preset-render/synthyboy_fx_replay}" "$sb" "$slot" "$in" "$out/$n.wav" --bpm 120 --content-dir "$imp/content" ${sets[@]+"${sets[@]}"} > /dev/null
    cmp="$(python3 "$root/scripts/serum-fx-probe.py" compare "$dir/ref/$n.wav" "$out/$n.wav" | grep -E "spectrum_db|envelope_db|level_delta|side_mid_delta" | tr -d ' \n"')"
    ls_src="$(python3 "$root/scripts/serum-fx-probe.py" stereo-stats "$in" "$dir/ref/$n.wav" "$out/$n.wav" --start 0.5 --end 1.8 | tail -n 3 | sed "s/  */ /g" | tr "\n" "|")"
    rm -rf "$imp/content"   # the per-case content copy is not kept
    printf '%-14s %s %s\n' "$n" "$cmp" "$ls_src"
done
