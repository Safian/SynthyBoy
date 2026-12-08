#!/usr/bin/env python3
# SynthyBoy - append one row to docs/measurements/measurements.csv (quoted properly) and regenerate the README.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Usage: scripts/measurements-add-row.py ID AREA METRIC VALUE UNIT DEVICE CONDITION METHOD EVIDENCE

Appends the row (no change when the id exists) and runs scripts/build-measurements.py. Exit 0 / 1."""
import csv
import subprocess
import sys
from pathlib import Path


def main():
    if len(sys.argv) != 10 or sys.argv[1] in ("-h", "--help"):
        print(__doc__)
        return 0 if len(sys.argv) == 2 else 1
    root = Path(__file__).resolve().parent.parent
    path = root / "docs" / "measurements" / "measurements.csv"
    with open(path, newline="") as f:
        if any(r and r[0] == sys.argv[1] for r in csv.reader(f)):
            print(f"{sys.argv[1]} exists")
            return 0
    with open(path, "a", newline="") as f:
        csv.writer(f, lineterminator="\n").writerow(sys.argv[1:])
    return subprocess.call([sys.executable, str(root / "scripts" / "build-measurements.py")])


if __name__ == "__main__":
    sys.exit(main())
