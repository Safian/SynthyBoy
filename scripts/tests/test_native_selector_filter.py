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

    def test_chain_face_is_one_static_image_with_a_comfortable_label_margin(self):
        geometry = style.size("filter.chain")
        with tempfile.TemporaryDirectory() as tmp:
            definition = fs.filter_chain_definition(tmp)
            face = definition["componentsData"][0]["componentData"]["data"]
            self.assertEqual(face["imageType"], "Regular")
            self.assertNotIn("numFrames", face)
            with Image.open(Path(tmp) / face["image"]) as picture:
                self.assertEqual(picture.size, (geometry["width"], geometry["height"] - geometry["face_y"]))

    def test_route_catalog_pictures_at_token_size(self):
        rg = style.size("filter.route")
        self.assertEqual((rg["width"], rg["height"]), (150, 40))
        for _, active, val, file, _ in fs.FILTER_ROUTE_STATES:
            expected = fs.render_filter_route_sample(active=active, value=val)
            with Image.open(NATIVE / "selector/img" / file) as stored:
                self.assertEqual(stored.size, (150, 40), file)
                self.assertEqual(stored.convert("RGBA").tobytes(), expected.tobytes(), file)

    def test_passive_style_uses_the_model_aware_host_display(self):
        skin = ROOT / "skin"
        page = json.loads((skin / "TUI.json").read_text())["pageData"]
        definitions = json.loads((skin / "defs_filter.json").read_text())
        filter_header = next(row["value"] for row in definitions["componentDefinitions"]["localComponentDefinitions"]
                             if row["key"] == "filterHeader")
        off_style = [row for row in filter_header["componentsData"]
                     if row["componentData"]["type"] == "filterNativeStyleOff"]
        self.assertEqual(len(off_style), 1)
        active_style = [row for row in filter_header["componentsData"]
                        if row["componentData"]["type"] == "filterNativeStyle"]
        self.assertEqual(len(active_style), 1)
        self.assertEqual(sum(row["componentData"]["type"] == "filterNativeChain"
                             for row in filter_header["componentsData"]), 1)
        active = {item["key"]: item["value"] for item in active_style[0]["handle remapping"]["map"]}
        passive = {item["key"]: item["value"] for item in off_style[0]["handle remapping"]["map"]}
        self.assertEqual(passive, {key: active[key] for key in ("Data", "TypeName")})
        self.assertIn("ListOpen", active)
        overrides = {row["key"] for row in page["replacementStrings"]}
        for row in off_style:
            handle = next(mapping["value"] for mapping in row["handle remapping"]["map"]
                          if mapping["key"] == "Data")
            self.assertNotIn(handle, overrides, row["componentData"]["name"])

    def test_filter_action_buttons_share_the_host_range(self):
        def buttons_in(node):
            if isinstance(node, dict):
                if node.get("type") == "Button":
                    yield node["name"], node["data"]
                for value in node.values():
                    yield from buttons_in(value)
            elif isinstance(node, list):
                for value in node:
                    yield from buttons_in(value)

        expected = {"Filter Native dual": 5, "Filter Native Edit PZ Curve": 6,
                    "INIT": 8, "UNDO": 9, "DEL POINT": 10, "TARGETS": 11}
        seen = {}
        for file in ("defs_filter.json", "defs_mod.json"):
            for name, data in buttons_in(json.loads((ROOT / "skin" / file).read_text())):
                if name in expected:
                    self.assertEqual(data["numButtonsInGroup"], 12, name)
                    seen[name] = data["buttonId"]
        self.assertEqual(seen, expected)


if __name__ == "__main__":
    unittest.main()
