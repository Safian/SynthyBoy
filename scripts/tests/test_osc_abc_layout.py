#!/usr/bin/env python3
# Oscillator root and Setup skin layout, component types, hit geometry and node budget.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SKIN = ROOT / "skin"
sys.path.insert(0, str(ROOT))
from components.native.host_params import host_params   # noqa: E402

# the view and warp mask handles come from the C++ header
_HANDLES = host_params.parameter_numbers("kOscSettingsView", "kOscWarpLayout")
_LOAD = host_params.parameter_numbers("kOscRootLoad")["kOscRootLoad"]
ROOT_LOAD_HANDLES = tuple(f"FromGesture/Parameter {_LOAD + i}" for i in range(3))   # LOAD A, B, C (kOscRootLoad + 0..2)
VIEW_HANDLE, MASK_HANDLE = f"Parameter {_HANDLES['kOscSettingsView']}", f"Parameter {_HANDLES['kOscWarpLayout']}"

# the settings view (kOscSettingsView) values and the ordinals of the OscAbc<N> aliases are read from shell-mpc/native_osc_controls.h (`osc::SettingsView`, `osc::AbcSetting`); the warp mask (kOscWarpLayout): bit 0 warp 1 applies, bit 1 warp 2
_ABC = ("AbcUnisonDetail", "AbcUnisonCount", "AbcDetune", "AbcWarp1Type", "AbcWarp1Amount", "AbcWarp2Type", "AbcWarp2Amount", "AbcPosition", "AbcDensity", "AbcLength", "AbcOffset")
_VIEW_NAMES = ("SettingsWavetable", "SettingsSample", "SettingsGranular", "SettingsSpectral", "SettingsMultisample", "SettingsSubType")
_OSC = host_params.offsets(*(f"osc::{name}" for name in _VIEW_NAMES + _ABC))
VIEWS = WAVETABLE, SAMPLE, GRANULAR, SPECTRAL, MULTISAMPLE, SUB = tuple(_OSC[f"osc::{name}"] for name in _VIEW_NAMES)


def abc(name):
    """The alias of an Osc A / B / C setting in the skin: `OscAbc<N>`, N = the ordinal of `osc::<name>`."""
    return f"OscAbc{_OSC['osc::' + name]}"

ZONES = {
    "header": (0, 0, 1280, 56),
    "left": (12, 64, 324, 330),
    "display": (352, 66, 680, 326),
    "rows": (12, 406, 1256, 206),
    "right": (1048, 64, 220, 330),
}
BLOCK_Y, BLOCK_H = 406, 206
UNI, PHASE, W1, W2 = (12, 406, 324, 206), (350, 406, 286, 206), (650, 406, 302, 206), (966, 406, 302, 206)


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
        if parts[-1] == VIEW_HANDLE or parts[-1] == MASK_HANDLE:
            value = view if parts[-1] == VIEW_HANDLE else mask
            if parts[0] == "IndexedEnabling" and value != int(parts[1]):
                return False
            if parts[0] == "RangedEnabling" and not int(parts[1]) <= value <= int(parts[2]):
                return False
        if gate == "TrackWtGate" and view != WAVETABLE:
            return False
        if gate == "TrackOtherGate" and not SAMPLE <= view <= MULTISAMPLE:
            return False
        if gate == "TuneOtherGate" and view == SUB:
            return False
        if gate == "TuneSubGate" and view != SUB:
            return False
    return True


