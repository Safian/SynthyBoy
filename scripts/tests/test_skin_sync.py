# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""scripts/sync-skin-from-components.py --check: the skin equals the generator output; a changed skin copy fails."""
import importlib.util
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
SCRIPT = REPO_ROOT / "scripts/sync-skin-from-components.py"
sys.path.insert(0, str(REPO_ROOT))
from components.native.host_params import host_params  # noqa: E402


_SYNC = {}


def run(*args):
    """`--check` of the script. With `--skin-dir <dir>` in-process: the generator output does not depend on the skin, so it is generated once for the whole file
    (about 1 s) and compared with each mutated copy; without arguments the real command line runs once (test_repo_skin_is_clean)."""
    if not args:
        return subprocess.run([sys.executable, str(SCRIPT), "--check"], capture_output=True, text=True, cwd=REPO_ROOT)
    assert args[0] == "--skin-dir" and len(args) == 2, args
    if "module" not in _SYNC:
        sys.path[:0] = [str(REPO_ROOT), str(REPO_ROOT / "scripts")]
        spec = importlib.util.spec_from_file_location("sync_skin_from_components", SCRIPT)
        _SYNC["module"] = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(_SYNC["module"])
        _SYNC["tmp"] = tempfile.TemporaryDirectory()
    code, out, err = _SYNC["module"].run(args[1], True, _SYNC["tmp"].name)
    return subprocess.CompletedProcess(args, code, out, err)


