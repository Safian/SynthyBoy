# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The 150 x 40 route cell of the Selector: pictures, catalogue data, definition structure."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))

from components import style
from components.native.host_params import host_params
from components.native.selector import selector as fs

NATIVE = ROOT / "components/native"


class SelectorFilterTests(unittest.TestCase):
    def test_catalogue_entry_lists_the_pictures_and_the_old_component_is_gone(self):
        selector = json.loads((NATIVE / "selector/catalog.json").read_text(encoding="utf-8"))
        listed = [image["file"] for section in selector["sections"] for image in section["images"]]
        self.assertEqual(listed, [file for *_, file, _ in fs.FILTER_ROUTE_STATES])
        self.assertFalse((NATIVE / "filter_selector").exists())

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
                             and not row["componentData"]["name"].endswith(" without effect")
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

    def test_filter_action_buttons_have_a_handle_each(self):
        def nodes(node):
            if isinstance(node, dict):
                yield node
                for value in node.values():
                    yield from nodes(value)
            elif isinstance(node, list):
                for value in node:
                    yield from nodes(value)

        def handle(button):
            name = f"kActionButton + actionbutton::{button}"
            return "FromGesture/" + host_params.parameters(name)[name]

        everything = [n for path in sorted((ROOT / "skin").glob("*.json")) for n in nodes(json.loads(path.read_text()))]
        # the curve header: one-state buttons, each bound by its own alias to its own handle
        headers = [{m["key"]: m["value"] for m in n["map"]} for n in everything if any(m.get("key") == "HdrInit" for m in n.get("map", []))]
        self.assertTrue(headers)
        for name, alias, button in (("INIT", "HdrInit", "CurveInit"), ("UNDO", "HdrUndo", "CurveUndo"),
                                    ("DEL POINT", "HdrDelPoint", "CurveDelete"), ("TARGETS", "HdrTargets", "CurveTargets")):
            faces = [n["data"] for n in everything if n.get("type") == "Button" and n.get("name") == name and n["data"].get("handleName") == "Data"]
            self.assertTrue(faces, name)
            self.assertEqual({(d["buttonId"], d["numButtonsInGroup"]) for d in faces}, {(1, 1)}, name)
            self.assertEqual({header[alias] for header in headers}, {handle(button)}, alias)
        # the two buttons of the Filter page
        for name, button in (("Filter Native dual", "FilterDual"), ("Filter Native Edit PZ Curve", "FilterPz")):
            placed = [n for n in everything if n.get("componentData", {}).get("name") == name]
            self.assertTrue(placed, name)
            for entry in placed:
                self.assertIn({"key": "Data", "value": handle(button)}, entry["handle remapping"]["map"], name)


if __name__ == "__main__":
    unittest.main()
