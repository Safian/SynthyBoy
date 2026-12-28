#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""check-std-includes.py [--base REF] [--fix] [FILE..]: C++ files that use a std:: function without its header in the file itself or in a project header
of the same name (x.cpp: x.h). The device compilers do not find it through other headers. --base: only files changed since REF. --fix adds the line in
front of the first later standard header. Types like std::vector are not checked: they come with the declarations that use them. Exit 1 on a finding."""
import argparse, pathlib, re, subprocess, sys
NEED = {
    "cmath": r"std::(?:abs|fabs|sqrt|pow|exp2?|expm1|log(?:2|10|1p)?|sin|cos|tan|tanh|atan2?|sinh|cosh|floor|ceil|round|lround|fmod|hypot|isfinite|isnan|remainder|ldexp|cbrt|trunc)f?\s*\(",
    "algorithm": r"std::(?:clamp|min|max|copy|copy_n|fill|fill_n|sort|stable_sort|find_if|any_of|all_of|none_of|lower_bound|upper_bound|min_element|max_element|minmax_element|transform|reverse|rotate|swap_ranges)\s*[<(]",
    "cstring": r"std::(?:mem(?:cpy|set|cmp|move)|str(?:len|cmp|ncmp|chr|str))\s*\(",
    "array": r"std::array\s*<",
}
ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument("--base"); ap.add_argument("--fix", action="store_true"); ap.add_argument("files", nargs="*")
a = ap.parse_args()
files = a.files or subprocess.run(["git", "diff", "--name-only", "--diff-filter=d", a.base or "origin/main", "--", "core"], capture_output=True, text=True, check=True).stdout.split()
bad = 0
for f in map(pathlib.Path, files):
    if f.suffix not in (".h", ".cpp") or "tests" in f.parts:
        continue
    text = f.read_text(errors="replace")
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)
    own = f.with_suffix(".h")
    seen = text + (own.read_text(errors="replace") if f.suffix == ".cpp" and own.exists() else "")
    for h, use in NEED.items():
        if re.search(use, code) and f"#include <{h}>" not in seen:
            line = f"#include <{h}>\n"
            std = [m for m in re.finditer(r"^#include <(\w+)>\n", text, flags=re.M) if text.count("#if", 0, m.start()) == text.count("#endif", 0, m.start())]
            if a.fix and std:
                at = next((m.start() for m in std if m[1] > h), std[-1].end())
                text = text[:at] + line + text[at:]
                f.write_text(text)
            else:
                print(f"{f}: <{h}>"); bad += 1
print(f"{bad} missing", file=sys.stderr)
sys.exit(bad > 0)
