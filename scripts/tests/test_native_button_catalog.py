# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Button catalogue entries: shaded look (measured colours), sizes, ghost and disabled."""
import json
import sys
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))

from components import style
from components.native.button import button

NATIVE = ROOT / "components/native"
BUTTONS = button.button_samples(json.loads((NATIVE / "button/catalog.json").read_text(encoding="utf-8"))["button"])


def stored(component, file):
    with Image.open(NATIVE / component / "img" / file) as image:
        return image.convert("RGBA")


def near(actual, expected, delta=2):
    return all(abs(a - b) <= delta for a, b in zip(actual[:3], expected))


class ButtonTests(unittest.TestCase):
    def test_one_sample_per_size_and_one_disabled_at_48(self):
        self.assertEqual([(s["height"], s["state"]) for s in BUTTONS],
                         [("height.small", "enabled"), ("height.intermediate", "enabled"), ("height.medium", "enabled"),
                          ("height.high", "enabled"), ("height.medium", "disabled")])
        for sample in BUTTONS:
            image = stored("button", sample["file"])
            self.assertEqual(image.height, style.size(sample["height"]), sample["id"])
            self.assertEqual(image.tobytes(), button.render_sample(sample).tobytes(), sample["id"])
        self.assertNotEqual(stored("button", "button-48.png").tobytes(), stored("button", "button-48-disabled.png").tobytes())

    def test_measured_old_colours(self):
        """Owner's '+ ADD' crop: keyline on top, fill (19,25,48) down to a third, then darkening to (13,17,34)."""
        top_line = style.rgb("button.gradient.border")
        for height in (32, 40, 48, 56):
            face = button.action_art(text="+ ADD", height=height, look="shaded")
            x = 8                              # in the padding, left of the text
            self.assertTrue(near(face.getpixel((x, 0)), top_line, 6), height)
            self.assertTrue(near(face.getpixel((x, 3)), (19, 25, 48)), height)
            self.assertTrue(near(face.getpixel((x, height * 3 // 4)), (13, 17, 34), 3), height)
            mid = face.getpixel((x, height // 2))
            self.assertTrue(all(lo <= v <= hi for v, lo, hi in zip(mid, (13, 17, 34), (19, 25, 48))), height)
            self.assertLessEqual(face.getpixel((0, 0))[3], 8)                   # rounded corner is (almost) transparent
        self.assertEqual(style.color("button.gradient.top"), "#131930")
        self.assertEqual(style.color("button.gradient.bottom"), "#0d1122")

    def test_gradient_shape_is_shared_with_the_dropdown(self):
        for look in ("neon", "shaded"):
            self.assertEqual(style.size(f"selector.dropdown.gradient.{look}"), style.size("control.gradient"))
        from components.native.selector import selector
        self.assertIs(selector.gradient_face, button.gradient_face)

    def test_default_look_follows_control_look_and_flat_stays_available(self):
        self.assertEqual(style.control_look(), "shaded")
        face = button.action_art(icon="power").convert("RGB")
        self.assertEqual(face.size, (48, 48))
        self.assertEqual(face, button.action_art(icon="power", look="shaded").convert("RGB"))
        flat = button.action_art(icon="power", look="flat").convert("RGB")
        self.assertEqual(flat.getpixel((6, 24)), style.rgb("button.surface"))
        self.assertNotEqual(face.getpixel((6, 24)), flat.getpixel((6, 24)))

    def test_led_radios_layout_and_touch_faces(self):
        for layout in ("vertical", "horizontal"):
            with self.subTest(layout=layout):
                size = style.size(f"button.radio_led_size.{layout}")
                width, height = size
                row = {"texts": ["First", "Second"], "size": size, "led_layout": layout}
                cells = button.radio_row_definition(row)["componentsData"]
                bounds = [tuple(map(int, cell["bounds"]["bounds"].split())) for cell in cells]
                self.assertEqual(bounds[0], (0, 0, width, height))
                self.assertEqual([cell["componentData"]["data"]["buttonId"] for cell in cells], [0, 1])
                x, y, _, _ = bounds[1]
                if layout == "vertical":
                    self.assertEqual(x, 0)
                    self.assertGreaterEqual(y, height)
                else:
                    self.assertGreaterEqual(x, width)
                    self.assertEqual(y, 0)

                _, art = button.radio_row_pictures(row)[0]
                self.assertNotEqual(art["on"][1].tobytes(), art["off"][1].tobytes())
                off = art["off"][1]
                self.assertGreaterEqual(off.getchannel("A").getextrema()[0], button.HIT_ALPHA)
                dot, label = (style.rgb(token) for token in ("tune.track.off", "active_text.off"))
                pixels = off.convert("RGB")
                dot_points = [(x, y) for y in range(height) for x in range(width)
                              if near(pixels.getpixel((x, y)), dot)]
                label_points = [(x, y) for y in range(height) for x in range(width)
                                if near(pixels.getpixel((x, y)), label)]
                axis = 0 if layout == "vertical" else 1
                self.assertLess(max(point[axis] for point in dot_points),
                                min(point[axis] for point in label_points))

    def test_text_fits_and_look_is_validated(self):
        for height in (32, 40, 48, 56):
            face = button.action_art(text="+ ADD", height=height, look="shaded")
            self.assertEqual(face.height, height)
            self.assertGreater(face.width, height)
        with self.assertRaises(ValueError):
            button.action_art(text="X", look="shiny")
        with self.assertRaises(ValueError):
            button.action_art(text="X", icon="power")


class ButtonIconTests(unittest.TestCase):
    def test_close_is_an_x_at_40_percent_of_the_height(self):
        art = style.size("button.art")
        self.assertAlmostEqual(2 * art["close"]["half"] / art["height"], 0.4, places=2)
        face = button.action_art(icon="close", look="ghost", height=48)
        ink = [(x, y) for y in range(48) for x in range(48) if face.getpixel((x, y))[3] > 128]
        xs, ys = [x for x, _ in ink], [y for _, y in ink]
        self.assertAlmostEqual((max(xs) - min(xs)) / 48, 0.4 + art["close"]["stroke"] / 48, delta=0.06)
        self.assertAlmostEqual((min(xs) + max(xs)) / 2, 23.5, delta=1)
        self.assertAlmostEqual((min(ys) + max(ys)) / 2, 23.5, delta=1)
        self.assertEqual(face.getpixel((24, 24))[3] > 128, True)            # the diagonals cross in the middle
        self.assertEqual(face.getpixel((24, 10))[3], 0)                     # nothing above the X on the axis


if __name__ == "__main__":
    unittest.main()
