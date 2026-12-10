#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Test of the comparison logic of scripts/serum-gate.py with synthetic result files (no engine build)."""

import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("serum_gate", ROOT / "scripts" / "serum-gate.py")
GATE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GATE)


def scores(value):
    return {m: value for m in GATE.MEASURES}


class TestSerumGate(unittest.TestCase):
    def test_unchanged_builds_pass(self):
        before = {"a": scores(1.0), "b": scores(2.0)}
        rows, failures, _ = GATE.compare_results(before, before, GATE.parse_thresholds("0.05"), {"a"})
        self.assertEqual(failures, [])
        self.assertTrue(all(r[4] == 0 for r in rows))

    def test_calibration_case_worse_than_threshold_fails_only_for_calibration(self):
        before = {"cal": scores(1.0), "hold": scores(1.0), "other": scores(1.0)}
        after = {"cal": scores(1.0), "hold": scores(1.0), "other": scores(0.5)}
        after["cal"]["spectrum"] = 1.06
        after["hold"]["level"] = 1.5
        _, failures, _ = GATE.compare_results(before, after, GATE.parse_thresholds("0.05"), {"cal"})
        self.assertEqual([f for f in failures if f.startswith("cal")], ["cal spectrum worse by 0.060 dB (threshold 0.050)"])
        self.assertFalse([f for f in failures if f.startswith("hold")])

    def test_within_threshold_passes_and_per_measure_threshold(self):
        before = {"cal": scores(1.0), "x": scores(1.0), "y": scores(1.0)}
        after = {"cal": scores(1.0), "x": scores(0.9), "y": scores(0.9)}
        after["cal"]["envelope"] = 1.04
        _, failures, _ = GATE.compare_results(before, after, GATE.parse_thresholds("0.05"), {"cal"})
        self.assertEqual(failures, [])
        _, failures, _ = GATE.compare_results(before, after, GATE.parse_thresholds("envelope=0.01"), {"cal"})
        self.assertEqual(len(failures), 1)

    def test_median_worse_fails_even_without_a_calibration_case(self):
        before = {"a": scores(1.0), "b": scores(1.0), "c": scores(1.0)}
        after = {"a": scores(1.5), "b": scores(1.5), "c": scores(0.5)}
        _, failures, medians = GATE.compare_results(before, after, GATE.parse_thresholds("0.05"), set())
        self.assertEqual(len(failures), len(GATE.MEASURES))
        self.assertAlmostEqual(medians["level"][1], 1.5)

    def test_improvement_alone_passes(self):
        before = {"cal": scores(2.0)}
        after = {"cal": scores(1.0)}
        _, failures, _ = GATE.compare_results(before, after, GATE.parse_thresholds("0.05"), {"cal"})
        self.assertEqual(failures, [])

    def test_command_line_exit_codes_and_quiet_success(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            manifest = tmp / "manifest.json"
            manifest.write_text(json.dumps({"cases": [{"id": "cal", "cohort": "calibration", "preset": "p"}]}))
            same, worse = tmp / "same.json", tmp / "worse.json"
            same.write_text(json.dumps({"cal": scores(1.0)}))
            worse.write_text(json.dumps({"cal": scores(1.2)}))
            base = [sys.executable, str(ROOT / "scripts" / "serum-gate.py"), "--manifest", str(manifest), "--cohort", "calibration"]
            ok = subprocess.run(base + ["--before-json", str(same), "--after-json", str(same)], capture_output=True, text=True)
            self.assertEqual(ok.returncode, 0)
            self.assertEqual(len(ok.stdout.strip().splitlines()), 1)
            bad = subprocess.run(base + ["--before-json", str(same), "--after-json", str(worse)], capture_output=True, text=True)
            self.assertEqual(bad.returncode, 1)
            self.assertIn("| cal | spectrum | 1.0000 | 1.2000 | +0.2000 |", bad.stdout)

    def test_thresholds_parse(self):
        self.assertEqual(GATE.parse_thresholds("0.1")["level"], 0.1)
        parsed = GATE.parse_thresholds("level=0.2")
        self.assertEqual((parsed["level"], parsed["spectrum"]), (0.2, 0.05))
        with self.assertRaises(ValueError):
            GATE.parse_thresholds("bogus=1")


if __name__ == "__main__":
    unittest.main()
