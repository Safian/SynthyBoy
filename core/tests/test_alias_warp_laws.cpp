// SynthyBoy - engine tests: the curves and phase laws of the oscillator warps, and the render of the oversampled path in parts.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "osc/wavetable_bank.h"
#include "osc/wt_osc.h"
#include "test_runner.h"

using namespace synthyboy;
using namespace synthyboy::synth;

namespace
{
constexpr double kTestFs = 44100.0;
constexpr float kSyncAmount = 0.6356f; // the ratio 1 + 15 a^3 = 4.85

Wavetable makeSawTable()
{
    constexpr double kPiLocal = 3.14159265358979323846;
    std::vector<std::vector<float>> cc (1, std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f));
    std::vector<std::vector<float>> ss = cc;
    for (int h = 1; h < Wavetable::kHarmonics; ++h)
        ss[0][static_cast<size_t> (h)] = static_cast<float> (-2.0 / (kPiLocal * static_cast<double> (h)));
    Wavetable wt;
    wt.build (cc, ss, true);
    return wt;
}

std::vector<float> renderSplit (const Wavetable& wt, int note, int warpType, float amount, bool fastMath, bool scalarWarp, size_t periods, int splitFirst)
{
    WtOsc osc;
    osc.prepareMorph();
    Rng rng;
    osc.start (0.0f, 0.0f, rng);

    OscTick t;
    t.wt = &wt;
    t.semis = static_cast<float> (note);
    t.voices = 1;
    t.level = 1.0f;
    t.warp[0] = warpType;
    t.warpAmount[0] = amount;
    t.active = true;
    t.fastMath = fastMath;
    t.scalarWarp = scalarWarp;

    const size_t total = periods * kControlPeriod;
    std::vector<float> outL (total, 0.0f), outR (total, 0.0f);
    for (size_t p = 0; p < periods; ++p)
    {
        t.jump = (p == 0);
        osc.update (t, kTestFs, rng);
        const size_t base = p * kControlPeriod;
        if (splitFirst <= 0 || splitFirst >= kControlPeriod)
        {
            osc.render (0, kControlPeriod, outL.data() + base, outR.data() + base, nullptr, kTestFs);
        }
        else
        {
            osc.render (0, splitFirst, outL.data() + base, outR.data() + base, nullptr, kTestFs);
            osc.render (splitFirst, kControlPeriod - splitFirst, outL.data() + base + splitFirst, outR.data() + base + splitFirst, nullptr, kTestFs);
        }
    }
    return outL;
}

} // namespace

