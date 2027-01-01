# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import argparse
import gzip
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

from PIL import Image

from device import Key61, Unavailable, XL, dismiss_fx_menu, navigate
from inventory import VIEW_IDS
from shard import MODELS, add_shard, hardware_device, selected


class ShardTest(unittest.TestCase):
    def shard(self, args):
        parser = argparse.ArgumentParser()
        add_shard(parser)
        return selected(parser.parse_args(args), parser)

    def test_disjoint_defaults_cover_all_views(self):
        xl = self.shard(["--device","xl"])
        key = self.shard(["--device","key61"])
        self.assertEqual(key, ["oscnoise"])
        self.assertFalse(set(xl) & set(key))
        self.assertEqual(set(xl + key), set(VIEW_IDS.values()))
        self.assertIs(MODELS["xl"].adapter, XL)
        self.assertIs(MODELS["key61"].adapter, Key61)
        self.assertNotEqual(MODELS["xl"].elf_machine, MODELS["key61"].elf_machine)

    def test_selection_and_exclusion(self):
        self.assertEqual(self.shard(["--view","fx","--view","mixer","--exclude-view","fx"]), ["mixer"])

    def test_one_run_can_include_every_view_on_either_device(self):
        for model in MODELS:
            with self.subTest(model=model):
                self.assertEqual(self.shard(["--device", model, "--all-views"]), list(VIEW_IDS.values()))

    def test_hardware_uses_the_shared_device_settings_and_standard_helpers(self):
        args = SimpleNamespace(device="key61", host=None, tool_dir=None, drm_card=3)
        settings = SimpleNamespace(returncode=0, stdout="root@mpc-test\n")
        with patch("shard.subprocess.run", return_value=settings) as config:
            device = hardware_device(args, argparse.ArgumentParser())
        self.assertEqual(config.call_args.args[0][-1], "MPC_K61_HOST")
        self.assertEqual(device.host, "root@mpc-test")
        self.assertEqual(device.card, 3)
        self.assertFalse(device.auto_card)
        self.assertEqual(device.touch, "/tmp/mtouch")
        self.assertEqual(device.plane_grab, "/tmp/pgrab")

    def test_key61_finds_the_live_card_and_honours_a_forced_card(self):
        device = Key61("mpc")
        device.remote = Mock(side_effect=[gzip.compress(b""), gzip.compress(b"frame"), gzip.compress(b"")])
        with patch.object(device, "decode", return_value=Image.new("RGB", (1, 1))) as decode:
            device.image()
            decode.assert_called_once_with(b"frame")
        self.assertEqual(device.card, 0)
        device.auto_card = False
        with self.assertRaises(Unavailable):
            device.image()
        self.assertEqual(device.remote.call_count, 3)

    def test_explicit_host_bypasses_local_configuration(self):
        args = SimpleNamespace(device="xl", host="root@my-mpc", tool_dir="/tmp/my-tools", drm_card=None)
        with patch("shard.subprocess.run") as config:
            device = hardware_device(args, argparse.ArgumentParser())
        config.assert_not_called()
        self.assertEqual(device.grab, "/tmp/my-tools/drmgrab")

    def test_key61_waits_for_transient_view_and_confirms_target(self):
        device = Mock(spec=Key61)
        device.footer_profile = "k61"
        image = Image.new("RGB", (1280, 800))
        image.putpixel((319, 742), (211, 17, 69))
        device.image.return_value = image
        views = iter(["osca", "osca", "osca", "oscnoise", "osca", "oscnoise", "oscnoise"])
        device.status.side_effect = lambda: {"state":"visible", "view":next(views)}
        with patch("device.time.sleep") as sleep:
            state = navigate(device, {"osca": {"group": 1}, "oscnoise": {"group": 1}}, "oscnoise")
        self.assertEqual(state["view"], "oscnoise")
        device.send_gesture.assert_called_once_with(319, 770)
        self.assertEqual(sleep.call_count, 4)   # two reads of the old page, then a stale one: the page counts only when two reads agree

    def test_dimmed_xl_footer_wakes_only_a_confirmed_function_key(self):
        device = Mock(spec=XL)
        device.footer_profile = "xl"
        dim = Image.new("RGB", (1280, 800))
        dim.putpixel((107, 742), (76, 11, 25))
        lit = dim.copy()
        lit.putpixel((107, 742), (211, 17, 69))
        lit.putpixel((319, 742), (36, 36, 40))
        device.image.side_effect = [dim, lit]
        device.status.side_effect = [{"state": "visible", "view": view} for view in ("play1",) * 4 + ("osca",) * 3]
        with patch("device.time.sleep"):
            navigate(device, {"play1": {"group": 0}, "osca": {"group": 1}}, "osca")
        self.assertEqual([entry.args for entry in device.send_gesture.call_args_list], [(107, 770), (319, 770)])

    def test_modal_recognition_rejects_unknown_header(self):
        device = Mock()
        image = Image.new("RGB", (1280,800))
        with patch("device.footer_labels", return_value={}), patch("device.recognise", return_value=[{"text":"OTHER"}]):
            self.assertFalse(dismiss_fx_menu(device, image))
        device.send_gesture.assert_not_called()

    def test_modal_close_requires_editor_footer(self):
        device = Mock()
        image = Image.new("RGB", (1280,800))
        words = [{"text":s} for s in ("FX","ADD","EFFECT")]
        with patch("device.footer_labels", return_value={}), patch("device.recognise", return_value=words), patch("device.time.monotonic", side_effect=[0, 5]):
            with self.assertRaises(Unavailable):
                dismiss_fx_menu(device, image)
        device.send_gesture.assert_called_once_with(106, 49)
