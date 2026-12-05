// SynthyBoy - engine tests: the shared and vector paths of the voice filters give the samples of their plain per channel paths (docs/dsp-knowledge/filters.md, "Savings"),
// bit for bit (the floats' bit patterns, not ==) or within a stated bound; the integer compares equal their float definitions; CLEAN and MIX of the filter unit.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <thread>
#include <vector>

#include "dsp/fastmath.h"
#include "synthyboy/filters/filter.h"
#include "synthyboy/filters/filter_types.h"
#include "voice/classic_filters.h"
#include "voice/filter_unit.h"
#include "test_runner.h"
#include "fp_flush_mode.h"
#include "test_util.h"

using namespace synthyboy::synth;

namespace
{
uint32_t bitsOf (float x)
{
    uint32_t u;
    std::memcpy (&u, &x, sizeof u);
    return u;
}

bool sameBits (const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && (a.empty() || std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0);
}

/** Noise in -amp .. amp; with `special` a few values of every kind a recursion can meet (denormals, tiny, huge, signed zeros). */
void fillInput (sbtest::Rng& rng, std::vector<float>& v, float amp, bool special)
{
    static const float kSpecial[] = { 0.0f, -0.0f, 1.0e-30f, -1.0e-30f, 1.0e-39f, -1.0e-39f, 1.0e-18f, 1.0f, -1.0f, 8.0f, -8.0f, 1000.0f };
    for (auto& x : v)
    {
        x = static_cast<float> (rng.uniform() * 2.0 - 1.0) * amp;
        if (special && rng.u32() % 16u == 0u)
            x = kSpecial[rng.u32() % (sizeof kSpecial / sizeof kSpecial[0])];
    }
}

ClassicParams makeParams (int model, int style, bool fast, float cutoff, float res, float driveDb, float blendRaw)
{
    ClassicParams p;
    p.model = model;
    p.style = style;
    p.cutoffHz = cutoff;
    p.res = res;
    p.driveDb = driveDb;
    p.blendRaw = blendRaw;
    p.fast = fast;
    p.combOffset = 30.0f;
    return p;
}

int styleCount (int model)
{
    switch (model)
    {
        case 0: case 1: case 3: return 5;
        case 2: return 5;
        case 4: return 2;
        case 5: return 3;
        case 6: return 6;
        default: return 3;
    }
}
} // namespace

/** Item 1: the two channels of a filter with equal parameters share the setup of every piece. Against the separate passes (the left channel, adoptRamp,
    the right channel), every model and style, tier low and exact, parameters still / only the cutoff moving / everything moving, a block grid cut at odd places. */
TEST (filter_savings_twin_channels_are_bit_identical_to_separate_passes)
{
    long compared = 0;
    for (int model = 0; model <= 7; ++model)
        for (int style = 0; style < styleCount (model); ++style)
            for (int fastI = 0; fastI < 2; ++fastI)
                for (int motion = 0; motion < 3; ++motion)
                {
                    ClassicFilter ra, rb, ta, tb;
                    for (ClassicFilter* f : { &ra, &rb, &ta, &tb })
                        f->prepare (44100.0);
                    sbtest::Rng rng (0x7714ull + static_cast<uint64_t> (model * 1000 + style * 100 + fastI * 10 + motion));
                    ClassicParams prev = makeParams (model, style, fastI != 0, 900.0f, 0.4f, 6.0f, 0.7f);
                    const int cuts[3][3] = { { 32, 0, 0 }, { 5, 27, 0 }, { 8, 8, 16 } };
                    for (int tick = 0; tick < 60; ++tick)
                    {
                        ClassicParams cur = prev;
                        if (motion >= 1)
                            cur.cutoffHz = std::clamp (prev.cutoffHz * (0.8f + 0.5f * static_cast<float> (rng.uniform())), 60.0f, 18000.0f);
                        if (motion >= 2)
                        {
                            cur.res = clamp01 (prev.res + 0.2f * static_cast<float> (rng.uniform() - 0.5));
                            cur.driveDb = std::clamp (prev.driveDb + 4.0f * static_cast<float> (rng.uniform() - 0.5), 0.0f, 24.0f);
                            cur.blendRaw = std::clamp (prev.blendRaw + 0.3f * static_cast<float> (rng.uniform() - 0.5), 0.0f, 2.0f);
                        }
                        const int* cut = cuts[tick % 3];
                        int t0 = 0;
                        for (int part = 0; part < 3 && cut[part] > 0; ++part)
                        {
                            const int n = cut[part];
                            std::vector<float> inA (static_cast<size_t> (n)), inB (static_cast<size_t> (n)), oRA (static_cast<size_t> (n)), oRB (static_cast<size_t> (n)),
                                oTA (static_cast<size_t> (n)), oTB (static_cast<size_t> (n));
                            fillInput (rng, inA, 0.6f, tick % 7 == 0);
                            fillInput (rng, inB, 0.6f, tick % 7 == 0);
                            // the separate passes: the left channel, its ramp setups to the right one, the right channel
                            ra.process (inA.data(), oRA.data(), n, prev, cur, t0);
                            rb.adoptRamp (ra);
                            rb.process (inB.data(), oRB.data(), n, prev, cur, t0);
                            ClassicFilter::processTwin (ta, tb, inA.data(), oTA.data(), inB.data(), oTB.data(), n, prev, cur, t0, ClassicFilter::sameParams (prev, cur));
                            CHECK (sameBits (oRA, oTA));
                            CHECK (sameBits (oRB, oTB));
                            compared += 2 * n;
                            t0 += n;
                        }
                        prev = cur;
                    }
                }
    std::printf ("SAVINGS-TWIN compared %ld samples\n", compared);
}

