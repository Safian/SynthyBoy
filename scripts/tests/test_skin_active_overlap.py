#!/usr/bin/env python3
# SynthyBoy - simultaneous native touch targets with matching bounds.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import validate_synthyboy_skin as validator  # noqa: E402
from test_skin_label_overlap import _definition, _entry, _page, _tab  # noqa: E402

BOX = "10 20 80 40"


class TestSkinActiveOverlap(unittest.TestCase):
    def test_repository_has_no_confirmed_conflict(self):
        findings = validator.Findings()
        page = validator.load_skin_tui(ROOT / "skin/TUI.json", findings)["pageData"]
        validator.check_active_overlaps(page, findings)
        self.assertEqual(findings.errors, [])

    def test_each_remaining_stack_has_a_reviewed_reason(self):
        review = ROOT / "SynthyBoyVST-review.md"
        if not review.exists():
            self.skipTest("Internal review is omitted from public exports")
        inventory = subprocess.check_output(
            [sys.executable, str(ROOT / "scripts/check-skin-overlap.py"), str(ROOT / "skin/TUI.json"), "--stacks"],
            text=True,
        ).splitlines()
        expected = []
        for line in inventory[:-1]:
            owner, bounds, kind, count, *names = line.split(" | ")
            self.assertEqual(len(names), int(count))
            box = " ".join(f"{float(v):g}" for v in bounds.strip("()").split(", "))
            expected.append([owner, box, kind, ", ".join(names)])
        reviewed = []
        table = review.read_text(encoding="utf-8").split("<!-- skin-stacks -->")[1]
        for line in table.strip().splitlines()[2:]:
            owner, box, kind, names, reason = line.strip("|").strip().split(" | ")
            self.assertTrue(reason.strip(), line)
            reviewed.append([owner, box, kind, names])
        self.assertCountEqual(expected, reviewed)

    def test_same_box_across_types_ignores_decoration_and_non_draggable_knob(self):
        entries = [_entry("on", "Button", BOX), _entry("indicator", "Knob", BOX, data={"dragOrientation": "None"}),
                   _entry("focus", "Focus", BOX), _entry("caption", "Label", BOX), _entry("face", "Image", BOX)]
        page = _page([_tab("Mix", entries)])
        self.assertEqual(list(validator.active_overlaps(page)), [])
        entries.append(_entry("dial", "Knob", BOX, gates=["IndexedEnabling/1/2/Parameter 1"]))
        findings = validator.Findings()
        validator.check_active_overlaps(page, findings)
        self.assertEqual(len(findings.errors), 1)
        self.assertIn("Button 'on'", findings.errors[0][1])
        self.assertIn("Knob 'dial'", findings.errors[0][1])

    def test_repeated_parent_remapping_and_intersecting_gates(self):
        # The second child hits the slider's box. Its inherited range is 1..3 and its own gate chooses step 2.
        parent = _entry("group", "Group", "0 0 160 40", gates=["RangedEnabling/1/3/4/View"],
                        remap=[{"key": "View", "value": "Parameter 11"}])
        child = _entry("cell", "Button", "0 0 0.5 1", bounds_type="Proportional",
                       gates=["IndexedEnabling/2/4/Parameter {Increment:Base=10}"])
        slider = _entry("target", "Slider", "80 0 80 40", gates=["RangedEnabling/0/1/4/Parameter 11"])
        page = _page([_tab("T", [parent, slider])], {"Group": _definition([child], repeats=2)})
        self.assertEqual(list(validator.active_overlaps(page)), [])
        slider["bounds"]["additionalInvalidatingHandles"] = ["RangedEnabling/2/3/4/Parameter 11"]
        self.assertEqual([conflict for _, conflict, _ in validator.active_overlaps(page)], [True])
        parent["bounds"]["additionalInvalidatingHandles"] = ["IndexedEnabling/3/4/View"]
        self.assertEqual(list(validator.active_overlaps(page)), [])

    def test_wrapper_action_does_not_conflict_with_its_own_button(self):
        control = _entry("tap", "Button", "0 0 80 40")
        page = _page([_tab("T", [_entry("opener", "Dropdown", BOX)])],
                     {"Dropdown": _definition([control], actions=[{"action": "Show Overlay"}])})
        self.assertEqual(list(validator.active_overlaps(page)), [])

    def test_cli_separates_independent_gates_and_confirmed_conflicts(self):
        a = _entry("source", "Button", BOX, gates=["IndexedEnabling/1/2/Parameter 7"])
        b = _entry("destination", "Button", BOX, gates=["IndexedEnabling/1/2/Parameter 8"])
        page = _page([_tab("Review", [a, b]), _tab("Clash", [a, a])])
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "TUI.json"
            path.write_text(json.dumps({"pageData": page}), encoding="utf-8")
            cmd = [sys.executable, str(ROOT / "scripts/check-skin-overlap.py"), str(path), "--active"]
            result = subprocess.run(cmd + ["Review"], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("REVIEW Review", result.stdout)
            self.assertNotIn("Clash", result.stdout)
            result = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertIn("ERROR Clash", result.stdout)


if __name__ == "__main__":
    unittest.main()
