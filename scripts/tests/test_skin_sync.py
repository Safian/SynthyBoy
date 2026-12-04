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
        picture = self.skin / "band_lane_move.png"
        image = Image.open(picture).convert("RGBA")
        image.putpixel((0, 0), (1, 2, 3, 255))
        image.save(picture)
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("band_lane_move.png", result.stdout)

    def test_changed_instance_fails(self):
        target = self.skin / "defs_fx.json"
        text = target.read_text(encoding="utf-8")
        start = text.index('"name": "Band lane 2"')
        at = text.index('"bounds": "', start) + len('"bounds": "')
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
        for name, key in (("defs_play.json", "compactNativeDial56"), ("defs_play.json", "NativeActive playOscLevel56"),
                          ("defs_play.json", "compactNativeSmoothReadout56"), ("defs_osc.json", "NativeInactive oscNativeDialBelow_pan"),
                          ("defs_voice.json", "voiceNativeStepLevel")):
            self.assertIn(f'"key": "{key}"', (self.skin / name).read_text(encoding="utf-8"))

    def test_changed_level_definition_fails(self):
        for name, key in (("defs_play.json", "compactNativeDial56"), ("defs_play.json", "compactNativeSmoothWithIndicator56"),
                          ("defs_osc.json", "oscNativeDialBelow_level"), ("defs_voice.json", "voiceNativeStepLevel")):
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
        for name in ("play_sub_pan_76.png", "play_sub_level_56_disabled.png"):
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
        for key in ("oscNativeTune", "NativeInactive oscNativeTune", "NativeActive oscNativeTune", "oscNativeTuneField_138", "NativeInactive oscNativeTuneField_138"):
            self.assertIn(f'"key": "{key}"', text)

    def test_changed_tune_definition_and_pictures_fail(self):
        from PIL import Image
        target = self.skin / "defs_osc.json"
        text = target.read_text(encoding="utf-8")
        at = text.index('"bounds": "', text.index('"name": "tune_sem_disabled"')) + len('"bounds": "')
        target.write_text(text[:at] + "9" + text[at:], encoding="utf-8")
        result = run("--skin-dir", str(self.skin))
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generated", result.stdout)
        for name in ("tune_track_on_196x56_disabled.png", "name_value_box_138x40_disabled.png"):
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
                    "fxChoiceDropdown"):
            self.assertIn(f'"key": "{key}"', text)
        # the openers that only exist to be copied are made by the builders but not written into the skin (T-296): only their per-title copies are
        for key in ("fxChainAddTile", "fxPanelRackDropdown"):
            self.assertNotIn(f'"key": "{key}"', text)
            self.assertIn(f'"key": "{key}__', text)

    def test_changed_fx_definition_fails(self):
        bounds, parameter = '"bounds": "', '"value": "Parameter '
        for key, marker in (("fxChainTile", bounds), ("fxChainRow", parameter), ("fxEffectPanel", parameter), ("fxPanelControls", parameter),
                            ("fxDialPillUni", bounds), ("fxTogglePill", bounds), ("fxChoiceDropdown", bounds), ("fxPanelRackDropdown__rack", bounds),
                            ("fxChainAddTile__add_effect", bounds)):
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
            self.assertIn(name, result.stdout)
        for name in ("fx_tile_icons_idle_17f.png", "fx_value_pill_112x36.png", "fx_dropdown_204x44.png"):
            skin = Path(self.tmp.name) / name
            shutil.copytree(REPO_ROOT / "skin", skin)
            image = Image.open(skin / name).convert("RGBA")
            image.putpixel((0, 0), (1, 2, 3, 255))
            image.save(skin / name)
            result = run("--skin-dir", str(skin))
            self.assertNotEqual(result.returncode, 0, name)
            self.assertIn(name, result.stdout)


if __name__ == "__main__":
    unittest.main()