namespace
{
FilterSettings settingsFor (int model, int style, bool fast, float cutoff, float cutoffR, float res, float drive)
{
    FilterSettings s;
    s.model = model;
    s.style = style;
    s.fast = fast;
    s.cutoffHz = cutoff;
    s.cutoffHzR = cutoffR;
    s.resonance = res;
    s.driveDb = drive;
    s.blend = 0.35f;
    s.mix = 1.0f;
    s.combOffset = 30.0f;
    return s;
}
} // namespace

/** The same at the level of the voice's FilterUnit: the classic models 0 .. 7 with the pan 0 (equal cutoffs, the twin pass) and a pan (different cutoffs), against the unit with
    `scalarOnly` (which keeps the separate passes). */
TEST (filter_savings_filter_unit_twin_matches_the_scalar_only_passes)
{
    for (int model = 0; model <= 7; ++model)
        for (int style = 0; style < styleCount (model); ++style)
            for (int fastI = 0; fastI < 2; ++fastI)
                for (int pan = 0; pan < 2; ++pan)
                {
                    FilterUnit newer, older;
                    newer.prepare (44100.0);
                    older.prepare (44100.0);
                    sbtest::Rng rng (0x9a11ull + static_cast<uint64_t> (model * 977 + style * 61 + fastI * 7 + pan));
                    float cutoff = 1200.0f;
                    for (int tick = 0; tick < 50; ++tick)
                    {
                        cutoff = std::clamp (cutoff * (0.85f + 0.3f * static_cast<float> (rng.uniform())), 80.0f, 16000.0f);
                        FilterSettings s = settingsFor (model, style, fastI != 0, cutoff, pan != 0 ? cutoff * 1.3f : -1.0f, 0.5f * static_cast<float> (rng.uniform()), 3.0f);
                        s.scalarOnly = false;
                        newer.set (s);
                        s.scalarOnly = true;
                        older.set (s);
                        std::vector<float> inL (32), inR (32), a1 (32), a2 (32), b1 (32), b2 (32);
                        fillInput (rng, inL, 0.5f, false);
                        fillInput (rng, inR, 0.5f, false);
                        newer.process (inL.data(), inR.data(), a1.data(), a2.data(), 32, 0);
                        older.process (inL.data(), inR.data(), b1.data(), b2.data(), 32, 0);
                        CHECK (sameBits (a1, b1));
                        CHECK (sameBits (a2, b2));
                    }
                }
}

namespace
{
/** The left output of a FilterUnit held at `s` (set twice, so the parameters do not ramp) over a sine of `amp` at 441 Hz (100 samples per period at 44.1 kHz), in 32 sample blocks. */
std::vector<float> unitSine (FilterSettings s, float amp, int frames)
{
    FilterUnit unit;
    unit.prepare (44100.0);
    unit.set (s);
    unit.set (s);
    std::vector<float> in (static_cast<size_t> (frames)), out (static_cast<size_t> (frames)), outR (static_cast<size_t> (frames));
    for (int i = 0; i < frames; ++i)
        in[static_cast<size_t> (i)] = amp * static_cast<float> (std::sin (6.283185307179586 * 441.0 * i / 44100.0));
    for (int i = 0; i + 32 <= frames; i += 32)
        unit.process (in.data() + i, in.data() + i, out.data() + i, outR.data() + i, 32, 0);
    return out;
}

/** The share of the energy of v[from, from + n) that is not the 441 Hz fundamental (n a whole number of periods): the harmonics the saturation adds. */
double nonFundamentalShare (const std::vector<float>& v, int from, int n)
{
    double total = 0.0, c = 0.0, s = 0.0;
    for (int i = from; i < from + n; ++i)
    {
        const double x = v[static_cast<size_t> (i)], w = 6.283185307179586 * 441.0 * i / 44100.0;
        total += x * x;
        c += x * std::cos (w);
        s += x * std::sin (w);
    }
    const double fundamental = 2.0 * (c * c + s * s) / n;
    return total > 0.0 ? std::max (0.0, total - fundamental) / total : 0.0;
}
} // namespace

/** CLEAN of the voice filter (docs/usermanual/en/filters.md; core/engine/voice/filter_unit.h: the model sees its input 24 dB lower and the output is raised by the same 24 dB, so the
    drive saturates less): in the linear region it changes nothing but float rounding, with a loud input it leaves fewer harmonics, and MIX 0 is the dry input. The classic models
    that saturate a 0.8 sine at 18 dB of drive (Ladder, Digital, Diode; the Analog model stays linear there, below 1e-4 of harmonics) and one model of the collection (8). */
TEST (filter_unit_clean_keeps_the_small_signal_level_and_saturates_less)
{
    const int frames = 8832; // 276 blocks of 32; analysed: the last 4400 samples (44 periods), after 100 ms of settling
    for (int model : { 2, 3, 4, 8 })
        for (int fastI = 0; fastI < 2; ++fastI)
        {
            FilterSettings s = settingsFor (model, 0, fastI != 0, 16000.0f, -1.0f, 0.0f, 18.0f);
            s.drive = 0.8f;
            // linear region: 1e-3 input, the drive curve's cubic term is below 1e-5 of the signal there; 1e-3 of the peak leaves room for float rounding and nothing else
            FilterSettings on = s;
            on.clean = true;
            const std::vector<float> quietOff = unitSine (s, 1.0e-3f, frames), quietOn = unitSine (on, 1.0e-3f, frames);
            float peak = 0.0f, worst = 0.0f;
            for (int i = frames - 4400; i < frames; ++i)
            {
                peak = std::max (peak, std::fabs (quietOff[static_cast<size_t> (i)]));
                worst = std::max (worst, std::fabs (quietOff[static_cast<size_t> (i)] - quietOn[static_cast<size_t> (i)]));
            }
            CHECK (peak > 1.0e-4f);
            CHECK (worst <= 1.0e-3f * peak);
            // loud input: CLEAN must leave a smaller share of harmonics; the share without CLEAN must be real (above 1 %) or the comparison proves nothing
            const double loudOff = nonFundamentalShare (unitSine (s, 0.8f, frames), frames - 4400, 4400), loudOn = nonFundamentalShare (unitSine (on, 0.8f, frames), frames - 4400, 4400);
            std::printf ("    model %d tier %s: harmonic share without / with CLEAN %.4f / %.4f; small signal difference %.2g of %.2g\n", model, fastI != 0 ? "low" : "exact", loudOff,
                         loudOn, static_cast<double> (worst), static_cast<double> (peak));
            CHECK (loudOff > 0.01);
            CHECK (loudOn < loudOff);
            // MIX 0: the dry input, bit for bit (in + (out - in) * 0 with a finite, limited out)
            FilterSettings dry = s;
            dry.mix = 0.0f;
            const std::vector<float> d = unitSine (dry, 0.8f, frames);
            bool same = true;
            for (int i = 0; i < frames; ++i)
                same = same && d[static_cast<size_t> (i)] == 0.8f * static_cast<float> (std::sin (6.283185307179586 * 441.0 * i / 44100.0));
            CHECK (same);
        }
}

