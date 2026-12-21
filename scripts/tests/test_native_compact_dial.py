# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import copy
import json
from pathlib import Path
import tempfile
import unittest

from PIL import Image, ImageFont

from components import style
from components.native.level.level import (
    compact_dial_definition, compact_level_definition, stacked_dial_definition,
)
from components.native.pan.pan import compact_pan_definition


def template():
    return {
        "backgroundData": {state: {"colour": "original"} for state in ("focussed", "unfocussed")},
        "actions": [{"handler": "Focus Lost"}, {"handler": "Show Overlay"}],
        "componentsData": [
            {"componentData": {"name": name, "data": {"handleName": "Data", "textStyle": {"font": {}}}},
             "bounds": {"bounds": "0 0 1 1"}}
            for name in ("focus", "knob", "name", "value")
        ],
    }


class CompactNativeDialTests(unittest.TestCase):
    def test_layout_polarity_and_actions(self):
        custom = {"focus": (10, 20, 300, 200), "knob": (5, 5, 80, 80), "name": (60, 10, 40, 30)}
        defaults = {"focus": (0, 0, 192, 108), "knob": (2, 9, 90, 90), "name": (94, 33, 98, 40)}
        for options, polarity, bounds in (({}, "UniPolar", defaults),
                                           ({"rects": custom, "polarity": "BiPolar"}, "BiPolar", custom)):
            with self.subTest(polarity=polarity):
                result = compact_dial_definition(template(), **options)
                components = {c["componentData"]["name"]: c for c in result["componentsData"]}
                self.assertCountEqual([c["componentData"]["name"] for c in result["componentsData"]], bounds)
                for name, rect in bounds.items():
                    self.assertEqual(components[name]["bounds"]["bounds"], "%d %d %d %d" % rect)
                self.assertEqual(components["knob"]["componentData"]["type"], "rotaryDial_bi" if polarity == "BiPolar" else "rotaryDial_uni")
                self.assertEqual(components["knob"]["handle remapping"]["map"], [])   # the dial follows the cell's Data
                self.assertEqual(components["name"]["componentData"]["data"]["handleName"], "Caption")
                self.assertEqual(result["actions"], [{"handler": "Focus Lost"}])

    def test_outputs_and_sdk_template_are_independent(self):
        source = template()
        original = copy.deepcopy(source)
        first = compact_dial_definition(source)
        second = compact_dial_definition(source)
        first["actions"][0]["handler"] = "changed"
        first["backgroundData"]["focussed"]["colour"] = "changed"
        self.assertEqual(source, original)
        self.assertEqual(second["actions"], [{"handler": "Focus Lost"}])
        self.assertEqual(second["backgroundData"]["focussed"]["colour"], style.native_color("transparent"))

    def test_compact_48_pan_and_level_dial_definition(self):
        # the cell rects are the tokens `level.compact_48_rects.*` (components/sizes.json); the name/value rows moved from 4/18 and 22 to 2/20 and 24 in 7dc027812
        compact_48_bounds = {name: tuple(style.size(f"level.compact_48_rects.{name}")) for name in ("focus", "knob", "name", "value")}
        self.assertEqual(compact_48_bounds["name"][0:2], (48, 2))   # left aligned labels beside the knob, same x
        self.assertEqual(compact_48_bounds["value"][0], compact_48_bounds["name"][0])
        for polarity, label in (("BiPolar", "PAN"), ("UniPolar", "LEVEL")):
            with self.subTest(polarity=polarity, label=label):
                result = compact_dial_definition(template(), height=48, polarity=polarity)
                components = {c["componentData"]["name"]: c for c in result["componentsData"]}
                self.assertCountEqual([c["componentData"]["name"] for c in result["componentsData"]], compact_48_bounds)
                for name, rect in compact_48_bounds.items():
                    self.assertEqual(components[name]["bounds"]["bounds"], "%d %d %d %d" % rect)

                self.assertEqual(components["knob"]["componentData"]["type"], "rotaryDial_bi" if polarity == "BiPolar" else "rotaryDial_uni")
                self.assertEqual(components["knob"]["handle remapping"]["map"], [])   # the dial follows the cell's Data

                name_ctrl = components["name"]["componentData"]["data"]
                self.assertEqual(name_ctrl["handleName"], "Caption")
                # the caption is the same style as the value: the token font.value
                self.assertEqual(name_ctrl["textStyle"]["font"]["height"], float(style.size("font.value")))
                # the dial name: upper case, in the colour of the value (one dial text style, 3328da40f)
                self.assertEqual(name_ctrl["textStyle"]["colour"], style.argb("text.value"))
                self.assertEqual(name_ctrl["textStyle"]["case"], "Upper Case")

                val_ctrl = components["value"]["componentData"]["data"]
                self.assertEqual(val_ctrl["handleName"], "Data")
                self.assertEqual(val_ctrl["textStyle"]["font"]["height"], float(style.size("font.value")))
                self.assertEqual(val_ctrl["textStyle"]["colour"], "ffeef1ff")

                self.assertEqual(result["actions"], [{"handler": "Focus Lost"}])
                self.assertEqual(result["backgroundData"]["focussed"]["colour"], style.native_color("transparent"))
                self.assertEqual(result["backgroundData"]["unfocussed"]["colour"], style.native_color("transparent"))

    def test_stacked_dials_place_the_dial_type_on_data(self):
        with tempfile.TemporaryDirectory() as tmp:
            for polarity, kind in (("UniPolar", "rotaryDial_uni"), ("BiPolar", "rotaryDial_bi")):
                definition = stacked_dial_definition(tmp, 120, polarity=polarity)
                knob = next(child for child in definition["componentsData"] if child["componentData"]["name"] == "knob")
                self.assertEqual(knob["componentData"]["type"], kind)
                self.assertEqual(knob["handle remapping"]["map"], [])
                self.assertEqual(knob["bounds"]["bounds"].split()[2:], [str(style.size("dial.vertical")["diameter"])] * 2)
                self.assertEqual(list(Path(tmp).glob("play_sub_*.png")), [])   # no strip per size: the dial type's pictures are the rotary component's

    def test_play_rate_and_rise_bind_their_own_caption(self):
        skin = Path(__file__).resolve().parents[2] / "skin"
        tabs = json.loads((skin / "TUI.json").read_text())["pageData"]["tabs"]
        play = next(tab for tab in tabs if tab["tabName"] == "Play")
        children = {c["componentData"]["name"]: c for c in play["componentDefinition"]["componentsData"]}
        for name, title in (("Play Native EnvLfo RATE 1-6", "RATE"), ("Play LFO Rise", "FADE IN")):
            part = children[name]
            self.assertEqual(part["componentData"]["type"], "playVerticalDial")
            handles = {m["key"]: m["value"] for m in part["handle remapping"]["map"]}
            self.assertEqual(handles["Caption"], f"WithName[{title}]/{handles['Data']}")
        definitions = json.loads((skin / "defs_play.json").read_text())["componentDefinitions"]["localComponentDefinitions"]
        cell = next(e["value"] for e in definitions if e["key"] == "playVerticalDial")
        parts = {p["componentData"]["name"]: p for p in cell["componentsData"]}
        for role, handle in (("name", "Caption"), ("value", "Data")):
            data = parts[role]["componentData"]["data"]
            self.assertEqual(data["handleName"], handle)
            self.assertEqual(data["textStyle"]["font"]["height"], style.host_font_height(style.size("dial.vertical")["font"]))
            self.assertGreaterEqual(int(parts[role]["bounds"]["bounds"].split()[3]), style.size("dial.vertical")["font"])

    def test_play_output_and_envelope_dials_share_the_standard_size(self):
        skin = Path(__file__).resolve().parents[2] / "skin"
        play = json.loads((skin / "defs_play.json").read_text())
        defs = {row["key"]: row["value"] for row in play["componentDefinitions"]["localComponentDefinitions"]}
        diameter = style.size("dial.vertical")["diameter"]
        size = style.size("dial.vertical")["font"]
        expected = {
            "playVerticalDial": ("rotaryDial_uni", ("ATTACK", "DECAY", "SUSTAIN", "RELEASE")),
            "playOscPanDial": ("rotaryDial_bi", ("PAN", "FILTER")),
            "playOscLevelDial": ("rotaryDial_uni", ("LEVEL",)),
        }
        for face in ("playOscPanDial", "NativeInactive playOscPanDial"):
            caption = next(p["componentData"]["data"] for p in defs[face]["componentsData"] if p["componentData"]["name"] == "name")
            self.assertEqual((caption["type"], caption["handleName"]), ("Value", "Caption"))
        for key, (rotary_type, labels) in expected.items():
            with self.subTest(key=key):
                parts = {p["componentData"]["name"]: p for p in defs[key]["componentsData"]}
                rects = {name: tuple(map(int, item["bounds"]["bounds"].split())) for name, item in parts.items()}
                self.assertEqual(parts["knob"]["componentData"]["type"], rotary_type)
                self.assertEqual(rects["knob"][2:], (diameter, diameter))
                self.assertLessEqual(rects["name"][1] + rects["name"][3], rects["knob"][1])
                self.assertLessEqual(rects["knob"][1] + diameter, rects["value"][1])
                for child in ("name", "value"):
                    self.assertEqual(parts[child]["componentData"]["data"]["textStyle"]["font"]["height"], style.host_font_height(size))
                    self.assertGreater(size, style.size("font.value"))
                    font = ImageFont.truetype(str(style.shared_font_path()), size)
                    texts = labels if child == "name" else ("100.0%",)
                    for text in texts:
                        self.assertLessEqual(font.getlength(text), rects[child][2], text)

    def test_native_skin_dial_and_readout(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            for bipolar, kind in ((True, "rotaryDial_bi"), (False, "rotaryDial_uni")):
                source = template()
                source["componentsData"].pop()  # Some SDK knobs only carry the caption.
                factory = compact_pan_definition if bipolar else compact_level_definition
                definition = factory(source, directory)
                children = {c["componentData"]["name"]: c for c in definition["componentsData"]}
                self.assertEqual(children["value"]["bounds"]["bounds"], "%d %d %d %d" % tuple(style.size("level.compact_48_rects.value")))
                self.assertEqual(children["knob"]["componentData"]["type"], kind)
                self.assertEqual(children["knob"]["bounds"]["bounds"], "%d %d %d %d" % tuple(style.size("level.compact_48_rects.knob")))
