# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""FX CPU markers: the two pictures are the renderers' output, each chain tile carries the marker under its select Button gated by the exact 0/1 flag of its tile, the effect panel carries the pill in the
strip under the display (clear of the plugin's plane), and the handles are the nine appended `kFxCpu` flags."""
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
        self.assertEqual(Image.open(ROOT / "skin" / marker).size, tuple(style.size("fx_chain.tile")))
        self.assertEqual(Image.open(ROOT / "skin" / pill).size, tuple(style.size("fx_chain.cpu_pill")))

    def test_the_handles_are_nine_appended_flags(self):
        numbers = host_params.parameter_numbers(*FLAGS)
        values = [numbers[name] for name in FLAGS]
        self.assertEqual(values, list(range(values[0], values[0] + 9)))   # appended in order at the end of the host list
        self.assertEqual(values[0], host_params.parameter_numbers("kContentUndoRev")["kContentUndoRev"] + 1)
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

    def test_panel_pill_stands_in_the_strip_under_the_display_and_below_the_controls(self):
        parts = definition("fxEffectPanel")["componentsData"]
        names = [part["componentData"]["name"] for part in parts]
        pill = parts[names.index("Cpu limit")]
        flag = host_params.parameters("kFxCpu + fxcpu::kDisplay")["kFxCpu + fxcpu::kDisplay"]
        self.assertEqual(pill["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/{flag}"])
        self.assertLess(names.index("Cpu limit"), names.index("Controls"))
        px, py, pw, ph = (int(v) for v in pill["bounds"]["bounds"].split())
        self.assertEqual((pw, ph), tuple(style.size("fx_chain.cpu_pill")))
        # the display window of the plugin (fx_editor_model.h, tab coordinates) in panel coordinates: the pill must not lie under the plugin's plane
        model = (ROOT / "shell-mpc/overlay/fx_editor_model.h").read_text(encoding="utf-8")
        dx, dy, dw, dh = (int(v) for v in re.search(r"hasDisplay\(\) \? ui::Rect \{ (\d+), (\d+), (\d+), (\d+) \}", model).groups())
        panel_x, panel_y = style.size("fx_panel.rect")[:2]
        tab_y = 110   # kTabY of the overlay canvas
        self.assertEqual(dy - tab_y - panel_y + dh, py - 4)   # the strip starts 4 px under the display
        self.assertGreaterEqual(py, dy - tab_y - panel_y + dh)
        self.assertLessEqual(px + pw, dx - panel_x + dw)   # inside the display's width
        self.assertEqual(style.size("fx_panel.display_rect")[3], dh)   # the token follows the plugin's rectangle
        _, _, panel_w, panel_h = style.size("fx_panel.rect")
        self.assertLessEqual(py + ph, panel_h)
        self.assertLess(px + pw, style.size("fx_dial_pill.grid_x"))   # clear of the dial grid


if __name__ == "__main__":
    unittest.main()