TEST (warp_laws_curves_match_measured_reference_points)
{
    const auto sample = [] (int type, float x, float amount)
    {
        return warpSample (type, x, amount);
    };
    CHECK_EQ (sample (kWarpDistTube, 0.375f, 0.0f), 0.375f);
    CHECK_NEAR (sample (kWarpDistTube, 0.5f, 0.5f), 0.664f, 0.004f);
    CHECK_NEAR (sample (kWarpDistSineShaper, 0.25f, 0.25f), 0.943f, 0.004f);
    CHECK_NEAR (sample (kWarpDistSineShaper, 0.75f, 0.5f), -0.719f, 0.004f);
    CHECK_EQ (sample (kWarpDistSoftSat, 0.4f, 0.0f), 0.4f);
    CHECK_NEAR (sample (kWarpDistSoftSat, 0.5f, 0.25f), 0.875f, 0.003f);
    CHECK_EQ (sample (kWarpDistSoftSat, 0.3f, 0.5f), 1.0f);
    // Soft Clip: one curve F of the input scaled by 1 + 3 amount^3 measured at nine amounts: F (0.5) = 0.5031, F (1) = 0.836, F (1.5) = 1.004, F (3) = 1.220, odd
    CHECK_NEAR (sample (kWarpDistSoftClip, 0.5f, 0.0f), 0.5031f, 0.006f);
    CHECK_NEAR (sample (kWarpDistSoftClip, 0.25f, 1.0f), 0.836f, 0.006f);
    CHECK_NEAR (sample (kWarpDistSoftClip, -0.375f, 1.0f), -1.004f, 0.006f);
    CHECK_NEAR (sample (kWarpDistSoftClip, 0.75f, 1.0f), 1.220f, 0.006f);
    // Diode 2: the reference output over the scaled input u = x (1 + 19 amount) from a sine of amplitude 0.005 .. 1 at amounts 0 and 1: F (0.1) = 0.1078, F (1) = 0.8406,
    // F (-1) = -0.9189, F (2) = 0.6955, F (-2) = -0.9382, the plateau 0.5700 above and -0.6760 below u = 2.6
    CHECK_NEAR (sample (kWarpDistDiode2, 0.005f, 1.0f), 0.1078f, 0.004f);
    CHECK_NEAR (sample (kWarpDistDiode2, 0.05f, 1.0f), 0.8406f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2, -0.05f, 1.0f), -0.9189f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2, 0.1f, 1.0f), 0.6955f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2, -0.1f, 1.0f), -0.9382f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2, 0.5f, 1.0f), 0.5700f, 0.003f);
    CHECK_NEAR (sample (kWarpDistDiode2, -0.5f, 1.0f), -0.6760f, 0.003f);
    CHECK_EQ (sample (kWarpDistDiode2, 0.0f, 0.5f), 0.0f);
    // Diode 1: odd, the identity at amount 0, small-signal gain 1 + 152 a up to a = 0.125: F (0.005; 0.05) = 0.0409, F (0.02; 0.5) = 0.3605, F (0.02; 1) = 0.7027, F (1; 1) = 0.9812
    CHECK_NEAR (sample (kWarpDistDiode1, 0.375f, 0.0f), 0.375f, 0.002f);
    CHECK_NEAR (sample (kWarpDistDiode1, 0.005f, 0.05f), 0.0409f, 0.004f);
    CHECK_NEAR (sample (kWarpDistDiode1, 0.02f, 0.5f), 0.3605f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode1, 0.02f, 1.0f), 0.7027f, 0.03f);   // steep part: the table cell is 0.002 wide
    CHECK_NEAR (sample (kWarpDistDiode1, 1.0f, 1.0f), 0.9812f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode1, -0.02f, 1.0f), -0.7027f, 0.03f);
    for (const int type : { kWarpDistTube, kWarpDistSineShaper, kWarpDistSoftSat, kWarpDistSoftClip })
    {
        CHECK (warpIsSampleDomain (type));
        CHECK_EQ (sample (type, -0.25f, 0.3f), -sample (type, 0.25f, 0.3f));
    }
}

// Sync reads the amount as a hard sync ratio 1 + 15 a^3 (read from the harmonic amplitudes of a sine table).
TEST (warp_laws_sync_ratio_is_one_plus_fifteen_amount_cubed)
{
    float window = 1.0f;
    // the phase map is frac (p * ratio): read at p 0.04 so that the map stays below one cycle
    const auto ratioOf = [&] (float a) { return warpPhase (kWarpSync, 0.04f, a, 0.0f, 0.0f, window) / 0.04f; };
    CHECK_NEAR (ratioOf (0.14f), 1.04f, 0.01f);
    CHECK_NEAR (ratioOf (0.3f), 1.40f, 0.02f);
    CHECK_NEAR (ratioOf (0.5f), 2.83f, 0.06f);
    CHECK_NEAR (ratioOf (0.7f), 6.13f, 0.1f);
    CHECK_NEAR (warpBandwidthFactor (kWarpSync, 1.0f), 16.0f, 1.0e-4f);
}

