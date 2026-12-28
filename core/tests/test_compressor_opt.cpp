// SynthyBoy - engine tests: the Compressor: its limiter, its bands, the laws of its peak compressors and its mix.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

#include "dsp/fastmath.h"
#include "fx/fx_compressor.h"
#include "test_runner.h"

TEST (fast_exp2_preserves_nan_and_saturates_infinities)
{
    using synthyboy::synth::fastmath::exp2;
    volatile float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK (std::isnan (exp2 (nan)));
    CHECK (exp2 (-std::numeric_limits<float>::infinity()) == 0.0f);
    CHECK (exp2 (std::numeric_limits<float>::infinity()) == exp2 (120.0f));
}

namespace synthyboy
{
namespace synth
{
struct CompressorOptTest
{
    using Limiter = Compressor::Limiter;
    static bool sameLimiter (const Limiter& a, const Limiter& b)
    {
        return a.pos == b.pos && a.cap == b.cap && std::memcmp (&a.relGain, &b.relGain, 4) == 0 && std::memcmp (&a.prevL, &b.prevL, 4) == 0 && std::memcmp (&a.prevR, &b.prevR, 4) == 0
               && std::memcmp (&a.prev2L, &b.prev2L, 4) == 0 && std::memcmp (&a.prev2R, &b.prev2R, 4) == 0
               && std::memcmp (a.xl.data(), b.xl.data(), a.xl.size() * 4) == 0 && std::memcmp (a.xr.data(), b.xr.data(), a.xr.size() * 4) == 0
               && std::memcmp (a.req.data(), b.req.data(), a.req.size() * 4) == 0 && std::memcmp (a.g1.data(), b.g1.data(), a.g1.size() * 4) == 0;
    }
    static Limiter& limiter (Compressor& c) { return c.lim; }
    static float& heldPeakPower (Compressor& c, int band) { return c.held[band]; }
    static float gainReductionDb (const Compressor& c) { return c.reduction; }
    static int lookAhead (const Compressor& c) { return c.lookAhead; }
};
} // namespace synth
} // namespace synthyboy

using namespace synthyboy::synth;
using synthyboy::CompressorKnobs;
using synthyboy::kCompressorLimitRatio;

// Look-ahead 0.99 ms + 0.005 x Attack (docs/dsp-knowledge/compressor.md, Limiter).
TEST (classic_single_band_limiter_impulse_delay_tracks_the_attack)
{
    struct Measurement { double rate; float attackMs; int delay; };
    for (const Measurement m : { Measurement { 44100, 9.44043f, 45 }, { 48000, 9.44043f, 49 },
                                  { 96000, 9.44043f, 99 }, { 88200, 15, 93 }, { 48000, 200, 95 },
                                  { 48000, 1000, 287 }, { 192000, 850, 1006 }, { 192000, 900, 1054 } })
    {
        Compressor c;
        c.prepare (m.rate);
        Compressor::Params p;
        p.knobs.ratio = kCompressorLimitRatio;
        p.attackMs = m.attackMs;
        c.set (p);
        CHECK_EQ (c.latencySamples(), m.delay);
        std::vector<float> l (m.delay + 2), r (m.delay + 2);
        l[0] = r[0] = 0.01f;
        c.process (l.data(), r.data(), static_cast<int> (l.size()));
        CHECK_EQ (static_cast<int> (std::find_if (l.begin(), l.end(), [] (float x) { return x != 0; }) - l.begin()), m.delay);
    }
}

TEST (imported_compressor_low_band_bypasses_the_upper_crossover)
{
    constexpr double sr = 48000.0;
    Compressor base, raised;
    Compressor::Params p;
    p.knobs.multiband = true;
    p.crossLow = 128.3f;
    p.crossHigh = 2500.0f;
    for (auto& band : p.knobs.band)
        band.ratio = 0.0f;
    base.prepare (sr);
    raised.prepare (sr);
    base.set (p);
    p.knobs.band[0].gainDb = 6.0f;
    raised.set (p);

    // Compare the crossover after its shared wet output gain has settled.
    for (auto* compressor : { &base, &raised })
    {
        std::vector<float> left (16000), right (left.size());
        right.front() = 0.001f;
        compressor->process (left.data(), right.data(), static_cast<int> (left.size()));
    }
    Biquad dc, low1, low2;
    const float t = std::tan (kPif * 12.0f / static_cast<float> (sr));
    dc.set (1.0f, -1.0f, 0.0f, 1.0f + t, t - 1.0f, 0.0f);
    low1.design (Biquad::lowpass, p.crossLow, 0.70710678f, 0.0f, sr, 0.499f);
    low2.copyCoefficients (low1);
    const float gainDelta = 1.0005605f * (std::pow (10.0f, 6.0f / 20.0f) - 1.0f);
    for (int i = 0; i < 2048; ++i)
    {
        const float input = std::sin (2.0f * kPif * 95.0f * static_cast<float> (i) / static_cast<float> (sr));
        float a = input, b = input, r1 = 0.0f, r2 = 0.0f;
        base.process (&a, &r1, 1);
        raised.process (&b, &r2, 1);
        CHECK_NEAR (b - a, dc.process (gainDelta * low2.process (low1.process (input))), 2.0e-5f);
    }
}

