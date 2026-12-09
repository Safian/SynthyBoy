#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-warp-scan.sh OUT_DIR WARP_TYPE... [--amounts "0.25 0.5 0.75 1.0"] [--notes SCRIPT] [--duration SEC] [--menu 1|2]
#                                   [--table REL] [--pos P] [--mod-table REL] [--mod-pos P] [--mod-octave N] [--cache DIR] [--ops EXTRA_OPS]
#   Oscillator alone, warp scan: one survey-case preset (bell pad, oscillator A only), filter off, modulation off, unison 1, a wavetable
#   (default Analog/Basic Mini at position 0.667; --table / --mod-table take a path under Tables/ or an absolute WAV, which is embedded) with one warp type at each amount; the reference and the native render are scored
#   (serum-variants.py). For a warp that reads another source (_OSC, _OSC2, _SUB, _NOISE) that source is enabled at volume 0.
#   Prints one line per type: type and the spectrum error (dB) per amount, then the level error per amount. Needs SERUM_ROOT,
#   SERUM_REFERENCE_RUNNER and the built importer / render tools (build-dev).
set -euo pipefail
if [[ $# -lt 2 || $1 == --help ]]; then sed -n 4,11p "$0"; exit 0; fi
here=$(cd "$(dirname "$0")/.." && pwd)
out=$1; shift
types=()
amounts="0.25 0.5 0.75 1.0"; notes="60:100:0.1:1.0"; dur=1.5; menu=1
table="Analog/Basic Mini.wav"; pos=0.667; mtable="Analog/Basic Shapes.wav"; mpos=0; moct=0; cache="$out/cache"; extra=""
while [[ $# -gt 0 ]]; do
  case $1 in
    --amounts) amounts=$2; shift 2 ;;
    --notes) notes=$2; shift 2 ;;
    --duration) dur=$2; shift 2 ;;
    --menu) menu=$2; shift 2 ;;
    --table) table=$2; shift 2 ;;
    --pos) pos=$2; shift 2 ;;
    --mod-table) mtable=$2; shift 2 ;;
    --mod-pos) mpos=$2; shift 2 ;;
    --mod-octave) moct=$2; shift 2 ;;
    --cache) cache=$2; shift 2 ;;
    --ops) extra=$2; shift 2 ;;
    *) types+=("$1"); shift ;;
  esac
done
case $menu in 1) wm=kParamWarpMenu; wa=kParamWarp ;; 2) wm=kParamWarpMenu2; wa=kParamWarp2 ;; *) echo "menu 1|2"; exit 1 ;; esac
tab() { if [[ $2 == /* ]]; then echo "embed:$1=$2"; else echo "table:$1=$2"; fi; }
mkdir -p "$out"
for t in "${types[@]}"; do
  base="off:osc1;off:osc2;off:noise;off:sub;nofilter0;nomod;unison:1;set:Oscillator0.kParamOctave=0;$(tab 0 "$table");set:Oscillator0/WTOsc0.kParamTablePos=$pos;set:Oscillator0/WTOsc0.$wm=\"$t\""
  case $t in
    *_OSC|*_OSC2)
      mo=1; [[ $t == *_OSC2 ]] && mo=2
      base+=";$(tab $mo "$mtable");set:Oscillator$mo/WTOsc$mo.kParamTablePos=$mpos;set:Oscillator$mo.kParamEnable=1;set:Oscillator$mo/WTOsc$mo.kParamRandomPhase=0;set:Oscillator$mo/WTOsc$mo.kParamInitialPhase=0;set:Oscillator$mo.kParamVolume=0;set:Oscillator$mo.kParamOctave=$moct" ;;
    *_SUB) base+=";set:Oscillator4.kParamEnable=1;set:Oscillator4.kParamVolume=0" ;;
    *_NOISE) base+=";set:Oscillator3.kParamEnable=1;set:Oscillator3.kParamVolume=0" ;;
  esac
  [[ -n $extra ]] && base+=";$extra"
  vs=()
  for a in $amounts; do vs+=("a$(echo "$a" | tr -d '.')=$base;set:Oscillator0/WTOsc0.$wa=$a"); done
  res=$(python3 "$here/scripts/serum-variants.py" s08-bl-ambient-ice-cave-bell-pad "$out/$t" --manifest "$here/tools/preset-render/serum-factory-survey.json" \
        --cache "$cache" --notes "$notes" --duration "$dur" "${vs[@]}" 2>&1) || true
  spec=$(echo "$res" | sed -n 's/.*spec= *\([-0-9.]*\).*/\1/p' | paste -sd' ' -)
  lvl=$(echo "$res" | sed -n 's/.*lvl= *\([-+0-9.]*\).*/\1/p' | paste -sd' ' -)
  echo "$t amounts[$amounts] spec[$spec] lvl[$lvl]"
done
