#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Write measured streams of integers (one per line) as C++ header tables.

Usage: scripts/serum-stream-to-header.py STREAM.txt OUT.h --name kName --doc "one line of what the tables are" [--first N] [--per-line 16]
                                          [--rows-name kRows --row ROW.txt ...]
  STREAM.txt becomes `inline constexpr uint16_t kName[kNameCount]` (--first N puts the values before the first line of STREAM.txt in front, e.g. the value in force
  before the first measured step). With --rows-name and one or more --row files (all of the same length) a second table `kRows[count][length]` follows, one row per
  file, with `kRowsCount` and `kRowsLength`. The tables are in namespace synthyboy::synth, with the licence header. Exit 0 / 1.
"""
import argparse
import sys
from pathlib import Path


def lines_of(vals, per_line, indent):
    return [indent + ", ".join(str(v) for v in vals[i:i + per_line]) + "," for i in range(0, len(vals), per_line)]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("stream", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--name", required=True)
    ap.add_argument("--doc", required=True)
    ap.add_argument("--first", type=int, action="append", default=[])
    ap.add_argument("--per-line", type=int, default=16)
    ap.add_argument("--rows-name")
    ap.add_argument("--row", type=Path, action="append", default=[])
    a = ap.parse_args()
    vals = a.first + [int(float(x)) for x in a.stream.read_text().split()]
    text = (
        "// SynthyBoy - engine: " + a.doc.split("\n")[0] + "\n"
        "// Copyright (C) 2026 Safian Szabolcs\n"
        "// SPDX-License-Identifier: AGPL-3.0-or-later\n"
        "#pragma once\n\n#include <cstdint>\n\nnamespace synthyboy\n{\nnamespace synth\n{\n"
        f"/** {a.doc} */\n"
        f"inline constexpr int {a.name}Count = {len(vals)};\n"
        f"inline constexpr uint16_t {a.name}[{a.name}Count] = {{\n" + "\n".join(lines_of(vals, a.per_line, "    ")) + "\n};\n")
    if a.rows_name:
        rows = [[int(float(x)) for x in p.read_text().split()] for p in a.row]
        length = len(rows[0])
        if any(len(r) != length for r in rows):
            print("the rows differ in length", file=sys.stderr)
            return 1
        text += (f"inline constexpr int {a.rows_name}Count = {len(rows)}, {a.rows_name}Length = {length};\n"
                 f"inline constexpr uint16_t {a.rows_name}[{a.rows_name}Count][{a.rows_name}Length] = {{\n")
        for r in rows:
            text += "    {\n" + "\n".join(lines_of(r, a.per_line, "        ")) + "\n    },\n"
        text += "};\n"
    text += "} // namespace synth\n} // namespace synthyboy\n"
    a.out.write_text(text)
    print(f"{a.out}: {len(vals)} values" + (f", {len(rows)} rows of {length}" if a.rows_name else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
