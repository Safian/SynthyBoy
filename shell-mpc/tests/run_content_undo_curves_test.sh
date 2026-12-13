#!/bin/sh
# Builds and runs the acceptance test of content_undo_curves.h (no CMake needed, nothing of the core is linked). Exit 0 = all checks pass.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
[ -f content_undo_curves.h ] || { echo "FAIL: shell-mpc/content_undo_curves.h does not exist"; exit 1; }
out="${TMPDIR:-/tmp}/synthyboy_content_undo_curves_host.$$"
trap 'rm -f "$out"' EXIT INT TERM
c++ -std=c++17 -Wall -Wextra -Wpedantic -Wshadow -Werror -Wno-pragma-once-outside-header -I ../core/include -fsyntax-only -x c++ content_undo_curves.h
c++ -std=c++17 -O1 -Wall -Wextra -Wpedantic -Wshadow -Werror -I . -I ../core/include tests/content_undo_curves_host.cpp -o "$out"
"$out"
echo "run_content_undo_curves_test: PASS"
