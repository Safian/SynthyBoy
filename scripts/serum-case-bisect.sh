#!/usr/bin/env bash
# SynthyBoy - run a parity manifest with the core/ and tools/ sources of several commits, one render build per commit.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/serum-case-bisect.sh MANIFEST OUTDIR COMMIT... [--cohort holdout|calibration] [--tier high|low|both] [--run CMD]
#   For every COMMIT: `git checkout COMMIT -- core tools`, rebuild synthyboy_serum_import and synthyboy_ref_render through the build slot,
#   run scripts/serum-parity.py on MANIFEST into OUTDIR/<short sha> and print the CONTINUITY lines, or with --run run CMD (env SHA = short sha) instead,
#   then restore core and tools from HEAD.
#   Needs SERUM_ROOT and SERUM_REFERENCE_RUNNER in the environment. The working tree must be clean. Exit 0 / 1.
set -eu
if [ "${1:-}" = "--help" ] || [ $# -lt 3 ]; then sed -n "2,10p" "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"; cd "$root"
manifest="$1"; out="$2"; shift 2
commits=(); extra=(); runcmd=""
while [ $# -gt 0 ]; do
    case "$1" in
        --cohort|--tier) extra+=("$1" "$2"); shift 2 ;;
        --run) runcmd="$2"; shift 2 ;;
        *) commits+=("$1"); shift ;;
    esac
done
[ -z "$(git status --porcelain)" ] || { echo "working tree not clean" >&2; exit 1; }
restore() { git checkout HEAD -- core tools; }
trap restore EXIT
for c in "${commits[@]}"; do
    sha="$(git rev-parse --short "$c")"
    git checkout "$c" -- core tools
    bash /Users/szabi/Documents/Projects/Safian/.hw-local/tools/buildslot.sh cmake --build --preset dev -j4 --target synthyboy_serum_import synthyboy_ref_render > "$out.build-$sha.log" 2>&1 || { echo "build failed at $sha, see $out.build-$sha.log" >&2; exit 1; }
    echo "== $sha"
    if [ -n "$runcmd" ]; then SHA="$sha" bash -c "$runcmd" 2>&1 | tail -n 40; continue; fi
    python3 scripts/serum-parity.py "$manifest" --out "$out/$sha" --importer build-dev/tools/serum-import/synthyboy_serum_import \
        --native build-dev/tools/preset-render/synthyboy_ref_render --reference-runner "$SERUM_REFERENCE_RUNNER" --serum-root "$SERUM_ROOT" --preset-root "$SERUM_ROOT/Presets/Factory" "${extra[@]}" 2>&1 | grep -E "CONTINUITY" || true
done
