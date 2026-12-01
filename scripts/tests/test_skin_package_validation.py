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

    def stage_full(self, tmp):
        """What scripts/install-mpc-package.sh validates when the package has VST/ or Content/ (no --skin-only): the Content tokens and a VST folder next to the skin."""
        package = self.stage(tmp)
        (package / "Content").mkdir()
        (package / "VST").mkdir()
        for name in ("colors.json", "sizes.json"):
            shutil.copyfile(ROOT / "components" / name, package / "Content" / name)
        return package

    def run_validator(self, package, *args):
        return subprocess.run([sys.executable, str(VALIDATOR), *(args or ("--skin-only", "--check-display-bindings")), str(package)], capture_output=True, text=True)

    def test_repo_skin_passes_the_full_installer_validation_with_no_error(self):
        # the installer's own invocation: no --skin-only; every schema / semantic rule (ListOpen -> Show Overlay nativeListOverlay or nativeListOverlay_<slug>, ...) holds for the generated skin
        with tempfile.TemporaryDirectory() as tmp:
            result = self.run_validator(self.stage_full(tmp), "--check-display-bindings")
        self.assertEqual(result.returncode, 0, result.stdout[-3000:] + result.stderr[-3000:])
        self.assertNotIn("ERROR", result.stdout + result.stderr)

    def test_full_validation_rejects_a_list_opener_naming_an_unknown_popup(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage_full(tmp)
            skin = package / "Plugin Skins" / "defs_common.json"
            text = skin.read_text(encoding="utf-8")
            marker = '"additionalData": "nativeListOverlay_warp"'
            self.assertIn(marker, text)
            skin.write_text(text.replace(marker, '"additionalData": "somethingElse"'), encoding="utf-8")
            result = self.run_validator(package, "--check-display-bindings")
        self.assertNotEqual(result.returncode, 0)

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
