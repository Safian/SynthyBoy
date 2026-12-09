#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Merge start-draw captures (drawsTAG.json of the draw probe) into a table by note serial and held-note count.

Usage: scripts/serum-draw-table.py --run SIZES=DRAWS.json [--run ...] [--max-serial 11] [--max-held 3] [--name kName] [--check]
  SIZES is the group sizes of the phrase of the capture (scripts/serum-phrase.py --sizes), which fixes the number of held notes at every serial.
  DRAWS.json has per setup `oNuU` rows with L and R draws (Q0.16 turns). The table has, per (held, serial): `common` (the right lane, the draw of one voice
  and of the right voice of two) and `lane[osc]` (the left lane of unison 2, oscillators 0..2). Duplicated entries are averaged as turns; the largest
  spread between duplicates is printed. --check prints the coverage and the spread only. Otherwise prints a C++ initializer.
"""
import argparse
import json
import math
import sys


def held_of(sizes):
    out = []
    for size in sizes:
        out.extend(range(size))
    return out


def circ_mean(values):
    x = sum(math.cos(2 * math.pi * v / 65536) for v in values)
    y = sum(math.sin(2 * math.pi * v / 65536) for v in values)
    return int(round(math.atan2(y, x) / (2 * math.pi) * 65536)) % 65536


def spread(values):
    m = circ_mean(values)
    return max(min((v - m) % 65536, (m - v) % 65536) for v in values)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--run", action="append", required=True)
    ap.add_argument("--max-serial", type=int, default=11)
    ap.add_argument("--max-held", type=int, default=3)
    ap.add_argument("--name", default="kHeldDraws")
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    cells = {}   # (kind, held, serial) -> [values]
    for spec in a.run:
        sizes, _, path = spec.partition("=")
        held = held_of([int(x) for x in sizes.split(",")])
        for key, rows in json.load(open(path)).items():
            osc = int(key.split(":")[1][1])
            for serial, row in enumerate(rows):
                if serial > a.max_serial or serial >= len(held) or held[serial] > a.max_held:
                    continue
                h = held[serial]
                cells.setdefault(("common", h, serial), []).append(row["R"])
                if key.split(":")[1].endswith("u2"):
                    cells.setdefault((f"lane{osc}", h, serial), []).append(row["L"])
    worst = max((spread(v), k) for k, v in cells.items() if len(v) > 1)
    missing = [(h, s) for h in range(a.max_held + 1) for s in range(h, a.max_serial + 1) if ("common", h, s) not in cells]
    if a.check:
        print(f"cells {len(cells)}, largest duplicate spread {worst[0]} (= {worst[0] / 65536:.4f} turn) at {worst[1]}, missing (held, serial): {missing}")
        return 0
    print(f"// {a.name}: [held][serial], serial 0..{a.max_serial}; entries with serial < held do not occur (0)")
    for kind in ["common", "lane0", "lane1", "lane2"]:
        print(f"const uint16_t {a.name}_{kind}[{a.max_held + 1}][{a.max_serial + 1}] = {{")
        for h in range(a.max_held + 1):
            row = [circ_mean(cells[(kind, h, s)]) if (kind, h, s) in cells else 0 for s in range(a.max_serial + 1)]
            print("    { " + ", ".join(f"{v:5d}" for v in row) + " },")
        print("};")
    return 0


if __name__ == "__main__":
    sys.exit(main())
