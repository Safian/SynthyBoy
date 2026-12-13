// SynthyBoy - engine tests: the ADAA of the sample-domain oscillator warps (dispatcher in warp_adaa.h and WtOsc::sampleAt in wt_osc.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "alias_measure.h"
#include "osc/warp_adaa.h"
#include "osc/wavetable_bank.h"
#include "osc/wt_osc.h"
#include "synthyboy/aa_switch.h"
#include "test_runner.h"

using namespace synthyboy;
using namespace synthyboy::synth;

namespace
{
constexpr double kWarpTestFs = 44100.0;

Wavetable makeSawTable()
{
    std::vector<std::vector<float>> cc (1, std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f));
    std::vector<std::vector<float>> ss = cc;
    for (int h = 1; h < Wavetable::kHarmonics; ++h)
        ss[0][static_cast<size_t> (h)] = 1.0f / static_cast<float> (h);
    Wavetable wt;
    wt.build (cc, ss, true);
    return wt;
}

std::vector<float> renderWtOsc (const Wavetable& wt, int note, int warpType, float amount, float warpPhase, bool lowWarp, size_t totalSamples, const float* remapCurve = nullptr,
                                const float* const* cross = nullptr)
{
    WtOsc osc;
    osc.prepareMorph();
    Rng rng;
    osc.start (0.0f, 0.0f, rng);

    OscTick t;
    t.wt = &wt;
    t.remap = remapCurve;
    t.semis = static_cast<float> (note);
    t.voices = 1;
    t.level = 1.0f;
    t.warp[0] = warpType;
    t.warpSrc[0] = warpCrossSource (warpType);
    t.warpAmount[0] = amount;
    t.warpPhase[0] = warpPhase;
    t.active = true;
    t.lowWarp = lowWarp;
    t.fastMath = lowWarp;

    std::vector<float> outL (totalSamples, 0.0f), outR (totalSamples, 0.0f);
    for (size_t pos = 0; pos < totalSamples; pos += kControlPeriod)
    {
        const int n = static_cast<int> (std::min<size_t> (kControlPeriod, totalSamples - pos));
        t.jump = (pos == 0);
        osc.update (t, kWarpTestFs, rng);
        osc.render (0, n, outL.data() + pos, outR.data() + pos, cross, kWarpTestFs);
    }
    return outL;
}

void printChecksum (int warpType, const char* aaTag, const std::vector<float>& buf)
{
    double sumAbs = 0.0;
    for (const float x : buf)
        sumAbs += static_cast<double> (std::fabs (x));
    const size_t n = buf.size();
    std::printf ("WARP-CHECKSUM warp=%d aa=%s sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", warpType, aaTag, sumAbs,
                 static_cast<double> (buf[n - 8]), static_cast<double> (buf[n - 7]), static_cast<double> (buf[n - 6]), static_cast<double> (buf[n - 5]),
                 static_cast<double> (buf[n - 4]), static_cast<double> (buf[n - 3]), static_cast<double> (buf[n - 2]), static_cast<double> (buf[n - 1]));
}
} // namespace

TEST (alias_warp_adaa_dispatcher_covers_every_sample_domain_warp)
{
    // every sample-domain type is handled by one of the kernels: a step from 0 to 0.8 gives the segment average, which differs from the point law for a law with a slope
    for (int type = kWarpDistTube; type <= kWarpDistSoftSat; ++type)
    {
        CHECK (warpIsSampleDomain (type));
        warpadaa::State s;
        float out = 0.0f;
        const bool handled = warpadaa::stepClip (type, s, 0.0f, 0.5f, false, out) || warpadaa::stepTanh (type, s, 0.0f, 0.5f, false, out) || warpadaa::stepMisc (type, s, 0.0f, 0.5f, false, out);
        CHECK (handled);
    }
    CHECK (warpIsSampleDomain (kWarpQuantize));
}

TEST (alias_warp_adaa_dispatcher_equals_the_kernels_and_falls_back_to_the_law)
{
    warpadaa::State a, b;
    float out = 0.0f;
    (void) warpadaa::step (kWarpDistSoftClip, a, 0.1f, 0.5f, false);
    (void) warpadaa::stepTanh (kWarpDistSoftClip, b, 0.1f, 0.5f, false, out);
    const float viaDispatcher = warpadaa::step (kWarpDistSoftClip, a, 0.7f, 0.5f, false);
    (void) warpadaa::stepTanh (kWarpDistSoftClip, b, 0.7f, 0.5f, false, out);
    CHECK_EQ (viaDispatcher, out);

    // a type no kernel handles: the plain law
    warpadaa::State c;
    CHECK_EQ (warpadaa::step (kWarpSync, c, 0.3f, 0.5f, false), warpSample (kWarpSync, 0.3f, 0.5f, 0.0f, false));

    // Quantize with levels 2 + (1 - a)^2 * 62: a = 0.5 -> 17.5 levels
    warpadaa::State q, r;
    (void) warpadaa::step (kWarpQuantize, q, 0.0f, 0.5f, false);
    (void) warpadaa::stepQuantize (r, 0.0f, 17.5f);
    CHECK_EQ (warpadaa::step (kWarpQuantize, q, 0.4f, 0.5f, false), warpadaa::stepQuantize (r, 0.4f, 17.5f));
}

