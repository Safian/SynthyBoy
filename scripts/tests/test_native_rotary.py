#!/usr/bin/env python3
# SynthyBoy - unit tests for the layered native dial (components/native/rotary): schema shape, token colours, pictures, the composed look.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts"))
import validate_synthyboy_skin as validator  # noqa: E402
import components.native.rotary.rotary as rotary  # noqa: E402
from components.native.level.level import render_dial_frame  # noqa: E402
from components.style import size  # noqa: E402

from jsonschema import Draft7Validator  # noqa: E402


def _schema_errors(node, definition):
    schema = json.loads(validator.TUI_SCHEMA.read_text(encoding="utf-8"))
    schema = {"$ref": f"#/definitions/{definition}", "definitions": schema["definitions"]}
    return [" ".join(error.message.split())[:200] for error in Draft7Validator(schema).iter_errors(node)]


def _colours(node, found):
    if isinstance(node, dict):
        for key, value in node.items():
            if key == "colour" and isinstance(value, str):
                found.add(value)
            else:
                _colours(value, found)
    elif isinstance(node, list):
        for value in node:
            _colours(value, found)
    return found


class TestNativeRotary(unittest.TestCase):
    def test_definitions_and_parts_pass_the_skin_schema(self):
        for arc in (True, False):
            for key, definition in rotary.build_skin_definitions(None, arc=arc).items():
                self.assertEqual(_schema_errors(definition, "componentDefinition"), [], key)
        for polarity in rotary.POLARITIES:
            for disabled in (False, True):
                self.assertEqual(_schema_errors(rotary.dial_part("knob", (4, 6, 76, 76), polarity, disabled=disabled, handle="Data2"), "entry"), [])
                self.assertEqual(_schema_errors(rotary.knob_part("knob", (4, 6, 76, 76), polarity, disabled=disabled), "entry"), [])

    def test_knob_data_is_the_sdk_shape(self):
        data = rotary.knob_data("BiPolar")
        self.assertEqual(list(data), ["version", "knobType", "foregroundImage", "backgroundImage", "imageScale", "dragOrientation", "handleName"])   # SDK 6.2 key order
        self.assertEqual((data["version"], data["knobType"], data["dragOrientation"]), (4, "RotatingImage", "Vertical"))
        self.assertEqual(rotary.knob_data(disabled=True)["dragOrientation"], "None")
        self.assertEqual(list(rotary.arc_image_data()), ["version", "imageType", "colour", "image", "numFrames", "handleName"])   # SDK 6.6 key order
        with self.assertRaises(ValueError):
            rotary.knob_data("Both")

    def test_generated_colours_are_token_values(self):
        tokens = json.loads((ROOT / "components/colors.json").read_text(encoding="utf-8"))
        allowed = {"ff" + value[1:].lower() for value in tokens["colors"].values() if isinstance(value, str)} | set(tokens["native"].values())
        found = set()
        for definition in rotary.build_skin_definitions(None).values():
            _colours(definition, found)
        self.assertEqual(found - allowed, set())

    def test_pictures_are_one_reference_size_and_named_by_the_definitions(self):
        with tempfile.TemporaryDirectory() as folder:
            definitions = rotary.build_skin_definitions(folder)
            written = {path.name for path in Path(folder).glob("*.png")}
            named = {value for value in validator.walk(definitions) if isinstance(value, str) and value.endswith(".png")}
            self.assertEqual(written, named)
            for name in written:
                with Image.open(Path(folder) / name) as picture:
                    frames = rotary.ARC_FRAMES if "_arc_" in name else 1
                    self.assertEqual(picture.size, (rotary.REFERENCE, rotary.REFERENCE * frames), name)
            decoded = sum(rotary.REFERENCE * rotary.REFERENCE * 4 * (rotary.ARC_FRAMES if "_arc_" in name else 1) for name in written)
            self.assertLess(decoded, 6 * 1024 * 1024)   # the 22 film strips it replaces decode to 47 MB

    def test_layers_compose_to_the_film_strip_frame(self):
        """Face + arc + pointer are the one-piece frame of the level recipe on the page ground (the layers lose nothing; only the anti-aliased edges, composed
        after the reduction instead of before it, differ by a few levels)."""
        from components.style import rgb
        ground = Image.new("RGBA", (rotary.REFERENCE, rotary.REFERENCE), rgb("surface.canvas") + (255,))
        for polarity in rotary.POLARITIES:
            for value in (0.0, size("rotary.rest.value"), 1.0):
                whole = Image.alpha_composite(ground, render_dial_frame(rotary.REFERENCE, value, bipolar=polarity == "BiPolar"))
                layered = ground.copy()
                layered.alpha_composite(rotary.render_face(polarity))
                layered.alpha_composite(render_dial_frame(rotary.REFERENCE, value, bipolar=polarity == "BiPolar", parts=("arc",)))
                layered.alpha_composite(render_dial_frame(rotary.REFERENCE, value, parts=("pointer",)))
                worst = max(high for _, high in ImageChops.difference(whole, layered).getextrema())
                self.assertLess(worst, 40, (polarity, value))

    def test_rotated_pointer_lands_on_the_thumb_of_the_film_strip_frame(self):
        """The pointer picture turned by (value - rest) * sweep puts its thumb where the film strip frame of that value has it."""
        radius = rotary.REFERENCE / 2
        for value in (0.0, 0.25, 0.8, 1.0):
            composed = rotary.render_composed(value, arc=False)
            frame = render_dial_frame(rotary.REFERENCE, value, parts=("track", "pointer"))
            angle = math.radians(size("knob.start.degrees") + value * size("knob.sweep.degrees"))
            from components.native.level.level import dial_geometry
            arc_radius = dial_geometry(rotary.REFERENCE)[0]
            x, y = round(radius + arc_radius * math.cos(angle)), round(radius + arc_radius * math.sin(angle))
            self.assertGreater(composed.getpixel((x, y))[3], 250, value)
            self.assertLess(max(abs(a - b) for a, b in zip(composed.getpixel((x, y)), frame.getpixel((x, y)))), 8, value)


if __name__ == "__main__":
    unittest.main()
