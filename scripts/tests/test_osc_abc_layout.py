#!/usr/bin/env python3
# SynthyBoy - the skin side of the Osc A / B / C page layout (owner, 2026-11-29): the cells of the page lie in their zones and do not overlap for every
# type and warp state, the cells sit where the C++ table (shell-mpc/overlay/osc_model.h `abcpage`, pinned by shell-mpc/overlay/tests/osc_layout_host.cpp) says,
# and the Sub and Noise cells are byte for byte what they were before the layout change.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import hashlib
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SKIN = ROOT / "skin"

# the settings view (Parameter 2978): 4 wavetable, 5 sample, 6 granular, 7 spectral, 8 multisample; the warp mask (Parameter 3003): bit 0 warp 1 applies, bit 1 warp 2
VIEWS = (4, 5, 6, 7, 8)
ZONES = {
    "left": (8, 72, 232, 548),
    "display": (256, 72, 640, 236),
    "rows": (256, 320, 640, 296),
    "right": (912, 72, 360, 548),
}
# SHA-256 over the Sub and Noise cells (settings layer cells of views 1 .. 3, the PAN and LEVEL layers of the Sub and the Noise, the messages of the Sub and Noise tabs) of origin/develop 394c25ce (the PAN and LEVEL cells with the place on the tab: layer origin plus the cell)
SUB_NOISE_SHA256 = "b412cf7f76fd0b78590ed07bae3d6405e39f08cb4ec5b4c42f3a1297ba2b596d"


def _definitions():
    out = {}
    for path in sorted(SKIN.glob("defs_*.json")):
        for entry in json.loads(path.read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]:
            out[entry["key"]] = entry["value"]
    return out


def _bounds(entry):
    return tuple(int(v) for v in entry["bounds"]["bounds"].split())


def _data(entry):
    for item in entry["handle remapping"]["map"]:
        if item["key"] == "Data":
            return item["value"]
    return None


def _visible(entry, view, mask):
    for gate in entry["bounds"].get("additionalInvalidatingHandles", []):
        parts = gate.split("/")
        if parts[-1] == "Parameter 2978" or parts[-1] == "Parameter 3003":
            value = view if parts[-1] == "Parameter 2978" else mask
            if parts[0] == "IndexedEnabling" and value != int(parts[1]):
                return False
            if parts[0] == "RangedEnabling" and not int(parts[1]) <= value <= int(parts[2]):
                return False
    return True