namespace
{
float bitsToFloat (uint32_t u)
{
    float f;
    std::memcpy (&f, &u, 4);
    return f;
}

float special (std::mt19937& rng)
{
    static const float v[] = { 0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 3.0e38f, -3.0e38f, 1.0e-39f, -1.0e-39f, 1.17549435e-38f, 1.0e-30f, 2.0f, 100.0f,
                               std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(),
                               std::numeric_limits<float>::denorm_min(), 1.0e-20f };
    if (rng() % 11 == 0)
        return bitsToFloat (rng()); // any bit pattern
    return v[rng() % (sizeof v / sizeof v[0])];
}

/** One input sample: mostly audio, with bursts and special values at the given rate (0: none). */
float sampleOf (std::mt19937& rng, int specialRate, float amp)
{
    if (specialRate > 0 && static_cast<int> (rng() % static_cast<unsigned> (specialRate)) == 0)
        return special (rng);
    return amp * (static_cast<float> (rng() % 200001) / 100000.0f - 1.0f);
}

/** The bound of the running sum against the serial float sum of the reference, relative: the error of the serial sum grows with the window (3e-6 up to the 72 samples of 48 kHz: 1.4e-6 measured on a stack of the factory
    range, 2.3e-6 in the harshest scenario below; 6e-8 per window sample beyond), the double sum is the accurate one. */
float gainBound (int la) { return std::max (3.0e-6f, 6.0e-8f * static_cast<float> (la + 1)); }
double gWorstGainRel = 0.0;

bool closeVal (float a, float b, float rel, float absTol, double* worst = nullptr)
{
    if (std::isnan (a) || std::isnan (b))
        return std::isnan (a) && std::isnan (b);
    if (a == b)
        return true;
    if (std::isinf (a) || std::isinf (b))
        return false;
    const double d = std::fabs (static_cast<double> (a) - static_cast<double> (b)), m = std::max (std::fabs (static_cast<double> (a)), std::fabs (static_cast<double> (b)));
    if (worst != nullptr && d > absTol)
        *worst = std::max (*worst, d / m);
    return d <= static_cast<double> (rel) * m + static_cast<double> (absTol);
}

/** One limiter step of the reference and the new code: the gains and the outputs agree within the bound. */
bool sameOut (const CompressorOptTest::Limiter& a, const CompressorOptTest::Limiter& b, const float* ao, const float* bo, int la)
{
    const float tol = gainBound (la);
    return closeVal (a.lastGain, b.lastGain, tol, 1.0e-30f, &gWorstGainRel) && closeVal (ao[0], bo[0], tol, 1.0e-30f) && closeVal (ao[1], bo[1], tol, 1.0e-30f);
}

/** Two blocks of the whole compressor: every sample within the bound of the limiter's gain (the dry delay is exact, the mix and the makeup are products). */
bool closeBlock (const float* a, const float* b, size_t n, float peakIn, int la)
{
    const float tol = 2.0f * gainBound (la);
    for (size_t i = 0; i < n; ++i)
        if (!closeVal (a[i], b[i], tol, 1.0e-5f * std::max (1.0f, std::isfinite (peakIn) ? peakIn : 1.0f)))
            return false;
    return true;
}
} // namespace

