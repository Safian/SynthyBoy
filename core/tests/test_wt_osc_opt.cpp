// SynthyBoy - engine tests: the wavetable oscillator alone: frames, start phase, decimator, level blend, morph stagger, Pulse and FM, and the noise colours. Compiled with the
// NEON forms on (also on Apple's arm64) and without fused multiply-add (core/tests/CMakeLists.txt); it links nothing else of the engine.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "dsp/noise_coeff.h"
#include "alias_measure.h"
#include "osc/wt_osc.h"
#include "test_runner.h"

namespace synthyboy
{
namespace synth
{
struct WtOscOptTest
{
    /** The morph cycles or octave tables and the history of the plain output. */
    static constexpr size_t kOwnedWithSharedScratch = (static_cast<size_t> (WtOsc::kMorphGroups) * 2 * WtOsc::kMorphStride + 2 * classicwt::kPlainHistory) * sizeof (float);
    static constexpr int kMorphStride = WtOsc::kMorphStride;
    /** True if every piece of state that the audio depends on is bit for bit the same (the caches of the optimisations are not state). */
    /** 0 if every piece of state that the audio depends on is bit for bit the same (the caches of the optimisations are not state), else the number of the first field that differs. */
    static int stateDiff (const WtOsc& a, const WtOsc& b)
    {
        auto eq = [] (const void* x, const void* y, size_t n) { return std::memcmp (x, y, n) == 0; };
        if (!eq (a.phase, b.phase, sizeof a.phase)) return 1;
        if (!eq (a.prevInc, b.prevInc, sizeof a.prevInc)) return 2;
        if (!eq (a.curInc, b.curInc, sizeof a.curInc)) return 3;
        // The gains are compared as values: the old shortcut of update () treats +0 and -0 of the tick as equal, so after a run of silent ticks (level +0 / -0) a gain can be -0 where
        // the optimised oscillator, which applies the last silent tick instead of skipping by value, has +0. That cannot reach the output: pg + (cg - pg) * t is +0 for every
        // sign of zero of pg and cg and equals cg * t for a non zero cg (and the render tests compare the output bit for bit).
        for (int i = 0; i < 16; ++i)
            if (a.prevGainL[i] != b.prevGainL[i] || a.prevGainR[i] != b.prevGainR[i] || a.curGainL[i] != b.curGainL[i] || a.curGainR[i] != b.curGainR[i])
                return 4;
        // (the frame of a lane beyond both counts is never read)
        for (int i = 0; i < std::max (a.curCount, a.prevCount); ++i)
            if (std::memcmp (&a.curFrameOf[i], &b.curFrameOf[i], 4) != 0)
                return 6;
        if (!eq (a.frameIdx, b.frameIdx, sizeof a.frameIdx)) return 7;
        if (!eq (a.filterState, b.filterState, sizeof a.filterState)) return 8;
        if (a.curCount != b.curCount || a.prevCount != b.prevCount) return 10;
        if (a.havePrev != b.havePrev) return 11;
        if (a.morphAge != b.morphAge) return 12;
        if (a.morphGroups != b.morphGroups) return 13;
        if (a.morphActive != b.morphActive) return 14;
        if (a.prevFrame != b.prevFrame || a.curFrame != b.curFrame) return 15;
        if (a.historyDirty != b.historyDirty) return 16;
        if (a.history.size() != b.history.size() || (!a.history.empty() && !eq (a.history.data(), b.history.data(), a.history.size() * sizeof (float)))) return 17;
        // the two cycles of each group by role (the optimised oscillator swaps the two buffers instead of copying)
        if (a.morphBuf.size() != b.morphBuf.size()) return 18;
        if (!a.morphBuf.empty())
            for (int g = 0; g < 2; ++g)
            {
                WtOsc& x = const_cast<WtOsc&> (a);
                WtOsc& y = const_cast<WtOsc&> (b);
                // a held morph: the optimised oscillator leaves its old buffer stale and reads the new one alone, while the reference holds the same
                // cycle in both: the new cycle of the held one must equal both cycles of the other
                const bool xh = x.morphHeld[g], yh = y.morphHeld[g];
                if (xh || yh)
                {
                    WtOsc& h = xh ? x : y;
                    WtOsc& o = xh ? y : x;
                    if (!eq (h.morphNew (g) - 1, o.morphNew (g) - 1, kMorphStride * sizeof (float)) || (!(xh && yh) && !eq (h.morphNew (g) - 1, o.morphOld (g) - 1, kMorphStride * sizeof (float)))) return 19;
                }
                else if (!eq (x.morphOld (g) - 1, y.morphOld (g) - 1, kMorphStride * sizeof (float)) || !eq (x.morphNew (g) - 1, y.morphNew (g) - 1, kMorphStride * sizeof (float)))
                    return 19;
            }
        return 0;
    }
    static bool sameState (const WtOsc& a, const WtOsc& b)
    {
        const int d = stateDiff (a, b);
        if (d != 0)
            std::printf ("state differs in field %d\n", d);
        return d == 0;
    }
    static const OscTick& tickOf (const WtOsc& o) { return o.tick; }
    static bool pending (const WtOsc& o) { return o.pending; }
    static int morphAge (const WtOsc& o) { return o.morphAge; }
};
} // namespace synth
} // namespace synthyboy

using namespace synthyboy::synth;

namespace
{
struct TestRng
{
    uint64_t s;
    explicit TestRng (uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 1) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<uint32_t> (s >> 16); }
    float uni() { return static_cast<float> (next() & 0xFFFFFF) / 16777216.0f; }
    float bi() { return uni() * 2.0f - 1.0f; }
    int range (int lo, int hi) { return lo + static_cast<int> (next() % static_cast<uint32_t> (hi - lo + 1)); }
    bool chance (int percent) { return static_cast<int> (next() % 100) < percent; }
};

std::vector<std::unique_ptr<Wavetable>> makeTables (TestRng& r)
{
    std::vector<std::unique_ptr<Wavetable>> v;
    for (int t = 0; t < 4; ++t)
    {
        const int frames = t == 0 ? 1 : r.range(2, 6);
        std::vector<std::vector<float>> cc (static_cast<size_t> (frames), std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f)), ss = cc;
        for (int f = 0; f < frames; ++f)
        {
            const int top = r.range (3, 1023);
            for (int h = 1; h <= top; ++h)
            {
                const float a = (r.chance (30) ? 0.0f : 1.0f) / static_cast<float> (h);
                cc[static_cast<size_t> (f)][static_cast<size_t> (h)] = a * r.bi();
                ss[static_cast<size_t> (f)][static_cast<size_t> (h)] = a * r.bi();
            }
        }
        v.push_back (std::make_unique<Wavetable>());
        v.back()->build (cc, ss, true);
        v.back()->buildSpectrum();
    }
    return v;
}

const int kWarps[] = { kWarpSync, kWarpFormant, kWarpQuantize, kWarpSqueeze, kWarpPulse, kWarpRmA, kWarpRmB, kWarpSyncVar, kWarpBendPlus, kWarpBendMinus,
                       kWarpBendBoth, kWarpAsymPlus, kWarpAsymMinus, kWarpAsymBoth, kWarpFlip, kWarpMirror, kWarpRemap1, kWarpRemap2, kWarpRemap3, kWarpRemap4, kWarpOddEven,
                       kWarpFilterLpf, kWarpFilterHpf, kWarpDistTube, kWarpDistSoftClip, kWarpDistHardClip, kWarpDistLinearFold, kWarpDistSineFold, kWarpFmTzA, kWarpFmExpB, kWarpFmLinA,
                       kWarpPdA, kWarpPdSelf, kWarpAmA, kWarpAmB, 49, 52, 57, 60, 67, 73 };

/** The patch generator: a full random OscTick, and mutations of a few fields (so that the shortcuts and the caches of the oscillator see both hits and misses). */
struct Patcher
{
    TestRng& r;
    const std::vector<std::unique_ptr<Wavetable>>& tables;
    std::vector<float> remap;
    int warpPercent = 25, morphPercent = 25;
    Patcher (TestRng& rr, const std::vector<std::unique_ptr<Wavetable>>& t) : r (rr), tables (t)
    {
        remap.resize (257);
        for (int i = 0; i <= 256; ++i)
            remap[static_cast<size_t> (i)] = std::min (1.0f, std::max (0.0f, static_cast<float> (i) / 256.0f + 0.1f * r.bi()));
    }
    int pickWarp() { return r.chance (100 - warpPercent) ? 0 : kWarps[r.next() % (sizeof kWarps / sizeof kWarps[0])]; }
    void field (OscTick& t, int which)
    {
        switch (which)
        {
            case 0: t.wt = r.chance (3) ? nullptr : tables[r.next() % tables.size()].get(); break;
            case 1: t.semis = r.chance (50) ? static_cast<float> (r.range (20, 110)) : 20.0f + 90.0f * r.uni(); break;
            case 2: t.frame = r.chance (10) ? (r.chance (50) ? 0.0f : 1.0f) : r.uni(); break;
            case 3: t.frameSpread = r.chance (40) ? 0.0f : r.bi(); break;
            case 4: t.level = r.chance (8) ? 0.0f : r.uni(); break;
            case 5: t.pan = r.chance (40) ? 0.0f : r.bi(); break;
            case 6: t.panRight = r.chance (40) ? 0.0f : r.bi(); break;
            case 7: t.voices = r.chance (30) ? 1 : r.range (1, 16); break;
            case 8: t.detuneSemis = r.chance (20) ? 0.0f : r.uni() * 2.0f; break;
            case 9: t.curve = r.chance (40) ? 0.0f : r.bi() * 8.0f; break;
            case 10: t.mode = r.range (0, 4); break;
            case 11: t.stack = r.range (0, 10); t.stackRepeat = r.range (0, 4); break;
            case 12: t.spread = r.chance (20) ? (r.chance (50) ? 0.0f : 1.0f) : r.uni(); break;
            case 13: t.blend = r.uni(); break;
            case 14: t.warp[0] = pickWarp(); t.warpAmount[0] = r.uni(); t.warpPhase[0] = r.bi() * 0.5f; break;
            case 15: t.warp[1] = r.chance (70) ? 0 : pickWarp(); t.warpAmount[1] = r.uni(); t.warpPhase[1] = r.bi() * 0.5f; break;
            case 16: t.warpSpread[0] = r.bi(); break;
            case 17: t.startPhase = r.uni(); break;
            case 18: t.remap = r.chance (50) ? remap.data() : nullptr; break;
            case 19: t.morphType = r.chance (100 - morphPercent) ? 0 : r.range (1, 11); break;
            case 20: t.morphAmount = r.uni(); break;
            case 21: t.morphSpread = r.chance (50) ? 0.0f : r.bi(); break;
            case 22: t.jump = r.chance (10); break;
            case 23: t.oversample = r.chance (10); break;
            case 24: t.smooth = r.chance (50); break;
            case 25: t.shareMorph = r.chance (50); break;
            case 26: t.fastMath = r.chance (60); break;
            case 27: t.lowMorph = r.chance (60); break;
            case 28: t.fastMath = r.chance (60); break;
            case 29: t.scalarWarp = r.chance (10); break;
            default: break;
        }
    }
    static constexpr int kFields = 30;
    OscTick fresh()
    {
        OscTick t;
        for (int i = 0; i < kFields; ++i)
            field (t, i);
        t.active = true;
        if (t.wt == nullptr)
            t.wt = tables[0].get();
        return t;
    }
    void mutate (OscTick& t)
    {
        switch (r.range (0, 6))
        {
            case 0: break; // unchanged: the shortcut of update ()
            case 1: field (t, 2); field (t, 4); field (t, 5); field (t, 20); break; // frame, level, pan, morph amount move
            case 2: field (t, 1); break;
            case 3: field (t, r.range (0, kFields - 1)); break;
            case 4: for (int i = 0; i < kFields; ++i) if (r.chance (12)) field (t, i); break;
            case 5: field (t, 4); field (t, 6); break;
            default: // the sign of a zero: equal as values, different as bytes
                for (float* f : { &t.pan, &t.panRight, &t.level, &t.frameSpread, &t.detuneSemis, &t.curve, &t.spread, &t.frame })
                    if (*f == 0.0f || r.chance (10))
                        *f = r.chance (50) ? 0.0f : -0.0f;
                break;
        }
        if (t.wt == nullptr && r.chance (70))
            t.wt = tables[0].get();
    }
};

