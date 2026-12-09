#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""List the source defaults the importer assumes for the FX parameters a file leaves out (the `serumDefault` column of the rule tables in core/serum-import/serum_map.cpp).

Usage: scripts/serum-fx-rule-defaults.py [--unit FXReverb] [--set]
  One line per distinct source parameter: UNIT PARAM DEFAULT, `nan` where the table has no default (our default stays). With --set the line is `kParamX=V` per unit
  (the argument form of scripts/serum-fx-default-scan.sh param); the rows of a parameter that feeds several keys print once.
  Exit 0.
"""
import argparse
import re
from pathlib import Path

TABLES = {"kChorus": "FXChorus", "kComp": "FXComp", "kDelay": "FXDelay", "kDist": "FXDistortion", "kEq": "FXEQ", "kFxFilter": "FXFilter", "kFlanger": "FXFlanger",
          "kPhaser": "FXPhaser", "kReverb": "FXReverb", "kHyper": "FXHyperD", "kUtils": "FXUtils", "kBode": "FXBode", "kConv": "FXConv"}
ROW = re.compile(r'\{\s*"FX",\s*"(\w+)",\s*"([\w.#]+)",\s*Conv::(\w+),\s*([^,]+),\s*([^,]+),\s*(\w),\s*([^,]+),')


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--unit")
    ap.add_argument("--set", action="store_true")
    args = ap.parse_args()
    text = (Path(__file__).resolve().parent.parent / "core" / "serum-import" / "serum_map.cpp").read_text()
    table = None
    seen = set()
    for line in text.splitlines():
        m = re.match(r"const Rule (\w+)\[\] = \{", line)
        if m:
            table = TABLES.get(m.group(1))
            continue
        if line.startswith("};"):
            table = None
        r = ROW.search(line)
        if r and table and (not args.unit or args.unit == table):
            param, default = r.group(1), r.group(7).strip()
            if (table, param) in seen:
                continue
            seen.add((table, param))
            if args.set:
                if default != "kNaN" and r.group(3) != "enumName":
                    print(f"{table} {param}={default}")
            else:
                print(f"{table} {param} {'nan' if default == 'kNaN' else default} {r.group(3)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