class TestSkinSync(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.skin = Path(self.tmp.name) / "skin"
        shutil.copytree(REPO_ROOT / "skin", self.skin)

    def tearDown(self):
        self.tmp.cleanup()

    def test_repo_skin_is_clean(self):
        result = run()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_used_by_dots_show_only_occupied_rows_and_follow_bypass(self):
        from PIL import Image
        from components.native.tabs import tabs
        faint = None
        for row in tabs.CURVE_TABS:
            parts = tabs.build_curve_tab(row)["componentDefinition"]["componentsData"]
            dots = [item for item in parts if item["componentData"]["name"].startswith("Curve Native Used Dot")]
            self.assertEqual(len(dots), 4)
            for i, dot in enumerate(dots):
                data = dot["componentData"]["data"]
                self.assertEqual((data["imageType"], data["numFrames"], data["image"]), ("FilmStrip", 2, row["dot"]))
                self.assertEqual(dot["handle remapping"]["map"], [{"key": "Data", "value": tabs.handle(f"used_dest_present{i}")}])
                self.assertEqual(dot["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/1/2/{tabs.handle(f'used_row_present{i}')}"])
                self.assertEqual(dot["bounds"]["showWhenDataModelInvalid"], "Hide")
            with Image.open(REPO_ROOT / "skin" / row["dot"]) as strip:
                w, h = map(int, dots[0]["bounds"]["bounds"].split()[-2:])
                self.assertEqual(strip.size, (w, 2 * h))
                bypassed = strip.crop((0, 0, w, h)).tobytes()
                self.assertNotEqual(bypassed, strip.crop((0, h, w, 2 * h)).tobytes())
                if faint is not None:
                    self.assertEqual(faint, bypassed)
                faint = bypassed

    def test_every_tab_names_the_sentinel_picture_of_its_colour(self):
        import json
        import re
        from PIL import Image
        from components.native.tabs import tabs
        colours = tabs.sentinel_colours()
        text = json.dumps(json.loads((REPO_ROOT / "skin/TUI.json").read_text(encoding="utf-8")))
        named = dict(re.findall(r'"name": "Overlay Background Sentinel (\w+)".*?"image": "([^"]*)"', text))
        self.assertEqual(named, {view: f"sentinel_{colour}.png" for view, colour in colours.items()})
        self.assertEqual(sorted(path.name for path in (REPO_ROOT / "skin").glob("sentinel_*.png")), sorted({f"sentinel_{colour}.png" for colour in colours.values()}))
        for colour in set(colours.values()):
            with Image.open(REPO_ROOT / "skin" / f"sentinel_{colour}.png") as picture:
                self.assertEqual(picture.convert("RGB").getcolors(), [(25, tuple(bytes.fromhex(colour)))])

    def test_skin_format_keeps_string_tokens_verbatim(self):
        """skin-format.py writes strings back as read: a raw U+2713, \\" , \\\\, \\/ and \\u2713 inside strings round-trip byte-identical (the skin is ASCII on purpose)."""
        spec = importlib.util.spec_from_file_location("skin_format", REPO_ROOT / "scripts/skin-format.py")
        fmt = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(fmt)
        text = '{\n "k\\u2713": [\n  "a \u2713 \\" \\\\ \\/ \\u2713",\n  "b"\n ],\n "n": 1.0\n}\n'
        path = Path(self.tmp.name) / "sample.json"
        path.write_bytes(text.encode("utf-8"))
        fmt.format_file(path)
        self.assertEqual(path.read_bytes(), text.encode("utf-8"))
        out = []
        fmt.dump(fmt.loads(text), 0, out)
        self.assertEqual("".join(out) + "\n", text)

    def test_changed_definition_fails(self):
        target = self.skin / "defs_fx.json"
        text = target.read_text(encoding="utf-8")
        start = text.index('"key": "fxNativeBandLane"')
        marker = '"bounds": "'
        at = text.index(marker, start) + len(marker)
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generated", result.stdout)

    def test_changed_picture_fails(self):
        from PIL import Image
        picture = self.skin / "band_lane_tiles_9f.png"
        image = Image.open(picture).convert("RGBA")
        image.putpixel((0, 0), (1, 2, 3, 255))
        image.save(picture)
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("band_lane_tiles_9f.png", result.stdout)

    def test_changed_instance_fails(self):
        target = self.skin / "defs_fx.json"
        text = target.read_text(encoding="utf-8")
        start = text.index('"name": "Band lane 2 of 3"')
        at = text.index("Parameter ", start) + len("Parameter ")   # a handle: the generator spreads the bounds over the page itself
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Band lane 2", result.stdout)

    def test_mod_row_definition_is_generated(self):
        text = (self.skin / "defs_mod.json").read_text(encoding="utf-8")
        self.assertIn('"key": "modNativeRowNormal"', text)
        self.assertIn('"key": "modNative_action_76x56"', text)

    def test_changed_mod_row_definition_fails(self):
        target = self.skin / "defs_mod.json"
        text = target.read_text(encoding="utf-8")
        start = text.index('"key": "modNativeRowNormal"')
        at = text.index('"bounds": "', start) + len('"bounds": "')
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generated", result.stdout)

    def test_changed_mod_row_picture_fails(self):
        from PIL import Image
        picture = self.skin / "mod_action_edit.png"
        image = Image.open(picture).convert("RGBA")
        image.putpixel((0, 0), (1, 2, 3, 255))
        image.save(picture)
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("mod_action_edit.png", result.stdout)

    def test_changed_mod_row_instance_fails(self):
        for row in ("Mod Native Normal Row 2", "Mod Native Scroll Row 3"):
            skin = Path(self.tmp.name) / row.replace(" ", "_")
            shutil.copytree(self.skin, skin)
            target = skin / "TUI.json"
            text = target.read_text(encoding="utf-8")
            start = text.index(f'"name": "{row}"')
            at = text.index('"value": "Parameter ', start) + len('"value": "Parameter ')
            target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, row)
            self.assertIn(row, result.stdout)

    def test_macro_card_definitions_are_generated(self):
        text = (self.skin / "defs_macro.json").read_text(encoding="utf-8")
        self.assertIn('"key": "macroSubLevel"', text)
        self.assertIn('"key": "macroCard"', text)

    def test_changed_macro_card_definition_fails(self):
        target = self.skin / "defs_macro.json"
        text = target.read_text(encoding="utf-8")
        start = text.index('"key": "macroSubLevel"')
        at = text.index('"bounds": "', start) + len('"bounds": "')
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generated", result.stdout)

    def test_changed_macro_card_instance_fails(self):
        target = self.skin / "TUI.json"
        text = target.read_text(encoding="utf-8")
        start = text.index('"name": "Macro 3 Card"')
        at = text.index('"value": "Parameter ', start) + len('"value": "Parameter ')
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Macro 3 Card", result.stdout)

    def test_changed_panel_definition_fails(self):
        for key in ("nativePanelKeyline", "nativePanelFill"):
            skin = Path(self.tmp.name) / key
            shutil.copytree(self.skin, skin)
            target = skin / "defs_common.json"
            text = target.read_text(encoding="utf-8")
            at = text.index('"colour": "ff', text.index(f'"key": "{key}"')) + len('"colour": "ff')
            target.write_text(text[:at] + "0" + text[at + 1:], encoding="utf-8")
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, key)
            self.assertIn("generated", result.stdout)

    def test_level_definitions_are_generated(self):
        for name, key in (("defs_play.json", "playVerticalDial"), ("defs_play.json", "NativeActive playOscLevelDial"),
                          ("defs_play.json", "playSmoothReadout"), ("defs_osc.json", "NativeInactive oscNativeOutputDial_pan"),
                          ("defs_voice.json", "voiceNativeDial")):
            self.assertIn(f'"key": "{key}"', (self.skin / name).read_text(encoding="utf-8"))

    def test_changed_level_definition_fails(self):
        for name, key in (("defs_play.json", "playVerticalDial"), ("defs_play.json", "playSmoothDial"),
                          ("defs_osc.json", "oscNativeOutputDial_level"), ("defs_voice.json", "voiceNativeDial")):
            skin = Path(self.tmp.name) / key.replace(" ", "_")
            shutil.copytree(self.skin, skin)
            target = skin / name
            text = target.read_text(encoding="utf-8")
            at = text.index('"bounds": "', text.index(f'"key": "{key}"')) + len('"bounds": "')
            target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, key)
            self.assertIn("generated", result.stdout)

    def test_changed_level_strip_fails(self):
        from PIL import Image
        from components.native.rotary import rotary
        for name in (rotary.ring_name("BiPolar"), rotary.ring_name(disabled=True), rotary.pointer_name()):
            skin = Path(self.tmp.name) / name
            shutil.copytree(self.skin, skin)
            image = Image.open(skin / name).convert("RGBA")
            image.putpixel((0, 0), (1, 2, 3, 255))
            image.save(skin / name)
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn(name, result.stdout)

    def test_changed_smooth_instance_fails(self):
        for name in ("Play LFO Smooth", "Play LFO Smooth Off"):
            skin = Path(self.tmp.name) / name.replace(" ", "_")
            shutil.copytree(self.skin, skin)
            target = skin / "TUI.json"
            text = target.read_text(encoding="utf-8")
            start = text.index(f'"name": "{name}"')
            at = text.index('"value": "Parameter ', start) + len('"value": "Parameter ')
            target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn(name, result.stdout)

    def test_keyboard_definition_is_generated(self):
        self.assertIn('"key": "native keyboard overlay"', (self.skin / "defs_common.json").read_text(encoding="utf-8"))

    def test_changed_keyboard_definition_and_picture_fail(self):
        from PIL import Image
        target = self.skin / "defs_common.json"
        text = target.read_text(encoding="utf-8")
        at = text.index(host_params.parameter("kTextEditKey"), text.index('"key": "native keyboard overlay"')) + len("Parameter ")
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generated", result.stdout)
        shutil.rmtree(self.skin)
        shutil.copytree(REPO_ROOT / "skin", self.skin)
        picture = sorted(self.skin.glob("native_kbd_*.png"))[0]
        image = Image.open(picture).convert("RGBA")
        image.putpixel((0, 0), (1, 2, 3, 255))
        image.save(picture)
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(picture.name, result.stdout)

    def test_changed_keyboard_instance_fails(self):
        for name, marker in (("TUI.json", '"name": "Native Keyboard"'), ("defs_lfo.json", '"name": "Native Keyboard"')):
            skin = Path(self.tmp.name) / name
            shutil.copytree(self.skin, skin)
            target = skin / name
            text = target.read_text(encoding="utf-8")
            at = text.index(host_params.parameter("kTextEditContext"), text.index(marker)) + len("Parameter ")
            target.write_text(text[:at] + "x" + text[at + 1:], encoding="utf-8")
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn("Native Keyboard", result.stdout)

    def test_tune_definitions_are_generated(self):
        text = (self.skin / "defs_osc.json").read_text(encoding="utf-8")
        for key in ("oscNativeTune", "NativeInactive oscNativeTune", "NativeActive oscNativeTune", "oscNativeTuneField_144", "NativeInactive oscNativeTuneField_144"):
            self.assertIn(f'"key": "{key}"', text)

    def test_changed_tune_definition_and_pictures_fail(self):
        from PIL import Image
        target = self.skin / "defs_osc.json"
        text = target.read_text(encoding="utf-8")
        at = text.index('"bounds": "', text.index('"name": "tune_crs"')) + len('"bounds": "')
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generated", result.stdout)
        for name in ("tune_track_on_96x56_disabled.png", "name_value_inline_144x40_divider54_disabled.png"):
            skin = Path(self.tmp.name) / name
            shutil.copytree(REPO_ROOT / "skin", skin)
            image = Image.open(skin / name).convert("RGBA")
            image.putpixel((0, 0), (1, 2, 3, 255))
            image.save(skin / name)
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn(name, result.stdout)

    def test_fx_definitions_are_generated(self):
        text = (self.skin / "defs_fx.json").read_text(encoding="utf-8")
        for key in ("fxChainTile", "fxChainRow", "fxDialPillUni", "fxDialPillBi", "fxTogglePill", "fxPanelControls", "fxEffectPanel",
                    "fxChoiceDropdown", "fxChoiceDropdownTail"):
            self.assertIn(f'"key": "{key}"', text)
        for key in ("fxChainAddTile", "fxPanelRackDropdown"):
            self.assertIn(f'"key": "{key}"', text)

    def test_changed_fx_definition_fails(self):
        bounds, parameter = '"bounds": "', '"value": "Parameter '
        for key, marker in (("fxChainTile", bounds), ("fxChainRow", parameter), ("fxEffectPanel", parameter), ("fxPanelControls", parameter),
                            ("fxDialPillUni", bounds), ("fxTogglePill", bounds), ("fxChoiceDropdown", bounds), ("fxPanelRackDropdown", bounds),
                            ("fxChainAddTile", bounds)):
            skin = Path(self.tmp.name) / key
            shutil.copytree(self.skin, skin)
            target = skin / "defs_fx.json"
            text = target.read_text(encoding="utf-8")
            at = text.index(marker, text.index(f'"key": "{key}"')) + len(marker)
            target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, key)
            self.assertIn("generated", result.stdout)

    def test_changed_fx_instance_and_picture_fail(self):
        from PIL import Image
        for name in ("Chain row", "Effect panel"):
            skin = Path(self.tmp.name) / name.replace(" ", "_")
            shutil.copytree(self.skin, skin)
            target = skin / "defs_fx.json"
            text = target.read_text(encoding="utf-8")
            at = text.index('"bounds": "', text.index(f'"name": "{name}"')) + len('"bounds": "')
            target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn("defs_fx.json", result.stdout)   # both stand on the page the generator spreads the containers over
        for name in ("fx_tile_icons_34f.png", "fx_dropdown_104x40.png"):
            skin = Path(self.tmp.name) / name
            shutil.copytree(REPO_ROOT / "skin", skin)
            image = Image.open(skin / name).convert("RGBA")
            image.putpixel((0, 0), (1, 2, 3, 255))
            image.save(skin / name)
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn(name, result.stdout)