struct Run
{
    WtOsc ref, opt;
    MorphCache cacheRef, cacheOpt;
    Rng rngRef, rngOpt;
    float cross[6][32];
    int periods = 0, mismatches = 0, stateMismatches = 0, plain = 0, warped = 0, morphing = 0, nonZero = 0, fmOnly = 0, filtered = 0, deferredPeriods = 0;
    Run()
    {
        ref.setReference (true);
        ref.prepareMorph();
        opt.prepareMorph();
        cacheRef.prepare();
        cacheOpt.prepare();
    }
};

float peak (const float* x, int n) { float m = 0.0f; for (int i = 0; i < n; ++i) m = std::max (m, std::fabs (x[i])); return m; }
} // namespace

TEST (imported_stepped_wavetable_uses_one_based_frame_boundaries)
{
    using synthyboy::synth::WtOsc;
    CHECK_EQ (WtOsc::steppedFrame (0.0f, 4, false), 0);
    CHECK_EQ (WtOsc::steppedFrame (64.74f / 256.0f, 4, false), 0);
    CHECK_EQ (WtOsc::steppedFrame (64.75f / 256.0f, 4, false), 0);   // exactly on the boundary: the frame before it
    CHECK_EQ (WtOsc::steppedFrame (64.76f / 256.0f, 4, false), 1);
    CHECK_EQ (WtOsc::steppedFrame (128.49f / 256.0f, 4, false), 1);
    CHECK_EQ (WtOsc::steppedFrame (128.51f / 256.0f, 4, false), 2);
    CHECK_EQ (WtOsc::steppedFrame (192.26f / 256.0f, 4, false), 3);
    CHECK_EQ (WtOsc::steppedFrame (227.666f / 256.0f, 9, false), 7);
    CHECK_EQ (WtOsc::steppedFrame (227.7f / 256.0f, 9, false), 8);
    CHECK_EQ (WtOsc::steppedFrame (1.0f, 9, false), 8);
    CHECK_EQ (WtOsc::steppedFrame (255.0f / 256.0f, 9, true), 7);
    CHECK_EQ (WtOsc::steppedFrame (129.0f / 256.0f, 256, false), 128);
}

TEST (imported_smooth_wavetable_uses_one_based_frame_law_and_clamps_tails)
{
    using synthyboy::synth::WtOsc;
    for (int frames : { 2, 4, 9, 16, 32 })
    {
        const float maxIdx = static_cast<float> (frames - 1);
        CHECK_NEAR (WtOsc::smoothFrame (0.0f, frames, false), 0.0f, 1.0e-5f);
        CHECK_NEAR (WtOsc::smoothFrame (1.0f / 256.0f, frames, false), 0.0f, 1.0e-5f);
        CHECK_NEAR (WtOsc::smoothFrame (128.5f / 256.0f, frames, false), 0.5f * static_cast<float> (frames), 1.0e-4f);
        CHECK_NEAR (WtOsc::smoothFrame (1.0f, frames, false), maxIdx, 1.0e-5f);
        CHECK_NEAR (WtOsc::smoothFrame (0.0f, frames, true), 0.0f, 1.0e-5f);
        CHECK_NEAR (WtOsc::smoothFrame (0.5f, frames, true), 0.5f * maxIdx, 1.0e-5f);
        CHECK_NEAR (WtOsc::smoothFrame (1.0f, frames, true), maxIdx, 1.0e-5f);
        CHECK_NEAR (WtOsc::smoothFrame (1.2f, frames, true), maxIdx, 1.0e-5f);
    }
}

TEST (random_start_phase_shares_its_first_draw_and_squares_the_range)
{
    using namespace synthyboy::synth;
    WtOsc osc;
    Rng rng;
    uint32_t full[WtOsc::kMaxVoices], half[WtOsc::kMaxVoices], other[WtOsc::kMaxVoices], next[WtOsc::kMaxVoices];
    const auto start = [&] (uint32_t* phases, float random, uint32_t serial, int oscillator) { osc.startRandomPhase (0.0f, random, rng, serial, oscillator, 16); osc.getPhases (phases); };
    start (full, 1.0f, 3, 0);
    start (half, 0.5f, 3, 0);
    start (other, 1.0f, 3, 1);
    start (next, 1.0f, 4, 0);
    for (int i = 0; i < WtOsc::kMaxVoices; ++i)
        CHECK_EQ (half[i], full[i] / 4u);
    const int lowestLane = 15; // the lower member of the outer pair for 16 voices takes the first draw
    CHECK_EQ (full[lowestLane], other[lowestLane]); // the oscillators of a note share it
    CHECK (full[0] != other[0]);
    CHECK (full[lowestLane] != next[lowestLane]); // another note has its own
}

TEST (imported_single_carrier_preserves_fractional_phase_across_split_blocks)
{
    WtOsc osc;
    osc.prepareMorph();
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1)), sine = cosine;
    sine[0][1] = 0.5f;
    Wavetable table;
    table.build (cosine, sine, false);
    OscTick t;
    t.wt = &table;
    t.active = t.exactBand = true;
    t.level = 1.0f;
    t.semis = 93.0f;
    Rng rng;
    osc.start (0.0f, 0.0f, rng);
    constexpr int frames = 48000;
    for (int i = 0; i < frames; i += kControlPeriod)
    {
        float l[kControlPeriod], r[kControlPeriod];
        osc.update (t, frames, rng);
        osc.updateMorph (frames, i == 0);
        osc.render (0, 7, l, r, nullptr, frames);
        osc.render (7, kControlPeriod - 7, l, r, nullptr, frames);
    }
    uint32_t phases[WtOsc::kMaxVoices];
    osc.getPhases (phases);
    // MIDI 93 is two octaves above measured A4. One second at 48 kHz.
    const double turns = 4.0 * 440.0030977635;
    CHECK_NEAR (static_cast<double> (phases[0]) / 4294967296.0, turns - std::floor (turns), 2e-9);
}

TEST (imported_single_carrier_smooths_level_before_each_halfband_phase)
{
    WtOsc osc;
    osc.prepareMorph();
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1)), sine = cosine;
    cosine[0][0] = 0.5f;
    Wavetable table;
    table.build (cosine, sine, false);
    OscTick t;
    t.wt = &table;
    t.active = t.exactBand = true;
    t.semis = 60.0f;
    Rng rng;
    osc.start (0, 0, rng);
    float state[classicwt::kHalfbandState] = {};
    float level = 0;
    for (int period = 0; period < 12; ++period)
    {
        t.level = period == 1 || period == 2 ? 1.0f : period == 3 ? 0.4f : 0.0f;
        const int frames = period == 1 ? 8 : kControlPeriod;
        osc.update (t, 48000, rng);
        osc.updateMorph (48000, period == 0);
        float l[kControlPeriod], r[kControlPeriod];
        osc.render (0, 3, l, r, nullptr, 48000, nullptr, nullptr, nullptr, frames);
        osc.render (3, frames - 3, l + 3, r + 3, nullptr, 48000, nullptr, nullptr, nullptr, frames);
        for (int k = 0; k < frames; ++k)
        {
            const float first = t.level + (level - t.level) * 0.95f;
            level = t.level + (first - t.level) * 0.95f;
            const float expected = classicwt::halfbandSample (0.5f * first, 0.5f * level, state);
            CHECK_NEAR (l[k], expected, 3e-5f);
            CHECK_NEAR (r[k], expected, 3e-5f);
        }
    }
}

TEST (imported_plain_decimator_follows_the_measured_dc_gate_response)
{
    float state[classicwt::kHalfbandState] = {};
    for (int i = 0; i < 2048; ++i)
        classicwt::halfbandSample (1.0f, 1.0f, state);
    constexpr float afterGate[] = { 1.0f, 1.0f, 0.990606f, 0.837257f, 0.261005f, -0.230231f, 0.055105f };
    for (float expected : afterGate)
        CHECK_NEAR (classicwt::halfbandSample (0.0f, 0.0f, state), expected, 3.0e-6f);
}

TEST (super_detune_follows_its_curve)
{
    using namespace synthyboy::synth;
    // Super detune (mode = 1) follows 0.65*t + 0.35*t^4.
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1));
    auto sine = cosine;
    cosine[0][1] = 1.0f;
    Wavetable table;
    table.build (cosine, sine, true);

    auto measureSuperPairs = [&] (double outSemis[3])
    {
        WtOsc o;
        OscTick t;
        t.wt = &table;
        t.active = true;
        t.level = 1.0f;
        t.semis = 48.0f;
        t.voices = 7;
        t.detuneSemis = 1.0f;
        t.mode = 1;
        t.spread = 1.0f;
        Rng r;
        o.start (0.0f, 0.0f, r);
        o.update (t, 48000.0, r);
        const double f0 = 440.003097764 * std::exp2 ((48.0 - 69.0) / 12.0);
        auto semisOf = [&] (int lane)
        {
            const double freq = static_cast<double> (o.laneInc (lane)) * 48000.0;
            return std::abs (12.0 * std::log2 (freq / f0));
        };
        outSemis[0] = semisOf (1); // tt = 1/3 (lanes 1,2 = innermost pair)
        outSemis[1] = semisOf (3); // tt = 2/3
        outSemis[2] = semisOf (5); // tt = 3/3
    };
    double semis[3] = {};
    measureSuperPairs (semis);
    CHECK_NEAR (semis[0], std::tan (1.0 / 3.0) / std::tan (1.0), 1.0e-4);
    CHECK_NEAR (semis[1], std::tan (2.0 / 3.0) / std::tan (1.0), 1.0e-4);
    CHECK_NEAR (semis[2], 1.0, 1.0e-4);
}

