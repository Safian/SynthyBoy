# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Studio is a palette and artwork variant of the shared native components."""
import unittest

from components import style
from components.native.rotary import rotary
from components.native.meter import meter
from components.native.tabs import tabs


class StudioVariantTest(unittest.TestCase):
    def tearDown(self):
        style.set_color_variant(None)

    def test_palette_is_complete_and_reference_unchanged(self):
        reference = style.color_document()["colors"].copy()
        style.set_color_variant("studio")
        studio = style.color_document()["colors"]
        self.assertEqual(reference.keys(), studio.keys())
        self.assertNotEqual(reference["surface.canvas"], studio["surface.canvas"])
        self.assertEqual(reference["theme.neon.q"], studio["theme.neon.q"])
        style.set_color_variant(None)
        self.assertEqual(reference, style.color_document()["colors"])

    def test_generated_tabs_use_the_active_canvas_colour(self):
        for variant in (None, "studio", "neon-light"):
            with self.subTest(variant=variant):
                style.set_color_variant(variant)
                canvas = style.argb("surface.canvas")
                for name, tab in tabs.build_tabs().items():
                    backgrounds = tab["componentDefinition"]["backgroundData"]
                    for state in ("focussed", "unfocussed"):
                        self.assertEqual(backgrounds[state]["colour"], canvas, (name, state))

    def test_rotary_keeps_dimensions_and_pointer_contract(self):
        reference = rotary.render_ring_frame(18)
        pointer = rotary.render_pointer()
        style.set_color_variant("studio")
        result = rotary.render_ring_frame(18)
        self.assertEqual(reference.size, result.size)
        self.assertEqual(pointer.getchannel("A").tobytes(), rotary.render_pointer().getchannel("A").tobytes())
        self.assertNotEqual(reference.tobytes(), result.tobytes())
        x, y = result.width // 2, result.height // 2
        self.assertGreater(result.getpixel((x, y))[3], reference.getpixel((x, y))[3])

    def test_meter_uses_package_palette(self):
        style.set_color_variant("studio")
        height = (style.size("mixer_strip.fader.height_source") - style.size("meter.stereo.clip_height")
                  - style.size("meter.stereo.clip_gap"))
        idle, peak = meter.stereo_meter_images(height)
        self.assertIn(style.rgb("meter.idle"), {p[:3] for p in idle.getdata()})
        self.assertIn(style.rgb("meter.peak"), {p[:3] for p in peak.getdata()})
        self.assertIn(style.rgb("meter.warning"), {p[:3] for p in peak.getdata()})
        _, clip = meter.stereo_meter_images(style.size("meter.stereo.clip_height"), clip=True)
        self.assertIn(style.rgb("accent.red"), {p[:3] for p in clip.getdata()})

    def test_neon_hardware_face_preserves_geometry_and_signal_colours(self):
        from components.native.name_value.name_value import render_name_value_box_face
        from components.native.fader.fader import render_fader_cap
        reference = style.color_document()["colors"].copy()
        before = (rotary.render_ring_frame(18), render_name_value_box_face(), render_fader_cap())
        style.set_color_variant("neon")
        after = (rotary.render_ring_frame(18), render_name_value_box_face(), render_fader_cap())
        for original, redesigned in zip(before, after):
            self.assertEqual(original.size, redesigned.size)
            self.assertNotEqual(original.tobytes(), redesigned.tobytes())
        for role in ("theme.neon.q", "theme.neon.flow.0", "theme.neon.flow.3"):
            self.assertEqual(reference[role], style.color_document()["colors"][role])
        x, y = after[0].width // 2, after[0].height // 2
        self.assertGreater(after[0].getpixel((x, y))[3], before[0].getpixel((x, y))[3])

    def test_light_neon_shares_hardware_geometry(self):
        style.set_color_variant("neon")
        dark = rotary.render_ring_frame(18)
        style.set_color_variant("neon-light")
        light = rotary.render_ring_frame(18)
        self.assertTrue(style.neon_hardware())
        self.assertEqual(dark.size, light.size)
        self.assertEqual(dark.getchannel("A").tobytes(), light.getchannel("A").tobytes())
        self.assertNotEqual(dark.tobytes(), light.tobytes())
        self.assertGreater(sum(style.rgb("surface.canvas")), sum(style.rgb("text.value")))

    def test_material_variants_are_distinct_and_keep_contract(self):
        style.set_color_variant("studio")
        base = style.color_document()["colors"]
        baseline = rotary.render_ring_frame(18)
        style.set_color_variant("ebony")
        wood = rotary.render_ring_frame(18)
        self.assertEqual(base.keys(), style.color_document()["colors"].keys())
        self.assertNotEqual(baseline.tobytes(), wood.tobytes())
        style.set_color_variant("neon-light")
        light = rotary.render_ring_frame(18)
        style.set_color_variant("porcelain")
        ceramic = rotary.render_ring_frame(18)
        self.assertEqual(light.size, ceramic.size)
        self.assertEqual(light.getchannel("A").tobytes(), ceramic.getchannel("A").tobytes())
        self.assertNotEqual(light.tobytes(), ceramic.tobytes())
