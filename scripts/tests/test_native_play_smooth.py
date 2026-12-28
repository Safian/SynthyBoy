# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import copy
import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageFont

from components import style
from components.native.host_params import host_params
from components.native.button.button import HIT_ALPHA
from components.native.focus_stops import focus_order

from components.native.level.level import (
    PLAY_SMOOTH_RECTS,
    build_native_smooth_dial_with_indicator_definition,
    build_native_smooth_dual_state_pair,
    build_standalone_smooth,
    clone,
    instantiate_standalone_smooth_for_tab,
    is_smooth_applicable,
    lfo_smooth_param_key,
    smooth_binding,
)


class TestNativePlaySmooth(unittest.TestCase):
    def setUp(self):
        self.template = {
            "componentData": {"type": "toggleIcon", "name": "Template Toggle"},
            "parameterIndex": 0,
            "handle remapping": {
                "map": [
                    {"key": "Value", "value": "Parameter 0"},
                    {"from": "Enable", "value": "Parameter 0"},
                    {"key": "Caption", "value": "OldCaption"},
                ]
            },
            "bounds": {
                "acceptsHWFocus": "Yes",
                "showWhenDataModelInvalid": "Hide",
                "whenVisible": "WhenValid",
                "bounds": "0 0 56 56",
                "additionalInvalidatingHandles": [
                    "IndexedEnabling/1/2/Parameter 42",
                    "KeepHandle",
                ],
            },
        }

    def test_is_smooth_applicable(self):
        # Standard LFOs 1..10 support smoothing
        for i in range(1, 11):
            self.assertTrue(is_smooth_applicable(i))
            self.assertTrue(is_smooth_applicable("LFO %d" % i))
            self.assertTrue(is_smooth_applicable("lfo%d" % i))

        # Random LFOs do NOT support smoothing
        for i in range(11, 15):
            self.assertFalse(is_smooth_applicable(i))
        for r in ("R1", "R2", "R3", "R4", "RND 1", "rnd2", "Random 1"):
            self.assertFalse(is_smooth_applicable(r))

    def test_lfo_smooth_param_key(self):
        self.assertEqual(lfo_smooth_param_key(1), "lfo1.smooth")
        self.assertEqual(lfo_smooth_param_key(10), "lfo10.smooth")
        self.assertEqual(lfo_smooth_param_key("LFO 3"), "lfo3.smooth")
        self.assertIsNone(lfo_smooth_param_key("RND 1"))
        self.assertIsNone(lfo_smooth_param_key(12))

    def test_compact_smooth_binding(self):
        proxy_indices = [100, 101, 102, 103, 104, 105, 106, 107]
        bound = smooth_binding(self.template, clone, proxy_indices, (10, 20, 56, 56))
        self.assertEqual(bound["componentData"]["name"], "Smooth")
        val_map = next(m for m in bound["handle remapping"]["map"] if m.get("key") == "Value")
        self.assertEqual(val_map["value"], "Parameter 104")
        self.assertEqual(bound["bounds"]["bounds"], "10 20 56 56")

    def test_build_standalone_smooth_standard_lfo(self):
        comp = build_standalone_smooth(self.template, 1, 1508, (500, 600, 180, 56))
        self.assertIsNotNone(comp)
        self.assertEqual(comp["componentData"]["name"], "LFO 1 Smooth Native")
        self.assertEqual(comp["bounds"]["bounds"], "500 600 180 56")
        self.assertEqual(comp["bounds"]["acceptsHWFocus"], "Yes")
        self.assertEqual(comp["bounds"]["showWhenDataModelInvalid"], "Show")
        self.assertEqual(comp["bounds"]["whenVisible"], "Always")

        # Caption remapped
        caption_map = next(m for m in comp["handle remapping"]["map"] if m.get("key") == "Caption")
        self.assertEqual(caption_map["value"], "WithName[Smooth]/Parameter 1508")

        # Enable mapping stripped
        self.assertFalse(any(m.get("from") == "Enable" or m.get("key") == "Enable" for m in comp["handle remapping"]["map"]))

    def test_build_standalone_smooth_inapplicable_random_lfo(self):
        # Smoothing does not exist on random LFOs; must return None
        self.assertIsNone(build_standalone_smooth(self.template, 11, 2000, (0, 0, 56, 56)))
        self.assertIsNone(build_standalone_smooth(self.template, "RND 1", 2000, (0, 0, 56, 56)))

    def test_build_standalone_smooth_overlay_precedence(self):
        comp = build_standalone_smooth(self.template, 2, 1521, (10, 20, 56, 56), overlay_param=800, last_visible_frame=18)
        handles = comp["bounds"]["additionalInvalidatingHandles"]
        self.assertIn("RangedEnabling/0/18/33/Parameter 800", handles)
        self.assertIn("KeepHandle", handles)

    def test_instantiate_standalone_smooth_for_tab(self):
        tab = {"componentDefinition": {"componentsData": []}}
        # Standard LFO 1: instantiates and appends
        comp = instantiate_standalone_smooth_for_tab(tab, 1, 1508, (10, 20, 180, 56), template=self.template)
        self.assertIsNotNone(comp)
        self.assertEqual(len(tab["componentDefinition"]["componentsData"]), 1)

        # Random LFO 1: skipped
        comp_rnd = instantiate_standalone_smooth_for_tab(tab, "RND 1", 1508, (10, 20, 180, 56), template=self.template)
        self.assertIsNone(comp_rnd)
        self.assertEqual(len(tab["componentDefinition"]["componentsData"]), 1)

    def test_build_native_smooth_dial_with_indicator_definition(self):
        comp_def = build_native_smooth_dial_with_indicator_definition(active=True)
        self.assertEqual(comp_def["version"], 2)
        children = comp_def["componentsData"]
        knob = next(c for c in children if c["componentData"]["name"] == "knob")
        self.assertEqual(knob["componentData"]["type"], "rotaryDial_uni")
        self.assertEqual(knob["handle remapping"]["map"], [])
        names = [c["componentData"]["name"] for c in children]
        self.assertIn("knob", names)
        self.assertNotIn("led", names)
        self.assertIn("name", names)
        self.assertIn("value", names)
        self.assertIn("focus", names)

        led_entry = next(c for c in children if c["componentData"]["name"] == "name")
        self.assertEqual(led_entry["componentData"]["type"], "Button")
        self.assertEqual(led_entry["componentData"]["data"]["handleName"], "State")
        self.assertEqual(led_entry["componentData"]["data"]["onImage"], "smooth_caption_on.png")
        self.assertEqual(comp_def["disableCoarseDataWheel"], False)

        # Passive / inactive definition
        comp_off = build_native_smooth_dial_with_indicator_definition(active=False)
        off_children = {c["componentData"]["name"]: c for c in comp_off["componentsData"]}
        self.assertEqual(off_children["knob"]["componentData"]["type"], "rotaryDial_uni_disabled")   # the disabled twin of the dial type: no drag, no touch
        self.assertEqual(off_children["knob"]["bounds"]["acceptsHWFocus"], "No")
        self.assertEqual(off_children["focus"]["bounds"]["acceptsHWFocus"], "No")
        self.assertEqual(comp_off["disableCoarseDataWheel"], True)
        # Value text colour is dimmed
        self.assertIn("colour", off_children["value"]["componentData"]["data"]["textStyle"])
        # Caption is still clickable Button with handle
        self.assertEqual(off_children["name"]["componentData"]["type"], "Button")

    def test_play_smooth_rects_hitbox_and_disjoint_targets(self):
        _, _, f_w, f_h = PLAY_SMOOTH_RECTS["focus"]
        k_x, k_y, k_w, k_h = PLAY_SMOOTH_RECTS["knob"]
        n_x, n_y, n_w, n_h = PLAY_SMOOTH_RECTS["name"]
        v_x, v_y, v_w, v_h = PLAY_SMOOTH_RECTS["value"]

        # The short heading is the hit area of the existing on/off switch.
        diameter = style.size("dial.vertical")["diameter"]
        self.assertEqual((n_w, n_h), (diameter, style.size("dial.vertical")["name_height"]))
        self.assertEqual((k_w, k_h), (diameter, diameter))
        font_size = style.size("dial.vertical")["font"]
        self.assertGreater(font_size, style.size("font.value"))
        font = ImageFont.truetype(str(style.shared_font_path()), font_size)
        self.assertLess(font.getlength("SMOOTH"), n_w)
        self.assertEqual(n_x + n_w / 2, k_x + k_w / 2)
        self.assertEqual(v_x + v_w / 2, k_x + k_w / 2)
        self.assertLessEqual(n_y + n_h, k_y)
        self.assertLessEqual(k_y + k_h, v_y)
        for x, y, w, h in ((n_x, n_y, n_w, n_h), (k_x, k_y, k_w, k_h), (v_x, v_y, v_w, v_h)):
            self.assertLessEqual(x + w, f_w)
            self.assertLessEqual(y + h, f_h)

    def test_play_timing_stacks_led_options_beside_smooth(self):
        skin = Path(__file__).resolve().parents[2] / "skin"
        play = json.loads((skin / "defs_play.json").read_text())
        defs = {row["key"]: row["value"] for row in play["componentDefinitions"]["localComponentDefinitions"]}
        timing = defs["playLfoTimingButtons"]
        self.assertTrue(timing["ignoreMousePresses"])
        buttons = [part for part in timing["componentsData"] if part["componentData"]["type"] == "Button"]   # beside the cursor ring
        self.assertEqual([b["componentData"]["name"] for b in buttons], ["HZ", "BPM", "KEY"])
        visible_rows = []
        for index, button in enumerate(buttons):
            data = button["componentData"]["data"]
            self.assertEqual((data["buttonId"], data["numButtonsInGroup"], data["handleName"]), (index, 3, "Data"))
            self.assertTrue(data["onImage"].startswith("btn_radio_led_vertical_large_"))
            y = index * 38
            self.assertEqual(button["bounds"]["bounds"], f"0 {y} 96 32")
            with Image.open(skin / data["onImage"]) as face:
                _, top, _, bottom = face.getchannel("A").point(lambda a: 255 if a >= 80 else 0).getbbox()
            visible_rows.append((y + top, y + bottom))
        self.assertEqual([bottom - top for top, bottom in visible_rows], [14, 14, 14])
        for (_, bottom), (top, _) in zip(visible_rows, visible_rows[1:]):
            self.assertEqual(top - bottom, 24)

        tabs = focus_order.strip_plain(json.loads((skin / "TUI.json").read_text()))["pageData"]["tabs"]
        tab = next(tab for tab in tabs if tab["tabName"] == "Play")
        children = {c["componentData"]["name"]: c for c in tab["componentDefinition"]["componentsData"]}
        row = children["Play Native EnvLfo TIMING 1-6"]
        self.assertEqual([m for m in row["handle remapping"]["map"] if m["key"] != "QBank"], [{"key": "Data", "value": host_params.parameter("kPlayLfoStandardSync")}])
        self.assertEqual(row["bounds"]["acceptsHWFocus"], "Yes")   # a row of radio buttons is one cursor stop (components/native/focus_stops)
        x, y, width, height = map(int, row["bounds"]["bounds"].split())
        self.assertEqual((width, height), (96, 108))
        rate_x, _, rate_width, _ = map(int, children["Play Native EnvLfo RATE 1-6"]["bounds"]["bounds"].split())
        smooth_x, _, _, _ = map(int, children["Play LFO Smooth"]["bounds"]["bounds"].split())
        self.assertGreater(x, rate_x + rate_width)
        rise_x, _, rise_width, _ = map(int, children["Play LFO Rise"]["bounds"]["bounds"].split())
        self.assertEqual((x - rate_x - rate_width, rise_x - x - width, smooth_x - rise_x - rise_width), (8, 8, 8))   # the one gap of the page grid
        self.assertLessEqual(y + height, 628)
        for state in ("on", "off"):
            with Image.open(skin / f"play_smooth_title_{state}.png") as caption:
                self.assertGreaterEqual(caption.getchannel("A").getextrema()[0], HIT_ALPHA)
        for name in ("Play LFO Smooth", "Play LFO Smooth Off"):
            sx, sy, sw, sh = map(int, children[name]["bounds"]["bounds"].split())
            self.assertLessEqual(x + width, sx)
            self.assertLess(y, sy + sh)
            self.assertLess(sy, y + height)
            self.assertLessEqual(sx + sw, 1280)
            self.assertLessEqual(sy + sh, 628)

    def test_play_source_face_and_attack_knob_align_with_the_control_band(self):
        skin = Path(__file__).resolve().parents[2] / "skin"
        play = json.loads((skin / "defs_play.json").read_text())
        defs = {row["key"]: row["value"] for row in play["componentDefinitions"]["localComponentDefinitions"]}
        tabs = focus_order.strip_plain(json.loads((skin / "TUI.json").read_text()))["pageData"]["tabs"]
        children = next(tab for tab in tabs if tab["tabName"] == "Play")["componentDefinition"]["componentsData"]

        def center_y(node):
            _, y, _, height = map(int, node["bounds"]["bounds"].split())
            return y + height / 2

        attack = next(node for node in children if node["componentData"]["name"] == "Play Env Attack")
        self.assertEqual(attack["componentData"]["type"], "playVerticalDial")

        face = next(node for node in defs["playOscSourceTitled"]["componentsData"]
                    if node["componentData"]["name"] == "Selector face")
        sources = ("Osc A", "Osc B", "Osc C", "Osc D", "Noise")
        fields = ("power", "routing", "source", "pan", "level")
        play = [node for node in children if node["componentData"]["name"].startswith("Play Native OSC ")]
        self.assertCountEqual([node["componentData"]["name"] for node in play],
                              [f"Play Native OSC {source} {field}" for source in sources for field in fields])
        controls = {node["componentData"]["name"]: node for node in play}
        native = host_params.parameters("kPlayOsc", "kPlayOscRoute", "kPlayOscSource")
        selectors = host_params.internal_parameters("hostmap::kPlayBase", "hostmap::kOverlayIndex")
        keys = ("osc1", "osc2", "osc3", "osc4", "noise")
        engine = host_params.engine_parameters(*(f"{key}.{field}" for key in keys
                                                 for field in ("on", "level", "filter" if key == "noise" else "pan")))
        for index, (source, key) in enumerate(zip(sources, keys)):
            power = engine[key + ".on"]
            expected = {"power": power, "routing": native["kPlayOscRoute"], "source": native["kPlayOscSource"],
                        "level": engine[key + ".level"], "pan": engine["noise.filter" if key == "noise" else key + ".pan"]}
            gates = ["RangedEnabling/1/9/10/" + native["kPlayOsc"],
                     "RangedEnabling/0/18/33/" + selectors["hostmap::kOverlayIndex"],
                     f"IndexedEnabling/{index}/5/" + selectors["hostmap::kPlayBase"]]
            for field, handle in expected.items():
                node = controls[f"Play Native OSC {source} {field}"]
                self.assertEqual(node["bounds"]["additionalInvalidatingHandles"], gates, (source, field))
                bindings = {r["key"]: r["value"] for r in node["handle remapping"]["map"]}
                self.assertEqual(bindings["Data"], handle, (source, field))
                for state in (0, 1):
                    self.assertEqual(bindings[f"NativeActiveGate{state}"], f"IndexedEnabling/{state}/2/{power}")
                if field == "pan":
                    self.assertEqual(bindings["Caption"], native["kPlayOsc"])
                if field == "level":
                    self.assertEqual(bindings["Caption"], "WithName[LEVEL]/" + handle)
            dropdown = controls[f"Play Native OSC {source} source"]
            dial = controls[f"Play Native OSC {source} pan"]
            self.assertEqual(dropdown["componentData"]["type"], "NativeActive playOscSourceTitled")
            self.assertEqual(dial["componentData"]["type"], "NativeActive playOscPanDial")
            y = int(dropdown["bounds"]["bounds"].split()[1])
            attack_y = int(attack["bounds"]["bounds"].split()[1])
            _, dial_y, _, height = map(int, dial["bounds"]["bounds"].split())
            bottom = dial_y + height
            self.assertEqual(y + center_y(face), bottom - 168 - 8 - 20)
            # the three panels share one dial line: ATTACK stands on the row of LEVEL and PAN
            _, _, _, attack_height = map(int, attack["bounds"]["bounds"].split())
            self.assertEqual((attack_y, attack_height), (dial_y, height))

    def test_build_native_smooth_dual_state_pair(self):
        time_idx, switch_idx = 2050, 2051
        rect = (1064, 546, 196, 72)
        active, passive = build_native_smooth_dual_state_pair(time_idx, switch_idx, rect)

        self.assertEqual(active["bounds"]["bounds"], "1064 546 196 72")
        self.assertEqual(passive["bounds"]["bounds"], "1064 546 196 72")
        self.assertEqual(active["bounds"]["acceptsHWFocus"], "Yes")
        self.assertEqual(passive["bounds"]["acceptsHWFocus"], "No")

        self.assertIn(f"IndexedEnabling/1/2/Parameter {switch_idx}", active["bounds"]["additionalInvalidatingHandles"])
        self.assertIn(f"IndexedEnabling/0/2/Parameter {switch_idx}", passive["bounds"]["additionalInvalidatingHandles"])

        active_remap = {m["key"]: m["value"] for m in active["handle remapping"]["map"]}
        self.assertEqual(active_remap["Data"], f"Parameter {time_idx}")
        self.assertEqual(active_remap["Caption"], f"WithName[SMOOTH]/Parameter {time_idx}")
        self.assertEqual(active_remap["State"], f"Parameter {switch_idx}")
        self.assertEqual(active_remap["Active"], f"Parameter {switch_idx}")


    def test_level_exports_and_smooth_variant_api(self):
        import components.native.level.level as level_mod

        smooth_symbols = [
            "PLAY_SMOOTH_RECTS",
            "clone",
            "is_smooth_applicable",
            "lfo_smooth_param_key",
            "smooth_binding",
            "build_standalone_smooth",
            "instantiate_standalone_smooth_for_tab",
            "build_native_smooth_dial_with_indicator_definition",
            "build_native_smooth_dual_state_pair",
        ]
        for sym in smooth_symbols:
            self.assertTrue(hasattr(level_mod, sym), f"level_mod missing {sym}")
            self.assertIn(sym, level_mod.__all__)

        level_symbols = [
            "SIZE",
            "FRAMES",
            "COMPACT_48_RECTS",
            "DEFAULT_DIAL_RECTS",
            "_value_label",
            "default_level_template",
            "write_strip",
            "dial_entry",
            "sub_dial_definition",
            "level_definition",
            "compact_level_definition",
            "DEFAULT_RECTS",
            "compact_dial_definition",
        ]
        for sym in level_symbols:
            self.assertTrue(hasattr(level_mod, sym), f"level_mod missing {sym}")
            self.assertIn(sym, level_mod.__all__)



if __name__ == "__main__":
    unittest.main()