TEST (imported_wavetable_output_reproduces_the_short_onset_across_warp_qualities)
{
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1));
    auto sine = cosine;
    cosine[0][1] = 1.0f;
    Wavetable table;
    table.build (cosine, sine, true);

    // Low note and peak phase approximate a unit step over the first control period.
    for (const int oversample : { 1, 2 })
    {
        OscTick t;
        t.wt = &table;
        t.active = true;
        t.level = 1.0f;
        t.semis = 0.0f;
        t.oversample = oversample != 1;
        WtOsc whole, split;
        Rng wholeRng, splitRng;
        whole.prepareMorph();
        split.prepareMorph();
        float left[kControlPeriod], right[kControlPeriod], leftSplit[kControlPeriod], rightSplit[kControlPeriod];
        float baseline[kControlPeriod];
        for (int trigger = 0; trigger < 2; ++trigger)
        {
            whole.start (0.0f, 0.0f, wholeRng);
            split.start (0.0f, 0.0f, splitRng);
            whole.update (t, 48000.0, wholeRng);
            split.update (t, 48000.0, splitRng);
            whole.render (0, kControlPeriod, left, right, nullptr, 48000.0);
            split.render (0, 7, leftSplit, rightSplit, nullptr, 48000.0);
            split.render (7, kControlPeriod - 7, leftSplit + 7, rightSplit + 7, nullptr, 48000.0);
            for (int i = 0; i < kControlPeriod; ++i)
            {
                CHECK_NEAR (left[i], leftSplit[i], 1.0e-6f);
                CHECK_NEAR (right[i], rightSplit[i], 1.0e-6f);
                if (trigger == 0)
                    baseline[i] = left[i];
                else
                    CHECK_EQ (left[i], baseline[i]);
            }
        }
        const float steady = left[kControlPeriod - 1];
        CHECK (steady > 0.1f);
        CHECK_NEAR (left[0] / steady, 0.0f, 0.01f);
        CHECK_NEAR (left[3] / steady, 0.16f, 0.07f);
        CHECK_NEAR (left[4] / steady, 0.74f, 0.23f);
        CHECK_NEAR (left[5] / steady, 1.23f, 0.12f);
    }
}

// A plain imported carrier runs at twice the host rate. Its output decimator
// passes the low harmonics, folds the first partial in the transition band and
// rejects the higher partials. The first fold was measured on the source
// Init saw at three octaves, relative to the stored magnitude of that partial.
TEST (imported_plain_table_matches_the_measured_decimator_transition_band)
{
    constexpr int kTop = 600;
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1)), sine = cosine;
    for (int h = 1; h <= kTop; ++h)
        sine[0][static_cast<size_t> (h)] = 1.0f / static_cast<float> (h); // every harmonic at 1 / h
    Wavetable table;
    table.build (cosine, sine, false);
    constexpr double kRate = 48000.0;
    for (const int key : { 60, 72, 84 })
    {
        OscTick t;
        t.wt = &table;
        t.active = true;
        t.level = 1.0f;
        t.semis = static_cast<float> (key);
        t.smooth = true;
        t.blendLevels = true;
        t.exactBand = true;
        WtOsc osc;
        Rng rng;
        MorphCache cache;
        osc.prepareMorph();
        cache.prepare();
        osc.start (0.0f, 0.0f, rng);
        std::vector<float> out;
        for (int period = 0; period < 400; ++period)
        {
            float left[kControlPeriod], right[kControlPeriod];
            osc.update (t, kRate, rng);
            osc.updateMorph (kRate, period == 0, &cache);
            osc.render (0, kControlPeriod, left, right, nullptr, kRate);
            if (period >= 100)
                out.insert (out.end(), left, left + kControlPeriod);
        }
        CHECK (osc.isMorphActive());
        const double f0 = 440.0 * std::pow (2.0, (key - 69) / 12.0);
        const int K = static_cast<int> (0.5 * kRate / f0);
        auto level = [&] (double f) // Hann windowed single frequency amplitude
        {
            double re = 0.0, im = 0.0, wsum = 0.0;
            const size_t n = out.size();
            for (size_t i = 0; i < n; ++i)
            {
                const double w = 0.5 - 0.5 * std::cos (2.0 * M_PI * static_cast<double> (i) / static_cast<double> (n));
                re += w * out[i] * std::cos (2.0 * M_PI * f * static_cast<double> (i) / kRate);
                im += w * out[i] * std::sin (2.0 * M_PI * f * static_cast<double> (i) / kRate);
                wsum += w;
            }
            return 2.0 * std::sqrt (re * re + im * im) / wsum;
        };
        const double a1 = level (f0);
        CHECK (a1 > 0.05);
        for (int k = 2; k * f0 <= 23000.0; ++k)
        {
            const double db = 20.0 * std::log10 (level (k * f0) * k / a1);
            CHECK_NEAR (db, 0.0, 0.2);
        }
        const int edge = K + 1;
        CHECK_NEAR (20.0 * std::log10 (edge * level (kRate - edge * f0) / a1), -4.95, 0.35);
        for (int k = K + 8; k <= kTop; k += 7)
        {
            const double fold = std::fabs (kRate * std::round (k * f0 / kRate) - k * f0);
            const double near = fold / f0 - std::round (fold / f0);
            if (std::fabs (near) < 0.2)
                continue; // lands on a real harmonic
            CHECK (20.0 * std::log10 (level (fold) / a1) < -70.0); // no alias
        }
    }
}

TEST (imported_warp_pair_keeps_its_timing_across_render_chunks)
{
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1));
    auto sine = cosine;
    sine[0][1] = 1.0f;
    Wavetable table;
    table.build (cosine, sine, true);
    for (const bool fastMath : { false, true })
    {
        OscTick tick;
        tick.wt = &table;
        tick.active = true;
        tick.level = 1.0f;
        tick.fastMath = fastMath;
        tick.warp[0] = kWarpDistTube;
        tick.warp[1] = kWarpDistSineShaper;
        tick.warpAmount[0] = 0.57f;
        tick.warpAmount[1] = 0.43f;
        WtOsc whole, split;
        Rng wholeRng, splitRng;
        whole.prepareMorph();
        split.prepareMorph();
        whole.start (0.25f, 0.0f, wholeRng);
        split.start (0.25f, 0.0f, splitRng);
        whole.update (tick, 48000.0, wholeRng);
        tick.scalarWarp = true;
        split.update (tick, 48000.0, splitRng);
        for (int period = 0; period < 4; ++period)
        {
            float left[kControlPeriod], right[kControlPeriod], splitLeft[kControlPeriod], splitRight[kControlPeriod];
            whole.render (0, kControlPeriod, left, right, nullptr, 48000.0);
            split.render (0, 7, splitLeft, splitRight, nullptr, 48000.0);
            split.render (7, kControlPeriod - 7, splitLeft + 7, splitRight + 7, nullptr, 48000.0);
            CHECK (peak (left, kControlPeriod) > 0.1f);
            for (int i = 0; i < kControlPeriod; ++i)
            {
                CHECK_NEAR (left[i], splitLeft[i], 1.0e-6f);
                CHECK_NEAR (right[i], splitRight[i], 1.0e-6f);
            }
        }
    }
}

TEST (classic_oscillator_advances_its_phase_at_zero_level)
{
    TestRng r (19);
    const auto tables = makeTables (r);
    WtOsc muted, audible;
    Rng a, b;
    muted.start (0.25f, 0.0f, a);
    audible.start (0.25f, 0.0f, b);
    OscTick t;
    t.wt = tables[0].get();
    t.semis = 81.0f;
    t.active = true;
    float l[32], rbuf[32];
    for (int period = 0; period < 12; ++period)
    {
        t.level = 1.0f;
        audible.update (t, 48000.0, a);
        audible.render (0, 32, l, rbuf, nullptr, 48000.0);
        t.level = 0.0f;
        CHECK (!muted.deferSilent (t, 48000.0, false, period == 0));
        muted.update (t, 48000.0, b);
        muted.render (0, 32, l, rbuf, nullptr, 48000.0);
        CHECK_EQ (peak (l, 32), 0.0f);
        CHECK_EQ (peak (rbuf, 32), 0.0f);
    }
    uint32_t expected[WtOsc::kMaxVoices], actual[WtOsc::kMaxVoices];
    audible.getPhases (expected);
    muted.getPhases (actual);
    CHECK_EQ (actual[0], expected[0]);
}

TEST (wt_osc_muted_voice_keeps_every_unison_lane_at_the_limit)
{
    TestRng r (19);
    const auto tables = makeTables (r);
    constexpr double rate = 48000.0;
    constexpr int maxLanes = WtOsc::kMaxVoices;
    WtOsc muted, reference;
    Rng mutedRng, referenceRng;
    muted.start (0.25f, 0.0f, mutedRng);
    reference.start (0.25f, 0.0f, referenceRng);
    OscTick t;
    t.wt = tables[0].get();
    t.active = true;
    t.level = 1.0f;
    t.semis = 81.0f;
    t.detuneSemis = 0.8f;
    for (int voices : { maxLanes - 1, maxLanes, maxLanes, maxLanes + 1 })
    {
        t.voices = voices;
        reference.update (t, rate, referenceRng);
        CHECK (muted.deferSilentVoice (t, rate, false));
        const int expectedLanes = std::min (voices, maxLanes);
        CHECK (muted.laneInc (expectedLanes - 1) != muted.laneInc (0));
        for (int lane = 0; lane < maxLanes; ++lane)
            CHECK_EQ (muted.laneInc (lane), reference.laneInc (lane));
    }
}

// ---- round 13: the stagger of the morph rebuilds (WtOsc::setMorphStagger) -------------------------------------------------------------------------------
namespace
{
/** One voice's oscillator with a morph, driven period by period as Voice::tick and Voice::render do; `builds` counts the morph cycle builds (a build sets the age back). */
struct StaggerVoice
{
    WtOsc osc;
    MorphCache cache;
    Rng rng;
    bool first = true;
    StaggerVoice() { osc.prepareMorph(); cache.prepare(); }
    void start (uint32_t n)
    {
        osc.start (0.0f, 0.0f, rng);
        osc.setMorphStagger (n);
        first = true;
    }
    /** One control period; true if it built a morph cycle. */
    bool period (const OscTick& t, float* L, float* R)
    {
        osc.update (t, 44100.0, rng);
        const int before = WtOscOptTest::morphAge (osc);
        osc.updateMorph (44100.0, first, &cache);
        const bool built = first || WtOscOptTest::morphAge (osc) < before;
        first = false;
        osc.render (0, 32, L, R, nullptr, 44100.0);
        return built;
    }
};

OscTick morphTick (const Wavetable* wt, int morphType, bool low, int voices)
{
    OscTick t;
    t.wt = wt;
    t.semis = 57.0f;
    t.voices = voices;
    t.detuneSemis = 0.2f;
    t.spread = 0.5f;
    t.blend = 0.7f;
    t.level = 0.7f;
    t.frame = 0.4f;
    t.morphType = morphType;
    t.morphAmount = 0.3f;
    t.lowMorph = t.fastMath = low;
    t.active = true;
    return t;
}
} // namespace

