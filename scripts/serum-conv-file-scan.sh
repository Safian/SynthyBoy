#!/usr/bin/env bash
# SynthyBoy - level of the source convolution against ours for a list of library impulse files (noise through a lone Convolution, one probe per file).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-conv-file-scan.sh BASE.SerumPreset DIR FILE... [-- --set kParamX=V ...]
#   BASE is a noise probe whose FXRack0 slot 0 is the Convolution (for example round9/conv-noise/n81.SerumPreset). FILE is a path under the library Impulses directory (Factory/Long/Crisp.flac), or @LIST with one path per line.
#   For every FILE: DIR/fNN.SerumPreset (isolate --set relativePathToIR=str:FILE --set kParamSize=100 --set kParamWet=100 and the extra --set values), source capture, import and render with ours (rescore),
#   then one line per file: NN, file, spectrum / envelope / level / side-mid of ours against the source (level = ours minus source). DIR/files.txt keeps the numbering. Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n '2,9p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
base="$1"; dir="$2"; shift 2
files=(); extra=()
while [ $# -gt 0 ]; do
    if [ "$1" = "--" ]; then shift; extra=("$@"); break; fi
    case "$1" in
        @*) while IFS= read -r l; do case "$l" in ''|'#'*) ;; *) files+=("$l") ;; esac; done < "${1#@}" ;;
        *) files+=("$1") ;;
    esac
    shift
done
probe="$root/scripts/serum-fx-probe.py"
mkdir -p "$dir/ref"
sets=()
for e in ${extra[@]+"${extra[@]}"}; do sets+=(--set "$e"); done
: > "$dir/files.txt"
new=()
n=0
for f in "${files[@]}"; do
    n=$((n + 1)); id="$(printf 'f%02d' "$n")"
    python3 "$probe" isolate --preset "$base" --rack FXRack0 --in-place --only-slot 0 --set "relativePathToIR=str:$f" --set kParamSize=100 --set kParamWet=100 ${sets[@]+"${sets[@]}"} --out "$dir/$id.SerumPreset" > /dev/null
    echo "$id $f" >> "$dir/files.txt"
    new+=("$dir/$id.SerumPreset")
done
python3 "$probe" capture "${new[@]}" --out "$dir/ref" --duration 4 > /dev/null
python3 "$probe" rescore "$dir" --duration 4 > "$dir/rescore.txt"
rm -rf "$dir/rep-high"
while read -r id f; do
    echo "$id $f $(grep "^$id " "$dir/rescore.txt" | sed 's/  */ /g')"
done < "$dir/files.txt"