// ---- Item 3: the compares on the bit pattern, against their float definitions, over all 2^32 patterns ----

namespace
{
float floatFrom (uint32_t u)
{
    float f;
    std::memcpy (&f, &u, sizeof f);
    return f;
}
bool isNanBits (uint32_t u)
{
    return (u & 0x7fffffffu) > 0x7f800000u;
}

// the float definitions the integer compares stand for (the forms named in core/engine/dsp/util.h flushDenormal, dsp/fastmath.h tanh: the Pade 7/6 form of tanh clamped where it
// reaches 1 at |x| = 4.972, and classic_filters.h hardtanh: linear up to the knee 0.66, tanh above): the integer forms must give their bits for every input
float floatFlushDenormal (float v)
{
    return std::fabs (v) < 1.0e-18f ? 0.0f : v;
}
float floatFastTanh (float x)
{
    if (x >= 4.972f)
        return 1.0f;
    if (x <= -4.972f)
        return -1.0f;
    const float x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + 28.0f * x2)));
}
float floatHardtanh (const ClassicFilter& f, float v)
{
    const float a = std::fabs (v);
    return a <= 0.66f ? v : std::copysign (0.66f + 0.34f * f.th ((a - 0.66f) / 0.34f), v);
}

struct SweepResult
{
    uint64_t flushDiff = 0, tanhDiff = 0, tanhNanPayload = 0, kneeDiff = 0, hardDiff = 0, hardChecked = 0;
};

/** Every bit pattern u in [from, to) through the float definition and the integer form. A result differs when its bits differ; two NaNs of another payload are counted apart (tanhNanPayload):
    both forms are the same expression on a NaN, so the payload follows the hardware's rule for it. */
SweepResult sweep (uint64_t from, uint64_t to, bool hardtanhExact, uint64_t stride = 1)
{
    SweepResult r;
    ClassicFilter fast, exact;
    fast.fastMath = true;
    exact.fastMath = false;
    for (uint64_t u = from; u < to; u += stride)
    {
        const uint32_t b = static_cast<uint32_t> (u);
        const float x = floatFrom (b);
        if (bitsOf (flushDenormal (x)) != bitsOf (floatFlushDenormal (x)))
            ++r.flushDiff;
        const float tn = fastmath::tanh (x), tOld = floatFastTanh (x);
        if (bitsOf (tn) != bitsOf (tOld))
        {
            if (isNanBits (bitsOf (tn)) && isNanBits (bitsOf (tOld)))
                ++r.tanhNanPayload;
            else
                ++r.tanhDiff;
        }
        // the knee test of hardtanh: |v| <= 0.66f
        const bool knee = (b & 0x7fffffffu) <= 0x3f28f5c3u;
        if (knee != (std::fabs (x) <= 0.66f))
            ++r.kneeDiff;
        // hardtanh as a whole against its float definition (the knee test above covers every pattern; here the whole function on a stride of the patterns: the tier low tanh on every 16th, the
        // libm tanh on every 97th, a library call)
        if (b % 16u == 0u)
        {
            const float h = fast.hardtanh (x), o = floatHardtanh (fast, x);
            ++r.hardChecked;
            if (bitsOf (h) != bitsOf (o) && !(isNanBits (bitsOf (h)) && isNanBits (bitsOf (o))))
                ++r.hardDiff;
        }
        if (hardtanhExact && b % 97u == 0u)
        {
            const float h = exact.hardtanh (x), o = floatHardtanh (exact, x);
            ++r.hardChecked;
            if (bitsOf (h) != bitsOf (o) && !(isNanBits (bitsOf (h)) && isNanBits (bitsOf (o))))
                ++r.hardDiff;
        }
    }
    return r;
}

SweepResult sweepAll (bool hardtanhExact, uint64_t stride = 1)
{
    const unsigned threads = std::clamp (std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<SweepResult> results (threads);
    std::vector<std::thread> pool;
    const uint64_t total = 1ull << 32;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back ([&, t]
                           {
                               results[t] = sweep (total * t / threads, total * (t + 1) / threads, hardtanhExact, stride);
                           });
    for (auto& th : pool)
        th.join();
    if (stride > 1)
    {
        // the strided quick run also sweeps every pattern within 4096 of the constants the integer forms carry (the places an off by one decides), for both signs
        for (const uint32_t c : { 0x219392efu, 0x3f28f5c3u, 0x409f1aa0u, 0x7f800000u, 0x00800000u, 0x3f800000u })
            for (const uint32_t sign : { 0u, 0x80000000u })
                results.push_back (sweep (static_cast<uint64_t> ((c | sign) - 4096u), static_cast<uint64_t> ((c | sign) + 4096u), hardtanhExact));
    }
    SweepResult sum;
    for (const auto& r : results)
    {
        sum.flushDiff += r.flushDiff;
        sum.tanhDiff += r.tanhDiff;
        sum.tanhNanPayload += r.tanhNanPayload;
        sum.kneeDiff += r.kneeDiff;
        sum.hardDiff += r.hardDiff;
        sum.hardChecked += r.hardChecked;
    }
    return sum;
}
} // namespace

