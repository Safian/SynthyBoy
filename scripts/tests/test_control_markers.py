# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The numbered manual markers that follow the skin: `scripts/sync-control-markers.py` writes the x, y of the control rows named in
`scripts/control-anchors.json` into `docs/usermanual/controls/controls.json` from the place of the control's skin instance."""
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CONTROLS = REPO_ROOT / "docs" / "usermanual" / "controls" / "controls.json"
ANCHORS = REPO_ROOT / "scripts" / "control-anchors.json"


def run(*args):
    return subprocess.run([sys.executable, "scripts/sync-control-markers.py", *args], cwd=REPO_ROOT, capture_output=True, text=True)


def marker(screen_id, label):
    screen = next(s for s in json.loads(CONTROLS.read_text(encoding="utf-8"))["screens"] if s["id"] == screen_id)
    rows = [row for row in screen["controls"] if row[1] == label]
    assert len(rows) == 1, (screen_id, label)
    return rows[0][3:5]


class ControlMarkersTest(unittest.TestCase):
    def test_checked_in_markers_follow_the_skin(self):
        result = run("--check")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_dial_marker_is_the_knob_upper_left_and_a_button_marker_the_button_centre(self):
        self.assertEqual(marker("env", "Attack"), [47, 616])
        self.assertEqual(marker("env", "R Curve"), [793, 616])
        self.assertEqual(marker("env", "Hold"), [1068, 616])
        self.assertEqual(marker("env", "Beats"), [1209, 606])
        self.assertEqual(marker("env", "Retrig"), [1209, 674])
        self.assertEqual(marker("mod-targets", "Back"), [64, 170])
        self.assertEqual(marker("mod-targets", "Add Target"), [108, 326])
        self.assertEqual(marker("env", "Targets"), [1230, 138])   # a path from the tab of skin/TUI.json

    def test_rows_without_an_anchor_are_left_alone(self):
        self.assertEqual(marker("env", "Delay point"), [32, 470])
        self.assertEqual(marker("mod-targets", "Depth"), [780, 256])

    def test_only_the_two_numbers_of_a_row_change(self):
        original = CONTROLS.read_text(encoding="utf-8")
        moved, count = re.subn(r'(\["envelope-attack", "Attack", [^\n]*?), 47, 616\]', r"\1, 1, 2]", original)
        self.assertEqual(count, 1)
        with tempfile.TemporaryDirectory() as tmp:
            copy = Path(tmp) / "controls.json"
            copy.write_text(moved, encoding="utf-8")
            stale = run("--check", "--controls", str(copy))
            self.assertEqual(stale.returncode, 1)
            self.assertIn("env", stale.stdout + stale.stderr)
            self.assertIn("Attack", stale.stdout + stale.stderr)
            self.assertEqual(copy.read_text(encoding="utf-8"), moved)
            self.assertEqual(run("--controls", str(copy)).returncode, 0)
            self.assertEqual(copy.read_text(encoding="utf-8"), original)
            self.assertEqual(run("--controls", str(copy)).returncode, 0)
            self.assertEqual(copy.read_text(encoding="utf-8"), original)

    def test_unknown_instance_or_label_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            anchors = json.loads(ANCHORS.read_text(encoding="utf-8"))
            anchors["screens"]["env"]["Attack"][2] = "No Such Instance"
            bad = Path(tmp) / "anchors.json"
            bad.write_text(json.dumps(anchors), encoding="utf-8")
            copy = Path(tmp) / "controls.json"
            shutil.copy(CONTROLS, copy)
            result = run("--anchors", str(bad), "--controls", str(copy))
            self.assertEqual(result.returncode, 1)
            self.assertIn("No Such Instance", result.stdout + result.stderr)
            anchors = json.loads(ANCHORS.read_text(encoding="utf-8"))
            anchors["screens"]["env"]["No Such Label"] = anchors["screens"]["env"]["Attack"]
            bad.write_text(json.dumps(anchors), encoding="utf-8")
            result = run("--anchors", str(bad), "--controls", str(copy))
            self.assertEqual(result.returncode, 1)
            self.assertIn("No Such Label", result.stdout + result.stderr)
            self.assertEqual(copy.read_text(encoding="utf-8"), CONTROLS.read_text(encoding="utf-8"))

    def test_generated_reference_is_current(self):
        result = subprocess.run([sys.executable, "scripts/build-control-reference.py", "--check"], cwd=REPO_ROOT, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, (result.stdout + result.stderr)[-2000:])


if __name__ == "__main__":
    unittest.main()
