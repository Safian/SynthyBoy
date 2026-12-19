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
sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_list_container import generate  # noqa: E402


def panel_skin():
    """The skin of the panel list container (the repository skin is the popup one): the panel tests read it."""
    return generate("panel")

CHOICE_OPEN = host_params.parameter("kChoiceListOpen")   # "Choice List Open": the open flag of the list panel
CHOICE_OPEN_KEY = CHOICE_OPEN
LIST_CLOSE = host_params.parameter("kListClose")
LIST_TITLE = host_params.parameter("kListTitle")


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

    def test_list_panel_and_openers(self):
        from PIL import Image

        findings = validator.Findings()
        page = validator.load_skin_tui(panel_skin() / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        pd = page["pageData"]
        defs = {d["key"]: d["value"] for d in pd["componentDefinitions"]["localComponentDefinitions"]}

        for obsolete in ("nativeListModal", "oscNativeList", "nativeListRow_640x72", "modNative_list_1200x56"):
            self.assertNotIn(obsolete, defs)

        row_def = defs["nativeListRow_426x50"]
        self.assertEqual(row_def["actions"][0]["onAction"], "Enter Pressed")
        self.assertEqual(row_def["actions"][0]["handler"], "Toggle Switch")
        row_children = [c["componentData"] for c in row_def["componentsData"]]
        # no current-row marker: the row that holds the current value is drawn in the heavier weight, every other row in the regular one
        self.assertEqual([c["name"] for c in row_children], ["Focus", "Value", "Value current", "Arrow", "Tap"])
        weight = {c["componentData"]["name"]: c["componentData"]["data"]["textStyle"]["font"] for c in row_def["componentsData"] if c["componentData"]["name"].startswith("Value")}
        self.assertEqual({k: (f["name"], f["style"], f["height"]) for k, f in weight.items()},
                         {"Value": ("Titillium Web", "Regular", 36.0), "Value current": ("Titillium Web", "Bold", 36.0)})
        value, value_current = row_def["componentsData"][1], row_def["componentsData"][2]
        self.assertEqual(value["bounds"]["bounds"], value_current["bounds"]["bounds"])   # same text handle and bounds: the two labels never differ in place
        self.assertEqual(value["componentData"]["data"]["handleName"], value_current["componentData"]["data"]["handleName"])
        # the gates: the heavy label is shown only while the row's current flag is 1, the regular one only while it is 0 (IndexedEnabling forms, proven on the XL for the old marker and `Title`)
        for comp, alias in ((value, "NotCurrent"), (value_current, "Current")):
            self.assertEqual(comp["bounds"]["showWhenDataModelInvalid"], "Hide")
            self.assertEqual(comp["bounds"]["additionalInvalidatingHandles"], [alias])
        self.assertEqual(row_children[-1]["type"], "Button")
        self.assertEqual(row_def["componentsData"][-1]["bounds"]["acceptsHWFocus"], "No")

        panel_def = defs["nativeListPanel"]
        children = panel_def["componentsData"]
        self.assertNotIn("nativeListOverlay", defs)
        self.assertNotIn("MenuOverlay", [c["componentData"]["type"] for c in children])
        # the scrim behind the drawer: a tap beside it writes "List Close"
        self.assertEqual(children[0]["componentData"]["name"], "List Close")
        self.assertEqual(children[0]["componentData"]["type"], "Button")
        self.assertEqual(children[0]["bounds"]["bounds"], "0 0 1280 800")
        self.assertEqual({m["key"]: m["value"] for m in children[0]["handle remapping"]["map"]}, {"Data": f"ResetOnGestureEnd/{LIST_CLOSE}"})
        self.assertEqual(children[1]["componentData"]["name"], "panel")
        self.assertEqual(children[1]["bounds"]["bounds"], "0 110 426 628")   # inside the tab (screen y 110 .. 738)

        names = [c["componentData"]["name"] for c in children]
        # the title bar and the List Title label (the display text of "List Title") come after the drawer; only the deeper level keeps its back arrow row
        self.assertEqual(names, ["List Close", "panel", "Title Deeper", "Back Arrow",
                                 "Row 1", "Row 2", "Row 3", "Row 4", "Row 5", "Row 6", "Row 7", "Row 8", "Row 9", "Row 10",
                                 "PREVIOUS", "NEXT", "title bar", "List Title"])
        self.assertEqual(children[-2]["bounds"]["bounds"], "0 110 426 72")
        self.assertEqual({m["key"]: m["value"] for m in children[-1]["handle remapping"]["map"]}, {"Data": LIST_TITLE})
        # ten rows of 50 px under the 72 px title bar: rows 1..7 keep their Parameter numbers, rows 8 and 9 sit in the appended host cells 4052..4059, row 10 in 4060..4063
        gate_of = lambda k: _number(f"modBoardOffset (modboard::ListRowGate + {k})")
        current_of = lambda k: _number(f"kListCurrent + {k}" if k < 7 else f"kListMore + {k - 7}" if k < 9 else "kListLate")
        arrow_of = lambda k: _number(f"kListState + {k}" if k < 7 else f"kListMore + {k - 7 + 2}" if k < 9 else "kListLate + 1")
        data_of = lambda k: _number(f"modBoardOffset (modboard::ListRow + {k})")
        for k in range(10):
            row_entry = children[4 + k]
            self.assertEqual(row_entry["componentData"]["type"], "nativeListRow_426x50")
            self.assertEqual(row_entry["bounds"]["bounds"], f"0 {182 + 50 * k} 426 50")
            self.assertEqual(row_entry["bounds"]["acceptsHWFocus"], "Yes")
            self.assertEqual(row_entry["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/Parameter {gate_of(k)}"])
            rmap = {m["key"]: m["value"] for m in row_entry["handle remapping"]["map"]}
            self.assertEqual(rmap["Current"], f"IndexedEnabling/1/2/Parameter {current_of(k)}")
            self.assertEqual(rmap["NotCurrent"], f"IndexedEnabling/0/2/Parameter {current_of(k)}")
            self.assertEqual(rmap["Arrow"], f"IndexedEnabling/1/2/Parameter {arrow_of(k)}")
            self.assertEqual(rmap["Data"], f"FromGesture/Parameter {data_of(k)}")
        self.assertEqual(children[4 + 9]["bounds"]["bounds"], "0 632 426 50")   # row 10 ends at y 682
        # the pager is ONE row at y 682..738 (the tab's last row): « (previous, left) and » (next, right), two equal halves, each its own gate
        for index, (key, bounds, image, arrow_x, data, gate) in zip((14, 15), (
                ("nativeListPager_prev_213x56", "0 682 213 56", "native_list_pager_prev.png", 10, _number("modBoardOffset (modboard::ListPrev)"), _number("kListState + liststate::kHasPrev")),
                ("nativeListPager_next_213x56", "213 682 213 56", "native_list_pager_next.png", 147, _number("modBoardOffset (modboard::ListNext)"), _number("kListState + liststate::kHasNext")))):
            entry = children[index]
            self.assertEqual(entry["componentData"]["type"], key)
            self.assertEqual(entry["bounds"]["bounds"], bounds)
            self.assertGreaterEqual(int(bounds.split()[2]), 56)
            self.assertGreaterEqual(int(bounds.split()[3]), 50)
            self.assertEqual(entry["bounds"]["acceptsHWFocus"], "Yes")
            self.assertEqual(entry["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/Parameter {gate}"])
            self.assertEqual({m["key"]: m["value"] for m in entry["handle remapping"]["map"]}, {"Data": f"FromGesture/Parameter {data}"})
            pager = defs[key]
            self.assertEqual(pager["actions"][0]["handler"], "Toggle Switch")
            parts = {c["componentData"]["name"]: c for c in pager["componentsData"]}
            self.assertEqual(list(parts), ["Focus", "Arrow", "Tap"])
            self.assertEqual(parts["Arrow"]["componentData"]["data"]["image"], image)
            self.assertEqual(parts["Arrow"]["bounds"]["bounds"], f"{arrow_x} 8 56 40")
            self.assertEqual(parts["Tap"]["componentData"]["data"]["onImage"], "native_button_hit.png")
            self.assertEqual(parts["Tap"]["bounds"]["bounds"], "0 0 213 56")
            self.assertTrue((ROOT / "skin" / image).exists())
        self.assertFalse((ROOT / "skin" / "native_list_row_arrow_left.png").exists())
        for gone in ("native_action_b807511dedf7f804b560.png", "native_action_7968786b3e2720a2d176.png"):
            self.assertFalse((ROOT / "skin" / gone).exists())
        self.assertFalse((ROOT / "skin" / "osc_warp_row_selection.png").exists())
        for nav_idx in (3,):
            self.assertEqual(children[nav_idx]["bounds"]["acceptsHWFocus"], "Yes")

        for tab in pd["tabs"]:
            for entry in tab["componentDefinition"]["componentsData"]:
                self.assertNotIn(entry["componentData"]["type"], ("nativeListModal", "oscNativeList", "modNative_list_1200x56"))
                self.assertNotIn("Parameter 3556", json.dumps(entry))

    def test_there_is_one_list_panel(self):
        # ONE panel for every list: `nativeListPanel`, the LAST component of every tab, gated on kChoiceListOpen; no host popup, no per-title copy, no opener variant.
        findings = validator.Findings()
        page = validator.load_skin_tui(panel_skin() / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        defs = {d["key"]: d["value"] for d in page["pageData"]["componentDefinitions"]["localComponentDefinitions"]}
        self.assertNotIn("nativeListOverlay", defs)
        self.assertEqual([k for k in defs if k.startswith("nativeListOverlay")], [])
        for key, definition in defs.items():
            for action in definition.get("actions", []):
                if action.get("handler") == "Show Overlay":
                    self.assertTrue(action.get("additionalData", "").startswith("fx editor number menu"), key)
        tabs = page["pageData"]["tabs"]
        self.assertEqual(len(tabs), 37)
        for tab in tabs:
            last = tab["componentDefinition"]["componentsData"][-1]
            self.assertEqual(last["componentData"]["type"], "nativeListPanel", tab["tabName"])
            self.assertEqual(last["bounds"]["bounds"], "0 -110 1280 800")
            self.assertEqual(last["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/{CHOICE_OPEN_KEY}"])
            self.assertEqual({m["key"]: m["value"] for m in last["handle remapping"]["map"]}, {"Data": CHOICE_OPEN_KEY})
        self.assertNotIn(CHOICE_OPEN_KEY, [r["key"] for r in page["pageData"]["replacementStrings"]])
        for key in ("NativeInactive playOscSourceTitled", "NativeActive playOscSourceTitled", "oscHeaderAbc"):
            self.assertEqual([a for a in defs[key].get("actions", []) if a.get("handler") == "Show Overlay"], [], key)

    def _panel_findings(self, mutate):
        """The validator's panel rules on a copy of the real skin page after `mutate(page_data)`."""
        findings = validator.Findings()
        page = validator.load_skin_tui(panel_skin() / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        mutate(page["pageData"])
        findings = validator.Findings()
        definitions = page["pageData"]["componentDefinitions"]["localComponentDefinitions"]
        validator.check_choice_lists(page["pageData"], definitions, findings)
        return [msg for _, msg in findings.errors]

    def test_validator_requires_a_grain_length_division_opener(self):
        opener = host_params.list_open("oscDetailMenuOffset (1)")["oscDetailMenuOffset (1)"]

        def remove_opener(pd):
            definitions = pd["componentDefinitions"]["localComponentDefinitions"]
            tile = next(d["value"] for d in definitions if d["key"] == "oscDetailTile_r1_c5")
            tile["componentsData"] = [
                part for part in tile["componentsData"]
                if {"key": "ListOpen", "value": opener} not in part["handle remapping"]["map"]
            ]

        self.assertIn("has no opener in the skin", "\n".join(self._panel_findings(remove_opener)))

    def test_validator_rejects_an_opener_bound_to_a_reserved_slot(self):
        params, handles = validator.choice_list_table()
        self.assertEqual(params[53], -1)
        self.assertEqual(handles[53], -1)
        # Model a reserved opener that was mistakenly exported on the host list.
        reserved = params[53] = max(params) + 1
        old = host_params.list_open("kOscDetail + 22")["kOscDetail + 22"]

        def reuse_slot(pd):
            definitions = pd["componentDefinitions"]["localComponentDefinitions"]
            setup = next(d["value"] for d in definitions if d["key"] == "oscNativeSetup")
            stack = next(part for part in setup["componentsData"] if part["componentData"]["name"] == "Stack intervals")
            entry = next(m for m in stack["handle remapping"]["map"] if m["key"] == "ListOpen")
            self.assertEqual(entry["value"], old)
            entry["value"] = f"ResetOnGestureEnd/Parameter {reserved}"

        with patch.object(validator, "choice_list_table", return_value=(params, handles)):
            self.assertIn("opens reserved choice list slot 53", "\n".join(self._panel_findings(reuse_slot)))

    def test_validator_rejects_a_host_popup_opener(self):
        def mutate(pd):
            definitions = pd["componentDefinitions"]["localComponentDefinitions"]
            opener = next(d["value"] for d in definitions if d["key"] == "nativeListTrigger")
            opener["actions"].append({"version": 1, "onAction": "Mouse Down", "handler": "Show Overlay", "handleName": "Data", "additionalData": "nativeListOverlay"})
        self.assertTrue(any("opens the host popup nativeListOverlay" in msg for msg in self._panel_findings(mutate)))

    def test_validator_rejects_a_misplaced_or_ungated_panel(self):
        def not_last(pd):
            components = pd["tabs"][0]["componentDefinition"]["componentsData"]
            components.append(components.pop(-2))   # a component after the panel
        self.assertTrue(any("must be the LAST component" in msg for msg in self._panel_findings(not_last)))

        def no_data(pd):
            pd["tabs"][1]["componentDefinition"]["componentsData"][-1]["handle remapping"]["map"] = []
        self.assertTrue(any("must map Data" in msg for msg in self._panel_findings(no_data)))

        def wrong_gate(pd):
            pd["tabs"][2]["componentDefinition"]["componentsData"][-1]["bounds"]["additionalInvalidatingHandles"] = ["IndexedEnabling/0/2/" + CHOICE_OPEN_KEY]
        self.assertTrue(any("gated on IndexedEnabling/1/2/" in msg for msg in self._panel_findings(wrong_gate)))

        def quantised(pd):
            pd["replacementStrings"].append({"key": CHOICE_OPEN_KEY, "value": ["-", "List", "-"]})
        self.assertTrue(any("quantise the flag" in msg for msg in self._panel_findings(quantised)))

        def clipped(pd):
            definitions = pd["componentDefinitions"]["localComponentDefinitions"]
            panel = next(d["value"] for d in definitions if d["key"] == "nativeListPanel")
            panel["componentsData"][-2]["bounds"]["bounds"] = "0 0 426 110"   # a title bar above the tab
        self.assertTrue(any("lies outside the tab" in msg for msg in self._panel_findings(clipped)))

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
