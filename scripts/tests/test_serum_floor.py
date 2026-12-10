#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Synthetic test for scripts/serum-floor.py: identical takes have floor 0, a level step between takes shows in the level floor."""

import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

import numpy as np
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("serum_floor", ROOT / "scripts" / "serum-floor.py")
FLOOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(FLOOR)

RATE, FRAMES, PREROLL = 8000, 16000, 4000


def make_take(cohort, take, case, gain):
    folder = cohort / "high" / f"take-{take}" / case
    folder.mkdir(parents=True)
    t = np.arange(FRAMES + PREROLL) / RATE
    wave = gain * np.sin(2 * np.pi * 220 * t)
    wavfile.write(folder / "reference.wav", RATE, np.stack([wave, wave], axis=1).astype(np.float32))
    (folder / "result.json").write_text(json.dumps({"sample_rate": RATE, "frames": FRAMES, "preroll_frames": PREROLL,
                                                      "notes": [[57, 100, 0, FRAMES // 2]]}))


class TestSerumFloor(unittest.TestCase):
    def test_floor_of_equal_and_unequal_takes(self):
        with tempfile.TemporaryDirectory() as tmp:
            cohort = Path(tmp)
            for take in (1, 2):
                make_take(cohort, take, "same", 0.4)
            make_take(cohort, 1, "step", 0.4)
            make_take(cohort, 2, "step", 0.2)
            make_take(cohort, 1, "single", 0.4)
            rows = FLOOR.reference_floor(cohort, "high", ["same", "step", "single"])
            self.assertEqual(rows["same"]["takes"], 2)
            self.assertEqual(rows["same"]["level"]["max"], 0.0)
            self.assertAlmostEqual(rows["step"]["level"]["max"], 6.0206, places=2)
            self.assertEqual(rows["single"]["takes"], 1)
            self.assertNotIn("level", rows["single"])
            self.assertEqual(FLOOR.case_list(cohort, "high", None), ["same", "single", "step"])

    def test_history_difference_native_minus_reference(self):
        measure = lambda p: {m: {"p90": p} for m in FLOOR.MEASURES}
        reference = {"a": {"takes": 3, **measure(1.5)}, "single": {"takes": 1}}
        native = {"a": {"takes": 3, **measure(2.0)}, "single": {"takes": 1}}
        rows = FLOOR.history_rows(reference, native)
        self.assertEqual(list(rows), ["a"])
        self.assertAlmostEqual(rows["a"]["level"]["difference"], 0.5)


if __name__ == "__main__":
    unittest.main()