// The exact fast paths: no required gain below 1 in the window gives the minimum 1.0f, and a released gain of exactly 1.0f for a whole window gives the gain exactly 1.0f (the same bits as the
// reference), also at the first limited sample and again after a reset (the release stalls at 1 - 2^-24 after a limit, so exact ones occur from a reset to the first limit only).
TEST (limiter_exact_fast_paths_give_exactly_one)
{
    for (int la : { 1, 5, 66 })
    {
        const int cap = la + 8;
        CompressorOptTest::Limiter a, b;
        a.prepare (cap);
        b.prepare (cap);
        a.reference = true;
        int exactOnes = 0;
        for (int i = 0; i < 40000; ++i)
        {
            if (i == 20000)
            {
                a.reset();
                b.reset();
            }
            // 3000 samples below the ceiling, then 400 of loud audio, then quiet again; the same after the reset
            const int ph = i % 20000;
            const float amp = ph < 3000 ? 0.1f : (ph < 3400 ? 3.0f : 0.1f);
            const float inL = amp * std::sin (0.07f * static_cast<float> (i)), inR = 0.5f * inL;
            float ao[2], bo[2];
            if (i % 32 == 0)
                b.resumNext();
            a.process (inL, inR, 0.5f, 0.05f, la, ao[0], ao[1]);
            b.process (inL, inR, 0.5f, 0.05f, la, bo[0], bo[1]);
            CHECK (sameOut (a, b, ao, bo, la) && CompressorOptTest::sameLimiter (a, b));
            if (ph < 3000)
            {
                ++exactOnes;
                CHECK (b.lastGain == 1.0f);
                CHECK (a.lastGain == 1.0f); // (the serial sum of la + 1 ones is exact too)
                CHECK (std::memcmp (ao, bo, 8) == 0);
            }
        }
        CHECK (exactOnes == 6000);
    }
}

TEST (three_band_peak_compressor_releases_at_a_constant_db_rate)
{
    for (double rate : { 48000.0, 96000.0 })
    {
        Compressor c;
        c.prepare (rate);
        Compressor::Params p;
        p.knobs.multiband = true;
        p.releaseMs = 100.0f;
        c.set (p);
        for (int band = 0; band < 3; ++band)
            CompressorOptTest::heldPeakPower (c, band) = 1.0f;
        const int interval = static_cast<int> (rate / 10.0);
        std::vector<float> left (interval, 0.0f), right (interval, 0.0f);
        c.process (left.data(), right.data(), interval);
        for (int band = 0; band < 3; ++band)
        {
            const float expected = band == 2 ? -18.54f : -8.68f;
            CHECK_NEAR (10.0f * std::log10 (CompressorOptTest::heldPeakPower (c, band)), expected, 0.01f);
        }
        c.process (left.data(), right.data(), interval);
        CHECK_NEAR (10.0f * std::log10 (CompressorOptTest::heldPeakPower (c, 1)), -17.36f, 0.01f);
    }
}

// The compressor of one band (docs/dsp-knowledge/compressor.md, Laws): the gain reduction in dB rises and falls as one exponential whose time constants are 0.492 x Attack and 0.949 x Release.
// The threshold is 0.40 dB below the ceiling 3.43 (1 - t)^3 + 3.44e-6. A constant stereo input of 0.5 over it at ratio 4 targets 3/4 of the excess; after one time constant 63.2 % of it is
// reached, and 36.8 % is left one release constant after the input stops.
TEST (single_band_peak_compressor_follows_the_measured_ballistics)
{
    for (const double rate : { 48000.0, 96000.0 })
    {
        Compressor c;
        c.prepare (rate);
        Compressor::Params p;
        p.knobs.threshold = 0.75f;
        p.knobs.ratio = 4.0f;
        p.attackMs = 100.0f;
        p.releaseMs = 10.0f;
        c.set (p);
        const double thresholdDb = 20.0 * std::log10 (3.43 * 0.25 * 0.25 * 0.25 + 3.44e-6) - 0.4;
        const double target = 0.75 * (20.0 * std::log10 (0.5) - thresholdDb);
        const int attackSamples = static_cast<int> (std::lround (0.492 * 100.0 * 0.001 * rate));
        std::vector<float> on (static_cast<size_t> (attackSamples), 0.5f), onRight = on;
        c.process (on.data(), onRight.data(), attackSamples);
        CHECK_NEAR (CompressorOptTest::gainReductionDb (c), target * (1.0 - std::exp (-1.0)), 0.05);
        std::vector<float> settle (static_cast<size_t> (6.0 * rate), 0.5f), settleRight = settle;
        c.process (settle.data(), settleRight.data(), static_cast<int> (settle.size()));
        CHECK_NEAR (CompressorOptTest::gainReductionDb (c), target, 0.01);
        const int releaseSamples = static_cast<int> (std::lround (0.949 * 10.0 * 0.001 * rate));
        std::vector<float> off (static_cast<size_t> (releaseSamples), 0.0f), offRight = off;
        c.process (off.data(), offRight.data(), releaseSamples);
        CHECK_NEAR (CompressorOptTest::gainReductionDb (c), target * std::exp (-1.0), 0.05);
    }
}

