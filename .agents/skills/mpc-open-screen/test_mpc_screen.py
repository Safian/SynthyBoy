#!/usr/bin/env python3
"""Offline test of mpc-screen.py: the device profiles, the navigation loop against a simulated device, the raw frame decoder.

No device is contacted: a fake device object stands in for the real one. Usage: python3 .agents/skills/mpc-open-screen/test_mpc_screen.py
"""
import importlib.util
import io
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("mpc_screen", os.path.join(HERE, "mpc-screen.py"))
ms = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ms)


class FakeDevice:
    """A simulated MPC: the project selector, then plugin screens reached through a two-page footer laid out by `profile`."""

    def __init__(self, profile, on_selector=True, view="play1", footer_page=0, unknown=False):
        self.profile = profile
        self.on_selector = on_selector
        self.unknown = unknown              # an unknown host screen: neither the selector nor a plugin screen
        self.view = view
        self.footer_page = footer_page
        self.taps = []
        self.sub = {}                       # function key -> the sub-tab it shows
        for v, _, key, sub in ms.TABS:
            if v == view:
                self.sub[key] = sub

    # ---- what mpc-screen.py may call
    def status(self):
        if self.on_selector or self.unknown:
            return (None, None)
        return ("visible", self.view)

    def on_project_selector(self):
        return (self.on_selector and not self.unknown, "/nonexistent/fake.png")

    def screenshot(self, name):
        return "/nonexistent/%s.png" % name

    def tap(self, x, y):
        self.taps.append((x, y))
        if self.unknown:
            raise AssertionError("tapped on an unknown screen")
        p = self.profile
        if self.on_selector:
            if (x, y) == tuple(p["recent_project"]):
                self.on_selector = False
            return
        if y != p["key_y"] or x not in p["footer_x"]:
            return
        cell = list(p["footer_x"]).index(x)
        if self.footer_page == 0:
            if cell == 5:
                self.footer_page = 1
                return
            key = cell
        else:
            if cell == 0:
                self.footer_page = 0
                return
            key = 5 + cell - 1
        subs = sorted(s for v, _, k, s in ms.TABS if k == key)
        if not subs:
            return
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
            for field in ("host", "verified", "rotation", "footer_x", "key_y", "recent_project", "ref"):
                self.assertIn(field, p, "%s lacks %s" % (name, field))
            self.assertEqual(len(p["footer_x"]), 6)
            self.assertIn(p["rotation"], ("cw90", "none"))
            self.assertIsInstance(p["verified"], bool)

    def test_k61_keeps_the_values_proven_on_the_device(self):
        p = ms.PROFILES["k61"]
        self.assertEqual(p["host"], "root@192.168.0.30")
        self.assertTrue(p["verified"])
        self.assertEqual(p["rotation"], "cw90")
        self.assertEqual(tuple(p["footer_x"]), (107, 319, 532, 745, 958, 1172))
        self.assertEqual(p["key_y"], 770)
        self.assertEqual(tuple(p["recent_project"]), (187, 640))
        self.assertEqual(p["ref"], "select-project-ref.png")

    def test_xl_is_marked_unverified(self):
        p = ms.PROFILES["xl"]
        self.assertEqual(p["host"], "root@192.168.0.126")
        self.assertFalse(p["verified"])
        self.assertEqual(p["ref"], "select-project-ref-xl.png")


class Navigation(unittest.TestCase):
    def reach(self, profile, target, **kw):
        dev = FakeDevice(profile, **kw)
        got = ms.navigate(dev, target, sleep=no_sleep)
        self.assertEqual(got, dev.view)
        return dev, got

    def test_every_screen_from_the_selector_on_both_profiles(self):
        for name in ("k61", "xl"):
            for view, tab, _, _ in ms.TABS:
                dev, got = self.reach(ms.PROFILES[name], view)
                self.assertEqual(got, view, "%s: %s" % (name, view))
                self.assertLess(len(dev.taps), 30, "%s: %s took %d taps" % (name, view, len(dev.taps)))

    def test_tab_names_are_accepted(self):
        for wanted, view in (("Osc A", "osca"), ("filter 2", "filter2"), ("VOICE", "voice"), ("Mix", "mixer"), ("lfo10", "lfo10")):
            _, got = self.reach(ms.PROFILES["k61"], wanted)
            self.assertEqual(got, view)

    def test_from_any_screen_and_a_footer_page_that_differs_from_the_shown_screen(self):
        p = ms.PROFILES["k61"]
        for start, page in (("voice", 0), ("osca", 1), ("filter2", 0), ("macros", 1)):
            for target in ("play1", "oscnoise", "lfo8", "rnd4", "fx", "filtervelo", "tuning"):
                dev, got = self.reach(p, target, on_selector=False, view=start, footer_page=page)
                self.assertEqual(got, target, "%s (footer page %d) -> %s" % (start, page, target))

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

    def test_a_broken_header_is_refused(self):
        with self.assertRaises(ValueError):
            ms.decode_raw(b"not a frame", "none")


class Compose(unittest.TestCase):
    """The owner's view: the host frame with the plugin's overlay plane (B, G, R, A, premultiplied) added over it."""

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

    def test_device_option_is_parsed(self):
        code, text = self.run_main(["--device", "xl", "list"])
        self.assertEqual(code, 0)
        self.assertIn("osca", text)
        with self.assertRaises(SystemExit):
            self.run_main(["--device", "nope", "list"])


if __name__ == "__main__":
    unittest.main(verbosity=1)
