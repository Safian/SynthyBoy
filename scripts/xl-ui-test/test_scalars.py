# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
import unittest
from unittest.mock import Mock, patch

from device import Unavailable
from scalars import exercise, expected_key, source_on, source_power_button, native


class ScalarsTest(unittest.TestCase):
    def test_selects_only_the_visible_noise_power_button(self):
        controls = [
            {"view": "oscnoise", "type": "Button", "id": f"oscnoise/{name}/Power",
             "gates": [f"IndexedEnabling/{step}/3/Parameter 1"]}
            for name, step in (("Noise Header", 1), ("Noise Sample Header", 2))
        ]
        for value, expected in ((0.5, controls[0]), (1, controls[1])):
            self.assertIs(source_power_button(controls, "oscnoise", {1: value}), expected)
        with self.assertRaises(Unavailable):
            source_power_button(controls, "oscnoise", {})
        with self.assertRaises(Unavailable):
            source_power_button(controls + [controls[1]], "oscnoise", {1: 1})

    def test_named_source_and_beat_proxies(self):
        key = lambda path, engine, context={}: expected_key({"id": path}, engine, context)
        self.assertEqual(key("oscc/Osc Native Surface/Osc Native Settings/Osc C/osc1.frame [2]/knob",
                             {"osc3.frame":0}), "osc3.frame")
        self.assertEqual(key("oscnoise/Osc Native Settings/noise.filter [2]/knob", {"noise.filter":0}), "noise.filter")
        self.assertEqual(key("oscnoise/Screen/Osc Noise Surface/noise_blend/knob",
                             {"noise.filter_blend":0}), "noise.filter_blend")
        self.assertEqual(key("play1/Play Env Decay/knob", {"env3.units":1,"env3.decay_beats":0},
                             {"play_env":"3"}), "env3.decay_beats")

    def test_published_editors_select_their_actual_instance(self):
        engine = {"env5.units":1, "env5.hold_beats":0, "lfo8.swing":.5, "mod40.amount":.1, "filter2.resonance":1}
        values = {native.ENV_TAG_COUNT:2/3, native.LFO_SELECTION:7/13,
                  native.mod_row(2):40/64, native.FILTER_STATE:.5}
        for path, key in (("env5/Env Native Hold/knob","env5.hold_beats"),
                          ("lfo1/LFO 1 Native 1-3.17.0/knob","lfo8.swing"),
                          ("mod/Mod Native Scroll Row 3/AMOUNT/amount","mod40.amount"),
                          ("filter1/Filter Native Split Reso 0/knob","filter2.resonance")):
            self.assertEqual(expected_key({"id":path}, engine, {}, values),key)

    def test_shared_dials_follow_the_published_model_and_source(self):
        for name, ordinary, axis in (("Cutoff", "cutoff", "x"), ("Reso", "resonance", "y")):
            dial = {"id": f"filter1/Screen/Filter Native Editor Surface/Filter Native {name}/knob/knob"}
            for instance in (1, 2):
                for formant, suffix in enumerate((ordinary, "formant." + axis)):
                    key = f"filter{instance}." + suffix
                    state = {native.FILTER_STATE: instance / 4, native.FILTER_FORMANT: formant}
                    self.assertEqual(expected_key(dial, {key: 0}, {}, state), key)

    def test_play_dials_bind_to_the_named_source_across_all_views(self):
        for view in range(1, 10):
            index = (view - 1) // 2
            label = ("Osc A", "Osc B", "Osc C", "Osc D", "Noise")[index]
            prefix = "noise" if view == 9 else f"osc{index + 1}"
            for field in ("pan", "level"):
                key = "noise.filter" if view == 9 and field == "pan" else f"{prefix}.{field}"
                for face in ("State", "State [2]"):
                    dial = {"id": f"play1/Play Native OSC {label} {field}/{face}/knob/knob"}
                    self.assertEqual(expected_key(dial, {key: 0}, {}, {native.PLAY_OSC_VIEW: view / 9}), key)

    def test_unexpected_destination_fails_known_proxy(self):
        dev = Mock()
        row = {"id":"oscnoise/Osc Native Settings/noise.stereo/knob", "type":"Knob",
               "handles":{"handleName":"Parameter 30"}, "rect":(0,210,90,90)}
        state = ({}, {"noise.stereo":0,"noise.phase":0}, {30:0})
        after = ({}, {"noise.stereo":0,"noise.phase":90}, {30:1})
        with patch("scalars.snapshot",return_value=after):
            self.assertEqual(exercise(dev,row,state,{})[0]["status"], "FAIL")

    def test_power_restored_even_after_scalar_error(self):
        dev = Mock()
        dev.status.return_value = {"view":"oscnoise"}
        widget = {"view":"oscnoise","id":"oscnoise/Screen/Osc Noise Surface/Osc Noise Settings/Noise Header/Power",
                  "type":"Button","rect":(0,120,64,64),"gates":[]}
        off = ({}, {"noise.on":0,"noise.pan":0}, {})
        on = ({}, {"noise.on":1,"noise.pan":0}, {})
        changed = ({}, {"noise.on":1,"noise.pan":1}, {})
        restored = ({}, {"noise.on":0,"noise.pan":1}, {})
        with patch("scalars.snapshot",side_effect=[on,changed,restored]), self.assertRaisesRegex(ValueError,"test"):
            with source_on(dev,"oscnoise",[widget],off,lambda _: None):
                raise ValueError("test")
        self.assertEqual(dev.gesture.call_count,2)
