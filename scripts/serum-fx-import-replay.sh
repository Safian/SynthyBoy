#!/usr/bin/env bash
# SynthyBoy - import every probe preset of a directory and replay a dry capture through the imported FX slot of each.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-fx-import-replay.sh DIR DRY.wav [--slot N] [--only SUBSTRING] [--out SUBDIR] [-- module.key=value ...]
#   For every DIR/NAME.SerumPreset (NAME containing SUBSTRING): import into DIR/imp/NAME, replay DRY.wav through FX instance slot N (default 1)
#   with the optional overrides and write DIR/SUBDIR/NAME.wav (SUBDIR default rep). Needs SERUM_ROOT. Quiet: one summary line; exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 2 ]; then sed -n '2,7p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
dir="$1"; dry="$2"; shift 2
slot=1; only=""; sub=rep; over=()
while [ $# -gt 0 ]; do
    case "$1" in
        --slot) slot="$2"; shift 2 ;;
        --only) only="$2"; shift 2 ;;
        --out) sub="$2"; shift 2 ;;
        --) shift; over=("$@"); break ;;
        *) echo "unknown argument $1" >&2; exit 1 ;;
    esac
done
mkdir -p "$dir/$sub"
n=0
for p in "$dir"/*.SerumPreset; do
    name="$(basename "$p" .SerumPreset)"
    case "$name" in *"$only"*) ;; *) continue ;; esac
    imp="$dir/imp/$name"; mkdir -p "$imp"
    "$root/build-dev/tools/serum-import/synthyboy_serum_import" --in "$p" --out "$imp" --content-dir "$imp/content" --report --serum-root "${SERUM_ROOT:?}" > /dev/null
    rm -f "$dir/$sub/$name.wav"
    "$root/build-dev/tools/preset-render/synthyboy_fx_replay" "$imp/$name.sbpreset" "$slot" "$dry" "$dir/$sub/$name.wav" --bpm 120 --content-dir "$imp/content" ${over[@]+"${over[@]}"} > /dev/null 2>&1 || { echo "skipped $name (replay failed)" >&2; continue; }
    n=$((n + 1))
done
echo "replayed $n probes into $dir/$sub"
