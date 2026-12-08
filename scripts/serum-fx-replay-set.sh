#!/usr/bin/env bash
# SynthyBoy - replay several dry captures through one imported FX slot, each with its own parameter overrides.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-replay-set.sh SBPRESET SLOT OUTDIR ITEM... [-- extra synthyboy_fx_replay arguments]
#   ITEM = NAME:DRY.wav:module.key=value,module.key=value (the override list may be empty); the replay of every item is written to OUTDIR/NAME.wav.
#   An ITEM may also be a path of a file with one ITEM per line (prefix @). The content directory next to SBPRESET is passed when it exists.
#   Quiet; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 4 ]; then sed -n '2,8p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
sb="$1"; slot="$2"; out="$3"; shift 3
items=(); extra=()
while [ $# -gt 0 ]; do
    if [ "$1" = "--" ]; then shift; extra=("$@"); break; fi
    case "$1" in
        @*) while IFS= read -r l; do case "$l" in ''|'#'*) ;; *) items+=("$l") ;; esac; done < "${1#@}" ;;
        *) items+=("$1") ;;
    esac
    shift
done
mkdir -p "$out"
content=()
[ -d "$(dirname "$sb")/content" ] && content=(--content-dir "$(dirname "$sb")/content")
for it in "${items[@]}"; do
    name="${it%%:*}"; rest="${it#*:}"; dry="${rest%%:*}"; over="${rest#*:}"
    rm -f "$out/$name.wav"; ov=()
    IFS=',' read -r -a ov <<< "$over"
    "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$sb" "$slot" "$dry" "$out/$name.wav" --bpm 120 ${content[@]+"${content[@]}"} ${extra[@]+"${extra[@]}"} ${ov[@]+"${ov[@]}"} > /dev/null
done
echo "replayed ${#items[@]} items into $out"
