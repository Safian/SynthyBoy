#!/bin/sh
# Builds and runs the acceptance test of content_undo_ring.h (no CMake needed), also under ThreadSanitizer, and checks what the header must not contain.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
# Exit 0 = all checks pass.
set -e
cd "$(dirname "$0")/.."
h=content_undo_ring.h
[ -f "$h" ] || { echo "FAIL: shell-mpc/$h does not exist"; exit 1; }
out="${TMPDIR:-/tmp}/synthyboy_content_undo_ring_host.$$"
trap 'rm -f "$out"' EXIT INT TERM
# Include only the header in a translation unit, checking its self-contained includes without treating #pragma once as a main-file warning.
printf '#include "%s"\n' "$h" | c++ -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror -I . -fsyntax-only -x c++ -
c++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -I . tests/content_undo_ring_host.cpp -o "$out" -lpthread
"$out"
c++ -std=c++17 -O1 -g -fsanitize=thread -I . tests/content_undo_ring_host.cpp -o "$out" -lpthread
"$out"
# what the header must not do: no project includes, no lock of its own, no heap containers, no logging
bad=0
for pat in '#include "' 'std::mutex' 'lock_guard' 'std::vector' 'std::deque' 'std::map' 'malloc' 'new ' 'printf' 'MPCKIT_LOG' 'synthyboy::'; do
    if grep -n -F -- "$pat" "$h"; then echo "FAIL: $h contains forbidden text: $pat"; bad=1; fi
done
grep -q '^#pragma once' "$h" || { echo "FAIL: $h has no #pragma once"; bad=1; }
grep -q 'namespace synthyboy_mpc' "$h" || { echo "FAIL: $h does not open namespace synthyboy_mpc"; bad=1; }
[ "$bad" = 0 ] || exit 1
echo "run_content_undo_ring_test: PASS"
