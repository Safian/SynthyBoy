// SynthyBoy - MPC shell: where the sound of a voice goes, as far as the controls of the pages depend on it: which filter gets a signal, what ROUTING and ENV 1 of a filter change, which warp has a silent
// modulator. The pages dim a control by these functions; they follow core/engine/voice/voice.cpp (route, runFilter, toMain).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <string>

#include "../../core/engine/osc/warp.h"
#include "ui_bind.h"

namespace synthyboy_mpc { namespace overlay { namespace signalrules {

/** A source that is on has filter `f` (1, 2) as its destination. */
inline bool fedBySource (const IInstanceView& v, int f) noexcept
{
    for (const char* source : { "osc1", "osc2", "osc3", "osc4", "noise" })
    {
        const std::string key (source);
        if (uibind::choiceOf (v, key + ".on") == 0)
            continue;
        const int to = uibind::choiceOf (v, key + ".destination");   // 0 Filter 1, 1 Filter 2, 2 both, 5 the blend of both
        if (to == f - 1 || to == 2 || to == 5)
            return true;
    }
    return false;
}

/** The filter whose output is the input of the other one in series; 0 in parallel. */
inline int firstInSeries (const IInstanceView& v) noexcept { return uibind::choiceOf (v, "filter.routing"); }

/** Filter `f` gets a signal, also from the other filter in series. */
inline bool fed (const IInstanceView& v, int f) noexcept { return fedBySource (v, f) || (firstInSeries (v) == 3 - f && fedBySource (v, 3 - f)); }

/** The output of filter `f` also goes to a bus. */
inline bool tapped (const IInstanceView& v, int f) noexcept
{
    const std::string key = "filter" + std::to_string (f);
    const auto send = [&] (const char* name) { const int p = uibind::indexOfKey (key + name); return p >= 0 && v.param (p) > 0.0f; };
    return send (".bus1_send") || send (".bus2_send");
}

/** ENV 1 of filter `f` gates something: the first filter in series has no output of its own but its sends. */
inline bool envelopeApplies (const IInstanceView& v, int f) noexcept { return firstInSeries (v) != f || tapped (v, f); }

/** What leaves the filters is gated and sent alike, and nothing is tapped: with both off it does not matter which of them a signal passes. */
inline bool outputsAlike (const IInstanceView& v) noexcept
{
    return uibind::choiceOf (v, "filter1.env1") == uibind::choiceOf (v, "filter2.env1") && uibind::choiceOf (v, "filter1.destination") == uibind::choiceOf (v, "filter2.destination")
        && ! tapped (v, 1) && ! tapped (v, 2);
}

/** ROUTING changes the sound: two filters in a row, a source that would reach the filter that is on through the other one, or outputs that differ. A filter that is off passes its input as it is. */
inline bool routingApplies (const IInstanceView& v) noexcept
{
    const bool on1 = uibind::choiceOf (v, "filter1.on") != 0, on2 = uibind::choiceOf (v, "filter2.on") != 0;
    return (on1 && on2) || (on1 && fedBySource (v, 2)) || (on2 && fedBySource (v, 1)) || ! outputsAlike (v);
}

/** The balance between the two filters changes the sound. */
inline bool blendApplies (const IInstanceView& v) noexcept
{
    return uibind::choiceOf (v, "filter1.on") != 0 || uibind::choiceOf (v, "filter2.on") != 0 || ! outputsAlike (v);
}

/** The warp `type` of oscillator `osc` (0 .. 3) reads a modulator that is silent, and does nothing. The RM warps of Noise, Osc 4 and the filters multiply with it, so silence still acts there. */
inline bool warpSilent (const IInstanceView& v, int osc, int type) noexcept
{
    namespace s = synthyboy::synth;
    if (type >= s::kWarpRmNoise && type <= s::kLastCrossWarp)
        return false;
    int source = s::warpCrossSource (type), from = s::warpSourceOscillator (osc, type);   // 0, 1, 3: another oscillator, 2 Noise, 4, 5 the filters
    if (const int spectral = s::spectralCrossSource (type); spectral >= 0)
    {
        source = spectral;
        from = spectral == 0 ? (osc == 0 ? 1 : 0) : spectral == 1 ? (osc < 2 ? 2 : 1) : -1;
    }
    if (from >= 0)
        return uibind::choiceOf (v, "osc" + std::to_string (from + 1) + ".on") == 0;
    if (source == 2)
        return uibind::choiceOf (v, "noise.on") == 0;
    return source >= 4 && ! fed (v, source - 3);
}

}}} // namespace synthyboy_mpc::overlay::signalrules
