// SynthyBoy - core: which MIDI CC numbers a mapping may use. See shell_features.h.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/shell_features.h"

namespace synthyboy
{
bool MidiCcMap::isLearnableCc (int cc) noexcept
{
    if (cc < 1 || cc > 119)
        return false;
    return cc != 32 && cc != 64 && cc != 6 && cc != 38 && (cc < 96 || cc > 101);
}
} // namespace synthyboy
