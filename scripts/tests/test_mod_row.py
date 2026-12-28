# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""ModRow component: the row's MORE/EDIT action cell is a picture-backed button (no label), its picture is written with the definitions."""
from pathlib import Path
import json
import sys
import tempfile
import unittest

from PIL import Image, ImageChops

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
for path in (REPO_ROOT, REPO_ROOT / "scripts"):
    if str(path) not in sys.path:
        sys.path.insert(0, str(path))

from components.native.mod_row import mod_row as row


class TestMatrixSkin(unittest.TestCase):
    def test_shared_headers_and_state_buttons(self):
        tabs = json.loads((REPO_ROOT / "skin/TUI.json").read_text())["pageData"]["tabs"]
        pages = {t["tabName"]: t["componentDefinition"]["componentsData"] for t in tabs if t["tabName"] in ("Mod", "Master")}
        definitions = {item["key"]: item["value"] for path in (REPO_ROOT / "skin").glob("defs_*.json")
                       for item in json.loads(path.read_text())["componentDefinitions"]["localComponentDefinitions"]}
        for text in ("SOURCE", "TARGET", "AMOUNT"):
            header, = [c for c in pages["Mod"] if c["componentData"]["data"].get("text") == text
                       and c["componentData"]["name"].startswith("Mod Native Header")]
            gate, = header["bounds"]["additionalInvalidatingHandles"]
            self.assertTrue(gate.startswith("RangedEnabling/1/2/5/Parameter "))
        for page, name in (("Mod", "Mod Native Detail Delete"), ("Master", "Master Clip")):
            button, = [c for c in pages[page] if c["componentData"]["name"].startswith(name)]
            # the placed part is the definition of one cursor stop (focus_stops) around the two-state Button
            face, = [c for c in definitions[button["componentData"]["type"]]["componentsData"] if c["componentData"]["type"] == "Button"]
            data = face["componentData"]["data"]
            self.assertEqual((data["buttonId"], data["numButtonsInGroup"]), (1, 1))
            self.assertNotEqual(data["offImage"], data["onImage"])
            self.assertEqual([m["key"] for m in button["handle remapping"]["map"]], ["Data"])


class TestModRow(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.out = Path(self.tmp.name)
        self.definitions = row.build_mod_row_definitions(self.out)

    def tearDown(self):
        self.tmp.cleanup()

    def test_action_cell_is_a_picture_button(self):
        cell = self.definitions["modNative_action_76x56"]
        self.assertEqual([part["componentData"]["type"] for part in cell["componentsData"]], ["Focus"])   # the cursor ring, no label
        for state in ("focussed", "unfocussed"):
            self.assertEqual(cell["backgroundData"][state]["image"], row.ACTION_EDIT_IMAGE)
        self.assertEqual([a["handler"] for a in cell["actions"]], ["Toggle Switch", "Toggle Switch"])
        self.assertEqual([a["onAction"] for a in cell["actions"]], ["Mouse Down", "Enter Pressed"])

    def test_live_dot_fits_between_source_and_target_in_both_rows(self):
        for name in ("modNativeRowNormal", "modNativeRowScroll"):
            with self.subTest(row=name):
                entries = {item["componentData"]["name"]: item for item in self.definitions[name]["componentsData"]}
                rects = {key: tuple(map(int, item["bounds"]["bounds"].split())) for key, item in entries.items()}
                sx, _, sw, _ = rects["SOURCE"]
                tx, _, _, _ = rects["TARGET"]
                x, y, width, height = rects["live"]
                self.assertLessEqual(sx + sw, x)
                self.assertLessEqual(x + width, tx)
                self.assertGreaterEqual(y, 0)
                self.assertLessEqual(y + height, row.ROW_HEIGHT)
                dot = entries["live"]
                self.assertEqual(dot["bounds"]["acceptsHWFocus"], "No")
                self.assertEqual(dot["handle remapping"]["map"], [{"key": "Data", "value": "Live"}])
                data = dot["componentData"]["data"]
                self.assertEqual((data["imageType"], data["numFrames"]), ("FilmStrip", 2))
                with Image.open(self.out / data["image"]) as image:
                    self.assertEqual(image.size, (width, 2 * height))
                    off, on = image.crop((0, 0, width, height)), image.crop((0, height, width, 2 * height))
                    self.assertIsNotNone(ImageChops.difference(off, on).getbbox())

    def test_wide_caption_geometry_and_touch_targets(self):
        for name, amount_width, row_width in (("modNativeRowNormal", 420, 1198), ("modNativeRowScroll", 376, 1154)):
            with self.subTest(row=name):
                entries = self.definitions[name]["componentsData"]
                rects = {item["componentData"]["name"]: tuple(map(int, item["bounds"]["bounds"].split())) for item in entries}
                self.assertEqual(rects["SOURCE"], (0, 0, 220, 56))
                self.assertEqual(rects["TARGET"], (246, 0, 288, 56))
                self.assertEqual(rects["AMOUNT"], (540, 0, amount_width, 56))
                self.assertEqual(rects["Slot Border"], (0, 55, row_width, 1))
                self.assertEqual(rects["MORE"][0] + rects["MORE"][2], row_width)
                for key in ("SOURCE", "TARGET", "AMOUNT", "POLARITY", "ROUTE", "MORE"):
                    self.assertGreaterEqual(min(rects[key][2:]), 56)

    def test_every_referenced_picture_is_written(self):
        for key, definition in self.definitions.items():
            for state in definition["backgroundData"].values():
                if isinstance(state, dict) and state["image"]:
                    self.assertTrue((self.out / state["image"]).is_file(), f"{key}: {state['image']}")

    def test_label_action_cell_without_a_picture(self):
        cell = row.build_cell_definition("action", 120, row.ROW_HEIGHT)
        self.assertEqual([part["componentData"]["type"] for part in cell["componentsData"]], ["Focus", "Label"])
        self.assertEqual(cell["backgroundData"]["unfocussed"]["image"], "")


if __name__ == "__main__":
    unittest.main()
