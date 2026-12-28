# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Unit tests for standalone native MacroCard component, geometry, and renderer."""

import json
from pathlib import Path
import re
import sys
import tempfile
import unittest

from components import style

import numpy as np
from PIL import Image

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

import components.native.macro_card.macro_card as nmc
from components.native.focus_stops import focus_order


def _skin():
    """skin/TUI.json with the cards on their own places (focus_order spans the containers over the page for the hardware cursor)."""
    return focus_order.strip_plain(json.loads((REPO_ROOT / "skin/TUI.json").read_text()))


class TestNativeMacroCard(unittest.TestCase):
    def setUp(self):
        self.tmp_dir = tempfile.TemporaryDirectory()
        self.skins_dir = Path(self.tmp_dir.name)

    def tearDown(self):
        self.tmp_dir.cleanup()

    def test_level_definition_matches_playsublevel_factory(self):
        """Verify the shared vertical dial, percentage and name use their card-local rectangles."""
        defn = nmc.macro_level_definition(skins_dir=self.skins_dir)

        self.assertEqual(defn.get("version"), 2)
        self.assertEqual(defn.get("actions"), [])
        self.assertFalse(defn.get("ignoreMousePresses"))
        self.assertFalse(defn.get("disableCoarseDataWheel"))

        components = {c["componentData"]["name"]: c for c in defn["componentsData"]}
        self.assertIn("knob", components)
        self.assertIn("name", components)
        self.assertIn("value", components)

        # 1. Knob: the layered unipolar dial type on the cell's Data
        knob_comp = components["knob"]["componentData"]
        self.assertEqual(knob_comp["name"], "knob")
        self.assertEqual(knob_comp["type"], "rotaryDial_uni")
        self.assertEqual(components["knob"]["handle remapping"]["map"], [])
        self.assertEqual(components["knob"]["bounds"]["bounds"], " ".join(map(str, nmc.KNOB_RECT)))

        # 2. Name label: centered below value from shared MacroCard contract
        name_comp = components["name"]["componentData"]
        self.assertEqual(name_comp["name"], "name")
        self.assertEqual(name_comp["data"]["type"], "Name")
        self.assertEqual(name_comp["data"]["handleName"], "Caption")
        self.assertEqual(name_comp["data"]["textStyle"]["colour"], style.argb("text.value"))
        self.assertEqual(name_comp["data"]["textStyle"]["font"]["height"], style.host_font_height(style.size("dial.vertical")["font"]))
        self.assertEqual(name_comp["data"]["textStyle"]["justification"], "horizontallyCentred verticallyCentred")
        self.assertEqual(components["name"]["bounds"]["bounds"], " ".join(map(str, nmc.NAME_RECT)))

        # 3. Value label: beneath dial from shared MacroCard contract
        val_comp = components["value"]["componentData"]
        self.assertEqual(val_comp["name"], "value")
        self.assertEqual(val_comp["data"]["type"], "Value")
        self.assertEqual(val_comp["data"]["handleName"], "Data")
        self.assertEqual(val_comp["data"]["textStyle"]["colour"], style.argb("text.value"))
        self.assertEqual(val_comp["data"]["textStyle"]["font"]["height"], style.host_font_height(style.size("dial.vertical")["font"]))
        self.assertEqual(val_comp["data"]["textStyle"]["justification"], "horizontallyCentred verticallyCentred")
        self.assertEqual(components["value"]["bounds"]["bounds"], " ".join(map(str, nmc.VALUE_RECT)))

    def test_card_references_the_shared_level_and_isolates_target(self):
        definition = nmc.build_macro_card_definition(self.skins_dir)
        dial, face, label, target = definition["componentsData"]
        self.assertEqual(face["componentData"]["type"], "Image")
        self.assertTrue((self.skins_dir / face["componentData"]["data"]["image"]).is_file())
        self.assertEqual(label["componentData"]["data"]["handleName"], "TargetText")
        self.assertEqual(label["componentData"]["data"]["type"], "Value")
        self.assertEqual(target["componentData"]["data"]["onImage"], "native_button_hit.png")
        self.assertEqual(dial["componentData"]["type"], "macroSubLevel")
        self.assertEqual(dial["bounds"]["bounds"], " ".join(map(str, nmc.SKIN_DIAL_RECT)))
        self.assertEqual(target["bounds"]["bounds"], " ".join(map(str, nmc.SKIN_TARGET_RECT)))
        self.assertEqual(target["handle remapping"]["map"], [{"key": "Data", "value": "Target"}])
        self.assertTrue((self.skins_dir / target["componentData"]["data"]["onImage"]).is_file())
        # Shared card geometry must keep >= 56 px touch targets and zero overlap between dial, value, name hitbox, and target
        self.assertGreaterEqual(nmc.KNOB_RECT[2], 56)
        self.assertGreaterEqual(nmc.KNOB_RECT[3], 56)
        self.assertGreaterEqual(nmc.NAME_HIT_RECT[2], 56)
        self.assertGreaterEqual(nmc.NAME_HIT_RECT[3], 56)
        self.assertGreaterEqual(nmc.SKIN_TARGET_RECT[2], 56)
        self.assertGreaterEqual(nmc.SKIN_TARGET_RECT[3], 56)
        self.assertLessEqual(nmc.KNOB_RECT[1] + nmc.KNOB_RECT[3], nmc.VALUE_RECT[1])
        self.assertLessEqual(nmc.VALUE_RECT[1] + nmc.VALUE_RECT[3], nmc.NAME_HIT_RECT[1])
        self.assertLessEqual(nmc.SKIN_DIAL_RECT[1] + nmc.NAME_HIT_RECT[1] + nmc.NAME_HIT_RECT[3], nmc.SKIN_TARGET_RECT[1])
        self.assertLessEqual(nmc.SKIN_TARGET_RECT[1] + nmc.SKIN_TARGET_RECT[3], nmc.CARD_HEIGHT)
        for i in range(8):
            instance = nmc.build_macro_card_instance("Macro", 300+i, (0,0,nmc.CARD_WIDTH,nmc.CARD_HEIGHT),
                          caption=f"MACRO {i+1}", target_handle=f"FromGesture/Parameter {500+i}", target_text_handle=f"Parameter {600+i}")
            bindings = {h["key"]: h["value"] for h in instance["handle remapping"]["map"]}
            self.assertEqual(bindings["Data"], f"Parameter {300+i}")
            self.assertEqual(bindings["Caption"], f"WithName[MACRO {i+1}]/Parameter {300+i}")
            self.assertEqual(bindings["Target"], f"FromGesture/Parameter {500+i}")
            self.assertEqual(bindings["TargetText"], f"Parameter {600+i}")
        with self.assertRaises(ValueError):
            nmc.build_macro_card_instance("Macro", 300, (0,0,nmc.CARD_WIDTH,nmc.CARD_HEIGHT), target_handle="", target_text_handle="Parameter 600")

    def test_native_rename_hit_area_contains_each_displayed_macro_name(self):
        contract = (REPO_ROOT / "shell-mpc/ui/macro_card_contract.h").read_text()
        self.assertIn(nmc.contract_geometry(), contract)
        positions = contract.split("kCardPositions", 1)[1]
        card_origins = [tuple(map(int, point)) for point in re.findall(r"\{ (\d+), (\d+) \}", positions)]
        name_hit = re.search(r"kNameHitRect \{ ([0-9, ]+) \}", contract)
        hit_x, hit_y, hit_w, hit_h = map(int, name_hit[1].split(", "))

        skin = _skin()
        macros = next(tab for tab in skin["pageData"]["tabs"] if tab["tabName"] == "Macros")
        bounds = {entry["componentData"]["name"]: tuple(map(int, entry["bounds"]["bounds"].split()))
                  for entry in macros["componentDefinition"]["componentsData"]}
        self.assertEqual(len(card_origins), 16)
        for macro, origin in enumerate(card_origins, start=1):
            with self.subTest(macro=macro):
                self.assertEqual(bounds[f"Macro {macro} Card"][:2], origin)
                x, y, width, height = bounds[f"Macro {macro} Name"]
                left, top = origin[0] + hit_x, origin[1] + hit_y
                self.assertLessEqual(left, x)
                self.assertLessEqual(top, y)
                self.assertGreaterEqual(left + hit_w, x + width)
                self.assertGreaterEqual(top + hit_h, y + height)
                self.assertLess(hit_y + hit_h, nmc.SKIN_TARGET_RECT[1])

    def test_root_uses_two_non_overlapping_rows_of_eight(self):
        skin = _skin()
        macros = next(tab for tab in skin["pageData"]["tabs"] if tab["tabName"] == "Macros")
        bounds = {entry["componentData"]["name"]: tuple(map(int, entry["bounds"]["bounds"].split()))
                  for entry in macros["componentDefinition"]["componentsData"]}
        cards = [bounds[f"Macro {macro} Card"] for macro in range(1, 17)]
        top, bottom = cards[:8], cards[8:]
        self.assertEqual([x for x, _, _, _ in top], [x for x, _, _, _ in bottom])
        self.assertEqual(len({y for _, y, _, _ in top}), 1)
        self.assertEqual(len({y for _, y, _, _ in bottom}), 1)
        self.assertLessEqual(top[0][1] + nmc.CARD_HEIGHT, bottom[0][1])
        for x, y, width, height in cards:
            self.assertEqual((width, height), (nmc.CARD_WIDTH, nmc.CARD_HEIGHT))
            self.assertGreaterEqual(y, 56)
            self.assertLessEqual(y + height, 628)
            self.assertLessEqual(x + width, 1280)
        for bank in (top, bottom):
            for left, right in zip(bank, bank[1:]):
                self.assertLessEqual(left[0] + left[2], right[0])

    def test_each_of_sixteen_cards_has_its_own_host_handles(self):
        import re
        host_list = (REPO_ROOT / "shell-mpc/host_list.inc").read_text()
        entries = re.findall(r"^HOST_(ENGINE|NATIVE|PLAY|Q|PAD|OVERLAY|RESERVED) \((.*)\)$", host_list, re.M)
        skin = json.loads((REPO_ROOT / "skin/TUI.json").read_text())
        macros = next(tab for tab in skin["pageData"]["tabs"] if tab["tabName"] == "Macros")
        nodes = {entry["componentData"]["name"]: entry
                 for entry in macros["componentDefinition"]["componentsData"]}
        def handles(name):
            return {h["key"]: int(h["value"].rsplit(" ", 1)[1])
                    for h in nodes[name]["handle remapping"]["map"]}
        for macro in range(1, 17):
            with self.subTest(macro=macro):
                card = handles(f"Macro {macro} Card")
                self.assertEqual(entries[card["Data"]], ("ENGINE", f'"macro.{macro}"'))
                self.assertEqual(card["Caption"], card["Data"])
                suffix = "" if macro == 1 else f" + {macro - 1}"
                self.assertEqual(entries[card["Target"]], ("NATIVE", "kMacroTarget" + suffix))
                self.assertEqual(entries[card["TargetText"]], ("NATIVE", f"kMacroText + {15 + macro}"))
                self.assertEqual(entries[handles(f"Macro {macro} Name")["Data"]],
                                 ("NATIVE", "kMacroText" + suffix))

    def test_render_macro_card_and_pixel_verification(self):
        """Verify authentic rendering: frameless percentage, no TUNE box, native target button, 0 yellow pixels, clean value/name separation."""
        level_def = nmc.macro_level_definition(skins_dir=self.skins_dir)
        strip_path = self.skins_dir / "play_sub_level_90.png"
        nmc.write_strip(strip_path, nmc.SUB_DIAL_SIZE)   # the picture's dial: the level recipe as a strip

        with Image.open(strip_path) as strip_im:
            card = nmc.render_macro_card(
                level_def, strip_im, "MACRO 1", 50, "1 TARGET", width=nmc.CARD_WIDTH, height=nmc.CARD_HEIGHT
            )

        self.assertEqual(card.size, (nmc.CARD_WIDTH, nmc.CARD_HEIGHT))
        arr = np.array(card)

        # 1. No red pixels (generic red knob is forbidden; our active arc is cyan #4c8dff)
        red_mask = (arr[:, :, 0] > 200) & (arr[:, :, 1] < 60) & (arr[:, :, 2] < 60)
        self.assertEqual(np.sum(red_mask), 0, "No red generic-knob pixels permitted in MacroCard")

        # 2. No yellow Q-Link badge pixels (Yellow: R > 200, G > 180, B < 80)
        yellow_mask = (arr[:, :, 0] > 200) & (arr[:, :, 1] > 180) & (arr[:, :, 2] < 80)
        self.assertEqual(np.sum(yellow_mask), 0, "No yellow Q-Link badge pixels permitted in MacroCard")

        # 3. Cyan active dial pixels are present (#4c8dff: R ~ 76, G ~ 141, B ~ 255)
        cyan_mask = (arr[:, :, 0] < 120) & (arr[:, :, 1] > 100) & (arr[:, :, 2] > 220)
        self.assertGreater(np.sum(cyan_mask), 50, "Cyan LEVEL dial arc pixels must be rendered")

        # 4. Value and Name must have a clean horizontal band of background pixels (no text overlap)
        gap_y0 = nmc.SKIN_DIAL_RECT[1] + nmc.VALUE_RECT[1] + nmc.VALUE_RECT[3] + 2
        gap_y1 = nmc.SKIN_DIAL_RECT[1] + nmc.NAME_RECT[1] - 2
        gap_band = arr[gap_y0:gap_y1, 8:nmc.CARD_WIDTH - 8, :3]
        bright_in_gap = np.sum(np.sum(gap_band, axis=2) > 220)
        self.assertEqual(bright_in_gap, 0, "Value and Name must have a clean vertical gap with zero overlapping text pixels")

        level_bg = level_def["backgroundData"]["unfocussed"]["colour"]
        self.assertEqual(level_bg, style.native_color("transparent"))
        self.assertEqual(card.getpixel((10, nmc.SKIN_DIAL_RECT[1] + 70)), (0, 0, 0, 0))

    def test_render_macro_preview_generates_valid_image(self):
        """Verify render_macro_preview generates valid 3-card preview."""
        out_path = self.skins_dir / "macro-nativ-test.png"
        res_path = nmc.render_macro_preview(out_path)
        self.assertEqual(res_path, str(out_path))
        self.assertTrue(out_path.is_file())

        with Image.open(out_path) as im:
            self.assertEqual(im.size, (3 * nmc.CARD_WIDTH + 4 * 16, nmc.CARD_HEIGHT + 2 * 16))
            self.assertEqual(im.mode, "RGBA")


if __name__ == "__main__":
    unittest.main()
