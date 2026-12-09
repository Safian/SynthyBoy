// SynthyBoy - engine: the position law of the Low Cut of an imported reverb (source knob position x 0 .. 1 against the corner in Hz), one source for the importer and for the route of the unit.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace synthyboy
{
namespace synth
{

/** The corner of the Low Cut (the pre low cut of ours) at the knob position x of an imported reverb. `reverbType` is the value of reverb.type (1 Plate, 3 Vintage, 4 Space, the others Hall):
    Plate 20 + 24000 x^3 and Hall 20 x 600^(x^2) are fitted on the source (round 21); Vintage and Space are the one pole corners measured on noise through the source at positions 0.05 .. 1
    (Vintage 80 Hz at 0.5, 763 Hz at 1; Space 82 Hz and 1019 Hz): 20 + B (exp (b x) - 1) with B = 5.76 and b = 4.87 (Vintage), B = 4.40 and b = 5.43 (Space), within 6 percent of the
    measured corners from 0.35 up (m-531). Capped at the 12 kHz of the parameter. */
inline float classicReverbLowCutHz (float reverbType, float x) noexcept
{
    x = std::clamp (x, 0.0f, 1.0f);
    float hz;
    if (reverbType > 0.5f && reverbType < 1.5f) hz = 20.0f + 24000.0f * x * x * x;
    else if (reverbType > 2.5f && reverbType < 3.5f) hz = 20.0f + 5.76f * (std::exp (4.87f * x) - 1.0f);
    else if (reverbType > 3.5f && reverbType < 4.5f) hz = 20.0f + 4.40f * (std::exp (5.43f * x) - 1.0f);
    else hz = 20.0f * std::pow (600.0f, x * x);
    return std::min (12000.0f, hz);
}

/** The knob position x of a stored corner (the inverse of classicReverbLowCutHz). */
inline float classicReverbLowCutPosition (float reverbType, float hz) noexcept
{
    hz = std::max (hz, 20.0f);
    if (reverbType > 0.5f && reverbType < 1.5f) return std::cbrt (std::clamp ((hz - 20.0f) / 24000.0f, 0.0f, 1.0f));
    if (reverbType > 2.5f && reverbType < 3.5f) return std::clamp (std::log (1.0f + (hz - 20.0f) / 5.76f) / 4.87f, 0.0f, 1.0f);
    if (reverbType > 3.5f && reverbType < 4.5f) return std::clamp (std::log (1.0f + (hz - 20.0f) / 4.40f) / 5.43f, 0.0f, 1.0f);
    return std::sqrt (std::clamp (std::log (hz / 20.0f) / std::log (600.0f), 0.0f, 1.0f));
}

} // namespace synth
} // namespace synthyboy