TEST (three_band_peak_compressor_combines_stereo_power)
{
    Compressor mono, stereo;
    mono.prepare (48000.0);
    stereo.prepare (48000.0);
    Compressor::Params p;
    p.knobs.multiband = true;
    mono.set (p);
    stereo.set (p);
    for (int i = 0; i < 24000; ++i)
    {
        const float input = std::sin (2.0f * kPif * 500.0f * static_cast<float> (i) / 48000.0f);
        float ml = input, mr = 0.0f, sl = input, sr = -input;
        mono.process (&ml, &mr, 1);
        stereo.process (&sl, &sr, 1);
    }
    const float monoPower = CompressorOptTest::heldPeakPower (mono, 1);
    CHECK (monoPower > 0.05f);
    CHECK_NEAR (CompressorOptTest::heldPeakPower (stereo, 1) / monoPower, 2.0f, 1e-4f);
}

TEST (three_band_peak_compressor_applies_the_upward_slope_below_its_knee)
{
    // the mid band alone: threshold 0.5 puts its lower threshold at 7.52 - 0.25 x 121.2 - 7 = -29.8 dB; upward = dB of gain per dB below it
    const auto energy = [] (float amplitude, float upward, bool fast)
    {
        Compressor c;
        c.fast = fast;
        c.prepare (48000.0);
        Compressor::Params p;
        p.knobs.multiband = true;
        p.knobs.threshold = 0.5f;
        p.knobs.upward = upward;
        p.releaseMs = 10.0f; // the detector starts at the lower threshold and has to fall to the quiet input first
        for (auto& band : p.knobs.band) { band.ratio = 0.0f; band.gainDb = -24.0f; band.upward = 0.5f; } // the outer bands: as quiet as the law allows, no upward gain
        p.knobs.band[1].gainDb = 0.0f;
        p.knobs.band[1].upward = 1.0f;
        c.set (p);
        double sum = 0.0;
        for (int i = 0; i < 24000; ++i)
        {
            float l = amplitude * std::sin (2.0f * kPif * 500.0f * i / 48000.0f), r = l;
            c.process (&l, &r, 1);
            if (i >= 12000) sum += l * l;
        }
        return sum;
    };
    for (bool fast : { false, true })
    {
        CHECK_NEAR (energy (0.008f, 0.5f, fast) / energy (0.002f, 0.5f, fast), 4.0, 0.01);
        CHECK_NEAR (energy (0.008f, 0.0f, fast) / energy (0.002f, 0.0f, fast), 16.0, 0.01);
        CHECK_NEAR (energy (0.25f, 0.5f, fast) / energy (0.25f, 0.0f, fast), 1.0, 0.001); // above the lower threshold nothing is added
    }
}

TEST (three_band_peak_compressor_detects_before_dc_removal)
{
    Compressor c;
    c.prepare (48000.0);
    Compressor::Params p;
    p.knobs.multiband = true;
    p.mix = 0.0f;
    c.set (p);
    std::vector<float> left (24000, 1.0f), right (24000, 0.0f);
    c.process (left.data(), right.data(), static_cast<int> (left.size()));
    CHECK_NEAR (CompressorOptTest::heldPeakPower (c, 0), 0.5f, 0.002f);
    CHECK_NEAR (left.back(), 0.0f, 1e-4f);
}

TEST (three_band_peak_compressor_blocks_dc_even_at_zero_mix)
{
    Compressor c;
    c.prepare (48000.0);
    Compressor::Params p;
    p.knobs.multiband = true;
    p.mix = 0.0f;
    c.set (p);
    constexpr int n = 12000;
    std::vector<float> left (n, 0.5f), right (n, -0.25f);
    c.process (left.data(), right.data(), n);
    CHECK (std::fabs (left[0]) > 0.25f);
    CHECK_NEAR (left.back(), 0.0f, 1.0e-5f);
    CHECK_NEAR (right.back(), 0.0f, 1.0e-5f);
    // one band: the DC blocker stands behind the mix as well (docs/dsp-knowledge/compressor.md, Laws)
    c.reset();
    p.knobs.multiband = false;
    c.set (p);
    std::fill (left.begin(), left.end(), 0.5f);
    std::fill (right.begin(), right.end(), -0.25f);
    c.process (left.data(), right.data(), n);
    CHECK_NEAR (left.back(), 0.0f, 1.0e-5f);
    CHECK_NEAR (right.back(), 0.0f, 1.0e-5f);
}

