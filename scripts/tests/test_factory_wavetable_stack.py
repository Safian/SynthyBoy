# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
import json
import runpy
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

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

    def test_pack_skips_bad_tables_and_partial_build_removes_stale_file(self):
        wave = np.sin(np.linspace(0, 2 * np.pi, PACK["N"], endpoint=False))
        good = np.concatenate([wave, -wave])
        static = np.concatenate([wave, wave])
        entries = [
            {"category": category, "slug": slug, "recipe": {"title": slug}}
            for category, slug in (("Analog", "bad"), ("Analog", "good"), ("Digital", "other"))
        ]
        main = PACK["main"]
        namespace = main.__globals__
        with tempfile.TemporaryDirectory() as output:
            samples = {"bad": good, "good": good, "other": good}

            def run(*options):
                stderr = StringIO()
                with patch("sys.argv", ["gen-content-pack.py", "--out-root", output, *options]), redirect_stderr(stderr), redirect_stdout(StringIO()):
                    result = main()
                return result, stderr.getvalue()

            with patch.dict(namespace, {"load_recipes": lambda *args, **kwargs: entries,
                                        "samples_files": dict, "addon_packs": list}), patch.object(
                namespace["wl"], "table_samples", side_effect=lambda recipe, slug: samples[slug]
            ):
                self.assertEqual(run()[0], 0)
                pack = Path(output) / "factory-wavetables"
                bad = pack / "Analog/bad.flac"
                self.assertTrue(bad.is_file())
                original_bad = bad.read_bytes()
                samples["bad"] = static
                self.assertEqual(run("--only", "Analog", "--check")[0], 1)
                self.assertEqual(bad.read_bytes(), original_bad)
                status, stderr = run("--only", "Analog")
                self.assertEqual(status, 0)
                self.assertIn("Skipping Analog/bad", stderr)
                self.assertFalse(bad.exists())
                self.assertEqual(run("--only", "Digital")[0], 0)
                self.assertEqual(run("--only", "Analog", "--check")[0], 0)
                self.assertEqual(run("--list")[0], 0)
                self.assertEqual(run()[0], 0)
                self.assertEqual(run("--check")[0], 0)
                manifest = json.loads((pack / "contentpack.json").read_text())
                self.assertEqual([entry["path"] for entry in manifest["files"]], ["Analog/good.flac", "Digital/other.flac"])
                self.assertTrue(manifest["description"].startswith("2 wavetables"))
