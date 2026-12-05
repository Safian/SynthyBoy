// SynthyBoy - core: which MIDI CC numbers a mapping may use (the MIDI map import of the importers asks it).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy
{
class MidiCcMap
{
public:
    /** CCs that can never be mapped: bank select (0, 32), sustain (64), the RPN / NRPN data bytes (6, 38, 96-101) and the channel mode messages (120-127). */
    static bool isLearnableCc (int cc) noexcept;
};
} // namespace synthyboy
