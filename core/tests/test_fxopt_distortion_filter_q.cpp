// SynthyBoy - core tests: the resonance of the filter of the Distortion follows the Q knob.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "fx/fx_effects.h"
#include "test_runner.h"

using namespace synthyboy::synth;

// The low pass of the state variable filter has the gain 1 / damping at its cutoff. With the filter behind the shaper (order 2) and a small sine at the cutoff
// (the shaper is straight there and the cubic terms of the filter are negligible) the steady state peak at knob Q over the peak at Q = 0.5 is damping (0.5) / damping (Q).
namespace
{
float lowPassPeakAtCutoff (float knobQ)
{
    Distortion d;
    d.prepare (48000.0);
    Distortion::Params p;
    p.type = 0; p.drive = 0.0f;
    p.cutoff = 1000.0f; p.resonance = knobQ; p.blend = 0.0f; p.order = 2; p.mix = 1.0f;
    d.set (p);
    std::vector<float> l (48000), r (48000);
    for (int i = 0; i < 48000; ++i) l[i] = r[i] = 0.002f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / 48000.0f);
    d.process (l.data(), r.data(), 48000);
    float pk = 0.0f;
    for (int i = 40000; i < 48000; ++i) pk = std::max (pk, std::fabs (l[i]));
    return pk;
}

/** The fitted damping of the Q knob (fx_distortion.h DistortionFilter::set). */
float damping (float knobQ)
{
    const float s = std::sqrt (knobQ);
    return 1.71746f + s * (-1.50167f + s * (0.90552f + s * (-0.42634f + s * (0.10578f - 0.01026f * s))));
}
} // namespace

TEST (distortion_filter_q_follows_the_fitted_law)
{
    const float base = lowPassPeakAtCutoff (0.5f);
    CHECK (base > 0.0f);
    for (const float q : { 1.95f, 4.0f, 6.0f })
    {
        const float measured = lowPassPeakAtCutoff (q) / base, expected = damping (0.5f) / damping (q);
        std::printf ("    Q knob %.2f: peak ratio %.4f, damping ratio %.4f\n", static_cast<double> (q), static_cast<double> (measured), static_cast<double> (expected));
        CHECK_NEAR (measured, expected, 0.01 * expected); // the discrete filter differs from 1 / damping by the square of its step (below 0.5 %)
    }
}
