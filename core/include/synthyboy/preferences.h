// SynthyBoy - core: the parameter key a classic wavetable synth MIDI map id stands for (read by the MIDI map import of that synth's importer).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string>

namespace synthyboy
{
/** The key a classic wavetable synth parameter id (`module * 1,000,000 + index * 1,000 + parameter`) of a MIDI CC map stands for: only the macros (module 7, "Macros CC14-21") are known, "" for
    every other id. */
std::string legacyMidiParamKey (long long paramId);
} // namespace synthyboy
