#!/usr/bin/env python3
# SynthyBoy - the list container token (components/sizes.json `list.container`: panel | popup): each container's skin is generated complete and holds nothing of the other, the sync and the
# validator take the container, and a package whose Content token and skin disagree is refused.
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
SYNC = ROOT / "scripts/sync-skin-from-components.py"
VALIDATOR = ROOT / "scripts/validate_synthyboy_skin.py"

PANEL_ONLY = ("nativeListPanel",)
POPUP_ONLY = ("nativeListOverlay",)
_GENERATED = {}


def skin_text(skin):
    return "".join(path.read_text(encoding="utf-8") for path in sorted(Path(skin).glob("*.json")))


def generate(container):
    """The skin of one container, generated once per container for the whole file (the repository skin/ is the popup one and is never touched)."""
    if container not in _GENERATED:
        tmp = tempfile.TemporaryDirectory()
        skin = Path(tmp.name) / "skin"
        shutil.copytree(ROOT / "skin", skin)
        result = subprocess.run([sys.executable, str(SYNC), "--skin-dir", str(skin), "--list-container", container], capture_output=True, text=True, cwd=ROOT)
        assert result.returncode == 0, result.stdout + result.stderr
        _GENERATED[container] = (tmp, skin)
    return _GENERATED[container][1]


class TestListContainer(unittest.TestCase):
    def test_the_committed_token_is_popup_and_the_repo_skin_is_the_popup_skin(self):
        sizes = json.loads((ROOT / "components/sizes.json").read_text(encoding="utf-8"))
        self.assertEqual(sizes["sizes"]["list.container"], "popup")
        text = skin_text(ROOT / "skin")
        for key in POPUP_ONLY:
            self.assertIn(key, text)
        for key in PANEL_ONLY:
            self.assertNotIn(key, text)

    def test_each_container_skin_holds_its_own_elements_and_none_of_the_other(self):
        for container, own, foreign in (("panel", PANEL_ONLY, POPUP_ONLY), ("popup", POPUP_ONLY, PANEL_ONLY)):
            with self.subTest(container=container):
                text = skin_text(generate(container))
                for key in own:
                    self.assertIn(key, text)
                for key in foreign:
                    self.assertNotIn(key, text)

    def test_the_popup_skin_has_no_panel_gate_strings_beyond_its_own_three_steps(self):
        text = skin_text(generate("popup"))
        self.assertIn('"List"', text)           # the gate's replacementStrings entry: three steps, the host closes its popup at a tap beside it
        self.assertNotIn("List Close", text)    # the panel's scrim handle is not bound
        self.assertNotIn("List Title", text)

    def test_touch_openers_cover_the_area_that_shows_the_popup(self):
        skin = generate("popup")
        page = json.loads((skin / "TUI.json").read_text(encoding="utf-8"))["pageData"]
        tabs = {tab["tabName"]: tab["componentDefinition"] for tab in page["tabs"]}
        definitions = {}
        for path in (skin / "TUI.json", *skin.glob("defs_*.json")):
            data = json.loads(path.read_text(encoding="utf-8"))
            data = data.get("pageData", data)
            definitions.update((item["key"], item["value"]) for item in data["componentDefinitions"]["localComponentDefinitions"])
        nodes = {**definitions, **tabs}
        for name, node in nodes.items():
            actions = [action for action in node.get("actions", []) if action["onAction"] == "Mouse Down"]
            for popup in (action for action in actions if action["handler"] == "Show Overlay" and action["additionalData"] == "nativeListOverlay"):
                if any(action["handler"] == "Toggle Switch" and action["handleName"] == popup["handleName"] for action in actions):
                    continue
                with self.subTest(opener=name):
                    button = node["componentsData"][-1]
                    self.assertEqual(button["componentData"]["type"], "Button")
                    bounds = button["bounds"]
                    self.assertFalse(bounds.get("additionalInvalidatingHandles"))
                    if bounds["boundsType"] == "Proportional":
                        self.assertEqual(bounds["bounds"], "0 0 1 1")
                        continue
                    self.assertEqual(bounds["boundsType"], "Absolute")
                    x, y, width, height = bounds["bounds"].split()
                    self.assertEqual((x, y), ("0", "0"))
                    instances = [entry["bounds"] for parent in nodes.values() for entry in parent.get("componentsData", [])
                                 if entry["componentData"]["type"] == name]
                    self.assertTrue(instances)
                    for instance in instances:
                        self.assertEqual(instance["boundsType"], "Absolute")
                        self.assertEqual(instance["bounds"].split()[2:], [width, height])

    def test_the_generated_skins_are_in_sync_for_their_container(self):
        for container in ("panel", "popup"):
            with self.subTest(container=container):
                result = subprocess.run([sys.executable, str(SYNC), "--check", "--skin-dir", str(generate(container)), "--list-container", container], capture_output=True, text=True, cwd=ROOT)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_a_skin_of_the_other_container_is_out_of_sync(self):
        result = subprocess.run([sys.executable, str(SYNC), "--check", "--skin-dir", str(generate("popup")), "--list-container", "panel"], capture_output=True, text=True, cwd=ROOT)
        self.assertNotEqual(result.returncode, 0)

    def test_the_validator_checks_the_rules_of_the_container_the_skin_declares(self):
        for container in ("panel", "popup"):
            with self.subTest(container=container):
                result = subprocess.run([sys.executable, str(VALIDATOR), "--skin-only", "--schema-only", "--list-container", container, str(generate(container))], capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout[-2000:] + result.stderr[-2000:])

    def test_the_validator_refuses_a_skin_of_the_other_container(self):
        for skin, container in (("popup", "panel"), ("panel", "popup")):
            with self.subTest(skin=skin):
                result = subprocess.run([sys.executable, str(VALIDATOR), "--skin-only", "--schema-only", "--list-container", container, str(generate(skin))], capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)

    def stage_package(self, tmp, container, token):
        package = Path(tmp) / "Safian - VST - SynthyBoy"
        skins = package / "Plugin Skins"
        shutil.copytree(generate(container), skins)
        for name in ("plugin.json", "version.xml"):
            shutil.copyfile(ROOT / "mpc-package" / name, package / name)
        (package / "Content").mkdir()
        (package / "VST").mkdir()
        shutil.copyfile(ROOT / "components/colors.json", package / "Content/colors.json")
        sizes = json.loads((ROOT / "components/sizes.json").read_text(encoding="utf-8"))
        sizes["sizes"]["list.container"] = token
        (package / "Content/sizes.json").write_text(json.dumps(sizes, indent=1), encoding="utf-8")
        return package

    def test_a_package_whose_content_token_and_skin_disagree_is_refused(self):
        for container, token in (("popup", "panel"), ("panel", "popup")):
            with self.subTest(skin=container, token=token), tempfile.TemporaryDirectory() as tmp:
                package = self.stage_package(tmp, container, token)
                result = subprocess.run([sys.executable, str(VALIDATOR), "--check-display-bindings", str(package)], capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("list.container", result.stdout + result.stderr)

    def test_a_popup_package_with_the_popup_token_passes_the_full_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = self.stage_package(tmp, "popup", "popup")
            result = subprocess.run([sys.executable, str(VALIDATOR), "--check-display-bindings", "--list-container", "popup", str(package)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout[-3000:] + result.stderr[-3000:])


if __name__ == "__main__":
    unittest.main()
