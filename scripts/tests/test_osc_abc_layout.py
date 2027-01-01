#!/usr/bin/env python3
# Oscillator root and Setup skin layout, component types and hit geometry.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import re
import sys
import unittest
from collections import namedtuple
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SKIN = ROOT / "skin"
sys.path.insert(0, str(ROOT))
from components.native.host_params import host_params   # noqa: E402
from components.style import host_font_height, size as _style_size   # noqa: E402

# The view and per-Warp enabled handles come from the C++ header.
_WARP_FIELDS = ("kOscWarp1Enabled", "kOscWarp2Enabled")
_HANDLES = host_params.parameter_numbers("kOscSettingsView", "kOscNoiseView", "kOscPositionPolarity", *_WARP_FIELDS)
POSITION_HANDLE = f"Parameter {_HANDLES['kOscPositionPolarity']}"
ROOT_LOAD_HANDLE = "FromGesture/" + host_params.parameter("kOscRootLoad")
VIEW_HANDLES = tuple(f"Parameter {_HANDLES[name]}" for name in ('kOscSettingsView', 'kOscNoiseView'))   # A .. D and the Noise tab
WARP_HANDLES = tuple(f"Parameter {_HANDLES[field]}" for field in _WARP_FIELDS)

# the settings view (kOscSettingsView) values and the ordinals of the OscAbc<N> aliases are read from shell-mpc/native_osc_controls.h (`osc::SettingsView`, `osc::AbcSetting`).
_ABC = ("AbcUnisonCount", "AbcWarp1Type", "AbcWarp2Type", "AbcSource")
_VIEW_NAMES = ("SettingsWavetable", "SettingsSample", "SettingsGranular", "SettingsSpectral", "SettingsMultisample", "SettingsSubType")
_OSC = host_params.offsets(*(f"osc::{name}" for name in _VIEW_NAMES + _ABC))
VIEWS = WAVETABLE, SAMPLE, GRANULAR, SPECTRAL, MULTISAMPLE, SUB = tuple(_OSC[f"osc::{name}"] for name in _VIEW_NAMES)
DIAL_TEXT_HEIGHT = host_font_height(_style_size("dial.vertical")["font"])
Rect = namedtuple("Rect", "x y w h")


def abc(name):
    """The alias of an Osc A / B / C setting in the skin: `OscAbc<N>`, N = the ordinal of `osc::<name>`."""
    return f"OscAbc{_OSC['osc::' + name]}"


def _abcpage():
    """The places of the page: the constants and one-line Rect functions of `oscmodel::abcpage` (shell-mpc/overlay/osc_model.h)."""
    text = (ROOT / "shell-mpc/overlay/osc_model.h").read_text(encoding="utf-8")
    text = text[text.index("namespace abcpage"):text.index("legacyTuneAreaAt")]
    text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
    env = {"Rect": Rect, "__builtins__": {}}
    function = r"constexpr Rect (\w+) \(([^()]*)\) noexcept \{ return \{([^{}]*)\}; \}"
    for name, args, body in re.findall(function, text):
        names = ", ".join(a.split()[-1] for a in args.split(",") if not a.strip().startswith("const Rect"))
        if "const Rect" not in args:
            env[name] = eval(f"lambda {names}: Rect({body})", env)
    for kind, statement in re.findall(r"^constexpr (int|Rect) (k[^;]*);", text, flags=re.M):
        alias = re.match(r"(k\w+) = (\w+ \([^()]*\))$", statement)
        if alias:
            env[alias.group(1)] = eval(alias.group(2), env)
        elif kind == "int":
            for name, value in re.findall(r"(k\w+) = ([^,]+)", statement):
                if "." not in value:
                    env[name] = eval(value, env)
        else:
            for name, values in re.findall(r"(k\w+) \{([^{}]*)\}", statement):
                env[name] = eval(f"Rect({values})", env)
    return env


PAGE = _abcpage()
_INSET = 2   # the display lies inside the frame of its window (abcpage::kFrameInset)


def _definitions():
    out = {}
    for path in sorted(SKIN.glob("defs_*.json")):
        for entry in json.loads(path.read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]:
            out[entry["key"]] = entry["value"]
    return out


def _bounds(entry):
    return tuple(int(v) for v in entry["bounds"]["bounds"].split())


