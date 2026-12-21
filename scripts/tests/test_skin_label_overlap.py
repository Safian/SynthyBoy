#!/usr/bin/env python3
# SynthyBoy - unit tests for the skin passive-cover validator check.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import validate_synthyboy_skin as validator  # noqa: E402
sys.path.insert(0, str(ROOT))
from components.native.host_params import host_params  # noqa: E402


def _number(expression):
    """The host number (the N of `Parameter N`) of a native UI offset expression."""
    return host_params.parameter_numbers(expression)[expression]


def _entry(name, kind, bounds, *, bounds_type="Absolute", focus="No", gates=None, remap=None, data=None):
    out = {
        "version": 2,
        "componentData": {
            "version": 1,
            "name": name,
            "type": kind,
            "data": data or {"version": 1, "handleName": "Data"},
        },
        "handle remapping": {"version": 1, "map": remap or []},
        "bounds": {
            "version": 2 if gates is not None else 1,
            "acceptsHWFocus": focus,
            "showWhenDataModelInvalid": "Show",
            "whenVisible": "Always",
            "boundsType": bounds_type,
            "bounds": bounds,
        },
    }
    if gates is not None:
        out["bounds"]["additionalInvalidatingHandles"] = gates
    return out


def _definition(entries, *, actions=None, repeats=None):
    out = {
        "version": 3 if repeats is not None else 2,
        "actions": actions or [],
        "backgroundData": {
            "version": 1,
            "focussed": {"version": 1, "colour": "0", "image": ""},
            "unfocussed": {"version": 1, "colour": "0", "image": ""},
        },
        "ignoreMousePresses": True,
        "disableCoarseDataWheel": False,
        "componentsData": entries,
    }
    if repeats is not None:
        out["repeats"] = repeats
    return out


def _page(tabs, defs=None):
    return {
        "version": 1,
        "info": {"version": 1, "type": "CompleteDescription"},
        "replacementStrings": [],
        "componentDefinitions": {
            "version": 2,
            "importFiles": [],
            "localComponentDefinitions": [{"key": k, "value": v} for k, v in (defs or {}).items()],
        },
        "tabs": tabs,
    }


def _tab(name, entries):
    return {
        "tabName": name,
        "fnKeyIndex": 0,
        "fnKeySubIndex": 0,
        "qlinkBoundsData": [],
        "componentDefinition": _definition(entries),
    }


