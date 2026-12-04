#!/usr/bin/env python3
# SynthyBoy - unit tests for the skin passive-cover validator check.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import validate_synthyboy_skin as validator  # noqa: E402
sys.path.insert(0, str(ROOT))
from components.native.host_params import host_params  # noqa: E402

CHOICE_OPEN = host_params.parameter("kChoiceListOpen")   # "Choice List Open": the handle of the list popup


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

    def test_popup_list_overlay_and_openers(self):
        from PIL import Image

        findings = validator.Findings()
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        pd = page["pageData"]
        defs = {d["key"]: d["value"] for d in pd["componentDefinitions"]["localComponentDefinitions"]}

        for obsolete in ("nativeListModal", "oscNativeList", "nativeListRow_640x72", "modNative_list_1200x56"):
            self.assertNotIn(obsolete, defs)

        row_def = defs["nativeListRow_426x62"]
        self.assertEqual(row_def["actions"][0]["onAction"], "Enter Pressed")
        self.assertEqual(row_def["actions"][0]["handler"], "Toggle Switch")
        row_children = [c["componentData"] for c in row_def["componentsData"]]
        # no current-row marker (owner, 2026-12-01): the row that holds the current value is drawn in the heavier weight, every other row in the regular one
        self.assertEqual([c["name"] for c in row_children], ["Focus", "Value", "Value current", "Arrow", "Tap"])
        weight = {c["componentData"]["name"]: c["componentData"]["data"]["textStyle"]["font"] for c in row_def["componentsData"] if c["componentData"]["name"].startswith("Value")}
        self.assertEqual({k: (f["name"], f["style"], f["height"]) for k, f in weight.items()},
                         {"Value": ("Titillium Web", "Regular", 44.0), "Value current": ("Titillium Web", "SemiBold", 44.0)})
        value, value_current = row_def["componentsData"][1], row_def["componentsData"][2]
        self.assertEqual(value["bounds"]["bounds"], value_current["bounds"]["bounds"])   # same text handle and bounds: the two labels never differ in place
        self.assertEqual(value["componentData"]["data"]["handleName"], value_current["componentData"]["data"]["handleName"])
        # the gates: the heavy label is shown only while the row's current flag is 1, the regular one only while it is 0 (IndexedEnabling forms, proven on the XL for the old marker and `Title`)
        for comp, alias in ((value, "NotCurrent"), (value_current, "Current")):
            self.assertEqual(comp["bounds"]["showWhenDataModelInvalid"], "Hide")
            self.assertEqual(comp["bounds"]["additionalInvalidatingHandles"], [alias])
        self.assertEqual(row_children[-1]["type"], "Button")
        self.assertEqual(row_def["componentsData"][-1]["bounds"]["acceptsHWFocus"], "No")

        overlay_def = defs["nativeListOverlay"]
        children = overlay_def["componentsData"]
        self.assertEqual(children[0]["componentData"]["type"], "MenuOverlay")
        self.assertEqual(children[0]["componentData"]["data"]["actions"][0]["handler"], "Focus Lost")
        self.assertEqual(children[0]["bounds"]["bounds"], "0 0 1280 800")
        self.assertEqual(children[0]["bounds"]["acceptsHWFocus"], "Yes")
        # the popup's handle is the plugin's own (kChoiceListOpen) and has replacementStrings: the host closes the popup at a tap beside it only then (measured on the XL)
        self.assertEqual({m["key"]: m["value"] for m in children[0]["handle remapping"]["map"]}, {"Data": CHOICE_OPEN})
        self.assertEqual(children[1]["componentData"]["name"], "panel")
        self.assertEqual(children[1]["bounds"]["bounds"], "0 110 426 690")

        names = [c["componentData"]["name"] for c in children]
        # no flat-list title row any more (owner, 2026-12-01: the host title bar names the list through its own popup definition): only the deeper level keeps its back arrow row
        self.assertEqual(names, ["overlay", "panel", "Title Deeper", "Back Arrow",
                                 "Row 1", "Row 2", "Row 3", "Row 4", "Row 5", "Row 6", "Row 7", "Row 8", "Row 9", "Row 10",
                                 "PREVIOUS", "NEXT"])
        # ten rows of 62 px (owner, 2026-12-01): rows 1..7 keep their Parameter numbers, rows 8 and 9 sit in the appended host cells 4052..4059, row 10 in 4060..4063
        gate_of = lambda k: _number(f"modBoardOffset (modboard::ListRowGate + {k})")
        current_of = lambda k: _number(f"kListCurrent + {k}" if k < 7 else f"kListMore + {k - 7}" if k < 9 else "kListLate")
        arrow_of = lambda k: _number(f"kListState + {k}" if k < 7 else f"kListMore + {k - 7 + 2}" if k < 9 else "kListLate + 1")
        data_of = lambda k: _number(f"modBoardOffset (modboard::ListRow + {k})")
        for k in range(10):
            row_entry = children[4 + k]
            self.assertEqual(row_entry["componentData"]["type"], "nativeListRow_426x62")
            self.assertEqual(row_entry["bounds"]["bounds"], f"0 {112 + 62 * k} 426 62")
            self.assertEqual(row_entry["bounds"]["acceptsHWFocus"], "Yes")
            self.assertEqual(row_entry["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/Parameter {gate_of(k)}"])
            rmap = {m["key"]: m["value"] for m in row_entry["handle remapping"]["map"]}
            self.assertEqual(rmap["Current"], f"IndexedEnabling/1/2/Parameter {current_of(k)}")
            self.assertEqual(rmap["NotCurrent"], f"IndexedEnabling/0/2/Parameter {current_of(k)}")
            self.assertEqual(rmap["Arrow"], f"IndexedEnabling/1/2/Parameter {arrow_of(k)}")
            self.assertEqual(rmap["Data"], f"FromGesture/Parameter {data_of(k)}")
        self.assertEqual(children[4 + 9]["bounds"]["bounds"], "0 670 426 62")   # row 10 ends at y 732
        # the pager is ONE row at y 732..794 styled like the rows (62 px, same touch behaviour), no text (owner, 2026-12-01): « (previous, left) and » (next, right), two equal halves, each its own gate
        for index, (key, bounds, image, arrow_x, data, gate) in zip((14, 15), (
                ("nativeListPager_prev_213x62", "0 732 213 62", "native_list_pager_prev.png", 10, _number("modBoardOffset (modboard::ListPrev)"), _number("kListState + liststate::kHasPrev")),
                ("nativeListPager_next_213x62", "213 732 213 62", "native_list_pager_next.png", 147, _number("modBoardOffset (modboard::ListNext)"), _number("kListState + liststate::kHasNext")))):
            entry = children[index]
            self.assertEqual(entry["componentData"]["type"], key)
            self.assertEqual(entry["bounds"]["bounds"], bounds)
            self.assertGreaterEqual(int(bounds.split()[2]), 56)
            self.assertGreaterEqual(int(bounds.split()[3]), 56)
            self.assertEqual(entry["bounds"]["acceptsHWFocus"], "Yes")
            self.assertEqual(entry["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/Parameter {gate}"])
            self.assertEqual({m["key"]: m["value"] for m in entry["handle remapping"]["map"]}, {"Data": f"FromGesture/Parameter {data}"})
            pager = defs[key]
            self.assertEqual(pager["actions"][0]["handler"], "Toggle Switch")
            parts = {c["componentData"]["name"]: c for c in pager["componentsData"]}
            self.assertEqual(list(parts), ["Focus", "Arrow", "Tap"])
            self.assertEqual(parts["Arrow"]["componentData"]["data"]["image"], image)
            self.assertEqual(parts["Arrow"]["bounds"]["bounds"], f"{arrow_x} 6 56 40")
            self.assertEqual(parts["Tap"]["componentData"]["data"]["onImage"], "native_button_hit.png")
            self.assertEqual(parts["Tap"]["bounds"]["bounds"], "0 0 213 62")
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

    def test_title_popups_are_copies_named_by_their_openers(self):
        # One popup per title (owner + Neon, 2026-12-01; the host does not re-read a name the plugin changes): `nativeListOverlay_<slug>` is `nativeListOverlay` with the
        # MenuOverlay handle `WithName[<TITLE>]/kChoiceListOpen` (XL: the title bar shows the title, a tap beside still closes). Every other list keeps `nativeListOverlay` (SELECT).
        findings = validator.Findings()
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        defs = {d["key"]: d["value"] for d in page["pageData"]["componentDefinitions"]["localComponentDefinitions"]}
        self.assertNotIn("nativeListOverlaySource", defs)
        plain = defs["nativeListOverlay"]
        remap = lambda d: d["componentsData"][0]["handle remapping"]["map"]
        self.assertEqual(remap(plain), [{"key": "Data", "value": CHOICE_OPEN}])
        popups = {k: v for k, v in defs.items() if k.startswith("nativeListOverlay_")}
        self.assertGreater(len(popups), 20)
        for key, popup in popups.items():
            title = remap(popup)[0]["value"]
            self.assertTrue(title.startswith("WithName[") and title.endswith("]/" + CHOICE_OPEN), key)
            name = title[len("WithName["):-len("]/" + CHOICE_OPEN)]
            self.assertLessEqual(len(name), 31, key)
            # identical rows, pager, gates and handles: everything but the one remap value
            self.assertEqual(json.loads(json.dumps(popup).replace(title, CHOICE_OPEN)), plain, key)

        def opened_overlays(key):
            return [a.get("additionalData") for a in defs[key]["actions"] if a.get("handler") == "Show Overlay"]
        used = set()
        for key, definition in defs.items():
            names = opened_overlays(key)
            if not names:
                continue
            for name in names:
                self.assertTrue(name == "nativeListOverlay" or name in popups or name == "fx editor number menu", f"{key} names {name}")
            if "__" in key:   # a generated opener variant: both events open the popup of its title
                self.assertEqual(len(set(names)), 1, key)
                self.assertIn(names[0], popups, key)
                self.assertEqual([a["onAction"] for a in definition["actions"] if a.get("handler") == "Show Overlay"], ["Mouse Down", "Enter Pressed"], key)
                used.add(names[0])
        self.assertEqual(used, set(popups), "every generated popup has an opener")
        # the merged oscillator source list opens the SOURCE popup; the wrappers of the Play opener open nothing themselves
        self.assertEqual(opened_overlays("playOscSourceTitled__source"), ["nativeListOverlay_source"] * 2)
        for key in ("NativeInactive playOscSourceTitled", "NativeActive playOscSourceTitled", "oscHeaderAbc"):
            self.assertEqual(opened_overlays(key), [], key)

    def test_validator_rejects_list_open_without_show_overlay(self):
        findings = validator.Findings()
        page = {
            "replacementStrings": [
                {"key": "Parameter 2905", "value": []},
                {"key": "Parameter 2906", "value": []},
            ],
            "tabs": [],
        }
        defs = [
            {
                "key": "brokenOpener",
                "value": {
                    "actions": [],
                    "componentsData": [
                        {
                            "componentData": {
                                "name": "list open",
                                "type": "Button",
                                "data": {"handleName": "ListOpen"},
                            }
                        }
                    ],
                },
            }
        ]
        validator.check_choice_lists(page, defs, findings)
        self.assertTrue(any("without Mouse Down / Enter Pressed -> Show Overlay" in msg for _, msg in findings.errors))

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
