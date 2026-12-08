#!/usr/bin/env python3
# SynthyBoy - write a parity manifest that keeps only some cases of another manifest.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: serum-manifest-subset.py SRC.json OUT.json ID[,ID...] [--repeats N]

Copies the manifest SRC.json with only the listed case ids (and, with --repeats, a different take count) to OUT.json.
Relative paths inside the manifest stay valid because the file is written next to SRC.json when OUT is not absolute.
Quiet on success (one summary line). Exit 0 / 1.
"""
import argparse
import json
import sys
from pathlib import Path


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("src")
    ap.add_argument("out")
    ap.add_argument("ids", help="comma separated case ids")
    ap.add_argument("--repeats", type=int)
    args = ap.parse_args()
    src = Path(args.src)
    data = json.loads(src.read_text())
    want = args.ids.split(",")
    data["cases"] = [c for c in data["cases"] if c["id"] in want]
    missing = sorted(set(want) - {c["id"] for c in data["cases"]})
    if missing:
        print("unknown case ids: " + ",".join(missing), file=sys.stderr)
        return 1
    if args.repeats:
        data["repeats"] = args.repeats
    out = Path(args.out)
    out.write_text(json.dumps(data, indent=1) + "\n")
    print(f"{out}: {len(data['cases'])} cases")
    return 0


if __name__ == "__main__":
    sys.exit(main())