TEST (classic_wavetable_warps_match_measured_reference_points)
{
    CHECK_EQ (classicWavetableWarp (kWarpDistTube), kWarpDistTubeClassic);
    CHECK_EQ (classicWavetableWarp (kWarpDistSineShaper), kWarpDistSineShaperClassic);
    CHECK_EQ (classicWavetableWarp (kWarpDistSoftSat), kWarpDistSoftSatClassic);
    CHECK_EQ (classicWavetableWarp (kWarpDistSoftClip), kWarpDistSoftClipClassic);
    CHECK_EQ (classicWavetableWarp (kWarpDistDiode2), kWarpDistDiode2Classic);
    CHECK_EQ (classicWavetableWarp (kWarpDistDiode1), kWarpDistDiode1Classic);
    CHECK_EQ (classicWavetableWarp (kWarpSyncVar), kWarpSyncVar);
    const auto sample = [] (int type, float x, float amount)
    {
        return warpSample (type, x, amount, 0.0f);
    };
    CHECK_EQ (sample (kWarpDistTubeClassic, 0.375f, 0.0f), 0.375f);
    CHECK_NEAR (sample (kWarpDistTubeClassic, 0.5f, 0.5f), 0.664f, 0.004f);
    CHECK_NEAR (sample (kWarpDistSineShaperClassic, 0.25f, 0.25f), 0.943f, 0.004f);
    CHECK_NEAR (sample (kWarpDistSineShaperClassic, 0.75f, 0.5f), -0.719f, 0.004f);
    CHECK_EQ (sample (kWarpDistSoftSatClassic, 0.4f, 0.0f), 0.4f);
    CHECK_NEAR (sample (kWarpDistSoftSatClassic, 0.5f, 0.25f), 0.875f, 0.003f);
    CHECK_EQ (sample (kWarpDistSoftSatClassic, 0.3f, 0.5f), 1.0f);
    // Soft Clip (m-524): one curve F of the input scaled by 1 + 3 amount^3 measured at nine amounts: F (0.5) = 0.5031, F (1) = 0.836, F (1.5) = 1.004, F (3) = 1.220, odd
    CHECK_NEAR (sample (kWarpDistSoftClipClassic, 0.5f, 0.0f), 0.5031f, 0.006f);
    CHECK_NEAR (sample (kWarpDistSoftClipClassic, 0.25f, 1.0f), 0.836f, 0.006f);
    CHECK_NEAR (sample (kWarpDistSoftClipClassic, -0.375f, 1.0f), -1.004f, 0.006f);
    CHECK_NEAR (sample (kWarpDistSoftClipClassic, 0.75f, 1.0f), 1.220f, 0.006f);
    // Diode 2 (m-512): the reference output over the scaled input u = x (1 + 19 amount) from a sine of amplitude 0.005 .. 1 at amounts 0 and 1: F (0.1) = 0.1078, F (1) = 0.8406,
    // F (-1) = -0.9189, F (2) = 0.6955, F (-2) = -0.9382, the plateau 0.5700 above and -0.6760 below u = 2.6
    CHECK_NEAR (sample (kWarpDistDiode2Classic, 0.005f, 1.0f), 0.1078f, 0.004f);
    CHECK_NEAR (sample (kWarpDistDiode2Classic, 0.05f, 1.0f), 0.8406f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2Classic, -0.05f, 1.0f), -0.9189f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2Classic, 0.1f, 1.0f), 0.6955f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2Classic, -0.1f, 1.0f), -0.9382f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode2Classic, 0.5f, 1.0f), 0.5700f, 0.003f);
    CHECK_NEAR (sample (kWarpDistDiode2Classic, -0.5f, 1.0f), -0.6760f, 0.003f);
    CHECK_EQ (sample (kWarpDistDiode2Classic, 0.0f, 0.5f), 0.0f);
    // Diode 1 (m-513): odd, the identity at amount 0, small-signal gain 1 + 152 a up to a = 0.125: F (0.005; 0.05) = 0.0409, F (0.02; 0.5) = 0.3605, F (0.02; 1) = 0.7027, F (1; 1) = 0.9812
    CHECK_NEAR (sample (kWarpDistDiode1Classic, 0.375f, 0.0f), 0.375f, 0.002f);
    CHECK_NEAR (sample (kWarpDistDiode1Classic, 0.005f, 0.05f), 0.0409f, 0.004f);
    CHECK_NEAR (sample (kWarpDistDiode1Classic, 0.02f, 0.5f), 0.3605f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode1Classic, 0.02f, 1.0f), 0.7027f, 0.03f);   // steep part: the table cell is 0.002 wide
    CHECK_NEAR (sample (kWarpDistDiode1Classic, 1.0f, 1.0f), 0.9812f, 0.01f);
    CHECK_NEAR (sample (kWarpDistDiode1Classic, -0.02f, 1.0f), -0.7027f, 0.03f);
    // the native Diode 2 keeps its own law
    CHECK_NEAR (sample (kWarpDistDiode1, -0.5f, 0.0f), 0.4f * std::tanh (-0.5f), 1.0e-6f);
    CHECK_NEAR (sample (kWarpDistDiode2, 0.5f, 0.5f), 2.0f / 3.0f, 1.0e-5f);
    for (const int type : { kWarpDistTubeClassic, kWarpDistSineShaperClassic, kWarpDistSoftSatClassic, kWarpDistSoftClipClassic })
    {
        CHECK (warpIsSampleDomain (type));
        CHECK_EQ (sample (type, -0.25f, 0.3f), -sample (type, 0.25f, 0.3f));
        warpadaa::State state;
        (void) warpadaa::step (type, state, 0.4f, 0.3f, false);
        CHECK_NEAR (warpadaa::step (type, state, 0.4f, 0.3f, false), sample (type, 0.4f, 0.3f), 1.0e-6f);
    }
}