#if defined(__SSE__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

namespace
{
/** Flush-to-zero for the scope, the mode the shell renders in: FTZ | DAZ of the x86 MXCSR, FZ of the ARM FPCR / FPSCR (fp_flush_mode.h, which flushes inputs too). */
struct FlushToZeroScope
{
#if defined(__SSE__) || defined(__x86_64__)
    unsigned saved = _mm_getcsr();
    FlushToZeroScope() { _mm_setcsr (saved | 0x8040u); }
    ~FlushToZeroScope() { _mm_setcsr (saved); }
#else
    sbtest::FlushMode mode { true };
#endif
};
} // namespace

TEST (filter_savings_integer_compares_match_the_float_forms_on_denormals_with_flush_to_zero)
{
    // the denormal patterns (and the smallest normals) through the float definitions and the integer forms with flush-to-zero on
    SweepResult pos, neg;
    {
        FlushToZeroScope ftz;
        pos = sweep (0u, 0x01000000u, true);
        neg = sweep (0x80000000ull, 0x81000000ull, true);
    }
    CHECK (pos.flushDiff + neg.flushDiff == 0);
    CHECK (pos.tanhDiff + neg.tanhDiff == 0);
    CHECK (pos.kneeDiff + neg.kneeDiff == 0);
    CHECK (pos.hardDiff + neg.hardDiff == 0);
}

TEST (filter_savings_integer_compares_match_the_float_forms_on_all_bit_patterns)
{
    // the constants the integer forms carry
    CHECK (bitsOf (1.0e-18f) == 0x219392efu);
    CHECK (bitsOf (4.972f) == 0x409f1aa0u);
    CHECK (bitsOf (0.66f) == 0x3f28f5c3u);
    CHECK (std::isinf (floatFrom (0x7f800000u)) && !std::isinf (floatFrom (0x7f7fffffu)));
    // quick run: every 257th pattern (257 is coprime to the 16 and 97 of the hardtanh strides); SB_TEST_FULL=1: all 2^32 patterns
    const uint64_t stride = static_cast<uint64_t> (sbtest::quickScaled ("filter_savings 2^32 pattern sweep (stride)", 1, 257));
    const SweepResult r = sweepAll (true, stride);
    std::printf ("SAVINGS-SWEEP 2^32 patterns: flushDenormal differences %llu, tanh clamp differences %llu (NaN payload only: %llu), knee test differences %llu, hardtanh differences %llu of %llu\n",
                 static_cast<unsigned long long> (r.flushDiff), static_cast<unsigned long long> (r.tanhDiff), static_cast<unsigned long long> (r.tanhNanPayload),
                 static_cast<unsigned long long> (r.kneeDiff), static_cast<unsigned long long> (r.hardDiff), static_cast<unsigned long long> (r.hardChecked));
    CHECK (r.flushDiff == 0);
    CHECK (r.tanhDiff == 0);
    CHECK (r.tanhNanPayload == 0);
    CHECK (r.kneeDiff == 0);
    CHECK (r.hardDiff == 0);
}

namespace synthyboy
{
namespace synth
{
/** Test access to the private setup and loop of the state variable models (friend of ClassicFilter). */
struct ClassicFilterTestAccess
{
    static ClassicFilter::SvfSetup setup (const ClassicFilter& f, const ClassicParams& p) { return f.svfSetupFor (p); }
    static ClassicFilter::LadderSetup ladderSetup (const ClassicFilter& f, const ClassicParams& p) { return f.ladderSetupFor (p); }
    static ClassicFilter::DiodeSetup diodeSetup (const ClassicFilter& f, const ClassicParams& p)
    {
        ClassicFilter::DiodeSetup z = f.diodeBase (std::clamp (p.cutoffHz, 8.0f, static_cast<float> (f.sr) * 0.45f), clamp01 (p.res), p.driveDb == 0.0f ? 1.0f : std::pow (10.0f, p.driveDb * 0.05f), p);
        ClassicFilter::diodeDerive (z, false);
        return z;
    }
    static void run (ClassicFilter& f, const ClassicFilter::SvfSetup& z, const float* in, float* out, int n, int model, bool reciprocal)
    {
        f.fastMath = reciprocal;
        f.satLoop = false;
        f.svfRun (z, in, out, n, model, model == 3, reciprocal);
    }
    static void runLadder (ClassicFilter& f, const ClassicFilter::LadderSetup& z, const float* in, float* out, int n, bool reciprocal)
    {
        f.fastMath = false;
        f.ladderRun (z, in, out, n, reciprocal);
    }
    static void runDiode (ClassicFilter& f, const ClassicFilter::DiodeSetup& z, const float* in, float* out, int n, bool reciprocal)
    {
        f.fastMath = false;
        f.diodeRun (z, in, out, n, reciprocal);
    }
};
} // namespace synth
} // namespace synthyboy

// ---- Item 6: the reciprocal of the SVF denominator at tier low (not bit identical: a stated bound) ----

/** The Digital (3) and Analog (0) state variable models, run by the exact division and by the reciprocal over the same setup and the same quiet noise (below the knee of the limiter
    and the saturators, so the only difference is the division): the largest difference and the RMS difference relative to the input RMS. The bound documented in docs/MPC.md is
    the one asserted here. */
