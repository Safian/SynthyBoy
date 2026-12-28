# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""FX CPU markers: the two pictures are the renderers' output, each chain tile carries the marker under its select Button gated by the exact 0/1 flag of its tile, the page header carries the pill at its
free end (clear of the header's controls), and the handles are the nine contiguous `kFxCpu` flags."""
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageFont

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))

from components import style
from components.native.fx_chain_tile import fx_chain_tile
from components.native.fx_panel import fx_panel
from components.native.host_params import host_params

FLAGS = [f"kFxCpu + {i}" for i in range(9)]


def definition(key):
    skin = json.loads((ROOT / "skin/defs_fx.json").read_text(encoding="utf-8"))["componentDefinitions"]["localComponentDefinitions"]
    return next(item["value"] for item in skin if item["key"] == key)


class FxCpuMarkerTests(unittest.TestCase):
    def test_artwork_uses_the_reference_font_layout(self):
        font = fx_chain_tile.bold(style.size("fx_chain.cpu_badge_font"))
        self.assertEqual(font.layout_engine, ImageFont.Layout.BASIC)

    def test_pictures_equal_the_renderers(self):
        with tempfile.TemporaryDirectory() as tmp:
            marker, pill = fx_chain_tile.write_cpu_pictures(tmp)
            for name in (marker, pill):
                fresh = Image.open(Path(tmp) / name).convert("RGBA")
                stored = Image.open(ROOT / "skin" / name).convert("RGBA")
                self.assertEqual(stored.tobytes(), fresh.tobytes(), name)
        for name, token in ((marker, "fx_chain.tile"), (pill, "fx_chain.cpu_pill")):
            with Image.open(ROOT / "skin" / name) as image:
                self.assertEqual(image.size, tuple(style.size(token)))

    def test_the_handles_are_eight_tile_flags_and_the_panel_flag(self):
        numbers = host_params.parameter_numbers(*FLAGS)
        values = [numbers[name] for name in FLAGS]
        self.assertEqual(values, list(range(values[0], values[0] + 9)))
        self.assertEqual(values[-1], host_params.parameter_numbers("kFxCpu + fxcpu::kDisplay")["kFxCpu + fxcpu::kDisplay"])
        self.assertLess(values[-1], 4096)   # the host `Parameter N` limit

    def test_tile_marker_lies_under_the_select_button_and_is_gated_by_its_flag(self):
        names = [part["componentData"]["name"] for part in definition("fxChainTile")["componentsData"]]
        self.assertEqual(names[-2:], ["Cpu marker", "select"])
        marker = definition("fxChainTile")["componentsData"][-2]
        self.assertEqual(marker["bounds"]["additionalInvalidatingHandles"], ["CpuOn"])
        self.assertEqual(marker["bounds"]["showWhenDataModelInvalid"], "Hide")
        row = definition("fxChainRow")["componentsData"]
        numbers = host_params.parameters(*FLAGS)
        for i in range(style.size("fx_chain.max_visible")):
            tile = next(part for part in row if part["componentData"]["name"] == f"Tile {i + 1}")
            remap = {item["key"]: item["value"] for item in tile["handle remapping"]["map"]}
            self.assertEqual(remap["CpuOn"], f"IndexedEnabling/1/2/{numbers[f'kFxCpu + {i}']}")

    def test_pill_stands_at_the_free_end_of_the_page_header(self):
        pill, = definition("fxCpuLimit")["componentsData"]
        flag = host_params.parameters("kFxCpu + fxcpu::kDisplay")["kFxCpu + fxcpu::kDisplay"]
        self.assertEqual(pill["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/{flag}"])
        self.assertEqual(pill["bounds"]["acceptsHWFocus"], "No")   # no touch
        surface = {part["componentData"]["name"]: part for part in definition("fxNativeEditorSurface")["componentsData"]}
        px, py, pw, ph = (int(v) for v in surface["Cpu limit"]["bounds"]["bounds"].split())
        self.assertEqual([px, py, pw, ph], style.size("fx_panel.cpu_pill_rect"))
        self.assertEqual((pw, ph), tuple(style.size("fx_chain.cpu_pill")))
        _, _, _, header_h = (int(v) for v in surface["Header"]["bounds"]["bounds"].split())
        self.assertLessEqual(py + ph, header_h)
        self.assertLessEqual(px + pw, 1280)
        for part in definition("fxHeader")["componentsData"]:
            if part["componentData"]["type"] != "Label":
                x, y, w, h = (int(v) for v in part["bounds"]["bounds"].split())
                self.assertFalse(px < x + w and x < px + pw and py < y + h and y < py + ph, part["componentData"]["name"])

    def test_display_token_follows_the_plugin(self):
        model = (ROOT / "shell-mpc/overlay/fx_editor_model.h").read_text(encoding="utf-8")
        top, height = map(int, re.search(r"hasDisplay\(\) \? ui::Rect \{ x, kTabY \+ (\d+), \d+ - x, (\d+) \}", model).groups())
        _, y, _, h = style.size("fx_panel.display_rect")   # panel coordinates
        self.assertEqual((y, h), (top - style.size("fx_panel.rect")[1], height))


if __name__ == "__main__":
    unittest.main()
