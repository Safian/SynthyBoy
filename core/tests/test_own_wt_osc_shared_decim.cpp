// SynthyBoy - own engine tests: the shared decimation of the oversampled (warped) oscillator path (WtOsc, voices with a constant gain are summed at the oversampled rate and decimated
// once per channel) against the decimator per unison voice it replaced (WtOsc::setSharedDecimator (false)). The two are not bit identical (the float sums are in another order);
// the test bounds the difference, checks that the per voice history stays bit identical, and that a render where the plan shares nothing is still bit identical.
// Voices whose gain ramps are shared too since T-021's second step (two more sums weighted by the gain differences): from six ramping voices on in the 4x exact form.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "osc/wt_osc.h"
#include "test_runner.h"

namespace synthyboy
{
namespace own
{
struct WtOscSharedDecimTest
{
    static bool sameHistory (const WtOsc& a, const WtOsc& b)
    {
        return a.history.size() == b.history.size() && (a.history.empty() || std::memcmp (a.history.data(), b.history.data(), a.history.size() * sizeof (float)) == 0);
    }
};
} // namespace own
} // namespace synthyboy

using namespace synthyboy::own;

namespace
{
struct TestRng
{
    uint64_t s;
    explicit TestRng (uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 1) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<uint32_t> (s >> 16); }
    float uni() { return static_cast<float> (next() & 0xFFFFFF) / 16777216.0f; }
    float bi() { return uni() * 2.0f - 1.0f; }
};

std::unique_ptr<Wavetable> makeTable (TestRng& r)
{
    const int frames = 3;
    std::vector<std::vector<float>> cc (frames, std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f)), ss = cc;
    for (int f = 0; f < frames; ++f)
        for (int h = 1; h <= 300; ++h)
        {
            cc[static_cast<size_t> (f)][static_cast<size_t> (h)] = r.bi() / static_cast<float> (h);
            ss[static_cast<size_t> (f)][static_cast<size_t> (h)] = r.bi() / static_cast<float> (h);
        }
    auto t = std::make_unique<Wavetable>();
    t->build (cc, ss, true);
    return t;
}

struct Result
{
    double maxErr = 0.0;   // largest absolute difference of a sample
    double maxRef = 0.0;   // largest absolute sample of the per voice render
    long differing = 0, differingLater = 0, samples = 0; // differingLater: from the second control period of the note on (the first one has no previous gain, so every voice is steady)
    bool historyEqual = true;
};

enum class Motion { Held, Ramping, Mixed };

Result run (const Wavetable* wt, int voices, int warp0, int warp1, bool lowWarp, bool fastMath, Motion motion, uint64_t seed, int periods = 160, bool allForms = false)
{
    TestRng r (seed);
    Result res;
    WtOsc a, b;
    a.prepareMorph();
    b.prepareMorph();
    a.setSharedDecimatorAllForms (allForms);
    b.setSharedDecimator (false);
    Rng ra, rb;
    OscTick t;
    t.wt = wt;
    t.semis = 48.0f + 24.0f * r.uni();
    t.voices = voices;
    t.detuneSemis = 0.4f;
    t.curve = 1.0f;
    t.mode = 1;
    t.spread = 0.8f;
    t.blend = 0.7f;
    t.level = 0.6f;
    t.frame = 0.4f;
    t.pan = 0.2f;
    t.panRight = -0.2f;
    t.warp[0] = warp0;
    t.warp[1] = warp1;
    t.warpAmount[0] = 0.3f + 0.4f * r.uni();
    t.warpAmount[1] = 0.3f + 0.4f * r.uni();
    t.lowWarp = lowWarp;
    t.fastMath = fastMath;
    t.active = true;
    a.start (0.0f, 0.5f, ra);
    b.start (0.0f, 0.5f, rb);
    for (int per = 0; per < periods; ++per)
    {
        if (motion == Motion::Ramping || (motion == Motion::Mixed && per % 7 == 3))
        {
            t.level = 0.2f + 0.7f * r.uni();
            t.pan = r.bi();
            t.panRight = r.bi();
        }
        if (motion == Motion::Mixed && per % 11 == 5)
            t.spread = r.uni(); // moves the per voice pans: ramps on the voices of a lane
        a.update (t, 44100.0, ra);
        b.update (t, 44100.0, rb);
        int t0 = 0;
        while (t0 < kControlPeriod)
        {
            const int n = std::min (kControlPeriod - t0, per % 3 == 0 ? 32 : 5 + per % 13);
            float La[32], Ra[32], Lb[32], Rb[32];
            a.render (t0, n, La, Ra, nullptr, 44100.0);
            b.render (t0, n, Lb, Rb, nullptr, 44100.0);
            for (int k = 0; k < n; ++k)
            {
                res.maxErr = std::max ({ res.maxErr, std::fabs (static_cast<double> (La[k]) - Lb[k]), std::fabs (static_cast<double> (Ra[k]) - Rb[k]) });
                res.maxRef = std::max ({ res.maxRef, std::fabs (static_cast<double> (Lb[k])), std::fabs (static_cast<double> (Rb[k])) });
                res.differing += (La[k] != Lb[k]) + (Ra[k] != Rb[k]);
                if (per > 0)
                    res.differingLater += (La[k] != Lb[k]) + (Ra[k] != Rb[k]);
                res.samples += 2;
            }
            res.historyEqual = res.historyEqual && WtOscSharedDecimTest::sameHistory (a, b);
            t0 += n;
        }
    }
    return res;
}
} // namespace

