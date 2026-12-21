# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""components/native/host_params/host_params.py: the native UI parameter numbers come from the C++ headers and equal what the skin carries."""
from pathlib import Path
import json
import sys
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(REPO_ROOT))

from components.native.host_params import host_params  # noqa: E402


def skin_text():
    return "\n".join(path.read_text(encoding="utf-8") for path in sorted((REPO_ROOT / "skin").glob("*.json")))


def common_definitions():
    defs = json.loads((REPO_ROOT / "skin/defs_common.json").read_text())["componentDefinitions"]["localComponentDefinitions"]
    return {d["key"]: d["value"] for d in defs}


class TestHostParams(unittest.TestCase):
    def test_text_edit_handles_equal_the_skin(self):
        handles = host_params.parameters("kTextEditContext", "kTextEditKey", "kTextEditText")
        self.assertEqual(len(set(handles.values())), 3)
        parts = common_definitions()["native keyboard overlay"]["componentsData"]
        keys = {part["componentData"]["name"]: part for part in parts}
        self.assertEqual(keys["Keyboard Title"]["componentData"]["data"]["handleName"], handles["kTextEditContext"])
        self.assertEqual(keys["Keyboard Text Display"]["componentData"]["data"]["handleName"], handles["kTextEditText"])
        self.assertEqual(keys["Key Space"]["handle remapping"]["map"],
                         [{"key": "Data", "value": "ResetOnGestureEnd/" + handles["kTextEditKey"]}])

    def test_further_native_ui_handles_equal_the_skin(self):
        text = skin_text()
        for name in ("kTextGate", "kPlayList", "kListCurrent"):
            self.assertIn(host_params.parameter(name), text, name)

    def test_route_caption_handles_equal_the_skin(self):
        definitions = common_definitions()
        label = definitions["nativeModulationRoute"]["componentsData"][0]
        self.assertEqual(label["componentData"]["data"]["type"], "Value")
        self.assertEqual(label["componentData"]["data"]["handleName"], "Caption")
        self.assertEqual(label["bounds"]["additionalInvalidatingHandles"], ["RowVisible"])
        names = [f"kTargetsRowText + {i}" for i in range(6)]
        captions = host_params.parameters(*names)
        self.assertEqual(len(set(captions.values())), 6)
        rows = [r for r in definitions["nativeModulationEditor"]["componentsData"]
                if r["componentData"]["type"] == "nativeModulationRoute"]
        self.assertEqual(len(rows), 6)
        for i, row in enumerate(rows):
            handles = {h["key"]: h["value"] for h in row["handle remapping"]["map"]}
            self.assertEqual(handles["Caption"], captions[names[i]])

    def test_modifier(self):
        self.assertEqual(host_params.parameter("kTextEditKey", "ResetOnGestureEnd/"), "ResetOnGestureEnd/" + host_params.parameter("kTextEditKey"))


if __name__ == "__main__":
    unittest.main()