TEST (filter_savings_svf_reciprocal_stays_within_the_stated_bound)
{
    double worstRelDb = -1000.0, worstAbs = 0.0;
    long different = 0, total = 0;
    const float cutoffs[] = { 60.0f, 420.0f, 1500.0f, 6000.0f, 14000.0f, 19000.0f };
    const float resonances[] = { 0.0f, 0.3f, 0.6f, 0.9f, 1.0f };
    for (int model : { 3, 0 })
        for (int style = 0; style < (model == 3 ? 5 : 2); ++style)
            for (float cutoff : cutoffs)
                for (float res : resonances)
                {
                    ClassicFilter exact, quick;
                    exact.prepare (44100.0);
                    quick.prepare (44100.0);
                    const ClassicParams p = makeParams (model, style, false, cutoff, res, 0.0f, 0.4f);
                    const ClassicFilter::SvfSetup z = ClassicFilterTestAccess::setup (exact, p);
                    sbtest::Rng rng (0x5f0ull + static_cast<uint64_t> (model * 100000 + style * 10000 + static_cast<int> (cutoff) + static_cast<int> (res * 10)));
                    double errSq = 0.0, refSq = 0.0, inSq = 0.0;
                    float maxAbs = 0.0f, peak = 0.0f;
                    for (int block = 0; block < 128; ++block)
                    {
                        std::vector<float> in (32), a (32), b (32);
                        fillInput (rng, in, 0.05f, false);
                        ClassicFilterTestAccess::run (exact, z, in.data(), a.data(), 32, model, false);
                        ClassicFilterTestAccess::run (quick, z, in.data(), b.data(), 32, model, true);
                        for (size_t i = 0; i < 32; ++i)
                        {
                            const double d = static_cast<double> (a[i]) - static_cast<double> (b[i]);
                            errSq += d * d;
                            refSq += static_cast<double> (a[i]) * static_cast<double> (a[i]);
                            inSq += static_cast<double> (in[i]) * static_cast<double> (in[i]);
                            maxAbs = std::max (maxAbs, static_cast<float> (std::fabs (d)));
                            peak = std::max (peak, std::fabs (a[i]));
                            different += a[i] != b[i] ? 1 : 0;
                            ++total;
                        }
                    }
                    CHECK (peak < 0.6f); // below the knee of hardtanh (0.66): the division is the only difference
                    if (refSq > 0.0)
                    {
                        // relative to the INPUT RMS (the filter is linear here, so this is level independent): the output of a 60 Hz resonant filter is small and made of large cancelling
                        // terms, so a difference of the order of the float rounding looks large against the output and small against what the filter was given
                        const double relDb = 10.0 * std::log10 (std::max (errSq, 1.0e-300) / inSq);
                        worstRelDb = std::max (worstRelDb, relDb);
                    }
                    worstAbs = std::max (worstAbs, static_cast<double> (maxAbs));
                }
    std::printf ("SAVINGS-SVF-RECIPROCAL %ld samples, %ld differ; worst RMS difference %.1f dB (re the input RMS), worst single difference %.3g (input peak 0.05)\n", total, different, worstRelDb, worstAbs);
    // measured -103.6 dB / 4.46e-7 (m-137); the bounds leave 3 dB and 2x for another compiler's rounding, and a wrong reciprocal (a setup term missed) is off by tens of dB
    CHECK (worstRelDb < -100.0);
    CHECK (worstAbs < 1.0e-6);
}

/** Ladder and Diode > low loops also multiply by precomputed reciprocals instead of per-sample division: tolerance against exact division and bit-identity of Ladder pair loop. */
TEST (filter_savings_ladder_and_diode_reciprocals_stay_within_bound)
{
    const float cutoffs[] = { 60.0f, 420.0f, 3100.0f, 12000.0f };
    const float resonances[] = { 0.0f, 0.3f, 0.7f, 1.0f };

    double ladWorstRelDb = -1000.0, ladWorstAbs = 0.0;
    for (int style = 0; style < 5; ++style)
        for (float cutoff : cutoffs)
            for (float res : resonances)
            {
                ClassicFilter exact, recip, pairA, pairB, seqA, seqB;
                for (ClassicFilter* f : { &exact, &recip, &pairA, &pairB, &seqA, &seqB })
                    f->prepare (44100.0);
                const ClassicParams p = makeParams (2, style, false, cutoff, res, 0.0f, 0.4f);
                const ClassicFilter::LadderSetup z = ClassicFilterTestAccess::ladderSetup (exact, p);
                sbtest::Rng rng (0x1ad0ull + static_cast<uint64_t> (style * 1000 + static_cast<int> (cutoff) + static_cast<int> (res * 10)));
                double errSq = 0.0, inSq = 0.0;
                for (int block = 0; block < 64; ++block)
                {
                    std::vector<float> in (32), inB (32), a (32), b (32), pa (32), pb (32), sa (32), sb (32);
                    fillInput (rng, in, 0.05f, false);
                    fillInput (rng, inB, 0.05f, false);
                    ClassicFilterTestAccess::runLadder (exact, z, in.data(), a.data(), 32, false);
                    ClassicFilterTestAccess::runLadder (recip, z, in.data(), b.data(), 32, true);
                    for (size_t i = 0; i < 32; ++i)
                    {
                        const double d = static_cast<double> (a[i]) - static_cast<double> (b[i]);
                        errSq += d * d;
                        inSq += static_cast<double> (in[i]) * static_cast<double> (in[i]);
                        ladWorstAbs = std::max (ladWorstAbs, std::fabs (d));
                    }
                    const bool did = ClassicFilter::processPairSteady (pairA, pairB, in.data(), pa.data(), inB.data(), pb.data(), 32, p, p);
                    CHECK (did);
                    seqA.block (in.data(), sa.data(), 32, p);
                    seqB.block (inB.data(), sb.data(), 32, p);
                    CHECK (sameBits (pa, sa));
                    CHECK (sameBits (pb, sb));
                }
                ladWorstRelDb = std::max (ladWorstRelDb, 10.0 * std::log10 (std::max (errSq, 1.0e-300) / inSq));
            }
    std::printf ("SAVINGS-LADDER-RECIPROCAL worst RMS %.1f dB re input, worst abs %.3g\n", ladWorstRelDb, ladWorstAbs);
    // measured -93.4 dB / 1.46e-6 (m-138); 3 dB and about 1.4x of room for another compiler's rounding
    CHECK (ladWorstRelDb < -90.0);
    CHECK (ladWorstAbs < 2.0e-6);

    double dioWorstRelDb = -1000.0, dioWorstAbs = 0.0;
    for (int style = 0; style < 2; ++style)
        for (float cutoff : cutoffs)
            for (float res : resonances)
            {
                ClassicFilter exact, recip;
                exact.prepare (44100.0);
                recip.prepare (44100.0);
                const ClassicParams p = makeParams (4, style, false, cutoff, res, 0.0f, 0.4f);
                const ClassicFilter::DiodeSetup z = ClassicFilterTestAccess::diodeSetup (exact, p);
                sbtest::Rng rng (0xd10de2ull + static_cast<uint64_t> (style * 1000 + static_cast<int> (cutoff) + static_cast<int> (res * 10)));
                double errSq = 0.0, inSq = 0.0;
                for (int block = 0; block < 64; ++block)
                {
                    std::vector<float> in (32), a (32), b (32);
                    fillInput (rng, in, 0.05f, false);
                    ClassicFilterTestAccess::runDiode (exact, z, in.data(), a.data(), 32, false);
                    ClassicFilterTestAccess::runDiode (recip, z, in.data(), b.data(), 32, true);
                    for (size_t i = 0; i < 32; ++i)
                    {
                        const double d = static_cast<double> (a[i]) - static_cast<double> (b[i]);
                        errSq += d * d;
                        inSq += static_cast<double> (in[i]) * static_cast<double> (in[i]);
                        dioWorstAbs = std::max (dioWorstAbs, std::fabs (d));
                    }
                }
                dioWorstRelDb = std::max (dioWorstRelDb, 10.0 * std::log10 (std::max (errSq, 1.0e-300) / inSq));
            }
    std::printf ("SAVINGS-DIODE-RECIPROCAL worst RMS %.1f dB re input, worst abs %.3g\n", dioWorstRelDb, dioWorstAbs);
    // measured -118.0 dB / 1.96e-7 (m-139); the Ladder's bound is kept for the Diode (well inside it), one bound for the reciprocals of the two ladders
    CHECK (dioWorstRelDb < -90.0);
    CHECK (dioWorstAbs < 2.0e-6);
}