TEST (alias_warp_adaa_wt_osc_lowers_aliasing_and_keeps_harmonics)
{
    const Wavetable saw = makeSawTable();
    const int notes[] = { 84, 96 };
    const int warps[] = { kWarpDistHardClip, kWarpDistLinearFold, kWarpDistRectify, kWarpDistSoftClip, kWarpDistZeroSquare, kWarpQuantize };
    const size_t skip = 22050;
    const size_t measureN = 65536;
    const size_t total = 88192; // >= skip + measureN, multiple of kControlPeriod

    for (const int note : notes)
    {
        const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        for (const bool lowWarp : { false, true })
            for (const int warpType : warps)
            {
                aa::setOff (aa::kWarpAdaa);
                const std::vector<float> offBuf = renderWtOsc (saw, note, warpType, 0.5f, 0.0f, lowWarp, total);
                aa::setOff (0);
                const std::vector<float> onBuf = renderWtOsc (saw, note, warpType, 0.5f, 0.0f, lowWarp, total);

                const aliasm::Result off = aliasm::measure (offBuf.data() + skip, measureN, f0, kWarpTestFs, 6.0);
                const aliasm::Result on = aliasm::measure (onBuf.data() + skip, measureN, f0, kWarpTestFs, 6.0);
                std::printf ("    WARP-AA note=%d lowWarp=%d warp=%d alias off %.2f dB on %.2f dB (diff %.2f), harm off %.2f on %.2f\n", note, lowWarp ? 1 : 0, warpType,
                             off.aliasDb, on.aliasDb, on.aliasDb - off.aliasDb, off.harmDb, on.harmDb);
                CHECK (on.aliasDb <= off.aliasDb - 3.0);
                CHECK (std::fabs (on.harmDb - off.harmDb) < 1.0);
            }
    }
    aa::setOff (0);
}

TEST (alias_warp_adaa_checksums_and_non_sample_domain_identity)
{
    const Wavetable saw = makeSawTable();
    std::vector<float> remap (257);
    for (int i = 0; i <= 256; ++i)
        remap[static_cast<size_t> (i)] = std::clamp (static_cast<float> (i) / 256.0f + 0.1f * std::sin (6.2831853f * static_cast<float> (i) / 256.0f), 0.0f, 1.0f);

    float crossBuf[6][kControlPeriod];
    uint32_t lcg = 123456789u;
    for (int c = 0; c < 6; ++c)
        for (int i = 0; i < kControlPeriod; ++i)
        {
            lcg = lcg * 1664525u + 1013904223u;
            crossBuf[c][i] = static_cast<float> (lcg) * (2.0f / 4294967296.0f) - 1.0f;
        }
    const float* crossPtrs[6] = { crossBuf[0], crossBuf[1], crossBuf[2], crossBuf[3], crossBuf[4], crossBuf[5] };
    const size_t total = 2048;

    for (int warpType = kWarpNone; warpType <= kWarpAmB; ++warpType)
    {
        aa::setOff (aa::kAll);
        const std::vector<float> offAll = renderWtOsc (saw, 72, warpType, 0.5f, 0.25f, false, total, remap.data(), crossPtrs);
        printChecksum (warpType, "off", offAll);

        aa::setOff (0);
        const std::vector<float> onAll = renderWtOsc (saw, 72, warpType, 0.5f, 0.25f, false, total, remap.data(), crossPtrs);
        printChecksum (warpType, "on", onAll);

        if (!warpIsSampleDomain (warpType))
        {
            // Compare with only kWarpAdaa toggled so later BLEP/BLAMP commits do not break this non-sample-domain ADAA check.
            aa::setOff (aa::kWarpAdaa);
            const std::vector<float> offAdaaOnly = renderWtOsc (saw, 72, warpType, 0.5f, 0.25f, false, total, remap.data(), crossPtrs);
            CHECK (std::memcmp (onAll.data(), offAdaaOnly.data(), total * sizeof (float)) == 0);
        }
    }
    aa::setOff (0);
}

