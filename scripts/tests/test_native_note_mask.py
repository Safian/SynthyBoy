# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""NoteMask component: piano layout, the Button faces, the catalogue pictures equal the renderer, the skin definition (twelve Buttons bound to Note0 .. Note11)."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))

from components import style
from components.native.note_mask import note_mask

NATIVE = ROOT / "components/native"
SAMPLES = note_mask.mask_samples(json.loads((NATIVE / "note_mask/catalog.json").read_text(encoding="utf-8"))["note_mask"])
BY_ID = {s["id"]: s for s in SAMPLES}


def stored(file):
    with Image.open(NATIVE / "note_mask/img" / file) as image:
        return image.convert("RGBA")


def is_accent(pixel):
    return all(abs(a - b) <= 30 for a, b in zip(pixel[:3], style.rgb("accent.cyan")))


class NoteMaskTests(unittest.TestCase):
    def test_images_equal_renderer_output(self):
        for sample in SAMPLES:
            image = stored(sample["file"])
            self.assertEqual(image.tobytes(), note_mask.render_sample(sample).convert("RGBA").tobytes(), sample["id"])
            self.assertEqual(image.size, note_mask.sample_size(sample), sample["id"])

    def test_piano_has_short_black_keys_above_full_height_white_keys(self):
        for width in (490, 600):
            cells = note_mask.layout(width)
            self.assertEqual(len(cells), 12)
            for note, (x, y, w, h) in enumerate(cells):
                self.assertEqual(y, 0)
                self.assertGreaterEqual(w, 40)
                self.assertGreaterEqual(h, 40)
                if note_mask.is_black(note):
                    self.assertLess(h, note_mask.height())
                    border = cells[note - 1][0] + cells[note - 1][2]
                    self.assertEqual(x + w // 2, border)
                else:
                    self.assertEqual(h, note_mask.height())
            whites = [c for n, c in enumerate(cells) if not note_mask.is_black(n)]
            self.assertEqual(whites[0][0], 0)
            self.assertEqual(whites[-1][0] + whites[-1][2], width)
            for left, right in zip(whites, whites[1:]):
                self.assertEqual(left[0] + left[2], right[0])
            self.assertTrue(all(cells[a][0] + cells[a][2] <= cells[a + 2][0] for a in (1, 6, 8)))

    def test_natural_keys_stay_light_and_selection_changes_both_key_types(self):
        width = style.size("note_mask")["width"]
        natural, sharp = note_mask.layout(width)[:2]
        skins = [note_mask.cell_art(n, active, rect)
                 for n, rect in enumerate((natural, sharp)) for active in (False, True)]
        natural_off, natural_on, sharp_off, sharp_on = [im.getpixel((im.width // 2, im.height - 7)) for im in skins]
        self.assertGreater(min(natural_off[:3]), max(sharp_off[:3]) + 100)
        self.assertTrue(is_accent(natural_on))
        self.assertNotEqual(sharp_on, sharp_off)
        self.assertLess(max(sharp_on[:3]), max(natural_on[:3]))

    def test_each_note_changes_only_its_key(self):
        width = style.size("note_mask")["width"]
        sample = dict(BY_ID["empty"], width=width)
        off = note_mask.render_sample(sample)
        for note, (x, y, w, h) in enumerate(note_mask.layout(width)):
            on = note_mask.render_sample(dict(sample, mask=1 << note))
            point = (x + w // 2, y + h - 7)
            self.assertNotEqual(off.getpixel(point), on.getpixel(point), note)
            self.assertEqual(off.getpixel((0, 0)), on.getpixel((0, 0)))

    def test_disabled_differs_and_has_no_accent(self):
        sample = BY_ID["disabled"]
        enabled = note_mask.render_sample(dict(sample, state="enabled"))
        disabled = stored(sample["file"])
        self.assertNotEqual(enabled.tobytes(), disabled.tobytes())
        x, y, w, h = note_mask.layout(sample["width"])[0]
        self.assertFalse(is_accent(disabled.getpixel((x + w // 2, y + h - 7))))

    def test_definition_has_twelve_buttons_bound_to_the_note_handles(self):
        with tempfile.TemporaryDirectory() as tmp:
            width = style.size("note_mask")["width"]
            definition = note_mask.build_definition(tmp, width)
            buttons = definition["componentsData"]
            self.assertEqual(len(buttons), 12)
            rects = note_mask.layout(width)
            order = note_mask.paint_order()
            self.assertEqual([note_mask.is_black(note) for note in order], [False] * 7 + [True] * 5)
            for note, button in zip(order, buttons):
                rect = rects[note]
                self.assertEqual(button["componentData"]["type"], "Button")
                self.assertEqual(button["handle remapping"]["map"], [{"key": "Data", "value": f"Note{note}"}])
                self.assertEqual(button["bounds"]["bounds"], " ".join(map(str, rect)))
                data = button["componentData"]["data"]
                self.assertEqual((data["buttonId"], data["numButtonsInGroup"]), (1, 1))   # a single toggle button: lit when the handle is 1
                self.assertNotEqual(data["onImage"], data["offImage"])
                with Image.open(Path(tmp) / data["onImage"]) as picture:
                    self.assertEqual(picture.size, rect[2:])
                self.assertTrue((Path(tmp) / data["offImage"]).is_file())

    def test_invalid_samples_are_refused(self):
        base = BY_ID["c-major"]
        for bad in (dict(base, mask=4096), dict(base, mask=-1), dict(base, width=489), dict(base, state="hidden"), dict(base, extra=1)):
            with self.assertRaises(ValueError):
                note_mask.mask_samples({"samples": [bad]})
        with self.assertRaises(ValueError):
            note_mask.mask_samples({"samples": [base, base]})


if __name__ == "__main__":
    unittest.main()
