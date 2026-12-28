#!/usr/bin/env python3
# SynthyBoy - Unit tests for the extracted native Mixer components:
# SoloMutePair, CalibratedFader and the Meter block.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import importlib.util
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts"))

from components.native.solo_mute.solo_mute import (
    render_filmstrip_sheet,
    render_button_face,
    STATE_NEUTRAL,
    STATE_SOLO,
    STATE_MUTE,
    STATE_IMPLICIT_SOLO_MUTE,
    STATE_DISABLED,
    STATE_PRESSED,
)
from components.native.fader.fader import (
    build_fader_definition,
    format_fader_value,
    render_fader_cap,
    thin_scale_labels,
    unity_normalized,
    SCALE_PERCENT,
    SCALE_LEVEL_DB,
    SCALE_SKEW_DB,
)


class TestNativeMixerComponents(unittest.TestCase):
    def test_solo_mute_filmstrip_order(self):
        # The C++ mixer_visual ABI owns routing decisions; every visual frame
        # must render the matching appearance. The C++ mixer_binding_host
        # checks when those indices are published.
        for label, active in (("S", STATE_SOLO), ("M", STATE_MUTE), ("FX", "fx_on")):
            strip = render_filmstrip_sheet(label, active)
            width = strip.width
            frame_height = strip.height // 5
            self.assertEqual(strip.height, 5 * frame_height)
            states = (STATE_NEUTRAL, active, STATE_IMPLICIT_SOLO_MUTE, STATE_DISABLED, STATE_PRESSED)
            for i, state in enumerate(states):
                frame = strip.crop((0, i * frame_height, width, (i + 1) * frame_height))
                from PIL import Image
                expected = Image.new("RGBA", frame.size)
                expected.alpha_composite(render_button_face(label, state, width, frame_height))
                self.assertEqual(frame.tobytes(), expected.tobytes())

    def test_filter_bypass_keeps_all_native_mixer_controls_visible(self):
        nodes = self._mixer_nodes()
        for label in ("F1", "F2"):
            prefix = f"Mixer Native {label} Strip"
            children = {node["componentData"]["name"][len(prefix):].strip(): node for node in nodes
                        if node["componentData"]["name"].startswith(prefix)}
            for key in ("Solo Button", "Mute Button", "destination", "level", "Meter L", "Meter R",
                        "Clip L", "Clip R", "pan", "send1", "send2"):
                gates = children[key]["bounds"].get("additionalInvalidatingHandles", [])
                state = [gate for gate in gates if gate.startswith("IndexedEnabling/")]
                if not state:
                    continue
                # a control without effect is dimmed in place (components/native/ignored): a twin takes its place, the two gates exclude each other
                gate, = state
                twin = children[key + " without effect"]
                self.assertEqual(twin["bounds"]["bounds"], children[key]["bounds"]["bounds"], (label, key))
                self.assertEqual(sorted([gate, *(g for g in twin["bounds"]["additionalInvalidatingHandles"] if g.startswith("IndexedEnabling/"))]),
                                 [f"IndexedEnabling/{value}/2/{gate.split('/')[-1]}" for value in (0, 1)], (label, key))
            self.assertTrue(all(not key.endswith(" off") for key in children))

    def test_native_strip_geometry_matches_overlay(self):
        # The host skin is tab-relative; the overlay applies the tab origin.
        source = (ROOT / "shell-mpc/overlay/mixer_ui.h").read_text()
        geometry = {name: int(value) for name, value in re.findall(r"(kStrip(?:X|Y|W|H|Span)) = (\d+)", source)}
        self.assertEqual(len(geometry), 5)
        strips = [node for node in self._mixer_nodes()
                  if re.fullmatch(r"Mixer Native .+ Strip", node["componentData"]["name"])]
        self.assertEqual(len(strips), 10)
        for i, node in enumerate(strips):
            last = len(strips) - 1   # the strips stand evenly: kStripSpan from the first to the last
            expected = (geometry["kStripX"] + (i * geometry["kStripSpan"] + last // 2) // last, geometry["kStripY"],
                        geometry["kStripW"], geometry["kStripH"])
            self.assertEqual(tuple(map(int, node["bounds"]["bounds"].split())), expected)

    @staticmethod
    def _mixer_nodes():
        def find(value):
            if isinstance(value, dict):
                if value.get("tabName") == "Mix":
                    return value["componentDefinition"]["componentsData"]
                values = value.values()
            elif isinstance(value, list):
                values = value
            else:
                return None
            for child in values:
                found = find(child)
                if found is not None:
                    return found
            return None
        result = find(json.loads((ROOT / "skin/TUI.json").read_text()))
        if result is None:
            raise AssertionError("Missing native Mix tab")
        return result

    def test_mixer_tab_is_generated_from_shared_components(self):
        from components.native.tabs.tabs import build_mixer_tab, MIXER_TABS

        # the generator's tab is the committed one without the passes over the whole skin (focus stops, dimmed twins, Q-Link banks)
        spec = importlib.util.spec_from_file_location("sync_skin", ROOT / "scripts/sync-skin-from-components.py")
        sync = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(sync)
        tui = json.loads(sync.text_of(sync.load_skin(ROOT / "skin/TUI.json")))
        committed = next(tab for tab in tui["pageData"]["tabs"] if tab["tabName"] == "Mix")
        self.assertEqual(build_mixer_tab(MIXER_TABS[0]), committed)

    def test_every_mixer_leaf_uses_the_real_host_parameter(self):
        from components.native.host_params import host_params as host

        nodes = {n["componentData"]["name"]: n for n in self._mixer_nodes()}
        strips = ("A", "B", "C", "D", "NOISE", "F1", "F2", "BUS 1", "BUS 2", "MAIN")
        prefixes = ("osc1", "osc2", "osc3", "osc4", "noise", "filter1", "filter2", "bus1", "bus2", "master")
        fields = {"destination": "destination", "pan": "pan", "send1": "bus1_send", "send2": "bus2_send"}
        engine_keys = set()
        for i, prefix in enumerate(prefixes):
            engine_keys.add(prefix + (".volume" if i == 9 else ".level"))
            engine_keys.update(prefix + "." + field for field in (fields.values() if i < 7 else ("destination",) if i < 9 else ()))
            if i < 5:
                engine_keys.add(prefix + ".on")
        engine_keys.add("main.fx_bypass")
        engine = host.engine_parameters(*sorted(engine_keys))
        native_names = []
        for i in range(10):
            native_names.extend([f"kMixerControl + mixer::kMute + {i}", f"kMixerMuteVisual + {i}", f"kMixerSoloVisual + {i}"])
            if i < 9:
                native_names.append(f"kMixerControl + mixer::kSolo + {i}")
            native_names.extend(f"kMixerStereoBase + {f * 10 + i}" for f in range(6))
        native = host.parameters(*native_names)
        slots = host.slot_parameters()
        defs = json.loads((ROOT / "skin/defs_mixer.json").read_text())["componentDefinitions"]["localComponentDefinitions"]
        frame_defs = {d["key"]: d["value"] for d in defs if d["key"].startswith("mixerStrip") and d["key"].endswith("Frame")}

        for i, (strip, prefix) in enumerate(zip(strips, prefixes)):
            base = f"Mixer Native {strip} Strip"
            def remap(suffix):
                return {m["key"]: m["value"] for m in nodes[base + suffix]["handle remapping"]["map"]}
            level = engine[prefix + (".volume" if i == 9 else ".level")]
            self.assertEqual(remap(" level")["Data"], level)
            self.assertEqual(remap(""), {"Data": level})
            self.assertEqual(nodes[base]["bounds"]["acceptsHWFocus"], "No")
            self.assertTrue(frame_defs[nodes[base]["componentData"]["type"]]["disableCoarseDataWheel"])
            ctl = " Master Mute" if i == 9 else " Mute"
            # an action button writes on the gesture (components/AGENTS.md: focus stops)
            self.assertEqual(remap(ctl + " Button")["Data"], "FromGesture/" + native[f"kMixerControl + mixer::kMute + {i}"])
            self.assertEqual(remap(ctl + " Visual")["Data"], native[f"kMixerMuteVisual + {i}"])
            self.assertEqual(remap(" FX Enable Visual" if i == 9 else " Solo Visual")["Data"], native[f"kMixerSoloVisual + {i}"])
            if i < 9:
                self.assertEqual(remap(" Solo Button")["Data"], "FromGesture/" + native[f"kMixerControl + mixer::kSolo + {i}"])
            else:
                self.assertEqual(remap(" FX Enable Button")["Data"], "FromGesture/" + engine["main.fx_bypass"])
            for k, field in fields.items():
                if i < 7 or (i < 9 and k == "destination"):
                    value = engine[prefix + "." + field]
                    self.assertEqual(remap(" " + k)["Data"], value)
                    if k == "destination":
                        slot = host.slot_of_parameter(int(value.split()[-1]))
                        self.assertGreaterEqual(slot, 0)
                        self.assertEqual(remap(" destination")["ListOpen"], f"ResetOnGestureEnd/Parameter {slots[slot]}")
                    if i < 5:
                        self.assertEqual(remap(" " + k + " off")["Data"], value)
                else:
                    self.assertNotIn(base + " " + k, nodes)
            if i < 5:
                self.assertEqual(remap(" level off")["Data"], level)
            if i in (5, 6):
                self.assertTrue(remap(" pan")["Caption"].startswith("WithName[F-PAN]/"))
            for channel, peak, hold, clip in (("L", 0, 2, 4), ("R", 1, 3, 5)):
                self.assertEqual(remap(" Meter " + channel), {"Peak" + channel: native[f"kMixerStereoBase + {peak * 10 + i}"], "Hold" + channel: native[f"kMixerStereoBase + {hold * 10 + i}"]})
                self.assertEqual(remap(" Clip " + channel), {"Clip" + channel: native[f"kMixerStereoBase + {clip * 10 + i}"]})

    def test_calibrated_fader_contracts(self):
        fader_def = build_fader_definition("testFader", height=198, scale_mode=SCALE_PERCENT)
        self.assertIn("componentsData", fader_def)
        comps = fader_def["componentsData"]
        self.assertEqual(len(comps), 2)
        self.assertEqual(comps[0]["componentData"]["type"], "Slider")
        self.assertEqual(comps[1]["componentData"]["type"], "Label")
        self.assertEqual(comps[0]["componentData"]["data"]["sliderType"], "TrackAndThumb")

        # Unity references
        self.assertEqual(unity_normalized(SCALE_PERCENT), 1.0)
        self.assertAlmostEqual(unity_normalized(SCALE_LEVEL_DB), 0.5, places=3)
        self.assertAlmostEqual(unity_normalized(SCALE_SKEW_DB), 0.7885, places=2)

        # Formatting values
        self.assertEqual(format_fader_value(100.0, SCALE_PERCENT), "100.0%")
        self.assertEqual(format_fader_value(0.0, SCALE_LEVEL_DB), "+0.0 dB")
        self.assertEqual(format_fader_value(-60.0, SCALE_LEVEL_DB), "-60.0 dB")
        self.assertEqual(format_fader_value(0.0, SCALE_SKEW_DB), "+0.0 dB")

    def test_mixer_graphic_geometry_and_passive_controls(self):
        import json
        from components import style
        from components.native.fader.fader import level_faders, render_strip_ground
        from components.native.level.level import build_skin_definitions_mixer
        from components.native.selector.selector import list_cells
        from components.native.meter.meter import stereo_meter_images

        dims = style.size("mixer_strip.ground")["size"]
        fader_w = style.size("mixer_strip.fader.width")
        meter_w = style.size("mixer_strip.meter.width")
        channel_w = style.size("meter.stereo.channel_width")
        self.assertEqual(meter_w, 2 * channel_w + style.size("meter.stereo.channel_gap"))
        self.assertEqual(style.size("mixer_strip.ground")["meter_x"] + meter_w, dims[0])
        self.assertGreater(channel_w, 8)
        faders = level_faders(None, "defs_mixer.json")
        passive = faders["mixerSliderLEVEL254Inactive"]
        self.assertTrue(passive["ignoreMousePresses"] and passive["disableCoarseDataWheel"])
        self.assertEqual([p["componentData"]["type"] for p in passive["componentsData"]], ["Label"])
        selector = list_cells(None, "defs_mixer.json")["mixerDestination56Inactive"]
        self.assertEqual(selector["actions"], [])
        self.assertTrue(selector["ignoreMousePresses"] and selector["disableCoarseDataWheel"])
        self.assertFalse(any(p["componentData"]["type"] == "Button" for p in selector["componentsData"]))
        values = build_skin_definitions_mixer(None)
        knob = next(p for p in values["mixerValue"]["componentsData"] if p["componentData"]["name"] == "value")
        self.assertEqual(knob["componentData"]["type"], "Knob")
        self.assertEqual(knob["componentData"]["data"]["dragOrientation"], "Vertical")
        self.assertEqual(knob["bounds"]["bounds"], "0 0 115 56")
        passive = values["mixerValueInactive"]
        self.assertTrue(passive["ignoreMousePresses"] and passive["disableCoarseDataWheel"])
        self.assertEqual([p["componentData"]["type"] for p in passive["componentsData"]], ["Label", "Label"])
        self.assertEqual(stereo_meter_images(248)[0].size, (channel_w, 248))
        # The four groups differ visually only at their own ground art.
        headers = [render_strip_ground(k).getpixel((4, 4)) for k in ("source", "filter", "bus", "master")]
        self.assertEqual(len(set(headers)), 4)
        tui = json.loads((ROOT / "skin/TUI.json").read_text())
        parts = next(tab for tab in tui["pageData"]["tabs"] if tab["tabName"] == "Mix")["componentDefinition"]["componentsData"]
        for p in parts:
            name = p["componentData"]["name"]
            if not name.startswith("Mixer Native "):
                continue
            x, y, w, h = map(int, p["bounds"]["bounds"].split())
            if name.endswith((" pan", " send1", " send2", " pan off", " send1 off", " send2 off")):
                self.assertEqual((w, h), (115, 56), name)
                self.assertEqual(p["componentData"]["type"], "mixerValueInactive" if name.endswith(" off") else "mixerValue")
            if name.endswith((" Meter L", " Meter R", " Clip L", " Clip R")):
                self.assertEqual(w, channel_w)
            if name.endswith((" level", " level off")):
                self.assertEqual(w, fader_w)
            if name.endswith((" level off", " destination off")):
                self.assertEqual(p["bounds"]["acceptsHWFocus"], "No")
                self.assertTrue(any(g.startswith("IndexedEnabling/0/2/") for g in p["bounds"]["additionalInvalidatingHandles"]))
                self.assertFalse(any(m["key"] == "ListOpen" for m in p["handle remapping"]["map"]))

    def test_scale_labels_keep_a_minimum_gap(self):
        # the F1 / F2 scale: 13.8 px between +12, +6, 0 and -6: only +12, 0, -12 ... are labelled
        positions = [round(166 - norm * 166) for norm in ((db + 60) / 72 for db in (12, 6, 0, -6, -12, -24, -36, -60))]
        labelled = thin_scale_labels(positions, [db == 0 for db in (12, 6, 0, -6, -12, -24, -36, -60)], 18)
        self.assertEqual(sorted(labelled), [0, 2, 4, 5, 6, 7])
        placed = sorted(positions[i] for i in labelled)
        self.assertTrue(all(b - a >= 18 for a, b in zip(placed, placed[1:])))

    def test_fader_cap_is_the_shared_hslider_thumb(self):
        from components import style
        from components.native.hslider.hslider import thumb_face
        cap = render_fader_cap()
        self.assertEqual(cap.size, (style.size("mixer_strip.fader.cap_width"), style.size("mixer_strip.fader.cap_height")))
        expected = thumb_face(cap.width, cap.height, "horizontal", radius=style.size("mixer_strip.fader.cap_radius"),
                              edge=style.size("mixer_strip.fader.cap_outline"), line=style.size("mixer_strip.fader.cap_line"),
                              line_inset=style.size("mixer_strip.fader.cap_line_inset"))
        self.assertEqual(cap.tobytes(), expected.tobytes())

    def test_meter_dbfs_calibration_matches_engine(self):
        # Check actual SDK meter artwork, not a second scale calculation that has no production caller.
        from components import style
        from components.native.meter.meter import stereo_meter_images
        height = 601
        idle, peak = stereo_meter_images(height)
        segment = style.size("meter.stereo.segment_height")
        gap = style.size("meter.stereo.segment_gap")
        colours = {style.rgb(key) for key in ("meter.peak", "meter.warning", "accent.red")}
        observed = set()
        for bottom in range(height - 1, segment - 2, -(segment + gap)):
            middle = bottom - (segment - 1) / 2
            db = -60.0 + 60.0 * (height - 1 - middle) / (height - 1)
            expected = style.rgb("accent.red" if db >= -1 else "meter.warning" if db >= -6 else "meter.peak")
            pixel = peak.getpixel((0, bottom))[:3]
            self.assertEqual(pixel, expected)
            self.assertEqual(idle.getpixel((0, bottom))[:3], style.rgb("meter.idle"))
            observed.add(pixel)
        self.assertEqual(observed, colours)


if __name__ == "__main__":
    unittest.main()