// The slot: the 8 evenly spaced periods k P / 8 in the order 0, 2, 4, 6, 1, 3, 5, 7 of the seed mod 8; any 8 consecutive seeds take all 8 of them.
TEST (wt_osc_morph_stagger_slots_are_evenly_spaced)
{
    const int expect16[8] = { 0, 4, 8, 12, 2, 6, 10, 14 };
    for (uint32_t n = 0; n < 32; ++n)
    {
        CHECK_EQ (WtOsc::morphStaggerSlot (n, 16), expect16[n & 7u]);
        CHECK_EQ (WtOsc::morphStaggerSlot (n, 8), expect16[n & 7u] / 2);
    }
    for (int P : { 8, 16 })
        for (uint32_t from = 0; from < 40; ++from)
        {
            int seen = 0;
            for (uint32_t n = from; n < from + 8u; ++n)
                seen |= 1 << WtOsc::morphStaggerSlot (n, P);
            int expect = 0;
            for (int k = 0; k < 8; ++k)
                expect |= 1 << (k * P / 8);
            CHECK_EQ (seen, expect);
        }
    CHECK_EQ (WtOsc::morphStaggerSeed (10, 0), 10u);
    CHECK_EQ (WtOsc::morphStaggerSeed (10, 1), 14u);
}

// (c) The schedule. The voices of a chord start in the same control period (any of the 4 periods of a 128 sample block); serials consecutive from any first serial; 8 voices x 1 morph
// oscillator (Stretched Glass Choir) and 4 voices x 2 (Shepard Ascent: oscillators 0 and 1), tier low (a build every 16 periods) and full (every 8). Counted: the builds in each of the 8 blocks
// after the block of the start (the start block holds the builds of the note start, which are not moved). Flat: max - min <= 1 in every case (the old schedule: all in one block of 4).
// Restarts and voice stealing (a voice restarted at a random period with a new serial, 2000 periods, 8 voices): the first build is in the period of the start and no voice ever goes longer
// than one rebuild period between two builds.
TEST (wt_osc_morph_stagger_spreads_a_chord_flat_and_never_skips_a_rebuild)
{
    TestRng r (777);
    const auto tables = makeTables (r);
    float L[32], R[32];
    int cases = 0, flat = 0, worstSpread = 0, oldWorstSpread = 0;
    for (int low = 0; low < 2; ++low)
        for (int layout = 0; layout < 2; ++layout)
            for (int stagger = 0; stagger < 2; ++stagger)
                for (uint32_t serial0 = 0; serial0 < 16; ++serial0)
                    for (int phase = 0; phase < 4; ++phase)
                    {
                        const int notes = layout == 0 ? 8 : 4, oscs = layout == 0 ? 1 : 2;
                        std::vector<std::unique_ptr<StaggerVoice>> v;
                        for (int i = 0; i < notes * oscs; ++i)
                            v.push_back (std::make_unique<StaggerVoice>());
                        const OscTick t = morphTick (tables[2].get(), layout == 0 ? kMorphHarmonicStretch : kMorphShepard, low != 0, 1);
                        int perBlock[10] = {};
                        for (int per = 0; per < 4 * 10; ++per)
                        {
                            const int rel = per - phase;   // the chord starts in period `phase` of block 0
                            for (int i = 0; i < notes * oscs; ++i)
                            {
                                if (rel < 0)
                                    continue;
                                if (rel == 0)
                                    v[static_cast<size_t> (i)]->start (stagger != 0 ? WtOsc::morphStaggerSeed (serial0 + static_cast<uint32_t> (i / oscs), i % oscs) : 0u);
                                if (v[static_cast<size_t> (i)]->period (t, L, R) && per >= 4)
                                    ++perBlock[per / 4];
                            }
                        }
                        int mx = 0, mn = 1 << 20;
                        for (int b = 1; b <= 8; ++b)
                        {
                            mx = std::max (mx, perBlock[b]);
                            mn = std::min (mn, perBlock[b]);
                        }
                        if (stagger != 0)
                        {
                            ++cases;
                            flat += mx - mn <= 1 ? 1 : 0;
                            worstSpread = std::max (worstSpread, mx - mn);
                        }
                        else
                            oldWorstSpread = std::max (oldWorstSpread, mx - mn);
                    }
    std::printf ("    chords started in one block: %d cases, %d flat (builds per block max - min <= 1, worst %d); without the stagger the worst is %d\n", cases, flat, worstSpread, oldWorstSpread);
    CHECK_EQ (cases, 2 * 2 * 16 * 4);
    CHECK_EQ (flat, cases);
    CHECK (oldWorstSpread >= 4);
    // a chord of 4 notes with one morph oscillator (not exact for every first serial: at most 2 builds apart in a block of 4 periods, tier low, against 4 without the stagger)
    int worst4 = 0;
    for (uint32_t serial0 = 0; serial0 < 16; ++serial0)
        for (int phase = 0; phase < 4; ++phase)
        {
            std::vector<std::unique_ptr<StaggerVoice>> v;
            for (int i = 0; i < 4; ++i)
                v.push_back (std::make_unique<StaggerVoice>());
            const OscTick t = morphTick (tables[2].get(), kMorphHarmonicStretch, true, 1);
            int perBlock[10] = {};
            for (int per = phase; per < 40; ++per)
                for (int i = 0; i < 4; ++i)
                {
                    if (per == phase)
                        v[static_cast<size_t> (i)]->start (WtOsc::morphStaggerSeed (serial0 + static_cast<uint32_t> (i), 0));
                    if (v[static_cast<size_t> (i)]->period (t, L, R) && per >= 4)
                        ++perBlock[per / 4];
                }
            int mx = 0, mn = 1 << 20;
            for (int b = 1; b <= 8; ++b)
            {
                mx = std::max (mx, perBlock[b]);
                mn = std::min (mn, perBlock[b]);
            }
            worst4 = std::max (worst4, mx - mn);
        }
    std::printf ("    a chord of 4 notes, one morph oscillator, tier low: builds per block max - min at most %d (every first serial and start period)\n", worst4);
    CHECK (worst4 <= 2);

    // restarts and stealing
    int longestGap[2] = {}, starts = 0, firstBuildAtStart = 0;
    for (int low = 0; low < 2; ++low)
    {
        const int P = low != 0 ? 16 : 8;
        std::vector<std::unique_ptr<StaggerVoice>> v;
        std::vector<int> last (8, -1);
        for (int i = 0; i < 8; ++i)
            v.push_back (std::make_unique<StaggerVoice>());
        OscTick t = morphTick (tables[3].get(), kMorphShepard, low != 0, 2);
        uint32_t serial = 5;
        for (int per = 0; per < 2000; ++per)
        {
            t.morphAmount = 0.5f + 0.4f * std::sin (0.01f * static_cast<float> (per));   // a moving morph
            for (int i = 0; i < 8; ++i)
            {
                const bool restart = per == 0 || r.chance (2);
                if (restart)
                {
                    v[static_cast<size_t> (i)]->start (WtOsc::morphStaggerSeed (serial++, i & 1));
                    ++starts;
                }
                const bool built = v[static_cast<size_t> (i)]->period (t, L, R);
                if (restart)
                {
                    firstBuildAtStart += built ? 1 : 0;
                    last[static_cast<size_t> (i)] = per;
                }
                else if (built)
                {
                    longestGap[low] = std::max (longestGap[low], per - last[static_cast<size_t> (i)]);
                    last[static_cast<size_t> (i)] = per;
                }
                else
                    CHECK (per - last[static_cast<size_t> (i)] < P);   // the build is due at most P periods after the last
            }
        }
    }
    std::printf ("    restarts: %d note starts, every one built in its first period: %s; longest gap between two builds of a voice: %d periods (low, P = 16), %d (full, P = 8)\n", starts,
                 firstBuildAtStart == starts ? "yes" : "no", longestGap[1], longestGap[0]);
    CHECK_EQ (firstBuildAtStart, starts);
    CHECK (longestGap[1] <= 16);
    CHECK (longestGap[0] <= 8);
}

