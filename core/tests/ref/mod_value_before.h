// SynthyBoy - core tests: modulatedValue () as it was before the log2 of the base value was split off for ModValueMemo (T-051): kept verbatim (mod_matrix.cpp of develop
// 9485b1a4c) for the bit comparison in test_own_voice_opt.cpp.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "dsp/fastmath.h"
#include "matrix/mod_matrix.h"

namespace mod_before
{
using namespace synthyboy;
using namespace synthyboy::own;

inline float modulatedValue (const ParamInfo& info, const DestLaw& law, float base, float delta, bool fast) noexcept
{
    // tier low (fast): log2 / exp2 by the polynomials of dsp/fastmath.h (absolute error below 6e-8 in log2, below 1e-8 relative in exp2)
    auto lg2 = [fast] (float x) noexcept { return fast ? fastmath::log2 (x) : std::log2 (x); };
    auto ex2 = [fast] (float x) noexcept { return fast ? fastmath::exp2 (x) : std::exp2 (x); };
    switch (law.kind)
    {
        case DestKind::volume:
        {
            const float db0 = std::min (base, 6.0f);
            const float c = (db0 <= -60.0f ? 0.0f : (db0 + 80.0f) * (db0 + 80.0f)) + delta;
            return c <= 0.0f ? -120.0f : std::sqrt (c) - 80.0f;
        }
        case DestKind::sqrtLevel:
        {
            const float c = std::sqrt (std::max (base * 0.01f * (law.width > 1.5f ? 100.0f : 1.0f), 0.0f)) + delta; // detune: sqrt of the percent
            const float v = c > 0.0f ? c * c : 0.0f;
            return law.width > 1.5f ? v : v * 100.0f;
        }
        case DestKind::quart:
        {
            const float c = std::sqrt (std::sqrt (std::max (base, 0.0f) * law.scale)) + delta;
            const float c2 = c > 0.0f ? c * c : 0.0f;
            return (law.scale == 1.0f) ? (c2 * c2) : (fast ? c2 * c2 * law.invScale : c2 * c2 / law.scale);
        }
        case DestKind::log2Seconds:
        {
            const float c = lg2 (std::max (base, 1.0e-3f) * 0.001f) + delta;
            return ex2 (std::clamp (c, -30.0f, 10.0f)) * 1000.0f;
        }
        case DestKind::log2Hz:
        {
            const float c = lg2 (std::max (base, 1.0e-4f)) + delta;
            return ex2 (std::clamp (c, -14.0f, 14.0f));
        }
        case DestKind::note:
        {
            const float c = 12.0f * lg2 (std::max (base, 1.0f) * (1.0f / 8.1757989156f)) + delta;
            return 8.1757989156f * ex2 (std::clamp (c, 0.0f, 160.0f) * (1.0f / 12.0f));
        }
        default:
            return (law.scale == 1.0f) ? (base + delta) : (fast ? base + delta * law.invScale : base + delta / law.scale);
    }
    (void) info;
}
} // namespace mod_before
