// SynthyBoy - MPC shell: when the controls of the Master page that depend on another one apply. The page (its Q banks and its glide picture) and the native handles that dim the cells ask the same functions.
// `read (table index)` returns the plain value of a parameter.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>

#include "synthyboy/modulation.h"
#include "ui_bind.h"

namespace synthyboy_mpc { namespace overlay { namespace masterrules {

/** A modulation slot that is on moves the parameter with this table index. */
template <class Read>
bool modulated (Read&& read, int param) noexcept
{
    const long destination = static_cast<long> (synthyboy::modDestinationChoiceOf (static_cast<size_t> (param)));
    for (int s = 0; s < synthyboy::kNumModSlots; ++s)
    {
        const synthyboy::ModSlotParams sp = synthyboy::modSlotParams (s);
        if (sp.source >= 0 && sp.destination >= 0 && std::lround (read (sp.source)) > 0 && std::lround (read (sp.destination)) == destination
            && (sp.bypass < 0 || read (sp.bypass) < 0.5f))
            return true;
    }
    return false;
}

/** GLIDE is above zero, or a modulation slot moves it. */
template <class Read>
bool glides (Read&& read) noexcept
{
    static const int time = uibind::indexOfKey ("master.portamento.time");
    return read (time) > 0.0f || modulated (read, time);
}

/** POLY is above one: PHASE legato applies (a single voice keeps its phase anyway). */
template <class Read>
bool polyphonic (Read&& read) noexcept
{
    static const int poly = uibind::indexOfKey ("master.polyphony");
    return std::lround (read (poly)) > 1;
}
template <class Read>
bool legato (Read&& read) noexcept
{
    static const int legato = uibind::indexOfKey ("master.legato");
    return read (legato) >= 0.5f;
}
/** A new note takes over the sounding voice: RETRIG of the envelopes and LEGATO of the note and velocity curves apply. */
template <class Read>
bool monoLegato (Read&& read) noexcept { return ! polyphonic (read) && legato (read); }
/** AT LIMIT applies: a single voice with NOTE legato is taken over, never killed or stolen. */
template <class Read>
bool voiceLimit (Read&& read) noexcept { return polyphonic (read) || ! legato (read); }

}}} // namespace synthyboy_mpc::overlay::masterrules
