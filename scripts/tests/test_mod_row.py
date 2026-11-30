# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""ModRow component: the row's MORE/EDIT action cell is a picture-backed button (no label), its picture is written with the definitions."""
from pathlib import Path
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
for path in (REPO_ROOT, REPO_ROOT / "scripts"):
    if str(path) not in sys.path:
        sys.path.insert(0, str(path))

from components.native.mod_row import mod_row as row


class TestModRow(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.out = Path(self.tmp.name)
        self.definitions = row.build_mod_row_definitions(self.out)

    def tearDown(self):
        self.tmp.cleanup()

    def test_action_cell_is_a_picture_button(self):
        cell = self.definitions["modNative_action_76x56"]
        self.assertEqual(cell["componentsData"], [])
        for state in ("focussed", "unfocussed"):
            self.assertEqual(cell["backgroundData"][state]["image"], row.ACTION_EDIT_IMAGE)
        self.assertEqual([a["handler"] for a in cell["actions"]], ["Toggle Switch", "Toggle Switch"])
        self.assertEqual([a["onAction"] for a in cell["actions"]], ["Mouse Down", "Enter Pressed"])

    def test_every_referenced_picture_is_written(self):
        for key, definition in self.definitions.items():
            for state in definition["backgroundData"].values():
                if isinstance(state, dict) and state["image"]:
                    self.assertTrue((self.out / state["image"]).is_file(), f"{key}: {state['image']}")

    def test_label_action_cell_without_a_picture(self):
        cell = row.build_cell_definition("action", 120, row.ROW_HEIGHT)
        self.assertEqual(len(cell["componentsData"]), 1)
        self.assertEqual(cell["backgroundData"]["unfocussed"]["image"], "")


if __name__ == "__main__":
    unittest.main()
