#!/usr/bin/env bash
# Usage: scripts/test-sanitizers.sh [asan|tsan|all] [--regex RE] [--build-dir DIR] [--jobs N] [--dry-run] [--help]
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Builds the core tests under a sanitizer and runs the ones that only mean something there (docs/dsp-knowledge/testing.md, "Sanitizers").
#   asan   AddressSanitizer + UndefinedBehaviorSanitizer (build dir build-asan): default tests  threads | fuzz_smoke | own_fx_worker_race
#   tsan   ThreadSanitizer (build dir build-tsan): default tests  threads | own_fx_worker_race  (the two thread tests; --regex changes the selection)
#   all    both, asan first (the default)
# Only the selected test targets are built (the library and what they link), not the whole tree. Heavy: it goes through the build slot of the
# machine (.hw-local/tools/buildslot.sh) when that file exists next to the repository's group, otherwise it runs directly.
# Quiet on success: one summary line per sanitizer. On a failure the ctest output of the failing test is printed and the exit code is 1.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mode=all; regex=""; builddir=""; jobs=4; dry=0
usage() { sed -n '2,11p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }

while [ $# -gt 0 ]; do
    case "$1" in
        asan|tsan|all) mode="$1" ;;
        --regex) regex="$2"; shift ;;
        --build-dir) builddir="$2"; shift ;;
        --jobs) jobs="$2"; shift ;;
        --dry-run) dry=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown argument: $1" >&2; usage >&2; exit 2 ;;
    esac
    shift
done

slot=""
for cand in "$root/../../../.hw-local/tools/buildslot.sh" "$HOME/Documents/Projects/Safian/.hw-local/tools/buildslot.sh"; do
    [ -f "$cand" ] && { slot="$cand"; break; }
done
run() { if [ "$dry" = 1 ]; then echo "+ $*"; elif [ -n "$slot" ]; then bash "$slot" "$@"; else "$@"; fi; }

# ctest name -> executable target (the tests are synthyboy_test_<x> / synthyboy_fuzz_smoke, the target has the ctest name)
one() {
    local name="$1" flags="$2" default="$3" dir="$4"
    local re="${regex:-$default}"
    local dest="${builddir:-$root/$dir}"
    run cmake -S "$root" -B "$dest" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSYNTHYBOY_BUILD_TESTS=ON \
        -DCMAKE_CXX_FLAGS="$flags -fno-omit-frame-pointer" -DCMAKE_EXE_LINKER_FLAGS="$flags" > /dev/null
    local targets=()
    local t
    for t in $(echo "$re" | tr '|' ' '); do
        case "$t" in
            fuzz_smoke) targets+=(synthyboy_fuzz_smoke) ;;
            *) targets+=("synthyboy_test_$t") ;;
        esac
    done
    run cmake --build "$dest" -j"$jobs" --target "${targets[@]}" > /dev/null
    if [ "$dry" = 1 ]; then echo "+ ctest --test-dir $dest -R '$re' --output-on-failure"; return 0; fi
    local log; log="$(mktemp)"
    if run ctest --test-dir "$dest" -R "$re" --output-on-failure > "$log" 2>&1; then
        echo "$name: $(grep -E 'tests passed' "$log")"
        rm -f "$log"
    else
        cat "$log"; rm -f "$log"
        echo "$name: FAILED" >&2
        return 1
    fi
}

rc=0
if [ "$mode" = asan ] || [ "$mode" = all ]; then
    one asan "-fsanitize=address,undefined -fno-sanitize-recover=all" "threads|fuzz_smoke|own_fx_worker_race" build-asan || rc=1
fi
if [ "$mode" = tsan ] || [ "$mode" = all ]; then
    one tsan "-fsanitize=thread" "threads|own_fx_worker_race" build-tsan || rc=1
fi
exit "$rc"