# The guard against drift between cells that should be equal: a row of a `*.skin_*` table of components/sizes.json holds ONLY what truly differs between members
# (definition name, size, title text, handle / alias names and binding ids, the skin file, a structural variant name or placement). Every look value (colours, text sizes, case, picture names,
# label boxes) comes from the builder, read from the tokens; a look that differs by design is a NAMED VARIANT in a `*_variants` table. The allowed row keys are listed here once per table.
ALLOWED_ROW_KEYS = {
    "selector.skin_list_cells": {"file", "variant", "width", "x", "y", "caption_text", "focus", "button", "button_id", "button_count", "inactive"},   # button: "cell" (the hit button covers the cell) or "self" (no hit button)
    "selector.skin_header_rows": {"file", "title_width", "title_kind", "route", "route_x", "targets", "slots"},   # slots: which cell stands where, its handles and views
    "button.skin_radio_rows": {"file", "texts", "icons", "joined", "size", "hit_twin", "pass_through", "columns", "led_layout", "disabled_twin", "caption", "tall", "switches"},
    "button.skin_label_cells": {"file", "variant"},
    "button.skin_faces": {"text", "icon", "size", "height", "top", "align", "frames", "active", "disabled", "colour"},   # the state pictures of hand-placed buttons, one row per file
    "fader.skin_level_faders": {"file", "height", "inactive"},
    "selector.skin_number_menu_cells": {"file", "width", "height", "caption_text", "inactive", "popup"},
    "name_value.skin_number_cells": {"file", "variant", "width", "height", "y", "box_width", "box_height", "inactive", "live_caption", "signed"},   # live_caption: the caption is a handle's value text
    "mod_row.skin_cells": {"file", "kind", "width", "off"},
    "name_value.skin_readout_lists": {"file", "height", "name", "rows", "inactive"},
    "panel.skin_block_cards": {"file", "size", "title", "framed", "ruled", "group"},
    "panel.skin_page_titles": {"file", "title"},
    "active_text.skin_cells": {"file", "text", "size", "inactive", "inverted", "ring_height"},
    "level.skin_labelled_dials": {"file", "variant", "polarity", "knob", "name", "value", "width", "inactive", "number_menu", "nameless"},   # the three rects are the layout of the cell
    "level.skin_state_pairs": {"file", "active", "active_focus", "coarse", "gate", "inactive", "name"},   # which twin is which, and its gate: structure
    "level.skin_pair_panels": {"file", "size", "cells", "untitled", "cell_width", "content_y", "handle", "title", "vertical", "title_rect", "title_font", "value_font", "value_gap", "name_font", "name_gap", "name_height", "title_width", "polarities"},
    "level.skin_osc_layers": {"file", "parameter", "rect", "noise_rect"},
    "level.skin_position_panels": {"file", "size", "polarity", "inset"},
    "level.skin_stacked_dials": {"file", "width", "polarity", "alternate_caption", "inactive"},
    "button.skin_action_cells": {"file", "variant", "text", "on_text", "size", "name", "handle", "focus", "show", "no_wheel", "button_id", "button_count",
                                 "passive", "proportional", "inactive", "icon", "header"},   # passive: an indicator
    "panel.skin_flat_shapes": {"file", "variant"},
    "panel.skin_picture_frames": {"file", "strip"},   # which mixer strip the frame belongs to
    "panel.skin_group_pages": {"file", "prefix", "gate", "gate_index", "caption_y", "rule_y", "groups"},   # gate_index: the value of the gate handle that shows the page, of how many (structure)
}
# Look keys that rows still hold (the dial cells): shrink this table, never grow it.
PENDING_LOOK_KEYS = {}
# Tables that are not row tables of cells: one look record each (named variants, one-off geometry).
LOOK_TABLES = {"name_value.skin_readout_list", "selector.skin_list_variants", "name_value.skin_number_variants", "selector.skin_number_menu", "selector.skin_header_row", "level.skin_strips", "level.skin_cells"}


