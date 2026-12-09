#!/usr/bin/env bash
# SynthyBoy - the defaults of the source FX units: each unit type with every parameter absent (only Enable stored) against ours, and one parameter set explicitly against the same absent state.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-default-scan.sh OUTDIR bare UNIT... [--notes N] [--duration S]
#        scripts/serum-fx-default-scan.sh OUTDIR param UNIT kParamX=V [kParamY=W ...] [--together] [--notes N] [--duration S] [--tag T]
#   bare : per UNIT (FXReverb, ...) a factory preset that is not of the survey or holdout manifests is the template (serum-fx-probe.py find-unit); the unit alone behind the clean probe oscillator
#          with only kParamEnable stored (make-clean --bare), captured on the source runner and rendered by ours, one score line per unit: ours against the source with every default absent.
#   param: the same unit with the given parameters stored (one capture per kParamX=V; a value with k is a text), compared with the bare capture of the source (compare-wavs.py): `identical` means V
#          is the source default of that parameter (the runner is deterministic), otherwise the level / spectrum difference is printed. --tag T adds the settings of a second, fixed
#          parameter set to every capture: "kParamType=kVintage" makes the check for that type (the bare reference of the same tag is captured too).
#          --together stores all the given parameters in ONE capture (name UNIT-all): `identical` then means every one of them is the default.
#   state: no audio: the unit with the given parameters is loaded into the instrument and its own saved state is read back (scripts/serum-state-defaults.py): one line per parameter,
#          `default` when the value given is the source default (the instrument drops it), `kept` when it is not. Usage: OUTDIR state UNIT kParamX=V ... [--tag T]
#   Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Captures are reused by name (delete OUTDIR/ref/NAME.* to repeat). Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,17p' "$0";[ "${1:-}" = "--help" ] && exit 0 || exit 1; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; mode="$2"; shift 2
notes="60:100:0:1.5"; dur=3.5; units=(); sets=(); fixed=(); together=0; skip=""
while [ $# -gt 0 ]; do
    case "$1" in
        --notes) notes="$2"; shift 2 ;;
        --duration) dur="$2"; shift 2 ;;
        --tag) fixed+=(--set "$2"); shift 2 ;;
        --together) together=1; shift ;;
        --skip) skip="$2"; shift 2 ;;
        kParam*=*) sets+=("$1"); shift ;;
        *) units+=("$1"); shift ;;
    esac
