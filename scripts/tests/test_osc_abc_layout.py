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

# the settings view (Parameter 2978): 4 wavetable, 5 sample, 6 granular, 7 spectral, 8 multisample, 9 sub; the warp mask (Parameter 3003): bit 0 warp 1 applies, bit 1 warp 2
VIEWS = (4, 5, 6, 7, 8, 9)
ZONES = {
    "header": (0, 0, 1280, 56),
    "left": (8, 64, 252, 200),
    "display": (268, 64, 636, 428),
    "rows": (8, 500, 1264, 120),
    "right": (912, 64, 360, 428),
}
# SHA-256 over the Sub and Noise cells (settings layer cells of views 1 .. 3, the PAN and LEVEL layers of the Sub and the Noise, the Sub and Noise tabs with Overlay Background Sentinel before Screen Top for list z-order)
SUB_NOISE_SHA256 = "496c02a44b058ec010454d4759adabd76882eea1053226e0d4a6af0adc4282c7"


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
        if gate == "TrackWtGate" and view != 4:
            return False
        if gate == "TrackOtherGate" and not 5 <= view <= 8:
            return False
        if gate == "TuneOtherGate" and view == 9:
            return False
        if gate == "TuneSubGate" and view != 9:
            return False
    return True


def _overlap(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def _inside(zone, r):
    return zone[0] <= r[0] and zone[1] <= r[1] and r[0] + r[2] <= zone[0] + zone[2] and r[1] + r[3] <= zone[1] + zone[3]


def _page_cells(defs, view, mask):
    """(name, bounds, zone) of every cell of the page of A / B / C of settings view `view`, warp mask `mask`."""
    cells = []
    for entry in defs["oscHeaderAbc"]["componentsData"]:
        gates = entry["bounds"].get("additionalInvalidatingHandles", [])
        if "HdrOff" in gates or not _visible(entry, view, mask):
            continue
        cells.append(("hdr " + entry["componentData"]["type"] + " " + str(_data(entry)), _bounds(entry), "header"))
    for entry in defs["oscNativeAbcSettings"]["componentsData"]:
        if _visible(entry, view, mask):
            name = entry["componentData"]["name"] + " " + str(_data(entry))
            b = _bounds(entry)
            zone = "right" if b[0] >= 912 and b[1] < 500 else "rows"
            cells.append((name, b, zone))
    for key, prefix in (("oscNativeLevelLayer", "Osc Native Level Osc A"), ("oscNativePanLayer", "Osc Native Pan Osc A")):
        (entry,) = [c for c in defs[key]["componentsData"] if c["componentData"]["name"] == prefix]
        cells.append((prefix, _bounds(entry), "left"))
    for entry in defs["oscNativeTune"]["componentsData"]:
        if not _visible(entry, view, mask):
            continue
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
        # Display fills the exact remaining room between left, right, header and bottom band (8 px gaps).
        dx, dy, dw, dh = ZONES["display"]
        lx, ly, lw, lh = ZONES["left"]
        rx, ry, rw, rh = ZONES["right"]
        bx, by, bw, bh = ZONES["rows"]
        _, hy, _, hh = ZONES["header"]
        self.assertEqual(dx, lx + lw + 8)
        self.assertEqual(dx + dw + 8, rx)
        self.assertEqual(dy, hy + hh + 8)
        self.assertEqual(dy + dh + 8, by)
        for view in VIEWS:
            for mask in range(4):
                cells = _page_cells(self.defs, view, mask)
                for name, b, zone in cells:
                    self.assertTrue(_inside(ZONES[zone], b), f"view {view} mask {mask}: {name} {b} is outside the {zone} zone {ZONES[zone]}")
                for i, (n1, b1, _) in enumerate(cells):
                    for n2, b2, _ in cells[i + 1:]:
                        self.assertFalse(_overlap(b1, b2), f"view {view} mask {mask}: {n1} {b1} overlaps {n2} {b2}")
                for zone in ("display",):
                    for n, b, _ in cells:
                        self.assertFalse(_overlap(ZONES[zone], b), f"view {view}: {n} stands on the display")
        # Empty-state texts and LOAD button stay centred inside the display rectangle.
        load_cells = [e for e in self.defs["oscNativeDetail"]["componentsData"] if _data(e) in ("FromGesture/Parameter 3481", "FromGesture/Parameter 3482", "FromGesture/Parameter 3483")]
        self.assertEqual(len(load_cells), 3)
        for e in load_cells:
            b = _bounds(e)
            self.assertTrue(_inside(ZONES["display"], b))
            self.assertEqual(b[0] + b[2] // 2, dx + dw // 2)
        for tab in self.tui["pageData"]["tabs"]:
            if tab["tabName"] in ("Osc A", "Osc B", "Osc C", "Osc D"):
                by_name = {c["componentData"]["name"]: _bounds(c) for c in tab["componentDefinition"]["componentsData"]}
                self.assertEqual(by_name["Native Osc Missing Page"], (dx, dy, dw, 48))
                self.assertEqual(by_name["Native Osc Message"][0], dx)
                self.assertEqual(by_name["Native Osc Message"][2], dw)
                self.assertTrue(_inside(ZONES["display"], by_name["Native Osc Message"]))

    def _blocks(self, view, mask):
        """{Data handle of the first control: (definition, bounds)} of the page cells of settings view `view`, warp mask `mask`."""
        out = {}
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            if _visible(entry, view, mask):
                out[_data(entry)] = (entry["componentData"]["type"], _bounds(entry))
        return out

    def test_blocks_are_one_grid_of_equal_width_and_where_the_cpp_table_says(self):
        k2c, k1off, k2, k1c = ("oscNativeBlock_dial2_choice_310x120", "oscNativeBlock_dial_choice_310x120_off", "oscNativeBlock_dial_pair_310x120", "oscNativeBlock_dial_310x120")
        cols = (8, 326, 644, 962)
        row_y = 500
        # wavetable, sample, spectral, multisample: UNISON | PHASE (or RAND) | WARP 1 | WARP 2; the warp block with type None is the read-only twin (does not move)
        for view in (4, 5, 7, 8):
            for mask, warp1, warp2 in ((3, k2c, k2c), (0, k1off, k1off), (1, k2c, k1off), (2, k1off, k2c)):
                cells = self._blocks(view, mask)
                self.assertEqual(cells["OscAbc6"], (k2c, (cols[0], row_y, 310, 120)))     # UNISON: DETUNE, BLEND, voices text
                self.assertEqual(cells["OscAbc8"], (warp1, (cols[2], row_y, 310, 120)))   # WARP 1
                self.assertEqual(cells["OscAbc10"], (warp2, (cols[3], row_y, 310, 120)))  # WARP 2
                self.assertNotIn("OscAbc5", cells)
                self.assertNotIn("OscX7", cells)
        cells = self._blocks(4, 3)
        self.assertEqual(cells["OscAbc13"], (k2, (cols[1], row_y, 310, 120)))             # PHASE and RAND
        self.assertEqual(cells["OscAbc12"], ("oscNativeSetting_dial_uni_side_176x64", (1096, 64, 176, 64)))   # FRAME
        self.assertEqual(cells["OscAbc15"][1], (1096, 136, 128, 48))                      # MAP
        for view in (5, 7):
            self.assertEqual(self._blocks(view, 3)["OscAbc13"], (k1c, (cols[1], row_y, 310, 120)))   # PHASE
        self.assertEqual(self._blocks(8, 3)["OscAbc14"], (k1c, (cols[1], row_y, 310, 120)))          # RAND
        # the right column: position + MAP (wt) + TRACK + type controls / page buttons (OPTIONS / DETAIL are in the header)
        right = {4: set(), 5: {"OscX1", "OscX2"}, 7: {"OscX3", "OscX4"}, 8: {"OscX0", "OscX11", "OscX12"}, 6: {"OscX5", "OscX6", "OscX13", "OscX17", "OscX14", "OscX15", "OscX16"}}
        for view, handles in right.items():
            cells = self._blocks(view, 3)
            for handle in handles:
                self.assertIn(handle, cells, f"view {view}: {handle} is not on the page")
        # Sub type (view == 9): MONO toggle | PHASE (+ disabled RAND) | disabled WARP 1 | disabled WARP 2, disabled FRAME & MAP
        sub_cells = self._blocks(9, 0)
        self.assertEqual(sub_cells["OscX18"], ("oscNativeBlock_toggle_310x120", (cols[0], row_y, 310, 120)))
        self.assertEqual(sub_cells["OscAbc13"], ("oscNativeBlock_dial_uni_off_310x120", (cols[1], row_y, 310, 120)))
        self.assertEqual(sub_cells["OscAbc8"], ("oscNativeBlock_dial_choice_310x120_disabled", (cols[2], row_y, 310, 120)))
        self.assertEqual(sub_cells["OscAbc10"], ("oscNativeBlock_dial_choice_310x120_disabled", (cols[3], row_y, 310, 120)))
        self.assertEqual(sub_cells["OscAbc12"], ("oscNativeSetting_dial_uni_side_176x64_disabled", (1096, 64, 176, 64)))
        # granular: GRAIN (DENS, LENGTH) | RANDOM (OFFSET, DIR) | WARP type | PITCH in the one bottom row
        cells = self._blocks(6, 3)
        self.assertEqual(cells["OscAbc13"], (k2, (cols[0], row_y, 310, 120)))
        self.assertEqual(cells["OscAbc15"], (k2, (cols[1], row_y, 310, 120)))
        self.assertEqual(cells["OscAbc8"][1], (cols[2], 531, 300, 58))
        self.assertEqual(cells["OscAbc17"], ("oscNativeSetting_dial_uni_side_176x64", (cols[3], 528, 176, 64)))
        # every dial block stands in the one-row 4-column bottom band with 8 px gaps
        row_defs = (k2c, k1off, k2, k1c, "oscNativeBlock_toggle_310x120", "oscNativeBlock_dial_uni_off_310x120", "oscNativeBlock_dial_choice_310x120_disabled")
        for view in VIEWS:
            for mask in range(4):
                for typ, b in self._blocks(view, mask).values():
                    if typ in row_defs:
                        self.assertEqual((b[1], b[2], b[3]), (row_y, 310, 120))
                        self.assertIn(b[0], cols)
        for i in range(3):
            self.assertEqual(cols[i + 1] - (cols[i] + 310), 8)
        # left column 2 x 3 grid: LEVEL | PAN, OCT | SEM, FIN | CRS
        level = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativeLevelLayer"]["componentsData"]}
        pan = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativePanLayer"]["componentsData"]}
        for lbl in ("Osc A", "Osc B", "Osc C", "Osc D"):
            self.assertEqual(level[f"Osc Native Level {lbl}"], (8, 64, 122, 64))
            self.assertEqual(pan[f"Osc Native Pan {lbl}"], (138, 64, 122, 64))
        tune_entries = self.defs["oscNativeTune"]["componentsData"]
        tune = {e["componentData"]["name"]: _bounds(e) for e in tune_entries if not e["componentData"]["name"].startswith("tune_track")}
        self.assertEqual(tune["tune_oct"], (8, 160, 122, 48))
        self.assertEqual(tune["tune_sem"], (138, 160, 122, 48))
        self.assertEqual(tune["tune_sem_disabled"], (138, 160, 122, 48))
        self.assertEqual(tune["tune_fin"], (8, 216, 122, 48))
        self.assertEqual(tune["tune_fin_disabled"], (8, 216, 122, 48))
        self.assertEqual(tune["tune_crs"], (138, 216, 122, 48))
        tracks = [(_bounds(e), e["bounds"].get("additionalInvalidatingHandles", [])) for e in tune_entries if e["componentData"]["name"].startswith("tune_track")]
        self.assertIn(((1096, 192, 125, 48), ["TrackWtGate"]), tracks)
        self.assertIn(((1096, 136, 125, 48), ["TrackOtherGate"]), tracks)
        self.assertIn(((1096, 192, 125, 48), ["TuneSubGate"]), tracks)
        self.assertNotIn("tune_more", tune)
        # touch targets: left tune grid, header buttons, right column controls all >= 40 px high
        for k in ("tune_oct", "tune_sem", "tune_fin", "tune_crs"):
            self.assertGreaterEqual(tune[k][3], 40)
        for tb, _ in tracks:
            self.assertGreaterEqual(tb[3], 40)
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            self.assertGreaterEqual(_bounds(entry)[3], 40, entry["componentData"]["name"])

    def test_header_options_detail_and_route_use_expected_components(self):
        hdr = self.defs["oscHeaderAbc"]
        self.assertTrue(hdr.get("ignoreMousePresses", False))
        entries = hdr["componentsData"]
        active = {(_data(e), e["componentData"]["type"]): _bounds(e) for e in entries if "HdrOff" not in e["bounds"].get("additionalInvalidatingHandles", [])}
        self.assertEqual(active[("HdrSource", "oscHeaderTable")], (359, 8, 580, 40))
        self.assertEqual(active[("HdrSource", "oscHeaderSource")], (359, 8, 580, 40))
        self.assertNotIn("oscHeaderBrowse", self.defs)
        self.assertNotIn(("HdrBrowse", "oscHeaderBrowse"), active)
        self.assertEqual(active[("HdrOptions", "oscHeaderOptions")], (947, 8, 83, 40))
        self.assertEqual(active[("HdrDetail", "oscHeaderDetail")], (1038, 8, 76, 40))
        self.assertEqual(active[("HdrDetail", "oscHeaderUnison")], (1038, 8, 76, 40))
        self.assertEqual(active[("HdrRoute", "NativeActive filterSelectorRoute_150x40")], (1122, 8, 150, 40))
        # Header focus chain: wrapper children use Children, action/opener buttons inside header definitions use Yes
        for key in ("oscHeaderOptions", "oscHeaderDetail", "oscHeaderUnison"):
            btn = self.defs[key]["componentsData"][0]
            self.assertEqual(btn["bounds"]["acceptsHWFocus"], "Yes", key)
            self.assertGreaterEqual(_bounds(btn)[3], 40, key)
        route_face = next(c for c in self.defs["filterSelectorRoute_150x40"]["componentsData"] if c["componentData"]["type"] == "Image")
        self.assertEqual(route_face["componentData"]["data"]["image"], "filter_selector_route_150x40.png")
        route_open = next(c for c in self.defs["filterSelectorRoute_150x40"]["componentsData"] if c["componentData"]["type"] == "Button")
        self.assertEqual(route_open["bounds"]["acceptsHWFocus"], "Yes")

    def test_every_value_text_belongs_to_the_control_of_its_dial(self):
        """Per view: a block dial's knob handle and its value Label handle are one handle, its caption alias names the same Parameter as the Data alias, and the Parameter of a value text has no
        replacementStrings in TUI.json (the host draws those instead of the display: a BLEND on Parameter 2987 read 'Digital Hash')."""
        replaced = {int(e["key"].split()[1]) for e in self.tui["pageData"]["replacementStrings"] if e["key"].startswith("Parameter ")}
        layer = next(e for e in self.defs["oscNativeSettingsLayer"]["componentsData"] if e["componentData"]["name"] == "Osc ABC")
        alias = {m["key"]: m["value"] for m in layer["handle remapping"]["map"]}
        def number(value):
            return int(value.split("Parameter ")[1])
        blocks = ("oscNativeBlock_dial2_choice_310x120", "oscNativeBlock_dial_choice_310x120_off", "oscNativeBlock_dial_pair_310x120", "oscNativeBlock_dial_310x120")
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
            pairs = [("Dial", "Caption"), ("Dial2", "Caption2")] if typ not in ("oscNativeBlock_dial_pair_310x120", "oscNativeBlock_dial_310x120") else [("Data", "Caption"), ("Data2", "Caption2")]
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
            if entry["componentData"]["type"] in ("oscNativeSetting_number_176x48", "oscNativeSetting_dial_uni_side_176x64") and "OscX" in str(entry["handle remapping"]):
                remap = {m["key"]: m["value"] for m in entry["handle remapping"]["map"]}
                self.assertNotIn(number(alias[remap["Data"]]), replaced, entry["componentData"]["name"])
                self.assertEqual(number(alias[remap["Data"]]), number(alias[remap["Caption"]]), entry["componentData"]["name"])

    def test_block_definitions(self):
        for key in ("oscNativeBlock_dial2_choice_310x120", "oscNativeBlock_dial_choice_310x120_off"):
            comps = {c["componentData"]["name"]: c for c in self.defs[key]["componentsData"]}
            order = [c["componentData"]["name"] for c in self.defs[key]["componentsData"]]
            self.assertEqual(_bounds(comps["name"])[0], _bounds(comps["value"])[0])
            self.assertEqual(_bounds(comps["name"])[0], _bounds(comps["choice"])[0])   # the caption, the value and the choice text stand at one x
            self.assertEqual(order[-1], "list open")   # the Button is the last in paint order: no Label above it takes its touch
            opener, knob = _bounds(comps["list open"]), _bounds(comps["knob"])
            self.assertGreaterEqual(opener[0], knob[0] + knob[2])   # the opener does not cover the dial
            self.assertLessEqual(opener[0] + opener[2], 310)
            self.assertGreaterEqual(opener[3], 40)
            self.assertEqual((knob[2], knob[3]), (56, 56))
        two = {c["componentData"]["name"]: c for c in self.defs["oscNativeBlock_dial2_choice_310x120"]["componentsData"]}
        self.assertEqual(_bounds(two["name2"])[0], _bounds(two["value2"])[0])
        self.assertEqual(_bounds(two["knob2"])[2:], (56, 56))
        off = {c["componentData"]["name"]: c for c in self.defs["oscNativeBlock_dial_choice_310x120_off"]["componentsData"]}
        self.assertEqual(off["knob"]["componentData"]["data"]["dragOrientation"], "None")
        self.assertEqual(off["list open"]["bounds"]["acceptsHWFocus"], "Yes")   # only the dial is read-only, the type stays choosable
        for key in ("oscNativeBlock_dial_pair_310x120", "oscNativeBlock_dial_310x120"):
            pair = {c["componentData"]["name"]: c for c in self.defs[key]["componentsData"]}
            self.assertEqual(_bounds(pair["name"])[0], _bounds(pair["value"])[0])
            self.assertEqual(_bounds(pair["knob"])[2:], (56, 56))
            names = ("name", "value", "title") + (("name2", "value2") if "name2" in pair else ())
            if "name2" in pair:
                self.assertEqual(_bounds(pair["name2"])[0], _bounds(pair["value2"])[0])
                self.assertEqual(_bounds(pair["knob2"])[2:], (56, 56))
            for name in names:
                self.assertTrue(pair[name]["componentData"]["data"]["textStyle"]["justification"].startswith("left"))
        for key in ("oscNativeCompactLevel_56", "oscNativeCompactPan_56", "oscNativeSetting_dial_uni_side_176x64", "oscNativeSetting_dial_bi_side_176x64"):
            knob = next(c for c in self.defs[key]["componentsData"] if c["componentData"]["type"] == "Knob")
            self.assertEqual(_bounds(knob)[2:], (56, 56), key)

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

    def test_noise_kept_and_osc_d_replaces_sub(self):
        pan = {e["componentData"]["name"]: _bounds(e) for e in self.defs["oscNativePanLayer"]["componentsData"]}
        self.assertNotIn("Osc Native Pan Sub", pan)
        self.assertIn("Osc Native Pan Osc D", pan)
        self.assertEqual(pan["Osc Native Pan Noise"], (864, 580, 202, 48))
        self.assertNotIn("oscHeaderSub", self.defs)
        tabs = {t["tabName"]: t for t in self.tui["pageData"]["tabs"]}
        self.assertNotIn("Sub", tabs)
        self.assertEqual((tabs["Osc D"]["fnKeyIndex"], tabs["Osc D"]["fnKeySubIndex"]), (1, 3))
        osca = [c["componentData"]["type"] for c in tabs["Osc A"]["componentDefinition"]["componentsData"]]
        oscd = [c["componentData"]["type"] for c in tabs["Osc D"]["componentDefinition"]["componentsData"]]
        self.assertEqual(osca, oscd)


if __name__ == "__main__":
    unittest.main()