def _type(entry):
    return entry["componentData"]["type"]


def _name(entry):
    return entry["componentData"]["name"]


def _parts(definition):
    return {_name(c): c for c in definition["componentsData"]}


def _map(entry):
    return {m["key"]: m["value"] for m in entry.get("handle remapping", {}).get("map", [])}


def _data(entry):
    return _map(entry).get("Data")


def _visible(entry, view, mask=0, flag=0):
    """Whether the part shows: settings view `view`, warp mask `mask`, `flag` the value of every other two-state gate (a control without effect, a switch)."""
    for gate in entry["bounds"].get("additionalInvalidatingHandles", []):
        parts = gate.split("/")
        handle = parts[-1]
        if handle in VIEW_HANDLES:
            value = view
        elif handle in WARP_HANDLES:
            value = (mask >> WARP_HANDLES.index(handle)) & 1
        elif handle == POSITION_HANDLE:
            value = 2 if view in (SAMPLE, MULTISAMPLE) else 1 if view in (WAVETABLE, SPECTRAL, GRANULAR) else 0
        elif parts[0] == "IndexedEnabling" and parts[2] == "2":
            value = flag
        elif gate in ("TuneOtherGate", "TuneSubGate"):
            if (gate == "TuneSubGate") != (view == SUB):
                return False
            continue
        else:
            continue
        if parts[0] == "IndexedEnabling" and value != int(parts[1]):
            return False
        if parts[0] == "RangedEnabling" and not int(parts[1]) <= value <= int(parts[2]):
            return False
    return True


