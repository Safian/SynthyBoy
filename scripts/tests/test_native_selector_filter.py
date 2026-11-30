# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Selector filter chain chip (four lamp states at 56 x 48) and the 150 x 40 route cell: pictures, catalogue data, definition structure."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))

from components import style
from components.native.selector import selector as fs

NATIVE = ROOT / "components/native"
HTML = ROOT / "docs/ui-components/kepes-katalogus.html"


class SelectorFilterTests(unittest.TestCase):
    def test_four_states_at_the_token_size_from_the_recipe(self):
        geometry = style.size("filter.chain")
        self.assertEqual((geometry["width"], geometry["height"]), (56, 48))
        self.assertEqual(len(fs.FILTER_CHAIN_STATES), 4)
        seen = set()
        for _, f1, f2, file, _ in fs.FILTER_CHAIN_STATES:
            expected = fs.render_filter_chain_state(f1, f2)
            with Image.open(NATIVE / "selector/img" / file) as stored:
                self.assertEqual(stored.size, (56, 48), file)
                self.assertEqual(stored.convert("RGBA").tobytes(), expected.tobytes(), file)
            seen.add(expected.tobytes())
        self.assertEqual(len(seen), 4)   # the lamp bar tells the four on/off combinations apart

    def test_lamp_colours_cyan_on_dim_off(self):
        geometry = style.size("filter.chain")
        lamp_w = (geometry["width"] - geometry["lamp_gap"]) // 2
        y = geometry["lamp_y"] + geometry["lamp_height"] // 2
        on, off = style.rgb("accent.cyan"), style.rgb("theme.neon.track")
        image = fs.render_filter_chain_state(True, False).convert("RGB")
        self.assertEqual(image.getpixel((lamp_w // 2, y)), on)
        self.assertEqual(image.getpixel((lamp_w + geometry["lamp_gap"] + lamp_w // 2, y)), off)

    def test_catalogue_entry_lists_the_pictures_and_the_old_component_is_gone(self):
        selector = json.loads((NATIVE / "selector/catalog.json").read_text(encoding="utf-8"))
        listed = [image["file"] for section in selector["sections"] for image in section["images"]]
        self.assertEqual(listed, [file for *_, file, _ in fs.FILTER_CHAIN_STATES + fs.FILTER_ROUTE_STATES])
        self.assertFalse((NATIVE / "filter_selector").exists())
        html = HTML.read_text(encoding="utf-8")
        for file in listed:
            self.assertIn(f"components/native/selector/img/{file}", html)
        self.assertNotIn("components/native/filter_selector", html)

    def test_chain_face_is_one_static_image_with_a_comfortable_label_margin(self):
        geometry = style.size("filter.chain")
        with tempfile.TemporaryDirectory() as tmp:
            definition = fs.filter_chain_definition(tmp, "catalog choice menu")
            face = definition["componentsData"][0]["componentData"]["data"]
            self.assertEqual(face["imageType"], "Regular")
            self.assertNotIn("numFrames", face)
            with Image.open(Path(tmp) / face["image"]) as picture:
                self.assertEqual(picture.size, (geometry["width"], geometry["height"] - geometry["face_y"]))

    def test_route_variant_at_token_size_and_definition_structure(self):
        rg = style.size("filter.route")
        self.assertEqual((rg["width"], rg["height"]), (150, 40))
        for _, active, val, file, _ in fs.FILTER_ROUTE_STATES:
            expected = fs.render_filter_route_sample(active=active, value=val)
            with Image.open(NATIVE / "selector/img" / file) as stored:
                self.assertEqual(stored.size, (150, 40), file)
                self.assertEqual(stored.convert("RGBA").tobytes(), expected.tobytes(), file)
        with tempfile.TemporaryDirectory() as tmp:
            active_def = fs.filter_route_definition(tmp, active=True)
            inactive_def = fs.filter_route_definition(tmp, active=False)
            self.assertFalse(active_def["ignoreMousePresses"])
            self.assertTrue(inactive_def["ignoreMousePresses"])
            children = {c["componentData"]["name"]: c for c in active_def["componentsData"]}
            self.assertEqual(children["Title"]["componentData"]["data"]["handleName"], "Data")
            self.assertEqual(children["Title"]["bounds"]["bounds"], "4 0 142 40")
            self.assertEqual(children["Title"]["componentData"]["data"]["textStyle"]["colour"], style.argb("text.value"))
            self.assertEqual(children["list open"]["componentData"]["data"]["handleName"], "ListOpen")
            self.assertEqual(children["list open"]["bounds"]["acceptsHWFocus"], "Yes")
            self.assertEqual(children["Selector face"]["componentData"]["data"]["image"], "filter_selector_route_150x40.png")
            for face_name in ("filter_selector_route_150x40.png", "filter_selector_route_150x40_off.png"):
                with Image.open(Path(tmp) / face_name) as gen, Image.open(ROOT / "skin" / face_name) as skin_img:
                    self.assertEqual(gen.convert("RGBA").tobytes(), skin_img.convert("RGBA").tobytes(), face_name)


if __name__ == "__main__":
    unittest.main()
