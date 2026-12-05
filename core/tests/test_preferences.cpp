// SynthyBoy - core tests: the MIDI map helpers the importers use: the macro ids of a classic wavetable synth MIDI map and the CC numbers that can be mapped.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <string>

#include "synthyboy/preferences.h"
#include "synthyboy/shell_features.h"
#include "test_runner.h"

using namespace synthyboy;

TEST (legacy_midi_param_key_decodes_the_macros)
{
    for (int m = 0; m < 8; ++m)
        CHECK_EQ (legacyMidiParamKey (7000000LL + m * 1000LL), "macro." + std::to_string (m + 1));
    CHECK_EQ (legacyMidiParamKey (7008000LL), std::string());   // no macro 9
    CHECK_EQ (legacyMidiParamKey (7000001LL), std::string());   // another parameter of the module
    CHECK_EQ (legacyMidiParamKey (3001000LL), std::string());   // another module: not decoded
    CHECK_EQ (legacyMidiParamKey (-5), std::string());
}

TEST (learnable_cc_numbers)
{
    CHECK (MidiCcMap::isLearnableCc (1) && MidiCcMap::isLearnableCc (74) && MidiCcMap::isLearnableCc (119));
    for (const int cc : { 0, 6, 32, 38, 64, 96, 101, 120, 127, -1, 128 })
        CHECK (! MidiCcMap::isLearnableCc (cc));
}
