# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The FX effect panel header (components/native/fx_panel): no effect title can be cut by the first choice dropdown.
The width of a title is estimated the way the host draws it: the shared Titillium Web Bold at the title em (`fx_panel.title_font`)."""
import json
import re
import sys
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(REPO_ROOT))
from components.native.fx_panel import fx_panel  # noqa: E402
from components.style import size  # noqa: E402


def effect_names():
    """Every effect name of the engine (core/src/fx_types.cpp `kTypes`) and every panel title of the shell (shell-mpc/ui/fx_layout.h)."""
    table = (REPO_ROOT / "core/src/fx_types.cpp").read_text(encoding="utf-8")
    block = table[table.index("kTypes[kNumFxInstanceTypes]"):]
    names = re.findall(r'\{ "([^"]+)", "[^"]*", "[^"]*" \}', block[:block.index("};")])
    return sorted(set(names) | set(fx_panel.panel_titles()))


class FxPanelHeader(unittest.TestCase):
    def test_every_effect_name_fits_the_title_box(self):
        names = effect_names()
        self.assertIn("Hyper/Dimension", names)
        self.assertGreaterEqual(len(names), 14)
        _, _, width, _ = fx_panel.header_layout()["title"]
        for name in names:
            self.assertLessEqual(fx_panel.title_text_width(name), width, f"the title {name!r} does not fit the title box")

    def test_header_parts_follow_each_other(self):
        layout = fx_panel.header_layout()
        title_x, _, title_w, _ = layout["title"]
        gap = size("fx_panel.choice_gap")
        edge = title_x + title_w
        for x, _, w, _ in layout["choices"]:
            self.assertGreaterEqual(x, edge + gap, "a choice dropdown starts before the part on its left ends")
            edge = x + w
        third = layout["choices"][2]
        self.assertLessEqual(third[0] + third[2], size("fx_panel.subtab_xs")[0], "choice 3 reaches the first sub-tab")
        self.assertLessEqual(edge, size("fx_panel.rack_rect")[0], "choice 4 reaches the RACK dropdown")

    def test_one_face_per_page_preserves_the_active_artwork(self):
        from PIL import Image
        from tempfile import TemporaryDirectory
        with TemporaryDirectory() as out:
            fx_panel.emit_skin_assets(out)
            off = fx_panel.render_subtab_face(False)
            on = Image.alpha_composite(off, fx_panel.render_subtab_face(True))
            width, height = off.size
            for index in range(3):
                with Image.open(Path(out) / fx_panel.subtab_image(index)) as strip:
                    self.assertEqual(strip.size, (width, height * 3))
                    for page in range(3):
                        frame = strip.crop((0, height * page, width, height * (page + 1)))
                        self.assertEqual(frame.tobytes(), (on if index == page else off).tobytes())

    def test_skin_panel_uses_the_layout(self):
        text = (REPO_ROOT / "skin/defs_fx.json").read_text(encoding="utf-8")
        panel = text[text.index('"key": "fxEffectPanel"'):]
        title = panel[panel.index('"name": "Title"'):]
        bounds = re.search(r'"bounds": "(\d+ \d+ \d+ \d+)"', title).group(1)
        self.assertEqual(bounds, " ".join(str(n) for n in fx_panel.header_layout()["title"]))
        first = panel[panel.index('"name": "Choice 1"'):]
        bounds = re.search(r'"bounds": "(\d+ \d+ \d+ \d+)"', first).group(1)
        self.assertEqual(bounds, " ".join(str(n) for n in fx_panel.header_layout()["choices"][0]))
        self.assertEqual(json.loads(json.dumps(fx_panel.header_layout()["choice_size"])), [int(n) for n in bounds.split()[2:]])


if __name__ == "__main__":
    unittest.main()