class TestSkinLabelOverlap(unittest.TestCase):
    def test_actionless_touch_containers_distinguish_controls_from_wrappers(self):
        def catches_touch(entries, **kwargs):
            return dict(_definition(entries, **kwargs), ignoreMousePresses=False)

        button = _entry("Select", "Button", "0 0 56 56", focus="Yes")
        label = _entry("Caption", "Label", "0 60 56 16")
        image = _entry("Panel fill", "Image", "0 0 56 76")
        cell = _entry("Cell", "NativeCell", "0 0 56 76", focus="Children")
        page = _page([], defs={
            "NativeCell": catches_touch([button, label]),
            "DecoratedCell": catches_touch([image, cell]),
            "PassiveWrapper": _definition([cell, button]),
            "ActionlessWrapper": catches_touch([cell, button]),
            "RepeatedCell": catches_touch([button], repeats=2),
            "EmptyPanel": catches_touch([image]),
            "oscHeaderAbc": catches_touch([button]),
            "voiceStepButtons": catches_touch([button, button]),
        })
        findings = validator.Findings()
        validator.check_touch_containers(page["componentDefinitions"]["localComponentDefinitions"], findings, ["defs"])
        self.assertEqual([path for path, _ in findings.errors],
                         [f"$.defs[{i}].value.ignoreMousePresses" for i in (3, 4, 5, 6)])
        self.assertIn("header form 'oscHeaderAbc'", findings.errors[-1][1])

    def test_detects_ungated_later_label_over_button(self):
        page = _page([
            _tab("Tab1", [
                _entry("Btn", "Button", "10 10 100 40", focus="Yes"),
                _entry("Cover", "Label", "20 20 80 30"),
            ])
        ])
        covers = validator.find_label_covers(page)
        self.assertEqual(len(covers), 1)
        self.assertEqual(covers[0]["touchable_name"], "Btn")
        self.assertEqual(covers[0]["cover_name"], "Cover")
        self.assertEqual(covers[0]["cover_rect"], "20 20 80 30")

    def test_ignores_label_earlier_in_paint_order_or_small_overlap(self):
        page = _page([
            _tab("Tab1", [
                _entry("Earlier", "Label", "10 10 100 40"),
                _entry("Btn", "Button", "10 10 100 40", focus="Yes"),
                _entry("Edge4px", "Image", "106 10 20 40"),  # x overlap = 4 px (must be > 4)
            ])
        ])
        self.assertEqual(validator.find_label_covers(page), [])

    def test_ignores_gated_cover_and_descendant_of_action_def(self):
        action = [{"version": 1, "onAction": "Mouse Down", "handler": "Toggle Switch", "handleName": "Data", "additionalData": ""}]
        defs = {
            "ActionBtn": _definition([
                _entry("InnerText", "Label", "0 0 1 1", bounds_type="Proportional"),
            ], actions=action),
        }
        page = _page([
            _tab("Tab1", [
                _entry("Btn", "ActionBtn", "10 10 100 40"),
                _entry("GatedLabel", "Label", "10 10 100 40", gates=["IndexedEnabling/1/2/Parameter 10"]),
            ])
        ], defs=defs)
        self.assertEqual(validator.find_label_covers(page), [])

    def test_shared_ancestor_gate_still_reports_cover_and_resolves_proportional_repeats(self):
        defs = {
            "Tile": _definition([
                _entry("Knob1", "Knob", "0 0 0.5 1", bounds_type="Proportional", focus="Yes"),
                _entry("Cover", "Label", "0 0 0.5 1", bounds_type="Proportional"),
            ]),
            "Grid": _definition([
                _entry("Cell", "Tile", "0 0 100 50",
                       gates=["IndexedEnabling/1/2/Parameter {Increment:Base=10}"]),
            ], repeats=2),
        }
        page = _page([
            _tab("Tab1", [
                _entry("MyGrid", "Grid", "20 30 200 50",
                       gates=["IndexedEnabling/1/2/Parameter 5"]),
            ])
        ], defs=defs)
        covers = validator.find_label_covers(page, sources={"Tile": "defs_test.json", "Grid": "defs_test.json"})
        self.assertEqual(len(covers), 2)
        self.assertEqual(covers[0]["touchable_rect"], "20 30 50 50")
        self.assertEqual(covers[0]["cover_source"], "defs_test.json:Tile")
        self.assertEqual(covers[1]["touchable_rect"], "120 30 50 50")

    def test_unshared_ancestor_gate_on_cover_prevents_false_positive(self):
        defs = {
            "Overlay": _definition([
                _entry("Title", "Label", "0 0 1 1", bounds_type="Proportional"),
            ]),
        }
        page = _page([
            _tab("Tab1", [
                _entry("Btn", "Button", "10 10 100 40", focus="Yes", gates=["IndexedEnabling/0/2/Parameter 1"]),
                _entry("Modal", "Overlay", "0 0 200 100", gates=["IndexedEnabling/1/2/Parameter 1"]),
            ])
        ], defs=defs)
        self.assertEqual(validator.find_label_covers(page), [])

    def test_check_label_covers_errors_on_reintroduced_cover(self):
        page = _page([
            _tab("Tab1", [
                _entry("Btn", "Button", "10 10 100 40", focus="Yes"),
                _entry("Cover", "Label", "10 10 100 40"),
            ])
        ])
        findings = validator.Findings()
        validator.check_label_covers(page, findings, as_error=True)
        self.assertEqual(len(findings.errors), 1)

    def test_cli_list_covers_on_temp_skin(self):
        with tempfile.TemporaryDirectory() as tmp:
            skin_dir = Path(tmp)
            tui = {
                "pageData": _page([
                    _tab("Tab1", [
                        _entry("Btn", "Button", "10 10 100 40", focus="Yes"),
                        _entry("Cover", "Label", "10 10 100 40"),
                    ])
                ])
            }
            (skin_dir / "TUI.json").write_text(json.dumps(tui), encoding="utf-8")
            proc = subprocess.run(
                [sys.executable, str(ROOT / "scripts/validate_synthyboy_skin.py"), "--list-covers", str(skin_dir)],
                capture_output=True, text=True, check=True,
            )
            self.assertIn("Tab1\tBtn [10 10 100 40]\tCover [10 10 100 40]\tTUI.json:tab:Tab1", proc.stdout)

    def _popup_findings(self, mutate):
        """The validator's choice-list rules on a copy of the real skin page after `mutate(page_data)`."""
        findings = validator.Findings()
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        mutate(page["pageData"])
        findings = validator.Findings()
        definitions = page["pageData"]["componentDefinitions"]["localComponentDefinitions"]
        validator.check_choice_lists(page["pageData"], definitions, findings)
        return [msg for _, msg in findings.errors]

    def test_touch_openers_cover_the_area_that_shows_the_popup(self):
        skin = ROOT / "skin"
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

    def test_validator_requires_a_grain_length_division_opener(self):
        opener = host_params.list_open("oscDetailMenuOffset (1)")["oscDetailMenuOffset (1)"]

        def remove_opener(pd):
            definitions = pd["componentDefinitions"]["localComponentDefinitions"]
            tile = next(d["value"] for d in definitions if d["key"] == "oscDetailTile_r1_c5")
            tile["componentsData"] = [
                part for part in tile["componentsData"]
                if {"key": "ListOpen", "value": opener} not in part["handle remapping"]["map"]
            ]

        self.assertIn("has no opener in the skin", "\n".join(self._popup_findings(remove_opener)))

    def test_validator_rejects_an_opener_bound_to_a_reserved_slot(self):
        params, handles = validator.choice_list_table()
        self.assertEqual(params[121], -1)
        self.assertEqual(handles[121], -1)
        # Model a reserved opener that was mistakenly exported on the host list.
        reserved = params[121] = max(params) + 1
        old = host_params.list_open("kOscDetail + 22")["kOscDetail + 22"]

        def reuse_slot(pd):
            definitions = pd["componentDefinitions"]["localComponentDefinitions"]
            setup = next(d["value"] for d in definitions if d["key"] == "oscNativeSetup")
            stack = next(part for part in setup["componentsData"] if part["componentData"]["name"] == "Stack intervals")
            entry = next(m for m in stack["handle remapping"]["map"] if m["key"] == "ListOpen")
            self.assertEqual(entry["value"], old)
            entry["value"] = f"ResetOnGestureEnd/Parameter {reserved}"

        with patch.object(validator, "choice_list_table", return_value=(params, handles)):
            self.assertIn("opens reserved choice list slot 121", "\n".join(self._popup_findings(reuse_slot)))

    def test_osc_header_has_no_browse_cell(self):
        findings = validator.Findings()
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        defs = page["pageData"]["componentDefinitions"]["localComponentDefinitions"]
        for entry in defs:
            if "Header" in entry["key"] or "header" in entry["key"]:
                for child in entry["value"].get("componentsData", []):
                    name = child["componentData"]["name"]
                    self.assertNotIn("Browse", name)
                    self.assertNotIn("BROWSE", name)
                    self.assertNotEqual(child["componentData"]["type"], "oscHeaderBrowse")


if __name__ == "__main__":
    unittest.main()