// The imported Sync: the source reads the amount as a hard sync ratio 1 + 15 a^3 (ratio read from the harmonic amplitudes of a sine table: a 0.14 / 0.2 / 0.3 / 0.5 / 0.6 / 0.7 / 0.85 -> 1.04 / 1.11 / 1.40 / 2.83 / 4.24 / 6.13 / 10.2), the native Sync keeps 1 + 11 a.
TEST (imported_sync_ratio_is_one_plus_fifteen_amount_cubed)
{
    float window = 1.0f;
    CHECK_EQ (classicWavetableWarp (kWarpSync), kWarpSyncClassic);
    CHECK_EQ (classicWavetableWarp (kWarpSyncVar), kWarpSyncVar);
    // the phase map is frac (p * ratio): read at p 0.04 so that the map stays below one cycle
    const auto ratioOf = [&] (float a) { return warpPhase (kWarpSyncClassic, 0.04f, a, 0.0f, 0.0f, window, nullptr, false, true) / 0.04f; };
    CHECK_NEAR (ratioOf (0.14f), 1.04f, 0.01f);
    CHECK_NEAR (ratioOf (0.3f), 1.40f, 0.02f);
    CHECK_NEAR (ratioOf (0.5f), 2.83f, 0.06f);
    CHECK_NEAR (ratioOf (0.7f), 6.13f, 0.1f);
    CHECK_NEAR (warpBandwidthFactor (kWarpSyncClassic, 1.0f), 16.0f, 1.0e-4f);
    CHECK_NEAR (warpPhase (kWarpSync, 0.04f, 0.5f, 0.0f, 0.0f, window, nullptr, false, false), frac (0.04f * 6.5f), 1.0e-5f);
}

// The imported Bend phase maps, read from a sine through the reference (phase theta at p = 0.25: Bend + amount 0.25 / 0.5 / 0.73 / 1.0 -> 0.208 / 0.169 / 0.126 / 0.065, Bend - amount 0.5 / 1.0 -> 0.329 / 0.444;
// Bend +/- 0.25 is Bend + 0.5, 0.75 is Bend - 0.5, 0.5 is the identity), the native maps stay.
TEST (imported_bend_phase_maps_follow_the_reference_circle_map)
{
    const auto phase = [] (int type, float p, float a)
    {
        float window = 1.0f;
        return warpPhase (type, p, a, 0.0f, 0.0f, window, nullptr, false, true);
    };
    CHECK_EQ (classicWavetableWarp (kWarpBendPlus), kWarpBendPlusClassic);
    CHECK_EQ (classicWavetableWarp (kWarpBendMinus), kWarpBendMinusClassic);
    CHECK_EQ (classicWavetableWarp (kWarpBendBoth), kWarpBendBothClassic);
    CHECK_NEAR (phase (kWarpBendPlusClassic, 0.25f, 0.25f), 0.208f, 0.015f);
    CHECK_NEAR (phase (kWarpBendPlusClassic, 0.25f, 0.5f), 0.169f, 0.015f);
    CHECK_NEAR (phase (kWarpBendPlusClassic, 0.25f, 0.73f), 0.126f, 0.015f);
    CHECK_NEAR (phase (kWarpBendPlusClassic, 0.25f, 1.0f), 0.065f, 0.015f);
    CHECK_NEAR (phase (kWarpBendMinusClassic, 0.25f, 0.5f), 0.329f, 0.015f);
    CHECK_NEAR (phase (kWarpBendMinusClassic, 0.25f, 1.0f), 0.444f, 0.015f);
    CHECK_NEAR (phase (kWarpBendBothClassic, 0.25f, 0.5f), 0.25f, 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendBothClassic, 0.25f, 0.25f), phase (kWarpBendPlusClassic, 0.25f, 0.5f), 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendBothClassic, 0.25f, 0.75f), phase (kWarpBendMinusClassic, 0.25f, 0.5f), 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendPlusClassic, 0.0f, 1.0f), 0.0f, 1.0e-5f);
    CHECK_NEAR (phase (kWarpBendPlusClassic, 0.5f, 1.0f), 0.5f, 1.0e-5f);
}