// Pattern copied from wt_osc_silent_oscillator_early_out_is_bit_identical_when_the_level_rises_later (lines 511-620)
// and makeTables / OscTick setup (lines 1-140).
TEST (wt_osc_smooth_frame_scan_ramps_per_sample)
{
    // 1. Build a 2-frame Wavetable:
    //    frame 0: sinCoeff[0][1] = +1.0f (+sin(2 pi x))
    //    frame 1: sinCoeff[1][1] = -1.0f (-sin(2 pi x))
    //    all other harmonics 0, normalizePeak = true.
    //    Linear blend w in [0, 1] gives y(p, w) = (1 - 2 w) * sin(2 pi p).
    std::vector<std::vector<float>> cc (2, std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f));
    std::vector<std::vector<float>> ss = cc;
    ss[0][1] = 1.0f;
    ss[1][1] = -1.0f;
    Wavetable wt;
    wt.build (cc, ss, true);

    // 2. Run two WtOsc instances:
    //    oscConst with frame = 0.0f constant.
    //    oscSweep whose frame steps linearly by df = 1.0f / 32.0f = 0.03125f per 32-sample period.
    //    sr = 48000.0, voices = 1, level = 1.0f, pan = 0.0f, smooth = true, semis = 0.0f (f = 8.1758 Hz).
    //    start (0.25f, 0.0f, rng) -> phase moves from 0.25 to 0.3045, keeping oscConst in [0.94, 1.00].
    WtOsc oscConst, oscSweep;
    Rng rngConst, rngSweep;
    oscConst.start (0.25f, 0.0f, rngConst);
    oscSweep.start (0.25f, 0.0f, rngSweep);

    OscTick tConst;
    tConst.wt = &wt;
    tConst.voices = 1;
    tConst.level = 1.0f;
    tConst.pan = 0.0f;
    tConst.panRight = 0.0f;
    tConst.smooth = true;
    tConst.semis = 0.0f;
    tConst.frame = 0.0f;
    tConst.active = true;

    OscTick tSweep = tConst;

    // Priming period -1 with jump = true, frame = 0.0f (so prevFrameOf = 0.0f)
    tConst.jump = true;
    tSweep.jump = true;
    oscConst.update (tConst, 48000.0, rngConst);
    oscSweep.update (tSweep, 48000.0, rngSweep);
    tConst.jump = false;
    tSweep.jump = false;

    float constL[320] = {}, constR[320] = {};
    float sweepL[320] = {}, sweepR[320] = {};

    for (int p = 0; p < 10; ++p)
    {
        tSweep.frame = static_cast<float> (p + 1) * 0.03125f;
        oscConst.update (tConst, 48000.0, rngConst);
        oscSweep.update (tSweep, 48000.0, rngSweep);

        oscConst.render (0, 32, constL + p * 32, constR + p * 32, nullptr, 48000.0);
        oscSweep.render (0, 32, sweepL + p * 32, sweepR + p * 32, nullptr, 48000.0);
    }

    // 3. Recover instantaneous blend weight w[k] = 0.5f * (1.0f - sweepL[k] / constL[k])
    float w[320];
    for (int k = 0; k < 320; ++k)
        w[k] = 0.5f * (1.0f - sweepL[k] / constL[k]);

    float maxStep = 0.0f;
    float minInnerStep = 1.0f;
    for (int k = 1; k < 320; ++k)
    {
        const float step = std::fabs (w[k] - w[k - 1]);
        maxStep = std::max (maxStep, step);
        if ((k % 32) != 0)
            minInnerStep = std::min (minInnerStep, step);
    }

    // the one-based frame law maps the knob to (256 knob - 1) * frames / 255: a step of the knob per period is ramped over its 32 samples
    const float perSample = 0.03125f * 256.0f * 2.0f / 255.0f / 32.0f;
    CHECK (maxStep < 1.5f * perSample);
    CHECK (minInnerStep > 0.5f * perSample);

    // 4. Split period (t0 = 0, n = 10 then t0 = 10, n = 22) on oscSweep
    tSweep.frame = 11.0f * 0.03125f;
    oscConst.update (tConst, 48000.0, rngConst);
    oscSweep.update (tSweep, 48000.0, rngSweep);

    float splitConstL[32] = {}, splitConstR[32] = {};
    float splitSweepL[32] = {}, splitSweepR[32] = {};

    oscConst.render (0, 10, splitConstL, splitConstR, nullptr, 48000.0);
    oscSweep.render (0, 10, splitSweepL, splitSweepR, nullptr, 48000.0);
    oscConst.render (10, 22, splitConstL + 10, splitConstR + 10, nullptr, 48000.0);
    oscSweep.render (10, 22, splitSweepL + 10, splitSweepR + 10, nullptr, 48000.0);

    float wSplit[32];
    for (int k = 0; k < 32; ++k)
        wSplit[k] = 0.5f * (1.0f - splitSweepL[k] / splitConstL[k]);

    float maxSplitStep = std::fabs (wSplit[0] - w[319]);
    for (int k = 1; k < 32; ++k)
        maxSplitStep = std::max (maxSplitStep, std::fabs (wSplit[k] - wSplit[k - 1]));

    CHECK (maxSplitStep < 1.5f * perSample);
}

TEST (wt_osc_external_shared_morph_scratch_owns_no_scratch)
{
    TestRng r (42);
    const auto tables = makeTables (r);
    const Wavetable* wt = tables[1].get();

    MorphScratch sharedScratch;
    WtOsc shared0, shared1;
    shared0.prepareMorph (&sharedScratch, 4);
    shared1.prepareMorph (&sharedScratch, 4);

    WtOsc priv0, priv1;
    priv0.prepareMorph();
    priv1.prepareMorph();

    // Verify memory bounds for tier-sized history and external shared scratch
    constexpr size_t sharedBytes = synthyboy::synth::WtOscOptTest::kOwnedWithSharedScratch;
    CHECK_EQ (shared0.morphOwnedBytes(), sharedBytes);
    CHECK_EQ (shared1.morphOwnedBytes(), sharedBytes);
    CHECK (priv0.morphOwnedBytes() > 60000);
    CHECK (priv1.morphOwnedBytes() > 60000);

    // Verify clearState preserves scratch pointer and tier history
    shared0.clearState();
    CHECK_EQ (shared0.morphOwnedBytes(), sharedBytes);

    const int morphTypes[4] = { kMorphVocode, kMorphHarmonicStretch, kMorphSmear, kMorphPhaseDisperse };

    for (int m = 0; m < 4; ++m)
    {
        const int mType = morphTypes[m];

        OscTick t0;
        t0.wt = wt;
        t0.semis = 48.0f; // C3
        t0.voices = 4;
        t0.detuneSemis = 0.25f;
        t0.spread = 0.5f;
        t0.blend = 0.7f;
        t0.level = 0.5f;
        t0.frame = 0.35f;
        t0.morphType = mType;
        t0.morphAmount = 0.6f;
        t0.warp[0] = kWarpSync;
        t0.warpAmount[0] = 0.45f;
        t0.active = true;

        OscTick t1 = t0;
        t1.semis = 55.0f; // G3
        t1.frame = 0.75f;
        t1.morphAmount = 0.4f;
        t1.warpAmount[0] = 0.35f;

        // Reset state for clean comparison
        shared0.clearState();
        shared1.clearState();
        priv0.clearState();
        priv1.clearState();

        Rng rngS0, rngS1, rngP0, rngP1;
        shared0.start (0.125f, 0.5f, rngS0);
        shared1.start (0.375f, 0.5f, rngS1);
        priv0.start (0.125f, 0.5f, rngP0);
        priv1.start (0.375f, 0.5f, rngP1);

        constexpr int kTotalSamples = 4096;
        constexpr int kChunk = 32;
        constexpr int kPeriods = kTotalSamples / kChunk;
        float chordSharedL[kTotalSamples] = {}, chordSharedR[kTotalSamples] = {};
        float chordPrivL[kTotalSamples] = {}, chordPrivR[kTotalSamples] = {};

        const double sampleRate = 44100.0;

        for (int p = 0; p < kPeriods; ++p)
        {
            const bool firstOfNote = (p == 0);

            // Render shared scratch instances
            shared0.update (t0, sampleRate, rngS0);
            shared0.updateMorph (sampleRate, firstOfNote, nullptr);
            float s0L[kChunk], s0R[kChunk];
            shared0.render (0, kChunk, s0L, s0R, nullptr, sampleRate);

            shared1.update (t1, sampleRate, rngS1);
            shared1.updateMorph (sampleRate, firstOfNote, nullptr);
            float s1L[kChunk], s1R[kChunk];
            shared1.render (0, kChunk, s1L, s1R, nullptr, sampleRate);

            // Render private scratch instances
            priv0.update (t0, sampleRate, rngP0);
            priv0.updateMorph (sampleRate, firstOfNote, nullptr);
            float p0L[kChunk], p0R[kChunk];
            priv0.render (0, kChunk, p0L, p0R, nullptr, sampleRate);

            priv1.update (t1, sampleRate, rngP1);
            priv1.updateMorph (sampleRate, firstOfNote, nullptr);
            float p1L[kChunk], p1R[kChunk];
            priv1.render (0, kChunk, p1L, p1R, nullptr, sampleRate);

            for (int i = 0; i < kChunk; ++i)
            {
                chordSharedL[p * kChunk + i] = s0L[i] + s1L[i];
                chordSharedR[p * kChunk + i] = s0R[i] + s1R[i];
                chordPrivL[p * kChunk + i] = p0L[i] + p1L[i];
                chordPrivR[p * kChunk + i] = p0R[i] + p1R[i];
            }
        }

        // Must be bit-identical between shared and legacy private scratch
        CHECK_EQ (std::memcmp (chordSharedL, chordPrivL, sizeof (chordSharedL)), 0);
        CHECK_EQ (std::memcmp (chordSharedR, chordPrivR, sizeof (chordSharedR)), 0);

        double sumAbs = 0.0;
        for (int i = 0; i < kTotalSamples; ++i)
            sumAbs += static_cast<double> (std::fabs (chordSharedL[i]));

        CHECK (sumAbs > 10.0); // signal is audible and non-zero
    }
}



// ---- the mip level blend of tier high (OscTick::blendLevels, docs/dsp-knowledge/antialiasing.md "Mip level blend") ----------------------------------------------------------------
namespace
{
/** A table of one frame with the given harmonics (sine components). */
std::unique_ptr<Wavetable> harmonicTable (const std::vector<std::pair<int, float>>& harmonics)
{
    std::vector<std::vector<float>> cc (1, std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f)), ss = cc;
    for (const auto& h : harmonics)
        ss[0][static_cast<size_t> (h.first)] = h.second;
    auto wt = std::make_unique<Wavetable>();
    wt->build (cc, ss, false);
    return wt;
}

OscTick plainTick (const Wavetable* wt, float semis, bool blend)
{
    OscTick t;
    t.wt = wt;
    t.semis = semis;
    t.level = 1.0f;
    t.voices = 1;
    t.spread = 0.0f;
    t.active = true;
    t.blendLevels = blend;
    return t;
}

float semisOfRatio (double ratio, double rate) { return static_cast<float> (69.0 + 12.0 * std::log2 (0.5 * rate / ratio / 440.0)); }

} // namespace

TEST (imported_plain_wavetable_preserves_safe_partials_without_folding_the_next_band)
{
    constexpr double rate = 48000.0;
    constexpr int frames = 4096;
    constexpr int bin = 90; // 1054.69 Hz: harmonic 17 is in band, 23 and 31 would fold
    const double ratio = static_cast<double> (frames) / (2 * bin);
    for (bool denseBand : { false, true })
    {
        const auto wt = harmonicTable ({ { 1, 0.5f }, { 17, 0.06f }, { 23, denseBand ? 0.15f : 0.0f }, { 31, 0.025f } });
        for (bool blend : { false, true })
        for (bool simple : { false, true })
        {
            OscTick tick = plainTick (wt.get(), semisOfRatio (ratio, rate), blend);
            WtOsc osc;
            osc.setSimpleFast (simple);
            osc.prepareMorph();
            Rng rng;
            osc.start (0.0f, 0.0f, rng);
            std::vector<float> signal (frames);
            float left[kControlPeriod], right[kControlPeriod];
            for (int i = -kControlPeriod; i < frames; i += kControlPeriod)
            {
                osc.update (tick, rate, rng);
                osc.render (0, kControlPeriod, left, right, nullptr, rate);
                if (i >= 0)
                    std::copy_n (left, kControlPeriod, signal.data() + i);
            }
            auto amplitude = [&] (int harmonic)
            {
                std::complex<double> sum {};
                for (int i = 0; i < frames; ++i)
                    sum += static_cast<double> (signal[i]) * std::polar (1.0, -6.283185307179586 * harmonic * bin * i / frames);
                return std::abs (sum);
            };
            const double fundamental = amplitude (1);
            CHECK (fundamental > 1.0);
            const double h17 = amplitude (17) / fundamental;
            if (! denseBand)
                CHECK (h17 > 0.08 && h17 < 0.14);
            else
                CHECK (h17 < 0.0001);
            CHECK (amplitude (23) / fundamental < 0.0001);
            CHECK (amplitude (31) / fundamental < 0.0001);
        }
    }
}

