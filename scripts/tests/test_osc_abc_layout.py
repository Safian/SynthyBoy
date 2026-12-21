#!/usr/bin/env python3
# Oscillator root and Setup skin layout, component types and hit geometry.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENV = ["OFF", "ENV 1", "ENV 2", "ENV 3", "ENV 4"]   # the amplitude-envelope radio of the Setup
SKIN = ROOT / "skin"
sys.path.insert(0, str(ROOT))
from components.native.host_params import host_params   # noqa: E402

# The view and per-Warp enabled handles come from the C++ header.
_WARP_FIELDS = ("kOscWarp1Enabled", "kOscWarp2Enabled")
_HANDLES = host_params.parameter_numbers("kOscSettingsView", "kOscPositionPolarity", *_WARP_FIELDS)
POSITION_HANDLE = f"Parameter {_HANDLES['kOscPositionPolarity']}"
ROOT_LOAD_HANDLE = "FromGesture/" + host_params.parameter("kOscRootLoad")
VIEW_HANDLE = f"Parameter {_HANDLES['kOscSettingsView']}"
WARP_HANDLES = tuple(f"Parameter {_HANDLES[field]}" for field in _WARP_FIELDS)

# the settings view (kOscSettingsView) values and the ordinals of the OscAbc<N> aliases are read from shell-mpc/native_osc_controls.h (`osc::SettingsView`, `osc::AbcSetting`).
_ABC = ("AbcUnisonDetail", "AbcUnisonCount", "AbcDetune", "AbcWarp1Type", "AbcWarp1Amount", "AbcWarp2Type", "AbcWarp2Amount", "AbcPosition", "AbcDensity", "AbcLength", "AbcOffset")
_VIEW_NAMES = ("SettingsWavetable", "SettingsSample", "SettingsGranular", "SettingsSpectral", "SettingsMultisample", "SettingsSubType")
_OSC = host_params.offsets(*(f"osc::{name}" for name in _VIEW_NAMES + _ABC))
VIEWS = WAVETABLE, SAMPLE, GRANULAR, SPECTRAL, MULTISAMPLE, SUB = tuple(_OSC[f"osc::{name}"] for name in _VIEW_NAMES)


def abc(name):
    """The alias of an Osc A / B / C setting in the skin: `OscAbc<N>`, N = the ordinal of `osc::<name>`."""
    return f"OscAbc{_OSC['osc::' + name]}"

ZONES = {
    "header": (0, 0, 1280, 56),
    "output_tune": (944, 64, 324, 330),
    "display": (14, 66, 680, 326),
    "rows": (12, 400, 1256, 226),
    "right": (710, 64, 220, 334),
}
BLOCK_Y, BLOCK_H = 406, 206
UNI, PHASE, W1, W2 = (12, 406, 324, 206), (350, 406, 286, 206), (650, 400, 302, 226), (966, 400, 302, 226)


from components.style import host_font_height, size as _style_size   # noqa: E402
DIAL_TEXT_HEIGHT = host_font_height(_style_size("dial.vertical")["font"])


def _definitions():
    out = {}
    for path in sorted(SKIN.glob("defs_*.json")):
        for entry in json.loads(path.read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]:
            out[entry["key"]] = entry["value"]
    for key, definition in out.items():   # a panel's dial cells (`<panel> dialN`) are read inline: the stack of the panel, as the geometry checks describe it
        parts = []
        for part in definition["componentsData"]:
            kind = part["componentData"]["type"]
            nested = kind.endswith((" dial1", " dial2", " dial3")) or (key in ("oscPanelWarp_302_one", "oscWarpDials_two", "oscWarpDial_off")
                                                                        and kind in ("oscNativeOutputDial_level", "NativeInactive oscNativeOutputDial_level"))
            cell = out.get(kind) if nested else None
            if cell is None:
                parts.append(part)
                continue
            suffix = part["componentData"]["name"][len("dial"):]
            left, top = (int(v) for v in part["bounds"]["bounds"].split()[:2])
            handles = {m["key"]: m["value"] for m in part["handle remapping"]["map"]}
            for item in cell["componentsData"]:
                if item["componentData"]["type"] == "Focus":
                    continue
                item = json.loads(json.dumps(item))
                x, y, w, h = _bounds(item)
                item["bounds"]["bounds"] = "%d %d %d %d" % (x + left, y + top, w, h)
                item["componentData"]["name"] += suffix
                data = item["componentData"]["data"]
                if item["componentData"]["type"].startswith("rotaryDial"):
                    item["handle remapping"]["map"] = [{"key": "Data", "value": handles["Data"]}] if "Data" in handles else []
                elif data.get("handleName") in handles:
                    data["handleName"] = handles[data["handleName"]]
                parts.append(item)
        definition["componentsData"] = parts
    return out


def _bounds(entry):
    return tuple(int(v) for v in entry["bounds"]["bounds"].split())


def _controls(definition):
    """The parts of a definition without its focus rings."""
    return [c for c in definition["componentsData"] if c["componentData"]["type"] != "Focus"]


def _data(entry):
    for item in entry["handle remapping"]["map"]:
        if item["key"] == "Data":
            return item["value"]
    return None


def _visible(entry, view, mask, aliases=None):
    for gate in entry["bounds"].get("additionalInvalidatingHandles", []):
        parts = (aliases or {}).get(gate, gate).split("/")
        handle = parts[-1]
        if handle == POSITION_HANDLE:
            polarity = 2 if view in (SAMPLE, MULTISAMPLE) else 1 if view in (WAVETABLE, SPECTRAL, GRANULAR) else 0
            if int(parts[1]) != polarity:
                return False
        if handle == VIEW_HANDLE or handle in WARP_HANDLES:
            value = view if handle == VIEW_HANDLE else (mask >> WARP_HANDLES.index(handle)) & 1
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
            zone = "right" if b[0] < 944 and b[1] < ZONES["rows"][1] else "rows"
            cells.append((name, b, zone))
    for name in ("level", "pan"):
        c = next(e for e in tab if e["componentData"]["name"] == f"Osc output {name}")
        cells.append((name.upper(), _bounds(c), "output_tune"))
    for entry in defs["oscNativeTune"]["componentsData"]:
        if not _visible(entry, view, mask):
            continue
        b = _bounds(entry)
        cells.append((entry["componentData"]["name"], b, "output_tune" if b[0] >= 944 else "right"))
    return cells


class OscAbcLayoutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.defs = _definitions()
        cls.tui = json.loads((SKIN / "TUI.json").read_text(encoding="utf-8"))
        cls.osc_a = next(tab for tab in cls.tui["pageData"]["tabs"] if tab["tabName"] == "Osc A")["componentDefinition"]["componentsData"]

    def test_cells_lie_in_their_zones_and_do_not_overlap(self):
        # The display lies 2 px inside its frame, left of the position panel and the OUTPUT / TUNE panels.
        dx, dy, dw, dh = ZONES["display"]
        ox, oy, ow, oh = ZONES["output_tune"]
        rx, ry, rw, rh = ZONES["right"]
        bx, by, bw, bh = ZONES["rows"]
        _, hy, _, hh = ZONES["header"]
        self.assertEqual(dx - 2, 12)
        self.assertEqual(dx + dw + 2 + 14, rx)   # display | position panel | OUTPUT / TUNE
        self.assertEqual(rx + rw + 14, ox)
        self.assertEqual(ox + ow, 1268)
        panels = self.defs["oscNativePanels"]["componentsData"]
        self.assertEqual([_bounds(e) for e in panels if e["componentData"]["type"] == "nativePanelKeyline"],
                         [(ox, oy, ow, 176), (ox, oy + 178, ow, oh - 178), (dx - 2, dy - 2, dw + 4, dh + 4)])
        self.assertEqual(dy - 2, hy + hh + 8)
        self.assertEqual(dy + dh + 2 + 6, by)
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
        load_cells = [e for e in self.defs["oscNativeDetail"]["componentsData"] if _data(e) == ROOT_LOAD_HANDLE]
        self.assertEqual(len(load_cells), 1)
        self.assertEqual(load_cells[0]["bounds"]["additionalInvalidatingHandles"],
                         [f"IndexedEnabling/1/2/{host_params.parameter('kOscRootLoadView')}"])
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
            if _visible(entry, view, mask) and entry["componentData"]["type"] != "nativeListTrigger":   # the list opener of a panel shares its Data
                out[_data(entry)] = (entry["componentData"]["type"], _bounds(entry))
        return out

    def test_shared_noise_and_warp_controls(self):
        def single(owner, name):
            matches = [p for p in self.defs[owner]["componentsData"] if p["componentData"]["name"] == name]
            self.assertEqual(len(matches), 1, name)
            return matches[0]

        layer = "oscNoiseSettingsLayer"
        shared = [single(layer, name) for name in ("noise.right", "noise.env", "noise.keytrack",
                                                  "noise.pitch", "noise.fine", "off veil")]
        power = host_params.engine_parameters("noise.on")["noise.on"]
        self.assertIn("IndexedEnabling/0/2/" + power, shared[-1]["bounds"]["additionalInvalidatingHandles"])
        for name in ("Noise Header", "Noise Sample Header"):
            header = single(layer, name)
            bindings = {r["key"]: r["value"] for r in header["handle remapping"]["map"]}
            self.assertEqual(bindings["HdrPower"], power)
            self.assertEqual(bindings["HdrTitle"], "WithName[NOISE]/" + power)
            self.assertEqual(bindings["HdrOn"], "IndexedEnabling/1/2/" + power)
            self.assertEqual(bindings["HdrOff"], "IndexedEnabling/0/2/" + power)
        blend = [p for p in self.defs["oscNoiseSurface"]["componentsData"] if p["componentData"]["type"] == "oscPanelDial_286"]
        self.assertEqual(len(blend), 1)
        self.assertIn("IndexedEnabling/2/6/" + host_params.parameter("kOscDetail"),
                      blend[0]["bounds"]["additionalInvalidatingHandles"])
        warp = single("oscNativeAbcSettings", "osc1.warp.type list")
        self.assertEqual(_data(warp), abc("AbcWarp1Type"))
        for view in range(SUB + 1):
            self.assertEqual(_visible(warp, view, 0), WAVETABLE <= view <= GRANULAR)
            for entry in shared + blend:
                self.assertEqual(_visible(entry, view, 0), view in (1, 2), entry["componentData"]["name"])

    def test_shared_position_and_phase_controls(self):
        parts = self.defs["oscNativeAbcSettings"]["componentsData"]
        position = [c for c in parts if _data(c) == abc("AbcPosition")]
        phase = [c for c in parts if c["componentData"]["type"] == "oscPanelDial_286"]
        self.assertEqual(len(position), 2)
        self.assertEqual(len(phase), 1)
        for part in position + phase:
            remap = {r["key"]: r["value"] for r in part["handle remapping"]["map"]}
            self.assertEqual(remap["Data"], remap["Caption"])
        for view in VIEWS:
            shown = [c["componentData"]["type"] for c in position if _visible(c, view, 0)]
            shape = "bi" if view in (SAMPLE, MULTISAMPLE) else "uni"
            self.assertEqual(shown, [] if view == SUB else ["oscPosPanel_" + shape])
            self.assertEqual(_visible(phase[0], view, 0), view in (SAMPLE, SPECTRAL, MULTISAMPLE))

    def test_phase_and_rand_dials_are_large_and_centered(self):
        # The paired and single layouts share one vertical stack.
        for key, centres in (("oscPhasePair_286", (71, 214)), ("oscPanelDial_286", (143,))):
            with self.subTest(panel=key):
                nodes = {c["componentData"]["name"]: c for c in self.defs[key]["componentsData"]}
                self.assertNotIn("title", nodes)
                for i, centre in enumerate(centres):
                    suffix = "2" if i else ""
                    knob, name, value = (_bounds(nodes[k + suffix]) for k in ("knob", "name", "value"))
                    self.assertEqual(knob, (centre - 48, 55, 96, 96))
                    self.assertEqual(name[1] + name[3] + 8, knob[1])   # the vertical cell: 28 / 8 / 96 / 8 / 28
                    self.assertEqual(knob[1] + knob[3] + 8, value[1])
                    self.assertEqual(name[1], BLOCK_H - (value[1] + value[3]))
                    self.assertEqual(name[0] + name[2] // 2, centre)
                    self.assertEqual(value[0] + value[2] // 2, centre)

    def test_blocks_are_one_row_of_panels_and_where_the_cpp_table_says(self):
        uni, pair, single, warp, dials, off = ("oscPanelUnison", "oscPhasePair_286", "oscPanelDial_286", "oscPanelWarp_302", "oscWarpDials_two", "oscWarpDial_off")
        # wavetable, sample, spectral, multisample: UNISON | PHASE (or RAND) | WARP 1 | WARP 2; the warp panel with type None keeps its place, its dial cell is the read-only twin (does not move)
        for view in (WAVETABLE, SAMPLE, SPECTRAL, MULTISAMPLE):
            for mask in range(4):
                cells = self._blocks(view, mask)
                self.assertEqual(cells[abc("AbcDetune")], (uni, UNI))                                      # UNISON: DETUNE, BLEND
                self.assertEqual(cells[abc("AbcUnisonCount")], ("oscUnisonVoices_138x32", (184, 409, 138, 32)))
                self.assertEqual(cells[abc("AbcWarp1Type")], (warp, W1))                                  # WARP 1 panel with its type dropdown
                self.assertEqual(cells[abc("AbcWarp2Type")], (warp, W2))                                 # WARP 2
                panels = [c for c in self.defs["oscNativeAbcSettings"]["componentsData"] if c["componentData"]["type"] == warp]
                self.assertEqual(len(panels), 2)
                for i, panel in enumerate(panels):
                    self.assertTrue(_visible(panel, view, mask))
                    aliases = {m["key"]: m["value"] for m in panel["handle remapping"]["map"]}
                    self.assertEqual(aliases["WarpOff"], f"IndexedEnabling/0/2/{WARP_HANDLES[i]}")
                    self.assertEqual(aliases["WarpOn"], f"IndexedEnabling/1/2/{WARP_HANDLES[i]}")
                    self.assertEqual(aliases["Amount"], abc(f"AbcWarp{i + 1}Amount"))
                    self.assertEqual(aliases["Phase"], f"OscX{9 + i}")
                    variants = [c for c in self.defs[warp]["componentsData"] if c["componentData"]["type"] in (dials, off)]
                    self.assertEqual(len(variants), 2)
                    visible = [c for c in variants if _visible(c, view, mask, aliases)]
                    self.assertEqual(len(visible), 1)
                    self.assertEqual(visible[0]["componentData"]["type"], dials if mask & (1 << i) else off)
                    self.assertEqual(_bounds(visible[0]), (10, 58, 284, 168))   # the amount and the phase cell side by side, centred under the dropdown
                self.assertNotIn(abc("AbcUnisonDetail"), cells)
                self.assertNotIn("OscX7", cells)
        cells = self._blocks(WAVETABLE, 3)
        self.assertEqual(cells[abc("AbcDensity")], (pair, PHASE))                                       # PHASE and RAND
        self.assertEqual(cells[abc("AbcPosition")], ("oscPosPanel_uni", (710, 64, 220, 334)))          # FRAME panel
        self.assertEqual(cells[abc("AbcOffset")][1], (722, 278, 56, 56))                               # MAP (a square icon button)
        for view in (SAMPLE, SPECTRAL):
            self.assertEqual(self._blocks(view, 3)[abc("AbcDensity")], (single, PHASE))                 # PHASE
        self.assertEqual(self._blocks(MULTISAMPLE, 3)[abc("AbcDensity")], (single, PHASE))                        # RAND
        # the right column: the position panel (dial and value, MAP on the wavetable page) + the type controls / page buttons (OPTIONS / DETAIL are in the header)
        right = {WAVETABLE: set(), SAMPLE: {"OscX1", "OscX2"}, SPECTRAL: {"OscX3", "OscX4"}, MULTISAMPLE: {"OscX0", "OscX11", "OscX12"}, GRANULAR: {"OscX5", "OscX6", abc("AbcUnisonCount"), "OscX17"}}
        rows = {"OscX0": (722, 247, 96, 40), "OscX11": (822, 247, 96, 40), "OscX12": (722, 302, 196, 40), "OscX1": (722, 275, 96, 40), "OscX2": (822, 275, 96, 40),
                "OscX3": (722, 275, 96, 40), "OscX4": (822, 275, 96, 40), "OscX5": (722, 236, 96, 40), "OscX6": (822, 236, 96, 40), abc("AbcUnisonCount"): (722, 276, 196, 40), "OscX17": (722, 316, 196, 40)}
        for view, handles in right.items():
            cells = self._blocks(view, 3)
            for handle in handles:
                self.assertIn(handle, cells, f"view {view}: {handle} is not on the page")
                self.assertEqual(cells[handle][1], rows[handle], f"view {view}: {handle}")
        # Sub type: no FRAME, MAP, TRACK, RAND, WARP, SEM or FIN (the engine ignores them): PHASE and MONO (a text button) in the right column, OCT and CRS in one row
        sub_cells = self._blocks(SUB, 0)
        self.assertEqual(sub_cells["OscX18"], ("oscActionMono_132x56", (754, 297, 132, 56)))   # MONO: a text button under PHASE
        self.assertEqual(sub_cells[abc("AbcDensity")], ("oscPanelDial_220", (710, 64, 220, 330)))   # PHASE alone, in the right column
        self.assertNotIn(abc("AbcWarp1Type"), sub_cells)
        self.assertNotIn(abc("AbcWarp2Type"), sub_cells)
        self.assertNotIn(abc("AbcPosition"), sub_cells)
        self.assertEqual(sub_cells[abc("AbcOffset")] if abc("AbcOffset") in sub_cells else None, None)
        self.assertNotIn(abc("AbcUnisonCount"), sub_cells)
        # granular: GRAIN (DENS, LENGTH) | RANDOM (OFFSET, DIR) | WARP (type dropdown, PITCH dial) | VARIATION (LEN RAND, PAN RAND, LVL RAND) in the one bottom row
        cells = self._blocks(GRANULAR, 3)
        self.assertEqual(cells[abc("AbcDensity")], ("oscPanelPair_324", UNI))
        self.assertEqual(cells[abc("AbcOffset")], ("oscPanelPair_286", PHASE))
        self.assertEqual(cells[abc("AbcWarp1Type")], ("oscPanelWarp_302_one", W1))
        self.assertEqual(cells["OscX14"], ("oscPanelTriple_302", (966, BLOCK_Y, 302, BLOCK_H)))
        # every panel of the bottom band stands in the one-row band with 14 px gaps
        cols = (12, 350, 650, 966)
        for view in VIEWS:
            for mask in range(4):
                for typ, b in self._blocks(view, mask).values():
                    if typ.startswith("oscPanel") and typ != "oscPanelDial_220":   # the Sub panel stands in the right column
                        self.assertEqual((b[1], b[3]), ZONES["rows"][1::2] if typ.startswith("oscPanelWarp") else (BLOCK_Y, BLOCK_H))
                        self.assertIn(b[0], cols)
        for left, right_ in ((UNI, PHASE), (PHASE, W1), (W1, W2)):
            self.assertEqual(right_[0] - (left[0] + left[2]), 14)
        # Middle column: vertical OUTPUT dials, and inline TUNE fields.
        output = {e["componentData"]["name"]: _bounds(e) for e in self.osc_a if e["componentData"]["name"].startswith("Osc output ")}
        self.assertEqual(output["Osc output level"], (960, 68, 142, 168))
        self.assertEqual(output["Osc output pan"], (1122, 68, 142, 168))
        self.assertEqual(output["Osc output level disabled"], output["Osc output level"])
        self.assertEqual(output["Osc output pan disabled"], output["Osc output pan"])
        tune_entries = self.defs["oscNativeTune"]["componentsData"]
        tune = {e["componentData"]["name"]: _bounds(e) for e in tune_entries if not e["componentData"]["name"].startswith("tune_track")}
        self.assertEqual(tune["tune_oct"], (958, 270, 138, 60))
        self.assertEqual(tune["tune_sem"], (1116, 270, 138, 60))
        self.assertEqual(tune["tune_fin"], (958, 332, 138, 60))
        self.assertEqual(tune["tune_crs"], (1116, 332, 138, 60))
        self.assertEqual(tune["tune_oct_sub"], (958, 301, 138, 60))   # the Sub: OCT and CRS side by side, in the middle of the two rows
        self.assertEqual(tune["tune_crs_sub"], (1116, 301, 138, 60))
        tracks = [(_bounds(e), e["bounds"].get("additionalInvalidatingHandles", [])) for e in tune_entries if e["componentData"]["name"].startswith("tune_track")]
        self.assertIn(((786, 278, 132, 56), ["TrackWtGate"]), tracks)   # TRACK ON beside MAP
        self.assertIn(((722, 356, 196, 40), ["TrackOtherGate"]), tracks)
        self.assertNotIn("tune_more", tune)
        for kind in ("oscNativeTuneField_138", "NativeInactive oscNativeTuneField_138"):
            definition = self.defs[kind]
            parts = {c["componentData"]["name"]: c for c in definition["componentsData"]}
            face, name, value = (_bounds(parts[key]) for key in ("Face", "name", "value"))
            self.assertTrue(_inside(face, name))
            self.assertTrue(_inside(face, value))
            self.assertLess(name[0] + name[2], value[0])
            self.assertEqual(name[1], value[1])
            if kind.startswith("NativeInactive"):
                self.assertFalse(definition["actions"])
                self.assertNotIn("focus", parts)
            else:
                self.assertEqual(_bounds(parts["focus"]), face)
                self.assertTrue(definition["actions"])
        # Touch targets: the tune fields, the TRACK buttons and the other control cells.
        for k in ("tune_oct", "tune_sem", "tune_fin", "tune_crs"):
            self.assertGreaterEqual(tune[k][3] - 20, 40)
        for tb, _ in tracks:
            self.assertGreaterEqual(tb[3], 40)
        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            if entry["componentData"]["type"] == "oscUnisonVoices_138x32":
                self.assertEqual(_bounds(entry)[3], 32)
            else:
                self.assertGreaterEqual(_bounds(entry)[3], 40, entry["componentData"]["name"])

    def test_header_setup_and_route_use_expected_components(self):
        hdr = self.defs["oscHeaderAbc"]
        self.assertTrue(hdr.get("ignoreMousePresses", False))
        entries = hdr["componentsData"]
        active = {(_data(e), e["componentData"]["type"]): _bounds(e) for e in entries if "HdrOff" not in e["bounds"].get("additionalInvalidatingHandles", [])}
        # ONE dropdown for the type and the source: the former SOURCE cell takes over the width of the retired DETAIL button (131 .. 1023) and shows the type name as its caption
        self.assertEqual(active[("HdrSource", "oscHeaderSource")], (131, 0, 892, 56))
        self.assertNotIn("oscHeaderTable", self.defs)
        self.assertNotIn("oscHeaderType", self.defs)
        self.assertFalse([k for k in active if k[0] == "HdrType"], "no cell of its own for the type on the header")
        source = self.defs["oscHeaderSource"]
        caption = next(c for c in source["componentsData"] if c["componentData"]["name"] == "Type name")
        self.assertEqual((caption["componentData"]["type"], caption["componentData"]["data"]["type"], caption["componentData"]["data"]["handleName"]), ("Label", "Value", "TypeName"))
        face = next(c for c in source["componentsData"] if c["componentData"]["name"] == "Selector face")
        self.assertEqual(_bounds(face), (0, 16, 892, 40))
        self.assertIn(("Mouse Down", "Toggle Switch"), {(a["onAction"], a["handler"]) for a in source["actions"]})
        entry = next(e for e in entries if e["componentData"]["name"] == "Source")
        self.assertIn({"key": "TypeName", "value": "HdrType"}, entry["handle remapping"]["map"])
        self.assertNotIn("oscHeaderBrowse", self.defs)
        self.assertNotIn(("HdrBrowse", "oscHeaderBrowse"), active)
        for retired in ("oscHeaderOptions", "oscHeaderDetail", "oscHeaderUnison"):
            self.assertNotIn(retired, self.defs)
        self.assertEqual(active[("HdrOptions", "oscHeaderSetup")], (1031, 8, 83, 40))
        self.assertEqual(active[("HdrRoute", "NativeActive filterSelectorRoute_150x40")], (1122, 0, 150, 56))
        # Header focus chain: wrapper children use Children, action/opener buttons inside header definitions use Yes
        btn = self.defs["oscHeaderSetup"]["componentsData"][0]
        self.assertEqual(btn["bounds"]["acceptsHWFocus"], "Yes")
        self.assertGreaterEqual(_bounds(btn)[3], 40)
        route_face = next(c for c in self.defs["filterSelectorRoute_150x40"]["componentsData"] if c["componentData"]["type"] == "Image")
        self.assertEqual(route_face["componentData"]["data"]["image"], "selector_dropdown_150x40_route.png")
        route_open = next(c for c in self.defs["filterSelectorRoute_150x40"]["componentsData"] if c["componentData"]["type"] == "Button")
        self.assertEqual(route_open["bounds"]["acceptsHWFocus"], "Yes")

    def test_setup_bounds(self):
        D = self.defs
        self.assertIn("oscNativeSetup", D)
        for entry in D["oscNativeSetup"]["componentsData"]:
            b = _bounds(entry)
            self.assertGreaterEqual(b[0], 14)
            self.assertLessEqual(b[0] + b[2], 1266)
            self.assertGreaterEqual(b[1], 64)
            self.assertLessEqual(b[1] + b[3], 622)

    def test_detail_short_choices_use_radio_groups_on_the_active_tile(self):
        grid = {c["componentData"]["name"]: c for c in self.defs["oscDetailGrid"]["componentsData"]}
        examples = (
            ("c0_r1", "oscDetailDensityModeButtons", "MODE", 21, ("Free", "BPM", "Grains")),
            ("c0_r1", "oscDetailSliceModeButtons", "MODE", 17, ("Off", "Auto", "Manual")),
            ("c4_r1", "oscDetailSlicePlayButtons", "PLAY", 19, ("To end", "One slice")),
            ("c4_r1", "oscDetailLengthModeButtons", "MODE", 20, ("Free", "BPM", "Percent")),
            ("c1_r1", "oscDetailCurveButtons", "CURVE", 5, ("Curve 1", "Curve 2", "Curve 3", "Curve 4")),
            ("c0_r2", "oscDetailScanRangeButtons", "RANGE", 15, ("±100%", "±200%", "±400%", "±800%")),
            ("c0_r2", "oscDetailSpawnPatternButtons", "PATTERN", 14, ("Together", "Even", "Exp", "Random")),
        )
        for tile, definition, caption, kind, texts in examples:
            with self.subTest(definition=definition):
                cell = grid[tile]
                remaps = {m["key"]: m["value"] for m in cell["handle remapping"]["map"]}
                gate = f"Kind{kind}"
                kind_parameter = remaps["Kind1"].split("/")[-1]
                self.assertEqual(remaps[gate], f"IndexedEnabling/{kind}/22/{kind_parameter}")
                children = self.defs[cell["componentData"]["type"]]["componentsData"]
                caption_gate = "ModeCaption" if tile == "c0_r1" else "RadioCaption" if "RadioCaption" in remaps else gate
                if caption_gate == "ModeCaption":
                    self.assertEqual(remaps[caption_gate], f"IndexedEnabling/1/2/{host_params.parameter('kOscDetailModeCaption')}")
                    self.assertEqual(sum(p["componentData"]["name"] == "MODE" for p in children), 1)
                labels = [part for part in children
                          if part["componentData"]["type"] == "Label" and caption_gate in part["bounds"].get("additionalInvalidatingHandles", [])]
                groups = [part for part in children
                          if part["componentData"]["type"] == definition and gate in part["bounds"].get("additionalInvalidatingHandles", [])]
                self.assertEqual(len(labels), 1)
                self.assertEqual(len(groups), 1)
                data = labels[0]["componentData"]["data"]
                if caption_gate == "RadioCaption":
                    pair = "14/15" if tile == "c0_r2" else "19/20"
                    self.assertEqual(remaps[caption_gate], f"RangedEnabling/{pair}/22/{kind_parameter}")
                    self.assertEqual((data["type"], data["handleName"]), ("Name", "Data"))
                else:
                    self.assertEqual(data["text"], caption)
                group = groups[0]
                self.assertEqual(group["bounds"]["acceptsHWFocus"], "Children")
                if tile == "c4_r1":
                    self.assertEqual(remaps["KindMenu"], f"RangedEnabling/7/18/22/{kind_parameter}")
                else:
                    self.assertNotIn("KindMenu", [g for part in children for g in part["bounds"].get("additionalInvalidatingHandles", [])])
                buttons = self.defs[definition]["componentsData"]
                self.assertEqual(tuple(button["componentData"]["name"] for button in buttons), texts)
                self.assertEqual([button["componentData"]["data"]["buttonId"] for button in buttons], list(range(len(texts))))
                if definition in ("oscDetailCurveButtons", "oscDetailScanRangeButtons"):
                    self.assertEqual([_bounds(button) for button in buttons],
                                     [(0, 0, 96, 16), (0, 18, 96, 16), (0, 36, 96, 16), (0, 54, 96, 16)])
                for button in buttons:
                    data = button["componentData"]["data"]
                    self.assertEqual((data["handleName"], data["numButtonsInGroup"]), ("Data", len(texts)))
                    x, y, w, h = _bounds(button)
                    self.assertLessEqual(x + w, _bounds(group)[2])
                    self.assertLessEqual(y + h, _bounds(group)[3])

    def test_slice_mode_is_a_grid_radio_and_shared_detail_captions(self):
        top = {c["componentData"]["name"]: c for c in self.defs["oscScreenTop"]["componentsData"]}
        self.assertNotIn("oscDetailSliceModeButtons", top)
        self.assertNotIn("MODE", top)
        tile = self.defs["oscDetailTile_r1_c0"]["componentsData"]
        self.assertTrue(any(part["componentData"]["type"] == "oscDetailSliceModeButtons" for part in tile))
        buttons = self.defs["oscDetailSliceModeButtons"]["componentsData"]
        self.assertEqual([button["componentData"]["name"] for button in buttons], ["Off", "Auto", "Manual"])
        self.assertEqual([_bounds(button) for button in buttons], [(0, 0, 96, 16), (0, 18, 96, 16), (0, 36, 96, 16)])
        for cell in self.defs["oscDetailGrid"]["componentsData"]:
            children = self.defs[cell["componentData"]["type"]]["componentsData"]
            remaps = {m["key"]: m["value"] for m in cell["handle remapping"]["map"]}
            for part in children:
                ctype = part["componentData"]["type"]
                if ctype == "oscNativeSetting_toggle":
                    for state, idx in (("StateOff", 0), ("StateOn", 1)):
                        self.assertEqual(remaps[state], f"IndexedEnabling/{idx}/2/{remaps['Data']}")
            dials = [part for part in children if part["componentData"]["type"] in ("rotaryDial_uni", "rotaryDial_bi")]
            if dials:
                labels = [part for part in children if part["componentData"]["name"] in ("name", "value")]
                self.assertEqual(len(labels), 2)
                for label in labels:
                    self.assertEqual(label["componentData"]["data"]["handleName"], "Data")
                    gate = "KindDial" if len(dials) == 2 else dials[0]["bounds"]["additionalInvalidatingHandles"][0]
                    self.assertEqual(label["bounds"]["additionalInvalidatingHandles"], [gate])
                    if gate == "KindDial":
                        kind_param = remaps["Kind1"].split("/")[-1]
                        self.assertEqual(remaps[gate], f"RangedEnabling/1/2/22/{kind_param}")

    def test_setup_controls_and_hit_geometry(self):
        setup = {c["componentData"]["name"]: c for c in self.defs["oscNativeSetup"]["componentsData"]}
        pitch = [c for c in setup.values() if c["componentData"]["type"] == "oscSetupPanel_pitch"]
        self.assertEqual(len(pitch), 1)
        self.assertEqual(pitch[0]["bounds"]["additionalInvalidatingHandles"],
                         [f"IndexedEnabling/1/2/{host_params.parameter('kOscSetupPitchPanel')}"])
        control_names = (
            "Mode", "Ratio source", "BEND WT", "Fixed pitch", "Memory", "LEGATO", "Envelope WT", "SMOOTH",
            "Key Low", "Key High", "Vel Low", "Vel High", "FOLD", "WARP", "Root", "Scale",
            "SNAP NOTE", "Detune mode", "Range", "Curve", "Stack intervals", "Stack repeat",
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
            dial, title, value = _controls(self.defs[zone["componentData"]["type"]])
            _, knob_y, knob_w, knob_h = _bounds(dial)
            self.assertEqual((knob_w, knob_h), (_style_size("dial.vertical")["diameter"],) * 2)
            self.assertLessEqual(_bounds(title)[1] + _bounds(title)[3], knob_y)
            self.assertLessEqual(knob_y + knob_h, _bounds(value)[1])
            for label in (title, value):
                self.assertAlmostEqual(label["componentData"]["data"]["textStyle"]["font"]["height"] / 1.521, float(_style_size("dial.vertical")["font"]), delta=0.1)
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
        for name in ("BEND WT", "LEGATO", "SMOOTH", "FOLD", "WARP", "SNAP NOTE"):
            self.assertTrue(setup[name]["componentData"]["type"].startswith("oscSetupActiveText_"), name)
        for name in ("Ratio source", "Root", "Detune mode", "Stack intervals"):
            self.assertTrue(setup[name]["componentData"]["type"].startswith("oscSetupChoice_"), name)
        for name, options in (("Mode", ["SEMITONES", "HARMONICS", "RATIO"]), ("Memory", ["ALL", "CONTIG.", "PER VOICE"]),
                              ("Envelope WT", ENV), ("Envelope Other", ENV), ("Envelope Sub", ENV),
                              ("Scale", ["OFF", "MAJOR", "NATURAL MINOR", "MAJOR PENTATONIC", "MINOR PENTATONIC", "CUSTOM"]),
                              ("Law", ["Equal power", "Fixed gain"])):
            radio = setup[name]
            self.assertEqual([m["key"] for m in radio["handle remapping"]["map"]], ["Data"])
            definition = self.defs[radio["componentData"]["type"]]
            self.assertTrue(definition["ignoreMousePresses"])
            buttons = definition["componentsData"]
            self.assertEqual([b["componentData"]["name"] for b in buttons], options)
            self.assertEqual([b["componentData"]["data"]["buttonId"] for b in buttons], list(range(len(options))))
            self.assertLessEqual(max(_bounds(b)[0] + _bounds(b)[2] for b in buttons), _bounds(radio)[2])
        # the radios are vertical groups: the Ratio source stands under the Mode radio, the Fixed pitch dial beside it (it takes the place of BEND, which shows only while the pitch tracks) beside the Ratio source
        _, my, mw, mh = _bounds(setup["Mode"])
        self.assertLessEqual(my + mh, _bounds(setup["Ratio source"])[1])
        self.assertLessEqual(_bounds(setup["Ratio source"])[0] + _bounds(setup["Ratio source"])[2], _bounds(setup["Fixed pitch"])[0])
        self.assertLessEqual(_bounds(setup["Mode"])[0] + mw, _bounds(setup["Fixed pitch"])[0])
        self.assertLessEqual(_bounds(setup["Mode"])[0] + mw, _bounds(setup["BEND WT"])[0])
        _, my, _, mh = _bounds(setup["Memory"])   # LEGATO stands under the Phase radio
        self.assertLessEqual(my + mh, _bounds(setup["LEGATO"])[1])
        _, ey, _, eh = _bounds(setup["Envelope WT"])   # SMOOTH stands under the Envelope radio
        self.assertLessEqual(ey + eh, _bounds(setup["SMOOTH"])[1])
        repeat = self.defs[setup["Stack repeat"]["componentData"]["type"]]["componentsData"]
        self.assertEqual([c["componentData"]["data"]["buttonId"] for c in repeat], [0, 1, 2])

    def test_setup_unison_uses_full_size_native_dials_and_conditional_spread_card(self):
        setup = {c["componentData"]["name"]: c for c in self.defs["oscNativeSetup"]["componentsData"]}
        main_diameter = _bounds(_controls(self.defs["oscNativeOutputDial_level"])[0])[2]
        self.assertEqual(main_diameter, _style_size("dial.vertical")["diameter"])
        for name in ("Range", "Curve", "Width", "Shape", "Frame", "Warp 1", "Warp 2", "Start", "Span"):
            entry = setup[name]
            dial, caption, value = _controls(self.defs[entry["componentData"]["type"]])
            self.assertIn(dial["componentData"]["type"], ("rotaryDial_uni", "rotaryDial_bi"))
            self.assertEqual(_bounds(dial)[2:], (main_diameter, main_diameter), name)
            self.assertEqual(_bounds(caption)[0], _bounds(value)[0])
            self.assertEqual(_bounds(caption)[1] + _bounds(caption)[3] + 8, _bounds(dial)[1])
            self.assertEqual(_bounds(dial)[1] + main_diameter + 8, _bounds(value)[1])
            self.assertTrue(_inside((0, 0, *_bounds(entry)[2:]), _bounds(value)))
            self.assertLessEqual(_bounds(value)[0] + _bounds(value)[2], _bounds(entry)[2])
        spread = setup["Panel Spread"]
        self.assertEqual(_bounds(spread), (14, 448, 632, 174))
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

        def check_dials(entry, parent):
            nonlocal checked
            kind = entry["componentData"]["type"]
            comps = self.defs[kind]["componentsData"]
            remap = {m["key"]: parent.get(m["value"], m["value"]) for m in entry["handle remapping"]["map"]}
            knobs = {c["componentData"]["data"]["handleName"] for c in comps if c["componentData"]["type"] == "Knob"}
            values = {c["componentData"]["data"]["handleName"] for c in comps if c["componentData"]["type"] == "Label" and c["componentData"]["data"].get("type") == "Value" and c["componentData"]["name"].startswith("value")}
            knobs.update(_data(c) or "Data" for c in comps if c["componentData"]["type"].startswith("rotaryDial"))
            self.assertTrue(knobs <= values, kind)
            for dial, caption in pairs:
                if dial not in remap or caption not in remap or dial not in values:
                    continue
                checked += 1
                data = alias.get(remap[dial], remap[dial])
                self.assertEqual(number(data), number(alias[remap[caption]]), f"{entry['componentData']['name']}: {dial} and its caption are two controls")
                self.assertNotIn(number(data), replaced, f"{entry['componentData']['name']}: the value text of {dial} (Parameter {number(data)}) has replacement strings")
            if kind == "oscPanelWarp_302":
                for child in comps:
                    if child["componentData"]["type"] in ("oscWarpDials_two", "oscWarpDial_off"):
                        check_dials(child, remap)

        for entry in self.defs["oscNativeAbcSettings"]["componentsData"]:
            check_dials(entry, {})
        self.assertEqual(checked, 27)   # shared position and single phase cells count once per dial face

    def test_block_definitions(self):
        D = self.defs
        # The vertical cells share a centred caption, knob and value, including read-only variants.
        for key in ("oscNativeOutputDial_level", "oscNativeOutputDial_pan", "NativeInactive oscNativeOutputDial_level", "NativeInactive oscNativeOutputDial_pan",
                    "oscPosPanel_uni", "oscPosPanel_bi", "oscPhasePair_286", "oscWarpDials_two", "oscWarpDial_off", "oscPanelWarp_302_one"):
            comps = {c["componentData"]["name"]: c for c in D[key]["componentsData"]}
            if key.startswith("oscPosPanel") or key == "oscPhasePair_286":
                self.assertNotIn("title", comps)
            if key.startswith("oscPosPanel"):
                self.assertEqual(_bounds(comps["knob"]), (62, 39, 96, 96))
            for suffix in (("", "2") if key in ("oscPhasePair_286", "oscWarpDials_two", "oscWarpDial_off") else ("",)):
                name, knob, value = [_bounds(comps[part + suffix]) for part in ("name", "knob", "value")]
                self.assertEqual(knob[2:], (96, 96))
                self.assertEqual((name[0], name[2], name[3]), (value[0], value[2], value[3]))
                self.assertEqual(name[3], 28)
                self.assertEqual(name[1] + name[3] + 8, knob[1])
                self.assertEqual(knob[1] + knob[3] + 8, value[1])
                self.assertEqual(2 * name[0] + name[2], 2 * knob[0] + knob[2])
                for label in ("name", "value"):
                    self.assertTrue(comps[label + suffix]["componentData"]["data"]["textStyle"]["justification"].startswith("horizontallyCentred"))
        two = {c["componentData"]["name"]: c for c in D["oscWarpDials_two"]["componentsData"]}
        self.assertEqual(_bounds(two["name2"])[0], _bounds(two["value2"])[0])
        off = {c["componentData"]["name"]: c for c in D["oscWarpDial_off"]["componentsData"]}
        self.assertEqual(off["knob"]["componentData"]["type"], "rotaryDial_uni_disabled")   # the disabled dial type: no drag
        # the dropdowns: the opener is a component of the page right AFTER its panel (the host runs no Show Overlay inside a focus stop), covers the face,
        # >= 40 px, and the value text keeps clear of the chevron
        page = D["oscNativeAbcSettings"]["componentsData"]
        for key in ("oscPanelWarp_302", "oscPanelWarp_302_one"):
            comps = D[key]["componentsData"]
            self.assertFalse(any(c["componentData"]["type"] == "nativeListTrigger" for c in comps))
            face = _bounds(next(c for c in comps if c["componentData"]["name"] == "face"))
            for index, panel in enumerate(page):
                if panel["componentData"]["type"] != key:
                    continue
                # WARP 1 shares a trigger across both faces. Hidden siblings must never
                # intervene in the focus order of the active view.
                visible = [v for v in VIEWS if _visible(panel, v, 0)]
                self.assertTrue(visible)
                triggers = [next(p for p in page[index + 1:] if _visible(p, v, 0)) for v in visible]
                trigger, origin = triggers[0], _bounds(panel)
                self.assertTrue(all(p is trigger for p in triggers))
                self.assertEqual(trigger["componentData"]["type"], "nativeListTrigger")
                self.assertEqual(_bounds(trigger), (origin[0] + face[0], origin[1], face[2], 56))
                self.assertTrue(_inside(_bounds(trigger), (origin[0] + face[0], origin[1] + face[1], face[2], face[3])))
                for view in VIEWS:
                    face_visible = any(c["componentData"]["type"] in ("oscPanelWarp_302", "oscPanelWarp_302_one")
                                       and _data(c) == _data(panel) and _visible(c, view, 0) for c in page)
                    self.assertEqual(_visible(trigger, view, 0), face_visible)
                self.assertEqual(trigger["bounds"]["acceptsHWFocus"], "Yes")
                remap = {m["key"]: m["value"] for m in panel["handle remapping"]["map"]}
                self.assertEqual({m["key"]: m["value"] for m in trigger["handle remapping"]["map"]}, {"Data": remap["Data"], "ListOpen": remap["ListOpen"]})
            opener = face
            self.assertGreaterEqual(opener[3], 40)
            choice = [c for c in comps if c["componentData"]["name"] == "choice"][0]
            cb = _bounds(choice)
            self.assertLessEqual(cb[0] + cb[2], opener[0] + opener[2] - 28)
            self.assertEqual(choice["componentData"]["data"]["textStyle"]["justification"], "horizontallyCentred verticallyCentred")
        voices = next(c for c in D["oscNativeAbcSettings"]["componentsData"] if c["componentData"]["name"] == "Unison Voices number")
        self.assertEqual(voices["componentData"]["type"], "oscUnisonVoices_138x32")
        self.assertEqual(voices["bounds"]["acceptsHWFocus"], "Yes")
        self.assertIn({"key": "Data", "value": abc("AbcUnisonCount")}, voices["handle remapping"]["map"])
        self.assertFalse(any(c["componentData"]["type"] == "oscNumber_196x40" for c in D["oscPanelUnison"]["componentsData"]))
        count = D["oscUnisonVoices_138x32"]
        self.assertEqual({action["onAction"] for action in count["actions"]}, {"Mouse Down", "Enter Pressed"})
        self.assertTrue(all(action["additionalData"] == "nativeListOverlay" for action in count["actions"]))
        self.assertTrue(any(remap["key"] == "ListOpen" for remap in voices["handle remapping"]["map"]))
        parts = {c["componentData"]["name"]: c for c in count["componentsData"]}
        self.assertEqual(set(parts), {"Face", "focus", "name", "value", "list open"})
        self.assertEqual(_bounds(parts["Face"]), (0, 0, 138, 32))
        self.assertLess(_bounds(parts["name"])[0] + _bounds(parts["name"])[2], _bounds(parts["value"])[0])
        self.assertEqual(parts["value"]["componentData"]["data"]["handleName"], "Data")
        self.assertEqual(parts["name"]["componentData"]["data"]["handleName"], "Caption")
        self.assertFalse(count["disableCoarseDataWheel"])
        panel = {c["componentData"]["name"]: _bounds(c) for c in D["oscPanelUnison"]["componentsData"]}
        self.assertLessEqual(12 + panel["title"][0] + panel["title"][2], _bounds(voices)[0])
        self.assertEqual(panel["knob"][1], panel["knob2"][1])
        self.assertGreaterEqual(406 + panel["knob"][1], _bounds(voices)[1] + _bounds(voices)[3])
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
        from components.style import argb
        self.assertEqual([c["componentData"]["name"] for c in toggle_comps], ["off", "on", "button"])
        for state, label in zip(("off", "on"), toggle_comps[:2]):
            data = label["componentData"]["data"]
            self.assertEqual((label["componentData"]["type"], data["type"], data["handleName"]), ("Label", "Name", "Data"))
            self.assertEqual(data["textStyle"]["colour"], argb(f"active_text.{state}"))
            self.assertEqual(label["bounds"]["additionalInvalidatingHandles"], [f"State{state.title()}"])
            self.assertEqual(_bounds(label), _bounds(toggle_comps[-1]))
        button = toggle_comps[-1]["componentData"]
        self.assertEqual((button["type"], button["data"]["handleName"]), ("Button", "Data"))
        self.assertEqual(button["data"]["onImage"], "native_button_hit.png")
        self.assertEqual(button["data"]["offImage"], "native_button_hit.png")
        self.assertEqual(toggle_comps[-1]["bounds"]["acceptsHWFocus"], "Yes")
        self.assertGreaterEqual(_bounds(toggle_comps[-1])[3], 56)
        self.assertFalse((SKIN / "osc_active_on_125_on.png").exists())
        self.assertFalse((SKIN / "osc_active_on_125_off.png").exists())

        # a panel is its own ground: the border colour as the definition's ground, the fill inset by 1 px, the title
        for key in ("oscPanelUnison", "oscPanelPair_286", "oscPanelWarp_302", "oscPosPanel_uni", "oscPanelTriple_302"):
            first = D[key]["componentsData"][0]
            self.assertEqual(first["componentData"]["type"], "nativePanelFill")
            self.assertEqual(D[key]["backgroundData"]["unfocussed"]["colour"], D["nativePanelKeyline"]["backgroundData"]["unfocussed"]["colour"])
        # Check the vertical dial and the panel title and selector fonts separately.
        def em(comp):
            return comp["componentData"]["data"]["textStyle"]["font"]["height"] / 1.521
        for key, name in (("oscNativeOutputDial_level", "name"), ("oscNativeOutputDial_level", "value")):
            comp = [c for c in D[key]["componentsData"] if c["componentData"]["name"] == name][0]
            self.assertEqual(comp["componentData"]["data"]["textStyle"]["font"]["height"], DIAL_TEXT_HEIGHT, msg=f"{key} {name}")
        for key, name, want in (("oscPanelUnison", "title", 22), ("oscPanelWarp_302", "choice", 22)):
            comp = [c for c in D[key]["componentsData"] if c["componentData"]["name"] == name][0]
            self.assertAlmostEqual(em(comp), want, delta=0.1, msg=f"{key} {name}")

    def test_no_label_is_smaller_than_13_px_on_the_page(self):
        for key in ("oscNativeOutputDial_level", "oscWarpDials_two", "oscPanelUnison", "oscPosPanel_uni", "oscNativeTuneField_138", "oscPanelPair_286", "oscPanelTriple_302", "oscNumber_196x40", "oscPageButton_96x40"):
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
                if tab == "Noise":   # the OUTPUT panel of the oscillator page
                    self.assertEqual(_bounds(component), {"level": (960, 68, 142, 168), "pan": (1122, 68, 142, 168)}[dial])
        self.assertEqual(len(dial_handles), 10)

        play = tabs["Play"]["componentDefinition"]["componentsData"]
        for dial, rect in (("level", (14, 450, 200, 168)), ("pan", (222, 450, 200, 168))):
            instances = [node for node in play if node["componentData"]["name"].startswith("Play Native OSC ")
                         and node["componentData"]["name"].endswith(" " + dial)]
            self.assertCountEqual([node["componentData"]["name"] for node in instances],
                                  [f"Play Native OSC {source} {dial}" for source in ("Osc A", "Osc B", "Osc C", "Osc D", "Noise")])
            for node in instances:
                self.assertEqual(_bounds(node), rect)


if __name__ == "__main__":
    unittest.main()
