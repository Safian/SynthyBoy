# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import runpy
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
PACK = runpy.run_path(str(ROOT / "script/gen-content-pack.py"))


class FactoryStackTests(unittest.TestCase):
    def test_identical_and_insufficiently_different_frames_are_rejected(self):
        wave = np.sin(np.linspace(0, 2 * np.pi, PACK["N"], endpoint=False))
        for frames in ([wave], [wave, wave], [wave, wave * 0.99]):
            with self.subTest(frames=len(frames)), self.assertRaisesRegex(ValueError, "different STACK frames"):
                PACK["wavetable_pcm"](np.concatenate(frames), "static", factory=True)

    def test_frames_that_only_differ_from_each_other_pass(self):
        wave = np.sin(np.linspace(0, 2 * np.pi, PACK["N"], endpoint=False))
        frames = np.concatenate([wave * 0.2, wave * 0.25, wave * 0.3])
        self.assertEqual(len(PACK["wavetable_pcm"](frames, "moving", factory=True)), len(frames))

    def test_single_cycle_addon_remains_valid(self):
        wave = np.sin(np.linspace(0, 2 * np.pi, PACK["N"], endpoint=False))
        self.assertEqual(len(PACK["wavetable_pcm"](wave, "addon")), len(wave))
