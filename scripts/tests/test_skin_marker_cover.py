#!/usr/bin/env python3
# SynthyBoy - unit tests for the skin page-marker cover check (a later opaque component hides the markers the plugin reads: the tab shows no view).
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
sys.path.insert(0, str(ROOT / "scripts" / "tests"))
import validate_synthyboy_skin as validator  # noqa: E402
from test_skin_label_overlap import _definition, _entry, _page, _tab  # noqa: E402


def _opaque_definition(entries):
    definition = _definition(entries)
    for side in ("focussed", "unfocussed"):
        definition["backgroundData"][side]["colour"] = "ff090d19"
    return definition


def _give_screen_top_a_ground(page, tabs):
    """The shipped pages paint no full-page ground. Give the `Screen Top` definition of each tab one, the fault these checks exist for."""
    definitions = {d["key"]: d["value"] for d in page["componentDefinitions"]["localComponentDefinitions"]}
    for tab in page["tabs"]:
        if tab["tabName"] in tabs:
            top = next(e for e in tab["componentDefinition"]["componentsData"] if e["componentData"]["name"] == "Screen Top")
            definition = definitions[top["componentData"]["type"]]
            for side in ("focussed", "unfocussed"):
                definition["backgroundData"][side]["colour"] = "ff090d19"


MODULATION_TABS = [f"LFO {i}" for i in range(1, 11)] + [f"RND {i}" for i in range(1, 5)]


class TestSkinMarkerCover(unittest.TestCase):
    def _page(self, order):
        entries = {
            "marker": _entry("Overlay Marker x left", "Image", "33 1 6 6"),
            "cover": _entry("Screen Top", "opaqueScreen", "0 0 1280 628"),
        }
        return _page([_tab("T", [entries[name] for name in order])], {"opaqueScreen": _opaque_definition([])})

    def test_opaque_component_after_a_marker_is_reported(self):
        covers = validator.find_marker_covers(self._page(["marker", "cover"]))
        self.assertEqual([(c["tab"], c["cover_name"], c["marker"]) for c in covers], [("T", "Screen Top", "Overlay Marker x left")])

    def test_opaque_component_in_front_of_the_marker_is_fine(self):
        self.assertEqual(validator.find_marker_covers(self._page(["cover", "marker"])), [])

    def test_gated_or_clear_component_is_fine(self):
        page = self._page(["marker", "cover"])
        page["tabs"][0]["componentDefinition"]["componentsData"][1]["bounds"]["additionalInvalidatingHandles"] = ["Parameter 1"]
        self.assertEqual(validator.find_marker_covers(page), [])
        clear = _page([_tab("T", [_entry("Overlay Marker x left", "Image", "33 1 6 6"), _entry("Screen Top", "clearScreen", "0 0 1280 628")])],
                      {"clearScreen": _definition([])})
        self.assertEqual(validator.find_marker_covers(clear), [])

    def test_real_skin_has_no_marker_cover(self):
        findings = validator.Findings()
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", findings)
        self.assertEqual(findings.errors, [])
        self.assertEqual(validator.find_marker_covers(page["pageData"]), [])

    def test_real_skin_with_screen_top_moved_behind_the_markers_is_reported(self):
        """An opaque `Screen Top` must not paint after the markers of a tab."""
        findings = validator.Findings()
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", findings)["pageData"]
        tab = next(t for t in page["tabs"] if t["tabName"] == "LFO 9")
        comps = tab["componentDefinition"]["componentsData"]
        _give_screen_top_a_ground(page, ["LFO 9"])
        names = [c["componentData"]["name"] for c in comps]
        comps.insert(names.index("Overlay Marker lfo9 right") + 1, comps.pop(names.index("Screen Top")))
        covers = validator.find_marker_covers(page)
        self.assertEqual({(c["tab"], c["cover_name"]) for c in covers}, {("LFO 9", "Screen Top")})

    def test_shared_modulation_editor_is_not_covered_by_any_main_page(self):
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", validator.Findings())["pageData"]
        self.assertEqual(validator.find_modulation_editor_covers(page), [])

        # An opaque page ground without its parent gate, on every LFO and RND tab.
        _give_screen_top_a_ground(page, MODULATION_TABS)
        self.assertEqual(validator.find_modulation_editor_covers(page), [])
        affected = set()
        for tab in page["tabs"]:
            if tab["tabName"].startswith(("LFO ", "RND ")):
                affected.add(tab["tabName"])
                top = next(e for e in tab["componentDefinition"]["componentsData"] if e["componentData"]["name"] == "Screen Top")
                top["bounds"].pop("additionalInvalidatingHandles")
        self.assertEqual({tab for tab, _, _ in validator.find_modulation_editor_covers(page)}, affected)
        self.assertEqual(len(affected), 14)

    def test_same_view_gate_does_not_make_two_opaque_pages_exclusive(self):
        page = validator.load_skin_tui(ROOT / "skin" / "TUI.json", validator.Findings())["pageData"]
        tab = next(t for t in page["tabs"] if t["tabName"] == "LFO 1")
        top = next(e for e in tab["componentDefinition"]["componentsData"] if e["componentData"]["name"] == "Screen Top")
        _give_screen_top_a_ground(page, ["LFO 1"])
        gate = top["bounds"]["additionalInvalidatingHandles"][0]
        top["bounds"]["additionalInvalidatingHandles"] = [gate.replace("IndexedEnabling/0/", "IndexedEnabling/3/")]
        self.assertEqual([tab for tab, _, _ in validator.find_modulation_editor_covers(page)], ["LFO 1"])


if __name__ == "__main__":
    unittest.main()