def _overlap(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def _inside(zone, r):
    return zone[0] <= r[0] and zone[1] <= r[1] and r[0] + r[2] <= zone[0] + zone[2] and r[1] + r[3] <= zone[1] + zone[3]


def _hit(entry):
    """The area of a placed part: a `pageSpan x,y,w,h ...` wrapper covers the page and places its control at x y w h."""
    if _type(entry).startswith("pageSpan "):
        return tuple(int(v) for v in _type(entry).split()[1].split(","))
    return _bounds(entry)


def _expected(view):
    """(component name, place) of the body controls of the page of settings view `view`, from `abcpage`."""
    p = PAGE
    left, cell, button = p["leftCell"], p["randomCell"], p["buttonAt"]
    out = [("Osc output level", p["kLevel"]), ("Osc output pan", p["kPan"])]
    if view == SUB:
        return out + [("osc1.phase sub", p["kSubPhase"]), ("osc1.lowest_only", p["kSubMono"]),
                      ("tune_oct_sub", p["subTuneField"](0)), ("tune_crs_sub", p["subTuneField"](1))]
    out += [(f"tune_{n}", p["tuneField"](i % 2, i // 2)) for i, n in enumerate(("oct", "sem", "fin", "crs"))]
    out += [("tune_track", p["kTrack"]), ("Osc Position " + ("bi" if view in (SAMPLE, MULTISAMPLE) else "uni"), p["kPosition"])]
    if view == GRANULAR:
        out += [("GRAIN", button(0, 0)), ("WINDOW", button(1, 0)), ("osc1.gran.loop_grains", button(1, 1)),
                ("Unison Voices number", p["voicesAt"](4)), ("osc1.warp.type grain", p["kGrainWarp"])]
        out += [(f"osc1.gran.{n}", left(i)) for i, n in enumerate(("density", "length", "len_rand", "rand_offset"))]
        return out + [(f"osc1.gran.{n}", cell(i)) for i, n in enumerate(("rand_pitch", "rand_dir", "pan_rand", "lvl_rand"))]
    out += [("osc1.unison.detune", left(0)), ("osc1.unison.blend", left(1)),
            ("Unison Voices number", p["voicesAt"](4 if view == WAVETABLE else 3))]
    for warp, stem in enumerate(("osc1.warp", "osc1.warp2")):
        out += [(f"{stem}.type", p["warpChoice"](warp)), (f"{stem}.amount", p["warpDial"](warp, 0)), (f"{stem}.phase", p["warpDial"](warp, 1))]
    return out + {
        WAVETABLE: [("MAP", button(0, 0)), ("osc1.phase", left(2)), ("osc1.phase_random", left(3))],
        SAMPLE: [("REGION", button(0, 0)), ("SLICE", button(1, 0)), ("osc1.phase", left(2))],
        SPECTRAL: [("SPECTRAL", button(0, 0)), ("osc1.phase", left(2))],
        MULTISAMPLE: [("ENV", button(0, 0)), ("osc1.multi.vel_override", button(1, 0)), ("osc1.phase_random multi", left(2)),
                      ("osc1.multi.vel_track", left(3))],
    }[view]


class OscAbcLayoutTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.defs = _definitions()
        cls.tui = json.loads((SKIN / "TUI.json").read_text(encoding="utf-8"))
        cls.tabs = {t["tabName"]: t for t in cls.tui["pageData"]["tabs"]}
        cls.osc_a = cls.tabs["Osc A"]["componentDefinition"]["componentsData"]

    def _cells(self, view, mask, flag):
        """(name, bounds, zone) of every control of the page of A .. D; `flag` shows the dimmed twins (their veils lie on them)."""
        header = [("hdr " + _name(e), _hit(e), "header") for e in self.defs["oscHeaderAbc"]["componentsData"]
                  if "HdrOff" not in e["bounds"].get("additionalInvalidatingHandles", []) and _visible(e, view, mask, flag)]
        body = [e for e in self.defs["oscNativeAbcSettings"]["componentsData"] + self.defs["oscNativeTune"]["componentsData"]
                if _type(e) != "ignoredVeil" and _visible(e, view, mask, flag)]
        output = [e for e in self.osc_a if _name(e) in ("Osc output level", "Osc output pan")]
        cells = [(_name(e).replace(" without effect", "").replace(" off", ""), _bounds(e), "body") for e in body]
        cells += [(_name(e), _bounds(e), "body") for e in output]
        return header + cells

    def test_cells_lie_in_their_zones_and_do_not_overlap(self):
        x, right = 8, 1272   # the page grid (components/AGENTS.md)
        zones = {"header": (0, 0, 1280, 56), "body": (x, 56, right - x, 620 - 56)}
        for view in VIEWS:
            window = PAGE["kSubWindow"] if view == SUB else PAGE["kWindow"]
            display = (window.x + _INSET, window.y + _INSET, window.w - 2 * _INSET, window.h - 2 * _INSET)
            for mask in range(4):
                for flag in (0, 1):
                    cells = self._cells(view, mask, flag)
                    where = f"view {view} mask {mask} flag {flag}"
                    for i, (name, b, zone) in enumerate(cells):
                        self.assertTrue(_inside(zones[zone], b), f"{where}: {name} {b} is outside the {zone} zone {zones[zone]}")
                        for other, b2, _ in cells[i + 1:]:
                            self.assertFalse(_overlap(b, b2), f"{where}: {name} {b} overlaps {other} {b2}")

    def test_no_control_stands_on_the_display(self):
        on_display = set()
        for view in VIEWS:
            window = PAGE["kSubWindow"] if view == SUB else PAGE["kWindow"]
            display = (window.x + _INSET, window.y + _INSET, window.w - 2 * _INSET, window.h - 2 * _INSET)
            for flag in (0, 1):
                on_display.update((name, b, display) for name, b, _ in self._cells(view, 3, flag) if _overlap(display, b))
        self.assertEqual(sorted(on_display), [], "(control, bounds, display)")

    def test_display_load_and_message_places(self):
        d = PAGE["kDisplay"]
        load = [e for e in self.defs["oscNativeDetail"]["componentsData"] if _data(e) == ROOT_LOAD_HANDLE]
        self.assertEqual(len(load), 1)
        self.assertEqual(load[0]["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/{host_params.parameter('kOscRootLoadView')}"])
        b = _bounds(load[0])
        self.assertTrue(_inside(d, b))
        self.assertLessEqual(abs((b[0] + b[2] // 2) - (d.x + d.w // 2)), 2)
        for tab in ("Osc A", "Osc B", "Osc C", "Osc D"):
            by_name = {_name(c): _bounds(c) for c in self.tabs[tab]["componentDefinition"]["componentsData"]}
            self.assertEqual(by_name["Native Osc Missing Page"], (d.x, d.y, d.w, 48))
            self.assertEqual((by_name["Native Osc Message"][0], by_name["Native Osc Message"][2]), (d.x, d.w))
            self.assertTrue(_inside(d, by_name["Native Osc Message"]))

    def test_every_type_shows_its_controls_on_the_places_of_the_cpp_table(self):
        parts = (self.defs["oscNativeAbcSettings"]["componentsData"] + self.defs["oscNativeTune"]["componentsData"]
                 + [e for e in self.osc_a if _name(e) in ("Osc output level", "Osc output pan")])
        for view in VIEWS:
            # flag 0: VEL TRACK is its read-only twin " off" (VEL OVR off), on the place of the live dial
            shown = sorted((_name(e).removesuffix(" off"), _bounds(e)) for e in parts if _type(e) != "ignoredVeil" and _visible(e, view, 3))
            self.assertEqual(shown, sorted((n, tuple(r)) for n, r in _expected(view)), f"view {view}")

    def test_dimmed_twins_stand_where_the_live_control_stands(self):
        for definition in ("oscNativeAbcSettings", "oscNoiseSettingsLayer", "oscNoiseSurface"):
            parts = _parts(self.defs[definition])
            twins = [n for n in parts if n.endswith(" without effect")]
            self.assertTrue(twins, definition)
            for name in twins:
                live = name[:-len(" without effect")]
                # a twin of another cell type is its own dimmed look; one of the same type has the veil over it
                for other in (name, name + " veil") if _type(parts[name]) == _type(parts[live]) else (name,):
                    self.assertEqual(_bounds(parts[other]), _bounds(parts[live]), other)
        parts = _parts(self.defs["oscNativeAbcSettings"])
        for warp in ("osc1.warp", "osc1.warp2"):
            for dial in (".amount", ".phase"):
                off = parts[warp + dial + " off"]   # type None: the read-only twin, on the same place
                self.assertEqual(_type(off), "NativeInactive oscRootDial_uni")
                self.assertEqual(_bounds(off), _bounds(parts[warp + dial]))

    def test_noise_cells_stand_on_the_grid_and_do_not_overlap(self):
        p, power = PAGE, host_params.engine_parameters("noise.on")["noise.on"]
        parts = self.defs["oscNoiseSettingsLayer"]["componentsData"] + self.defs["oscNoiseSurface"]["componentsData"]
        controls = [e for e in parts if _name(e).startswith(("noise.", "noise_"))]
        common = {"noise.env": tuple(p["kNoiseEnv"]), "noise_blend": tuple(p["leftCell"](1)), "noise.pitch": tuple(p["tuneField"](0, 0)),
                  "noise.fine": tuple(p["tuneField"](1, 0)), "noise.keytrack": tuple(p["kNoiseKey"]), "noise.color": tuple(p["noiseCell"](0)),
                  # KEY RANGE: the TUNE fields again, under the caption on the line of the bottom groups
                  "noise.map.key_low": (p["tuneField"](0, 0)[0], 450, *p["tuneField"](0, 0)[2:]), "noise.map.key_high": (p["tuneField"](1, 0)[0], 450, *p["tuneField"](1, 0)[2:])}
        kinds = {1: {"noise.stereo": p["noiseCell"](1), "noise.random_phase": p["noiseSwitch"](0)},
                 2: {"noise.start": p["noiseCell"](1), "noise.random_phase": p["noiseSwitch"](0), "noise.loop_mode": p["kNoiseLoop"]}}
        detail = f"/{host_params.parameter('kOscDetail')}"
        for view, extra in kinds.items():
            shown = [(_name(e), _bounds(e)) for e in controls if _type(e) != "ignoredVeil" and _visible(e, view)]
            self.assertEqual(sorted(shown), sorted(list(common.items()) + [(n, tuple(r)) for n, r in extra.items()]), view)
            for i, (name, b) in enumerate(shown):
                for other, b2 in shown[i + 1:]:
                    self.assertFalse(_overlap(b, b2), f"noise view {view}: {name} {b} overlaps {other} {b2}")
        blend = next(e for e in parts if _name(e) == "noise_blend")
        self.assertTrue(any(g.endswith(detail) for g in blend["bounds"]["additionalInvalidatingHandles"]))
        single = _parts(self.defs["oscNoiseSettingsLayer"])
        self.assertIn("IndexedEnabling/0/2/" + power, single["off veil"]["bounds"]["additionalInvalidatingHandles"])
        for name in ("Noise Header", "Noise Sample Header"):
            bindings = _map(single[name])
            self.assertEqual(bindings["HdrPower"], power)
            self.assertEqual(bindings["HdrTitle"], "WithName[NOISE]/" + power)
            self.assertEqual(bindings["HdrOn"], "IndexedEnabling/1/2/" + power)
            self.assertEqual(bindings["HdrOff"], "IndexedEnabling/0/2/" + power)

    def test_warp_lists_show_on_the_types_that_warp(self):
        warp = _parts(self.defs["oscNativeAbcSettings"])["osc1.warp.type"]
        self.assertEqual(_data(warp), abc("AbcWarp1Type"))
        for view in range(SUB + 1):
            self.assertEqual(_visible(warp, view), view in (WAVETABLE, SAMPLE, SPECTRAL, MULTISAMPLE), view)

    def test_header_setup_and_route_use_expected_components(self):
        hdr = self.defs["oscHeaderAbc"]
        self.assertTrue(hdr.get("ignoreMousePresses", False))
        entries = hdr["componentsData"]
        active = {(_data(e), _type(e)): _hit(e) for e in entries if "HdrOff" not in e["bounds"].get("additionalInvalidatingHandles", [])}
        setup = PAGE["kSetup"]
        # ONE dropdown for the type and the source, up to the 8 px gap before SETUP; it shows the type name as its caption
        source_rect = (131, setup.y, setup.x - 8 - 131, setup.h)
        self.assertEqual(active[("HdrSource", "oscHeaderSource")], source_rect)
        self.assertNotIn("oscHeaderTable", self.defs)
        self.assertNotIn("oscHeaderType", self.defs)
        self.assertFalse([k for k in active if k[0] == "HdrType"], "no cell of its own for the type on the header")
        source = self.defs["oscHeaderSource"]
        caption = _parts(source)["Title"]
        self.assertEqual((_type(caption), caption["componentData"]["data"]["type"], caption["componentData"]["data"]["handleName"]), ("Label", "Value", "Data"))
        self.assertEqual(_bounds(_parts(source)["Selector face"]), (0, 0) + source_rect[2:])
        self.assertIn(("Mouse Down", "Show Overlay"), {(a["onAction"], a["handler"]) for a in source["actions"]})
        self.assertIn({"key": "Data", "value": "HdrSource"}, _parts(hdr)["Source"]["handle remapping"]["map"])
        self.assertNotIn("oscHeaderBrowse", self.defs)
        self.assertNotIn(("HdrBrowse", "oscHeaderBrowse"), active)
        for retired in ("oscHeaderOptions", "oscHeaderDetail", "oscHeaderUnison"):
            self.assertNotIn(retired, self.defs)
        self.assertEqual(active[("HdrOptions", "oscHeaderSetup")], tuple(setup))
        self.assertEqual(active[("HdrRoute", "pageSpan 1122,0,150,56 NativeActive filterSelectorRoute_150x40")], (1122, 0, 150, 56))
        self.assertEqual(_parts(hdr)["Setup"]["bounds"]["acceptsHWFocus"], "Yes")
        route = self.defs["filterSelectorRoute_150x40"]
        self.assertEqual(_parts(route)["Selector face"]["componentData"]["data"]["image"], "selector_dropdown_150x40_route.png")
        self.assertIn(("Enter Pressed", "Show Overlay"), {(a["onAction"], a["handler"]) for a in route["actions"]})

    def test_every_value_text_belongs_to_the_control_of_its_dial(self):
        """A dial's knob and value text are one handle, its caption alias names the same Parameter as the Data alias, and the Parameter of a value text has no
        replacementStrings in TUI.json (the host draws those instead of the display: a BLEND on Parameter 2987 read 'Digital Hash')."""
        replaced = {int(e["key"].split()[1]) for e in self.tui["pageData"]["replacementStrings"] if e["key"].startswith("Parameter ")}
        layer = _parts(self.defs["oscNativeSettingsLayer"])["Osc ABC"]
        alias = _map(layer)

        def number(value):
            return int(alias.get(value, value).split("Parameter ")[1])

        dials = [e for e in self.defs["oscNativeAbcSettings"]["componentsData"] if "oscRootDial_" in _type(e)]
        self.assertTrue(dials)
        for entry in dials:
            comps = _parts(self.defs[_type(entry)])
            self.assertEqual(comps["value"]["componentData"]["data"]["handleName"], comps["knob"]["componentData"]["data"].get("handleName", "Data"), _type(entry))
            remap = _map(entry)
            self.assertEqual(number(remap["Data"]), number(remap["Caption"]), f"{_name(entry)}: the dial and its caption are two controls")
            self.assertNotIn(number(remap["Data"]), replaced, f"{_name(entry)}: its value text (Parameter {number(remap['Data'])}) has replacement strings")

    def test_vertical_cells_share_one_stack(self):
        width = {"oscRootDial_uni": PAGE["kCellW"], "oscRootDial_bi": PAGE["kCellW"], "NativeInactive oscRootDial_uni": PAGE["kCellW"],
                 **{f"{p}oscNativeOutputDial_{d}": PAGE["kLevel"].w for p in ("", "NativeInactive ") for d in ("level", "pan")}}
        for key, w in width.items():
            comps = _parts(self.defs[key])
            name, knob, value = (_bounds(comps[part]) for part in ("name", "knob", "value"))
            self.assertEqual(knob[2:], (96, 96), key)
            self.assertEqual(name, (0, 0, w, 28), key)
            self.assertEqual(value, (0, PAGE["kVerticalCellH"] - 28, w, 28), key)
            self.assertEqual(name[1] + name[3] + 8, knob[1], key)
            self.assertEqual(knob[1] + knob[3] + 8, value[1], key)
            self.assertEqual(2 * knob[0] + knob[2], w, key)
            for label in ("name", "value"):
                style = comps[label]["componentData"]["data"]["textStyle"]
                self.assertTrue(style["justification"].startswith("horizontallyCentred"))
                self.assertEqual(style["font"]["height"], DIAL_TEXT_HEIGHT, f"{key} {label}")
        self.assertEqual(_type(_parts(self.defs["NativeInactive oscRootDial_uni"])["knob"]), "rotaryDial_uni_disabled")

    def test_dropdowns_and_voices(self):
        for key in ("oscWarpType", "oscGrainWarpType"):
            definition = self.defs[key]
            comps = _parts(definition)
            face, choice = _bounds(comps["Selector face"]), _bounds(comps["Title"])
            self.assertEqual(face[3], 40, key)
            self.assertLessEqual(choice[0] + choice[2], face[0] + face[2] - 28, key)   # clear of the chevron
            if "name" in comps:
                name = _bounds(comps["name"])
                self.assertLessEqual(name[0] + name[2], choice[0], key)
            self.assertEqual(comps["Title"]["componentData"]["data"]["textStyle"]["justification"], "horizontallyCentred verticallyCentred")
            self.assertIn(("Mouse Down", "Show Overlay"), {(a["onAction"], a["handler"]) for a in definition["actions"]})
        page = self.defs["oscNativeAbcSettings"]["componentsData"]
        for entry in page:
            if _type(entry) in ("oscWarpType", "oscGrainWarpType"):
                self.assertGreaterEqual(_bounds(entry)[3], 40, _name(entry))
                self.assertEqual(entry["bounds"]["acceptsHWFocus"], "Yes")
                self.assertIn("ListOpen", _map(entry))
        voices = [e for e in page if _name(e) == "Unison Voices number"]
        self.assertTrue(voices)
        for entry in voices:
            self.assertEqual(_type(entry), "oscUnisonVoices_138x40")
            self.assertEqual(entry["bounds"]["acceptsHWFocus"], "Yes")
            self.assertEqual(_data(entry), abc("AbcUnisonCount"))
            self.assertNotIn("ListOpen", _map(entry))
        count = self.defs["oscUnisonVoices_138x40"]
        for action in ("Mouse Down", "Enter Pressed"):
            self.assertIn((action, "fx editor number menu"), {(a["onAction"], a.get("additionalData")) for a in count["actions"]})
        parts = _parts(count)
        self.assertEqual(_bounds(parts["Face"]), (0, 0, 138, 40))
        name, value = _bounds(parts["name"]), _bounds(parts["value"])
        self.assertLessEqual(name[0] + name[2], value[0])
        self.assertEqual(parts["value"]["componentData"]["data"]["handleName"], "Data")
        self.assertEqual(parts["name"]["componentData"]["data"]["handleName"], "Caption")
        self.assertFalse(count["disableCoarseDataWheel"])
        field = self.defs["oscNativeTuneField_144"]
        self.assertTrue(any(a.get("additionalData", "").startswith("fx editor number menu") for a in field["actions"]))
        parts = _parts(field)
        face, name, value = (_bounds(parts[key]) for key in ("Face", "name", "value"))
        self.assertTrue(_inside(face, name))
        self.assertTrue(_inside(face, value))
        self.assertLessEqual(name[0] + name[2], value[0])
        self.assertEqual(name[1], value[1])

    def test_noise_headers(self):
        D = self.defs
        for header in ("oscHeaderNoise", "oscHeaderNoiseSample"):
            kind = _parts(D[header])["Kind"]
            self.assertEqual(_type(kind), "oscHeaderKindButtons")
            self.assertEqual(kind["handle remapping"]["map"], [{"key": "Data", "value": "HdrKind"}])
        self.assertEqual([_name(b) for b in D["oscHeaderKindButtons"]["componentsData"] if _type(b) == "Button"], ["NOISE", "SAMPLE"])
        self.assertEqual(_type(_parts(D["oscHeaderNoise"])["Sound"]), "oscHeaderSound")
        sample = _parts(D["oscHeaderNoiseSample"])["Sample"]
        self.assertEqual(_type(sample), "oscHeaderSound")
        self.assertEqual(_data(sample), "HdrSource")
        layer = _parts(D["oscNoiseSettingsLayer"])
        self.assertIn("HdrSound", _map(layer["Noise Header"]))
        source = host_params.parameter_numbers("kOscAbcSettings")["kOscAbcSettings"] + _OSC["osc::AbcSource"]
        self.assertEqual(_map(layer["Noise Sample Header"]).get("HdrSource"), f"Parameter {source}")

    def test_no_label_is_smaller_than_13_px_on_the_page(self):
        keys = ["oscRootDial_uni", "oscRootDial_bi", "oscNativeOutputDial_level", "oscNativeTuneField_144", "oscPageButton_96x56",
                "oscUnisonVoices_138x40", "oscWarpType", "oscGrainWarpType"] + [k for k in self.defs if k.startswith("oscBlock_")]
        for key in keys:
            for c in self.defs[key]["componentsData"]:
                if _type(c) == "Label":
                    self.assertGreaterEqual(c["componentData"]["data"]["textStyle"]["font"]["height"] / 1.521, 12.95, f"{key} {_name(c)}")

    def test_noise_kept_and_osc_d_replaces_sub(self):
        self.assertNotIn("oscHeaderSub", self.defs)
        tabs = self.tabs
        self.assertNotIn("Sub", tabs)
        self.assertEqual((tabs["Osc D"]["fnKeyIndex"], tabs["Osc D"]["fnKeySubIndex"]), (1, 3))
        osca = [_type(c) for c in tabs["Osc A"]["componentDefinition"]["componentsData"]]
        oscd = [_type(c) for c in tabs["Osc D"]["componentDefinition"]["componentsData"]]
        self.assertEqual(osca, oscd)
        dial_handles = set()
        for tab in ("Osc A", "Osc B", "Osc C", "Osc D", "Noise"):
            children = _parts(tabs[tab]["componentDefinition"])
            for dial in ("pan", "level"):
                component = children[f"Osc output {dial}"]
                bindings = _map(component)
                dial_handles.add(bindings["Data"])
                self.assertEqual(bindings["Caption"], f"WithName[{dial.upper()}]/{bindings['Data']}")
                self.assertEqual(_bounds(component), tuple(PAGE["kLevel" if dial == "level" else "kPan"]))
        self.assertEqual(len(dial_handles), 10)

        play = tabs["Play"]["componentDefinition"]["componentsData"]
        rects = {}
        for dial in ("level", "pan"):
            instances = [node for node in play if _name(node).startswith("Play Native OSC ") and _name(node).endswith(" " + dial)]
            self.assertCountEqual([_name(node) for node in instances],
                                  [f"Play Native OSC {source} {dial}" for source in ("Osc A", "Osc B", "Osc C", "Osc D", "Noise")])
            self.assertEqual(len({_bounds(node) for node in instances}), 1, dial)   # the five sources share the place
            rects[dial] = _bounds(instances[0])
        self.assertFalse(_overlap(rects["level"], rects["pan"]))


if __name__ == "__main__":
    unittest.main()