TEST (own_wt_osc_shared_decimation_stays_within_float_rounding_of_the_per_voice_decimators)
{
    TestRng r (7);
    const auto table = makeTable (r);
    const int warps[][2] = { { kWarpSync, 0 }, { kWarpSyncVar, 0 }, { kWarpFmA, 0 }, { kWarpQuantize, 0 }, { kWarpFormant, kWarpBend }, { kWarpFlip, kWarpMirror }, { kWarpPulse, kWarpSync } };
    const int voiceCounts[] = { 1, 2, 3, 4, 7, 8, 16 };
    double worst = 0.0, worstRel = 0.0;
    long differing = 0, samples = 0;
    int cfg = 0;
    for (const auto& w : warps)
        for (const int voices : voiceCounts)
            for (int variant = 0; variant < 3; ++variant) // 4x exact sums, 4x fast math (four partial sums), 2x (32 taps)
            {
                const bool low = variant == 2, fast = variant != 0;
                const Result held = run (table.get(), voices, w[0], w[1], low, fast, Motion::Held, static_cast<uint64_t> (++cfg));
                const Result mixed = run (table.get(), voices, w[0], w[1], low, fast, Motion::Mixed, static_cast<uint64_t> (cfg) + 1000);
                const Result ramp = run (table.get(), voices, w[0], w[1], low, fast, Motion::Ramping, static_cast<uint64_t> (cfg) + 2000);
                for (const Result* x : { &held, &mixed, &ramp })
                {
                    worst = std::max (worst, x->maxErr);
                    worstRel = std::max (worstRel, x->maxRef > 0.0 ? x->maxErr / x->maxRef : 0.0);
                    differing += x->differing;
                    samples += x->samples;
                    CHECK (x->historyEqual); // the per voice history is the raw oversampled signal in both forms
                    CHECK (x->maxErr <= 2.0e-6 * x->maxRef); // float rounding of the reordered sums: about 1e-7 relative per voice, measured 9e-7 of the peak at most (peak up to +7 dBFS)
                }
                // every gain ramps in every later period: below six voices the four decimations of the shared form are no gain and no voice is shared, the very bits of the
                // per voice form (was: at every voice count, before the ramping voices were shared; T-021, 2026-12-04)
                if (voices < 6 || fast)
                    CHECK_EQ (ramp.differingLater, 0L);
                else
                    CHECK (ramp.differingLater > 0L);
                if (voices < WtOsc::kSharedDecimatorMin || fast)
                    CHECK_EQ (held.differing, 0L); // and the Math economy / 2x decimators never share
            }
    std::printf ("wt_osc shared decimation: %d configurations x 3 motions, %ld samples, %ld differ, max abs error %.3g (%.1f dBFS), max relative to the block peak %.3g\n", cfg, samples, differing, worst,
                 20.0 * std::log10 (std::max (worst, 1e-30)), worstRel);
    CHECK (differing > 0); // the shared path really ran
}

