// SynthyBoy - engine tests: the oversampled Distortion: aliasing, latency, drive ramp, block size and reset.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "alias_dist_support.h"
#include "test_runner.h"

using namespace synthyboy;

TEST (alias_dist_os_lowers_the_aliasing_of_the_hard_clip)
{
    const std::vector<float> in = aliasfx::sine();
    synth::Distortion d;
    d.prepare (aliasfx::kFs);
    d.set (aliasfx::params (synth::kDistHardClip, 1.0f));
    const std::vector<float> y = aliasfx::run (d, in);

    // the same curve applied at the host rate
    const synth::DistortionDrive k = synth::distortionDrive (synth::kDistHardClip, 1.0f, static_cast<float> (aliasfx::kFs));
    std::vector<float> naive (in.size());
    for (size_t i = 0; i < in.size(); ++i)
        naive[i] = synth::distortionCurve<synth::kDistHardClip> (in[i] * (0.5f / synth::kDistortionFullScale), k.g, k.h, nullptr) * synth::kDistortionFullScale;

    const aliasm::Result on = aliasm::measure (y.data() + aliasfx::kSkip, aliasfx::kN, aliasfx::f0(), aliasfx::kFs);
    const aliasm::Result off = aliasm::measure (naive.data() + aliasfx::kSkip, aliasfx::kN, aliasfx::f0(), aliasfx::kFs);
    std::printf ("    alias at the host rate %.2f dB, oversampled %.2f dB, harm %.2f / %.2f\n", off.aliasDb, on.aliasDb, off.harmDb, on.harmDb);
    CHECK (on.aliasDb <= off.aliasDb - 6.0);
    CHECK (std::fabs (on.harmDb - off.harmDb) < 1.0);
}

TEST (alias_dist_os_dry_and_wet_delay)
{
    CHECK_EQ (synth::Distortion::kLatency, 7);
    std::vector<float> impulse (64, 0.0f);
    impulse[0] = 0.25f;

    for (int type = 0; type < synth::kNumDistortionTypes; ++type)
    {
        // the dry part is delayed for every type
        synth::Distortion dry;
        dry.prepare (aliasfx::kFs);
        dry.set (aliasfx::params (type, 0.25f, 0.0f));
        const std::vector<float> x = aliasfx::run (dry, impulse);
        for (size_t i = 0; i < x.size(); ++i)
            CHECK_EQ (x[i], i == 7 ? 0.25f : 0.0f);

        // the wet part of the oversampled types has the same delay (Diode 2 is silent at drive 0; Bit crush, Down sample and Overdrive run at the host rate)
        if (type == synth::kDistBitCrush || type == synth::kDistDownSample || type == synth::kDistOverdrive)
            continue;
        synth::Distortion wet;
        wet.prepare (aliasfx::kFs);
        wet.set (aliasfx::params (type, type == synth::kDistDiode2 ? 0.05f : 0.0f));
        const std::vector<float> y = aliasfx::run (wet, impulse);
        const auto peak = std::max_element (y.begin(), y.end(), [] (float a, float b) { return std::fabs (a) < std::fabs (b); });
        CHECK_EQ (static_cast<int> (peak - y.begin()), synth::Distortion::kLatency);
    }
}

TEST (alias_dist_os_drive_ramps_across_the_period)
{
    constexpr int period = 32;
    auto runPeriods = [] (int type, float driveA, float driveB, int jumpPeriod, int periods)
    {
        synth::Distortion d;
        d.prepare (aliasfx::kFs);
        std::vector<float> out;
        for (int k = 0; k < periods; ++k)
        {
            d.set (aliasfx::params (type, k >= jumpPeriod ? driveB : driveA));
            std::vector<float> l (period), r (period);
            for (int i = 0; i < period; ++i)
                l[i] = r[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (k * period + i) / static_cast<float> (aliasfx::kFs));
            d.process (l.data(), r.data(), period, 0, period);
            out.insert (out.end(), l.begin(), l.end());
        }
        return out;
    };

    // a full drive step on a constant input moves the output gradually
    {
        synth::Distortion d;
        d.prepare (aliasfx::kFs);
        std::vector<float> y;
        for (int k = 0; k < 6; ++k)
        {
            d.set (aliasfx::params (synth::kDistSoftClip, k < 2 ? 0.0f : 1.0f));
            std::vector<float> l (period, 0.3f), r (l);
            d.process (l.data(), r.data(), period, 0, period);
            y.insert (y.end(), l.begin(), l.end());
        }
        const float before = y[2 * period - 1], after = y[5 * period - 1];
        float maxStep = 0.0f;
        for (size_t i = 2 * period; i < y.size(); ++i)
            maxStep = std::max (maxStep, std::fabs (y[i] - y[i - 1]));
        CHECK (after - before > 0.3f);
        CHECK (maxStep < 0.1f * (after - before));
    }

    // settled after the ramp: the same as with the new drive from the start
    for (const int type : { synth::kDistSoftClip, synth::kDistHardClip, synth::kDistLinearFold, synth::kDistTube, synth::kDistStompBox })
    {
        const std::vector<float> jumped = runPeriods (type, 0.1f, 0.5f, 100, 300), steady = runPeriods (type, 0.5f, 0.5f, 0, 300);
        float maxDiff = 0.0f;
        for (size_t i = 104 * period; i < jumped.size(); ++i)
            maxDiff = std::max (maxDiff, std::fabs (jumped[i] - steady[i]));
        CHECK (maxDiff < 1.0e-4f);
    }

    // a still drive with periods has the bits of a run without them
    for (const int type : { synth::kDistSoftClip, synth::kDistBitCrush, synth::kDistDownSample, synth::kDistXShaper })
    {
        const std::vector<float> withPeriods = runPeriods (type, 0.4f, 0.4f, 0, 50);
        synth::Distortion d;
        d.prepare (aliasfx::kFs);
        d.set (aliasfx::params (type, 0.4f));
        std::vector<float> in (period * 50);
        for (size_t i = 0; i < in.size(); ++i)
            in[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (aliasfx::kFs));
        CHECK (aliasfx::same (aliasfx::run (d, in, in.size()), withPeriods));
    }
}

TEST (alias_dist_os_is_block_size_independent_and_reset_is_complete)
{
    std::vector<float> in (4096);
    aliasfx::Lcg rng (987654321u);
    for (auto& v : in)
        v = 0.8f * rng.sample();
    const std::vector<float> first (in.begin(), in.begin() + 1000), second (in.begin() + 1000, in.begin() + 2000);

    for (int type = 0; type < synth::kNumDistortionTypes; ++type)
    {
        const synth::Distortion::Params p = aliasfx::params (type, 0.4f, 0.5f);
        auto runChunked = [&] (size_t chunk)
        {
            synth::Distortion d;
            d.prepare (aliasfx::kFs);
            d.set (p);
            return aliasfx::run (d, in, chunk);
        };
        const std::vector<float> a = runChunked (32);
        CHECK (aliasfx::same (a, runChunked (7)));
        CHECK (aliasfx::same (a, runChunked (128)));

        synth::Distortion warm, fresh;
        warm.prepare (aliasfx::kFs);
        fresh.prepare (aliasfx::kFs);
        warm.set (p);
        fresh.set (p);
        (void) aliasfx::run (warm, first);
        warm.reset();
        warm.set (p);
        CHECK (aliasfx::same (aliasfx::run (warm, second), aliasfx::run (fresh, second)));
    }
}
