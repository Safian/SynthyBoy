# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The oscillator marker art, detector and development shim must agree."""
import json
from pathlib import Path
import unittest

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


class OscMarkerPaletteTest(unittest.TestCase):
    def test_palette_agrees_and_remains_distinct(self):
        views = json.loads((ROOT / "shell-mpc/overlay/overlay_layout.json").read_text())["views"]
        header = (ROOT / "shell-mpc/overlay/overlay_layout.h").read_text()
        shim = (ROOT / "tools/xl-commit-shim/view_marker_pairs.h").read_text()
        def channels(rgb):
            return tuple(bytes.fromhex(rgb))
        for view in views:
            name = view["name"]
            if name not in ("osca", "oscb", "oscc", "oscd", "oscnoise"):
                continue
            colors = [m["rgb"] for m in view["markers"]]
            self.assertRegex(header, rf'"{name}"[^\n]*0x{colors[0]}[^\n]*0x{colors[1]}')
            self.assertRegex(shim, rf'0x{colors[0]}, 0x{colors[1]}[^\n]*// {name}\b')
            for n, (marker, side) in enumerate(zip(view["markers"], ("left", "right"))):
                rgb = channels(marker["rgb"])
                with Image.open(ROOT / f"skin/overlay_marker_{name}_{side}.png") as picture:
                    self.assertEqual(picture.size, (marker["w"], marker["h"]))
                    self.assertEqual({picture.convert("RGB").getpixel((x, y)) for x in range(picture.width) for y in range(picture.height)}, {rgb})
                self.assertLess(max(rgb), 100)
                for other in views:
                    if other is not view:
                        other_rgb = channels(other["markers"][n]["rgb"])
                        # Tolerance 2 per channel: matching intervals must not overlap.
                        self.assertGreater(max(abs(a-b) for a,b in zip(rgb, other_rgb)), 4, (name, other["name"], side))


if __name__ == "__main__":
    unittest.main()