class TestSkinTableGuard(unittest.TestCase):
    def test_skin_table_rows_hold_only_what_differs(self):
        import json
        sizes = json.loads((REPO_ROOT / "components/sizes.json").read_text(encoding="utf-8"))["sizes"]
        tables = {name: table for name, table in sizes.items() if ".skin_" in name and isinstance(table, dict) and name not in LOOK_TABLES and not name.endswith("_variants")}
        for name, table in tables.items():
            if not all(isinstance(row, dict) for row in table.values()):
                continue   # a plain value table (a width, a diameter), not a table of rows
            self.assertIn(name, ALLOWED_ROW_KEYS, f"{name}: a new skin table must list its allowed row keys in ALLOWED_ROW_KEYS")
            allowed = ALLOWED_ROW_KEYS[name] | PENDING_LOOK_KEYS.get(name, set())
            for key, row in table.items():
                if name == "button.skin_radio_rows" and "caption" in row:
                    self.assertIn(row["caption"], sizes["selector.skin_list_variants"])
                if name == "level.skin_labelled_dials" and "nameless" in row:
                    self.assertIs(row["nameless"], True)
                if name == "level.skin_position_panels":
                    self.assertEqual(len(row["inset"]), 2)
                    self.assertTrue(all(type(v) is int and 0 <= v < side / 2 for v, side in zip(row["inset"], row["size"])))
                self.assertEqual(set(row) - allowed, set(), f"{name}.{key}: row holds look data; it belongs in the builder or a named variant")

    def test_generated_colours_are_token_values(self):
        import json
        run("--skin-dir", str(REPO_ROOT / "skin"))   # makes sure the generator output exists
        module = _SYNC["module"]
        registry = json.loads(module.REGISTRY.read_text(encoding="utf-8"))
        tokens = json.loads((REPO_ROOT / "components/colors.json").read_text(encoding="utf-8"))["colors"]
        allowed = {"ff" + value[1:].lower() for value in tokens.values() if isinstance(value, str) and value.startswith("#") and len(value) == 7}
        alphas = {format(value, "02x") for value in json.loads((REPO_ROOT / "components/colors.json").read_text(encoding="utf-8"))["opacity"].values()}
        allowed |= {alpha + value[1:].lower() for value in tokens.values() if isinstance(value, str) and value.startswith("#") and len(value) == 7 for alpha in alphas}
        allowed |= {"0", "00000000"}

        def literals(node, found):
            if isinstance(node, tuple):   # an `Obj` is a list of (key, value) pairs
                if node[0] == "colour" and isinstance(node[1], str):
                    found.add(node[1])
                else:
                    literals(node[1], found)
            elif isinstance(node, list):
                for value in node:
                    literals(value, found)
            return found

        stray = {}
        for entry, _, built, _ in module.generated(registry, _SYNC["tmp"].name):
            for key, definition in built.items():
                bad = {value for value in literals(definition, set()) if value not in allowed}
                if bad:
                    stray[key] = sorted(bad)
        self.assertEqual(stray, PENDING_COLOUR_LITERALS, "a generated definition holds a colour that is no token value")


PENDING_COLOUR_LITERALS = {}


if __name__ == "__main__":
    unittest.main()