/** The pair loop and the single channel loop of the state variable models give the same samples at both tiers (on x86 and in an SB_NEON build, where the Digital model
    runs the NEON loop: it multiplies by the same reciprocals as the scalar loops at tier low). */
TEST (filter_savings_svf_pair_loop_equals_the_single_channel_loop)
{
    for (int model : { 0, 1, 3 })
        for (int style = 0; style < 5; ++style)
            for (int fastI = 0; fastI < 2; ++fastI)
            {
                ClassicFilter pa, pb, sa, sb;
                for (ClassicFilter* f : { &pa, &pb, &sa, &sb })
                    f->prepare (44100.0);
                sbtest::Rng rng (0x9a1full + static_cast<uint64_t> (model * 100 + style * 10 + fastI));
                const ClassicParams p = makeParams (model, style, fastI != 0, 700.0f, 0.5f, 4.0f, 0.8f);
                const ClassicParams q = makeParams (model, style, fastI != 0, 2600.0f, 0.8f, 4.0f, 0.8f);
                for (int block = 0; block < 60; ++block)
                {
                    const ClassicParams& use = block % 2 == 0 ? p : q;
                    std::vector<float> inA (32), inB (32), a1 (32), a2 (32), b1 (32), b2 (32);
                    fillInput (rng, inA, 0.5f, block % 11 == 0);
                    fillInput (rng, inB, 0.5f, block % 11 == 0);
                    const bool did = ClassicFilter::processPairSteady (pa, pb, inA.data(), a1.data(), inB.data(), a2.data(), 32, use, use);
                    sa.block (inA.data(), b1.data(), 32, use);
                    sb.block (inB.data(), b2.data(), 32, use);
                    if (did)
                    {
                        CHECK (sameBits (a1, b1));
                        CHECK (sameBits (a2, b2));
                    }
                    else
                    {
                        // (the shelving mode has no pair loop: nothing to compare)
                        pa.block (inA.data(), a1.data(), 32, use);
                        pb.block (inB.data(), a2.data(), 32, use);
                    }
                }
            }
}

// ---- Item 5: the classic wavetable synth filters' tangents and powers shared between the two sides of a stereo pair ----

/** Filter::processBoth (the right side reads and writes the left side's cache of tangents and powers) against two plain process () calls, every type of the collection, equal and
    different cutoffs on the two sides, coefficient hold 1 and 4, moving parameters, noise with the specials of a recursion. */
TEST (filter_savings_extra_process_both_matches_two_process_calls)
{
    using synthyboy::filters::Filter;
    using synthyboy::filters::FilterParams;
    long compared = 0;
    for (int type = 0; type < synthyboy::filters::kFilterTypeCount; ++type)
        for (int pan = 0; pan < 2; ++pan)
            for (int hold : { 1, 4 })
            {
                Filter a, b, c, d;
                for (Filter* f : { &a, &b, &c, &d })
                {
                    f->prepare (44100.0);
                    f->setType (type);
                }
                sbtest::Rng rng (0x5e70b0ull + static_cast<uint64_t> (type * 7 + pan * 3 + hold));
                for (int block = 0; block < 24; ++block)
                {
                    FilterParams p;
                    p.cutoff = 40.0f * std::pow (400.0f, static_cast<float> (rng.uniform()));
                    p.resonance = static_cast<float> (rng.uniform());
                    p.drive = static_cast<float> (rng.uniform());
                    p.var = static_cast<float> (rng.uniform());
                    p.blend = static_cast<float> (rng.uniform());
                    p.mix = block % 5 == 0 ? 0.6f : 1.0f;
                    p.coefHold = hold;
                    FilterParams q = p;
                    if (pan != 0)
                        q.cutoff = std::min (p.cutoff * 1.3f, 19000.0f);
                    a.setParams (p);
                    c.setParams (p);
                    b.setParams (q);
                    d.setParams (q);
                    std::vector<float> inL (32), inR (32), o1 (32), o2 (32), o3 (32), o4 (32);
                    fillInput (rng, inL, 0.5f, block % 7 == 0);
                    fillInput (rng, inR, 0.5f, block % 7 == 0);
                    Filter::processBoth (a, b, inL.data(), o1.data(), inR.data(), o2.data(), 32);
                    c.process (inL.data(), o3.data(), 32);
                    d.process (inR.data(), o4.data(), 32);
                    CHECK (sameBits (o1, o3));
                    CHECK (sameBits (o2, o4));
                    compared += 64;
                }
            }
    std::printf ("SAVINGS-CLASSIC-BOTH compared %ld samples\n", compared);
}

