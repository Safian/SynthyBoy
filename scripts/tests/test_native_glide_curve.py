# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""GlideCurve component: the strip is the renderer's output, its size stays far below the host's 16384 px, the Master tab carries the film strip Image bound to the slope parameter."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))

from components import style
from components.native.glide_curve import glide_curve
from components.native.host_params import host_params

HOST_STRIP_LIMIT = 16384   # Open MPC NOTES.md "Knob filmstrips over 16384 px": a longer strip drifts


class GlideCurveTests(unittest.TestCase):
    def test_strip_size_is_one_cell_per_frame_and_under_the_host_limit(self):
        _, _, w, h = glide_curve.frame_rect()
        cell = style.size("glide_curve.cell")
        inset = style.size("glide_curve.margin") - style.size("glide_curve.pad")
        self.assertEqual((w, h), (cell[2] - 2 * inset, cell[3] - 2 * inset))
        strip = glide_curve.render_strip()
        self.assertEqual(strip.size, (w, h * glide_curve.frame_count()))
        self.assertLess(strip.height, HOST_STRIP_LIMIT)

    def test_stored_pictures_equal_the_renderer(self):
        with tempfile.TemporaryDirectory() as tmp:
            name = glide_curve.write_strip(tmp)
            fresh = Image.open(Path(tmp) / name).convert("RGBA").tobytes()
        for folder in (ROOT / "components/native/glide_curve/img", ROOT / "skin"):
            self.assertEqual(Image.open(folder / name).convert("RGBA").tobytes(), fresh, str(folder))

    def test_frames_follow_the_slope_law(self):
        frames = glide_curve.frame_count()
        self.assertEqual(glide_curve.slope_of(0), -style.size("glide_curve.range"))
        self.assertEqual(glide_curve.slope_of(frames - 1), style.size("glide_curve.range"))
        self.assertEqual(glide_curve.slope_of((frames - 1) // 2), 0.0)   # the centre frame is the straight line
        self.assertAlmostEqual(glide_curve.curve_y(0.0, 0.3), 0.3)
        self.assertLess(glide_curve.curve_y(4.0, 0.5), 0.5)   # a positive slope is convex: slow start
        self.assertGreater(glide_curve.curve_y(-4.0, 0.5), 0.5)
        _, _, w, h = glide_curve.frame_rect()
        strip = glide_curve.render_strip()

        def ink_rows(frame_index, x):
            frame = strip.crop((0, h * frame_index, w, h * (frame_index + 1)))
            return [y for y in range(h) if frame.getpixel((x, y))[3] > 128]
        mid = w // 2
        first, centre, last = ink_rows(0, mid), ink_rows((frames - 1) // 2, mid), ink_rows(frames - 1, mid)
        self.assertTrue(first and centre and last)
        # at the middle column the concave first frame (slope -8) stands high on the picture, the straight centre frame in the middle, the convex last frame (slope +8) low (y grows downward)
        self.assertLess(max(first), min(centre))
        self.assertLess(max(centre), min(last))

    def test_master_tab_carries_the_film_strip_on_the_slope_parameter(self):
        skin = json.loads((ROOT / "skin/TUI.json").read_text(encoding="utf-8"))["pageData"]
        tab = next(t for t in skin["tabs"] if t["tabName"] == "Master")
        parts = tab["componentDefinition"]["componentsData"]
        names = [p["componentData"]["name"] for p in parts]
        entry = parts[names.index(glide_curve.ENTRY_NAME)]
        slope = host_params.engine_parameters(glide_curve.ENGINE_KEY)[glide_curve.ENGINE_KEY]
        self.assertEqual(entry, json.loads(json.dumps(glide_curve.image_entry(slope))))
        self.assertGreater(names.index(glide_curve.ENTRY_NAME), names.index("Master Glide Curve Frame"))   # over the frame
        self.assertLess(names.index(glide_curve.ENTRY_NAME), names.index("Master Header"))
        # nothing interactive lies under the Image: the curve cell holds no control of the page
        x, y, w, h = (int(v) for v in entry["bounds"]["bounds"].split())
        for part in parts:
            if part is entry or part["componentData"]["type"] in ("Image", "masterGlideFrame") or part["componentData"]["name"] in ("Master Header", "List Panel"):  # the list panel is gated off while no list is open
                continue
            px, py, pw, ph = (int(v) for v in part["bounds"]["bounds"].split())
            if part["bounds"]["boundsType"] != "Absolute" or (pw, ph) == (0, 0):
                continue
            overlaps = px < x + w and x < px + pw and py < y + h and y < py + ph
            self.assertFalse(overlaps and part["componentData"]["type"] not in ("masterNativeBlock_glide", "masterNativeBlock_output", "masterNativeBlock_pitch", "masterNativeBlock_voices"),
                             part["componentData"]["name"])


if __name__ == "__main__":
    unittest.main()