def _overlap(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def _inside(zone, r):
    return zone[0] <= r[0] and zone[1] <= r[1] and r[0] + r[2] <= zone[0] + zone[2] and r[1] + r[3] <= zone[1] + zone[3]


def _page_cells(defs, view, mask, tab):
    """(name, bounds, zone) of every cell of the page of A / B / C of settings view `view`, warp mask `mask`."""
    cells = []
    for entry in defs["oscHeaderAbc"]["componentsData"]:
        gates = entry["bounds"].get("additionalInvalidatingHandles", [])
        if "HdrOff" in gates or not _visible(entry, view, mask):
            continue
        cells.append(("hdr " + entry["componentData"]["type"] + " " + str(_data(entry)), _bounds(entry), "header"))
    for entry in defs["oscNativeAbcSettings"]["componentsData"]:
        if _visible(entry, view, mask):
            name = ("panel:" if entry["componentData"]["type"].startswith(("oscPanel", "oscPosPanel")) else "") + entry["componentData"]["name"] + " " + str(_data(entry))
            b = _bounds(entry)
            zone = "right" if b[0] >= 1048 and b[1] < 406 else "rows"
            cells.append((name, b, zone))
    for name in ("level", "pan"):
        c = next(e for e in tab if e["componentData"]["name"] == f"Osc output {name}")
        cells.append((name.upper(), _bounds(c), "left"))
    for entry in defs["oscNativeTune"]["componentsData"]:
        if not _visible(entry, view, mask):
            continue
        b = _bounds(entry)
        cells.append((entry["componentData"]["name"], b, "right" if b[0] >= 1048 else "left"))
    return cells


class OscAbcLayoutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.defs = _definitions()
        cls.tui = json.loads((SKIN / "TUI.json").read_text(encoding="utf-8"))
        cls.osc_a = next(tab for tab in cls.tui["pageData"]["tabs"] if tab["tabName"] == "Osc A")["componentDefinition"]["componentsData"]

    def test_cells_lie_in_their_zones_and_do_not_overlap(self):
        # The display frame (350 64 684 330) fills the room between the left panels, the position panel and the bottom row; the display lies 2 px inside it.
        dx, dy, dw, dh = ZONES["display"]
        lx, ly, lw, lh = ZONES["left"]
        rx, ry, rw, rh = ZONES["right"]
        bx, by, bw, bh = ZONES["rows"]
        _, hy, _, hh = ZONES["header"]
        self.assertEqual(dx - 2, lx + lw + 14)
        self.assertEqual(dx + dw + 2 + 14, rx)
        self.assertEqual(dy - 2, hy + hh + 8)
        self.assertEqual(dy + dh + 2 + 12, by)
        for view in VIEWS:
            for mask in range(4):
                cells = _page_cells(self.defs, view, mask, self.osc_a)
                for name, b, zone in cells:
                    self.assertTrue(_inside(ZONES[zone], b), f"view {view} mask {mask}: {name} {b} is outside the {zone} zone {ZONES[zone]}")
                # a panel (oscPanel* / oscPosPanel*) holds controls placed above it: the panels do not overlap each other, the other cells do not overlap each other
                panels = [c for c in cells if c[0].startswith("panel:")]
                others = [c for c in cells if not c[0].startswith("panel:")]
                for group in (panels, others):
                    for i, (n1, b1, _) in enumerate(group):
                        for n2, b2, _ in group[i + 1:]:
                            self.assertFalse(_overlap(b1, b2), f"view {view} mask {mask}: {n1} {b1} overlaps {n2} {b2}")
                for n, b, _ in cells:
                    self.assertFalse(_overlap(ZONES["display"], b), f"view {view}: {n} stands on the display")
        # Empty-state texts and LOAD button stay centred inside the display rectangle.
        load_cells = [e for e in self.defs["oscNativeDetail"]["componentsData"] if _data(e) in ROOT_LOAD_HANDLES]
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

    def test_single_dial_panel_stands_in_the_middle(self):
        # PHASE alone (sample, spectral) and RAND alone (multisample): the 130 px cell (and its 76 px dial) is centred in the 286 px panel, like abcpage::singleOf
        parts = {c["componentData"]["name"]: _bounds(c) for c in self.defs["oscPanelDial_286"]["componentsData"]}
        self.assertEqual(parts["knob"], (105, 28, 76, 76))
        self.assertEqual(parts["name"][0] + parts["name"][2] // 2, 143)
        self.assertEqual(parts["value"][0] + parts["value"][2] // 2, 143)

    def test_blocks_are_one_row_of_panels_and_where_the_cpp_table_says(self):
        uni, pair, single, warp, dials, off = ("oscPanelUnison", "oscPanelPair_286", "oscPanelDial_286", "oscPanelWarp_302", "oscWarpDials_two", "oscWarpDial_off")
        # wavetable, sample, spectral, multisample: UNISON | PHASE (or RAND) | WARP 1 | WARP 2; the warp panel with type None keeps its place, its dial cell is the read-only twin (does not move)
        for view in (WAVETABLE, SAMPLE, SPECTRAL, MULTISAMPLE):
            for mask in range(4):
                cells = self._blocks(view, mask)
                self.assertEqual(cells[abc("AbcDetune")], (uni, UNI))                                      # UNISON: DETUNE, BLEND
                self.assertEqual(cells[abc("AbcUnisonCount")], ("oscVoiceCount_196x40", (76, 560, 196, 40)))
                self.assertEqual(cells[abc("AbcWarp1Type")], (warp, W1))                                  # WARP 1 panel with its type dropdown
                self.assertEqual(cells[abc("AbcWarp2Type")], (warp, W2))                                 # WARP 2
                self.assertEqual(cells[abc("AbcWarp1Amount")], (dials if mask & 1 else off, (W1[0] + 10, W1[1] + 88, 284 if mask & 1 else 142, 76)))
                self.assertEqual(cells[abc("AbcWarp2Amount")], (dials if mask & 2 else off, (W2[0] + 10, W2[1] + 88, 284 if mask & 2 else 142, 76)))
                self.assertNotIn(abc("AbcUnisonDetail"), cells)
                self.assertNotIn("OscX7", cells)
        cells = self._blocks(WAVETABLE, 3)
        self.assertEqual(cells[abc("AbcDensity")], (pair, PHASE))                                       # PHASE and RAND
        self.assertEqual(cells[abc("AbcPosition")], ("oscPosPanel_uni", (1048, 64, 220, 330)))          # FRAME panel
        self.assertEqual(cells[abc("AbcOffset")][1], (1060, 190, 196, 56))                              # MAP
        for view in (SAMPLE, SPECTRAL):
            self.assertEqual(self._blocks(view, 3)[abc("AbcDensity")], (single, PHASE))                 # PHASE
        self.assertEqual(self._blocks(MULTISAMPLE, 3)[abc("AbcLength")], (single, PHASE))                        # RAND
        # the right column: the position panel (dial and value, MAP on the wavetable page) + the type controls / page buttons (OPTIONS / DETAIL are in the header)
        right = {WAVETABLE: set(), SAMPLE: {"OscX1", "OscX2"}, SPECTRAL: {"OscX3", "OscX4"}, MULTISAMPLE: {"OscX0", "OscX11", "OscX12"}, GRANULAR: {"OscX5", "OscX6", "OscX13", "OscX17"}}
        rows = {"OscX0": (1060, 203, 96, 40), "OscX11": (1160, 203, 96, 40), "OscX12": (1060, 270, 196, 40), "OscX1": (1060, 237, 96, 40), "OscX2": (1160, 237, 96, 40),
                "OscX3": (1060, 237, 96, 40), "OscX4": (1160, 237, 96, 40), "OscX5": (1060, 188, 96, 40), "OscX6": (1160, 188, 96, 40), "OscX13": (1060, 238, 196, 40), "OscX17": (1060, 288, 196, 40)}
        for view, handles in right.items():
            cells = self._blocks(view, 3)
            for handle in handles:
                self.assertIn(handle, cells, f"view {view}: {handle} is not on the page")
                self.assertEqual(cells[handle][1], rows[handle], f"view {view}: {handle}")
        # Sub type: FRAME and MAP disabled, MONO in the UNISON place, PHASE (RAND disabled), WARP 1 and WARP 2 disabled panels
        sub_cells = self._blocks(SUB, 0)
        self.assertEqual(sub_cells["OscX18"], ("oscPanelMono_324", UNI))
        self.assertEqual(sub_cells[abc("AbcDensity")], ("oscPanelPair_286_off2", PHASE))
        self.assertEqual(sub_cells[abc("AbcWarp1Type")], ("oscPanelWarp_302_off", W1))
        self.assertEqual(sub_cells[abc("AbcWarp2Type")], ("oscPanelWarp_302_off", W2))
        self.assertEqual(sub_cells[abc("AbcPosition")], ("oscPosPanel_uni_off", (1048, 64, 220, 330)))
        self.assertEqual(sub_cells[abc("AbcOffset")] if abc("AbcOffset") in sub_cells else None, None)
        self.assertNotIn(abc("AbcUnisonCount"), sub_cells)
        # granular: GRAIN (DENS, LENGTH) | RANDOM (OFFSET, DIR) | WARP (type dropdown, PITCH dial) | VARIATION (LEN RAND, PAN RAND, LVL RAND) in the one bottom row
        cells = self._blocks(GRANULAR, 3)
        self.assertEqual(cells[abc("AbcDensity")], ("oscPanelPair_324", UNI))
        self.assertEqual(cells[abc("AbcOffset")], (pair, PHASE))
        self.assertEqual(cells[abc("AbcWarp1Type")], ("oscPanelWarp_302_one", W1))
        self.assertEqual(cells["OscX14"], ("oscPanelTriple_302", W2))
        # every panel of the bottom band stands in the one-row band with 14 px gaps
        cols = (12, 350, 650, 966)
        for view in VIEWS:
            for mask in range(4):
                for typ, b in self._blocks(view, mask).values():
                    if typ.startswith("oscPanel") and typ != "oscPanelWarp_302_off":
                        self.assertEqual((b[1], b[3]), (BLOCK_Y, BLOCK_H))
                        self.assertIn(b[0], cols)
        for left, right_ in ((UNI, PHASE), (PHASE, W1), (W1, W2)):
            self.assertEqual(right_[0] - (left[0] + left[2]), 14)
        # left column: OUTPUT (LEVEL | PAN as dials with name and value under them), TUNE (OCT | SEM, FIN | CRS with the caption above)
        output = {e["componentData"]["name"]: _bounds(e) for e in self.osc_a if e["componentData"]["name"].startswith("Osc output ")}
        self.assertEqual(output["Osc output level"], (28, 94, 130, 118))
        self.assertEqual(output["Osc output pan"], (190, 94, 130, 118))
        self.assertEqual(output["Osc output level disabled"], output["Osc output level"])
        self.assertEqual(output["Osc output pan disabled"], output["Osc output pan"])
        tune_entries = self.defs["oscNativeTune"]["componentsData"]
        tune = {e["componentData"]["name"]: _bounds(e) for e in tune_entries if not e["componentData"]["name"].startswith("tune_track")}
        self.assertEqual(tune["tune_oct"], (26, 254, 138, 60))
        self.assertEqual(tune["tune_sem"], (184, 254, 138, 60))
        self.assertEqual(tune["tune_sem_disabled"], (184, 254, 138, 60))
        self.assertEqual(tune["tune_fin"], (26, 320, 138, 60))
        self.assertEqual(tune["tune_fin_disabled"], (26, 320, 138, 60))
        self.assertEqual(tune["tune_crs"], (184, 320, 138, 60))
        tracks = [(_bounds(e), e["bounds"].get("additionalInvalidatingHandles", [])) for e in tune_entries if e["componentData"]["name"].startswith("tune_track")]
        self.assertIn(((1060, 252, 196, 56), ["TrackWtGate"]), tracks)
        self.assertIn(((1060, 338, 196, 40), ["TrackOtherGate"]), tracks)
        self.assertIn(((1060, 252, 196, 56), ["TuneSubGate"]), tracks)
        self.assertNotIn("tune_more", tune)
        # touch targets: the tune fields (the box is 40 px), the TRACK buttons, every control cell of the page >= 40 px high
        for k in ("tune_oct", "tune_sem", "tune_fin", "tune_crs"):
            self.assertGreaterEqual(tune[k][3] - 20, 40)
        for tb, _ in tracks:
            self.assertGreaterEqual(tb[3], 40)
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            self.assertGreaterEqual(_bounds(entry)[3], 40, entry["componentData"]["name"])

    def test_header_setup_and_route_use_expected_components(self):
        hdr = self.defs["oscHeaderAbc"]
        self.assertTrue(hdr.get("ignoreMousePresses", False))
        entries = hdr["componentsData"]
        active = {(_data(e), e["componentData"]["type"]): _bounds(e) for e in entries if "HdrOff" not in e["bounds"].get("additionalInvalidatingHandles", [])}
        # ONE dropdown for the type and the source: the former SOURCE cell takes over the width of the retired DETAIL button (131 .. 1023) and shows the type name as its caption
        self.assertEqual(active[("HdrSource", "oscHeaderTable")], (131, 8, 892, 40))
        self.assertEqual(active[("HdrSource", "oscHeaderSource")], (131, 8, 892, 40))
        self.assertNotIn("oscHeaderType", self.defs)
        self.assertFalse([k for k in active if k[0] == "HdrType"], "no cell of its own for the type on the header")
        for key in ("oscHeaderTable", "oscHeaderSource"):
            caption = next(c for c in self.defs[key]["componentsData"] if c["componentData"]["name"] == "Type name")
            self.assertEqual((caption["componentData"]["type"], caption["componentData"]["data"]["type"], caption["componentData"]["data"]["handleName"]), ("Label", "Value", "TypeName"))
            face = next(c for c in self.defs[key]["componentsData"] if c["componentData"]["name"] == "Selector face")
            self.assertEqual(_bounds(face), (0, 0, 892, 40))
        for name in ("Table", "Source"):
            entry = next(e for e in entries if e["componentData"]["name"] == name)
            self.assertIn({"key": "TypeName", "value": "HdrType"}, entry["handle remapping"]["map"])
        self.assertNotIn("oscHeaderBrowse", self.defs)
        self.assertNotIn(("HdrBrowse", "oscHeaderBrowse"), active)
        for retired in ("oscHeaderOptions", "oscHeaderDetail", "oscHeaderUnison"):
            self.assertNotIn(retired, self.defs)
        self.assertEqual(active[("HdrOptions", "oscHeaderSetup")], (1031, 8, 83, 40))
        self.assertEqual(active[("HdrRoute", "NativeActive filterSelectorRoute_150x40")], (1122, 8, 150, 40))
        # Header focus chain: wrapper children use Children, action/opener buttons inside header definitions use Yes
        btn = self.defs["oscHeaderSetup"]["componentsData"][0]
        self.assertEqual(btn["bounds"]["acceptsHWFocus"], "Yes")
        self.assertGreaterEqual(_bounds(btn)[3], 40)
        route_face = next(c for c in self.defs["filterSelectorRoute_150x40"]["componentsData"] if c["componentData"]["type"] == "Image")
        self.assertEqual(route_face["componentData"]["data"]["image"], "selector_dropdown_150x40_flat.png")
        route_open = next(c for c in self.defs["filterSelectorRoute_150x40"]["componentsData"] if c["componentData"]["type"] == "Button")
        self.assertEqual(route_open["bounds"]["acceptsHWFocus"], "Yes")

    def test_osc_tabs_within_node_budget_and_setup_bounds(self):
        D = self.defs
        def count_nodes(comp):
            cd = comp["componentData"]
            t = cd["type"]
            rep = cd.get("repeats", 1)
            if t in D:
                return rep * (1 + D[t].get("repeats", 1) * sum(count_nodes(c) for c in D[t].get("componentsData", [])))
            return rep
        for tab in self.tui["pageData"]["tabs"]:
            if tab["tabName"] in ("Osc A", "Osc B", "Osc C", "Osc D", "Noise"):
                total = sum(count_nodes(c) for c in tab["componentDefinition"]["componentsData"])
                self.assertLessEqual(total, 1000, f"{tab['tabName']} exceeds 1000 expanded nodes ({total})")
        self.assertIn("oscNativeSetup", D)
        for entry in D["oscNativeSetup"]["componentsData"]:
            b = _bounds(entry)
            self.assertGreaterEqual(b[0], 14)
            self.assertLessEqual(b[0] + b[2], 1266)
            self.assertGreaterEqual(b[1], 74)
            self.assertLessEqual(b[1] + b[3], 616)

    def test_detail_short_choices_use_radio_groups_on_the_active_tile(self):
        grid = {c["componentData"]["name"]: c for c in self.defs["oscDetailGrid"]["componentsData"]}
        examples = (
            ("c0_r1", "oscDetailSliceModeButtons", "MODE", 14, ("Off", "Auto", "Manual")),
            ("c1_r1", "oscDetailCurveButtons", "CURVE", 5, ("Curve 1", "Curve 2", "Curve 3", "Curve 4")),
            ("c0_r2", "oscDetailScanRangeButtons", "RANGE", 15, ("±100%", "±200%", "±400%", "±800%")),
            ("c0_r2", "oscDetailSpawnPatternButtons", "PATTERN", 17, ("Together", "Even", "Exp", "Random")),
        )
        for tile, definition, caption, kind, texts in examples:
            with self.subTest(definition=definition):
                cell = grid[tile]
                remaps = {m["key"]: m["value"] for m in cell["handle remapping"]["map"]}
                gate = f"Kind{kind}"
                kind_parameter = remaps["Kind1"].split("/")[-1]
                self.assertEqual(remaps[gate], f"IndexedEnabling/{kind}/22/{kind_parameter}")
                children = self.defs[cell["componentData"]["type"]]["componentsData"]
                active = [part for part in children if gate in part["bounds"].get("additionalInvalidatingHandles", [])]
                self.assertEqual([part["componentData"]["type"] for part in active], ["Label", definition])
                self.assertEqual(active[0]["componentData"]["data"]["text"], caption)
                self.assertEqual(active[1]["bounds"]["acceptsHWFocus"], "Children")
                self.assertNotIn("KindMenu", [g for part in children for g in part["bounds"].get("additionalInvalidatingHandles", [])])
                buttons = self.defs[definition]["componentsData"]
                self.assertEqual(tuple(button["componentData"]["name"] for button in buttons), texts)
                self.assertEqual([button["componentData"]["data"]["buttonId"] for button in buttons], list(range(len(texts))))
                for button in buttons:
                    data = button["componentData"]["data"]
                    self.assertEqual((data["handleName"], data["numButtonsInGroup"]), ("Data", len(texts)))
                    x, y, w, h = _bounds(button)
                    self.assertLessEqual(x + w, _bounds(active[1])[2])
                    self.assertLessEqual(y + h, _bounds(active[1])[3])

    def test_setup_controls_and_hit_geometry(self):
        setup = {c["componentData"]["name"]: c for c in self.defs["oscNativeSetup"]["componentsData"]}
        control_names = (
            "Mode", "Ratio source", "BEND WT", "Fixed pitch", "Memory", "LEGATO", "ENV 1 WT", "SMOOTH",
            "Key Low", "Key High", "Vel Low", "Vel High", "FOLD", "WARP", "Root", "Scale",
            "SNAP NOTE", "Detune mode", "Range", "Curve", "Stack intervals", "Stack repeat hit",
            "Width", "Shape", "Law", "Frame", "Warp 1", "Warp 2", "Start", "Span", "From Akai Hardware",
        )
        source = (ROOT / "shell-mpc/overlay/osc_ui.h").read_text(encoding="utf-8")
        table = source.split("constexpr ui::Rect cells[] {", 1)[1].split("};", 1)[0]
        cpp_bounds = [tuple(map(int, rect)) for rect in re.findall(r"\{ (\d+), (\d+), (\d+), (\d+) \}", table)]
        self.assertEqual(cpp_bounds, [_bounds(setup[name]) for name in control_names])
        hardware = setup["From Akai Hardware"]
        value = host_params.parameter("kOscDetail + 32")
        kind = host_params.parameter("kOscDetail + 64")
        self.assertEqual(hardware["handle remapping"]["map"], [{"key": "Data", "value": value}])
        self.assertEqual(hardware["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/3/22/{kind}"])
        piano = setup["Transpose Snap Piano"]
        self.assertEqual(piano["componentData"]["type"], "oscNoteMask")
        rect = re.search(r"setupPiano \{ ([0-9, ]+) \}", source)
        self.assertEqual(_bounds(piano), tuple(map(int, rect[1].split(","))))
        px, py, pw, ph = _bounds(piano)
        x, y, w, h = _bounds(setup["Panel Snap"])
        self.assertTrue(x < px < px + pw < x + w and y < py < py + ph < y + h)
        for name in ("Root", "Scale", "SNAP NOTE"):
            _, top, _, height = _bounds(setup[name])
            self.assertLessEqual(top + height, py)
        self.assertGreaterEqual(px, 640)
        self.assertEqual(y + h, 616)
        zx, zy, zw, zh = _bounds(setup["Panel Zones"])
        previous_right = zx
        row = None
        for name in ("Key Low", "Key High", "Vel Low", "Vel High"):
            zone = setup[name]
            dx, dy, dw, dh = _bounds(zone)
            self.assertGreaterEqual(dx, previous_right)
            self.assertTrue(zy < dy < dy + dh <= zy + zh)
            row = (dy, dh) if row is None else row
            self.assertEqual((dy, dh), row)
            previous_right = dx + dw
            dial, title, value = self.defs[zone["componentData"]["type"]]["componentsData"]
            _, knob_y, knob_w, knob_h = _bounds(dial)
            self.assertEqual((knob_w, knob_h), (76, 76))
            self.assertLessEqual(_bounds(title)[1] + _bounds(title)[3], knob_y)
            self.assertLessEqual(knob_y + knob_h, _bounds(value)[1])
            for label in (title, value):
                self.assertEqual(label["componentData"]["data"]["textStyle"]["font"]["height"], 40.0)
        self.assertFalse(any(c["componentData"]["type"] == "Label" for c in self.defs["oscSetupPanel_zones"]["componentsData"]))
        fold, warp = (_bounds(setup[name]) for name in ("FOLD", "WARP"))
        self.assertGreaterEqual(fold[0], previous_right)
        self.assertEqual((fold[0], fold[2]), (warp[0], warp[2]))
        self.assertLessEqual(fold[1] + fold[3], warp[1])
        self.assertLessEqual(warp[0] + warp[2], zx + zw)
        self.assertLessEqual(warp[1] + warp[3], zy + zh)
        self.assertNotIn("Edit notes", setup)
        for name in control_names:
            self.assertGreaterEqual(_bounds(setup[name])[3], 40, name)
        for name in ("BEND WT", "LEGATO", "ENV 1 WT", "ENV 1 Other", "ENV 1 Sub", "SMOOTH", "FOLD", "WARP", "SNAP NOTE"):
            self.assertTrue(setup[name]["componentData"]["type"].startswith("oscSetupActiveText_"), name)
        for name in ("Ratio source", "Root", "Scale", "Detune mode", "Stack intervals"):
            self.assertTrue(setup[name]["componentData"]["type"].startswith("oscSetupChoice_"), name)
        for name, options in (("Mode", ["Semitones", "Harmonics", "Ratio"]), ("Memory", ["All", "Contig.", "Per voice"]),
                              ("Law", ["Equal power", "Fixed gain"])):
            radio = setup[name]
            self.assertEqual([m["key"] for m in radio["handle remapping"]["map"]], ["Data"])
            definition = self.defs[radio["componentData"]["type"]]
            self.assertTrue(definition["ignoreMousePresses"])
            buttons = definition["componentsData"]
            self.assertEqual([b["componentData"]["name"] for b in buttons], options)
            self.assertEqual([b["componentData"]["data"]["buttonId"] for b in buttons], list(range(len(options))))
            self.assertLessEqual(max(_bounds(b)[0] + _bounds(b)[2] for b in buttons), _bounds(radio)[2])
        for before, after in (("Mode", "Ratio source"), ("Ratio source", "Fixed pitch"), ("Memory", "LEGATO")):
            x, _, w, _ = _bounds(setup[before])
            self.assertLessEqual(x + w, _bounds(setup[after])[0])
        repeat = self.defs[setup["Stack repeat"]["componentData"]["type"]]["componentsData"]
        self.assertEqual([c["componentData"]["data"]["buttonId"] for c in repeat], [0, 1, 2])

    def test_setup_unison_uses_full_size_native_dials_and_conditional_spread_card(self):
        setup = {c["componentData"]["name"]: c for c in self.defs["oscNativeSetup"]["componentsData"]}
        main_diameter = _bounds(self.defs["oscNativeDialBelow_level"]["componentsData"][0])[2]
        self.assertEqual(main_diameter, 76)
        for name in ("Range", "Curve", "Width", "Shape", "Frame", "Warp 1", "Warp 2", "Start", "Span"):
            entry = setup[name]
            dial, caption, value = self.defs[entry["componentData"]["type"]]["componentsData"]
            self.assertIn(dial["componentData"]["type"], ("rotaryDial_uni", "rotaryDial_bi"))
            self.assertEqual(_bounds(dial)[2:], (main_diameter, main_diameter), name)
            self.assertEqual(_bounds(caption)[0], _bounds(value)[0])
            self.assertLessEqual(_bounds(dial)[0] + main_diameter, _bounds(caption)[0])
            self.assertLessEqual(_bounds(value)[0] + _bounds(value)[2], _bounds(entry)[2])
        spread = setup["Panel Spread"]
        self.assertEqual(_bounds(spread), (14, 466, 632, 150))
        self.assertEqual(spread["componentData"]["type"], "oscSetupPanel_spread")
        self.assertEqual(sum(name.startswith("Panel Spread") for name in setup), 1)
        handle = host_params.parameter("kOscDetail + oscdetail::kKind + oscdetail::kSetupSpreadPanelSlot")
        self.assertEqual(spread["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/6/22/{handle}"])

    def test_setup_fields_bind_real_engine_parameters(self):
        source = (ROOT / "shell-mpc/overlay/osc_ui.h").read_text(encoding="utf-8")
        table = source.split("static constexpr SlotSpec kSlots[32]", 1)[1].split("};", 1)[0]
        suffixes = re.findall(r'\{ T::\w+, "([^"]+)", "[^"]+" \}', table)
        self.assertEqual(len(suffixes), 30)
        params = json.loads((ROOT / "docs/params.json").read_text(encoding="utf-8"))["params"]
        keys = {p["key"] for p in params}
        for oscillator in range(1, 5):
            for suffix in suffixes:
                self.assertIn(f"osc{oscillator}.{suffix}", keys)

    def test_every_value_text_belongs_to_the_control_of_its_dial(self):
        """Per view: a dial's knob handle and its value Label handle are one handle, its caption alias names the same Parameter as the Data alias, and the Parameter of a value text has no
        replacementStrings in TUI.json (the host draws those instead of the display: a BLEND on Parameter 2987 read 'Digital Hash')."""
        replaced = {int(e["key"].split()[1]) for e in self.tui["pageData"]["replacementStrings"] if e["key"].startswith("Parameter ")}
        layer = next(e for e in self.defs["oscNativeSettingsLayer"]["componentsData"] if e["componentData"]["name"] == "Osc ABC")
        alias = {m["key"]: m["value"] for m in layer["handle remapping"]["map"]}
        def number(value):
            return int(value.split("Parameter ")[1])
        pairs = (("Data", "Caption"), ("Data2", "Caption2"), ("Data3", "Caption3"), ("Dial", "Caption"), ("Dial2", "Caption2"))
        checked = 0
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            comps = self.defs[entry["componentData"]["type"]]["componentsData"]
            knobs = {c["componentData"]["data"]["handleName"] for c in comps if c["componentData"]["type"] == "Knob"}
            values = {c["componentData"]["data"]["handleName"] for c in comps if c["componentData"]["type"] == "Label" and c["componentData"]["data"].get("type") == "Value" and c["componentData"]["name"].startswith("value")}
            if knobs:
                self.assertTrue(knobs <= values, entry["componentData"]["type"])
            remap = {m["key"]: m["value"] for m in entry["handle remapping"]["map"]}
            for dial, caption in pairs:
                if dial not in remap or caption not in remap or dial not in values:
                    continue
                checked += 1
                data = alias.get(remap[dial], remap[dial])
                self.assertEqual(number(data), number(alias[remap[caption]]), f"{entry['componentData']['name']}: {dial} and its caption are two controls")
                self.assertNotIn(number(data), replaced, f"{entry['componentData']['name']}: the value text of {dial} (Parameter {number(data)}) has replacement strings")
        self.assertGreater(checked, 30)

    def test_block_definitions(self):
        D = self.defs
        # every dial: 76 px knob; a dial with its name and value UNDER it has both labels centred under the knob; at its side both labels are left aligned at one x
        for key in ("oscNativeDialBelow_level", "oscNativeDialBelow_pan", "NativeInactive oscNativeDialBelow_level", "NativeInactive oscNativeDialBelow_pan"):
            comps = {c["componentData"]["name"]: c for c in D[key]["componentsData"]}
            knob, name, value = _bounds(comps["knob"]), _bounds(comps["name"]), _bounds(comps["value"])
            self.assertEqual(knob[2:], (76, 76))
            self.assertEqual((name[0], name[2]), (value[0], value[2]))
            self.assertGreaterEqual(name[1], knob[1] + knob[3])
            self.assertGreaterEqual(value[1], name[1] + name[3])
            for label in ("name", "value"):
                self.assertTrue(comps[label]["componentData"]["data"]["textStyle"]["justification"].startswith("horizontallyCentred"))
        for key in ("oscWarpDials_two", "oscWarpDial_off", "oscPanelWarp_302_one"):
            comps = {c["componentData"]["name"]: c for c in D[key]["componentsData"]}
            self.assertEqual(_bounds(comps["knob"])[2:], (76, 76))
            self.assertEqual(_bounds(comps["name"])[0], _bounds(comps["value"])[0])
            for label in ("name", "value"):
                self.assertTrue(comps[label]["componentData"]["data"]["textStyle"]["justification"].startswith("left"))
        two = {c["componentData"]["name"]: c for c in D["oscWarpDials_two"]["componentsData"]}
        self.assertEqual(_bounds(two["name2"])[0], _bounds(two["value2"])[0])
        off = {c["componentData"]["name"]: c for c in D["oscWarpDial_off"]["componentsData"]}
        self.assertEqual(off["knob"]["componentData"]["type"], "rotaryDial_uni_disabled")   # the disabled dial type: no drag
        # the dropdowns: the opener is the LAST child (no Label above it takes its touch), covers the face, >= 40 px, and the value text keeps clear of the chevron
        for key in ("oscPanelWarp_302", "oscPanelWarp_302_one"):
            comps = D[key]["componentsData"]
            self.assertEqual(comps[-1]["componentData"]["name"], "list open")
            opener = _bounds(comps[-1])
            self.assertGreaterEqual(opener[3], 40)
            choice = [c for c in comps if c["componentData"]["name"] == "choice"][0]
            cb = _bounds(choice)
            self.assertLessEqual(cb[0] + cb[2], opener[0] + opener[2] - 28)
            self.assertEqual(choice["componentData"]["data"]["textStyle"]["justification"], "horizontallyCentred verticallyCentred")
        voices = next(c for c in D["oscNativeAbcSettings"]["componentsData"] if c["componentData"]["name"] == "Unison Voices number")
        self.assertEqual(voices["componentData"]["type"], "oscVoiceCount_196x40")
        self.assertEqual(voices["bounds"]["acceptsHWFocus"], "Yes")
        self.assertIn({"key": "Data", "value": abc("AbcUnisonCount")}, voices["handle remapping"]["map"])
        self.assertFalse(any(c["componentData"]["type"] == "oscNumber_196x40" for c in D["oscPanelUnison"]["componentsData"]))
        count = D["oscVoiceCount_196x40"]
        self.assertEqual(count["actions"], [])
        knob = next(child for child in count["componentsData"] if child["componentData"]["name"] == "knob")
        value = next(child for child in count["componentsData"] if child["componentData"]["name"] == "value")
        self.assertEqual(knob["componentData"]["type"], "Knob")
        self.assertEqual(knob["componentData"]["data"]["knobType"], "RotatingImage")
        self.assertEqual(value["componentData"]["data"]["handleName"], "Data")
        self.assertEqual(knob["componentData"]["data"]["handleName"], "Data")
        self.assertLessEqual(_bounds(knob)[0] + _bounds(knob)[2], _bounds(value)[0])
        number = D["oscNumber_196x40"]
        self.assertTrue(any(action.get("additionalData") == "fx editor number menu" for action in number["actions"]))
        for header in ("oscHeaderNoise", "oscHeaderNoiseSample"):
            kind = next(c for c in D[header]["componentsData"] if c["componentData"]["name"] == "Kind")
            self.assertEqual(kind["componentData"]["type"], "oscHeaderKindButtons")
            self.assertEqual(kind["handle remapping"]["map"], [{"key": "Data", "value": "HdrKind"}])
            self.assertEqual([b["componentData"]["name"] for b in D["oscHeaderKindButtons"]["componentsData"]], ["Noise", "Sample"])
        noise_sound = next(c for c in D["oscHeaderNoise"]["componentsData"] if c["componentData"]["name"] == "Sound")
        self.assertEqual(noise_sound["componentData"]["type"], "oscHeaderSound")
        noise_sample = next(c for c in D["oscHeaderNoiseSample"]["componentsData"] if c["componentData"]["name"] == "Sample")
        self.assertEqual(noise_sample["componentData"]["type"], "oscHeaderSample")
        self.assertEqual(noise_sample["handle remapping"]["map"], [{"key": "Data", "value": "HdrSource"}])
        noise_hdr = next(c for c in D["oscNoiseSettingsLayer"]["componentsData"] if c["componentData"]["name"] == "Noise Header")
        noise_sample_hdr = next(c for c in D["oscNoiseSettingsLayer"]["componentsData"] if c["componentData"]["name"] == "Noise Sample Header")
        noise_hdr_map = {m["key"]: m["value"] for m in noise_hdr["handle remapping"]["map"]}
        noise_sample_map = {m["key"]: m["value"] for m in noise_sample_hdr["handle remapping"]["map"]}
        self.assertIn("HdrSound", noise_hdr_map)
        expected_source_param = (
            f"Parameter {host_params.parameter_numbers('kOscAbcSettings')['kOscAbcSettings'] + host_params.offsets('osc::AbcSource')['osc::AbcSource']}"
        )
        self.assertEqual(noise_sample_map.get("HdrSource"), expected_source_param)

        toggle = D["oscNativeSetting_toggle"]
        toggle_comps = toggle["componentsData"]
        self.assertEqual([c["componentData"]["name"] for c in toggle_comps], ["name", "button"])
        label, button = (c["componentData"] for c in toggle_comps)
        self.assertEqual((label["type"], label["data"]["type"], label["data"]["handleName"]), ("Label", "Name", "Data"))
        self.assertEqual((button["type"], button["data"]["handleName"]), ("Button", "Data"))
        self.assertNotEqual(button["data"]["onImage"], button["data"]["offImage"])
        self.assertEqual(toggle_comps[1]["bounds"]["acceptsHWFocus"], "Yes")
        self.assertFalse(_overlap(*map(_bounds, toggle_comps)))
        self.assertFalse((SKIN / "osc_active_on_125_on.png").exists())
        self.assertFalse((SKIN / "osc_active_on_125_off.png").exists())

        # a panel is its own ground: the border colour as the definition's ground, the fill inset by 1 px, the title
        for key in ("oscPanelUnison", "oscPanelPair_286", "oscPanelWarp_302", "oscPosPanel_uni", "oscPanelTriple_302"):
            first = D[key]["componentsData"][0]
            self.assertEqual(first["componentData"]["type"], "nativePanelFill")
            self.assertEqual(D[key]["backgroundData"]["unfocussed"]["colour"], D["nativePanelKeyline"]["backgroundData"]["unfocussed"]["colour"])
        # font sizes: the em size is height / 1.521; panel titles 18, names 14, values 20, dropdown text 22, nothing under 13
        def em(comp):
            return comp["componentData"]["data"]["textStyle"]["font"]["height"] / 1.521
        for key, name, want in (("oscNativeDialBelow_level", "name", 14), ("oscNativeDialBelow_level", "value", 20), ("oscPanelUnison", "title", 18), ("oscPanelWarp_302", "choice", 22)):
            comp = [c for c in D[key]["componentsData"] if c["componentData"]["name"] == name][0]
            self.assertAlmostEqual(em(comp), want, delta=0.1, msg=f"{key} {name}")

    def test_no_label_is_smaller_than_13_px_on_the_page(self):
        for key in ("oscNativeDialBelow_level", "oscWarpDials_two", "oscPanelUnison", "oscPanelWarp_302", "oscPosPanel_uni", "oscNativeTuneField_138", "oscPanelPair_286", "oscPanelTriple_302", "oscNumber_196x40", "oscPageButton_96x40"):
            for c in self.defs[key]["componentsData"]:
                if c["componentData"]["type"] == "Label":
                    self.assertGreaterEqual(c["componentData"]["data"]["textStyle"]["font"]["height"] / 1.521, 12.95, f"{key} {c['componentData']['name']}")

    def test_noise_kept_and_osc_d_replaces_sub(self):
        self.assertNotIn("oscHeaderSub", self.defs)
        tabs = {t["tabName"]: t for t in self.tui["pageData"]["tabs"]}
        self.assertNotIn("Sub", tabs)
        self.assertEqual((tabs["Osc D"]["fnKeyIndex"], tabs["Osc D"]["fnKeySubIndex"]), (1, 3))
        osca = [c["componentData"]["type"] for c in tabs["Osc A"]["componentDefinition"]["componentsData"]]
        oscd = [c["componentData"]["type"] for c in tabs["Osc D"]["componentDefinition"]["componentsData"]]
        self.assertEqual(osca, oscd)
        dial_handles = set()
        for tab in ("Osc A", "Osc B", "Osc C", "Osc D", "Noise"):
            children = tabs[tab]["componentDefinition"]["componentsData"]
            for dial in ("pan", "level"):
                component = next(c for c in children if c["componentData"]["name"] == f"Osc output {dial}")
                bindings = {r["key"]: r["value"] for r in component["handle remapping"]["map"]}
                dial_handles.add(bindings["Data"])
                self.assertEqual(bindings["Caption"], f"WithName[{dial.upper()}]/{bindings['Data']}")
                if tab == "Noise" and dial == "pan":
                    self.assertEqual(_bounds(component), (864, 580, 202, 48))
        self.assertEqual(len(dial_handles), 10)


if __name__ == "__main__":
    unittest.main()