/** The pair kernel (its reference lanes, which run on every platform) takes lane 0's tangents for lane 1 when the arguments are bit-equal: against two plain process () calls, equal
    sides (pan 0), different cutoffs, and equal cutoffs with different var (the powers differ, the tangents of the cutoff do not). */
TEST (filter_savings_extra_pair_kernel_shared_tangents_match_two_process_calls)
{
    using synthyboy::filters::Filter;
    using synthyboy::filters::FilterParams;
    using synthyboy::filters::FilterType;
    const FilterType types[] = { FilterType::ScreamLP, FilterType::ScreamBP, FilterType::EMSLadder, FilterType::MGLadder, FilterType::LH, FilterType::LN, FilterType::PP, FilterType::NN,
                                 FilterType::CmbL, FilterType::FlgH, FilterType::PhsHL, FilterType::CmbHL, FilterType::RingMod, FilterType::RingModX2 };
    for (FilterType type : types)
        for (int mode = 0; mode < 3; ++mode)
            for (int hold : { 1, 4 })
            {
                Filter a, b, c, d;
                for (Filter* f : { &a, &b, &c, &d })
                {
                    f->prepare (44100.0);
                    f->setType (static_cast<int> (type));
                }
                sbtest::Rng rng (0x9a17ull + static_cast<uint64_t> (static_cast<int> (type) * 11 + mode * 3 + hold));
                for (int block = 0; block < 40; ++block)
                {
                    FilterParams p;
                    p.cutoff = 40.0f * std::pow (400.0f, static_cast<float> (rng.uniform()));
                    p.resonance = static_cast<float> (rng.uniform());
                    p.drive = static_cast<float> (rng.uniform());
                    p.var = static_cast<float> (rng.uniform());
                    p.blend = static_cast<float> (rng.uniform());
                    p.coefHold = hold;
                    FilterParams q = p;
                    if (mode == 1)
                        q.cutoff = std::min (p.cutoff * 1.3f, 19000.0f);
                    if (mode == 2)
                        q.var = 1.0f - p.var;
                    a.setParams (p);
                    c.setParams (p);
                    b.setParams (q);
                    d.setParams (q);
                    std::vector<float> inL (32), inR (32), o1 (32), o2 (32), o3 (32), o4 (32);
                    fillInput (rng, inL, 0.5f, block % 7 == 0);
                    fillInput (rng, inR, 0.5f, block % 7 == 0);
                    const bool did = Filter::processPairReference (a, b, inL.data(), o1.data(), inR.data(), o2.data(), 32);
                    c.process (inL.data(), o3.data(), 32);
                    d.process (inR.data(), o4.data(), 32);
                    CHECK (did);
                    CHECK (sameBits (o1, o3));
                    CHECK (sameBits (o2, o4));
                }
            }
}

// ---- Item 2: the Diode ramp at tier low (not bit identical: the 0.5 dB criterion) ----

