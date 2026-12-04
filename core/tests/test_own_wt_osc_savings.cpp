// SynthyBoy - own engine tests: the oscillator savings of CPU-REVIEW-OSC.md (deleted, git show 1f606ba0b^:docs/release/CPU-REVIEW-OSC.md) (the second round, 2026-11-26). Each bit identical saving is compared against the path it
// replaced, on random input, bit for bit: the steady plain table read (renderPlain against its general form and the reference code), the held morph (no rebuild, one cycle read)
// and the other items below. The one saving that is not bit identical (a single cycle read where the cross-fade weight is 1) is tested against a stated bound. Compiled with the NEON
// forms on (also on Apple's arm64) and without fused multiply-add, with the morph and wavetable sources (core/tests/CMakeLists.txt); it links nothing else of the engine.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "osc/wt_osc.h"
#include "ref/wt_decimator_before.h"
#include "test_runner.h"

namespace synthyboy
{
namespace own
{
struct WtOscSavingsTest
{
    static void plain (bool steadyAllowed, float* L, float* R, int t0, int n, uint32_t& ph, const float* cA, const float* cB, float wB0, float wB1, float fscale, int N, float pg, float cgl,
                       float pgr, float cgr, float pinc, float cinc, float invP, float invN)
    {
        WtOsc::renderPlain (L, R, t0, n, ph, cA, cB, wB0, wB1, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, invN, steadyAllowed);
    }
    static void dotRun (const float* x, int stride, int n, const float* taps, float* out) { WtOsc::dot32Run (x, stride, n, taps, out); }
    static float dot (const float* x, const float* taps) { return WtOsc::dot32 (x, taps); }
    static float dot4x (const float* x, const float* taps) { return WtOsc::dot128 (x, taps); }
    static const float* rev() { return WtOsc::kDecimator2Rev.c; }
    static bool held (const WtOsc& o, int g) { return o.morphHeld[g]; }
    /** sum over the voices of the larger gain of the period, and the largest sample of the cycle buffers (both of each group): the scale of the error bound of the single cycle read. */
    static void scale (WtOsc& o, float& gainSum, float& cyclePeak)
    {
        gainSum = 0.0f;
        for (int v = 0; v < std::max (o.curCount, o.prevCount); ++v)
            gainSum += std::max (std::max (std::fabs (o.curGainL[v]), std::fabs (o.prevGainL[v])), std::max (std::fabs (o.curGainR[v]), std::fabs (o.prevGainR[v])));
        cyclePeak = 0.0f;
        for (int g = 0; g < o.morphGroups; ++g)
            for (const float* c : { o.morphOld (g), o.morphNew (g) })
                for (int i = -1; i < WtOsc::kMorphStride - 1; ++i)
                    cyclePeak = std::max (cyclePeak, std::fabs (c[i]));
    }
    static int groups (const WtOsc& o) { return o.morphGroups; }
    static void plainReference (float* L, float* R, int t0, int n, uint32_t& ph, const float* cA, const float* cB, float wB0, float wB1, float fscale, int N, float pg, float cgl,
                                float pgr, float cgr, float pinc, float cinc, float invP)
    {
        WtOsc::renderPlainReference (L, R, t0, n, ph, cA, cB, wB0, wB1, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP);
    }
    static void setSimple (WtOsc& o, bool on) { o.setSimpleFast (on); }
    static uint64_t simpleCalls (const WtOsc& o) { return o.simpleRenderCalls(); }
    static uint64_t nonSimpleCalls (const WtOsc& o) { return o.nonSimpleRenderCalls(); }
    static void simple (float* L, float* R, int t0, int n, uint32_t& ph, const int16_t* cA, float fscale, int N, float pg, float cgl,
                        float pgr, float cgr, float pinc, float cinc, float invP, float scale)
    {
        WtOsc::renderSimple (L, R, t0, n, ph, cA, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, scale);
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
    int range (int lo, int hi) { return lo + static_cast<int> (next() % static_cast<uint32_t> (hi - lo + 1)); }
    bool chance (int percent) { return static_cast<int> (next() % 100) < percent; }
};

bool sameBits (float a, float b) { return std::memcmp (&a, &b, 4) == 0; }
bool sameBitsArr (const float* a, const float* b, int n) { return std::memcmp (a, b, static_cast<size_t> (n) * 4) == 0; }

std::vector<std::unique_ptr<Wavetable>> makeTables (TestRng& r)
{
    std::vector<std::unique_ptr<Wavetable>> v;
    for (int t = 0; t < 3; ++t)
    {
        const int frames = t == 0 ? 1 : r.range (2, 6);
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
} // namespace

TEST (the_steady_plain_table_read_equals_the_general_form_and_the_reference)
{
    TestRng r (11);
    long long calls = 0, steadyCalls = 0, bad = 0, badRef = 0, badPhase = 0;
    for (int round = 0; round < 40000; ++round)
    {
        const int N = r.chance (50) ? 2048 : (1 << r.range (3, 11));
        std::vector<float> a (static_cast<size_t> (N) + 8), b (static_cast<size_t> (N) + 8);
        for (auto& x : a) x = r.bi();
        for (auto& x : b) x = r.bi();
        const float* cA = a.data() + 1;
        const float* cB = r.chance (50) ? b.data() + 1 : nullptr;
        const int n = r.chance (50) ? 32 : r.range (1, 32);
        const int t0 = r.chance (50) ? 0 : r.range (0, 128);
        const float invP = 1.0f / 128.0f;
        const bool pow2 = (n & (n - 1)) == 0;
        const float invN = pow2 ? 1.0f / static_cast<float> (n) : 0.0f;
        // the value of the increment and the gains: equal (steady) in most rounds, with the special values, or different
        auto pick = [&] (float scale) -> float
        {
            switch (r.range (0, 9))
            {
                case 0: return 0.0f;
                case 1: return -0.0f;
                case 2: return std::numeric_limits<float>::denorm_min() * static_cast<float> (r.range (1, 1000));
                case 3: return -scale * r.uni();
                default: return scale * r.uni();
            }
        };
        const bool allEqual = r.chance (60);
        float pinc = pick (0.3f), cinc = allEqual || r.chance (70) ? pinc : pick (0.3f);
        float pg = pick (1.0f), cgl = allEqual || r.chance (70) ? pg : pick (1.0f), pgr = pick (1.0f), cgr = allEqual || r.chance (70) ? pgr : pick (1.0f);
        if (r.chance (2)) pinc = cinc = std::numeric_limits<float>::infinity();
        if (r.chance (2)) pg = cgl = std::numeric_limits<float>::quiet_NaN();
        if (r.chance (1)) pinc = std::numeric_limits<float>::quiet_NaN(), cinc = pinc;
        const float wB0 = r.uni(), wB1 = r.chance (30) ? wB0 : r.uni();
        const float fscale = static_cast<float> (N);
        const uint32_t ph0 = r.next() << 16 ^ r.next();
        float L1[40], R1[40], L2[40], R2[40], L3[40], R3[40];
        for (int i = 0; i < 40; ++i)
            L1[i] = L2[i] = L3[i] = r.bi(), R1[i] = R2[i] = R3[i] = r.bi();
        uint32_t ph1 = ph0, ph2 = ph0, ph3 = ph0;
        WtOscSavingsTest::plain (true, L1, R1, t0, n, ph1, cA, cB, wB0, wB1, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, invN);
        WtOscSavingsTest::plain (false, L2, R2, t0, n, ph2, cA, cB, wB0, wB1, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, invN);
        WtOscSavingsTest::plainReference (L3, R3, t0, n, ph3, cA, cB, wB0, wB1, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP);
        ++calls;
        steadyCalls += sameBits (pinc, cinc) && sameBits (pg, cgl) && sameBits (pgr, cgr) && std::isfinite (pinc) && std::isfinite (pg) && std::isfinite (pgr) ? 1 : 0;
        if (!sameBitsArr (L1, L2, 40) || !sameBitsArr (R1, R2, 40))
            ++bad;
        if (ph1 != ph2)
            ++badPhase;
        if (!sameBitsArr (L1, L3, 40) || !sameBitsArr (R1, R3, 40) || ph1 != ph3)
            ++badRef;
    }
    std::printf ("    %lld random chunks (%lld take the steady form): output differs from the general form in %lld, phase in %lld, from the reference in %lld\n", calls, steadyCalls, bad, badPhase,
                 badRef);
    CHECK (steadyCalls > 20000);
    CHECK_EQ (bad, 0);
    CHECK_EQ (badPhase, 0);
    CHECK_EQ (badRef, 0);
}

TEST (simple_path_matches_reference)
{
    TestRng r (29);
    // 1. Direct kernel check: renderSimple vs renderPlainReference (cB == nullptr) across steady/ramping, mono/panned, n=32 and n=19, zero/denormal
    long long kernelBad = 0, kernelBitBad = 0;
    for (int round = 0; round < 10000; ++round)
    {
        const int N = r.chance (50) ? 2048 : (1 << r.range (3, 11));
        std::vector<int16_t> a (static_cast<size_t> (N) + 8);
        for (auto& x : a) x = static_cast<int16_t> (r.range (-32767, 32767));
        const int16_t* cA = a.data() + 1;
        const float wtScale = 1.0f / 32767.0f;
        const int n = r.chance (50) ? 32 : 19;
        const int t0 = r.chance (50) ? 0 : r.range (0, 128);
        const float invP = 1.0f / 128.0f;
        auto pickGain = [&] () -> float
        {
            switch (r.range (0, 6))
            {
                case 0: return 0.0f;
                case 1: return std::numeric_limits<float>::denorm_min() * static_cast<float> (r.range (1, 500));
                default: return r.uni();
            }
        };
        const bool steady = r.chance (50);
        const bool mono = r.chance (50);
        const float pinc = 0.001f + r.uni() * 0.2f;
        const float cinc = steady ? pinc : (0.001f + r.uni() * 0.2f);
        const float pg = pickGain();
        const float cgl = steady ? pg : pickGain();
        const float pgr = mono ? pg : pickGain();
        const float cgr = mono ? cgl : (steady ? pgr : pickGain());
        const uint32_t ph0 = (r.next() << 16) ^ r.next();
        uint32_t ph1 = ph0, ph2 = ph0;
        float L1[40], R1[40], L2[40], R2[40];
        for (int i = 0; i < 40; ++i)
            L1[i] = R1[i] = L2[i] = R2[i] = 0.0f;
        WtOscSavingsTest::simple (L1, R1, t0, n, ph1, cA, static_cast<float> (N), N, pg, cgl, pgr, cgr, pinc, cinc, invP, wtScale);
        WtOsc::renderPlainReference (L2, R2, t0, n, ph2, cA, static_cast<const int16_t*> (nullptr), 0.0f, 0.0f, static_cast<float> (N), N, pg, cgl, pgr, cgr, pinc, cinc, invP, wtScale);
        if (ph1 != ph2)
            ++kernelBad;
        for (int k = 0; k < n; ++k)
        {
            if (!sameBits (L1[k], L2[k]))
            {
                if (L1[k] == 0.0f && L2[k] == 0.0f)
                    ++kernelBitBad;
                else
                    ++kernelBad;
            }
            if (!sameBits (R1[k], R2[k]))
            {
                if (R1[k] == 0.0f && R2[k] == 0.0f)
                    ++kernelBitBad;
                else
                    ++kernelBad;
            }
        }
    }
    std::printf ("    10000 random renderSimple chunks: value/nonzero mismatch=%lld, signed-zero only=%lld\n", kernelBad, kernelBitBad);
    CHECK_EQ (kernelBad, 0);

    // 2. Full WtOsc equivalence: built-in Sub table (all 6 frames) + multi-frame table vs reference, plus disengagement checks.
    ensureAllBuiltinWavetables();
    const Wavetable* subWt = builtinWavetable (synthyboy::kWavetableSub);
    CHECK (subWt != nullptr);
    const auto tables = makeTables (r);

    auto compareOsc = [&] (const OscTick& baseTick, int chunks, bool expectSimple, bool allowNonZeroSimple)
    {
        WtOsc fast, ref;
        fast.prepareMorph();
        ref.prepareMorph();
        ref.setReference (true);
        WtOscSavingsTest::setSimple (fast, true);
        Rng r1, r2;
        fast.start (0.125f, 0.0f, r1);
        ref.start (0.125f, 0.0f, r2);
        OscTick t = baseTick;
        float lf[32], rf[32], lref[32], rref[32];
        for (int c = 0; c < chunks; ++c)
        {
            fast.update (t, 48000.0, r1);
            ref.update (t, 48000.0, r2);
            if (t.morphType != kMorphNone || fast.isMorphActive())
                fast.updateMorph (48000.0, c == 0, nullptr);
            ref.updateMorph (48000.0, c == 0, nullptr);
            const int n = (c == chunks - 1) ? 19 : 32;
            const int t0 = (c * 32) % 32;
            fast.render (t0, n, lf, rf, nullptr, 48000.0);
            ref.render (t0, n, lref, rref, nullptr, 48000.0);
            for (int i = 0; i < n; ++i)
                CHECK (sameBits (lf[i], lref[i]) && sameBits (rf[i], rref[i]));
            t.level = std::clamp (t.level + (c == 1 ? 0.1f : 0.0f), 0.0f, 1.0f);
            t.semis += (c == 2 ? 0.25f : 0.0f);
        }
        if (expectSimple)
        {
            CHECK (WtOscSavingsTest::simpleCalls (fast) == static_cast<uint64_t> (chunks));
            CHECK_EQ (WtOscSavingsTest::nonSimpleCalls (fast), 0u);
        }
        else if (! allowNonZeroSimple)
        {
            CHECK_EQ (WtOscSavingsTest::simpleCalls (fast), 0u);
            CHECK (WtOscSavingsTest::nonSimpleCalls (fast) > 0u);
        }
    };

    // Every frame of built-in Sub table must take renderSimple and match reference bit-for-bit
    for (int wf = 0; wf < 6; ++wf)
    {
        OscTick subT;
        subT.active = true;
        subT.wt = subWt;
        subT.level = 0.6f;
        subT.pan = (wf % 2 == 0) ? 0.0f : -0.4f;
        subT.panRight = subT.pan;
        subT.semis = 48.0f;
        subT.voices = 1;
        subT.spread = 0.0f;
        subT.blend = 1.0f;
        subT.smooth = false;
        subT.frame = static_cast<float> (wf) * 0.2f;
        compareOsc (subT, 6, true, false);
    }

    // Disengagement checks:
    {
        OscTick multiVoice;
        multiVoice.active = true; multiVoice.wt = subWt; multiVoice.level = 0.6f; multiVoice.voices = 3; multiVoice.detuneSemis = 0.2f;
        compareOsc (multiVoice, 4, false, false);
    }
    {
        OscTick warped;
        warped.active = true; warped.wt = subWt; warped.level = 0.6f; warped.voices = 1; warped.warp[0] = kWarpSync; warped.warpAmount[0] = 0.5f;
        compareOsc (warped, 4, false, false);
    }
    {
        OscTick morphed;
        morphed.active = true; morphed.wt = tables[1].get(); morphed.level = 0.6f; morphed.voices = 1; morphed.morphType = 1; morphed.morphAmount = 0.5f;
        compareOsc (morphed, 4, false, false);
    }
    // Smooth interpolation between keyframes (cB != nullptr): disengages simple path cleanly
    {
        OscTick smoothMid;
        smoothMid.active = true; smoothMid.wt = tables[2].get(); smoothMid.level = 0.6f; smoothMid.voices = 1; smoothMid.smooth = true; smoothMid.frame = 0.37f;
        compareOsc (smoothMid, 4, false, false);
    }
}

TEST (the_cross_fade_of_two_equal_values_is_that_value_for_the_formula_of_the_engine)
{
    // lerp (a, b, t) = a + (b - a) * t: for a == b the difference is +0 and a + 0 * t = a, so the cross-fade of two equal cycles is that cycle (only the sign of a zero can change: -0 + 0 = +0).
    // The other form, (1 - w) * a + w * a, is not used by WtOsc and rounds: counted below to document why the formula matters.
    TestRng r (5);
    long long lerpBad = 0, lerpSignOnly = 0, otherBad = 0;
    const long long total = 20000000;
    for (long long i = 0; i < total; ++i)
    {
        volatile float a = r.chance (5) ? 0.0f : (r.chance (5) ? -0.0f : r.bi() * (r.chance (10) ? 1.0e-30f : 8.0f));
        volatile float w = r.chance (10) ? 1.0f : (r.chance (10) ? 0.0f : r.uni());
        const float av = a, wv = w;
        const float y = lerp (av, av, wv);
        if (!sameBits (y, av))
        {
            if (y == av)
                ++lerpSignOnly;
            else
                ++lerpBad;
        }
        volatile float o = (1.0f - wv) * av + wv * av;
        if (static_cast<float> (o) != av)
            ++otherBad;
    }
    std::printf ("    %lld values: lerp (a, a, w) != a in %lld (sign of a zero only: %lld); the form (1 - w) a + w a differs from a in %lld\n", total, lerpBad, lerpSignOnly, otherBad);
    CHECK_EQ (lerpBad, 0);
    CHECK (otherBad > 0); // the form that is not used: it would not be exact (a -0 input giving +0 is the only difference of the form that is used, counted above and output neutral: see the held morph test)
}

namespace
{
struct HeldRun
{
    long long chunks = 0, mismatches = 0, heldPeriods = 0, loud = 0;
};

/** One oscillator pair (reference, optimised) on a mostly static patch: `holdPeriods` periods of the same tick, then a change of the morph amount, a held stretch again, a pitch change and a new note. */
HeldRun runHeld (const std::vector<std::unique_ptr<Wavetable>>& tables, int morphType, bool low, int voices, bool share, float spread, int warp, int tableIdx, double rate, int seed)
{
    HeldRun out;
    TestRng r (static_cast<uint64_t> (seed));
    WtOsc ref, opt;
    ref.setReference (true);
    opt.setLowMorphSingleCycle (false); // the bit identical savings only (the single cycle read of tier low has its own bound test)
    ref.prepareMorph();
    opt.prepareMorph();
    MorphCache cacheRef, cacheOpt;
    cacheRef.prepare();
    cacheOpt.prepare();
    Rng rngRef, rngOpt;
    OscTick t;
    t.active = true;
    t.wt = tables[static_cast<size_t> (tableIdx)].get();
    t.semis = 52.0f + static_cast<float> (seed % 24);
    t.frame = 0.4f;
    t.level = 0.7f;
    t.voices = voices;
    t.detuneSemis = 0.3f;
    t.spread = 0.6f;
    t.morphType = morphType;
    t.morphAmount = 0.35f;
    t.morphSpread = spread;
    t.lowMorph = low;
    t.shareMorph = share;
    t.lowWarp = low;
    t.fastMath = low;
    t.warp[0] = warp;
    t.warpAmount[0] = 0.4f;
    ref.start (0.0f, 0.5f, rngRef);
    opt.start (0.0f, 0.5f, rngOpt);
    bool first = true;
    for (int per = 0; per < 400; ++per)
    {
        if (per == 140)
            t.morphAmount = 0.6f;     // the morph moves: a real build, then held again
        if (per == 260)
            t.semis += 7.0f;           // the band limit (and Vocode's increment) changes
        if (per == 330)
        {
            ref.start (0.0f, 0.5f, rngRef); // a new note on the same oscillator
            opt.start (0.0f, 0.5f, rngOpt);
            first = true;
        }
        ref.update (t, rate, rngRef);
        ref.updateMorph (rate, first, &cacheRef);
        opt.update (t, rate, rngOpt);
        opt.updateMorph (rate, first, &cacheOpt);
        first = false;
        for (int g = 0; g < WtOscSavingsTest::groups (opt); ++g)
            out.heldPeriods += WtOscSavingsTest::held (opt, g) ? 1 : 0;
        float cross[6][kControlPeriod];
        for (auto& c : cross)
            for (float& x : c)
                x = r.bi();
        const float* cr[6] = { cross[0], cross[1], cross[2], cross[3], cross[4], cross[5] };
        float Lr[kControlPeriod], Rr[kControlPeriod], Lo[kControlPeriod], Ro[kControlPeriod];
        ref.render (0, kControlPeriod, Lr, Rr, cr, rate);
        opt.render (0, kControlPeriod, Lo, Ro, cr, rate);
        ++out.chunks;
        if (!sameBitsArr (Lr, Lo, kControlPeriod) || !sameBitsArr (Rr, Ro, kControlPeriod))
            ++out.mismatches;
        for (int i = 0; i < kControlPeriod; ++i)
            if (Lr[i] != 0.0f)
            {
                ++out.loud;
                break;
            }
    }
    return out;
}
} // namespace

TEST (a_held_morph_is_not_rebuilt_and_gives_the_bits_of_the_rebuilding_reference)
{
    TestRng r (21);
    const auto tables = makeTables (r);
    long long chunks = 0, bad = 0, held = 0, loud = 0;
    int configs = 0;
    const int warps[] = { 0, kWarpSync, kWarpFmA, kWarpDistTube, kWarpQuantize };
    for (int type = 1; type <= 11; ++type)
        for (int low = 0; low < 2; ++low)
            for (int vc = 0; vc < 3; ++vc)
            {
                const int voices = vc == 0 ? 1 : (vc == 1 ? 5 : 16);
                const float spread = vc == 2 ? 0.5f : 0.0f;
                const int warp = warps[(type + low + vc) % 5];
                const HeldRun h = runHeld (tables, type, low != 0, voices, low != 0 && vc == 1, spread, warp, type % 3, low != 0 ? 44100.0 : 48000.0, type * 7 + vc + low * 3);
                chunks += h.chunks;
                bad += h.mismatches;
                held += h.heldPeriods;
                loud += h.loud;
                ++configs;
            }
    std::printf ("    %d configurations, %lld periods (%lld loud), %lld held group periods (no rebuild), %lld periods with output bits that differ from the rebuilding reference\n", configs, chunks, loud, held, bad);
    CHECK (held > 5000);
    CHECK (loud > chunks / 2);
    CHECK_EQ (bad, 0);
}

TEST (the_morph_cache_key_carries_the_phase_increment_only_for_vocode)
{
    // buildMorphCycle () reads phaseInc only in Vocode (morph.cpp), so the other types store their cycle with phaseInc 0 and a note of another pitch with the same band limit hits it.
    TestRng r (31);
    const auto tables = makeTables (r);
    int hitsOther = 0, hitsVocode = 0, builtOther = 0;
    for (int type = 1; type <= 11; ++type)
    {
        WtOsc osc;
        osc.prepareMorph();
        MorphCache cache;
        cache.prepare();
        Rng rng;
        OscTick t;
        t.active = true;
        t.wt = tables[1].get();
        t.semis = 60.0f;
        t.frame = 0.3f;
        t.level = 0.7f;
        t.morphType = type;
        t.morphAmount = 0.45f;
        osc.start (0.0f, 0.0f, rng);
        osc.update (t, 44100.0, rng);
        osc.updateMorph (44100.0, true, &cache);
        std::vector<float> buf (MorphCache::kStride);
        int hits = 0;
        for (int K = 1; K < Wavetable::kHarmonics; ++K)
        {
            MorphCache::Key key;
            key.wt = t.wt;
            key.framePos = t.frame * static_cast<float> (t.wt->numFrames() - 1);
            key.m = t.morphAmount;
            key.phaseInc = 0.0f;
            key.type = type;
            key.maxHarmonic = K;
            key.hostRate = 44100.0;
            key.fast = false;
            hits += cache.fetch (key, buf.data()) ? 1 : 0;
        }
        if (type == kMorphVocode)
            hitsVocode += hits;
        else
        {
            hitsOther += hits;
            builtOther += hits == 1 ? 1 : 0;
        }
    }
    std::printf ("    phaseInc 0 finds the stored cycle for %d of 10 non Vocode types (%d hits), for Vocode %d hits\n", builtOther, hitsOther, hitsVocode);
    CHECK_EQ (builtOther, 10);
    CHECK_EQ (hitsVocode, 0);
}

TEST (tier_low_reads_one_morph_cycle_where_the_weight_is_one_within_3_ulp_of_the_samples)
{
    // Not bit identical: yA + (yB - yA) * 1 = yB up to the rounding of the difference and of the sum, |error| <= 2^-24 (|yB - yA| + |yB|) <= 3 * 2^-24 max (|yA|, |yB|) per voice sample. The
    // Hermite read of a cycle can overshoot its largest sample, so the bound is taken with a factor 1.5 on the largest cycle sample, and summed over the voices at their gains.
    TestRng r (41);
    const auto tables = makeTables (r);
    const float unit = 1.0f / 16777216.0f; // 2^-24
    double worst = 0.0;
    long long chunks = 0, differing = 0, over = 0;
    for (int cfg = 0; cfg < 48; ++cfg)
    {
        WtOsc on, off;
        on.prepareMorph();
        off.prepareMorph();
        off.setLowMorphSingleCycle (false);
        MorphCache cOn, cOff;
        cOn.prepare();
        cOff.prepare();
        Rng rOn, rOff;
        OscTick t;
        t.active = true;
        t.wt = tables[static_cast<size_t> (1 + cfg % 2)].get();
        t.semis = 40.0f + static_cast<float> ((cfg * 7) % 50);
        t.frame = 0.2f + 0.01f * static_cast<float> (cfg % 10);
        t.level = 0.8f;
        t.voices = cfg % 3 == 0 ? 1 : (cfg % 3 == 1 ? 4 : 8);
        t.detuneSemis = 0.2f;
        t.spread = 0.5f;
        t.morphType = 1 + cfg % 11;
        t.lowMorph = true;
        t.lowWarp = true;
        t.fastMath = true;
        t.shareMorph = cfg % 4 < 2;
        t.morphSpread = cfg % 4 == 3 ? 0.4f : 0.0f;
        if (cfg % 6 == 5)
        {
            t.warp[0] = kWarpFmA; // a warped path (cB == nullptr then also reaches the oversampled readers)
            t.warpAmount[0] = 0.3f;
        }
        else if (cfg % 6 == 4)
        {
            t.warp[0] = kWarpSync;
            t.warpAmount[0] = 0.3f;
        }
        on.start (0.0f, 0.5f, rOn);
        off.start (0.0f, 0.5f, rOff);
        bool first = true;
        float prevPeak = 0.0f;
        const bool isWarped = t.warp[0] != 0;
        for (int per = 0; per < 200; ++per)
        {
            t.morphAmount = 0.1f + 0.004f * static_cast<float> (per % 200); // moves every period: a real build every 16 periods, no held stretch
            on.update (t, 44100.0, rOn);
            on.updateMorph (44100.0, first, &cOn);
            off.update (t, 44100.0, rOff);
            off.updateMorph (44100.0, first, &cOff);
            first = false;
            float cross[6][kControlPeriod];
            for (auto& c : cross)
                for (float& x : c)
                    x = r.bi();
            const float* cr[6] = { cross[0], cross[1], cross[2], cross[3], cross[4], cross[5] };
            float gainSum, peak;
            WtOscSavingsTest::scale (on, gainSum, peak);
            // Warped path holds 31 samples of the previous period in its 32-tap FIR history across a rebuild boundary.
            const float effPeak = isWarped ? std::max (peak, prevPeak) : peak;
            prevPeak = peak;
            const double bound = 3.0 * unit * 1.5 * effPeak * gainSum;
            for (int t0 = 0; t0 < kControlPeriod; t0 += 8)
            {
                float Lo[8], Ro[8], Lf[8], Rf[8];
                on.render (t0, 8, Lo, Ro, cr, 44100.0);
                off.render (t0, 8, Lf, Rf, cr, 44100.0);
                ++chunks;
                bool diff = false;
                for (int i = 0; i < 8; ++i)
                {
                    const double dl = std::fabs (static_cast<double> (Lo[i]) - Lf[i]), dr = std::fabs (static_cast<double> (Ro[i]) - Rf[i]);
                    diff = diff || dl > 0.0 || dr > 0.0;
                    if (bound > 0.0)
                        worst = std::max (worst, std::max (dl, dr) / bound);
                    if (std::max (dl, dr) > bound)
                        ++over;
                }
                differing += diff ? 1 : 0;
            }
        }
    }
    std::printf ("    %lld chunks of 8 samples, %lld differ from the two cycle read; the largest error is %.3f of the bound 3 * 2^-24 * 1.5 * (cycle peak) * (sum of the voice gains); %lld samples over it\n", chunks, differing, worst,
                 over);
    CHECK (differing > chunks / 10); // the single cycle read does happen
    CHECK_EQ (over, 0);
}

namespace
{
/** Two non reference oscillators on the same patch and cross signals: one with the lane forms of the oversampled samples (the default), one with tick.scalarWarp set (the sample by sample code
    of sampleAt () and fmSample ()); the output of every chunk is compared bit for bit. Chunks of every length 1 .. 32 (the groups of four and the tails), tier low (2x, fast math) and not (4x). */
struct LaneRun
{
    long long chunks = 0, mismatches = 0, loud = 0;
};

LaneRun runLanes (const std::vector<std::unique_ptr<Wavetable>>& tables, int w0, int w1, bool low, int voices, int seed, bool aaOff)
{
    LaneRun out;
    TestRng r (static_cast<uint64_t> (seed) * 31u + 7u);
    WtOsc lane, scalar;
    lane.prepareMorph();
    scalar.prepareMorph();
    Rng rl, rs;
    OscTick t;
    t.active = true;
    t.wt = tables[1].get();
    t.semis = 36.0f + static_cast<float> ((seed * 5) % 40);
    t.level = 0.7f;
    t.voices = voices;
    t.detuneSemis = 0.25f;
    t.spread = 0.5f;
    t.warp[0] = w0;
    t.warp[1] = w1;
    t.warpSrc[0] = warpCrossSource (w0);
    t.warpSrc[1] = warpCrossSource (w1);
    t.warpAmount[0] = 0.2f + 0.6f * r.uni();
    t.warpAmount[1] = 0.2f + 0.6f * r.uni();
    t.warpPhase[0] = r.bi() * 0.5f;
    t.warpPhase[1] = r.bi() * 0.5f;
    t.lowWarp = low;
    t.fastMath = low;
    OscTick ts = t;
    ts.scalarWarp = true;
    const uint32_t savedOff = synthyboy::aa::off();
    if (aaOff)
        synthyboy::aa::setOff (savedOff | synthyboy::aa::kWarpAdaa);
    lane.start (0.0f, 0.5f, rl);
    scalar.start (0.0f, 0.5f, rs);
    for (int per = 0; per < 48; ++per)
    {
        t.frame = 0.05f + 0.017f * static_cast<float> (per % 50); // the frame steps: second cycles with weights
        ts.frame = t.frame;
        lane.update (t, 44100.0, rl);
        scalar.update (ts, 44100.0, rs);
        lane.updateMorph (44100.0, per == 0);
        scalar.updateMorph (44100.0, per == 0);
        float cross[6][kControlPeriod];
        for (auto& c : cross)
            for (float& x : c)
                x = r.bi();
        const float* cr[6] = { cross[0], cross[1], cross[2], cross[3], cross[4], cross[5] };
        int t0 = 0;
        while (t0 < kControlPeriod)
        {
            const int n = std::min (kControlPeriod - t0, r.range (1, 32));
            float Ll[32], Rl[32], Ls[32], Rs[32];
            lane.render (t0, n, Ll, Rl, cr, 44100.0);
            scalar.render (t0, n, Ls, Rs, cr, 44100.0);
            ++out.chunks;
            if (!sameBitsArr (Ll, Ls, n) || !sameBitsArr (Rl, Rs, n))
                ++out.mismatches;
            for (int i = 0; i < n; ++i)
                if (Ll[i] != 0.0f)
                {
                    ++out.loud;
                    break;
                }
            t0 += n;
        }
    }
    synthyboy::aa::setOff (savedOff);
    return out;
}
} // namespace

TEST (the_lane_forms_of_fm_quantize_and_the_dist_family_equal_the_sample_by_sample_code)
{
    // Quantize (3) and the Dist family (27 .. 40) are sample domain warps (phase map = identity, ADAA state in order), FM A / B, Thru-Zero and Linear (7, 8, 41, 42, 45, 46) are the FM only form;
    // pairs with the phase warps Sync / Formant / Bend (the lane form that existed) and with a second sample domain slot are covered as well.
    TestRng r (51);
    const auto tables = makeTables (r);
    std::vector<std::pair<int, int>> pairs;
    for (int fm : { kWarpFmA, kWarpFmB, kWarpFmTzA, kWarpFmTzB, kWarpFmLinA, kWarpFmLinB })
        pairs.push_back ({ fm, 0 });
    std::vector<int> sd = { kWarpQuantize };
    for (int d = kWarpDistTube; d <= kWarpDistSoftSat; ++d)
        sd.push_back (d);
    const int others[] = { 0, kWarpSync, kWarpFormant, kWarpBend, kWarpQuantize, kWarpDistTube, kWarpDistLinearFold };
    int pick = 0;
    for (int w : sd)
        for (int o : others)
        {
            pairs.push_back ({ w, o });
            pairs.push_back ({ o, w });
            ++pick;
        }
    long long chunks = 0, bad = 0, loud = 0;
    int configs = 0;
    for (size_t i = 0; i < pairs.size(); ++i)
        for (int low = 0; low < 2; ++low)
        {
            const int voices = 1 + static_cast<int> ((i + static_cast<size_t> (low)) % 3);
            const LaneRun h = runLanes (tables, pairs[i].first, pairs[i].second, low != 0, voices, static_cast<int> (i) + 1, (i % 5) == 4);
            chunks += h.chunks;
            bad += h.mismatches;
            loud += h.loud;
            ++configs;
        }
    std::printf ("    %d warp pairs x tier low / not = %d configurations, %lld chunks (%lld loud): %lld chunks whose bits differ from the sample by sample code\n", static_cast<int> (pairs.size()), configs, chunks, loud, bad);
    CHECK (loud > chunks / 2);
    CHECK_EQ (bad, 0);
}

TEST (the_four_output_decimator_run_equals_one_dot_product_per_output)
{
    // dot32Run (the 2x low cost decimator, four outputs at a time with a transposed vpadd reduction) against dot32 per output, on random data, special values included.
    TestRng r (61);
    long long values = 0, bad = 0;
    for (int round = 0; round < 60000; ++round)
    {
        float x[192], taps[32], a[40], b[40];
        for (float& v : x)
            v = r.chance (3) ? 0.0f : (r.chance (3) ? r.bi() * 1.0e-30f : r.bi() * (r.chance (5) ? 1.0e6f : 1.0f));
        for (float& v : taps)
            v = r.bi() * 0.2f;
        const float* t = r.chance (50) ? taps : WtOscSavingsTest::rev();
        const int stride = r.chance (60) ? 2 : r.range (1, 4);
        const int n = r.chance (50) ? 32 : r.range (1, 32);
        const int off = r.range (0, 3);
        WtOscSavingsTest::dotRun (x + off, stride, n, t, a);
        for (int k = 0; k < n; ++k)
            b[k] = WtOscSavingsTest::dot (x + off + k * stride, t);
        values += n;
        bad += sameBitsArr (a, b, n) ? 0 : 1;
    }
    std::printf ("    %lld outputs: %lld runs differ from dot32 one by one\n", values, bad);
    CHECK_EQ (bad, 0);
}

/** The two stages of the exact 4x decimator of the tiers medium / high in runs (pre19Run: the half band from 4x to 2x; post64Run: the 64 taps from 2x to the output rate; on
    AArch64 transposed: a lane is an output, a step is a tap, four groups of four outputs side by side) against the sequential sums written out here and against the runs
    without the lane form: every run length (the groups of sixteen, of four and the tail), every alignment, zeros of both signs, subnormals, large values, infinities and NaNs
    (a NaN compared as a NaN). On the other processors the runs are the sums per output and the test pins those to the same loops. */
TEST (the_transposed_4x_decimator_runs_equal_the_sequential_sums_per_output)
{
    const auto pre = [] (const float* x)
    {
        float acc = 0.0f;
        for (int e = 0; e < WtOsc::kPreNonZero; ++e)
            acc += WtOsc::kPre.c[e] * x[WtOsc::kPreOffset[e]];
        return acc;
    };
    const auto post = [] (const float* w)
    {
        float acc = 0.0f;
        for (int i = 0; i < WtOsc::kPostTaps; ++i)
            acc += WtOsc::kPost.c[i] * w[WtOsc::kPostTaps - 1 - i];
        return acc;
    };
    // the half band: the taps left out are zero (but for the rounding of the design), the eleven kept ones are the design's, symmetric
    {
        const DecimatorTaps<WtOsc::kPreTaps> raw { 0.25, 7.5 };
        int kept = 0;
        for (int i = 0; i < WtOsc::kPreTaps; ++i)
        {
            bool isKept = false;
            for (int e = 0; e < WtOsc::kPreNonZero; ++e)
                if (WtOsc::kPreOffset[e] == i)
                {
                    isKept = true;
                    CHECK (sameBits (WtOsc::kPre.c[e], raw.c[i]));
                }
            kept += isKept ? 1 : 0;
            if (!isKept)
                CHECK (std::fabs (raw.c[i]) < 1.0e-9f); // sin (pi k / 2) of an even k in double: 1e-17 measured, 0 in exact arithmetic
        }
        CHECK_EQ (kept, WtOsc::kPreNonZero);
        for (int e = 1; e < WtOsc::kPreNonZero; ++e)
            CHECK (WtOsc::kPreOffset[e] < WtOsc::kPreOffset[e - 1]); // newest sample first
        for (int e = 0; e < WtOsc::kPreNonZero / 2; ++e)
            CHECK (std::fabs (WtOsc::kPre.c[e] - WtOsc::kPre.c[WtOsc::kPreNonZero - 1 - e]) <= 1.0e-9f); // linear phase (the design is symmetric in double)
        std::printf ("    half band: centre tap %.9g (a half over the sum of the windowed taps, which the design normalises to 1)\n", static_cast<double> (WtOsc::kPre.c[5]));
    }
    const auto same = [] (float a, float b) { return (a != a && b != b) || std::memcmp (&a, &b, 4) == 0; };
    TestRng r (79);
    const float inf = std::numeric_limits<float>::infinity();
    long long outputs = 0, bad = 0, badScalar = 0;
    for (int round = 0; round < 12000; ++round)
    {
        float x[4 + 18 + 4 * 32 + 64];
        const int kind = round % 4; // 0, 1: audio like values; 2: with subnormals and signed zeros; 3: with infinities and NaNs
        for (float& v : x)
        {
            v = r.bi() * (r.chance (5) ? 1.0e6f : 1.0f);
            if (kind == 2 && r.chance (30))
                v = r.chance (50) ? (r.chance (50) ? 0.0f : -0.0f) : r.bi() * 1.0e-38f;
            if (kind == 3 && r.chance (1))
                v = r.chance (50) ? (r.chance (50) ? inf : -inf) : std::numeric_limits<float>::quiet_NaN();
        }
        const int off = r.range (0, 3);
        float a[64], b[64];
        // first stage: n2 outputs read x[off .. off + 2 n2 + 16]
        const int n2 = r.chance (40) ? 64 : r.range (1, 64);
        WtOsc::pre19Run (x + off, n2, a, true);
        WtOsc::pre19Run (x + off, n2, b, false);
        for (int j = 0; j < n2; ++j)
        {
            const float want = pre (x + off + 2 * j);
            bad += same (a[j], want) ? 0 : 1;
            badScalar += same (b[j], want) && same (WtOsc::pre19 (x + off + 2 * j), want) ? 0 : 1;
        }
        // second stage: n outputs read x[off .. off + 2 n + 61]
        const int n = r.chance (40) ? 32 : r.range (1, 32);
        WtOsc::post64Run (x + off, n, a, true);
        WtOsc::post64Run (x + off, n, b, false);
        for (int k = 0; k < n; ++k)
        {
            const float want = post (x + off + 2 * k);
            bad += same (a[k], want) ? 0 : 1;
            badScalar += same (b[k], want) && same (WtOsc::post64 (x + off + 2 * k), want) ? 0 : 1;
        }
        outputs += n2 + n;
    }
    std::printf ("    %lld outputs of the two stages (lane form %s): %lld of the runs differ from the sequential sums, %lld of the per output forms\n", outputs, WtOsc::kDecimatorLanes ? "on" : "not in this build",
                 bad, badScalar);
    CHECK_EQ (bad, 0);
    CHECK_EQ (badScalar, 0);
}

/** The decimations of the shared sums and of the voices that keep their own decimator: the oscillator with the decimator runs (the transposed pre19Run and post64Run of the 4x
    exact form on AArch64, dot32Run at 2x) against the oscillator with the sum per output (WtOsc::setDecimatorRuns (false)), on held notes, notes whose gains ramp in every period and a mix
    (the three plans of the shared decimation), 1 .. 16 voices, chunks of every length. The same plan of sharing in both, so every sample must be the same bits. */
TEST (the_decimator_runs_give_the_bits_of_the_decimator_per_output_in_the_oscillator)
{
    TestRng r (11);
    const auto tables = makeTables (r);
    const int warps[][2] = { { kWarpSync, 0 }, { kWarpQuantize, 0 }, { kWarpFormant, kWarpBend }, { kWarpDistTube, kWarpSync }, { kWarpFmA, 0 } };
    long long samples = 0, differing = 0, loud = 0;
    int cfg = 0;
    for (const auto& w : warps)
        for (const int voices : { 1, 2, 3, 5, 6, 8, 16 })
            for (int motion = 0; motion < 3; ++motion) // held, mixed, every gain ramping
                for (int variant = 0; variant < 3; ++variant) // 4x exact, 4x Math economy, 2x
                {
                    const bool low = variant == 2, fast = variant != 0;
                    TestRng rr (static_cast<uint64_t> (++cfg) + 5000);
                    WtOsc a, b;
                    a.prepareMorph();
                    b.prepareMorph();
                    b.setDecimatorRuns (false);
                    Rng ra, rb;
                    OscTick t;
                    t.wt = tables[1].get();
                    t.semis = 48.0f + 24.0f * rr.uni();
                    t.voices = voices;
                    t.detuneSemis = 0.4f;
                    t.curve = 1.0f;
                    t.mode = 1;
                    t.spread = 0.8f;
                    t.blend = 0.7f;
                    t.level = 0.6f;
                    t.frame = 0.4f;
                    t.warp[0] = w[0];
                    t.warp[1] = w[1];
                    t.warpSrc[0] = warpCrossSource (w[0]);
                    t.warpSrc[1] = warpCrossSource (w[1]);
                    t.warpAmount[0] = 0.3f + 0.4f * rr.uni();
                    t.warpAmount[1] = 0.3f + 0.4f * rr.uni();
                    t.lowWarp = low;
                    t.fastMath = fast;
                    t.active = true;
                    a.start (0.0f, 0.5f, ra);
                    b.start (0.0f, 0.5f, rb);
                    for (int per = 0; per < 40; ++per)
                    {
                        if (motion == 2 || (motion == 1 && per % 7 == 3))
                        {
                            t.level = 0.2f + 0.7f * rr.uni();
                            t.pan = rr.bi();
                            t.panRight = rr.bi();
                        }
                        a.update (t, 44100.0, ra);
                        b.update (t, 44100.0, rb);
                        float cross[6][kControlPeriod];
                        for (auto& c : cross)
                            for (float& x : c)
                                x = rr.bi();
                        const float* cr[6] = { cross[0], cross[1], cross[2], cross[3], cross[4], cross[5] };
                        int t0 = 0;
                        while (t0 < kControlPeriod)
                        {
                            const int n = std::min (kControlPeriod - t0, per % 3 == 0 ? 32 : 1 + (per * 7 + t0) % 19);
                            float La[32], Ra[32], Lb[32], Rb[32];
                            a.render (t0, n, La, Ra, cr, 44100.0);
                            b.render (t0, n, Lb, Rb, cr, 44100.0);
                            differing += !sameBitsArr (La, Lb, n) || !sameBitsArr (Ra, Rb, n) ? 1 : 0;
                            for (int i = 0; i < n; ++i)
                                loud += La[i] != 0.0f ? 1 : 0;
                            samples += n;
                            t0 += n;
                        }
                    }
                }
    std::printf ("    %d configurations, %lld samples (%lld not zero): %lld chunks whose bits differ from the decimator per output\n", cfg, samples, loud, differing);
    CHECK (loud > samples / 2);
    CHECK_EQ (differing, 0);
}

/** The time of the exact 4x decimator: the kernel alone for a window of 32 outputs (the one stage filter of 128 taps of before T-019's redesign, core/tests/ref/wt_decimator_before.h,
    and the two stages, each as the sum per output and as the transposed run), and WtOsc::render of a held Sync note at 4x with a decimator per voice (1 and 2 voices: below
    the shared decimation) and with the shared sums (16 voices), the runs off and on. The forms alternate inside one process; printed, not checked (times on a shared machine).
    This binary is built with the NEON forms on (SB_TEST_NEON), which the product has on the MPC XL and not on the Mac. */
TEST (the_4x_decimator_timing_report)
{
    TestRng r (83);
    const auto tables = makeTables (r);
    float x[4 + 127 + 4 * 32];
    for (float& v : x)
        v = r.bi();
    const auto now = [] { return std::chrono::steady_clock::now(); };
    double kernel[4] = { 1.0e30, 1.0e30, 1.0e30, 1.0e30 }; // one stage: per output, run; two stages: per output, run
    volatile float sink = 0.0f;
    for (int rep = 0; rep < 28; ++rep)
    {
        const int form = rep & 3;
        float out[32], half[63 + 64] = {};
        const auto t0 = now();
        for (int it = 0; it < 20000; ++it)
        {
            x[it & 127] += 1.0e-6f;
            if (form < 2)
                synthyboy::own::decref::dec128Run (x + 1, 32, out, form == 1);
            else
            {
                // the first stage makes the 64 samples of the 2x signal of the window (the 63 before them are the history a voice keeps), the second one the 32 outputs
                WtOsc::pre19Run (x + 1, 64, half + 63, form == 3);
                WtOsc::post64Run (half + 1, 32, out, form == 3);
            }
            sink = sink + out[it & 31];
        }
        kernel[form] = std::min (kernel[form], std::chrono::duration<double, std::nano> (now() - t0).count() / (20000.0 * 32.0));
    }
    std::printf ("DEC4X-TIMING kernel (lane form %s): ns per output: one stage of 128 taps, sum per output %.2f, transposed run %.2f; two stages (19 + 64 taps), sums per output %.2f (%+.1f %%), "
                 "transposed runs %.2f (%+.1f %%)\n", WtOsc::kDecimatorLanes ? "on" : "not in this build", kernel[0], kernel[1], kernel[2], 100.0 * (kernel[2] / kernel[0] - 1.0), kernel[3],
                 100.0 * (kernel[3] / kernel[1] - 1.0));
    for (const int voices : { 1, 2, 16 })
    {
        double best[2] = { 1.0e30, 1.0e30 };
        for (int rep = 0; rep < 14; ++rep)
        {
            const bool runs = (rep & 1) != 0;
            WtOsc o;
            o.prepareMorph();
            o.setDecimatorRuns (runs);
            Rng rng;
            OscTick t;
            t.active = true;
            t.wt = tables[1].get();
            t.semis = 55.0f;
            t.level = 0.6f;
            t.voices = voices;
            t.detuneSemis = 0.4f;
            t.spread = 0.8f;
            t.warp[0] = kWarpSync;
            t.warpAmount[0] = 0.5f;
            o.start (0.0f, 0.5f, rng);
            double total = 0.0;
            for (int per = 0; per < 408; ++per)
            {
                o.update (t, 44100.0, rng);
                float L[32], R[32];
                const auto t0 = now();
                o.render (0, 32, L, R, nullptr, 44100.0);
                if (per >= 8)
                    total += std::chrono::duration<double, std::micro> (now() - t0).count();
                sink = sink + L[5] + R[9];
            }
            best[runs ? 1 : 0] = std::min (best[runs ? 1 : 0], total / 400.0);
        }
        std::printf ("DEC4X-TIMING render, Sync 50 %%, 4x exact, held, %2d voice(s)%s: us per 32 samples: sums per output %.2f, transposed runs %.2f (%+.1f %%)\n", voices,
                     voices >= WtOsc::kSharedDecimatorMin ? " (shared sums)" : "", best[0], best[1], 100.0 * (best[1] / best[0] - 1.0));
    }
}

/** WtOsc::voiceInc (T-019): the increment of a voice from the pitch of the oscillator times the kept ratio of the voice, with the rounding test that sends the doubtful
    cases to the exp2 of the voice, against that exp2 for every voice (setPitchRatios (false): the code as it was). First the function alone: one pitch that needs the rounding test and 24 million pitches (notes and
    offsets of the playable range, tiny and large offsets, sums that round, the four rates, and values far outside: huge and tiny pitches, offsets that cancel the pitch,
    infinities and NaNs), the kept ratio and base hit and missed in every order. Then the oscillator: update () and render () of 1 .. 16 voices with every unison mode, a
    pitch that moves every period (vibrato, glide, jumps), a changing detune and a changing rate: the same samples and the same phases. Prints the largest relative difference
    of the two frequencies (the number the margin of the rounding test stands on). */
TEST (the_pitch_ratio_increments_are_the_bits_of_the_exp2_per_voice)
{
    TestRng r (89);
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0 };
    const float inf = std::numeric_limits<float>::infinity();
    {
        WtOsc a, b;
        b.setPitchRatios (false);
        long long bad = 0, total = 0;
        double maxRel = 0.0;
        float ts = 60.0f, off = 0.1f;
        for (long long it = 0; it < 24000000; ++it)
        {
            const int kind = static_cast<int> (it % 16);
            // the pitch and the offset each stay for a while (the kept base and ratio are hit) or change (missed)
            if (r.chance (60))
                ts = kind < 12 ? 127.0f * r.uni() : (kind < 14 ? 400.0f * r.bi() : (kind == 14 ? 1.0e6f * r.bi() : (r.chance (50) ? 1.0e30f * r.bi() : (r.chance (50) ? inf : -12800.0f * r.uni()))));
            if (r.chance (60))
                off = kind < 4 ? 48.0f * r.bi() : (kind < 8 ? r.bi() : (kind < 10 ? 1.0e-3f * r.bi() : (kind < 12 ? 1.0e-20f * r.bi() : (kind < 14 ? 300.0f * r.bi() : (kind == 14 ? 60.0f - ts : (r.chance (30) ? std::numeric_limits<float>::quiet_NaN() : 12900.0f * r.uni()))))));
            if (r.chance (2))
                off = 0.0f;
            const double rate = rates[r.range (0, 3)], nyq = 0.5 * rate;
            const int n = r.range (0, WtOsc::kMaxVoices - 1);
            const float semis = ts + off;
            const float got = a.voiceInc (n, ts, off, semis, nyq, rate), want = b.voiceInc (n, ts, off, semis, nyq, rate);
            bad += (got != got && want != want) || sameBits (got, want) ? 0 : 1;
            ++total;
            if (std::fabs (ts) <= 127.0f && std::fabs (off) <= 48.0f) // the playable range (outside it the function checks its ranges or the frequency is beyond the Nyquist)
            {
                // the two frequencies as voiceInc () forms them
                const double e = static_cast<double> (semis) - (static_cast<double> (ts) + static_cast<double> (off)), x = e * (0.6931471805599453 / 12.0);
                const double f = 440.0 * std::exp2 ((static_cast<double> (ts) - 69.0) / 12.0) * std::exp2 (static_cast<double> (off) / 12.0) * (1.0 + x + 0.5 * x * x);
                const double fr = 440.0 * std::exp2 ((static_cast<double> (semis) - 69.0) / 12.0);
                maxRel = std::max (maxRel, std::fabs (f - fr) / fr);
            }
        }
        // a pitch at which the product form without the rounding test gives the neighbouring float (found by a search over 3e9 random pitches with Apple's libm, 2026-12-04: one
        // in 3e9; with the test's threshold at -1 this case fails here). Another libm may round it the same way without the test: the check holds either way.
        {
            const uint32_t tsBits = 0x417c6eb9u, offBits = 0xc1fa0656u; // 15.7770319 + -31.2530937 at 88.2 kHz
            float cts, coff;
            std::memcpy (&cts, &tsBits, 4);
            std::memcpy (&coff, &offBits, 4);
            WtOsc c, d;
            d.setPitchRatios (false);
            const float got = c.voiceInc (3, cts, coff, cts + coff, 44100.0, 88200.0), want = d.voiceInc (3, cts, coff, cts + coff, 44100.0, 88200.0);
            bad += sameBits (got, want) ? 0 : 1;
            ++total;
        }
        std::printf ("    %lld pitches: %lld increments differ from the exp2 per voice; the two frequencies differ by at most %.3g of the frequency (the rounding test allows 1.8e-12)\n", total, bad, maxRel);
        CHECK_EQ (bad, 0);
        CHECK (maxRel < 1.8e-12 / 64.0); // the margin of the rounding test (2^-39) is at least 64 times the difference (measured: 1.98e-15, 900 times)
    }
    const auto tables = makeTables (r);
    long long chunks = 0, differ = 0;
    for (int cfg = 0; cfg < 400; ++cfg)
    {
        WtOsc a, b;
        a.prepareMorph();
        b.prepareMorph();
        b.setPitchRatios (false);
        Rng ra, rb;
        OscTick t;
        t.active = true;
        t.wt = tables[static_cast<size_t> (cfg) % tables.size()].get();
        t.level = 0.7f;
        t.voices = 1 + cfg % WtOsc::kMaxVoices;
        t.mode = cfg % 5;
        t.curve = r.bi();
        t.detuneSemis = r.chance (20) ? 0.0f : r.uni();
        t.spread = r.uni();
        t.stack = cfg % 7;
        t.stackRepeat = 1 + cfg % 3;
        t.lowWarp = (cfg & 1) != 0;
        const float base = 24.0f + 80.0f * r.uni();
        double rate = rates[cfg % 4];
        a.start (0.0f, 0.5f, ra);
        b.start (0.0f, 0.5f, rb);
        const int motion = cfg % 4; // 0 vibrato, 1 glide, 2 jumps, 3 held with a moving detune
        for (int per = 0; per < 48; ++per)
        {
            t.semis = base + (motion == 0 ? 0.3f * std::sin (0.4f * static_cast<float> (per)) : (motion == 1 ? 0.11f * static_cast<float> (per) : (motion == 2 ? 12.0f * r.bi() : 0.0f)));
            if (motion == 3 && per % 5 == 0)
                t.detuneSemis = r.uni();
            if (per == 30 && (cfg & 8) != 0)
                rate = rates[(cfg + 1) % 4];
            a.update (t, rate, ra);
            b.update (t, rate, rb);
            float la[kControlPeriod], rA[kControlPeriod], lb[kControlPeriod], rB[kControlPeriod];
            a.render (0, kControlPeriod, la, rA, nullptr, rate);
            b.render (0, kControlPeriod, lb, rB, nullptr, rate);
            uint32_t pa[WtOsc::kMaxVoices], pb[WtOsc::kMaxVoices];
            a.getPhases (pa);
            b.getPhases (pb);
            ++chunks;
            differ += std::memcmp (la, lb, sizeof (la)) == 0 && std::memcmp (rA, rB, sizeof (rA)) == 0 && std::memcmp (pa, pb, sizeof (pa)) == 0 ? 0 : 1;
        }
    }
    std::printf ("    %lld control periods of 400 oscillators (1 .. 16 voices, moving pitch): %lld differ\n", chunks, differ);
    CHECK_EQ (differ, 0);
}

/** The time of WtOsc::update () while the pitch moves every control period (a vibrato), the exp2 per voice against the pitch ratios, alternating in one process. Printed,
    not checked (times on a shared machine). */
TEST (the_pitch_ratio_timing_report)
{
    TestRng r (97);
    const auto tables = makeTables (r);
    volatile float sink = 0.0f;
    for (const int voices : { 1, 2, 7, 16 })
    {
        double best[2] = { 1.0e30, 1.0e30 };
        for (int rep = 0; rep < 14; ++rep)
        {
            const bool ratios = (rep & 1) != 0;
            WtOsc o;
            o.prepareMorph();
            o.setPitchRatios (ratios);
            Rng rng;
            OscTick t;
            t.active = true;
            t.wt = tables[1].get();
            t.level = 0.6f;
            t.voices = voices;
            t.detuneSemis = 0.4f;
            t.spread = 0.8f;
            o.start (0.0f, 0.5f, rng);
            t.semis = 55.0f;
            for (int per = 0; per < 8; ++per)
                o.update (t, 44100.0, rng);
            const auto t0 = std::chrono::steady_clock::now();
            for (int per = 0; per < 20000; ++per)
            {
                t.semis = 55.0f + 0.3f * static_cast<float> (per & 255) * (1.0f / 256.0f);
                o.update (t, 44100.0, rng);
            }
            best[ratios ? 1 : 0] = std::min (best[ratios ? 1 : 0], std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - t0).count() / 20000.0);
            uint32_t ph[WtOsc::kMaxVoices];
            o.getPhases (ph);
            sink = sink + static_cast<float> (ph[0] & 255u);
        }
        std::printf ("PITCH-RATIO-TIMING update () with a moving pitch, %2d voice(s): ns per update: exp2 per voice %.1f, pitch ratios %.1f (%+.1f %%)\n", voices, best[0], best[1],
                     100.0 * (best[1] / best[0] - 1.0));
    }
}

/** dot32 () and dot128 () (the decimators of the oversampled path: four interleaved partial sums, lane j takes the taps 4 k + j, added as (s0 + s1) + (s2 + s3)) against those sums written out
    as scalar code: the NEON form is the vector accumulate and the horizontal add, the other builds (x86, SB_NO_NEON) the scalar form, so this test pins both to the same bits. NaN and infinity
    in the data are compared as a value (a NaN as a NaN: NEON on 32 bit ARM makes the default NaN). */
TEST (the_decimator_dot_products_equal_the_scalar_partial_sums)
{
    const auto scalarDot = [] (const float* x, const float* taps, int n)
    {
        float s0 = taps[0] * x[0], s1 = taps[1] * x[1], s2 = taps[2] * x[2], s3 = taps[3] * x[3];
        for (int k = 4; k < n; k += 4)
        {
            s0 += taps[k] * x[k];
            s1 += taps[k + 1] * x[k + 1];
            s2 += taps[k + 2] * x[k + 2];
            s3 += taps[k + 3] * x[k + 3];
        }
        return (s0 + s1) + (s2 + s3);
    };
    const auto same = [] (float a, float b) { return (a != a && b != b) || std::memcmp (&a, &b, 4) == 0; };
    TestRng r (73);
    long long compared = 0, bad = 0;
    const float inf = std::numeric_limits<float>::infinity();
    for (int round = 0; round < 40000; ++round)
    {
        float x[160], taps[128];
        for (float& v : x)
            v = r.chance (4) ? 0.0f : (r.chance (30) ? (r.chance (2) ? inf : -inf) : (r.chance (40) ? std::numeric_limits<float>::quiet_NaN() : r.bi() * (r.chance (5) ? 1.0e6f : 1.0f)));
        for (float& v : taps)
            v = r.chance (6) ? -0.0f : r.bi() * 0.2f;
        const int off = r.range (0, 3);
        compared += 2;
        bad += same (WtOscSavingsTest::dot (x + off, taps), scalarDot (x + off, taps, 32)) ? 0 : 1;
        bad += same (WtOscSavingsTest::dot4x (x + off, taps), scalarDot (x + off, taps, 128)) ? 0 : 1;
    }
    std::printf ("    %lld dot products: %lld differ from the scalar partial sums\n", compared, bad);
    CHECK_EQ (bad, 0);
}

namespace
{
Wavetable randomTable (TestRng& r, int frames)
{
    constexpr int kCyc = Wavetable::kCycle;
    std::vector<std::vector<float>> cc (static_cast<size_t> (frames), std::vector<float> (kCyc / 2 + 1, 0.0f)), ss = cc;
    for (int f = 0; f < frames; ++f)
    {
        const int top = r.range (1, 1023);
        for (int h = 1; h <= top; ++h)
        {
            const float a = (r.chance (33) ? 0.0f : 1.0f) / static_cast<float> (h);
            cc[static_cast<size_t> (f)][static_cast<size_t> (h)] = a * r.bi();
            ss[static_cast<size_t> (f)][static_cast<size_t> (h)] = a * r.bi();
        }
        cc[static_cast<size_t> (f)][0] = r.uni() * 0.2f - 0.1f;
    }
    Wavetable wt;
    wt.build (cc, ss, false);
    wt.buildSpectrum();
    return wt;
}

void poison (MorphScratch& sc, TestRng& r)
{
    for (float& x : sc.re) x = r.chance (14) ? std::numeric_limits<float>::quiet_NaN() : r.bi() * 5.0e5f;
    for (float& x : sc.im) x = r.chance (14) ? std::numeric_limits<float>::quiet_NaN() : r.bi() * 5.0e5f;
    for (float& x : sc.c) x = r.chance (14) ? std::numeric_limits<float>::quiet_NaN() : r.bi() * 5.0e5f;
    for (float& x : sc.s) x = r.chance (14) ? std::numeric_limits<float>::quiet_NaN() : r.bi() * 5.0e5f;
}
} // namespace

TEST (the_morph_build_with_the_known_reads_only_equals_the_reference_build_on_a_poisoned_scratch)
{
    // buildMorphCycle: the source frame interpolated only up to the harmonics the type reads (or read in place), the log2 table, the NEON pre-twiddle and interleaved store, against the
    // reference build; the scratch (all four arrays) holds random numbers and NaNs, so a read of a harmonic that was not interpolated shows.
    constexpr int kCyc = Wavetable::kCycle;
    static MorphScratch fresh, ref;
    TestRng r (71);
    std::vector<float> a (static_cast<size_t> (kCyc) + 4), b (static_cast<size_t> (kCyc) + 4);
    const int kSpecial[10] = { 0, 1, 2, 20, 337, 511, 512, 513, 1022, 1023 };
    long long builds = 0, differ = 0;
    int perType[12] = {};
    for (int tbl = 0; tbl < 8; ++tbl)
    {
        const Wavetable wt = randomTable (r, tbl % 4 == 0 ? 1 : r.range (2, 6));
        for (int i = 0; i < 700; ++i)
        {
            const int type = r.range (0, 11);
            const int K = r.chance (20) ? kSpecial[r.next() % 10] : r.range (0, 1023);
            const float m = r.chance (16) ? (r.chance (50) ? 0.0f : 1.0f) : r.uni();
            const float framePos = r.chance (20) ? std::floor (r.uni() * static_cast<float> (std::max (wt.numFrames() - 1, 0))) : r.uni() * static_cast<float> (std::max (wt.numFrames() - 1, 0));
            const float inc = r.chance (10) ? 0.4f : 0.0005f + r.uni() * 0.4f;
            const double rate = r.chance (60) ? 44100.0 : (r.chance (50) ? 48000.0 : 96000.0);
            const bool fast = r.chance (50), scalar = r.chance (50), interp = r.chance (70);
            poison (fresh, r);
            poison (ref, r);
            for (auto& x : a) x = 1.0f;
            for (auto& x : b) x = 2.0f;
            buildMorphCycle (wt, framePos, interp, type, m, K, inc, rate, a.data() + 1, fresh, fast, scalar, false);
            buildMorphCycle (wt, framePos, interp, type, m, K, inc, rate, b.data() + 1, ref, fast, scalar, true);
            ++builds;
            ++perType[type];
            differ += std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) != 0 ? 1 : 0;
        }
    }
    int minPerType = 1 << 30;
    for (int t = 1; t < 12; ++t)
        minPerType = std::min (minPerType, perType[t]);
    std::printf ("    %lld random builds (every type at least %d times, poisoned scratch): %lld differ from the reference build\n", builds, minPerType, differ);
    CHECK (minPerType > 200);
    CHECK_EQ (differ, 0);
}

TEST (the_log2_table_of_the_morph_is_the_std_log2_of_every_harmonic)
{
    // Time Skew and Inharmonic Stretch read log2 (i) from a table; the build of Time Skew at a frame position with a large skew must equal the reference build for every K (see the poisoned build test);
    // here the library function itself is called the way the table is made, on every harmonic, and compared with a build that depends on it through the amounts of the skew.
    constexpr int kCyc = Wavetable::kCycle;
    static MorphScratch fresh, ref;
    TestRng r (81);
    const Wavetable wt = randomTable (r, 5);
    std::vector<float> a (static_cast<size_t> (kCyc) + 4), b (static_cast<size_t> (kCyc) + 4);
    long long differ = 0, builds = 0;
    for (int type : { static_cast<int> (kMorphTimeSkew), static_cast<int> (kMorphInharmonicStretch) })
        for (int mi = 0; mi <= 40; ++mi)
            for (int K : { 1023, 700, 255, 64 })
            {
                const float m = static_cast<float> (mi) / 40.0f;
                buildMorphCycle (wt, 1.7f, true, type, m, K, 0.01f, 44100.0, a.data() + 1, fresh, mi % 2 == 0, false, false);
                buildMorphCycle (wt, 1.7f, true, type, m, K, 0.01f, 44100.0, b.data() + 1, ref, mi % 2 == 0, false, true);
                ++builds;
                differ += std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) != 0 ? 1 : 0;
            }
    std::printf ("    %lld Time Skew / Inharmonic Stretch builds: %lld differ from the build that calls std::log2 per harmonic\n", builds, differ);
    CHECK_EQ (differ, 0);
}