// A slow sweep across two level boundaries. The table holds one harmonic (50) that level 7 (45 harmonics) does not have and levels 6 and 5 (64, 91) have in full, so the output is
// that harmonic times the weight of the levels that hold it; two oscillators a quarter of its cycle apart give the envelope sample by sample. Hard pick: the harmonic switches on
// inside one sample. Blend: the envelope follows Wavetable::levelBlend () and no sample step exceeds the bound: the weight moves linearly inside a period, by at most dW (the largest
// change of levelBlend () between two periods of this sweep), and at a level change it may snap by what the last period still held of its second level, again at most dW; so a step
// is at most A * dW plus the ripple of the table read, which is measured on the held note before the sweep.
TEST (wt_osc_level_blend_sweep_has_no_step)
{
    const double rate = 48000.0;
    const int harmonic = 50;
    const float amp = 0.5f;
    const auto wt = harmonicTable ({ { harmonic, amp } });
    for (int dir = 0; dir < 2; ++dir)
    {
        const double ratioFrom = dir == 0 ? 60.0 : 100.0, ratioTo = dir == 0 ? 100.0 : 60.0; // across 64 (level 7 -> 6) and 91 (level 6 -> 5), and back
        const int hold = 64, sweep = 6000;
        double maxStep[2] = { 0.0, 0.0 }, ripple = 0.0, maxDw = 0.0, envErr = 0.0, envLo = 1.0, envHi = 0.0, heldSum = 0.0;
        int heldCount = 0;
        for (int blend = 0; blend < 2; ++blend)
        {
            WtOsc a, b;
            a.prepareMorph();
            b.prepareMorph();
            Rng ra, rb;
            a.start (0.0f, 0.0f, ra);
            b.start (0.25f / static_cast<float> (harmonic), 0.0f, rb);
            double prevEnv = -1.0;
            float prevW = -1.0f;
            // the held note sits where every level in reach holds the harmonic at full weight (ratio 85: level 6, weight 1), so its envelope steps are the ripple of the read
            for (int per = 0; per < hold + sweep; ++per)
            {
                const bool held = per < hold;
                const double x = held ? 0.0 : static_cast<double> (per - hold) / static_cast<double> (sweep - 1);
                const double ratio = held ? 85.0 : ratioFrom * std::pow (ratioTo / ratioFrom, x);
                if (per == hold)
                {
                    a.start (0.0f, 0.0f, ra); // the sweep is a new note: no ramp from the held pitch
                    b.start (0.25f / static_cast<float> (harmonic), 0.0f, rb);
                    prevEnv = -1.0;
                    prevW = -1.0f;
                }
                OscTick t = plainTick (wt.get(), semisOfRatio (ratio, rate), blend != 0);
                t.sub = true; // the levels by pitch alone (Wavetable::levelFor); a plain table picks them by its content, up to Nyquist
                a.update (t, rate, ra);
                b.update (t, rate, rb);
                float La[32], Ra[32], Lb[32], Rb[32];
                a.render (0, 32, La, Ra, nullptr, rate);
                b.render (0, 32, Lb, Rb, nullptr, rate);
                // what the oscillator computes for this period (the ratio of the larger of the two increments is the period's own; here the float of the tick's pitch)
                const float fr = static_cast<float> (0.5 * rate) / (440.0f * std::exp2 ((t.semis - 69.0f) / 12.0f));
                const int level = Wavetable::levelFor (fr);
                const float w = level <= 6 ? (level == 6 ? Wavetable::levelBlend (6, fr) : 1.0f) : 0.0f; // the share of the levels that hold harmonic 50
                if (!held && prevW >= 0.0f)
                    maxDw = std::max (maxDw, static_cast<double> (std::fabs (w - prevW)));
                prevW = w;
                for (int k = 0; k < 32; ++k)
                {
                    const double env = std::sqrt (static_cast<double> (La[k]) * La[k] + static_cast<double> (Lb[k]) * Lb[k]);
                    if (prevEnv >= 0.0)
                    {
                        const double step = std::fabs (env - prevEnv);
                        if (held)
                            ripple = std::max (ripple, step);
                        else
                            maxStep[blend] = std::max (maxStep[blend], step);
                    }
                    prevEnv = env;
                    if (held && per >= 2)
                    {
                        heldSum += env; // the level of the harmonic at the output (the table's amplitude times the oscillator's gain)
                        ++heldCount;
                    }
                    if (!held && blend != 0)
                    {
                        envLo = std::min (envLo, env);
                        envHi = std::max (envHi, env);
                        if (k == 31)
                            envErr = std::max (envErr, std::fabs (env - heldSum / heldCount * w));
                    }
                }
            }
        }
        const double A = heldSum / heldCount;
        const double bound = A * maxDw + 2.0 * ripple;
        std::printf ("LEVELBLEND-SWEEP dir=%s A=%.4f hard step=%.6f blend step=%.6f bound=%.6f (A*dW=%.6f, read ripple=%.6f) envelope %.4f .. %.4f, error against levelBlend %.5f\n",
                     dir == 0 ? "down-in-pitch" : "up-in-pitch", A, maxStep[0], maxStep[1], bound, A * maxDw, ripple, envLo, envHi, envErr);
        CHECK (A > 0.1);
        CHECK (maxStep[0] > 0.8 * A);       // the hard pick switches the harmonic on (or off) at once
        CHECK (maxStep[1] <= bound);
        CHECK (bound < 0.02 * A);           // the bound itself is small against the hard step
        CHECK (envLo < 0.01 * A && envHi > 0.98 * A); // the sweep goes from none to all of the harmonic
        CHECK (envErr < 0.02 * A);          // and the envelope is the weight of levelBlend ()
    }
}

// The blend aliases no more than the hard pick does: both of its levels keep every harmonic under the limit, and it is a mix of two signals the hard pick plays (this level here,
// the coarser one just above this pitch). A saw (all harmonics, 1 / h) held at pitches inside the blend zone of several levels, single voice: the power outside the harmonic bins
// with the blend is at most the larger of the hard pick's at this pitch and the hard pick's just past the boundary, where it reads the coarser level alone. (What is left there are
// the images of the table read; they are larger for the coarser level only where it is a smaller table, levels 3 -> 4, 2048 -> 1024 samples.)
TEST (wt_osc_level_blend_does_not_add_aliasing)
{
    std::vector<std::pair<int, float>> saw;
    for (int h = 1; h < Wavetable::kCycle / 2; ++h)
        saw.push_back ({ h, 0.5f / static_cast<float> (h) });
    const auto wt = harmonicTable (saw);
    const double rate = 44100.0;
    const size_t n = 32768;
    // ratio: a quarter of the zone above the boundary of the level with 181, 128, 64, 32, 16 and 8 harmonics
    const double ratios[] = { 181.0 + 0.125 * 75.0, 128.0 + 0.125 * 53.0, 64.0 + 0.125 * 27.0, 32.0 + 0.125 * 13.0, 16.0 + 0.125 * 7.0, 8.0 + 0.125 * 3.0 };
    for (double ratio : ratios)
    {
        double nonDb[3] = { 0.0, 0.0, 0.0 }, harmDb[3] = { 0.0, 0.0, 0.0 };
        float w = 0.0f;
        double f0 = 0.0;
        for (int blend = 2; blend >= 0; --blend) // 2: the hard pick 1 % past the boundary (the coarser level alone), 1: the blend, 0: the hard pick
        {
            WtOsc osc;
            osc.prepareMorph();
            Rng rng;
            osc.start (0.0f, 0.0f, rng);
            const double lo = static_cast<double> (Wavetable::maxHarmonics (Wavetable::levelFor (static_cast<float> (ratio))));
            const OscTick t = plainTick (wt.get(), semisOfRatio (blend == 2 ? 0.99 * lo : ratio, rate), blend == 1);
            std::vector<float> y (n + 64);
            for (size_t i = 0; i + 32 <= y.size(); i += 32)
            {
                float R[32];
                osc.update (t, rate, rng);
                osc.render (0, 32, y.data() + i, R, nullptr, rate);
            }
            f0 = 440.0 * std::exp2 ((static_cast<double> (t.semis) - 69.0) / 12.0);
            const float fr = static_cast<float> (0.5 * rate / f0);
            w = Wavetable::levelBlend (Wavetable::levelFor (fr), fr);
            const aliasm::Result res = aliasm::measure (y.data() + 64, n, f0, rate);
            harmDb[blend] = res.harmDb;
            nonDb[blend] = res.aliasDb + res.harmDb; // the non-harmonic power itself (re a unit sine), not its ratio to the harmonics
        }
        std::printf ("LEVELBLEND-AA ratio=%.2f f0=%.2f Hz weight=%.3f non-harmonic power hard=%.2f dB blend=%.2f dB (%+.2f), coarser level alone=%.2f dB, harmonics hard=%.3f dB blend=%.3f dB\n",
                     ratio, f0, static_cast<double> (w), nonDb[0], nonDb[1], nonDb[1] - nonDb[0], nonDb[2], harmDb[0], harmDb[1]);
        CHECK (w > 0.05f && w < 0.95f);
        CHECK (nonDb[1] <= std::max (nonDb[0], nonDb[2]) + 0.5);
    }
}

