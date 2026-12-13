#!/usr/bin/env bash
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Usage: scripts/core-test.sh [--cmake-target] TARGET... [-- CTEST_REGEX]
#   Builds the named test targets of the dev preset through the build slot (once, -j4), then runs only the ctest entries whose name matches
#   CTEST_REGEX (default: the targets' own names joined with |). Quiet on success: the ctest summary lines only; the failing detail on error. Exit 0 / 1.
#   Example: scripts/core-test.sh synthyboy_test_preset_swap synthyboy_test_param_snapshot
set -u
if [ "${1:-}" = "--help" ] || [ $# -eq 0 ]; then sed -n '2,6p' "$0"; exit 0; fi
root="$(cd "$(dirname "$0")/.." && pwd)"
targets=()
while [ $# -gt 0 ] && [ "$1" != "--" ]; do targets+=("$1"); shift; done
[ "${1:-}" = "--" ] && shift
regex="${1:-$(IFS='|'; echo "${targets[*]}")}"
cd "$root" || exit 1
[ -d build-dev ] || cmake --preset dev > /dev/null || exit 1
log="$(mktemp)"
slot="${BUILDSLOT:-$root/../.hw-local/tools/buildslot.sh}"   # a build slot when the machine has one
[ -f "$slot" ] || slot=
if ! ${slot:+bash "$slot"} cmake --build --preset dev -j4 --target "${targets[@]}" > "$log" 2>&1; then
    grep -E "error|FAILED|undefined" "$log" | head -40
    exit 1
fi
ctest --preset quick -R "$regex" 2>&1 | grep -vE "^(Test project|$)" 
exit "${PIPESTATUS[0]}"
