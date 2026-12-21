#!/usr/bin/env python3
# SynthyBoy - every measurement id a tracked file names has its row in docs/measurements/measurements.csv.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import csv
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CSV = "docs/measurements/measurements.csv"
ID = re.compile(r"(?<![\w-])m-[0-9]{3}(?![\w-])")


class MeasurementIdsTest(unittest.TestCase):
    def test_every_named_id_has_a_row(self):
        with (ROOT / CSV).open(encoding="utf-8", newline="") as handle:
            rows = {row["id"] for row in csv.DictReader(handle)}
        hits = subprocess.run(["git", "grep", "-nIE", r"m-[0-9]{3}", "--", ".", ":!docs/measurements"],
                              cwd=ROOT, capture_output=True, text=True, check=False).stdout
        missing = []
        for line in hits.splitlines():
            path, number, text = line.split(":", 2)
            missing += [f"{path}:{number}: {name}" for name in ID.findall(text) if name not in rows]
        self.assertEqual(missing, [], "measurement ids without a row in " + CSV)


if __name__ == "__main__":
    unittest.main()