// ---- the noise colours at any sample rate (dsp/noise_coeff.h NoiseColour) -------------------------------------------------------------------------------------------------
namespace
{
/** In place radix 2 transform (n a power of two). */
void fftInPlace (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar (1.0, -6.283185307179586 / static_cast<double> (len));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

constexpr int kNoiseBands = 9; // octave bands centred on 62.5 Hz .. 16 kHz
double noiseBandHz (int b) { return 62.5 * std::pow (2.0, b); }

/** The power per Hz of x in the octave bands, in dB (Hann windowed segments of `seg` samples, averaged). */
void bandDensityDb (const std::vector<float>& x, double rate, size_t seg, double out[kNoiseBands])
{
    std::vector<double> acc (seg / 2, 0.0), win (seg);
    double sumW2 = 0.0;
    for (size_t i = 0; i < seg; ++i)
    {
        win[i] = 0.5 - 0.5 * std::cos (6.283185307179586 * static_cast<double> (i) / static_cast<double> (seg));
        sumW2 += win[i] * win[i];
    }
    size_t segments = 0;
    std::vector<std::complex<double>> a (seg);
    for (size_t off = 0; off + seg <= x.size(); off += seg)
    {
        for (size_t i = 0; i < seg; ++i)
            a[i] = win[i] * static_cast<double> (x[off + i]);
        fftInPlace (a);
        for (size_t k = 0; k < seg / 2; ++k)
            acc[k] += std::norm (a[k]);
        ++segments;
    }
    for (int b = 0; b < kNoiseBands; ++b)
    {
        const double lo = noiseBandHz (b) / std::sqrt (2.0), hi = noiseBandHz (b) * std::sqrt (2.0);
        double p = 0.0;
        int bins = 0;
        for (size_t k = 1; k < seg / 2; ++k)
        {
            const double f = static_cast<double> (k) * rate / static_cast<double> (seg);
            if (f >= lo && f < hi)
            {
                p += acc[k];
                ++bins;
            }
        }
        // one sided density: 2 |X|^2 / (rate * sum w^2) per Hz
        out[b] = bins > 0 ? 10.0 * std::log10 (std::max (1.0e-300, 2.0 * p / static_cast<double> (bins) / static_cast<double> (segments) / (rate * sumW2))) : -300.0;
    }
}

std::vector<float> noiseRun (int colour, double rate, size_t n, bool fast, uint32_t seed, float (*stateOut)[kNoiseStateSize] = nullptr)
{
    const NoiseColour c = makeNoiseColour (rate);
    float s[kNoiseStateSize] = {};
    Rng r;
    r.seed (seed);
    const GeigerClicks geiger = colour == 3 ? geigerClicks (c, 0.5f) : GeigerClicks(); // as the voice takes them with the noise filter in the middle
    std::vector<float> y (n);
    for (size_t i = 0; i < n; ++i)
        y[i] = noiseSample (colour, s, r, c, fast, geiger);
    if (stateOut != nullptr)
        std::memcpy (*stateOut, s, sizeof s);
    return y;
}

const double kNoiseRates[] = { 44100.0, 48000.0, 88200.0, 96000.0 };
} // namespace

// The spectra: the power per Hz in octave bands at 48, 88.2 and 96 kHz against the same colour at 44.1 kHz, and the slope of pink (-3 dB per octave) and brown (-6 dB per octave).
// Tolerances: the band averages of these run lengths scatter by up to 0.3 dB (the 44.1 kHz run against a second seed, checked below; the 62.5 Hz band has the fewest bins); a one pole filter moved to another rate
// by its pole (a^r) keeps its corner but not its shape near the old Nyquist, so the bands from 8 kHz up of the filtered colours are allowed more (stated per colour).
TEST (noise_colours_keep_their_spectrum_at_other_sample_rates)
{
    struct Spec { int colour; const char* name; int bandLo, bandHi; double tol, tolTop; };
    // bandLo .. bandHi: the bands compared (62.5 Hz * 2^b); tol: up to 4 kHz, tolTop: the 8 and 16 kHz bands
    const Spec specs[] = {
        { 0, "white", 0, 8, 0.3, 0.3 },
        { 1, "pink", 0, 8, 0.5, 2.0 },
        { 2, "brown", 0, 8, 0.5, 2.0 },
        { 4, "tape hiss", 0, 8, 0.5, 1.5 },
        { 6, "digital hash", 0, 6, 0.75, 0.75 },
        { 8, "atmosphere", 0, 6, 0.5, 0.5 },
        { 3, "Geiger", 0, 8, 1.5, 1.5 },     // 35 clicks per second: the density of a run scatters by its click count (about 4200 clicks: 0.07 dB) and by their random heights
        { 5, "vinyl", 0, 8, 1.5, 1.5 },
        { 7, "velvet", 0, 8, 0.3, 0.3 },
    };
    double worstSeed = 0.0;
    for (const Spec& sp : specs)
    {
        double ref[kNoiseBands], other[kNoiseBands];
        const size_t seconds = (sp.colour == 3 || sp.colour == 5) ? 120 : 40;
        bandDensityDb (noiseRun (sp.colour, 44100.0, static_cast<size_t> (44100) * seconds, false, 11u), 44100.0, 8192, ref);
        if (sp.colour != 3 && sp.colour != 5)
        {
            bandDensityDb (noiseRun (sp.colour, 44100.0, static_cast<size_t> (44100) * seconds, false, 12u), 44100.0, 8192, other);
            for (int b = sp.bandLo; b <= sp.bandHi; ++b)
                worstSeed = std::max (worstSeed, std::fabs (other[b] - ref[b]));
        }
        for (int ri = 1; ri < 4; ++ri)
        {
            const double rate = kNoiseRates[ri];
            double d[kNoiseBands];
            bandDensityDb (noiseRun (sp.colour, rate, static_cast<size_t> (rate) * seconds, ri % 2 == 1, 11u + static_cast<uint32_t> (ri)), rate, rate > 60000.0 ? 16384 : 8192, d);
            double worst = 0.0, worstTop = 0.0;
            std::printf ("NOISE-SPECTRUM %-12s %6.0f Hz, dB re 44.1 kHz per band:", sp.name, rate);
            for (int b = sp.bandLo; b <= sp.bandHi; ++b)
            {
                std::printf (" %+.2f", d[b] - ref[b]);
                (b >= 7 ? worstTop : worst) = std::max (b >= 7 ? worstTop : worst, std::fabs (d[b] - ref[b]));
            }
            std::printf ("\n");
            CHECK (worst <= sp.tol);
            CHECK (worstTop <= sp.tolTop);
        }
    }
    std::printf ("NOISE-SPECTRUM scatter of a band between two seeds at 44.1 kHz: at most %.3f dB\n", worstSeed);
    CHECK (worstSeed < 0.3);
    // the slopes, at every rate: a line through the bands 250 Hz .. 4 kHz (pink) and 500 Hz .. 4 kHz (brown: its corner is at 139 Hz)
    for (int ri = 0; ri < 4; ++ri)
        for (int colour = 1; colour <= 2; ++colour)
        {
            const double rate = kNoiseRates[ri];
            double d[kNoiseBands];
            bandDensityDb (noiseRun (colour, rate, static_cast<size_t> (rate) * 40, false, 21u), rate, rate > 60000.0 ? 16384 : 8192, d);
            const int b0 = colour == 1 ? 2 : 3, b1 = 6;
            double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
            for (int b = b0; b <= b1; ++b)
            {
                sx += b; sy += d[b]; sxx += static_cast<double> (b) * b; sxy += b * d[b];
            }
            const double m = static_cast<double> (b1 - b0 + 1), slope = (m * sxy - sx * sy) / (m * sxx - sx * sx);
            std::printf ("NOISE-SLOPE %s %6.0f Hz: %.2f dB per octave\n", colour == 1 ? "pink" : "brown", rate, slope);
            CHECK_NEAR (slope, colour == 1 ? -3.0 : -6.0, colour == 1 ? 0.35 : 0.35);
        }
}

// Event rates and times: Geiger clicks, velvet impulses, vinyl clicks and dust per second, the hold rate of the digital hash, the decay time of a vinyl click and the area of an
// impulse (height / rate). Counts of a Poisson process of N expected events scatter by sqrt (N): the limit is 4 sqrt (N) (plus, for the vinyl clicks, the 5 % of clicks that are
// smaller than what is left of the last one and are not seen by the count).
TEST (noise_colours_keep_their_event_rates_and_times)
{
    for (double rate : kNoiseRates)
    {
        const NoiseColour c = makeNoiseColour (rate);
        const double seconds = 60.0;
        const size_t n = static_cast<size_t> (rate * seconds);
        // Geiger and velvet: the non zero samples
        for (int colour : { 3, 7 })
        {
            const auto y = noiseRun (colour, rate, n, false, 5u);
            double count = 0.0, peak = 0.0;
            for (float v : y)
            {
                count += v != 0.0f ? 1.0 : 0.0;
                peak = std::max (peak, std::fabs (static_cast<double> (v)));
            }
            // Geiger at Color 0.5: 1.05 (1 + 10 c)^4 clicks per second (a chance q per sample gives q / (1 + 0.7 q) clicks), one height of 20.1 / (9.7 + c (12.7 + 3.5 c))
            const double q = 1.05 * std::pow (6.0, 4.0) / rate;
            const double expected = colour == 3 ? q / (1.0 + 0.7 * q) * rate * seconds : 0.015 * 44100.0 * seconds;
            const double area = peak / rate, areaRef = (colour == 3 ? 20.1 / (9.7 + 0.5 * (12.7 + 3.5 * 0.5)) : 1.76) / 44100.0;
            std::printf ("NOISE-EVENTS %s %6.0f Hz: %.1f per second (44.1 kHz constant: %.1f), impulse area %.4g (%.4g)\n", colour == 3 ? "Geiger" : "velvet", rate, count / seconds,
                         expected / seconds, area, areaRef);
            CHECK_NEAR (count, expected, 4.0 * std::sqrt (expected));
            CHECK_NEAR (area, areaRef, 0.002 * areaRef);
        }
        // vinyl: the state is the click (it only grows at a click), the rest of the output is dust
        {
            float s[kNoiseStateSize] = {};
            Rng r;
            r.seed (9u);
            double clicks = 0.0, dust = 0.0;
            float last = 0.0f;
            for (size_t i = 0; i < n; ++i)
            {
                const float y = noiseSample (5, s, r, c, false, GeigerClicks());
                clicks += std::fabs (s[0]) > std::fabs (last) ? 1.0 : 0.0;
                dust += y != s[0] * 1.93f ? 1.0 : 0.0;
                last = s[0];
            }
            const double expClicks = 0.0004 * 44100.0 * seconds, expDust = 0.02 * 44100.0 * seconds;
            std::printf ("NOISE-EVENTS vinyl %6.0f Hz: %.2f clicks and %.1f dust grains per second (44.1 kHz constants: %.2f, %.1f)\n", rate, clicks / seconds, dust / seconds,
                         expClicks / seconds, expDust / seconds);
            CHECK_NEAR (clicks, expClicks, 4.0 * std::sqrt (expClicks) + 0.05 * expClicks);
            CHECK_NEAR (dust, expDust, 4.0 * std::sqrt (expDust));
            // the decay: a click of 1 after 2 ms (88 samples at 44.1 kHz: 0.96^88.2), with the click and dust draws that would disturb it left out by the state alone
            float v = 1.0f;
            const int steps = static_cast<int> (std::lround (0.002 * rate));
            for (int i = 0; i < steps; ++i)
                v *= c.vinylDecay;
            const double expected = std::pow (0.96, static_cast<double> (steps) / rate * 44100.0);
            std::printf ("NOISE-DECAY vinyl %6.0f Hz: a click after %.4f ms is %.5f (0.96^(t * 44100): %.5f)\n", rate, 1000.0 * steps / rate, static_cast<double> (v), expected);
            CHECK_NEAR (v, expected, 1.0e-4);
        }
        // digital hash: the number of new values per second
        {
            const auto y = noiseRun (6, rate, n, false, 3u);
            double changes = 1.0;
            for (size_t i = 1; i < n; ++i)
                changes += y[i] != y[i - 1] ? 1.0 : 0.0;
            std::printf ("NOISE-EVENTS hash %6.0f Hz: %.2f holds per second (7350)\n", rate, changes / seconds);
            CHECK_NEAR (changes / seconds, 7350.0, 1.0);
        }
    }
}

TEST (pulse_warp_compresses_the_active_cycle)
{
    using namespace synthyboy::synth;
    float win = 1.0f;
    // the active cycle width is 1 - a, clamping above p = 0.5 at a = 0.5
    CHECK_NEAR (warpPhase (kWarpPulse, 0.55f, 0.5f, 0.0f, 0.0f, win), 1.0f, 1.0e-6);
}

// FM thru-zero (A and B) does not offset the phase: the modulator moves the oscillator frequency, which the scalar oscillator loop accumulates on the phase.
TEST (fm_thru_zero_leaves_the_phase_to_the_frequency_accumulator)
{
    using namespace synthyboy::synth;
    float win = 1.0f;
    for (int type : { static_cast<int> (kWarpFmTzA), static_cast<int> (kWarpFmTzB) })
        CHECK_NEAR (warpPhase (type, 0.3f, 0.5f, 0.0f, 0.8f, win), 0.3f, 1.0e-6);
}

TEST (pulse_warp_holds_the_first_sample_of_the_unfiltered_frame)
{
    // Pulse warp: after the step the reference holds the first sample of the table frame at full bandwidth, whatever the pitch (held / gain -0.28721, -0.00440, -0.02865
    // against the frame samples -0.28723, -0.00440, -0.02855 at warp 50 %; the engine held the band limited value of the level of the note, +0.0102 against +0.0190 at 95 %).
    // The cosine series 1 / h has the value of its harmonic sum at phase 0, which differs strongly between the levels.
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1));
    auto sine = cosine;
    for (int h = 1; h < 1024; ++h)
        cosine[0][static_cast<size_t> (h)] = 1.0f / static_cast<float> (h);
    Wavetable table;
    table.build (cosine, sine, true);
    auto held = [&] (float semis, float amount, int warp) -> float
    {
        OscTick t;
        t.wt = &table;
        t.active = true;
        t.level = 1.0f;
        t.semis = semis;
        t.warp[0] = warp;
        t.warpAmount[0] = amount;
        t.oversample = warp != 0;
        WtOsc osc;
        Rng rng;
        osc.prepareMorph();
        osc.start (0.0f, 0.0f, rng);
        osc.update (t, 48000.0, rng);
        float l[kControlPeriod], r[kControlPeriod], all[8 * kControlPeriod];
        for (int period = 0; period < 8; ++period)
        {
            osc.render (0, kControlPeriod, l, r, nullptr, 48000.0);
            std::copy (l, l + kControlPeriod, all + period * kControlPeriod);
        }
        if (warp == 0)
            return all[8 * kControlPeriod - kControlPeriod];
        std::sort (all, all + 8 * kControlPeriod);
        return all[4 * kControlPeriod]; // the median: the held part is most of the cycle
    };
    const float expected = held (-150.0f, 0.0f, 0); // an almost static phase 0 at level 0
    CHECK (std::fabs (expected) > 0.1f);
    for (const float semis : { 68.0f, 80.0f, 92.0f })
        for (const float amount : { 0.9f, 0.95f })
            CHECK_NEAR (held (semis, amount, kWarpPulse) / expected, 1.0f, 0.02f);
}

