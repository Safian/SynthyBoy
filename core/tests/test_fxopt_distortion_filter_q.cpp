// SynthyBoy - core tests: the filter of the Distortion has the resonance law Q = 0.5 + 15.5 r^3.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "fx/fx_effects.h"
#include "synthyboy/aa_switch.h"
#include "test_runner.h"

using namespace synthyboy::synth;

// The low pass of a trapezoidal state variable filter has the gain Q at its (prewarped) cutoff and the phase -90 degrees whatever Q is. With the filter after the shaper
// (order 2) and a 0.02 sine at the cutoff the shaper is the same for every resonance, so the steady state peak at resonance r over the peak at r = 0 is Q (r) / Q (0) exactly,
// sampled at the same phases (1 kHz at 48 kHz: 48 samples per period, the same -90 degrees for every r).
namespace
{
float lowPassPeakAtCutoff (float resonance)
{
    synthyboy::aa::setOff (0u);
    Distortion d;
    d.prepare (48000.0);
    Distortion::Params p;
    p.type = 0; p.driveDb = 0.0f;
    p.cutoff = 1000.0f; p.resonance = resonance; p.blend = 0.0f; p.order = 2; p.mix = 1.0f;
    d.set (p);
    std::vector<float> l (48000), r (48000);
    for (int i = 0; i < 48000; ++i) l[i] = r[i] = 0.02f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / 48000.0f);
    d.process (l.data(), r.data(), 48000);
    float pk = 0.0f;
    for (int i = 40000; i < 48000; ++i) pk = std::max (pk, std::fabs (l[i])); // the decay time 2 Q / w0 is at most 245 samples (Q 16): settled long before frame 40000
    return pk;
}

float specQ (float r) { return 0.5f + 15.5f * r * r * r; }
} // namespace

TEST (distortion_filter_q_follows_the_spec_law)
{
    const float base = lowPassPeakAtCutoff (0.0f);
    CHECK (base > 0.0f);
    for (const float r : { 0.25f, 0.5f, 0.75f, 1.0f })
    {
        const float measured = lowPassPeakAtCutoff (r) / base, expected = specQ (r) / specQ (0.0f);
        std::printf ("    resonance %.2f: peak ratio %.4f, Q ratio %.4f\n", static_cast<double> (r), static_cast<double> (measured), static_cast<double> (expected));
        // 0.2 %: the ratio is exact in theory, what is left is float rounding of the filter states (below 0.03 % on Apple arm64); a law off by one coefficient
        // (k = 2 - 1.9 r gives Q 0.95 at r 0.5 against 2.44) misses by far more
        CHECK_NEAR (measured, expected, 0.002 * expected);
    }
}
