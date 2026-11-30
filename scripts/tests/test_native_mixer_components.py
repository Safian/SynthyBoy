#!/usr/bin/env python3
# SynthyBoy - Unit tests for the extracted native Mixer components:
# SoloMutePair, CalibratedFader and the Meter block.
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "scripts"))

from components.native.solo_mute.solo_mute import (
    build_solo_mute_definitions,
    create_solo_mute_instance,
    derive_channel_presentation_state,
    STATE_NEUTRAL,
    STATE_SOLO,
    STATE_MUTE,
    STATE_IMPLICIT_SOLO_MUTE,
    STATE_DISABLED,
    TYPE_SOLO_MUTE_SOURCE,
    TYPE_SOLO_MUTE_BUS,
    TYPE_SOLO_MUTE_MASTER,
)
from components.native.fader.fader import (
    build_fader_definition,
    create_fader_instance,
    format_fader_value,
    render_fader_cap,
    thin_scale_labels,
    unity_normalized,
    SCALE_PERCENT,
    SCALE_LINEAR_DB,
    SCALE_SKEW_DB,
)
from components.native.meter.meter import (
    build_meter_block_definition,
    create_meter_block_instance,
)


class TestNativeMixerComponents(unittest.TestCase):
    def test_solo_mute_pair_definitions(self):
        defs = build_solo_mute_definitions()
        self.assertIn(TYPE_SOLO_MUTE_SOURCE, defs)
        self.assertIn(TYPE_SOLO_MUTE_BUS, defs)
        self.assertIn(TYPE_SOLO_MUTE_MASTER, defs)

        # Source variant exposes FilmStrip visual Layers + 56x56 Button hitboxes
        src_comps = defs[TYPE_SOLO_MUTE_SOURCE]["componentsData"]
        self.assertEqual(len(src_comps), 4)
        self.assertEqual([c["componentData"]["name"] for c in src_comps],
                         ["Solo Visual", "Mute Visual", "Solo Button", "Mute Button"])

        # Master variant exposes FX Enable + Mute FilmStrip visual layers + 56x56 Button hitboxes
        mst_comps = defs[TYPE_SOLO_MUTE_MASTER]["componentsData"]
        self.assertEqual(len(mst_comps), 4)
        self.assertEqual([c["componentData"]["name"] for c in mst_comps],
                         ["FX Enable Visual", "Master Mute Visual", "FX Enable Button", "Master Mute Button"])

    def test_solo_mute_multi_state_derivation(self):
        # 1. Normal active channel: neutral
        s, m = derive_channel_presentation_state(is_source_on=True, user_solo=False, user_mute=False, any_solo_active=False, is_routing_active=True)
        self.assertEqual((s, m), (STATE_NEUTRAL, STATE_NEUTRAL))

        # 2. Explicit solo
        s, m = derive_channel_presentation_state(is_source_on=True, user_solo=True, user_mute=False, any_solo_active=True, is_routing_active=True)
        self.assertEqual((s, m), (STATE_SOLO, STATE_NEUTRAL))

        # 3. Explicit mute
        s, m = derive_channel_presentation_state(is_source_on=True, user_solo=False, user_mute=True, any_solo_active=False, is_routing_active=True)
        self.assertEqual((s, m), (STATE_NEUTRAL, STATE_MUTE))

        # 4. Implicit solo mute: another channel soloed, current channel not routed
        s, m = derive_channel_presentation_state(is_source_on=True, user_solo=False, user_mute=False, any_solo_active=True, is_routing_active=False)
        self.assertEqual((s, m), (STATE_NEUTRAL, STATE_IMPLICIT_SOLO_MUTE))

        # 5. Disabled source: both buttons disabled
        s, m = derive_channel_presentation_state(is_source_on=False, user_solo=False, user_mute=False, any_solo_active=False, is_routing_active=False)
        self.assertEqual((s, m), (STATE_DISABLED, STATE_DISABLED))

    def test_calibrated_fader_contracts(self):
        fader_def = build_fader_definition("testFader", height=198, scale_mode=SCALE_PERCENT)
        self.assertIn("componentsData", fader_def)
        comps = fader_def["componentsData"]
        self.assertEqual(len(comps), 2)
        self.assertEqual(comps[0]["componentData"]["type"], "Slider")
        self.assertEqual(comps[1]["componentData"]["type"], "Label")
        self.assertEqual(comps[0]["componentData"]["data"]["sliderType"], "TrackAndThumb")

        # Unity references
        self.assertEqual(unity_normalized(SCALE_PERCENT), 1.0)
        self.assertAlmostEqual(unity_normalized(SCALE_LINEAR_DB), 60.0 / 72.0, places=3)
        self.assertAlmostEqual(unity_normalized(SCALE_SKEW_DB), 0.7885, places=2)

        # Formatting values
        self.assertEqual(format_fader_value(100.0, SCALE_PERCENT), "100%")
        self.assertEqual(format_fader_value(0.0, SCALE_LINEAR_DB), "0.0 dB")
        self.assertEqual(format_fader_value(-60.0, SCALE_LINEAR_DB), "-inf")
        self.assertEqual(format_fader_value(0.0, SCALE_SKEW_DB), "0.0 dB")

    def test_scale_labels_keep_a_minimum_gap(self):
        # the F1 / F2 scale: 13.8 px between +12, +6, 0 and -6: only +12, 0, -12 ... are labelled
        positions = [round(166 - norm * 166) for norm in ((db + 60) / 72 for db in (12, 6, 0, -6, -12, -24, -36, -60))]
        labelled = thin_scale_labels(positions, [db == 0 for db in (12, 6, 0, -6, -12, -24, -36, -60)], 18)
        self.assertEqual(sorted(labelled), [0, 2, 4, 5, 6, 7])
        placed = sorted(positions[i] for i in labelled)
        self.assertTrue(all(b - a >= 18 for a, b in zip(placed, placed[1:])))

    def test_fader_cap_is_the_shared_hslider_thumb(self):
        from components import style
        from components.native.hslider.hslider import thumb_face
        cap = render_fader_cap()
        self.assertEqual(cap.size, (style.size("mixer_strip.fader.cap_width"), style.size("mixer_strip.fader.cap_height")))
        expected = thumb_face(cap.width, cap.height, "horizontal", radius=style.size("mixer_strip.fader.cap_radius"),
                              edge=style.size("mixer_strip.fader.cap_outline"), line=style.size("mixer_strip.fader.cap_line"),
                              line_inset=style.size("mixer_strip.fader.cap_line_inset"))
        self.assertEqual(cap.tobytes(), expected.tobytes())

    def test_meter_block_composition(self):
        for hold in (False, True):
            with self.subTest(hold=hold):
                rect = (0, 0, 12, 198)
                mb_def = build_meter_block_definition("testMeterBlock", width=12, height=198, hold=hold, with_clip=False)
                meter, = mb_def["componentsData"]
                self.assertEqual(meter["bounds"]["bounds"], "0 0 12 198")
                self.assertEqual(meter["bounds"]["acceptsHWFocus"], "No")
                self.assertEqual(meter["componentData"]["type"], "Meter")
                data = meter["componentData"]["data"]
                self.assertEqual((data["peakHandle"], data["peakHoldHandle"]), ("Peak", "Hold" if hold else ""))
                bindings = {"Peak": "Parameter 123"}
                if hold:
                    bindings["Hold"] = "Parameter 124"
                self.assertEqual(meter["handle remapping"]["map"], [{"key": k, "value": k} for k in bindings])
                instance = create_meter_block_instance("Test", "testMeterBlock", rect, 123, 124 if hold else None)
                self.assertEqual(instance["handle remapping"]["map"], [{"key": k, "value": v} for k, v in bindings.items()])
                self.assertTrue(mb_def["ignoreMousePresses"])
                self.assertEqual(mb_def["actions"], [])

    def test_meter_dbfs_calibration_matches_engine(self):
        # OwnEngine writeReadout uses: 1.0 + 20 * log10(pk) / 60.0 (-60 dBFS = 0.0, 0 dBFS = 1.0)
        from components.native.meter.meter import dbfs_to_normalized, calibrated_dbfs_marks
        self.assertAlmostEqual(dbfs_to_normalized(0.0), 1.0, places=4)
        self.assertAlmostEqual(dbfs_to_normalized(-6.0), 0.90, places=4)
        self.assertAlmostEqual(dbfs_to_normalized(-12.0), 0.80, places=4)
        self.assertAlmostEqual(dbfs_to_normalized(-24.0), 0.60, places=4)
        self.assertAlmostEqual(dbfs_to_normalized(-48.0), 0.20, places=4)
        self.assertAlmostEqual(dbfs_to_normalized(-60.0), 0.0, places=4)
        marks = dict((lbl, norm) for norm, lbl, _ in calibrated_dbfs_marks())
        self.assertAlmostEqual(marks["-6"], 0.90, places=4)
        self.assertAlmostEqual(marks["-12"], 0.80, places=4)
        self.assertAlmostEqual(marks["-24"], 0.60, places=4)


if __name__ == "__main__":
    unittest.main()