// The Bend phase maps (docs/dsp-knowledge/warps.md): per half cycle y / (1 - y) = c x / (1 - x), c = (1 + 0.8 b) / (1 - 0.8 b). In the middle of the half (p = 0.25, x = 1/2)
// y = c / (1 + c) = (1 + 0.8 b) / 2, so the read phase is 0.25 (1 + 0.8 b).
TEST (warp_laws_bend_phase_maps_follow_the_law)
{
    const auto phase = [] (int type, float p, float a)
    {
        float window = 1.0f;
        return warpPhase (type, p, a, 0.0f, 0.0f, window);
    };
    for (const float a : { 0.25f, 0.5f, 0.73f, 1.0f })
    {
        CHECK_NEAR (phase (kWarpBendPlus, 0.25f, a), 0.25f * (1.0f - 0.8f * a), 1.0e-5f);
        CHECK_NEAR (phase (kWarpBendMinus, 0.25f, a), 0.25f * (1.0f + 0.8f * a), 1.0e-5f);
    }
    CHECK_NEAR (phase (kWarpBendBoth, 0.25f, 0.5f), 0.25f, 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendBoth, 0.25f, 0.25f), phase (kWarpBendPlus, 0.25f, 0.5f), 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendBoth, 0.25f, 0.75f), phase (kWarpBendMinus, 0.25f, 0.5f), 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendPlus, 0.0f, 1.0f), 0.0f, 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendPlus, 0.5f, 1.0f), 0.5f, 1.0e-5f);
}

TEST (warp_laws_sample_domain_class)
{
    CHECK (warpIsSampleDomain (kWarpDistHardClip));
    CHECK (warpIsSampleDomain (kWarpDistTube));
    CHECK (warpIsSampleDomain (kWarpDistSoftSat));
    CHECK (!warpIsSampleDomain (kWarpQuantize));
    CHECK (!warpIsSampleDomain (kWarpRmA));
    CHECK (!warpIsSampleDomain (kWarpAmA));
    CHECK (!warpIsSampleDomain (kWarpSync));
    CHECK (!warpIsSampleDomain (kWarpNone));
}

TEST (warp_laws_block_splits_and_the_scalar_form_are_bit_identical)
{
    const Wavetable saw = makeSawTable();
    for (const bool fastMath : { false, true })
        for (const int type : { kWarpSync, kWarpDistTube, kWarpDistSineFold, kWarpFlip })
        {
            const std::vector<float> full = renderSplit (saw, 84, type, kSyncAmount, fastMath, false, 2048, 0);
            for (const int first : { 1, 7 })
            {
                const std::vector<float> split = renderSplit (saw, 84, type, kSyncAmount, fastMath, false, 2048, first);
                CHECK (std::memcmp (full.data(), split.data(), full.size() * sizeof (float)) == 0);
            }
            const std::vector<float> scalar = renderSplit (saw, 84, type, kSyncAmount, fastMath, true, 2048, 0);
            CHECK (std::memcmp (full.data(), scalar.data(), full.size() * sizeof (float)) == 0);
        }
}

// The pole of a moving amount: one time constant after a step from 0 to 0.8 a Bend is at 63 % of the amount, FM and PD at 63 % of the depth a^4, Sync is there at once.
TEST (warp_laws_the_amount_pole_works_on_the_depth_of_fm_and_pd)
{
    const auto after = [] (int type, float target)
    {
        float a = 0.0f;
        for (int i = 0; i < 100; ++i)
            a = smoothWarpAmount (type, a, target, 1.0f - std::exp (-0.01f));
        return a;
    };
    const float part = 1.0f - std::exp (-1.0f);
    CHECK_NEAR (after (kWarpBendPlus, 0.8f), 0.8f * part, 1.0e-4f);
    for (const int type : { kWarpFmTzA, kWarpFmLinB, kWarpPdA, kWarpPdB })
        CHECK_NEAR (after (type, 0.8f), 0.8f * std::pow (part, 0.25f), 1.0e-4f);
    CHECK_NEAR (after (kFirstCrossWarp, 0.8f), 0.8f * std::pow (part, 0.125f), 1.0e-4f); // FM from the Noise
    float a = 0.8f;
    for (int i = 0; i < 4000; ++i)
        a = smoothWarpAmount (kWarpPdA, a, 0.0f, 1.0f - std::exp (-0.01f));
    CHECK (a < 1.0e-4f);
    CHECK_EQ (smoothWarpAmount (kWarpSync, 0.1f, 0.8f, 0.01f), 0.8f);
}
