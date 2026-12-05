// SynthyBoy - core: the parameter key of a classic wavetable synth MIDI map id. See preferences.h.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/preferences.h"

namespace synthyboy
{
std::string legacyMidiParamKey (long long paramId)
{
    // module * 1,000,000 + index * 1,000 + parameter; module 7 is the macro module ("Macros CC14-21": 7000000, 7001000 ... 7007000)
    if (paramId < 0)
        return {};
    const long long module = paramId / 1000000, index = (paramId / 1000) % 1000, parameter = paramId % 1000;
    if (module == 7 && index >= 0 && index < 8 && parameter == 0)
        return "macro." + std::to_string (index + 1);
    return {};
}
} // namespace synthyboy
