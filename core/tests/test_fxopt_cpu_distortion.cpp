// SynthyBoy - core tests: the filter of the Distortion damps with the spec law.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "fx/fx_effects.h"
#include "synthyboy/aa_switch.h"
#include "test_runner.h"

using namespace synthyboy::own;

// the filter damping is k = 1 / Q with Q = 0.5 + 15.5 r^3 (docs/engine-spec/06-effects.md:81), so the band pass peak at the cutoff grows with the resonance
// (measured here as the steady state amplitude of a sine at the cutoff).
namespace
{
float bandPeak (float resonance)
{
    synthyboy::aa::setOff (0u);
    Distortion d;
    d.prepare (48000.0);
    Distortion::Params p;
    p.type = 0; p.driveDb = 0.0f;
    p.cutoff = 1000.0f; p.resonance = resonance; p.blend = 0.0f; p.order = 1; p.mix = 1.0f;
    d.set (p);
    std::vector<float> l (48000), r (48000);
    for (int i = 0; i < 48000; ++i) l[i] = r[i] = 0.02f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / 48000.0f);
    d.process (l.data(), r.data(), 48000);
    float pk = 0.0f;
    for (int i = 40000; i < 48000; ++i) pk = std::max (pk, std::fabs (l[i]));
    return pk;
}
} // namespace

TEST (distortion_filter_q_follows_the_spec_law)
{
    const float lo = bandPeak (0.0f), mid = bandPeak (0.5f), hi = bandPeak (1.0f);
    std::printf ("distortion band peak r 0 / 0.5 / 1: %g %g %g\n", static_cast<double> (lo), static_cast<double> (mid), static_cast<double> (hi));
    CHECK (hi > mid * 1.5f); // spec Q at 0.5 is 2.4, the old k = 2 - 1.9 r gave Q 0.95
    CHECK (hi > lo * 5.0f);
}
