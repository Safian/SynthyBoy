"""Offline checks of the XL suite's evidence, layout and result accounting."""
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import json
import tempfile
import types
import unittest
from pathlib import Path
from unittest.mock import patch

from PIL import Image

from device import XL, Unavailable, navigate, parse_dump
from inventory import absolute_rect, inventory, locate
from run import Runner, cli, packaged_targets, snapshot_errors, snapshot_mode, validate_cases, visible_target


class DeviceFixture:
    def __init__(self):
        self.value = 0
        self.view = "play1"

    def params(self):
        return {"osc1.on": self.value, "unchanged": 2}

    def status(self):
        return {"view": self.view, "ui_depth": "0" if self.view == "play1" else "1", "state": "visible"}

    def gesture(self, *args):
        self.value ^= 1

    send_gesture = gesture

    def image(self):
        return Image.new("RGB", (1280, 800))

    def remote(self, command):
        assert command == "pidof MPC"
        return b"7"


class RunnerTest(unittest.TestCase):
    def test_key61_footer_arrow_identifies_the_bank_with_stale_status(self):
        dev = unittest.mock.Mock(footer_profile="k61")
        dev.status.side_effect = [
            {"view": view, "state": "visible"} for view in ("lfo9", "voice", "voice", "voice")
        ]
        cells = ["arrow", "key", "active", "key", "key", "key"]
        footer = {"footer_x": (107, 319, 532, 745, 958, 1172), "key_y": 770}
        layout = {"PROFILES": {"k61": footer}, "read_footer": lambda *_: cells}
        tabs = {"lfo9": {"group": 4}, "voice": {"group": 9}}
        with patch("device.screen_workflow", return_value=layout):
            self.assertEqual(navigate(dev, tabs, "voice")["view"], "voice")
        dev.send_gesture.assert_called_once_with(1172, 770)

    def test_full_catalogs_resolve_in_the_packaged_skin(self):
        here = Path(__file__).resolve().parent
        tabs, controls = inventory(here.parents[1] / "skin" / "TUI.json")
        catalogs = [case for path in sorted(here.glob("cases*.json"))
                    for case in json.loads(path.read_text())]
        self.assertTrue(any(c["view"] == "oscnoise" for c in catalogs))
        self.assertTrue(any(c["view"] != "oscnoise" for c in catalogs))
        self.assertEqual(validate_cases(catalogs, tabs, controls), [])

    def test_snapshot_requirements_and_unavailable_probe(self):
        self.assertIsNone(snapshot_mode({"steps": [{"op": "expect", "ocr": ["Osc A"]}]}))
        self.assertEqual(snapshot_mode({"steps": [{"op": "expect", "target": "osc1.on"}]}), "engine")
        self.assertEqual(snapshot_mode({"steps": [{"op": "expect", "vst": {"MOD_NAVIGATION": 1}}]}), "vst")
        self.assertEqual(snapshot_mode({"steps": [{"op": "expect", "display": {"TEXT_EDIT_TEXT": "wave|"}}]}), "display")
        self.assertEqual(snapshot_mode({"steps": [{"op": "tap", "control": ["left", "right"]}]}), "vst")
        device = unittest.mock.Mock()
        device.params.side_effect = Unavailable("probe missing")
        self.assertEqual(snapshot_errors(device, {"engine", "vst"}), {"engine": "probe missing", "vst": "probe missing"})
        device.snapshot.assert_not_called()
        device.gesture.assert_not_called()

    def test_dry_run_never_connects_and_project_testing_is_opt_in(self):
        tui = Path(__file__).resolve().parents[2] / "skin" / "TUI.json"
        common = ["run.py", "--suite", "full", "--tui", str(tui), "--dry-run", "--device", "xl"]
        case_id = "project.copy.save-reload"
        default = self.out / "no-fixtures"
        with patch("sys.argv", common + ["--out", str(default)]), patch("run.hardware_device") as hardware:
            self.assertEqual(cli(), 0)
            hardware.assert_not_called()
        plan = json.loads((default / "plan.json").read_text())
        self.assertIn(case_id, plan["skipped_cases"])
        self.assertNotIn(case_id, plan["case_ids"])

        chosen = self.out / "with-fixtures"
        project = ["--source-project", "Source Demo", "--fixture-project", "Main Demo", "--case-id", case_id]
        with patch("sys.argv", common + ["--out", str(chosen)] + project), patch("run.hardware_device") as hardware:
            self.assertEqual(cli(), 0)
            hardware.assert_not_called()
        self.assertEqual(json.loads((chosen / "plan.json").read_text())["case_ids"], [case_id])

    def test_conditional_controls_require_exact_paths_and_one_visible_variant(self):
        variants = [dict(self.control, id=f"osca/power{i}", gates=[f"IndexedEnabling/{i}/2/Parameter 17"])
                    for i in range(2)]
        paths = [control["id"] for control in variants]
        targets = packaged_targets(variants, "osca", paths, None)
        for i in range(2):
            self.assertIs(visible_target(targets, {17: float(i)}), variants[i])
        with self.assertRaises(ValueError):
            packaged_targets(variants, "osca", ["power0", "power1"], None)
        with self.assertRaises(Unavailable):
            visible_target(targets, {})
        with self.assertRaises(Unavailable):
            visible_target(targets * 2, {17: 1.0})

    def test_sub_proportional_dial_geometry_matches_native_pixel_coordinates(self):
        bounds = {"boundsType":"Proportional", "bounds":"0.16 0.03 0.68 0.6"}
        self.assertEqual(absolute_rect(bounds,(14,604,216,128)), (48,607,146,76))

    def test_dump_requires_complete_state_and_exact_parameter_manifest(self):
        payload = b"p 0 osc1.on 1\nv 0 0.8\nchunk 3\nabc\n"
        self.assertEqual(parse_dump(payload, ["osc1.on"]), {"engine": {"osc1.on": 1}, "vst": {0: .8}})
        for bad, keys in [(payload[:-2], ["osc1.on"]), (payload, ["osc1.on", "osc2.on"]),
                          (payload, ["osc2.on"]), (payload.replace(b"v 0", b"v 2"), ["osc1.on"])]:
            with self.assertRaises(Unavailable):
                parse_dump(bad, keys)

    def test_ocr_waits_for_expected_page_and_removed_text(self):
        observations = [[{"text": "BACK REMOVED"}], [{"text": "BACK ADD SOURCE"}]]
        with patch("run.recognise", side_effect=observations) as read, patch("device.time.sleep") as wait:
            result = {}
            self.runner.expect({"ocr": ["BACK", "ADD SOURCE"], "ocr_absent": ["REMOVED"]}, {}, result)
        self.assertEqual(read.call_count, 2)
        self.assertEqual(result["ocr"], "BACK ADD SOURCE")
        wait.assert_called_once()

    def test_tap_hold_is_sent_without_a_settling_wait_when_observed(self):
        with patch.object(self.dev, "send_gesture") as send, patch.object(self.dev, "gesture") as legacy:
            self.runner.step({"op": "tap", "x": 400, "y": 550, "hold": 650}, "hold", {}, {}, observed_next=True)
            send.assert_called_once_with(400, 550, hold=650)
            legacy.assert_not_called()

    def test_vst_expectation_requests_extended_dump(self):
        from unittest.mock import Mock
        self.dev.snapshot = Mock(return_value={"vst": {2944: .5}})
        result = {}
        self.runner.expect({"vst": {"2944": .5}}, {}, result)
        self.dev.snapshot.assert_called_once_with(vst=True)
        self.assertEqual(result["vst"], {"2944": .5})

    def test_named_vst_expectation_reads_current_host_index(self):
        from native_ui_params import MOD_NAVIGATION
        self.dev.snapshot = unittest.mock.Mock(return_value={"vst": {MOD_NAVIGATION: 1.0}})
        result = {}
        self.runner.expect({"vst": {"MOD_NAVIGATION": 1.0}}, {}, result)
        self.assertEqual(result["vst"], {"MOD_NAVIGATION": 1.0})

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.out = Path(self.temp.name)
        self.dev = DeviceFixture()
        self.control = {"view": "osca", "id": "osca/PANEL/Power", "type": "Button", "data": {},
                        "rect": (8, 128, 32, 24), "handles": {"handleName": "Parameter 2"}, "maps": {}, "actions": []}
        self.runner = Runner(types.SimpleNamespace(out=self.out, capture_overlay=False), {}, [self.control], self.dev)
        self.runner.pid = "7"
        def enter(view):
            self.dev.view = view
            return self.dev.status()
        self.runner.enter = enter

    def test_only_passes_a_witnessed_action_and_restore(self):
        case = {"id": "power", "view": "osca", "steps": [
            {"op": "snapshot", "name": "baseline"}, {"op": "tap", "control": "osca/PANEL/Power"},
            {"op": "expect", "target": "osc1.on", "change": "only"}], "restore": [
            {"op": "tap", "control": "osca/PANEL/Power", "if_changed": {"target": "osc1.on"}},
            {"op": "expect", "target": "*", "change": "restored"}]}
        self.runner.run_case(case)
        self.assertEqual(self.runner.results[-1]["status"], "PASS")
        self.assertEqual(self.runner.passed_controls, {"osca/PANEL/Power"})
        self.assertEqual(self.dev.params()["osc1.on"], 0)
        self.assertEqual(self.dev.status()["view"], "play1")
        self.assertTrue((self.out / "power.after.png").exists())

    def test_delayed_write_and_restore_are_witnessed(self):
        base = self.dev.params()
        changed = dict(base, **{"osc1.on": 1})
        with patch.object(self.dev, "params", side_effect=[base, base, changed, changed, changed, base]), patch("run.time.sleep"):
            self.runner.run_case({"id": "delayed", "view": "osca", "steps": [
                {"op": "snapshot"}, {"op": "tap", "control": "Power"},
                {"op": "expect", "target": "osc1.on", "change": "only"}], "restore": [
                {"op": "tap", "control": "Power", "if_changed": {"target": "osc1.on"}},
                {"op": "expect", "target": "*", "change": "restored"}]})
        self.assertEqual(self.runner.results[-1]["status"], "PASS")
        self.assertEqual(self.dev.value, 0)

    def test_unrelated_change_immediately_fails_write_and_restore(self):
        base = self.dev.params()
        bad = dict(base, unchanged=0)
        for mode, target in (("only", "osc1.on"), ("restored", "*")):
            with self.subTest(mode=mode), patch.object(self.dev, "params", return_value=bad) as read:
                with self.assertRaises(AssertionError):
                    self.runner.expect({"target": target, "change": mode}, {"baseline": base}, {}, {"osc1.on"})
                read.assert_called_once()

    def test_vst_expectation_waits_for_all_values_in_one_snapshot(self):
        with patch.object(self.dev, "snapshot", create=True, side_effect=[
                {"vst": {3233: 1, 3234: 0}}, {"vst": {3233: 0, 3234: 1}}]), patch("run.time.sleep"):
            self.runner.expect({"vst": {"3233": 0, "3234": 1}}, {}, {})

    def test_display_expectation_reads_text_without_ocr(self):
        from native_ui_params import TEXT_EDIT_TEXT

        result = {}
        with patch.object(self.dev, "snapshot", create=True, return_value={"display": {TEXT_EDIT_TEXT: "wave|"}}) as read:
            self.runner.expect({"display": {"TEXT_EDIT_TEXT": "wave|"}}, {}, result)
            read.assert_called_once_with(display=True)
        self.assertEqual(result["display"], {"TEXT_EDIT_TEXT": "wave|"})

    def test_unwitnessed_input_does_not_count_in_coverage(self):
        self.runner.run_case({"id": "unverified", "view": "osca", "steps": [{"op": "tap", "control": "Power"}],
                              "restore": [{"op": "tap", "control": "Power"}]})
        self.assertEqual(self.runner.results[-1]["status"], "NOT_RUN")
        self.assertFalse(self.runner.passed_controls)

    def test_failure_does_not_invert_an_already_restored_value(self):
        with patch.object(self.dev, "send_gesture"):
            self.runner.run_case({"id": "fail", "view": "osca", "steps": [
                {"op": "snapshot", "name": "baseline"}, {"op": "tap", "control": "Power"},
                {"op": "expect", "target": "osc1.on", "value": 1, "timeout": 0}],
                "restore": [{"op": "tap", "control": "Power", "if_changed": {"target": "osc1.on"}}]})
        self.assertEqual(self.runner.results[-1]["status"], "FAIL")
        self.assertEqual(self.dev.value, 0)
        self.assertTrue(self.runner.results[-1]["restore"][0]["already_restored"])

    def test_native_empty_body_is_a_failure_even_with_ocr_in_header(self):
        with patch("run.recognise", return_value=[{"text": "Osc", "conf": 99}]):
            with self.assertRaisesRegex(AssertionError, "empty oscillator editor body"):
                self.runner.quick_case("osca")

    def test_bounds_and_ambiguity(self):
        relative = {"boundsType": "Relative", "relativeBounds": "4, 24, parent.width - 4, parent.height - 24"}
        self.assertEqual(absolute_rect(relative, (100, 200, 100, 120)), (104, 224, 92, 72))
        with self.assertRaisesRegex(ValueError, "matches 2 controls"):
            locate([self.control, self.control], "osca", "Power")
        self.assertTrue(validate_cases([{"id": "bad", "view": "osca", "steps": [{"op": "tap", "control": "Missing"}]}],
                                       {"osca": {}}, [self.control]))

    def test_drm_premultiplied_composite(self):
        primary = Image.new("RGB", (2, 1), (20, 40, 80))
        overlay = Image.new("RGBA", (2, 1), (0, 0, 0, 0))
        overlay.putpixel((1, 0), (100, 0, 0, 128))
        self.assertEqual(list(XL.compose(primary, overlay).getdata()), [(20, 40, 80), (110, 20, 40)])


if __name__ == "__main__":
    unittest.main()