namespace
{
struct DiodeCase
{
    const char* name;
    float cutoffHz, res, driveDb;
};
// the two shipped Diode presets (Diode Saturated Bass, Diode Bite Lead)
const DiodeCase kDiodePresets[2] = { { "Diode Saturated Bass (420 Hz, res 20, drive 20)", 420.0f, 0.20f, 20.0f }, { "Diode Bite Lead (3100 Hz, res 45, drive 20)", 3100.0f, 0.45f, 20.0f } };

/** The magnitude of the response of `ir` on a 20 Hz grid from 50 Hz to 0.45 sr, in dB re the DC sum. */
std::vector<double> responseDb (const std::vector<float>& ir, double sr)
{
    std::vector<double> db;
    double dc = 0.0;
    for (float v : ir)
        dc += v;
    const double dcAbs = std::max (std::fabs (dc), 1.0e-30);
    for (double hz = 50.0; hz <= 0.45 * sr; hz += 20.0)
    {
        double re = 0.0, im = 0.0;
        const double omega = 2.0 * 3.14159265358979323846 * hz / sr;
        for (size_t i = 0; i < ir.size(); ++i)
        {
            re += ir[i] * std::cos (omega * static_cast<double> (i));
            im -= ir[i] * std::sin (omega * static_cast<double> (i));
        }
        db.push_back (20.0 * std::log10 (std::max (std::sqrt (re * re + im * im), 1.0e-30) / dcAbs));
    }
    return db;
}

struct RampResult
{
    double peakDiffDb = 0.0;  // |peak (ramp) - peak (exact)|
    double bandDiffDb = 0.0;  // largest |ramp - exact| of the response over the bins within 30 dB of the exact peak
    double rmsDb = 0.0;       // RMS of the sample difference re the RMS of the exact response
};

/** The impulse response (1e-3 impulse at the start, /1e-3) of the Diode while the parameters move by `step` per 32 sample period (a triangle of 8 periods up, 8 down): the exact
    generic piece loop (every 8 sample piece its own setup, as before) against the ramp (the setup at the two ends of the period, interpolated). `what`: 0 cutoff in semitones, 1
    cutoff in semitones and the resonance +-0.02 per period, 2 the drive +-0.5 dB per period, 3 style 1 with the blend moving +-0.04 (of 0 .. 2) per period. */
RampResult rampAgainstExact (const DiodeCase& c, int style, float step, int what)
{
    ClassicFilter exact, ramp;
    exact.prepare (44100.0);
    ramp.prepare (44100.0);
    const int periods = 128;
    std::vector<float> irExact, irRamp;
    auto paramsAt = [&] (int m)
    {
        const int phase = m % 16;
        const float tri = static_cast<float> (phase < 8 ? phase : 16 - phase) - 4.0f; // -4 .. +4 steps around the base
        ClassicParams p = makeParams (4, style, true, c.cutoffHz, c.res, c.driveDb, 0.0f);
        if (what == 0 || what == 1)
            p.cutoffHz = c.cutoffHz * std::pow (2.0f, step * tri / 12.0f);
        if (what == 1)
            p.res = clamp01 (c.res + 0.02f * tri);
        if (what == 2)
            p.driveDb = c.driveDb + 0.5f * tri;
        if (what == 3)
        {
            p.cutoffHz = c.cutoffHz * std::pow (2.0f, step * tri / 12.0f);
            p.blendRaw = 0.8f + 0.04f * tri;
        }
        return p;
    };
    for (int m = 0; m < periods; ++m)
    {
        const ClassicParams a = paramsAt (m - 1), b = paramsAt (m);
        std::vector<float> in (32, 0.0f), oE (32), oR (32);
        if (m == 0)
            in[0] = 1.0e-3f;
        for (int i = 0; i < 32; i += 8)
        {
            const float t = static_cast<float> (i + 8) / static_cast<float> (kControlPeriod);
            exact.block (in.data() + i, oE.data() + i, 8, ClassicFilter::pieceParams (a, b, t));
        }
        ramp.process (in.data(), oR.data(), 32, a, b, 0);
        for (float v : oE)
            irExact.push_back (v / 1.0e-3f);
        for (float v : oR)
            irRamp.push_back (v / 1.0e-3f);
    }
    RampResult r;
    double errSq = 0.0, refSq = 0.0;
    for (size_t i = 0; i < irExact.size(); ++i)
    {
        const double d = static_cast<double> (irRamp[i]) - static_cast<double> (irExact[i]);
        errSq += d * d;
        refSq += static_cast<double> (irExact[i]) * static_cast<double> (irExact[i]);
    }
    r.rmsDb = 10.0 * std::log10 (std::max (errSq, 1.0e-300) / std::max (refSq, 1.0e-300));
    const std::vector<double> dbE = responseDb (irExact, 44100.0), dbR = responseDb (irRamp, 44100.0);
    double peakE = -1000.0, peakR = -1000.0;
    for (size_t i = 0; i < dbE.size(); ++i)
    {
        peakE = std::max (peakE, dbE[i]);
        peakR = std::max (peakR, dbR[i]);
    }
    r.peakDiffDb = std::fabs (peakR - peakE);
    for (size_t i = 0; i < dbE.size(); ++i)
        if (dbE[i] > peakE - 30.0)
            r.bandDiffDb = std::max (r.bandDiffDb, std::fabs (dbR[i] - dbE[i]));
    return r;
}
} // namespace

/** The two shipped Diode presets at tier low with the parameters moving every control period: the ramp (setup at the two ends of the period, interpolated per 8 sample piece) against
    the generic piece loop it replaced. The criterion is that the peak of the response within 0.5 dB (and, stricter, every bin within 30 dB of the peak). Asserted up to 4 semitones of cutoff per control period; the table also lists 8 and 12. */
TEST (filter_savings_diode_ramp_stays_within_half_a_db_of_the_piece_loop)
{
    // the quick run takes the steps 0.5 and 4 semitones per period (the 4 semitone step is where the asserted worst case sits) and leaves out 2, 8 and 12 (8 and 12 are only listed); SB_TEST_FULL=1 runs all five
    const float allSteps[] = { 0.5f, 2.0f, 4.0f, 8.0f, 12.0f };
    const bool listAll = sbtest::quickScaled ("filter_savings Diode ramp steps (1 = all five steps, 0 = the steps 0.5 and 4 only)", 1, 0) != 0;
    const float* const steps = allSteps;
    const int numSteps = 5;
    double worstPeak = 0.0, worstBand = 0.0, worstRms = -1000.0;
    for (const DiodeCase& c : kDiodePresets)
        for (int style = 0; style < 2; ++style)
            for (int what = 0; what < 4; ++what)
            {
                if (what == 3 && style == 0)
                    continue;
                for (int si = 0; si < numSteps; ++si)
                {
                    const float step = steps[si];
                    if (!listAll && step != 0.5f && step != 4.0f)
                        continue;
                    if ((what == 2) && step != steps[0])
                        continue; // (the drive moves by a fixed 0.5 dB per period: one line)
                    const RampResult r = rampAgainstExact (c, style, step, what);
                    std::printf ("SAVINGS-DIODE-RAMP %s style %d %s %.1f st/period: peak %.3f dB, band %.3f dB, rms %.1f dB\n", c.name, style,
                                 what == 0 ? "cutoff" : (what == 1 ? "cutoff+res" : (what == 2 ? "drive" : "cutoff+blend")), static_cast<double> (step), r.peakDiffDb, r.bandDiffDb, r.rmsDb);
                    if (step <= 4.0f)
                    {
                        worstPeak = std::max (worstPeak, r.peakDiffDb);
                        worstBand = std::max (worstBand, r.bandDiffDb);
                        worstRms = std::max (worstRms, r.rmsDb);
                    }
                }
            }
    std::printf ("SAVINGS-DIODE-RAMP up to 4 semitones per period: worst peak difference %.3f dB, worst band difference %.3f dB, worst RMS %.1f dB\n", worstPeak, worstBand, worstRms);
    // 0.5 dB: half of the about 1 dB smallest level change a listener notices; measured 0.083 / 0.171 dB (m-140)
    CHECK (worstPeak < 0.5);
    CHECK (worstBand < 0.5);
}
