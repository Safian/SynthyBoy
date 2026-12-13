#!/usr/bin/env python3
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Offline test of mpc-screen.py: the device profiles, the navigation loop against a simulated device, the raw frame decoder.

No device is contacted: a fake device object stands in for the real one. Usage: python3 .agents/skills/mpc-open-screen/test_mpc_screen.py
"""
import importlib.util
import io
import os
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch


HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("mpc_screen", os.path.join(HERE, "mpc-screen.py"))
ms = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ms)


class FakeDevice:
    """A simulated MPC: the project selector, then plugin screens reached through a footer of six cells. `style` is how the footer
    pages: "k61" = keys 0..4 and ">", then "<" and keys 5..9; "xl" = a window of four keys between "<" and ">" (five keys and ">"
    on the first page), moved by four."""

    def __init__(self, profile, on_selector=True, view="play1", start=0, unknown=False, style="k61", host=None):
        self.profile = profile
        self.on_selector = on_selector
        self.unknown = unknown              # an unknown host screen: neither the selector nor a plugin screen
        self.host = host                    # "main" (the host's main screen) or "instruments" (the plugin switcher): no plugin screen shown yet
        if host:
            self.on_selector = False
        self.view = view
        self.start = start                  # the first function key the footer shows
        self.style = style
        self.taps = []
        self.sub = {}                       # function key -> the sub-tab it shows
        for v, _, key, sub in ms.TABS:
            if v == view:
                self.sub[key] = sub

    def layout(self):
        """The six cells: "<", ">", a key number, or None."""
        n = ms.N_KEYS
        if self.style == "k61":
            return [0, 1, 2, 3, 4, ">"] if self.start == 0 else ["<", 5, 6, 7, 8, 9]
        if self.start == 0:
            return [0, 1, 2, 3, 4, ">"]
        keys = [k for k in range(self.start, self.start + 4) if k < n]
        return ["<"] + keys + [None] * (4 - len(keys)) + [">" if self.start + 4 < n else None]

    # ---- what mpc-screen.py may call
    def status(self):
        if self.on_selector or self.unknown or self.host:
            return (None, None)
        return ("visible", self.view)

    def on_project_selector(self):
        return (self.on_selector and not self.unknown, "/nonexistent/fake.png")

    def on_host_main(self):
        return (self.host == "main", "/nonexistent/fake.png")

    def on_host_instruments(self):
        return (self.host == "instruments", "/nonexistent/fake.png")

    def on_missing_samples(self):
        return (self.host == "missing-samples", "/nonexistent/fake.png")

    def screenshot(self, name):
        return "/nonexistent/%s.png" % name

    def footer(self):
        if self.on_selector or self.unknown:
            raise AssertionError("the footer was read where no footer is")
        shown = next(k for v, _, k, _ in ms.TABS if v == self.view)
        return ["arrow" if c in ("<", ">") else "empty" if c is None else "active" if c == shown else "key" for c in self.layout()]

    def tap(self, x, y):
        self.taps.append((x, y))
        if self.unknown:
            raise AssertionError("tapped on an unknown screen")
        p = self.profile
        if self.host == "missing-samples":
            if (x, y) == ms.MISSING_SAMPLES_RESOLVE:
                self.host = None
            return
        if self.host == "main":
            if (x, y) == tuple(p["host_menu"]):
                self.host = "instruments"
            return
        if self.host == "instruments":
            if (x, y) == tuple(p["edit_button"]):
                self.host = None
            return
        if self.on_selector:
            if (x, y) == tuple(p["recent_project"]):
                self.on_selector = False
            return
        if y != p["key_y"] or x not in p["footer_x"]:
            return
        cell = self.layout()[list(p["footer_x"]).index(x)]
        if cell is None:
            return
        if cell == ">":
            self.start = 5 if self.style == "k61" else min(self.start + (5 if self.start == 0 else 4), ms.N_KEYS - 4)
            return
        if cell == "<":
            self.start = 0 if self.style == "k61" else max(0, self.start - 4)
            return
        key = cell
        subs = sorted(s for v, _, k, s in ms.TABS if k == key)
        shown_key = next(k for v, _, k, _ in ms.TABS if v == self.view)
        if shown_key == key:
            self.sub[key] = subs[(subs.index(self.sub.get(key, 0)) + 1) % len(subs)]
        else:
            self.sub.setdefault(key, 0)
        self.view = next(v for v, _, k, s in ms.TABS if k == key and s == self.sub[key])


def no_sleep(_seconds):
    pass


class Profiles(unittest.TestCase):
    def test_both_devices_have_a_complete_profile(self):
        self.assertEqual(sorted(ms.PROFILES), ["k61", "xl"])
        for name, p in ms.PROFILES.items():
            for field in ("host_var", "verified", "rotation", "footer_x", "key_y", "recent_project", "ref"):
                self.assertIn(field, p, "%s lacks %s" % (name, field))
            self.assertEqual(len(p["footer_x"]), 6)
            self.assertIn(p["rotation"], ("cw90", "ccw90", "none"))
            self.assertIsInstance(p["verified"], bool)

    def test_k61_keeps_the_values_proven_on_the_device(self):
        p = ms.PROFILES["k61"]
        self.assertEqual(p["host_var"], "MPC_K61_HOST")
        self.assertTrue(p["verified"])
        self.assertEqual(p["rotation"], "cw90")
        self.assertEqual(tuple(p["footer_x"]), (107, 319, 532, 745, 958, 1172))
        self.assertEqual(p["key_y"], 770)
        self.assertEqual(tuple(p["recent_project"]), (187, 640))
        self.assertEqual(p["ref"], "select-project-ref.png")

    def test_xl_profile(self):
        p = ms.PROFILES["xl"]
        self.assertEqual(p["host_var"], "MPC_XL_HOST")
        self.assertEqual(p["rotation"], "ccw90")
        self.assertEqual(p["ref"], "select-project-ref-xl.png")


class NumericOverlayTap(unittest.TestCase):
    def test_numeric_tap_requires_the_confirmed_keypad(self):
        for recognized in (False, True):
            with self.subTest(recognized=recognized):
                device = Mock()
                device.status.return_value = ("hidden", None)
                device.on_host_numeric_overlay.return_value = recognized
                args = ["--device", "xl", "tap", "1142", "742", "--page", "numeric"]
                with patch.object(ms, "Device", return_value=device), patch.object(ms.time, "sleep"):
                    if recognized:
                        self.assertEqual(ms.main(args), 0)
                        device.tap.assert_called_once_with(1142, 742)
                    else:
                        with self.assertRaises(SystemExit):
                            ms.main(args)
                        device.tap.assert_not_called()


class ChoicePopupTap(unittest.TestCase):
    def test_select_popup_can_be_tapped_after_plugin_markers_hide(self):
        device = Mock()
        device.status.return_value = ("hidden", None)
        device.list_state.return_value = None
        device.on_host_choice_popup.return_value = True
        with patch.object(ms, "Device", return_value=device), patch.object(ms.time, "sleep"):
            self.assertEqual(ms.main(["--device", "xl", "tap", "88", "206", "--page", "list"]), 0)
        device.tap.assert_called_once_with(88, 206)

    def test_unknown_screen_is_never_tapped(self):
        device = Mock()
        device.status.return_value = ("hidden", None)
        device.list_state.return_value = None
        device.on_host_choice_popup.return_value = False
        with patch.object(ms, "Device", return_value=device), self.assertRaises(SystemExit):
            ms.main(["--device", "xl", "tap", "88", "206", "--page", "list"])
        device.tap.assert_not_called()


class Navigation(unittest.TestCase):
    def test_rechecks_the_selector_after_a_wake_tap(self):
        for name in ("k61", "xl"):
            with self.subTest(device=name):
                dev = FakeDevice(ms.PROFILES[name], style=name)
                tap = dev.tap

                def wake_then_tap(x, y):
                    if not dev.taps:
                        dev.taps.append((x, y))
                    else:
                        tap(x, y)

                dev.tap = wake_then_tap
                self.assertEqual(ms.navigate(dev, None, sleep=no_sleep), "play1")
                self.assertEqual(dev.taps, [dev.profile["recent_project"]] * 2)

    def test_missing_samples_dialog_is_resolved(self):
        dev = FakeDevice(ms.PROFILES["xl"], host="missing-samples", view="play1", style="xl")
        self.assertEqual(ms.navigate(dev, None, sleep=no_sleep), "play1")
        self.assertEqual(dev.taps, [ms.MISSING_SAMPLES_RESOLVE])

    def test_dimmed_missing_samples_dialog_is_rechecked_after_wake(self):
        dev = FakeDevice(ms.PROFILES["xl"], host="missing-samples", style="xl")
        tap = dev.tap

        def wake_then_tap(x, y):
            if not dev.taps:
                dev.taps.append((x, y))
            else:
                tap(x, y)

        dev.tap = wake_then_tap
        self.assertEqual(ms.navigate(dev, None, sleep=no_sleep), "play1")
        self.assertEqual(dev.taps, [ms.MISSING_SAMPLES_RESOLVE] * 2)

    def reach(self, profile, target, **kw):
        dev = FakeDevice(profile, **kw)
        got = ms.navigate(dev, target, sleep=no_sleep)
        self.assertEqual(got, dev.view)
        return dev, got

    def test_every_screen_from_the_selector_with_both_footer_styles(self):
        for name, style in (("k61", "k61"), ("xl", "xl")):
            for view, tab, _, _ in ms.TABS:
                dev, got = self.reach(ms.PROFILES[name], view, style=style)
                self.assertEqual(got, view, "%s: %s" % (name, view))
                self.assertLess(len(dev.taps), 30, "%s: %s took %d taps" % (name, view, len(dev.taps)))

    def test_tab_names_are_accepted(self):
        for wanted, view in (("Osc A", "osca"), ("filter 2", "filter2"), ("VOICE", "voice"), ("Mix", "mixer"), ("lfo10", "lfo10")):
            _, got = self.reach(ms.PROFILES["k61"], wanted)
            self.assertEqual(got, view)

    def test_from_any_screen_and_any_footer_page(self):
        for style, starts in (("k61", (0, 5)), ("xl", (0, 2, 5, 6))):
            for start_view in ("voice", "osca", "filter2", "macros", "lfo9"):
                for start in starts:
                    for target in ("play1", "oscnoise", "lfo8", "rnd4", "fx", "filtervelo", "tuning"):
                        dev, got = self.reach(ms.PROFILES["k61"], target, on_selector=False, view=start_view, start=start, style=style)
                        self.assertEqual(got, target, "%s: %s (footer from key %d) -> %s" % (style, start_view, start, target))

    def test_the_profile_coordinates_are_used_not_constants(self):
        p = dict(ms.PROFILES["k61"], footer_x=(50, 250, 450, 650, 850, 1050), key_y=700, recent_project=(300, 500))
        dev, got = self.reach(p, "filternote")
        self.assertEqual(got, "filternote")
        for x, y in dev.taps[1:]:
            self.assertEqual(y, 700)
            self.assertIn(x, p["footer_x"])
        self.assertEqual(dev.taps[0], (300, 500))

    def test_nothing_is_tapped_on_an_unknown_screen(self):
        dev = FakeDevice(ms.PROFILES["k61"], unknown=True)
        with self.assertRaises(SystemExit):
            ms.navigate(dev, "osca", sleep=no_sleep)
        self.assertEqual(dev.taps, [])

    def test_unknown_screen_name_is_refused_before_any_tap(self):
        dev = FakeDevice(ms.PROFILES["k61"])
        with self.assertRaises(SystemExit):
            ms.navigate(dev, "no such screen", sleep=no_sleep)
        self.assertEqual(dev.taps, [])

    def test_already_there_taps_nothing(self):
        dev, got = self.reach(ms.PROFILES["k61"], "env3", on_selector=False, view="env3")
        self.assertEqual(dev.taps, [])


class FromTheHostMainScreen(unittest.TestCase):
    def test_rechecks_main_after_a_wake_tap(self):
        for name in ("k61", "xl"):
            with self.subTest(device=name):
                dev = FakeDevice(ms.PROFILES[name], style=name, host="main")
                tap = dev.tap

                def wake_then_tap(x, y):
                    if not dev.taps:
                        dev.taps.append((x, y))
                    else:
                        tap(x, y)

                dev.tap = wake_then_tap
                self.assertEqual(ms.navigate(dev, None, sleep=no_sleep), "play1")
                self.assertEqual(dev.taps, [dev.profile["host_menu"]] * 2 + [dev.profile["edit_button"]])

    def test_the_editor_is_opened_through_the_instruments_screen(self):
        for name in ("k61", "xl"):
            profile = ms.PROFILES[name]
            dev = FakeDevice(profile, host="main", view="play1", style=name)
            self.assertEqual(ms.navigate(dev, "play", sleep=no_sleep), "play1")
            self.assertEqual(dev.taps[:2], [tuple(profile["host_menu"]), tuple(profile["edit_button"])])

    def test_open_without_a_screen_only_opens_the_editor(self):
        dev = FakeDevice(ms.PROFILES["k61"], host="main", view="osca")
        self.assertEqual(ms.navigate(dev, None, sleep=no_sleep), "osca")
        self.assertEqual(len(dev.taps), 2)

    def test_the_menu_icon_not_opening_the_instruments_screen_stops_the_taps(self):
        dev = FakeDevice(ms.PROFILES["k61"], host="main")
        dev.tap = lambda x, y: dev.taps.append((x, y))      # the icon does nothing
        with self.assertRaises(SystemExit):
            ms.navigate(dev, "play", sleep=no_sleep)
        self.assertEqual(dev.taps, [dev.profile["host_menu"]] * 2)


class HostStandby(unittest.TestCase):
    def test_key61_recognizes_the_dimmed_select_header(self):
        from PIL import Image, ImageFilter

        dev = ms.Device(ms.PROFILES["k61"])
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "frame.png")
            dev.screenshot = lambda _name: path
            with Image.open(os.path.join(HERE, "host-choice-popup-ref.png")) as ref:
                header = ref.convert("RGB").filter(ImageFilter.BoxBlur(3)).point(lambda c: c // 2)
            frame = Image.new("RGB", (1280, 800))
            frame.paste(header, (50, 42))
            frame.save(path)
            self.assertTrue(dev.on_host_choice_popup())
            self.assertFalse(dev.on_host_main()[0])

    def test_matches_blurred_host_controls_but_refuses_a_blank_frame(self):
        from PIL import Image, ImageFilter

        for name, standby_factor in (("k61", 0.5), ("xl", 1.0)):
            with self.subTest(device=name):
                profile = ms.PROFILES[name]
                dev = ms.Device(profile)
                with tempfile.TemporaryDirectory() as tmp:
                    path = os.path.join(tmp, "frame.png")
                    dev.screenshot = lambda _name: path
                    for ref_name, origin, check, factors in (
                        (profile["ref"], (0, 0), dev.on_project_selector, (0.5, 1.0)),
                        (profile["host_main_ref"], (10, 130), dev.on_host_main, (standby_factor,)),
                        ("host-sample-missing-ref.png", (70, 196), dev.on_missing_samples, (standby_factor,)),
                    ):
                        with Image.open(os.path.join(HERE, ref_name)) as ref:
                            blurred = ref.convert("RGB").filter(ImageFilter.BoxBlur(4))
                        for factor in factors:
                            frame = Image.new("RGB", (1280, 800))
                            frame.paste(blurred.point(lambda value: int(value * factor)), origin)
                            frame.save(path)
                            self.assertTrue(check()[0], (ref_name, factor))
                        frame.paste(blurred.getpixel((0, 0)), (*origin, origin[0] + blurred.width, origin[1] + blurred.height))
                        frame.save(path)
                        self.assertFalse(check()[0], ref_name)


class Footer(unittest.TestCase):
    """read_footer: the cells from the pixels measured on both devices."""

    def picture(self, cells):
        from PIL import Image
        p = ms.PROFILES["k61"]
        im = Image.new("RGB", (1280, 800), (0, 0, 0))
        for x, cell in zip(p["footer_x"], cells):
            if cell == "arrow":
                for dx in range(-99, 100):
                    for dy in range(-20, 21):
                        im.putpixel((x + dx, p["key_y"] + dy), (23, 23, 23))
            elif cell in ("key", "active"):
                for dx in range(-90, 91):
                    im.putpixel((x + dx, p["key_y"] - 28), (211, 17, 69) if cell == "active" else (36, 36, 40))
        return im

    def test_cells_are_read_back(self):
        for cells in (["active", "key", "key", "key", "key", "arrow"], ["arrow", "key", "key", "active", "key", "arrow"],
                      ["arrow", "key", "key", "key", "key", "key"], ["key", "active", "key", "key", "empty", "empty"]):
            self.assertEqual(ms.read_footer(self.picture(cells), ms.PROFILES["k61"]), cells)


class RawFrames(unittest.TestCase):
    """drmgrab prints `<w> <h> <pitch> <fourcc> <hex>\\n` and then h rows of pitch bytes, 4 bytes per pixel in B, G, R, X order."""

    def frame(self, w, h, pitch):
        rows = []
        for y in range(h):
            row = bytearray(pitch)
            for x in range(w):
                row[x * 4:x * 4 + 4] = bytes((x * 10 % 256, y * 20 % 256, (x + y) % 256, 255))   # B, G, R, X
            rows.append(bytes(row))
        return ("%d %d %d XR24 0a\n" % (w, h, pitch)).encode() + b"".join(rows)

    def test_no_rotation_keeps_the_frame(self):
        im = ms.decode_raw(self.frame(6, 4, 32), "none")
        self.assertEqual(im.size, (6, 4))
        self.assertEqual(im.mode, "RGB")
        self.assertEqual(im.getpixel((3, 2)), ((3 + 2) % 256, 2 * 20, 3 * 10))            # R, G, B of source (3, 2)

    def test_cw90_matches_the_key61_screenshot_tool(self):
        # shot.sh: the upright picture is h wide and w high; dst (X, Y) <- src (sx = Y, sy = h - 1 - X)
        w, h = 6, 4
        im = ms.decode_raw(self.frame(w, h, 32), "cw90")
        self.assertEqual(im.size, (h, w))
        for X, Y in ((0, 0), (3, 5), (1, 2)):
            sx, sy = Y, h - 1 - X
            self.assertEqual(im.getpixel((X, Y)), ((sx + sy) % 256, sy * 20 % 256, sx * 10 % 256))

    def test_ccw90_is_the_other_quarter_turn(self):
        w, h = 6, 4
        im = ms.decode_raw(self.frame(w, h, 32), "ccw90")
        self.assertEqual(im.size, (h, w))
        for X, Y in ((0, 0), (3, 5), (1, 2)):
            sx, sy = w - 1 - Y, X
            self.assertEqual(im.getpixel((X, Y)), ((sx + sy) % 256, sy * 20 % 256, sx * 10 % 256))

    def test_a_broken_header_is_refused(self):
        with self.assertRaises(ValueError):
            ms.decode_raw(b"not a frame", "none")


class Compose(unittest.TestCase):
    """The user's view: the host frame with the plugin's overlay plane (B, G, R, A, premultiplied) added over it."""

    def raw(self, w, h, pixel):
        return ("%d %d %d AR24 0a\n" % (w, h, w * 4)).encode() + bytes(pixel) * (w * h)

    def test_plane_is_added_over_the_host(self):
        host = self.raw(4, 2, (10, 20, 30, 255))                       # B, G, R, X -> RGB (30, 20, 10)
        half = self.raw(4, 2, (100, 0, 0, 128))                        # premultiplied blue at alpha 128
        im, note = ms.compose(host, half, "none")
        r, g, b = im.getpixel((1, 1))
        self.assertEqual((r, g), (30 * 127 // 255, 20 * 127 // 255))
        self.assertTrue(100 + 10 * 127 // 255 - 1 <= b <= 100 + 10 * 127 // 255 + 1)
        self.assertIn("composed", note)

    def test_transparent_plane_keeps_the_host_and_opaque_plane_replaces_it(self):
        host = self.raw(4, 2, (10, 20, 30, 255))
        self.assertEqual(ms.compose(host, self.raw(4, 2, (0, 0, 0, 0)), "none")[0].getpixel((0, 0)), (30, 20, 10))
        self.assertEqual(ms.compose(host, self.raw(4, 2, (1, 2, 3, 255)), "none")[0].getpixel((0, 0)), (3, 2, 1))

    def test_missing_or_wrong_plane_gives_the_host_alone_and_says_so(self):
        host = self.raw(4, 2, (10, 20, 30, 255))
        for plane in (b"", b"garbage", self.raw(2, 2, (0, 0, 0, 255))):
            im, note = ms.compose(host, plane, "none")
            self.assertEqual(im.getpixel((0, 0)), (30, 20, 10))
            self.assertIn("host alone", note)

    def test_rotation_applies_to_both(self):
        im, _ = ms.compose(self.raw(6, 4, (10, 20, 30, 255)), self.raw(6, 4, (0, 0, 0, 0)), "cw90")
        self.assertEqual(im.size, (4, 6))

    def test_a_broken_host_frame_is_an_error(self):
        with self.assertRaises(ValueError):
            ms.compose(b"nothing", b"", "none")


class CommandLine(unittest.TestCase):
    def run_main(self, argv):
        out = io.StringIO()
        old = sys.stdout
        sys.stdout = out
        try:
            code = ms.main(argv)
        finally:
            sys.stdout = old
        return code, out.getvalue()

    def test_list_prints_every_screen(self):
        code, text = self.run_main(["list"])
        self.assertEqual(code, 0)
        for view, tab, _, _ in ms.TABS:
            self.assertIn(view, text)

    def test_tap_is_refused_on_another_page_or_outside_the_body(self):
        dev = FakeDevice(ms.PROFILES["k61"], on_selector=False, view="filter1")
        old, ms.Device = ms.Device, lambda profile: dev
        try:
            for argv in (["tap", "295", "146", "--page", "osca"],      # the plugin shows another page
                         ["tap", "295", "60", "--page", "filter1"],     # the host header
                         ["tap", "295", "770", "--page", "filter1"]):   # the footer
                with self.assertRaises(SystemExit):
                    self.run_main(argv)
            self.assertEqual(dev.taps, [])
            dev.tap = lambda x, y: dev.taps.append((x, y))
            ms.time.sleep = lambda s: None
            code, text = self.run_main(["tap", "295", "146", "--page", "filter1"])
        finally:
            ms.Device = old
        self.assertEqual((code, dev.taps), (0, [(295, 146)]))
        self.assertIn("plugin page now: filter1", text)

    def test_device_option_is_parsed(self):
        code, text = self.run_main(["--device", "xl", "list"])
        self.assertEqual(code, 0)
        self.assertIn("osca", text)
        with self.assertRaises(SystemExit):
            self.run_main(["--device", "nope", "list"])


if __name__ == "__main__":
    unittest.main(verbosity=1)
