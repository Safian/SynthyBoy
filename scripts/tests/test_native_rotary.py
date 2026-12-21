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
from components.native.level.level import dial_geometry, render_dial_frame  # noqa: E402
from components.style import dim_artwork, rgb  # noqa: E402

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
        definitions = rotary.build_skin_definitions(None)
        self.assertEqual(sorted(definitions), ["rotaryDial_bi", "rotaryDial_bi_disabled", "rotaryDial_uni", "rotaryDial_uni_disabled"])
        for key, definition in definitions.items():
            self.assertEqual(_schema_errors(definition, "componentDefinition"), [], key)
        for polarity in rotary.POLARITIES:
            for disabled in (False, True):
                part = rotary.dial_part("knob", (4, 6, 76, 76), polarity, disabled=disabled, handle="Data2")
                self.assertEqual(_schema_errors(part, "entry"), [])
                self.assertIn(part["componentData"]["type"], definitions)

    def test_layers_are_the_sdk_shapes_in_paint_order(self):
        ring, knob = rotary.dial_definition("BiPolar")["componentsData"]
        self.assertEqual((ring["componentData"]["type"], knob["componentData"]["type"]), ("Image", "Knob"))   # the ring is under the knob: the knob takes the touch
        data = knob["componentData"]["data"]
        self.assertEqual(list(data), ["version", "knobType", "foregroundImage", "backgroundImage", "imageScale", "dragOrientation", "handleName"])   # SDK 6.2 key order
        self.assertEqual((data["version"], data["knobType"], data["imageScale"], data["dragOrientation"]), (4, "RotatingImage", 1.0, "Vertical"))
        self.assertEqual(list(ring["componentData"]["data"]), ["version", "imageType", "colour", "image", "numFrames", "handleName"])   # SDK 6.6 key order
        self.assertEqual(ring["bounds"]["acceptsHWFocus"], "No")
        for polarity in rotary.POLARITIES:
            disabled = rotary.dial_definition(polarity, disabled=True)
            self.assertTrue(disabled["ignoreMousePresses"] and disabled["disableCoarseDataWheel"])
            face, = disabled["componentsData"]
            self.assertEqual(face["bounds"]["acceptsHWFocus"], "No")
            self.assertEqual(face["componentData"]["type"], "Image")
            data = face["componentData"]["data"]
            self.assertEqual((data["imageType"], data["handleName"], data["numFrames"]), ("FilmStrip", "Data", 49))
            self.assertEqual(data["image"], rotary.ring_name(polarity, disabled=True))
        with self.assertRaises(ValueError):
            rotary.dial_definition("Both")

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
            decoded = 0
            for name in written:
                with Image.open(Path(folder) / name) as picture:
                    frames = rotary.frame_count("_disabled_" in name) if "_ring_" in name else 1
                    self.assertEqual(picture.size, (rotary.REFERENCE, rotary.REFERENCE * frames), name)
                    decoded += picture.width * picture.height * 4
            for polarity in rotary.POLARITIES:
                with Image.open(Path(folder) / rotary.ring_name(polarity, disabled=True)) as strip:
                    size = rotary.REFERENCE
                    for value in (0.0, 0.25, 0.5, 0.75, 1.0):
                        y = round(value * (rotary.DISABLED_FRAMES - 1)) * size
                        face = strip.crop((0, y, size, y + size))
                        expected = dim_artwork(render_dial_frame(size, value, bipolar=polarity == "BiPolar"))
                        self.assertEqual(face.tobytes(), expected.tobytes(), (polarity, value))
            self.assertLess(decoded, 6 * 1024 * 1024)   # the 22 film strips it replaces decode to 47 MB
            with Image.open(Path(folder) / rotary.CLEAR_NAME) as clear:
                self.assertEqual(clear.convert("RGBA").getextrema()[3], (0, 0))

    def test_ring_frame_never_runs_ahead_of_the_value_it_is_shown_for(self):
        """The host shows the nearest frame; the frame's arc ends at or behind the value, at most one step behind (the thumb covers it)."""
        step = 1 / (rotary.RING_FRAMES - 1)
        for i in range(0, 1001):
            value = i / 1000
            shown = rotary.ring_frame_value(rotary.ring_frame_index(value))
            self.assertLessEqual(shown, value + 1e-9, value)
            self.assertLessEqual(value - shown, step + 1e-9, value)

    def test_composed_dial_is_the_one_piece_frame_at_the_host_sweep(self):
        """Ring frame + rotated pointer equal the one-piece dial of the level recipe drawn over the host's sweep, where a frame exists for the value exactly
        (the layers lose nothing; composing after the reduction and rotating the picture change anti-aliased edges only)."""
        ground = Image.new("RGBA", (rotary.REFERENCE, rotary.REFERENCE), rgb("surface.canvas") + (255,))
        for polarity in rotary.POLARITIES:
            for index in (0, 8, 20, rotary.RING_FRAMES - 1):
                value = rotary.ring_frame_value(index, lag=0)
                whole = Image.alpha_composite(ground, render_dial_frame(rotary.REFERENCE, value, bipolar=polarity == "BiPolar"))
                layered = ground.copy()
                layered.alpha_composite(rotary.render_ring_frame(index, polarity, lag=0))
                layered.alpha_composite(rotary.render_pointer().rotate(-(value - rotary.REST) * rotary.SWEEP, resample=Image.Resampling.BICUBIC))
                difference = ImageChops.difference(whole, layered).convert("L")
                loud = sum(1 for level in difference.getdata() if level > 48)
                self.assertLess(loud, 40, (polarity, index))   # a few edge pixels of the thumb and the pointer line

    def test_rotated_thumb_sits_on_the_ring(self):
        """The pointer picture turned by (value - rest) * sweep puts its thumb on the track at the angle of the value."""
        centre = rotary.REFERENCE / 2
        radius = dial_geometry(rotary.REFERENCE)[0]
        for value in (0.0, 0.25, 0.8, 1.0):
            composed = rotary.render_composed(value)
            angle = math.radians(270 - rotary.SWEEP / 2 + value * rotary.SWEEP)
            x, y = round(centre + radius * math.cos(angle)), round(centre + radius * math.sin(angle))
            pixel = composed.getpixel((x, y))
            self.assertGreater(pixel[3], 250, value)
            self.assertLess(max(abs(a - b) for a, b in zip(pixel[:3], rgb("text.white"))), 30, value)


if __name__ == "__main__":
    unittest.main()