def _overlap(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def _inside(zone, r):
    return zone[0] <= r[0] and zone[1] <= r[1] and r[0] + r[2] <= zone[0] + zone[2] and r[1] + r[3] <= zone[1] + zone[3]


def _page_cells(defs, view, mask):
    """(name, bounds, zone) of every cell of the page of A / B / C of settings view `view`, warp mask `mask`."""
    cells = []
    for entry in defs["oscNativeAbcSettings"]["componentsData"]:
        if _visible(entry, view, mask):
            name = entry["componentData"]["name"] + " " + str(_data(entry))
            b = _bounds(entry)
            zone = "right" if b[0] >= 912 else "rows"
            cells.append((name, b, zone))
    for key, prefix in (("oscNativeLevelLayer", "Osc Native Level Osc A"), ("oscNativePanLayer", "Osc Native Pan Osc A")):
        (entry,) = [c for c in defs[key]["componentsData"] if c["componentData"]["name"] == prefix]
        cells.append((prefix, _bounds(entry), "left"))
    for entry in defs["oscNativeTune"]["componentsData"]:
        b = _bounds(entry)
        cells.append((entry["componentData"]["name"], b, "right" if b[0] >= 912 else "left"))
    return cells


def _sub_noise_signature(defs, tui):
    lines = []
    for entry in defs["oscNativeSettingsLayer"]["componentsData"]:
        if entry["componentData"]["name"] not in ("Osc ABC", "Osc ABC Header"):
            lines.append(json.dumps(entry, sort_keys=True))
    origin = {e["componentData"]["name"]: _bounds(e) for e in defs["oscNativeSurface"]["componentsData"]}
    for key, instance in (("oscNativePanLayer", "Osc Native Pan"), ("NativeInactive oscNativePanLayer", "Osc Native Pan"),
                          ("oscNativeLevelLayer", "Osc Native Level"), ("NativeInactive oscNativeLevelLayer", "Osc Native Level")):
        for entry in defs[key]["componentsData"]:
            if entry["componentData"]["name"].endswith((" Sub", " Noise")):
                b = _bounds(entry)   # the place on the tab: the origin of the layer instance plus the cell's own place
                lines.append(json.dumps([key, entry["componentData"], entry["handle remapping"], [origin[instance][0] + b[0], origin[instance][1] + b[1], b[2], b[3]],
                                         entry["bounds"].get("additionalInvalidatingHandles")], sort_keys=True))
    for tab in tui["pageData"]["tabs"]:
        if tab["tabName"] in ("Sub", "Noise"):
            lines.append(json.dumps(tab, sort_keys=True))
    return hashlib.sha256("\n".join(lines).encode()).hexdigest()


class OscAbcLayoutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.defs = _definitions()
        cls.tui = json.loads((SKIN / "TUI.json").read_text(encoding="utf-8"))

    def test_cells_lie_in_their_zones_and_do_not_overlap(self):
        for view in VIEWS:
            for mask in range(4):
                cells = _page_cells(self.defs, view, mask)
                for name, b, zone in cells:
                    self.assertTrue(_inside(ZONES[zone], b), f"view {view} mask {mask}: {name} {b} is outside the {zone} zone")
                for i, (n1, b1, _) in enumerate(cells):
                    for n2, b2, _ in cells[i + 1:]:
                        self.assertFalse(_overlap(b1, b2), f"view {view} mask {mask}: {n1} {b1} overlaps {n2} {b2}")
                for zone in ("display",):
                    for n, b, _ in cells:
                        self.assertFalse(_overlap(ZONES[zone], b), f"view {view}: {n} stands on the display")

    def test_wavetable_cells_are_where_the_cpp_table_says(self):
        expect = {
            "oscNativeSetting_action_detail_181x56": (1045, 564, 181, 56),
        }
        by_data = {}
        for name, b, _ in _page_cells(self.defs, 4, 3):
            by_data[name.split()[-1]] = b
        self.assertEqual(by_data["OscAbc5"], expect["oscNativeSetting_action_detail_181x56"])
        self.assertEqual(by_data["OscAbc6"], (256, 320, 181, 72))
        self.assertEqual(by_data["OscAbc7"], (580, 320, 184, 58))
        self.assertEqual(by_data["OscAbc12"], (912, 72, 146, 48))
        self.assertEqual(by_data["OscAbc13"], (256, 396, 136, 48))
        self.assertEqual(by_data["OscAbc14"], (580, 396, 138, 48))
        self.assertEqual(by_data["OscAbc15"], (912, 128, 128, 48))
        self.assertEqual(by_data["OscAbc8"], (256, 472, 300, 58))
        self.assertEqual(by_data["OscAbc9"], (580, 472, 184, 58))
        self.assertEqual(by_data["OscAbc10"], (256, 548, 300, 58))
        self.assertEqual(by_data["OscAbc11"], (580, 548, 184, 58))
        tune = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativeTune"]["componentsData"]}
        self.assertEqual(tune["tune_oct"], (8, 210, 112, 32))
        self.assertEqual(tune["tune_track"], (8, 282, 125, 48))
        self.assertEqual(tune["tune_more"], (912, 572, 125, 48))
        level = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativeLevelLayer"]["componentsData"]}
        pan = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativePanLayer"]["componentsData"]}
        self.assertEqual(level["Osc Native Level Osc B"], (8, 72, 202, 48))
        self.assertEqual(pan["Osc Native Pan Osc C"], (8, 128, 202, 48))

    def test_side_label_dials_have_both_labels_left_aligned_at_one_x(self):
        used = set()
        for key in ("oscNativeAbcSettings", "oscNativeLevelLayer", "oscNativePanLayer", "oscNativeTune"):
            for entry in self.defs[key]["componentsData"]:
                used.add(entry["componentData"]["type"])
        # the level / pan layers hold the compact cells (possibly behind a NativeInactive twin)
        for key in list(used):
            for entry in self.defs.get(key, {}).get("componentsData", []):
                used.add(entry["componentData"]["type"])
        checked = 0
        for key in sorted(used):
            comps = self.defs.get(key, {}).get("componentsData", [])
            if not any(c["componentData"]["type"] == "Knob" for c in comps):
                continue
            knob = [c for c in comps if c["componentData"]["type"] == "Knob"][0]
            labels = {c["componentData"]["name"]: c for c in comps if c["componentData"]["type"] == "Label"}
            if "name" not in labels or "value" not in labels:
                continue
            kb, nb, vb = _bounds(knob), _bounds(labels["name"]), _bounds(labels["value"])
            if nb[0] < kb[0] + kb[2]:
                continue   # the labels are not at the side of the knob
            checked += 1
            self.assertEqual(nb[0], vb[0], f"{key}: caption x {nb[0]} != value x {vb[0]}")
            for name in ("name", "value"):
                just = labels[name]["componentData"]["data"]["textStyle"]["justification"]
                self.assertTrue(just.startswith("left"), f"{key}: {name} label is '{just}'")
        self.assertGreater(checked, 4)

    def test_sub_and_noise_are_unchanged(self):
        self.assertEqual(_sub_noise_signature(self.defs, self.tui), SUB_NOISE_SHA256)
        pan = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativePanLayer"]["componentsData"]}
        self.assertEqual(pan["Osc Native Pan Sub"], (864, 580, 202, 48))
        self.assertEqual(pan["Osc Native Pan Noise"], (864, 580, 202, 48))


if __name__ == "__main__":
    unittest.main()
