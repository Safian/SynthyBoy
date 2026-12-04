// SynthyBoy - core tests: the noise colour generator as it was before the colours became independent of the sample rate (T-022(2)): the constants tuned at 44.1 kHz as
// literals. Kept verbatim (voice.cpp of develop 9485b1a4c) for the bit comparison at 44.1 kHz in test_own_wt_osc_opt.cpp.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

#include "dsp/util.h"

namespace noise_before
{
using synthyboy::own::Rng;

inline float noiseSample (int colour, float* s, Rng& r, float level, bool fast) noexcept
{
    // approximately Gaussian white noise (sum of six uniform numbers), level matched to the reference engine by measurement
    float w;
    if (fast)
    {
        // tier low: the six uniform numbers come from three draws of the generator (a 16 bit uniform number from each half of a draw): the same sum, half the generator work
        const uint32_t x0 = r.next(), x1 = r.next(), x2 = r.next();
        const float u = static_cast<float> (x0 >> 16) + static_cast<float> (x0 & 0xffffu) + static_cast<float> (x1 >> 16) + static_cast<float> (x1 & 0xffffu)
                      + static_cast<float> (x2 >> 16) + static_cast<float> (x2 & 0xffffu);
        w = (u * (1.0f / 65536.0f) - 3.0f) * 0.78f;
    }
    else
        w = (r.uni() + r.uni() + r.uni() + r.uni() + r.uni() + r.uni() - 3.0f) * 0.78f;
    // (the factor 0.78: in band density of the reference, its noise is band limited at the top: bands 20 .. 20 kHz measured +0.7 dB at equal total power)
    switch (colour)
    {
        case 1: // pink (three pole filter of white noise)
        {
            s[0] = 0.99765f * s[0] + w * 0.0990460f;
            s[1] = 0.96300f * s[1] + w * 0.2965164f;
            s[2] = 0.57000f * s[2] + w * 1.0526913f;
            return (s[0] + s[1] + s[2] + w * 0.1848f) * 0.25f * 0.82f;
        }
        case 2: // brown
            s[0] = (s[0] + 0.02f * w) * (1.0f / 1.02f);
            return s[0] * 3.5f * 1.12f;
        case 3: // Geiger counter: sparse clicks
            return r.uni() < 0.0008f ? r.bi() * 6.3f : 0.0f;
        case 4: // tape hiss: high passed white noise
        {
            const float y = (w - s[0]) * 0.5f;
            s[0] = w;
            return y * 0.8f;
        }
        case 5: // vinyl: crackle with a decaying click
        {
            if (r.uni() < 0.0004f)
                s[0] = r.bi();
            s[0] *= 0.96f;
            return (s[0] + (r.uni() < 0.02f ? w * 0.05f : 0.0f)) * 1.93f;
        }
        case 6: // digital hash: sample and hold at a sixth of the rate
        {
            if (--s[1] <= 0.0f)
            {
                s[0] = w;
                s[1] = 6.0f;
            }
            return s[0];
        }
        case 7: // velvet noise
            return r.uni() < 0.015f ? (r.next() & 1u ? 1.76f : -1.76f) : 0.0f;
        case 8: // atmosphere: low passed noise
        {
            s[0] += 0.02f * (w - s[0]);
            s[1] += 0.02f * (s[0] - s[1]);
            return s[1] * 6.0f;
        }
        default:
            return w;
    }
    (void) level;
}
} // namespace noise_before