// The time of a render call per form of the decimation, on a held note (every gain steady) and with every gain ramping in every period (a level and pan modulation):
// per voice decimators / the steady voices shared (the form before T-021's second step) / the ramping voices shared too (the product's plan) / the ramping voices
// shared at every voice count (where the plans cross on this machine). For the two tier low forms (2x with 32 taps, 4x
// with the Math economy dot product) the shared forms are switched on for the measurement only (WtOsc::setSharedDecimatorAllForms): the product keeps their per voice
// decimators, and the lines show what sharing would give there and how far its output is from the per voice form. Printed, not checked (times on a shared machine).
namespace
{
double timeRun (const Wavetable* wt, int voices, bool lowWarp, bool fastMath, Motion motion, int mode, bool allForms)
{
    double best = 1.0e30;
    for (int rep = 0; rep < 7; ++rep)
    {
        TestRng r (4242);
        WtOsc a;
        a.prepareMorph();
        a.setSharedDecimator (mode != 0);
        a.setSharedDecimatorRamps (mode == 3 ? 2 : (mode == 2 ? 1 : 0));
        a.setSharedDecimatorAllForms (allForms);
        Rng ra;
        OscTick t;
        t.wt = wt;
        t.semis = 55.0f;
        t.voices = voices;
        t.detuneSemis = 0.4f;
        t.curve = 1.0f;
        t.mode = 1;
        t.spread = 0.8f;
        t.blend = 0.7f;
        t.level = 0.6f;
        t.frame = 0.4f;
        t.pan = 0.2f;
        t.panRight = -0.2f;
        t.warp[0] = kWarpSync;
        t.warpAmount[0] = 0.5f;
        t.lowWarp = lowWarp;
        t.fastMath = fastMath;
        t.active = true;
        a.start (0.0f, 0.5f, ra);
        const int periods = 400;
        float sink = 0.0f;
        double total = 0.0;
        for (int per = 0; per < periods + 8; ++per)
        {
            if (motion == Motion::Ramping)
            {
                t.level = 0.2f + 0.7f * r.uni();
                t.pan = r.bi();
                t.panRight = r.bi();
            }
            a.update (t, 44100.0, ra);
            float L[32], R[32];
            const auto t0 = std::chrono::steady_clock::now();
            a.render (0, 32, L, R, nullptr, 44100.0);
            const auto t1 = std::chrono::steady_clock::now();
            if (per >= 8)
                total += std::chrono::duration<double, std::micro> (t1 - t0).count();
            sink += L[5] + R[9];
        }
        volatile float keep = sink;
        (void) keep;
        best = std::min (best, total / periods);
    }
    return best;
}
} // namespace

TEST (own_wt_osc_shared_decimation_timing_report)
{
    TestRng r (7);
    const auto table = makeTable (r);
    const char* const formNames[] = { "4x exact (medium / high)", "4x Math economy (low)", "2x 32 taps (low)" };
    for (int form = 0; form < 3; ++form)
    {
        const bool low = form == 2, fast = form != 0;
        for (const Motion motion : { Motion::Held, Motion::Ramping })
            for (const int voices : { 2, 3, 4, 5, 6, 7, 8, 12, 16 })
            {
                const double perVoice = timeRun (table.get(), voices, low, fast, motion, 0, form != 0);
                const double steadyShared = timeRun (table.get(), voices, low, fast, motion, 1, form != 0);
                const double allShared = timeRun (table.get(), voices, low, fast, motion, 2, form != 0);
                const double forced = motion == Motion::Ramping ? timeRun (table.get(), voices, low, fast, motion, 3, form != 0) : allShared;
                std::printf ("SHARED-DECIM-TIMING %-26s %-7s %2d voices: us per 32 samples: per voice %.2f, steady shared %.2f, ramps shared too %.2f (%+.1f %% against the form before), ramps always shared %.2f\n",
                             formNames[form], motion == Motion::Held ? "held" : "ramping", voices, perVoice, steadyShared, allShared, 100.0 * (allShared / steadyShared - 1.0), forced);
            }
        if (form != 0)
        {
            // the distance of the shared forms from the per voice decimators at tier low (not in the product)
            double worstRel = 0.0, worst = 0.0;
            for (const int voices : { 3, 7, 16 })
                for (const Motion motion : { Motion::Held, Motion::Mixed, Motion::Ramping })
                {
                    const Result x = run (table.get(), voices, kWarpSync, 0, low, fast, motion, static_cast<uint64_t> (900 + voices), 160, true);
                    worst = std::max (worst, x.maxErr);
                    worstRel = std::max (worstRel, x.maxRef > 0.0 ? x.maxErr / x.maxRef : 0.0);
                    CHECK (x.historyEqual);
                }
            std::printf ("SHARED-DECIM-LOW-ERROR %-26s shared against per voice: max abs %.3g (%.1f dBFS), %.3g of the block peak\n", formNames[form], worst,
                         20.0 * std::log10 (std::max (worst, 1e-30)), worstRel);
        }
    }
}
