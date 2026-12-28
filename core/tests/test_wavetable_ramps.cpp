// SynthyBoy - engine tests: a moving warp amount and the low tier morph run over their whole period instead of standing in steps.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "osc/wt_osc.h"
#include "test_runner.h"

using namespace synthyboy::synth;

namespace
{
/** Two frames: a sine and a bright wave. */
std::unique_ptr<Wavetable> makeTable()
{
    std::vector<std::vector<float>> c (2, std::vector<float> (1025, 0.0f)), s = c;
    s[0][1] = 1.0f;
    for (int h = 1; h <= 40; ++h)
        s[1][static_cast<size_t> (h)] = 0.6f / static_cast<float> (h);
    auto wt = std::make_unique<Wavetable>();
    wt->build (c, s, false);
    wt->buildSpectrum();
    return wt;
}

OscTick makeTick (const Wavetable& wt, float semis)
{
    OscTick t;
    t.active = true;
    t.wt = &wt;
    t.semis = semis;
    t.level = 0.5f;
    t.voices = 1;
    return t;
}
constexpr int kPeriods = 64;
constexpr int kTotal = kPeriods * kControlPeriod;

/** 64 periods of `t` with the warp amounts of the period taken from `amount (slot, period)`, in calls of `chunk` samples. */
template <typename Amount>
std::vector<float> run (OscTick t, Amount amount, int chunk)
{
    WtOsc osc;
    osc.prepareMorph();
    Rng rng;
    osc.start (0.0f, 0.0f, rng);
    std::vector<float> out;
    for (int per = 0; per < kPeriods; ++per)
    {
        t.warpAmount[0] = amount (0, per);
        t.warpAmount[1] = amount (1, per);
        osc.update (t, 44100.0, rng);
        osc.updateMorph (44100.0, per == 0);
        float mod[2 * kControlPeriod + 1];
        for (int i = 0; i <= 2 * kControlPeriod; ++i)
            mod[i] = 0.3f * std::sin (0.021f * static_cast<float> (2 * kControlPeriod * per + i));
        for (int at = 0; at < kControlPeriod;)
        {
            const int n = std::min (chunk, kControlPeriod - at);
            const float* cross[6];
            std::fill_n (cross, 6, mod + 2 * at);
            float L[kControlPeriod], R[kControlPeriod];
            osc.render (at, n, L, R, cross, 44100.0);
            out.insert (out.end(), L, L + n);
            at += n;
        }
    }
    return out;
}

float stairs (int slot, int per) { return 0.1f + 0.08f * static_cast<float> ((per * (slot + 1)) % 10); }

/** The largest second difference: a step or a corner of the level stands out of the curvature of the wave. */
float largestStep (const std::vector<float>& x, size_t from)
{
    float m = 0.0f;
    for (size_t i = from; i < x.size(); ++i)
        m = std::max (m, std::fabs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
    return m;
}
} // namespace

TEST (a_moving_warp_amount_makes_no_step_at_the_period)
{
    // Ring modulation with a silent modulator is the wave times 1 - a: the level follows the amount. A low sine, the amount up and down by 0.2 per period.
    const auto wt = makeTable();
    for (const bool low : { false, true })
        for (const int warp : { static_cast<int> (kWarpRmA), static_cast<int> (kWarpDistTube) })
        {
            OscTick t = makeTick (*wt, 24.0f);
            t.fastMath = low;
            t.warp[0] = warp;
            const auto still = run (t, [] (int, int) { return 0.5f; }, 32);
            const auto moving = run (t, [] (int slot, int per) { return slot == 0 ? 0.4f + 0.2f * static_cast<float> (per & 1) : 0.0f; }, 32);
            const float a = largestStep (still, 512), b = largestStep (moving, 512);
            std::printf ("    warp %d, %s: largest second difference %.2e held, %.2e moving\n", warp, low ? "fast" : "exact", static_cast<double> (a), static_cast<double> (b));
            CHECK (b < 0.02f); // 0.2 of a level of 0.5 per period: a step is up to 0.1, a ramp has a corner of 0.1 / 32 per sample
        }
}

TEST (moving_warp_amounts_give_the_same_bits_in_every_form)
{
    const auto wt = makeTable();
    const int warps[] = { kWarpNone, kWarpSync, kWarpSyncVar, kWarpFormant, kWarpBendBoth, kWarpFlip, kWarpPulse, kWarpFilterLpf, kWarpDistTube, kWarpFmTzA, kWarpPdA, kWarpPdSelf };
    int runs = 0, lanes = 0, splits = 0;
    for (const int w0 : warps)
        for (const int w1 : warps)
            for (const bool low : { false, true })
            {
                OscTick t = makeTick (*wt, 57.0f);
                t.frame = 0.6f;
                t.warp[0] = w0;
                t.warp[1] = w1;
                t.fastMath = low;
                const auto whole = run (t, stairs, 32), split = run (t, stairs, 7);
                t.scalarWarp = true;
                const auto scalar = run (t, stairs, 32);
                ++runs;
                const bool laneOk = std::memcmp (whole.data(), scalar.data(), kTotal * sizeof (float)) == 0;
                float diff = 0.0f;
                for (size_t i = 0; i < whole.size(); ++i)
                    diff = std::max (diff, std::fabs (whole[i] - split[i]));
                lanes += laneOk ? 0 : 1;
                splits += diff < 2.0e-5f ? 0 : 1;
                if (! laneOk || diff >= 2.0e-5f)
                    std::printf ("    warps %d / %d %s: lanes %s, split differs by %.2e\n", w0, w1, low ? "fast" : "exact", laneOk ? "equal" : "DIFFER", static_cast<double> (diff));
            }
    std::printf ("    %d warp pairs: %d differ between the lane and the sample by sample form, %d between whole and split periods\n", runs, lanes, splits);
    CHECK_EQ (lanes, 0);
    CHECK_EQ (splits, 0);
}

TEST (the_low_tier_morph_moves_through_its_whole_period)
{
    // One cycle is one control period (32 samples), so two periods in a row differ only by what the morph did between them.
    const auto wt = makeTable();
    WtOsc osc;
    osc.prepareMorph();
    Rng rng;
    osc.start (0.0f, 0.0f, rng);
    OscTick t = makeTick (*wt, 69.0f + 12.0f * std::log2 (44100.0f / 32.0f / 440.0f));
    t.smooth = true;
    t.morphType = kMorphLowPass;
    t.morphAmount = 0.2f;
    t.lowMorph = true;
    std::vector<float> change;
    std::vector<float> last (kControlPeriod, 0.0f);
    for (int per = 0; per < 96; ++per)
    {
        t.frame = 0.004f * static_cast<float> (per);
        osc.update (t, 44100.0, rng);
        osc.updateMorph (44100.0, per == 0);
        float L[kControlPeriod], R[kControlPeriod];
        osc.render (0, kControlPeriod, L, R, nullptr, 44100.0);
        float d = 0.0f;
        for (int i = 0; i < kControlPeriod; ++i)
            d = std::max (d, std::fabs (L[i] - last[static_cast<size_t> (i)]));
        std::copy_n (L, kControlPeriod, last.begin());
        change.push_back (d);
    }
    const auto [least, most] = std::minmax_element (change.begin() + 40, change.begin() + 90); // from the rebuilds that found a moving frame on
    std::printf ("    change from one period to the next: %.2e .. %.2e\n", static_cast<double> (*least), static_cast<double> (*most));
    CHECK (*most > 1.0e-3f);
    CHECK (*least > 0.3f * *most);
}
