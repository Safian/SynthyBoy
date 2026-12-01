#!/usr/bin/env python3
# SynthyBoy - the validation the build runs on a staged package (scripts/build-mpc.sh: validate_synthyboy_skin.py --check-display-bindings <package>) accepts the repo skin.
# It caught what no other test did: the per-title popups retype the Play surface opener (playOscHeaderSelectorRoutedW288 -> playOscHeaderSelectorRoutedW288__oscillator).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
VALIDATOR = ROOT / "scripts/validate_synthyboy_skin.py"


class TestSkinPackageValidation(unittest.TestCase):
    def stage(self, tmp):
        package = Path(tmp) / "Safian - VST - SynthyBoy"
        skins = package / "Plugin Skins"
        skins.mkdir(parents=True)
        for name in ("plugin.json", "version.xml"):
            shutil.copyfile(ROOT / "mpc-package" / name, package / name)
        for path in list((ROOT / "skin").glob("*.json")) + list((ROOT / "skin").glob("*.png")):
            shutil.copyfile(path, skins / path.name)
        return package

    def run_validator(self, package):
        return subprocess.run([sys.executable, str(VALIDATOR), "--skin-only", "--check-display-bindings", str(package)], capture_output=True, text=True)

    def test_repo_skin_passes_the_build_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = self.run_validator(self.stage(tmp))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_play_surface_may_be_its_per_title_variant_but_not_missing(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage(tmp)
            tui = package / "Plugin Skins" / "TUI.json"
            text = tui.read_text(encoding="utf-8")
            self.assertIn('"type": "playOscHeaderSelectorRoutedW288__oscillator"', text)
            tui.write_text(text.replace('"type": "playOscHeaderSelectorRoutedW288__oscillator"', '"type": "playEnvHeaderSelectorW388"'), encoding="utf-8")
            result = self.run_validator(package)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("missing custom surface", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
