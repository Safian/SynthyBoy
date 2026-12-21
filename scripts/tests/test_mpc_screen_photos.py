# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Regression checks for verified reference photos and the UI closure check."""

from contextlib import ExitStack, redirect_stderr, redirect_stdout
import importlib.util
import io
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import screen_capture as capture
import screen_freshness as freshness


PLAY = {"name": "play", "title": "Play", "status": "Existing photo", "capture_view": "play1", "skin_tabs": "Play"}
FX = {"name": "fx", "title": "FX", "status": "Existing photo", "capture_view": "fx", "skin_tabs": "FX"}
UI = "ab" * 32
BUILD = ("cd" * 20, "ef" * 32, False)
VISIBLE = {"state": "visible", "view": "play1", "dimmed": "no", "qlink_panel": "no",
           "list": "closed", "choice_list_open": "0", "ui_depth": "0"}


class Command(unittest.TestCase):
    def test_capture_is_canonical_unless_temp_is_requested(self):
        path = freshness.ROOT / ".agents/skills/mpc-open-screen/mpc-screen.py"
        spec = importlib.util.spec_from_file_location("mpc_screen_command", path)
        command = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(command)
        with patch.object(capture, "capture") as run:
            self.assertEqual(command.main(["capture", "Play"]), 0)
            self.assertEqual(run.call_args.args[1:4], ("k61", "Play", False))
            self.assertEqual(command.main(["--device", "xl", "capture", "Play", "--temp"]), 0)
            self.assertEqual(run.call_args.args[1:4], ("xl", "Play", True))


    def test_lfo_play_and_edit_rows_are_told_apart_by_the_plugin_status(self):
        rows = {r["name"]: r for r in freshness.read_catalog()["screens"]}
        for name, shown, other in (("lfo", "no", "yes"), ("lfo_shape_editor", "yes", "no")):
            with self.subTest(name=name):
                visible = {**VISIBLE, "view": "lfo1", "page_top": "0", "lfo_edit": shown, "lfo_mod": "no"}
                capture.check_view(visible, rows[name])
                with self.assertRaises(ValueError):
                    capture.check_view({**visible, "lfo_edit": other}, rows[name])
        visible = {**VISIBLE, "view": "lfo1", "page_top": "0", "lfo_edit": "yes", "lfo_mod": "yes"}   # a selected point: the editor shows MODULATION
        capture.check_view(visible, rows["lfo_point_modulation"])
        with self.assertRaises(ValueError):
            capture.check_view({**visible, "lfo_mod": "no"}, rows["lfo_point_modulation"])

    def test_macro_drawer_capture_requires_the_page_owned_list(self):
        rows = {r["name"]: r for r in freshness.read_catalog()["screens"]}
        for name in ("macro_target_groups", "macro_target_parameters"):
            row = rows[name]
            with self.subTest(name=name):
                self.assertEqual(row["capture_view"], "macros")
                self.assertEqual(row["page_top"], 51)
                self.assertTrue(row["confirm_photo"])
                visible = {**VISIBLE, "view": "macros", "page_top": "51", "list": "open"}
                capture.check_view(visible, row)
                for wrong in ({"list": "closed"}, {"choice_list_open": "1"}, {"page_top": "50"},
                              {"view": "mod"}, {"dimmed": "yes"}):
                    with self.assertRaises(ValueError):
                        capture.check_view({**visible, **wrong}, row)
        for name, top in (("macros", 0), ("macro_targets", 50), ("macro_rename", 52)):
            row = rows[name]
            visible = {**VISIBLE, "view": "macros", "page_top": str(top)}
            capture.check_view(visible, row)
            with self.assertRaises(ValueError):
                capture.check_view({**visible, "list": "open"}, row)

    def test_macro_reference_pages_render_numbered_images_from_supplied_frames(self):
        rows = freshness.read_catalog()["screens"]
        reference = freshness.ROOT / "docs/usermanual/controls"
        counts = {"macros": 3, "macro_targets": 7, "macro_target_groups": 3,
                  "macro_target_parameters": 4, "macro_rename": 9}
        jpeg = capture.encode_screen(Image.new("RGB", (1280, 800)), Path("macro.jpg"))
        for name, count in counts.items():
            with self.subTest(name=name):
                outputs = capture.control_outputs(rows, name, jpeg)
                key = name.replace("_", "-")
                article = outputs[reference / f"{key}.md"].decode()
                self.assertIn(f"](images/{key}.jpg)", article)
                self.assertEqual(re.findall(r"^### (\d+)\. .+$", article, re.MULTILINE),
                                 [str(number) for number in range(1, count + 1)])
                with Image.open(io.BytesIO(outputs[reference / "images" / f"{key}.jpg"])) as plate:
                    self.assertEqual(plate.size, (1280, 800))

    def test_drawer_receipt_must_match_catalogued_list_state(self):
        row = {"name": "macro_target_groups", "capture_view": "macros", "page_top": 51, "list_open": True}
        photo = b"fixture"
        row["capture"] = {"version": freshness.CAPTURE_VERSION, "device": "k61", "screen": row["name"],
                          "view": "macros", "page_top": 51, "source": BUILD[0], "receipt": "ab" * 16,
                          "package_sha256": BUILD[1], "ui_sha256": UI, "photo_sha256": freshness.digest(photo)}
        self.assertFalse(freshness.verified_capture(row, UI, photo))
        row["capture"]["list_open"] = True
        self.assertTrue(freshness.verified_capture(row, UI, photo))

    def test_play_preparator_uses_the_captured_frame_for_all_three_panels(self):
        rows = freshness.read_catalog()["screens"]
        reference = freshness.ROOT / "docs/usermanual/controls"
        frame = Image.new("RGB", (1280, 800))
        panels = {
            "play-oscillator.jpg": ((429, 623), (128, 32, 32), (11, 21)),
            "play-envelope.jpg": ((407, 623), (32, 128, 32), (378, 24)),
            "play-lfo.jpg": ((417, 623), (32, 32, 128), (391, 24)),
        }
        draw = ImageDraw.Draw(frame)
        for index, (_, colour, _) in enumerate(panels.values()):
            draw.rectangle((430 * index, 0, 430 * (index + 1) - 1, 799), fill=colour)
        jpeg = capture.encode_screen(frame, Path("play.jpg"))

        outputs = capture.control_outputs(rows, "play", jpeg)
        derived = {path.name for path in outputs if path.suffix == ".jpg" and path.name.startswith("play-")}
        self.assertEqual(derived, panels.keys() | {"play-noise.jpg"})
        self.assertNotIn(reference / "play.md", outputs)
        for filename, (size, colour, (x, y)) in panels.items():
            with self.subTest(panel=filename), Image.open(io.BytesIO(outputs[reference / "images" / filename])) as panel:
                self.assertEqual(panel.size, size)
                self.assertTrue(all(abs(a - b) <= 3 for a, b in zip(panel.getpixel((120, 330)), colour)))
                self.assertTrue(any(r > 160 and g > 120 and b < 100
                                    for r, g, b in panel.crop((x - 10, y - 10, x + 10, y + 10)).getdata()))

        other = capture.control_outputs(rows, "macros", jpeg)
        self.assertFalse(any(path.name in panels for path in other))


    def test_pending_photo_does_not_render_until_verified_frame_is_supplied(self):
        path = freshness.ROOT / "scripts/build-control-reference.py"
        spec = importlib.util.spec_from_file_location("pending_reference", path)
        renderer = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(renderer)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            chapter = root / "en/oscillators.md"
            chapter.parent.mkdir()
            chapter.write_text("# Oscillators\n[Sample](../controls/sample.md)\n[Grain](../controls/grain.md)\n")
            reference = root / "controls"
            reference.mkdir()
            source = reference / "controls.json"
            screens = [{"id": name, "title": name.title(), "chapter": "oscillators", "image": name,
                        "controls": [["pitch", "Root", "Sets the source root.", 100, 100]]}
                       for name in ("sample", "grain")]
            source.write_text(json.dumps({"screens": screens}))
            rows = [{"name": name, "status": "Hardware capture pending", "pending": True}
                    for name in ("sample", "grain")]
            with patch.multiple(renderer, MANUAL=root, REFERENCE=reference, SOURCE=source):
                data = renderer.read_data(rows)
                outputs = renderer.render(*data)
                self.assertIn(b"Hardware photograph pending", outputs[reference / "sample.md"])
                self.assertFalse(any(path.suffix == ".jpg" for path in outputs))
                self.assertIn(b"Hardware photo pending", outputs[reference / "README.md"])
                jpeg = capture.encode_screen(Image.new("RGB", (1280, 800)), Path("sample.jpg"))
                data = renderer.read_data(rows, ("sample",))
                outputs = renderer.render(*data, {"sample": jpeg})
                self.assertIn(reference / "images/sample.jpg", outputs)
                self.assertNotIn(reference / "images/grain.jpg", outputs)
                self.assertIn(b"Hardware photograph pending", outputs[reference / "grain.md"])
                self.assertIn(b'](../../screens/sample.jpg)](sample.md)', outputs[reference / "README.md"])
                self.assertNotIn(b'](../../screens/grain.jpg)](grain.md)', outputs[reference / "README.md"])
                rows[0].pop("pending")
                with patch.object(renderer, "screen_path", return_value=root / "missing.jpg"):
                    with self.assertRaisesRegex(ValueError, "missing canonical photo"):
                        renderer.read_data(rows)


