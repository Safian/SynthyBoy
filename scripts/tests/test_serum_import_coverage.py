#!/usr/bin/env python3
# SynthyBoy - unit tests for scripts/serum-import-coverage.py.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


REPO_ROOT = Path(__file__).resolve().parents[2]
SCRIPT = REPO_ROOT / "scripts" / "serum-import-coverage.py"


class TestSerumImportCoverage(unittest.TestCase):
    def test_fake_reports_active_signal_path_and_resumable(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            preset_root = root / "presets"
            out_dir = root / "out"
            serum_root = root / "serum"
            serum_root.mkdir()

            p1 = preset_root / "Bass" / "PatchOne.SerumPreset"
            p2 = preset_root / "Lead" / "PatchTwo.SerumPreset"
            p1.parent.mkdir(parents=True)
            p2.parent.mkdir(parents=True)
            p1.write_text("dummy1", encoding="utf-8")
            p2.write_text("dummy2", encoding="utf-8")

            r1 = out_dir / "Bass" / "PatchOne.report.json"
            r2 = out_dir / "Lead" / "PatchTwo.report.json"
            r1.parent.mkdir(parents=True)
            r2.parent.mkdir(parents=True)

            r1.write_text(json.dumps({
                "format": "synthyboy-serum-import-report",
                "version": 1,
                "missing_files": ["Samples/Kick.wav"],
                "entries": [
                    {
                        "kind": "dropped",
                        "reason": "renderFallback",
                        "area": "fx",
                        "path": "FXRack0/FX/0/FXConvolve/relativePathToIR",
                        "key": "convolve.ir",
                        "impact": "signal",
                        "detail": "impulse_file_not_found_convolution_without_ir",
                        "count": 1,
                    },
                    {
                        "kind": "dropped",
                        "reason": "noEngineEquivalent",
                        "area": "osc2",
                        "path": "Oscillator1/plainParams/kParamLevel",
                        "key": "osc2.level",
                        "impact": "inactive",
                        "detail": "inactive_oscillator_ignored",
                        "count": 1,
                    },
                    {
                        "kind": "dropped",
                        "reason": "clipPlayer",
                        "area": "clip",
                        "path": "MidiClip0/notes",
                        "key": "",
                        "impact": "performance",
                        "detail": "clip_player_not_modelled",
                        "count": 5,
                    },
                ],
            }), encoding="utf-8")

            r2.write_text(json.dumps({
                "format": "synthyboy-serum-import-report",
                "version": 1,
                "entries": [
                    {
                        "kind": "imported",
                        "reason": "exact",
                        "area": "osc1",
                        "path": "Oscillator0/plainParams/kParamVolume",
                        "key": "osc1.level",
                        "detail": "",
                        "count": 1,
                    },
                    {
                        "kind": "dropped",
                        "reason": "textTruncated",
                        "area": "meta",
                        "path": "description",
                        "key": "",
                        "impact": "metadata",
                        "detail": "text_truncated",
                        "count": 1,
                    },
                ],
            }), encoding="utf-8")

            # Use a nonexistent importer path to prove resumability skips already-imported presets.
            proc = subprocess.run(
                [
                    sys.executable,
                    str(SCRIPT),
                    str(preset_root),
                    "--importer", str(root / "missing_importer"),
                    "--serum-root", str(serum_root),
                    "--out", str(out_dir),
                    "--jobs", "2",
                ],
                capture_output=True,
                text=True,
                check=True,
            )
            self.assertEqual(len(proc.stdout.strip().splitlines()), 1)

            cov = json.loads((out_dir / "coverage.json").read_text(encoding="utf-8"))
            self.assertEqual(cov["total_presets"], 2)
            self.assertEqual(cov["ok_presets"], 2)
            self.assertEqual(cov["failed_presets"], 0)
            self.assertEqual(cov["no_gap_presets"], 1)
            # the convolution entry and the missing file of the report are two gaps of the same preset; the inactive and performance entries are none
            self.assertEqual(len(cov["gaps"]), 2)
            self.assertEqual({g["category"] for g in cov["gaps"]}, {"missing_asset"})
            self.assertIn("missing_asset: Samples/Kick.wav [missing_file]", {g["id"] for g in cov["gaps"]})
            for gap in cov["gaps"]:
                self.assertEqual(gap["count"], 1)
                self.assertEqual(gap["examples"], ["Bass/PatchOne.SerumPreset"])
            self.assertEqual(cov["inactive_entries"], 1)
            self.assertEqual(cov["presets"][0]["inactive_entries"], 1)
            self.assertEqual(cov["categories"]["Bass"]["no_gap_presets"], 0)
            self.assertEqual(cov["categories"]["Lead"]["no_gap_presets"], 1)
            self.assertTrue((out_dir / "coverage.md").exists())


if __name__ == "__main__":
    unittest.main()
