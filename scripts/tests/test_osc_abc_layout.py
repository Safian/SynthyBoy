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

    def _blocks(self, view, mask):
        """{Data handle of the first control: (definition, bounds)} of the page cells of settings view `view`, warp mask `mask`."""
        out = {}
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            if _visible(entry, view, mask):
                out[_data(entry)] = (entry["componentData"]["type"], _bounds(entry))
        return out

    def test_blocks_are_one_grid_of_equal_width_and_where_the_cpp_table_says(self):
        k2c, k1off, k2, k1c = ("oscNativeBlock_dial2_choice_316x84", "oscNativeBlock_dial_choice_316x84_off", "oscNativeBlock_dial_pair_316x84", "oscNativeBlock_dial_316x84")
        pb = "oscNativePageButton_176x56"
        col0, col1, row0, row1 = 256, 580, 320, 432
        # wavetable, sample, spectral, multisample: UNISON | PHASE (or RAND) / WARP 1 | WARP 2; the warp block with the type None is the read-only twin (the block does not move)
        for view in (4, 5, 7, 8):
            for mask, warp1, warp2 in ((3, k2c, k2c), (0, k1off, k1off), (1, k2c, k1off), (2, k1off, k2c)):
                cells = self._blocks(view, mask)
                self.assertEqual(cells["OscAbc6"], (k2c, (col0, row0, 316, 104)))     # UNISON: DETUNE, BLEND, voices text
                self.assertEqual(cells["OscAbc8"], (warp1, (col0, row1, 316, 104)))  # WARP 1
                self.assertEqual(cells["OscAbc10"], (warp2, (col1, row1, 316, 104))) # WARP 2
                self.assertEqual(cells["OscAbc5"], (pb, (1096, 564, 176, 56)))      # DETAIL
                self.assertEqual(cells["OscX7"], (pb, (912, 564, 176, 56)))         # OPTIONS: the same size and line as DETAIL
        cells = self._blocks(4, 3)
        self.assertEqual(cells["OscAbc13"], (k2, (col1, row0, 316, 104)))        # PHASE and RAND
        self.assertEqual(cells["OscAbc12"][1], (912, 72, 146, 48))              # FRAME
        self.assertEqual(cells["OscAbc15"][1], (912, 128, 128, 48))             # MAP
        for view in (5, 7):
            self.assertEqual(self._blocks(view, 3)["OscAbc13"], (k1c, (col1, row0, 316, 104)))   # PHASE
        self.assertEqual(self._blocks(8, 3)["OscAbc14"], (k1c, (col1, row0, 316, 104)))          # RAND
        # the right column: the controls and page buttons of the removed page
        right = {4: {"OscX7"}, 5: {"OscX1", "OscX2"}, 7: {"OscX3", "OscX4"}, 8: {"OscX0", "OscX11", "OscX12"}, 6: {"OscX5", "OscX6", "OscX13", "OscX17", "OscX14", "OscX15", "OscX16"}}
        for view, handles in right.items():
            cells = self._blocks(view, 3)
            for handle in handles:
                self.assertIn(handle, cells, f"view {view}: {handle} is not on the page")
        # granular: GRAIN (DENS, LENGTH) | RANDOM (OFFSET, DIR) / the WARP type field | PITCH
        cells = self._blocks(6, 3)
        self.assertEqual(cells["OscAbc13"], (k2, (col0, row0, 316, 104)))
        self.assertEqual(cells["OscAbc15"], (k2, (col1, row0, 316, 104)))
        self.assertEqual(cells["OscAbc8"][1], (col0, row1, 300, 58))
        self.assertEqual(cells["OscAbc17"][1], (col1, row1, 184, 58))
        self.assertEqual(cells["OscAbc5"], (pb, (1096, 564, 176, 56)))          # UNISON (the granular page's DETAIL)
        # every block of every page has the same width and stands in the 2 x 2 grid with 8 px gaps
        for view in VIEWS:
            for mask in range(4):
                for typ, b in self._blocks(view, mask).values():
                    if typ in (k2c, k1off, k2, k1c):
                        self.assertEqual((b[2], b[3]), (316, 104))
                        self.assertIn(b[0], (col0, col1))
                        self.assertIn(b[1], (row0, row1))
        self.assertEqual(col1 - (col0 + 316), 8)
        self.assertEqual(row1 - (row0 + 104), 8)
        tune = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativeTune"]["componentsData"]}
        self.assertEqual(tune["tune_oct"], (8, 210, 112, 32))
        self.assertEqual(tune["tune_track"], (8, 282, 125, 48))
        self.assertNotIn("tune_more", tune)
        level = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativeLevelLayer"]["componentsData"]}
        pan = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativePanLayer"]["componentsData"]}
        self.assertEqual(level["Osc Native Level Osc B"], (8, 72, 202, 48))
        self.assertEqual(pan["Osc Native Pan Osc C"], (8, 128, 202, 48))

    def test_every_value_text_belongs_to_the_control_of_its_dial(self):
        """Per view: a block dial's knob handle and its value Label handle are one handle, its caption alias names the same Parameter as the Data alias, and the Parameter of a value text has no
        replacementStrings in TUI.json (the host draws those instead of the display: a BLEND on Parameter 2987 read 'Digital Hash')."""
        replaced = {int(e["key"].split()[1]) for e in self.tui["pageData"]["replacementStrings"] if e["key"].startswith("Parameter ")}
        layer = next(e for e in self.defs["oscNativeSettingsLayer"]["componentsData"] if e["componentData"]["name"] == "Osc ABC")
        alias = {m["key"]: m["value"] for m in layer["handle remapping"]["map"]}
        def number(value):
            return int(value.split("Parameter ")[1])
        blocks = ("oscNativeBlock_dial2_choice_316x84", "oscNativeBlock_dial_choice_316x84_off", "oscNativeBlock_dial_pair_316x84", "oscNativeBlock_dial_316x84")
        checked = 0
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            typ = entry["componentData"]["type"]
            if typ not in blocks:
                continue
            comps = self.defs[typ]["componentsData"]
            knobs = {c["componentData"]["data"]["handleName"] for c in comps if c["componentData"]["type"] == "Knob"}
            values = {c["componentData"]["data"]["handleName"] for c in comps if c["componentData"]["name"] in ("value", "value2")}
            self.assertEqual(knobs, values, typ)
            remap = {m["key"]: m["value"] for m in entry["handle remapping"]["map"]}
            pairs = [("Dial", "Caption"), ("Dial2", "Caption2")] if typ != "oscNativeBlock_dial_pair_316x84" and typ != "oscNativeBlock_dial_316x84" else [("Data", "Caption"), ("Data2", "Caption2")]
            for dial, caption in pairs:
                if dial not in remap:
                    continue
                checked += 1
                data = alias.get(remap[dial], remap[dial])
                self.assertEqual(number(data), number(alias[remap[caption]]), f"{entry['componentData']['name']}: {dial} and its caption are two controls")
                self.assertNotIn(number(data), replaced, f"{entry['componentData']['name']}: the value text of {dial} (Parameter {number(data)}) has replacement strings")
        self.assertGreater(checked, 30)
        # the controls of the right column that show a value (the number cells, the granular dials) too
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            if entry["componentData"]["type"] in ("oscNativeSetting_number_176x48", "oscNativeSetting_dial_uni_side_278x48") and "OscX" in str(entry["handle remapping"]):
                remap = {m["key"]: m["value"] for m in entry["handle remapping"]["map"]}
                self.assertNotIn(number(alias[remap["Data"]]), replaced, entry["componentData"]["name"])
                self.assertEqual(number(alias[remap["Data"]]), number(alias[remap["Caption"]]), entry["componentData"]["name"])

    def test_block_definitions(self):
        for key in ("oscNativeBlock_dial2_choice_316x84", "oscNativeBlock_dial_choice_316x84_off"):
            comps = {c["componentData"]["name"]: c for c in self.defs[key]["componentsData"]}
            order = [c["componentData"]["name"] for c in self.defs[key]["componentsData"]]
            self.assertEqual(_bounds(comps["name"])[0], _bounds(comps["value"])[0])
            self.assertEqual(_bounds(comps["name"])[0], _bounds(comps["choice"])[0])   # the caption, the value and the choice text stand at one x
            self.assertEqual(order[-1], "list open")   # the Button is the last in paint order: no Label above it takes its touch
            opener, knob = _bounds(comps["list open"]), _bounds(comps["knob"])
            self.assertGreaterEqual(opener[0], knob[0] + knob[2])   # the opener does not cover the dial
            self.assertLessEqual(opener[0] + opener[2], 316)
        two = {c["componentData"]["name"]: c for c in self.defs["oscNativeBlock_dial2_choice_316x84"]["componentsData"]}
        self.assertEqual(_bounds(two["name2"])[0], _bounds(two["value2"])[0])
        off = {c["componentData"]["name"]: c for c in self.defs["oscNativeBlock_dial_choice_316x84_off"]["componentsData"]}
        self.assertEqual(off["knob"]["componentData"]["data"]["dragOrientation"], "None")
        self.assertEqual(off["list open"]["bounds"]["acceptsHWFocus"], "Yes")   # only the dial is read-only, the type stays choosable
        for key in ("oscNativeBlock_dial_pair_316x84", "oscNativeBlock_dial_316x84"):
            pair = {c["componentData"]["name"]: c for c in self.defs[key]["componentsData"]}
            self.assertEqual(_bounds(pair["name"])[0], _bounds(pair["value"])[0])
            names = ("name", "value", "title") + (("name2", "value2") if "name2" in pair else ())
            if "name2" in pair:
                self.assertEqual(_bounds(pair["name2"])[0], _bounds(pair["value2"])[0])
            for name in names:
                self.assertTrue(pair[name]["componentData"]["data"]["textStyle"]["justification"].startswith("left"))
        button = [c["componentData"]["name"] for c in self.defs["oscNativePageButton_176x56"]["componentsData"]]
        self.assertEqual(button[-1], "page")   # the page button's Button is the last: its Label does not take the touch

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