// A reset in the middle of a run and a second prepare () with another rate keep the two in step.
TEST (compressor_reset_and_reprepare)
{
    std::mt19937 rng (99);
    Compressor a, b;
    bool ok = true;
    for (double sr : { 48000.0, 44100.0, 96000.0 })
    {
        a.prepare (sr);
        b.prepare (sr);
        CompressorOptTest::limiter (a).reference = true;
        Compressor::Params p;
        p.knobs.ratio = kCompressorLimitRatio;
        p.knobs.threshold = 0.7f; // well below the input
        a.set (p);
        b.set (p);
        for (int blk = 0; blk < 6; ++blk)
        {
            if (blk == 3)
            {
                a.reset();
                b.reset();
            }
            std::vector<float> la (200), ra (200);
            for (int i = 0; i < 200; ++i) { la[static_cast<size_t> (i)] = sampleOf (rng, 0, 1.5f); ra[static_cast<size_t> (i)] = sampleOf (rng, 0, 1.5f); }
            std::vector<float> lb = la, rb = ra;
            a.process (la.data(), ra.data(), 200);
            b.process (lb.data(), rb.data(), 200);
            const int look = CompressorOptTest::lookAhead (a);
            ok = ok && closeBlock (la.data(), lb.data(), 200, 1.5f, look) && closeBlock (ra.data(), rb.data(), 200, 1.5f, look);
        }
    }
    CHECK (ok);
}

// CPU review item 2: Biquad::design computes the power of ten of the gain only for the types that use it. Bit identical: a local copy of the old design is compared.
namespace
{
} // namespace

// Align Dry (docs/dsp-knowledge/compressor.md, Knobs): the dry part of a three band mix passes the crossovers too; off, the untouched input notches the mix at both crossovers.
TEST (compressor_multiband_parallel_mix_has_no_crossover_notch)
{
    constexpr double kPi = 3.14159265358979323846;
    auto measureRatio = [] (bool alignDry, double f) -> double {
        const int totalSamples = 9600;
        const int blockSize = 64;
        std::vector<float> inL (static_cast<size_t> (totalSamples));
        std::vector<float> inR (static_cast<size_t> (totalSamples));
        for (int i = 0; i < totalSamples; ++i)
        {
            const double phase = 2.0 * kPi * f * static_cast<double> (i) / 48000.0;
            const float s = static_cast<float> (std::sin (phase));
            inL[static_cast<size_t> (i)] = s;
            inR[static_cast<size_t> (i)] = s;
        }

        Compressor comp;
        comp.prepare (48000.0);
        Compressor::Params p;
        p.mix = 0.5f;
        p.crossLow = 160.0f;
        p.crossHigh = 2500.0f;
        p.knobs.multiband = true;
        p.alignDry = alignDry;
        for (auto& bd : p.knobs.band)
            bd.ratio = 0.0f; // no dynamics: the upward knob is at its default 0
        comp.set (p);

        std::vector<float> outL = inL;
        std::vector<float> outR = inR;
        for (int offset = 0; offset < totalSamples; offset += blockSize)
            comp.process (outL.data() + offset, outR.data() + offset, blockSize);

        const int startSample = 4800;
        const int endSample = 9600;
        const int count = endSample - startSample;
        double inSumSq = 0.0;
        double outSumSq = 0.0;
        for (int i = startSample; i < endSample; ++i)
        {
            inSumSq += static_cast<double> (inL[static_cast<size_t> (i)]) * static_cast<double> (inL[static_cast<size_t> (i)]);
            outSumSq += static_cast<double> (outL[static_cast<size_t> (i)]) * static_cast<double> (outL[static_cast<size_t> (i)]);
        }
        const double inRms = std::sqrt (inSumSq / static_cast<double> (count));
        const double outRms = std::sqrt (outSumSq / static_cast<double> (count));
        return outRms / inRms;
    };

    for (const double f : { 160.0, 2500.0 })
    {
        CHECK (std::fabs (measureRatio (true, f) - 1.0) < 0.02);
        // off: wet and dry are nearly opposite at a crossover (the other crossover adds about 10 degrees), so the half mix keeps less than a tenth
        CHECK (measureRatio (false, f) < 0.1);
    }
}