done
cmp="$(dirname "$SERUM_REFERENCE_RUNNER")/../compare-wavs.py"
mkdir -p "$dir"
probe() { # UNIT NAME [--set ...]
    local unit="$1" name="$2" row preset rack slot
    shift 2
    if [ -f "$dir/ref/$name.wav" ] && [ -f "$dir/rep-high/$name.wav" ]; then return 0; fi
    row="$(python3 "$root/scripts/serum-fx-probe.py" find-unit "$unit" | head -1)"
    preset="$SERUM_ROOT/Presets/Factory/$(printf '%s' "$row" | cut -f1)"; rack="$(printf '%s' "$row" | cut -f2)"; slot="$(printf '%s' "$row" | cut -f3)"
    "$root/scripts/serum-fx-unit-probe.sh" "$preset" "$dir" "$name" "$rack" "$slot" "$notes" "$dur" --clean --sustain --bare "$@" > /dev/null
}
case "$mode" in
    bare)
        for u in "${units[@]}"; do
            btag=""; for f in ${fixed[@]+"${fixed[@]}"}; do [ "$f" = "--set" ] || btag="$btag-${f/=/-}"; done
            probe "$u" "$u$btag-bare" ${fixed[@]+"${fixed[@]}"}
            printf '%s ' "$u"
            python3 "$root/scripts/serum-fx-probe.py" rescore "$dir" --only "$u$btag-bare" --notes "$notes" --duration "$dur" | tail -1
        done ;;
    param)
        u="${units[0]}"
        tag=""
        for f in ${fixed[@]+"${fixed[@]}"}; do [ "$f" = "--set" ] || tag="-${f/=/-}"; done
        probe "$u" "$u$tag-bare" ${fixed[@]+"${fixed[@]}"}
        if [ "$together" = 1 ]; then
            args=(); for kv in "${sets[@]}"; do args+=(--set "$kv"); done
            n="$u$tag-all"
            probe "$u" "$n" ${fixed[@]+"${fixed[@]}"} "${args[@]}"
            printf '%s all (%s): ' "$tag" "${#sets[@]}"
            python3 "$cmp" "$dir/ref/$u$tag-bare.wav" "$dir/ref/$n.wav" | tail -1
            exit 0
        fi
        for kv in "${sets[@]}"; do
            n="$u$tag-${kv/=/-}"
            probe "$u" "$n" ${fixed[@]+"${fixed[@]}"} --set "$kv"
            printf '%s%s: ' "$tag" "$kv"
            python3 "$cmp" "$dir/ref/$u$tag-bare.wav" "$dir/ref/$n.wav" | tail -1
        done ;;
    state)
        u="${units[0]}"
        row="$(python3 "$root/scripts/serum-fx-probe.py" find-unit "$u" | head -1)"
        preset="$SERUM_ROOT/Presets/Factory/$(printf '%s' "$row" | cut -f1)"; rack="$(printf '%s' "$row" | cut -f2)"; slot="$(printf '%s' "$row" | cut -f3)"
        args=(); for kv in "${sets[@]}"; do args+=(--set "$kv"); done
        mkdir -p "$dir/state"
        python3 "$root/scripts/serum-fx-probe.py" make-clean --template "$preset" --rack "$rack" --only-slot "$slot" --bare ${fixed[@]+"${fixed[@]}"} "${args[@]}" --out "$dir/state/probe.SerumPreset" > /dev/null
        "$SERUM_REFERENCE_RUNNER" --probe --preset "$dir/state/probe.SerumPreset" --dump-state "$dir/state/probe" > /dev/null 2>&1
        python3 "$root/scripts/serum-state-defaults.py" "$dir/state/probe.SerumPreset" "$dir/state/probe.afterset" ;;
    grid)
        # OUTDIR grid UNIT kParamX FROM TO STEP: the state mode over a range of values of one parameter; prints the values the instrument drops (the default)
        u="${units[0]}"; p="${units[1]}"; from="${units[2]}"; to="${units[3]}"; step="${units[4]}"
        tagargs=(); i=1; while [ "$i" -lt "${#fixed[@]}" ]; do tagargs+=(--tag "${fixed[$i]}"); i=$((i + 2)); done
        for v in $(seq "$from" "$step" "$to"); do
            if "$0" "$dir" state "$u" "$p=$v" ${tagargs[@]+"${tagargs[@]}"} 2>/dev/null | grep -q " default"; then echo "$p=$v"; fi
        done ;;
    fit)
        # OUTDIR fit UNIT kParamX FROM TO STEP [--tag T]: audio search for a default that has no round value: the capture with kParamX=v against the bare capture (same tags) for each v of
        # the range; prints `v spectrum_db` sorted, the smallest first (identical = the default). Tags put the unit into a state where the parameter is audible.
        u="${units[0]}"; p="${units[1]}"; from="${units[2]}"; to="${units[3]}"; step="${units[4]}"
        tagargs=(); i=1; while [ "$i" -lt "${#fixed[@]}" ]; do tagargs+=(--tag "${fixed[$i]}"); i=$((i + 2)); done
        for v in $(seq "$from" "$step" "$to"); do
            r="$("$0" "$dir" param "$u" "$p=$v" ${tagargs[@]+"${tagargs[@]}"} --notes "$notes" --duration "$dur" 2>/dev/null | tail -1)"
            case "$r" in *identical*) echo "$v 0.000 identical" ;; *) echo "$v $(printf '%s' "$r" | sed -n 's/.*spectrum_db \([0-9.]*\).*/\1/p')" ;; esac
        done | sort -k2 -g | head -4 ;;
    names)
        # OUTDIR names UNIT [--tag T] [--skip kParamA,kParamB]: every parameter name the unit stores in the factory presets, the state mode over a grid of values for all of them at once;
        # prints `kParamX=V` for each value the instrument drops (the default); a parameter missing from the output has no default on the grid
        u="${units[0]}"
        tagargs=(); i=1; while [ "$i" -lt "${#fixed[@]}" ]; do tagargs+=(--tag "${fixed[$i]}"); i=$((i + 2)); done
        plist=($(python3 "$root/scripts/serum-fx-param-values.py" --serum-root "$SERUM_ROOT" "$u" NAMES | sed 's/^[^:]*: //' | tr ',' '\n' | sed 's/^ *//; s/ x[0-9]*$//' | grep -v -x -f <(printf "%s\n" kParamEnable ${skip//,/ }) || true))
        for v in 0 0.5 1 2 3 4 5 6 8 10 12 12.5 15 20 25 30 40 50 60 70 75 80 90 100 -100 -50 -25 -12 -6 -3 -1 1000 20000 440 2; do
            sets=(); for p in "${plist[@]}"; do sets+=("$p=$v"); done
            "$0" "$dir" state "$u" "${sets[@]}" ${tagargs[@]+"${tagargs[@]}"} 2>/dev/null | grep " default" | cut -d' ' -f1 | sed "s/\$/=$v/" || true
        done ;;
    *) echo "mode is bare, param, state, grid or names" >&2; exit 1 ;;
esac
