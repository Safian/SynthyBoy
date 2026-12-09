#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Print the values of one family of a feature census result (scripts/serum-feature-census.py --out) with their preset counts.

Usage: scripts/serum-census-query.py RESULT.json FAMILY [--prefix P] [--min N] [--unmapped]
  FAMILY is for example ModSlot.dest or FX.unit. --prefix keeps the values that start with P (`FX` for the modulation destinations on rack units), --min N the values used by at least N
  presets, --unmapped the ones the importer reported as not mapped. One line per value: `presets value mapped|unmapped`, the largest first. Exit 0, 1 when the family does not exist.
"""
import argparse
import json


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("result")
    ap.add_argument("family")
    ap.add_argument("--prefix", default="")
    ap.add_argument("--min", type=int, default=1)
    ap.add_argument("--unmapped", action="store_true")
    a = ap.parse_args()
    fam = json.load(open(a.result))["families"].get(a.family)
    if fam is None:
        return 1
    rows = [(v["presets"], k, v.get("mapped", True)) for k, v in fam.items() if k.startswith(a.prefix) and v["presets"] >= a.min and not (a.unmapped and v.get("mapped", True))]
    for n, k, m in sorted(rows, key=lambda r: (-r[0], r[1])):
        print(f"{n} {k} {'mapped' if m else 'unmapped'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
