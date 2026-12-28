// SynthyBoy - engine tests: X-Shaper transfer curves in Distortion.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "alias_dist_support.h"
#include "osc/content_set.h"
#include "synthyboy/content_state.h"
#include "test_runner.h"

using namespace synthyboy;

namespace
{
constexpr float kFull = synth::kDistortionFullScale;

/** The last sample of a constant input of x. */
float settled (int type, float drive, const float* a, const float* b, float x)
{
    synth::Distortion d;
    d.prepare (aliasfx::kFs);
    d.set (aliasfx::params (type, drive));
    d.setShaper (a, b);
    return aliasfx::run (d, std::vector<float> (512, x)).back();
}
} // namespace

TEST (alias_dist_shaper_constant_curves)
{
    StateContent c;
    c.shaperA = c.shaperB = { ContentPoint (0.0f, 0.5f), ContentPoint (1.0f, 0.5f) };
    const auto set = synth::ContentSet::build (c, nullptr);
    const float* y = set->shaper[0].data();
    for (const float drive : { 0.0f, 0.5f, 1.0f })
    {
        CHECK_NEAR (settled (synth::kDistXShaper, drive, y, y, 0.3f), 0.5f * kFull, 2e-3);
        CHECK_NEAR (settled (synth::kDistXShaper, drive, y, y, -0.3f), -0.5f * kFull, 2e-3);
    }
}

TEST (alias_dist_shaper_identity_null_pointers)
{
    // no curve drawn: a straight line, clipped at the full scale, whatever the drive
    for (const int type : { synth::kDistXShaper, synth::kDistXShaperAsym })
    {
        CHECK_NEAR (settled (type, 0.7f, nullptr, nullptr, 0.3f), 0.3f, 2e-3);
        CHECK_NEAR (settled (type, 0.7f, nullptr, nullptr, 1.7f), kFull, 2e-3);
    }
}

TEST (alias_dist_shaper_morph)
{
    // A = 0, B = 1: the drive is the morph from A to B
    StateContent c;
    c.shaperA = { ContentPoint (0.0f, 0.0f), ContentPoint (1.0f, 0.0f) };
    c.shaperB = { ContentPoint (0.0f, 1.0f), ContentPoint (1.0f, 1.0f) };
    const auto set = synth::ContentSet::build (c, nullptr);
    for (const float drive : { 0.0f, 0.5f, 1.0f })
    {
        CHECK_NEAR (settled (synth::kDistXShaper, drive, set->shaper[0].data(), set->shaper[1].data(), 0.3f), drive * kFull, 2e-3);
        CHECK_NEAR (settled (synth::kDistXShaper, drive, set->shaper[0].data(), set->shaper[1].data(), -0.3f), -drive * kFull, 2e-3);
    }
}

TEST (alias_dist_shaper_aliasing_suppression)
{
    StateContent c;
    c.shaperA = c.shaperB = { ContentPoint (0.0f, 0.0f), ContentPoint (0.1f, 1.0f), ContentPoint (1.0f, 1.0f) };
    const auto set = synth::ContentSet::build (c, nullptr);
    const float* curves[2] = { set->shaper[0].data(), set->shaper[1].data() };
    const std::vector<float> in = aliasfx::sine (0.5);

    synth::Distortion d;
    d.prepare (aliasfx::kFs);
    d.set (aliasfx::params (synth::kDistXShaper, 0.0f));
    d.setShaper (curves[0], curves[1]);
    const std::vector<float> y = aliasfx::run (d, in);

    // the same curve applied at the host rate
    std::vector<float> naiveOut (in.size());
    for (size_t i = 0; i < in.size(); ++i)
        naiveOut[i] = synth::distortionCurve<synth::kDistXShaper> (in[i] * (0.5f / kFull), 2.0f, 0.0f, curves) * kFull;

    const aliasm::Result on = aliasm::measure (y.data() + aliasfx::kSkip, aliasfx::kN, aliasfx::f0(), aliasfx::kFs);
    const aliasm::Result naive = aliasm::measure (naiveOut.data() + aliasfx::kSkip, aliasfx::kN, aliasfx::f0(), aliasfx::kFs);
    std::printf ("    steep X-Shaper: alias at the host rate %.2f dB, oversampled %.2f dB\n", naive.aliasDb, on.aliasDb);
    CHECK (on.aliasDb <= naive.aliasDb - 6.0);
}