// docs/dsp-knowledge/noise.md: the colour constants were tuned at 44.1 kHz; at that rate makeNoiseColour returns the literals themselves, bit for bit,
// and at another rate it rescales them (the white gain by sqrt (rate / 44100), a pole a to a ^ (44100 / rate)).
TEST (noise_colour_at_44k1_is_the_literal_constants_and_another_rate_rescales_them)
{
    const synthyboy::synth::NoiseColour literal;
    const synthyboy::synth::NoiseColour at44 = synthyboy::synth::makeNoiseColour (44100.0);
    CHECK (std::memcmp (&at44, &literal, sizeof literal) == 0);
    CHECK_EQ (literal.white, 1.0f);
    CHECK_EQ (literal.pinkA[0], 0.99759f);
    CHECK_EQ (literal.geigerRate, 1.05f / 44100.0f);
    CHECK_EQ (literal.tapeDelay, 1);

    const synthyboy::synth::NoiseColour at88 = synthyboy::synth::makeNoiseColour (88200.0);
    CHECK_NEAR (at88.white, std::sqrt (2.0f), 1.0e-6f);
    CHECK_NEAR (at88.pinkA[0], std::sqrt (literal.pinkA[0]), 1.0e-6f);
    CHECK (std::memcmp (&at88, &literal, sizeof literal) != 0);
}

TEST (pulse_warp_with_pd_is_order_independent_and_matches_reference)
{
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1));
    auto sine = cosine;
    for (int h = 1; h < 1024; ++h)
        sine[0][static_cast<size_t> (h)] = 1.0f / static_cast<float> (h);
    Wavetable wt;
    wt.build (cosine, sine, true);
    float mod[2 * kControlPeriod + 1];
    for (int i = 0; i <= 2 * kControlPeriod; ++i)
        mod[i] = std::sin (0.15f * static_cast<float> (i));

    auto runPair = [&] (int w0, float a0, int w1, float a1, bool ref, std::vector<float>& out)
    {
        OscTick t;
        t.wt = &wt;
        t.active = true;
        t.level = 1.0f;
        t.semis = 84.0f;
        t.warp[0] = w0;
        t.warpAmount[0] = a0;
        t.warp[1] = w1;
        t.warpAmount[1] = a1;
        t.warpSrc[0] = w0 == kWarpPdA ? 0 : -1;
        t.warpSrc[1] = w1 == kWarpPdA ? 0 : -1;
        t.oversample = true;
        WtOsc osc;
        osc.setReference (ref);
        Rng rng;
        osc.prepareMorph();
        osc.start (0.0f, 0.0f, rng);
        osc.update (t, 48000.0, rng);
        const float* cross[4] = { mod, mod, nullptr, nullptr };
        out.resize (4 * kControlPeriod);
        float r[kControlPeriod];
        for (int p = 0; p < 4; ++p)
            osc.render (0, kControlPeriod, out.data() + p * kControlPeriod, r, cross, 48000.0);
    };

    std::vector<float> pdFirst, pwmFirst, pdFirstRef, pwmFirstRef;
    runPair (kWarpPdA, 0.29f, kWarpPulse, 0.3f, false, pdFirst);
    runPair (kWarpPulse, 0.3f, kWarpPdA, 0.29f, false, pwmFirst);
    runPair (kWarpPdA, 0.29f, kWarpPulse, 0.3f, true, pdFirstRef);
    runPair (kWarpPulse, 0.3f, kWarpPdA, 0.29f, true, pwmFirstRef);

    for (size_t i = 0; i < pdFirst.size(); ++i)
    {
        CHECK_EQ (pdFirst[i], pwmFirst[i]);
        CHECK_EQ (pdFirst[i], pdFirstRef[i]);
        CHECK_EQ (pwmFirst[i], pwmFirstRef[i]);
    }
}

// A unison stack reads one cycle per pitch: the voice an octave up does not take the upper harmonics away from the low one.
TEST (a_modulator_with_unison_is_heard_as_its_lowest_voice_without_the_unison_level)
{
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1));
    auto sine = cosine;
    for (int h = 1; h < 1024; ++h)
        sine[0][static_cast<size_t> (h)] = 1.0f / static_cast<float> (h);
    Wavetable wt;
    wt.build (cosine, sine, true);
    float mono[2][64 * 2 * kControlPeriod + 1] = {};
    for (int i = 0; i < 2; ++i)
    {
        OscTick t = plainTick (&wt, i == 0 ? 60.0f : 60.5f, true);
        t.exactBand = t.modulator = true;
        t.voices = i == 0 ? 1 : 5;
        t.detuneSemis = i == 0 ? 0.0f : 0.5f; // the lowest of the five plays the note of the single one
        WtOsc osc;
        Rng rng;
        osc.prepareMorph();
        osc.start (0.0f, 0.0f, rng);
        osc.update (t, 48000.0, rng);
        osc.updateMorph (48000.0, true);
        float L[kControlPeriod], R[kControlPeriod];
        for (int p = 0; p < 64; ++p)
            osc.render (0, kControlPeriod, L, R, nullptr, 48000.0, nullptr, nullptr, nullptr, kControlPeriod, nullptr, mono[i] + p * 2 * kControlPeriod);
    }
    float worst = 0.0f, peak = 0.0f;
    for (int k = 0; k < 64 * 2 * kControlPeriod; ++k)
    {
        worst = std::max (worst, std::fabs (mono[0][k] - mono[1][k]));
        peak = std::max (peak, std::fabs (mono[0][k]));
    }
    CHECK (peak > 0.1f);
    CHECK (worst < 0.01f * peak);
}

TEST (an_exact_band_stack_keeps_the_upper_harmonics_of_its_low_voice)
{
    std::vector<std::vector<float>> cosine (1, std::vector<float> (Wavetable::kCycle / 2 + 1));
    auto sine = cosine;
    for (int h = 1; h < 1024; ++h)
        sine[0][static_cast<size_t> (h)] = 1.0f / static_cast<float> (h);
    Wavetable wt;
    wt.build (cosine, sine, true);
    OscTick t = plainTick (&wt, 60.0f, true);
    t.voices = 3;
    t.stack = 3; // Octaves: the side voices an octave up
    t.exactBand = true;
    WtOsc osc;
    Rng rng;
    osc.prepareMorph();
    osc.start (0.0f, 0.0f, rng);
    osc.update (t, 48000.0, rng);
    osc.updateMorph (48000.0, true);
    constexpr int kChunks = 512;
    std::vector<float> L (kChunks * kControlPeriod), R (L.size());
    for (int p = 0; p < kChunks; ++p)
        osc.render (0, kControlPeriod, L.data() + p * kControlPeriod, R.data() + p * kControlPeriod, nullptr, 48000.0);
    const auto level = [&] (double hz)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < L.size(); ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (6.283185307179586 * static_cast<double> (i) / static_cast<double> (L.size())), x = 6.283185307179586 * hz * static_cast<double> (i) / 48000.0;
            re += w * L[i] * std::cos (x);
            im += w * L[i] * std::sin (x);
        }
        return std::sqrt (re * re + im * im);
    };
    const double f0 = classicwt::kReferenceA4 * std::pow (2.0, -9.0 / 12.0);
    CHECK (level (71.0 * f0) > 0.3 * level (f0) / 71.0); // an odd harmonic: only the low voice has it
}