class FakeCapture(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        temp = Path(stack.enter_context(tempfile.TemporaryDirectory()))
        self.repo = temp / "repo"
        self.path = self.repo / "docs/screens/play.jpg"
        self.path.parent.mkdir(parents=True)
        self.original = b"old"
        self.path.write_bytes(self.original)
        self.catalog = self.repo / "scripts/screen-catalog.json"
        self.catalog.parent.mkdir()
        self.old_catalog = json.dumps({"screens": [PLAY]}).encode()
        self.catalog.write_bytes(self.old_catalog)
        self.manual = self.repo / "docs/numbered.jpg"
        self.tools = temp / "tools"
        self.tools.mkdir()
        self.scratch = temp / "scratch"
        self.scratch.mkdir()
        stack.enter_context(patch.multiple(capture, ROOT=self.repo, CATALOG=self.catalog))
        stack.enter_context(patch.object(capture, "read_catalog", lambda: json.loads(self.catalog.read_bytes())))
        stack.enter_context(patch.object(capture, "screen_path", lambda name: self.path))
        stack.enter_context(patch.object(capture, "build_inputs", return_value={"screens": {"play": UI}, "photos": {"play": UI}}))
        self.proof = stack.enter_context(patch.object(capture, "installed_build", return_value=BUILD))
        self.render = stack.enter_context(patch.object(capture, "control_outputs", return_value={self.manual: b"new plate"}))
        self.device = Mock()
        self.device.status_fields.return_value = VISIBLE
        self.device.status.return_value = ("visible", "play1")

        def photo(out, allow_fallback=True):
            path = Path(out + ".png")
            Image.new("RGB", (1280, 800), "#135780").save(path)
            return str(path), "overlay composed (35.0 % of it opaque)"

        self.device.photo.side_effect = photo

    def capture(self, temp=False):
        with redirect_stdout(io.StringIO()):
            capture.capture(self.device, "xl", "Play", temp, self.tools, self.scratch, Mock(), Mock())

    def assert_original(self):
        self.assertEqual(self.original, self.path.read_bytes())
        self.assertEqual(self.old_catalog, self.catalog.read_bytes())
        self.assertFalse(self.manual.exists())

    def test_publish_drawer_records_open_list_and_refreshes_reference(self):
        row = {**PLAY, "page_top": 51, "list_open": True, "confirm_photo": True, "pending": True}
        self.catalog.write_text(json.dumps({"screens": [row]}))
        capture.publish(row, Image.new("RGB", (1280, 800)), "k61", BUILD, UI)
        updated = json.loads(self.catalog.read_bytes())["screens"][0]
        self.assertTrue(updated["capture"]["list_open"])
        self.assertNotIn("pending", updated)
        self.assertTrue(freshness.verified_capture(updated, UI, self.path.read_bytes()))

    def test_default_photo_updates_the_canonical_files(self):
        self.capture()
        row = json.loads(self.catalog.read_bytes())["screens"][0]
        self.assertTrue(freshness.verified_capture(row, UI, self.path.read_bytes()))
        self.assertEqual(row["capture"]["package_sha256"], BUILD[1])
        self.assertEqual(self.manual.read_bytes(), b"new plate")
        self.assertEqual(self.proof.call_count, 2)
        self.assertFalse(self.device.photo.call_args.kwargs["allow_fallback"])
        self.assertFalse(any(self.tools.iterdir()))
        self.assertFalse(any(self.scratch.iterdir()))

    def test_publish_clears_pending_only_after_success(self):
        row = {**PLAY, "pending": True}
        self.catalog.write_text(json.dumps({"screens": [row]}))
        self.path.unlink()
        with patch.object(capture, "control_outputs", side_effect=ValueError("marker review")):
            with self.assertRaisesRegex(ValueError, "marker review"):
                capture.publish(row, Image.new("RGB", (1280, 800)), "xl", BUILD, UI)
        self.assertTrue(json.loads(self.catalog.read_bytes())["screens"][0]["pending"])
        self.assertFalse(self.path.exists())
        capture.publish(row, Image.new("RGB", (1280, 800)), "xl", BUILD, UI)
        updated = json.loads(self.catalog.read_bytes())["screens"][0]
        self.assertNotIn("pending", updated)
        self.assertTrue(freshness.verified_capture(updated, UI, self.path.read_bytes()))

    def test_temp_mode_leaves_the_repository_and_provenance_alone(self):
        self.capture(temp=True)
        self.assert_original()
        self.proof.assert_not_called()
        self.render.assert_not_called()
        self.assertEqual(len(list(self.scratch.glob("*/play.png"))), 1)

    def test_status_changes_or_host_only_frame_cannot_replace_the_photo(self):
        self.device.status_fields.side_effect = [VISIBLE, {**VISIBLE, "dimmed": "yes"}]
        with self.assertRaisesRegex(ValueError, "Wake"):
            self.capture()
        self.assert_original()
        self.device.status_fields.side_effect = None
        self.device.photo.side_effect = None
        self.device.photo.return_value = "host.png", "overlay plane not available"
        with self.assertRaisesRegex(ValueError, "Cannot save"):
            self.capture()
        self.assert_original()

    def test_changed_package_or_failed_renderer_leaves_the_previous_photo(self):
        self.proof.side_effect = [BUILD, (BUILD[0], UI, False)]
        with self.assertRaisesRegex(ValueError, "changed during capture"):
            self.capture()
        self.assert_original()
        self.proof.side_effect = None
        self.render.side_effect = ValueError("numbered reference")
        with self.assertRaisesRegex(ValueError, "numbered reference"):
            self.capture()
        self.assert_original()

    def test_legitimate_baked_oscillator_frame_can_be_saved(self):
        photo = self.device.photo.side_effect

        def host_frame(out, allow_fallback=True):
            path, _ = photo(out, allow_fallback)
            return path, "overlay plane not available: the picture is the host alone"

        self.device.photo.side_effect = host_frame
        for view in ("osca", "oscnoise"):
            with self.subTest(view=view):
                row = {**PLAY, "capture_view": view}
                self.catalog.write_text(json.dumps({"screens": [row]}))
                self.path.write_bytes(self.original)
                self.device.status_fields.return_value = {
                    **VISIBLE, "view": view, "rest_phase": "resting", "rest_buffers": "2"
                }
                self.capture()
                self.assertNotEqual(self.original, self.path.read_bytes())

    def test_native_detail_requires_a_readable_transparent_plane_and_host_sentinel(self):
        row = {"host_draws_screen": True}
        host = {"host_background": "on (sentinel read)"}
        transparent = "overlay plane is transparent: the picture is the host alone"
        missing = "overlay plane not available: the picture is the host alone"
        self.assertTrue(capture.complete_frame(row, transparent, host, host))
        self.assertFalse(capture.complete_frame(row, missing, host, host))
        self.assertFalse(capture.complete_frame(row, transparent, host, {}))
        self.assertFalse(capture.complete_frame({}, transparent, host, host))

    def test_publish_restores_existing_files_when_a_write_fails(self):
        atomic_write = capture.atomic_write

        def write(path, data):
            if path == self.manual:
                raise OSError("manual write")
            return atomic_write(path, data)

        with patch.object(capture, "atomic_write", side_effect=write):
            with self.assertRaisesRegex(OSError, "manual write"):
                self.capture()
        self.assert_original()
        self.assertFalse(any(self.tools.iterdir()))


class Freshness(unittest.TestCase):
    def setUp(self):
        stack = ExitStack()
        self.addCleanup(stack.close)
        self.repo = Path(stack.enter_context(tempfile.TemporaryDirectory()))
        stack.enter_context(patch.object(freshness, "ROOT", self.repo))
        self.git("init", "-q")
        self.git("config", "user.email", "test@example.invalid")
        self.git("config", "user.name", "Test")
        self.rows = [dict(PLAY), dict(FX)]
        self.write(freshness.CATALOG, json.dumps({"screens": self.rows}))
        self.tabs = [
            {"tabName": "Play", "fnKeyIndex": 0, "fnKeySubIndex": 0, "type": "play_dial"},
            {"tabName": "FX", "fnKeyIndex": 1, "fnKeySubIndex": 0, "type": "fx_dial"},
        ]
        self.write_tui()
        self.write("skin/defs.json", json.dumps({"componentDefinitions": {
            "localComponentDefinitions": [
                {"key": "play_dial", "value": {"image": "play_dial.png"}},
                {"key": "fx_dial", "value": {"image": "fx_dial.png"}},
            ]}}))
        self.write("skin/play_dial.png", "old art")
        self.write("skin/fx_dial.png", "old FX art")
        self.write("docs/screens/play.jpg", "old play")
        self.write("docs/screens/fx.jpg", "old fx")
        self.write("skin/Q-Links.json", json.dumps({"Screen Mode Q-Links": {"map": [
            {"Tab": 1, "SubTab": 1, "Q-Links": {"Q-Link 1": 10}},
            {"Tab": 2, "SubTab": 1, "Q-Links": {"Q-Link 1": 20}},
        ]}}))
        self.git("add", ".")
        self.git("commit", "-qm", "base")

    def git(self, *args):
        return subprocess.check_output(["git", "-C", str(self.repo), *args], text=True).strip()

    def write(self, name, data):
        path = self.repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(data)

    def write_tui(self, indent=None):
        self.write("skin/TUI.json", json.dumps({"pageData": {
            "tabs": self.tabs, "componentDefinitions": {"importFiles": ["defs.json"]}}}, indent=indent))

    def status(self):
        output = io.StringIO()
        with redirect_stderr(output), redirect_stdout(output):
            code = freshness.check("HEAD")
        return code, output.getvalue()

    def stamp(self, name, package=BUILD[1], receipt="14" * 16):
        row = next(item for item in self.rows if item["name"] == name)
        row["capture"] = {"version": freshness.CAPTURE_VERSION, "device": "xl", "screen": name,
                          "view": row["capture_view"], "page_top": 0, "source": BUILD[0],
                          "receipt": receipt, "package_sha256": package,
                          "ui_sha256": freshness.build_inputs()["photos"][name],
                          "photo_sha256": freshness.digest((self.repo / f"docs/screens/{name}.jpg").read_bytes())}
        self.write(freshness.CATALOG, json.dumps({"screens": self.rows}))

    def test_pending_screen_is_required_even_after_registration_commit(self):
        self.rows[0]["pending"] = True
        self.write(freshness.CATALOG, json.dumps({"screens": self.rows}))
        (self.repo / "docs/screens/play.jpg").unlink()
        self.git("add", ".")
        self.git("commit", "-qm", "register pending capture")
        self.assertEqual(self.status()[0], 1)
        self.assertIn("required for: play", self.status()[1])
        self.rows[0].pop("pending")
        self.write("docs/screens/play.jpg", "verified hardware image")
        self.stamp("play")
        self.assertEqual(self.status()[0], 0)

    def test_play_change_rejects_old_play_photo_even_with_new_metadata(self):
        self.tabs[0]["caption"] = "Retrig"
        self.write_tui()
        (self.repo / "docs/screens/play.jpg").touch()
        self.stamp("play")
        code, message = self.status()
        self.assertEqual(code, 1)
        self.assertIn("required for: play\n", message)
        self.write("docs/screens/play.jpg", "verified hardware image")
        self.stamp("play")
        self.assertEqual(self.status()[0], 0)
        self.tabs[0]["caption"] = "later edit"
        self.write_tui()
        self.assertEqual(self.status()[0], 1)

    def test_identical_pixels_need_a_new_verified_package_and_capture_receipt(self):
        self.stamp("play")
        self.git("add", ".")
        self.git("commit", "-qm", "verified prior photo")
        self.tabs[0]["caption"] = "visible only in a different state"
        self.write_tui()
        self.stamp("play", receipt="98" * 16)
        self.assertEqual(self.status()[0], 1)
        self.stamp("play", package="12" * 32, receipt="98" * 16)
        self.assertEqual(self.status()[0], 0)

    def test_css_like_document_and_json_layout_formatting_are_irrelevant(self):
        self.write_tui(indent=4)
        self.write("docs/readme.md", "notes")
        self.write("shell-mpc/overlay/tests/test_display.cpp", "a test")
        self.write("core/dsp.cpp", "DSP only")
        self.assertEqual(self.status()[0], 0)

    def test_photo_scope_keeps_package_checks_strict(self):
        self.tabs.append({"tabName": "Macros", "fnKeyIndex": 2, "fnKeySubIndex": 0})
        self.write_tui()
        self.rows.append(dict(PLAY, name="macros", skin_tabs="Macros"))
        self.write(freshness.CATALOG, json.dumps({"screens": self.rows}))
        path = "components/sizes.json"
        self.write(path, json.dumps({"sizes": {"macro_card.width": 100}}))
        before = freshness.build_inputs()
        self.write(path, json.dumps({"sizes": {"macro_card.width": 110}}))
        after = freshness.build_inputs()
        self.assertNotEqual(before["screens"]["play"], after["screens"]["play"])
        self.assertEqual([key for key, value in before["photos"].items()
                          if after["photos"][key] != value], ["macros"])
        self.write(path, json.dumps({"sizes": {"macro_card.width": 110, "shared": 5}}))
        shared = freshness.build_inputs()["photos"]
        self.assertTrue(all(shared[k] != after["photos"][k] for k in shared))
        sizes = {"sizes": {"shared": {"ref": "macro_card.width"}, "macro_card.width": 110}}
        self.assertEqual(freshness.size_inputs(sizes, {"Play"}), sizes)

    def test_voice_text_excludes_only_its_own_function(self):
        path = "shell-mpc/synthyboy_mpc_param_text.inc"
        body = b"static VstIntPtr voiceParamText (int field)\n{\n    return 1;\n}\n\n"
        shared = b"static int sharedText();\n"
        self.assertEqual(freshness.photo_source(path, body + shared, {"FX"}), shared)
        self.assertEqual(freshness.photo_source(path, body + shared, {"Voice"}), body + shared)

    def test_asset_and_qlink_changes_report_only_affected_screens(self):
        self.write("skin/play_dial.png", "new art")
        self.assertIn("required for: play\n", self.status()[1])
        table = self.repo / "skin/Q-Links.json"
        data = json.loads(table.read_text())
        data["Screen Mode Q-Links"]["map"][1]["Q-Links"]["Q-Link 1"] = 21
        table.write_text(json.dumps(data))
        self.assertIn("required for: play, fx\n", self.status()[1])

    def test_package_stamp_keeps_installed_payload_checksums_and_checks_source_changes(self):
        inputs = freshness.build_inputs()
        self.assertFalse(inputs["dirty_ui"])
        payload = {"Plugin Skins/TUI.json": "native", "Content/colors.json": "colors",
                   "Content/sizes.json": "sizes", "version.xml": "firmware version",
                   "VST/synthyboy-arm64.so": "plugin", "VST/synthyboy-overlay-gpu-arm64": "helper"}
        for path, data in payload.items():
            self.write("package/" + path, data)
        package = self.repo / "package"
        freshness.stamp_package(package, inputs)
        proof = json.loads((package / freshness.PACKAGE_PROOF).read_bytes())
        self.assertEqual(proof["screens"], inputs["screens"])
        self.assertEqual(proof["binaries"]["arm64"]["VST/synthyboy-arm64.so"], freshness.digest(b"plugin"))
        self.tabs[0]["caption"] = "new layout"
        self.write_tui()
        self.assertTrue(freshness.build_inputs()["dirty_ui"])
        with self.assertRaisesRegex(ValueError, "changed during"):
            freshness.stamp_package(package, inputs)


    def test_shared_runtime_and_new_uncatalogued_tab_fail(self):
        self.write("shell-mpc/overlay/draw.h", "new shared visual behavior")
        self.tabs.append({"tabName": "New page", "fnKeyIndex": 2, "fnKeySubIndex": 0})
        self.write_tui()
        code, message = self.status()
        self.assertEqual(code, 1)
        self.assertIn("required for: play, fx\n", message)
        self.assertIn("tabs: New page\n", message)


if __name__ == "__main__":
    unittest.main()
