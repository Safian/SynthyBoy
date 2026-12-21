#!/usr/bin/env python3
# SynthyBoy - the validation the build runs on a staged package (scripts/build-mpc.sh: validate_synthyboy_skin.py --check-display-bindings <package>) accepts the repo skin.
# It caught what no other test did: the per-title popups retype the Play surface opener (playOscHeaderSelectorRoutedW288 -> playOscHeaderSelectorRoutedW288__oscillator).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import json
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
        # the installer's own invocation: no --skin-only; every schema / semantic rule holds for the generated skin
        with tempfile.TemporaryDirectory() as tmp:
            result = self.run_validator(self.stage_full(tmp), "--check-display-bindings")
        self.assertEqual(result.returncode, 0, result.stdout[-3000:] + result.stderr[-3000:])
        self.assertNotIn("ERROR", result.stdout + result.stderr)

    def test_halo_line_width_requires_an_integer_token(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage(tmp)
            tui = package / "Plugin Skins" / "TUI.json"
            original = tui.read_text(encoding="utf-8")
            halo = {
                "version": 2,
                "componentData": {"version": 1, "name": "Halo", "type": "HaloDisplay",
                                  "data": {"version": 1, "lineWidth": 5}},
                "handle remapping": {"version": 1, "map": []},
                "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show",
                           "whenVisible": "Always", "boundsType": "Absolute", "bounds": "222 524 94 94"},
            }
            marker = '"componentsData": ['
            self.assertIn(marker, original)
            for width in (5, 5.0):
                with self.subTest(width=repr(width)):
                    halo["componentData"]["data"]["lineWidth"] = width
                    tui.write_text(original.replace(marker, marker + json.dumps(halo) + ",", 1), encoding="utf-8")
                    result = self.run_validator(package, "--schema-only")
                    output = result.stdout + result.stderr
                    if type(width) is int:
                        self.assertEqual(result.returncode, 0, output)
                    else:
                        self.assertNotEqual(result.returncode, 0, output)
                        self.assertIn(".componentData.data.lineWidth: 5.0 must be a JSON integer literal", output)

    def test_package_rejects_unlisted_definition_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage(tmp)
            (package / "Plugin Skins" / "defs_unused.json").write_text("{}")
            result = self.run_validator(package)
        self.assertNotEqual(result.returncode, 0)
        output = result.stdout + result.stderr
        self.assertIn("defs_unused.json", output)
        self.assertIn("not listed in TUI.json importFiles", output)

    def test_package_rejects_a_symlinked_definition_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage(tmp)
            definition = package / "Plugin Skins" / "defs_common.json"
            outside = Path(tmp) / definition.name
            definition.rename(outside)
            try:
                definition.symlink_to(outside)
            except OSError as exc:
                self.skipTest(f"cannot create symbolic links: {exc}")
            result = self.run_validator(package, "--skin-only", "--schema-only")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("import file 'defs_common.json' must be a regular file", result.stdout + result.stderr)

    def test_full_validation_rejects_a_skin_without_the_list_container(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage_full(tmp)
            skin = package / "Plugin Skins" / "defs_common.json"
            text = skin.read_text(encoding="utf-8")
            marker = '"key": "nativeListOverlay"'
            self.assertIn(marker, text)
            skin.write_text(text.replace(marker, '"key": "somethingElse"'), encoding="utf-8")
            result = self.run_validator(package, "--check-display-bindings")
        self.assertNotEqual(result.returncode, 0)

    def test_repo_skin_passes_the_build_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            result = self.run_validator(self.stage(tmp))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_play_surface_may_not_be_missing(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage(tmp)
            tui = package / "Plugin Skins" / "TUI.json"
            text = tui.read_text(encoding="utf-8")
            self.assertIn('"type": "playOscHeaderSelectorRoutedW288"', text)
            tui.write_text(text.replace('"type": "playOscHeaderSelectorRoutedW288"', '"type": "playEnvHeaderSelectorW388"'), encoding="utf-8")
            result = self.run_validator(package)
        self.assertNotEqual(result.returncode, 0)
        # the schema stage now stops first: the surface definition is no longer reachable from the Play tab (reachability error), before the surface check names the tab
        self.assertIn("definition 'playOscHeaderSelectorRoutedW288' (defs_play.json) is not reachable", result.stdout + result.stderr)

    def test_a_definition_or_picture_nothing_reaches_is_an_error(self):
        # reachability: the clean skin passes (test above); one added unreachable definition and one unreferenced PNG fail, each named
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage(tmp)
            skins = package / "Plugin Skins"
            path = skins / "defs_common.json"
            data = json.loads(path.read_text(encoding="utf-8"))
            data["componentDefinitions"]["localComponentDefinitions"].append(
                {"key": "deadNobodyUsesThis", "value": {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": {"version": 1, "colour": "0", "image": ""},
                 "unfocussed": {"version": 1, "colour": "0", "image": ""}}, "ignoreMousePresses": True, "disableCoarseDataWheel": False, "componentsData": []}})
            path.write_text(json.dumps(data, ensure_ascii=False, indent=1), encoding="utf-8")
            shutil.copyfile(skins / "native_list_back_arrow.png", skins / "picture_nobody_names.png")
            result = self.run_validator(package, "--skin-only", "--schema-only")
        output = result.stdout + result.stderr
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("deadNobodyUsesThis", output)
        self.assertIn("picture_nobody_names.png", output)
        self.assertNotIn("skin schema: 0 errors", output)


if __name__ == "__main__":
    unittest.main()
