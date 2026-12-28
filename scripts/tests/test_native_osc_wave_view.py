# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Osc wave view radio group: the skin slot equals the C++ slot of the plugin (`abcpage::waveViewSlot`), every Osc A..D tab carries the radio group and its hit twin on the two appended handles
(`kOscWaveView` read and write, `kOscWaveViewShown` the exact 0/1 gate), the group is a two-button radio group (ids 0 and 1) and the touch slot is at least 56 px."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))

from components.native.host_params import host_params
from components.native.tabs import tabs
from components.style import size
from components.native.focus_stops import focus_stops

MODEL = (ROOT / "shell-mpc/overlay/osc_model.h").read_text(encoding="utf-8")


def constant(name):
    return int(re.search(rf"\b{name}\s*=\s*(\d+)", MODEL).group(1))


def tab_components(name):
    skin = json.loads((ROOT / "skin/TUI.json").read_text(encoding="utf-8"))
    tab = next(item for item in _tabs(skin) if item.get("tabName") == name)
    return tab["componentDefinition"]["componentsData"]


def _tabs(node):
    if isinstance(node, dict):
        if "tabName" in node:
            yield node
        for value in node.values():
            yield from _tabs(value)
    elif isinstance(node, list):
        for value in node:
            yield from _tabs(value)


def buttons(definition):
    """(faces, hit twins) of a definition: a pictured Button under the cursor ring has a transparent Button over it (components/native/focus_stops)."""
    found = [p for p in definition["componentsData"] if p["componentData"]["type"] == "Button"]
    hits = [p for p in found if p["componentData"]["name"].startswith(focus_stops.HIT)]
    return [p for p in found if p not in hits], hits


class OscWaveViewTests(unittest.TestCase):
    def test_slot_equals_the_cpp_slot(self):
        face_w, slot_h, views, inset = (constant(n) for n in ("kWaveViewFaceW", "kWaveViewSlotH", "kWaveViews", "kWaveViewInset"))
        x, y, w, h = tabs.WAVE_VIEW_DISPLAY
        width = views * face_w
        self.assertEqual(tabs.wave_view_slot(), (x + w - inset - width, y + h - inset - slot_h, width, slot_h))
        self.assertEqual(constant("kWaveViewFaceH"), size("button.skin_radio_rows")["oscWaveViewButtons"]["size"][1])
        self.assertGreater(inset, 0)
        self.assertGreaterEqual(slot_h, 56)
        self.assertEqual(re.search(r"kDisplay\s*\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}", MODEL).groups(), tuple(str(v) for v in tabs.WAVE_VIEW_DISPLAY))

    def test_every_wavetable_osc_tab_has_the_group_on_the_two_handles(self):
        value, shown = (host_params.parameter_numbers(n)[n] for n in ("kOscWaveView", "kOscWaveViewShown"))
        x, y, w, h = tabs.wave_view_slot()
        for name in ("Osc A", "Osc B", "Osc C", "Osc D"):
            parts = {c["componentData"]["type"]: c for c in tab_components(name) if c["componentData"]["type"].startswith("oscWaveView")}
            self.assertEqual(set(parts), {"oscWaveViewButtons", "oscWaveViewHit"}, name)
            for component in parts.values():
                self.assertEqual(component["handle remapping"]["map"], [{"key": "Data", "value": f"Parameter {value}"}], name)
                self.assertIn(f"IndexedEnabling/1/2/Parameter {shown}", component["bounds"]["additionalInvalidatingHandles"], name)
                self.assertEqual(component["bounds"]["showWhenDataModelInvalid"], "Hide", name)
            self.assertEqual(parts["oscWaveViewHit"]["bounds"]["bounds"], f"{x} {y} {w} {h}", name)
            face = size("button.skin_radio_rows")["oscWaveViewButtons"]["size"][1]
            self.assertEqual(parts["oscWaveViewButtons"]["bounds"]["bounds"], f"{x} {y + h - face} {w} {face}", name)
        self.assertLess(max(value, shown), 4096)

    def test_noise_tab_has_none(self):
        types = {c["componentData"]["type"] for c in tab_components("Noise")}
        self.assertFalse({"oscWaveViewButtons", "oscWaveViewHit"} & types)

    def test_group_is_a_two_button_radio(self):
        skin = json.loads((ROOT / "skin/defs_osc.json").read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]
        for key in ("oscWaveViewButtons", "oscWaveViewHit"):
            faces, hits = buttons(next(item["value"] for item in skin if item["key"] == key))
            def radio(parts):
                return [(p["componentData"]["data"]["buttonId"], p["componentData"]["data"]["numButtonsInGroup"], p["bounds"]["bounds"]) for p in parts]
            self.assertEqual([row[:2] for row in radio(faces)], [(0, 2), (1, 2)], key)
            if hits:
                self.assertEqual(radio(hits), radio(faces), key)   # the twin takes the touch of exactly its face

    def test_joined_wave_view_uses_an_icon_per_state(self):
        row = size("button.skin_radio_rows")["oscWaveViewButtons"]
        self.assertTrue(row["joined"])
        self.assertEqual(row["icons"], ["wave_single", "wave_stack"])
        width, height = row["size"]
        skin_dir = ROOT / "skin"
        skin = json.loads((skin_dir / "defs_osc.json").read_text(encoding="utf-8"))
        definitions = skin["componentDefinitions"]["localComponentDefinitions"]
        faces, _ = buttons(next(item["value"] for item in definitions if item["key"] == "oscWaveViewButtons"))
        self.assertEqual([face["bounds"]["bounds"] for face in faces], [f"0 0 {width} {height}", f"{width} 0 {width} {height}"])
        for face, icon in zip(faces, row["icons"]):
            props = face["componentData"]["data"]
            on = props["onImage"]
            off = props["offImage"]
            self.assertEqual(on, f"btn_radio_joined_{icon}_{width}x{height}_on.png")
            self.assertEqual(off, f"btn_radio_joined_{icon}_{width}x{height}_off.png")
            self.assertNotEqual((skin_dir / on).read_bytes(), (skin_dir / off).read_bytes())


if __name__ == "__main__":
    unittest.main()
