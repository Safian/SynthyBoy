// SynthyBoy - core/filters-extra: the Combs, Allpasses, Reverb, Comb 2, Diffusor, PZ SVF, Formant, Ring Mod, Sample Hold, Dist.Comb, French LP and Scream filters at the double rate (space_filter.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/filters/space_filter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <type_traits>

#include "../../engine/dsp/fastmath.h"
#include "filter_lanes.h"
#include "half_band.h"

namespace synthyboy::filters
{
namespace
{
// the delays in units of the period of the cutoff: the well known relations of the Schroeder - Moorer reverberator with eight combs and four all-pass sections
constexpr float kLength[12] = { 1116.0f, 1188.0f, 1277.0f, 1356.0f, 1422.0f, 1491.0f, 1557.0f, 1617.0f, 556.0f, 441.0f, 341.0f, 225.0f };
constexpr float kLengthScale = 32.0029f / 44100.0f;   // times the period in samples: at 32 Hz the lengths are samples of 44.1 kHz
constexpr float kLengthMore = 0.00074f;
constexpr float kLengthRound = 0.48f;
constexpr float kFeedback = 0.99f;
constexpr float kBodyHz = 63.0f, kBody = 0.6f;       // the damping loops give the lows less than the rest
constexpr float kLowCutHz = 154.3f;                  // of the Allpasses
constexpr float kEffectLowCut = 0.5f;                // as an effect the low cut of the Allpasses lies an octave lower (measured)
constexpr float kReverbAllpass = 0.5f;
constexpr float kPoleZeroLimit = 0.3258f;             // of the PZ SVF: straight up to here, twice this at most, in units of the limit of the cubic of the other types
constexpr float kSecondHz = 8.1758f, kSecondOctaves = 128.0f / 12.0f;   // Var sets the second delay of the Comb 2 as a note, 0 .. 128

struct Formant { float hz, width; };
// the singing voices bass, tenor, countertenor, alto and soprano with the vowels a e i o u ("Formant Values", Csound manual)
constexpr Formant kSung[5][5][5] = {
    { { { 600, 60 }, { 1040, 70 }, { 2250, 110 }, { 2450, 120 }, { 2750, 130 } }, { { 400, 40 }, { 1620, 80 }, { 2400, 100 }, { 2800, 120 }, { 3100, 120 } },
      { { 250, 60 }, { 1750, 90 }, { 2600, 100 }, { 3050, 120 }, { 3340, 120 } }, { { 400, 40 }, { 750, 80 }, { 2400, 100 }, { 2600, 120 }, { 2900, 120 } },
      { { 350, 40 }, { 600, 80 }, { 2400, 100 }, { 2675, 120 }, { 2950, 120 } } },
    { { { 650, 80 }, { 1080, 90 }, { 2650, 120 }, { 2900, 130 }, { 3250, 140 } }, { { 400, 70 }, { 1700, 80 }, { 2600, 100 }, { 3200, 120 }, { 3580, 120 } },
      { { 290, 40 }, { 1870, 90 }, { 2800, 100 }, { 3250, 120 }, { 3540, 120 } }, { { 400, 70 }, { 800, 80 }, { 2600, 100 }, { 2800, 130 }, { 3000, 135 } },
      { { 350, 40 }, { 600, 60 }, { 2700, 100 }, { 2900, 120 }, { 3300, 120 } } },
    { { { 660, 80 }, { 1120, 90 }, { 2750, 120 }, { 3000, 130 }, { 3350, 140 } }, { { 440, 70 }, { 1800, 80 }, { 2700, 100 }, { 3000, 120 }, { 3300, 120 } },
      { { 270, 40 }, { 1850, 90 }, { 2900, 100 }, { 3350, 120 }, { 3590, 120 } }, { { 430, 40 }, { 820, 80 }, { 2700, 100 }, { 3000, 120 }, { 3300, 120 } },
      { { 370, 40 }, { 630, 60 }, { 2750, 100 }, { 3000, 120 }, { 3400, 120 } } },
    { { { 800, 80 }, { 1150, 90 }, { 2800, 120 }, { 3500, 130 }, { 4950, 140 } }, { { 400, 60 }, { 1600, 80 }, { 2700, 120 }, { 3300, 150 }, { 4950, 200 } },
      { { 350, 50 }, { 1700, 100 }, { 2700, 120 }, { 3700, 150 }, { 4950, 200 } }, { { 450, 70 }, { 800, 80 }, { 2830, 100 }, { 3500, 130 }, { 4950, 135 } },
      { { 325, 50 }, { 700, 60 }, { 2530, 170 }, { 3500, 180 }, { 4950, 200 } } },
    { { { 800, 80 }, { 1150, 90 }, { 2900, 120 }, { 3900, 130 }, { 4950, 140 } }, { { 350, 60 }, { 2000, 100 }, { 2800, 120 }, { 3600, 150 }, { 4950, 200 } },
      { { 270, 60 }, { 2140, 90 }, { 2950, 100 }, { 3900, 120 }, { 4950, 120 } }, { { 450, 40 }, { 800, 80 }, { 2830, 100 }, { 3800, 120 }, { 4950, 120 } },
      { { 325, 50 }, { 700, 60 }, { 2700, 170 }, { 3800, 180 }, { 4950, 200 } } } };
// the spoken vowels of men, women and children (the averages of Peterson and Barney 1952, rounded), then the children half as high again
constexpr float kSpoken[4][6][3] = {
    { { 270, 2300, 3000 }, { 400, 2000, 2550 }, { 530, 1850, 2500 }, { 660, 1700, 2400 }, { 730, 1100, 2450 }, { 570, 850, 2400 } },
    { { 300, 2800, 3300 }, { 430, 2500, 3100 }, { 600, 2350, 3000 }, { 860, 2050, 2850 }, { 850, 1200, 2800 }, { 590, 900, 2700 } },
    { { 370, 3200, 3700 }, { 530, 2750, 3600 }, { 700, 2600, 3550 }, { 1000, 2300, 3300 }, { 1030, 1350, 3200 }, { 680, 1050, 3200 } },
    { { 555, 4800, 5550 }, { 795, 4125, 5400 }, { 1050, 3900, 5325 }, { 1500, 3450, 4950 }, { 1545, 2025, 4800 }, { 1020, 1575, 4800 } } };
constexpr float kSpokenWidth[3] = { 60.0f, 100.0f, 120.0f };
// the third set, measured: Hz of six vowels at Var 100 %; all of them are lower by the same factor below that, down to kOpenLow
constexpr float kOpen[6][4] = { { 1018.53f, 2761.22f, 10269.7f, 12026.1f }, { 1403.18f, 2788.69f, 10067.6f, 11462.9f }, { 1756.42f, 2894.67f, 10536.6f, 11676.8f },
                                { 2103.79f, 3167.45f, 10697.5f, 11568.9f }, { 2335.36f, 3479.49f, 10126.4f, 11186.2f }, { 2761.22f, 3901.42f, 9156.96f, 10255.9f } };
constexpr float kOpenWidth[4] = { 60.0f, 100.0f, 120.0f, 120.0f }, kOpenLow = 0.06376f;
constexpr float kFormantDirect = 0.0198f;   // the gain is that of the drive plus this (measured)

// the carrier of the ring modulator: amplitude kRingGain y / sqrt (1 + y^2), y grows e-fold per kRingGrowth radians of its phase from kRingStart; its period is a little longer than that
// of the cutoff, and it is weaker at high frequencies: 1 / (1 + kRingLoss[0] x + kRingLoss[1] x^2), x = f / 96 kHz
constexpr float kRingGain = 1.0307f, kRingStart = 0.02663f, kRingGrowth = 2.0f * 3.14159265f / 20.0f, kRingPhase = 0.82f / (2.0f * 3.14159265f) - 0.0098f;
constexpr float kRingPeriod = 1.00063f, kRingPeriodMore = 1.63e-6f, kRingGrown = 60.0f, kRingLoss[2] = { 0.246f, 2.97f };
constexpr float kRingRestLevel = 7.4e-7f, kRingHoldSeconds = 0.032f;   // as an effect the carrier stands still once the input has been below the level for this long

constexpr float kRing2Octaves = 64.0f / 3.0f, kRing2MaxStep = 0.45f;   // Var moves the second carrier over 256 semitones

// Sample Hold: the step of the held values is 2^-(kHoldBits[0] + kHoldBits[1] u + kHoldBits[2] u^2), u = 1 - resonance
// The clocks start this long after the voice (measured: 24 and 5 ticks of 96 kHz).
constexpr float kHoldWaitSeconds = 24.0f / 96000.0f, kRingWaitSeconds = 5.0f / 96000.0f;
constexpr float kHoldBits[3] = { 1.2942f, 6.108f, 15.32f };

// the Dist.Combs (measured), [0] type 1, [1] type 2
constexpr float kDistGain[2] = { 1.0f, 4.0f }, kDistMore[2] = { 4.8f, 12.0f };   // the gain a: kDistGain + kDistMore drive^2
constexpr float kDistLimit = 0.249f;                                             // of the hard limit behind the gain, in units of the limit of the cubic of the other types
constexpr float kDistHz[2] = { 4.0f, 8.49f };                                    // behind the limit the lows below this are taken off, [1] the low pass of type 2 ...
constexpr float kDistLowLoop[2] = { 1.0f, 0.55f };                               // ... so much of them in the loop;
constexpr float kDistLowAround = 3.73f;                                          // the low pass of type 2 gives them back inverted, around the output filter
constexpr float kDistLoop = 1.0f / 36.0f, kDistOut = 1.0f / 3.0f;   // the loop: a / 36 of the output
constexpr int kDistSteps = 2;                                                    // of the output filter per tick
constexpr float kDistNotes = 128.0f;                                             // the delays of type 2 run through a one pole low pass whose step is the note of the cutoff over this: above one at the top of the knob, where it lifts the highs
constexpr float kDistStable = 0.999f;                                            // no all pass may grow by itself: with the lift and a resonance below 13 % the reference does, and falls silent

// the French LP (measured): its loop has two high passes at kLowCutHz, two low passes at half the cutoff and a delay of kFrenchDelay periods of the cutoff plus kFrenchTicks, in whole ticks
constexpr float kFrenchDelay = 0.723f, kFrenchTicks = 2.06f, kFrenchLeast = 0.2f, kFrenchGain = 0.25f;   // kFrenchLeast: Var works from there on
constexpr float kFrenchHot = 4.0f, kFrenchTop = 0.30144f;   // it saturates 12 dB earlier than the other types (measured); the highest cutoff, in units of the rate

// the Scream (measured), [0] low pass, [1] band pass: y = gain times the high pass of clip (A (m a (x + kScreamLoop a y))), the y on the right one tick old, A = two all passes at the note of Var;
// the filter is behind the loop. a = 1 + kScreamDrive (1 - (1 - drive)^3); m grows with the input from kScreamLeast to 1: tails fade faster.
constexpr float kScreamGain[2] = { 0.1945f, 0.187f }, kScreamLeast[2] = { 0.613f, 0.402f }, kScreamMore[2] = { 58.3f, 81.3f };
constexpr float kScreamDrive = 7.0f / 3.0f, kScreamLoop = 0.603f, kScreamLimit = 2.232f, kScreamLowHz = 3.97f;
constexpr float kScreamNote = -31.8f, kScreamNotes = 128.0f;   // of the all passes, over kStageCutoffMinHz

// the K35 (measured): y = D (v), v = (1 - var) L L x + var H x + K H L (1 + s / 192000) y, L and H the one pole low and high pass at g = tan (w / 2) times the tuning.
// D is a pair of diodes across the output: y + kDiodeLeak sinh (y / kDiodeKnee) = v, solved together with the part of v that y itself makes within the tick.
constexpr float kSallenGain = 0.632f, kSallenLimit = 5.16f, kSallenLowHz = 7.0f, kSallenTopHz = 8900.0f, kSallenTopEffect = 8450.0f, kSallenRoom = 0.1f;   // the highest cutoff (measured), in a voice and in the effect; kSallenRoom: the least of 1 - loop gain within a tick, only reached at the rate of the host
constexpr float kDiodeKnee = 0.0843f, kDiodeLeak = 2.19e-5f;   // in units of the limit
// The cutoff of both low passes follows the signal: their own output and their input pull it down (even harmonics). [0] the first stage, [1] the second.
constexpr float kSallenPullOut[2] = { 0.149f, 0.157f }, kSallenPullIn[2] = { 0.117f, 0.086f }, kSallenHigh = 0.935f;   // kSallenHigh: the step of the high pass of the input over that of the low passes

/** The value at x of a table with one entry per unit, on straight lines. */
template <int N>
constexpr float between (const float (&t)[N], float x) noexcept
{
    const int i = x < 0.0f ? 0 : x < static_cast<float> (N - 2) ? static_cast<int> (x) : N - 2;
    return t[i] + (t[i + 1] - t[i]) * (x - static_cast<float> (i));
}

inline float naturalLog (float x) noexcept { return 0.69314718f * synth::fastmath::log2 (x); }

/** w with w + ln w = u (the Wright omega function), to 1e-4: a table on straight lines, above it the asymptotic series. */
class Omega
{
public:
    Omega() noexcept
    {
        double w = 0.0;
        for (int i = 0; i < kSize; ++i)
        {
            const double u = kFrom + static_cast<double> (i) / kPerUnit;
            w = i == 0 ? std::exp (u) : w;
            for (int n = 0; n < 4; ++n)
                w -= (w + std::log (w) - u) * w / (w + 1.0);
            table_[i] = static_cast<float> (w);
        }
    }
    float operator() (float u) const noexcept
    {
        const float x = (u - kFrom) * kPerUnit;
        if (x <= 0.0f)
            return 0.0f;
        if (x < static_cast<float> (kSize - 1))
        {
            const int i = static_cast<int> (x);
            return table_[i] + (table_[i + 1] - table_[i]) * (x - static_cast<float> (i));
        }
        const float l = naturalLog (u), more = l / u;
        return u - l + more + 0.5f * more * (l - 2.0f) / u;
    }

private:
    static constexpr float kFrom = -10.0f, kPerUnit = 16.0f;
    static constexpr int kSize = 513;
    float table_[kSize];
};
const Omega omega;

/** y with q y + kDiodeLeak sinh (y / kDiodeKnee) = v, q > 0. */
float diodes (float v, float q) noexcept
{
    const float over = 1.0f / q, straight = std::fabs (v) * over;
    const float leak = kDiodeLeak / (2.0f * kDiodeKnee) * over;   // one branch of the sinh; what it gives at rest is taken off again, so that zero stays zero
    const float y = straight - kDiodeKnee * (omega (straight * (1.0f / kDiodeKnee) + naturalLog (leak)) - leak);
    return v < 0.0f ? -y : y;
}

/** The loop gain K over the resonance; from 2 on it oscillates by itself. */
float sallenLoop (float r) noexcept
{
    static constexpr float k[11] = { -0.6675f, 0.458f, 0.960f, 1.256f, 1.471f, 1.613f, 1.761f, 1.871f, 1.992f, 2.17f, 2.24f };
    const float f = 10.0f * r;
    return between (k, f) + (f < 1.0f ? 0.46f * f * (1.0f - f) : 0.0f);   // below 10 % the curve bends too much for a straight line
}

/** What the frequency of the low passes is over the cutoff, from 20 % of the cutoff knob on in steps of 5 %. */
float sallenTuning (float hz) noexcept
{
    static constexpr float t[15] = { 1.026f, 0.948f, 0.905f, 0.941f, 0.987f, 1.0135f, 1.0068f, 0.9735f, 0.9575f, 0.978f, 1.0258f, 1.0606f, 1.041f, 0.970f, 0.934f };
    return between (t, std::max (0.0f, std::min ((std::log2 (hz / kStageCutoffMinHz) / 11.4f - 0.2f) * 20.0f, 14.0f)));
}

template <class V, class L> V load (const L& a) noexcept { return V::set (a.v[0], a.v[1]); }
template <class V, class L> void store (L& a, V x) noexcept { a.v[0] = x.get (0); a.v[1] = x.get (1); }
inline ScalarLanes loadPair (const float* p, ScalarLanes) noexcept { return { { p[0], p[1] } }; }
inline void storePair (float* p, ScalarLanes x) noexcept { p[0] = x.v[0]; p[1] = x.v[1]; }
#if SYNTHYBOY_FILTER_NEON
inline NeonLanes loadPair (const float* p, NeonLanes) noexcept { return { vld1_f32 (p) }; }
inline void storePair (float* p, NeonLanes x) noexcept { vst1_f32 (p, x.v); }
#endif
inline bool sameBits (float a, float b) noexcept
{
    uint32_t ua, ub;
    std::memcpy (&ua, &a, sizeof (ua));
    std::memcpy (&ub, &b, sizeof (ub));
    return ua == ub;
}
inline bool sameParams (const StageFilterParams& a, const StageFilterParams& b) noexcept
{
    return sameBits (a.cutoffHz[0], b.cutoffHz[0]) && sameBits (a.cutoffHz[1], b.cutoffHz[1])
        && sameBits (a.resonance, b.resonance) && sameBits (a.var, b.var)
        && sameBits (a.drive, b.drive) && sameBits (a.mix, b.mix)
        && a.clean == b.clean && sameBits (a.x, b.x) && sameBits (a.y, b.y);
}

template <class V> struct Lanes2 { V a, b; };                                   // the two states of a section
template <class V> struct DiffusorTerms { V step, kg, inv, twoK; };             // g, k + g, 1 / (1 + g (g + k)), 2 k

/** G equal all-pass sections of the Diffusor over the m ticks of y, in place. Section j is one tick behind section j - 1, so the G sections of a round need no result of each other and the
    core runs them side by side; every section still takes its ticks in order, so the samples are those of the chain run tick by tick. The coefficients are those of sample u >> shift of tick u
    (Moving), else the first ones. */
template <int G, bool Moving, class V>
void diffusorSections (V* y, int m, Lanes2<V>* state, const DiffusorTerms<V>* c, int shift) noexcept
{
    V a[G], b[G];
    for (int j = 0; j < G; ++j) { a[j] = state[j].a; b[j] = state[j].b; }
    const DiffusorTerms<V> first = c[0];
    auto section = [&] (int j, int u, V x) noexcept
    {
        const DiffusorTerms<V>& k = Moving ? c[u >> shift] : first;
        const V high = (x - k.kg * a[j] - b[j]) * k.inv, d1 = k.step * high, band = d1 + a[j];
        a[j] = band + d1;
        const V d2 = k.step * band;
        b[j] = b[j] + d2 + d2;
        return V (x - k.twoK * band);
    };
    V wait[G] {};   // the output of section j - 1 that section j takes in the next round
    auto round = [&] (int t, int from, int to) noexcept
    {
        for (int j = to; j >= from; --j)   // from the last section back: wait[j + 1] is free again before it is written
        {
            const V out = section (j, t - j, j == 0 ? y[t] : wait[j]);
            if (j == G - 1)
                y[t - j] = out;
            else
                wait[j + 1] = out;
        }
    };
    int t = 0;
    for (; t < G - 1 && t < m; ++t)
        round (t, 0, t);
    for (; t < m; ++t)
        round (t, 0, G - 1);
    for (; t < m + G - 1; ++t)
        round (t, t - m + 1, std::min (t, G - 1));
    for (int j = 0; j < G; ++j) { state[j].a = a[j]; state[j].b = b[j]; }
}

template <bool Moving, class V>
void diffusorChain (V* y, int m, Lanes2<V>* state, int sections, const DiffusorTerms<V>* c, int shift) noexcept
{
    int i = 0;
    for (; i + 4 <= sections; i += 4)
        diffusorSections<4, Moving> (y, m, state + i, c, shift);
    if (sections - i == 3)
        diffusorSections<3, Moving> (y, m, state + i, c, shift);
    else if (sections - i == 2)
        diffusorSections<2, Moving> (y, m, state + i, c, shift);
    else if (sections - i == 1)
        diffusorSections<1, Moving> (y, m, state + i, c, shift);
}

/** The value written `d` ticks ago (the next write is at `w`) on both sides, silence where nothing was written since the reset (`filled` ticks ago at most). */
template <class V>
V delayed (const float* memory, int frames, int w, int left, int right, int filled) noexcept
{
    int p = w - left;
    p += p < 0 ? frames : 0;
    if (left == right)
        return left <= filled ? loadPair (&memory[2 * p], V {}) : V::all (0.0f);
    int q = w - right;
    q += q < 0 ? frames : 0;
    return V::set (left <= filled ? memory[2 * p] : 0.0f, right <= filled ? memory[2 * q + 1] : 0.0f);
}

/** G feedback combs side by side over the m ticks of a block: each reads its line, adds to `sum`, damps and writes. Held: the read place walks with the write, else `read` (comb, tick, write
    place) gives the value. */
template <class V, int G>
struct CombSide { float* memory[G]; int frames[G], write[G], read[G]; V damp[G], low[G]; };

template <bool Held, class V, int G, class Read>
void combSide (CombSide<V, G>& side, V* sum, const V* fed, int m, int shift, const V* back, const V* damping, V body, V bodyPart, Read&& read) noexcept
{
    float* memory[G];
    int frames[G], w[G], r[G];
    V damp[G], low[G];
    for (int j = 0; j < G; ++j) { memory[j] = side.memory[j]; frames[j] = side.frames[j]; w[j] = side.write[j]; r[j] = side.read[j]; damp[j] = side.damp[j]; low[j] = side.low[j]; }
    int t = 0;
#if SYNTHYBOY_FILTER_NEON
    if constexpr (std::is_same_v<V, NeonLanes>)
    {
        // two combs in one register
        static_assert (G % 2 == 0);
        constexpr int H = G / 2;
        float32x4_t damps[H], lows[H];
        for (int h = 0; h < H; ++h) { damps[h] = vcombine_f32 (damp[2 * h].v, damp[2 * h + 1].v); lows[h] = vcombine_f32 (low[2 * h].v, low[2 * h + 1].v); }
        const float32x4_t slow = vcombine_f32 (body.v, body.v), less = vcombine_f32 (bodyPart.v, bodyPart.v);
        for (; t < m; ++t)
        {
            const float32x2_t x2 = fed[t].v, feed2 = back[t >> shift].v, share2 = damping[t >> shift].v;
            const float32x4_t x = vcombine_f32 (x2, x2), feed = vcombine_f32 (feed2, feed2), share = vcombine_f32 (share2, share2);
            float32x2_t all = sum[t].v;
            for (int h = 0; h < H; ++h)
            {
                float32x2_t part[2];
                for (int k = 0; k < 2; ++k)
                {
                    const int j = 2 * h + k;
                    if constexpr (Held)
                    {
                        part[k] = vld1_f32 (&memory[j][2 * r[j]]);
                        r[j] = r[j] + 1 == frames[j] ? 0 : r[j] + 1;
                    }
                    else
                        part[k] = read (j, t, w[j]).v;
                    all = vadd_f32 (all, part[k]);
                }
                const float32x4_t out = vcombine_f32 (part[0], part[1]), old = damps[h];
                lows[h] = neon::madd (lows[h], slow, vsubq_f32 (old, lows[h]));
                damps[h] = neon::madd (out, share, vsubq_f32 (neon::msub (old, less, lows[h]), out));
                const float32x4_t in = sanitizedLanes (neon::madd (x, feed, damps[h]));
                vst1_f32 (&memory[2 * h][2 * w[2 * h]], vget_low_f32 (in));
                vst1_f32 (&memory[2 * h + 1][2 * w[2 * h + 1]], vget_high_f32 (in));
                for (int j = 2 * h; j < 2 * h + 2; ++j)
                    w[j] = w[j] + 1 == frames[j] ? 0 : w[j] + 1;
            }
            sum[t].v = all;
        }
        for (int h = 0; h < H; ++h)
        {
            damp[2 * h].v = vget_low_f32 (damps[h]); damp[2 * h + 1].v = vget_high_f32 (damps[h]);
            low[2 * h].v = vget_low_f32 (lows[h]); low[2 * h + 1].v = vget_high_f32 (lows[h]);
        }
    }
#endif
    for (; t < m; ++t)
    {
        const V x = fed[t], feed = back[t >> shift], share = damping[t >> shift];
        V all = sum[t];
        for (int j = 0; j < G; ++j)
        {
            V out;
            if constexpr (Held)
            {
                out = loadPair (&memory[j][2 * r[j]], V {});
                r[j] = r[j] + 1 == frames[j] ? 0 : r[j] + 1;
            }
            else
                out = read (j, t, w[j]);
            const V old = damp[j];
            all = all + out;
            low[j] = low[j] + body * (old - low[j]);
            damp[j] = out + share * (old - bodyPart * low[j] - out);
            storePair (&memory[j][2 * w[j]], V::sanitized (x + feed * damp[j]));
            w[j] = w[j] + 1 == frames[j] ? 0 : w[j] + 1;
        }
        sum[t] = all;
    }
    for (int j = 0; j < G; ++j) { side.write[j] = w[j]; side.damp[j] = damp[j]; side.low[j] = low[j]; }
}

constexpr int kLongest = 8192;   // at the doubled rate; half as much at the rate of the host
/** A delay above the longest starts again at the short end (cutoffs below 14 Hz). */
int folded (int ticks, int longest) noexcept { return ticks > longest ? ticks - longest : ticks; }
/** The delays of the lines `first` .. `last` (whole groups of four) at the period, `most` at most. */
void lengthsOf (int first, int last, float period, int longest, const int* most, int* ticks) noexcept
{
#if SYNTHYBOY_FILTER_NEON
    const float32x4_t scaled = vdupq_n_f32 (kLengthScale * period + kLengthMore), round = vdupq_n_f32 (kLengthRound);
    const int32x4_t top = vdupq_n_s32 (longest);
    for (int i = first; i < last; i += 4)
    {
        const int32x4_t t = vcvtq_s32_f32 (neon::madd (round, vld1q_f32 (kLength + i), scaled));
        const int32x4_t folds = vsubq_s32 (t, vandq_s32 (vreinterpretq_s32_u32 (vcgtq_s32 (t, top)), top));
        vst1q_s32 (ticks + i, vminq_s32 (vmaxq_s32 (folds, vdupq_n_s32 (1)), vld1q_s32 (most + i)));
    }
#else
    for (int i = first; i < last; ++i)
        ticks[i] = std::min (most[i], std::max (1, folded (static_cast<int> (kLength[i] * (kLengthScale * period + kLengthMore) + kLengthRound), longest)));
#endif
}
} // namespace

bool SpaceFilter::covers (int type) noexcept
{
    using FT = FilterType;
    const auto t = static_cast<FT> (type);
    return t == FT::Combs || t == FT::Reverb || t == FT::Allpasses || t == FT::Comb2 || t == FT::Diffusor || t == FT::PZSVF || t == FT::FormantI || t == FT::FormantII
        || t == FT::FormantIII || t == FT::RingMod || t == FT::RingModX2 || t == FT::SampHold || t == FT::SampHoldMinus
        || t == FT::DistComb1LP || t == FT::DistComb1BP || t == FT::DistComb2LP || t == FT::DistComb2BP || t == FT::FrenchLP || t == FT::ScreamLP || t == FT::ScreamBP || t == FT::K35;
}

bool SpaceFilter::needsDelay (int type) noexcept
{
    using FT = FilterType;
    const auto t = static_cast<FT> (type);
    return t == FT::Combs || t == FT::Reverb || t == FT::Allpasses || t == FT::Comb2 || t == FT::FrenchLP
        || t == FT::DistComb1LP || t == FT::DistComb1BP || t == FT::DistComb2LP || t == FT::DistComb2BP;
}

void SpaceFilter::prepare (double sampleRate, bool doubleRate) noexcept
{
    doubled_ = doubleRate && sampleRate < 64000.0;
    rate_ = static_cast<float> (sampleRate * (doubled_ ? 2.0 : 1.0));
    bodyA_ = 1.0f - std::exp (-2.0f * kPi * kBodyHz / rate_);
    effect_ = !doubleRate;
    lowCutA_ = 1.0f - std::exp (-2.0f * kPi * kLowCutHz * (effect_ ? kEffectLowCut : 1.0f) / rate_);
    for (int i = 0; i < 2; ++i)
        distA_[i] = 1.0f - std::exp (-2.0f * kPi * kDistHz[i] * (effect_ ? kEffectLowCut : 1.0f) / rate_);
    const float low = std::tan (kPi * kScreamLowHz * (effect_ ? kEffectLowCut : 1.0f) / rate_);
    screamLow_ = low / (1.0f + low);
    sallenLate_ = std::max (0.0f, 0.5f - rate_ / 192000.0f);
    memory_ = nullptr;
    floats_ = 0;
    type_ = -1;
    layOut();
    reset();
}

void SpaceFilter::attach (float* memory, size_t floats) noexcept
{
    memory_ = memory;
    floats_ = memory != nullptr ? floats : 0;
    layOut();
    filled_ = 0;
}

/** Shares the memory between the lines of the type, in proportion to their longest delays. */
void SpaceFilter::layOut() noexcept
{
    for (auto& l : lines_)
        l = Line {};
    if (memory_ == nullptr || type_ < 0 || ! needsDelay (type_))
        return;
    const int first = kind_ == sAllpasses ? kCombs : 0, last = kind_ == sCombs ? kCombs : kind_ == sComb2 || kind_ == sFrench ? 1 : isDist (kind_) ? 2 : kLines;
    const float longest = rate_ / kStageCutoffMinHz;
    auto need = [&] (int i) noexcept { return kind_ == sComb2 ? 2.0f * longest + 8.0f : isDist (kind_) || kind_ == sFrench ? static_cast<float> (kLongest + 1) : static_cast<float> (std::min (static_cast<int> (kLength[i] * kLengthScale * longest) + 8, kLongest + 1)); };
    float all = 0.0f;
    for (int i = first; i < last; ++i)
        all += need (i);
    const float share = std::min (1.0f, static_cast<float> (floats_ / 2) / all);
    float* at = memory_;
    for (int i = first; i < last; ++i)
    {
        lines_[i].memory = at;
        lines_[i].frames = static_cast<int> (need (i) * share);
        at += 2 * lines_[i].frames;
    }
}

void SpaceFilter::reset() noexcept
{
    for (auto& x : damp_) x = Lanes {};
    for (auto& x : low_) x = Lanes {};
    for (auto& x : a_) x = Lanes {};
    for (auto& x : b_) x = Lanes {};
    hb_ = HalfBand {};
    filled_ = 0;   // what was not written since is read as silence
    awake_ = hold_ = 0;
    phase_[0] = phase_[1] = kind_ == sHold ? 1.0f : kRingPhase;   // the first value is held at once
    phase2_[0] = phase2_[1] = kRingPhase;
    swing_[0] = swing_[1] = swing2_[0] = swing2_[1] = kRingStart;
    held_[0] = held_[1] = 0.0f;
    wait_ = effect_ ? 0 : static_cast<int> ((kind_ == sHold ? kHoldWaitSeconds : kRingWaitSeconds) * rate_ + 0.5f);
    haveBands_ = false;
    setValid_ = false;
    followed_ = false;
    snap();
}

void SpaceFilter::snap() noexcept
{
    std::copy (std::begin (target_), std::end (target_), std::begin (cur_));
    left_ = 0;
}

/** The coefficients that follow the cutoff. */
void SpaceFilter::frequencyCoefs (float hz, float* c) const noexcept
{
    const float f = std::max (kStageCutoffMinHz, std::min (hz, kStageCutoffMaxHz));
    if (kind_ == sFormant || kind_ == sRing || kind_ == sRing2 || kind_ == sHold || kind_ == sPoleZero)
    {
        auto ring = [&] (float hz) noexcept { return hz / ((kRingPeriod + hz * kRingPeriodMore) * rate_); };
        auto level = [] (float hz) noexcept { const float x = hz * (1.0f / 96000.0f); return kRingGain / (1.0f + x * (kRingLoss[0] + x * kRingLoss[1])); };
        c[cStep] = kind_ == sRing || kind_ == sRing2 ? ring (f) : kind_ == sHold ? 2.0f * f / rate_ : f;
        if (kind_ == sRing || kind_ == sRing2)
            c[cLevel] = level (f);
        if (kind_ == sRing2)
        {
            const float second = std::min (f * std::exp2 (kRing2Octaves * (var_ - 0.5f)), kRing2MaxStep * rate_);
            c[cSecond] = ring (second);
            c[cSecondLevel] = 0.5f * level (second);
        }
        return;
    }
    if (isDist (kind_))   // the output filter takes two steps per tick
    {
        if (kind_ == sDist2)
            c[cDamp] = std::min (12.0f * std::log2 (f / kStageCutoffMinHz) / kDistNotes, 2.0f * kDistStable / (c[cBack] + kDistStable));   // the loop gain at the top is back step / (2 - step)
        const float most = 1.567f - 0.4185f * c[cDamping];   // held below the step at which it would grow by itself (measured; only reached at the rate of the host)
        c[cStep] = std::min (2.0f * std::sin (kPi * std::min (f, 0.45f * rate_) / (static_cast<float> (kDistSteps) * rate_)), most);
        return;
    }
    if (kind_ == sFrench)
    {
        const float hz = std::min (f, kFrenchTop * rate_), g = 2.0f * std::sin (0.5f * kPi * hz / rate_);
        c[cStep] = g;
        c[cPeriod] = kFrenchTicks + kFrenchDelay * rate_ / hz;
        c[cInv] = std::max (4.0f - 2.5f * g, 2.8284f - 1.5f * g);   // the largest damping at this step, as in stage_filter.cpp
        return;
    }
    if (kind_ == sScream)
    {
        const float g = 2.0f * std::sin (0.5f * kPi * f / rate_);
        c[cStep] = g;
        c[cInv] = std::max (4.0f - 2.5f * g, 2.8284f - 1.5f * g);   // as above
        return;
    }
    if (kind_ == sSallen)
    {
        const float hz = std::min (f, effect_ ? kSallenTopEffect : kSallenTopHz), g = std::tan (kPi * hz / rate_) * sallenTuning (hz);
        c[cStep] = 2.0f * g / (1.0f + g);
        c[cLevel] = f / (f + kSallenLowHz);
        c[cSecond] = c[cDamping] * (1.0f - 0.5f * c[cStep]);
        return;
    }
    if (kind_ != sDiffusor)
    {
        c[cPeriod] = std::min (rate_ / f, std::floor (rate_ / kStageCutoffMinHz));
        return;
    }
    // the knob of the Diffusor is a little wider than the common one
    const float st = -0.3763f + 12.11042f * std::log2 (f / kStageCutoffMinHz);
    const float g = std::tan (kPi * std::min (kStageCutoffMinHz * std::exp2 (st * (1.0f / 12.0f)), 0.45f * rate_) / rate_);
    c[cStep] = g;
    c[cInv] = 1.0f / (1.0f + g * (g + c[cDamping]));
}

/** The band passes of the vowel at the cutoff `hz`. */
void SpaceFilter::formantBands (float hz, Band* b) const noexcept
{
    const bool sung = type_ == static_cast<int> (FilterType::FormantI), open = type_ == static_cast<int> (FilterType::FormantIII);
    const int vowels = sung ? 5 : 6, voices = sung ? 5 : 4;
    const float note = 12.0f * std::log2 (std::max (hz, kStageCutoffMinHz) / kStageCutoffMinHz);
    const float x = std::min (note / (sung ? 32.0f : 25.6f), static_cast<float> (vowels - 1)), y = var_ * static_cast<float> (voices - 1);
    const int i = std::min (static_cast<int> (x), vowels - 2), j = std::min (static_cast<int> (y), voices - 2);
    const float fx = x - static_cast<float> (i), fy = y - static_cast<float> (j), narrow = 2.0f / (1.0f + 2.0f * resonance_);
    auto between = [&] (auto&& at) noexcept
    {
        const float a = at (j, i) + fx * (at (j, i + 1) - at (j, i)), c = at (j + 1, i) + fx * (at (j + 1, i + 1) - at (j + 1, i));
        return a + fy * (c - a);
    };
    for (int n = 0; n < sections_; ++n)
    {
        const float f = open ? (kOpen[i][n] + fx * (kOpen[i + 1][n] - kOpen[i][n])) * (kOpenLow + (1.0f - kOpenLow) * var_)
                      : sung ? between ([&] (int v, int w) noexcept { return kSung[v][w][n].hz; }) : between ([&] (int v, int w) noexcept { return kSpoken[v][w][n]; });
        const float width = narrow * (sung ? between ([&] (int v, int w) noexcept { return kSung[v][w][n].width; }) : open ? kOpenWidth[n] : kSpokenWidth[n]);
        const float k = width / f, g = std::tan (kPi * f / rate_);
        b[n].g = g;
        b[n].kg = k + g;
        b[n].inv = 1.0f / (1.0f + g * (g + k));
        b[n].out = k;
    }
}

void SpaceFilter::draw (const PoleZeroGraphs* graphs) noexcept
{
    const uint64_t serial = graphs != nullptr ? graphs->serial : 0;
    if (serial == graphs_.serial)
        return;
    graphs_ = serial != 0 ? *graphs : PoleZeroGraphs {};
    haveBands_ = false;
    if (kind_ == sPoleZero)
    {
        type_ = -1;   // the sections change place: set () starts again
        setValid_ = false;
    }
}

/** The drawn sections in use at the cutoff `hz`. */
void SpaceFilter::drawnSections (float hz, Section* s) const noexcept
{
    static const float octaves = std::log2 (kStageCutoffMaxHz / kStageCutoffMinHz);
    const double knob = std::log2 (std::max (hz, kStageCutoffMinHz) / kStageCutoffMinHz) / octaves;
    for (int i = 0; i < sections_; ++i)
    {
        const PoleZeroCoefs c = poleZeroSection (graphs_, used_[i], weight_, knob, resonance_, rate_);
        s[i].g = static_cast<float> (c.g);
        s[i].kg = static_cast<float> (c.k + c.g);
        s[i].inv = static_cast<float> (1.0 / (1.0 + c.g * (c.g + c.k)));
        s[i].high = static_cast<float> (c.high);
        s[i].band = static_cast<float> (c.band);
        s[i].low = static_cast<float> (c.low);
    }
}

void SpaceFilter::set (int type, const StageFilterParams& p, int rampSamples) noexcept
{
    if (setValid_ && type == type_ && left_ == 0 && ! followed_ && sameParams (p, set_))
        return;
    using FT = FilterType;
    const auto t = static_cast<FT> (type);
    if (type != type_)
    {
        type_ = type;
        kind_ = t == FT::Combs ? sCombs : t == FT::Reverb ? sReverb : t == FT::Allpasses ? sAllpasses : t == FT::Comb2 ? sComb2
              : t == FT::PZSVF ? sPoleZero : t == FT::RingMod ? sRing : t == FT::RingModX2 ? sRing2 : t == FT::SampHold || t == FT::SampHoldMinus ? sHold
              : t == FT::DistComb1LP || t == FT::DistComb1BP ? sDist1 : t == FT::DistComb2LP || t == FT::DistComb2BP ? sDist2
              : t == FT::FrenchLP ? sFrench : t == FT::ScreamLP || t == FT::ScreamBP ? sScream : t == FT::K35 ? sSallen
              : t == FT::FormantI || t == FT::FormantII || t == FT::FormantIII ? sFormant : sDiffusor;
        bandOut_ = t == FT::DistComb1BP || t == FT::DistComb2BP || t == FT::ScreamBP;
        std::fill (std::begin (target_), std::end (target_), Lanes {});
        layOut();
        reset();
        rampSamples = 0;
    }
    set_ = p;
    setValid_ = true;
    followed_ = false;
    const float r = std::max (0.0f, std::min (p.resonance, 1.0f)), v = std::max (0.0f, std::min (p.var, 1.0f)), mix = std::max (0.0f, std::min (p.mix, 1.0f));
    const float knee = kStageDriveKnee * (p.clean ? kStageCleanScale : 1.0f), out = 1.0f / knee;
    resonance_ = r;
    var_ = v;
    if (kind_ == sFormant)
        sections_ = t == FT::FormantI ? 5 : t == FT::FormantII ? 3 : 4;
    if (kind_ == sScream)
        sections_ = 4;   // the state: a_ all pass, all pass, high pass, low pass; b_ the last output of the loop, the last input of the filter, its band pass
    if (kind_ == sSallen)
        sections_ = 4;   // the state: a_ the two low passes, the high passes of the output and of the input; b_ the last two outputs, the last two inputs
    if (kind_ == sPoleZero)
    {
        poleZeroWeights (p.x, p.y, weight_);
        sections_ = 0;
        for (int i = 0; i < PoleZeroGraph::kSections; ++i)
            for (const PoleZeroGraph& g : graphs_.graph)
                if (g.section[i].kind != PoleZeroKind::off)
                {
                    used_[sections_++] = i;
                    break;
                }
    }
    if (kind_ == sDiffusor)
    {
        const int sections = 1 + static_cast<int> (63.0f * v);
        for (int i = sections_; i < sections; ++i)
            a_[i] = b_[i] = Lanes {};
        sections_ = sections;
    }
    for (int c = 0; c < 2; ++c)
    {
        float k[cCount] = {};
        k[cDrive] = (stageDriveGain (p.drive) + (kind_ == sFormant ? kFormantDirect : 0.0f)) * knee;
        k[cDry] = out * (1.0f - mix);
        k[cWet] = out * mix;
        k[cBack] = kFeedback * r;
        k[cDamp] = v;
        if (kind_ == sCombs || kind_ == sReverb)
            k[cWet] *= 0.25f;
        else if (kind_ == sComb2)
        {
            k[cIn] = out * (1.0f - 0.5f * mix) / (1.0f + r);   // the whole output is divided by 1 + r, the dry part of the mix too
            k[cDry] = 0.0f;
            k[cWet] = out * mix * 0.5f * r;
            k[cSecond] = 1.0f + std::min (rate_ / (kSecondHz * std::exp2 (kSecondOctaves * v)), std::floor (rate_ / kSecondHz));
        }
        else if (kind_ == sPoleZero)
        {
            k[cDrive] *= poleZeroGain (graphs_, weight_);
            k[cDry] = 1.0f - mix;
        }
        else if (kind_ == sHold)
        {
            const float u = 1.0f - r;
            k[cBack] = std::exp2 (-(kHoldBits[0] + u * (kHoldBits[1] + u * kHoldBits[2])));
            if (t == FT::SampHoldMinus)   // the input minus what is held
            {
                k[cWet] = -k[cWet];
                k[cDry] = out;
            }
        }
        else if (isDist (kind_))
        {
            const int second = kind_ == sDist2 ? 1 : 0;
            const float drive = std::max (0.0f, std::min (p.drive, 1.0f));
            k[cDrive] = knee;
            k[cIn] = kDistGain[second] + kDistMore[second] * drive * drive;
            k[cBack] = second != 0 ? 1.0f - kFeedback * r : kFeedback * r;
            k[cSecond] = 1.5f + std::min (rate_ / (kSecondHz * std::exp2 (kSecondOctaves * v)), std::floor (rate_ / kSecondHz));
            k[cDamping] = 2.0f - 2.0f * std::sqrt (std::sqrt (0.148f * r));
        }
        else if (kind_ == sFrench)
        {
            const float drive = stageDriveGain (p.drive);   // in front of the loop and in it
            k[cDrive] = knee * kFrenchHot;
            k[cWet] = out * mix / kFrenchHot;
            k[cDry] = out * (1.0f - mix) / kFrenchHot * drive;
            k[cIn] = kFrenchGain * drive * drive;
            k[cBack] = drive * std::max (v, kFrenchLeast);
            k[cDamping] = 2.0f - 2.0f * std::sqrt (std::sqrt (r));
            k[cSecond] = kStageBandDamping / (kStageDriveKnee * kStageDriveKnee);
        }
        else if (kind_ == sScream)
        {
            const float left = 1.0f - std::max (0.0f, std::min (p.drive, 1.0f)), a = 1.0f + kScreamDrive * (1.0f - left * left * left);
            const float t = std::tan (kPi * kStageCutoffMinHz * std::exp2 ((kScreamNote + kScreamNotes * v) * (1.0f / 12.0f)) / rate_);
            const float gain = kScreamGain[bandOut_ ? 1 : 0], scale = p.clean ? kStageCleanScale : 1.0f, limit = kScreamLimit / scale;
            k[cIn] = a / limit;   // the loop runs in units of its limit
            k[cBack] = kScreamLoop * a * a * gain;
            k[cDrive] = -kScreamMore[bandOut_ ? 1 : 0] * scale;   // of the level that lifts the gain
            k[cWet] = 0.5f * mix * limit * gain;   // the mean of the two steps of the filter
            k[cDry] = 1.0f - mix;
            k[cSecond] = t / (1.0f + t);
            k[cDamping] = 2.0f - 2.0f * std::sqrt (std::sqrt (0.5f * r));   // half the resonance of the other types
        }
        else if (kind_ == sSallen)
        {
            const float scale = p.clean ? kStageCleanScale : 1.0f, limit = kSallenLimit / scale;
            k[cDrive] = stageDriveGain (p.drive) / limit;   // the loop runs in units of its limit
            k[cWet] = kSallenGain * limit * mix;
            k[cIn] = 1.0f - v;   // the input of the low passes ...
            k[cBack] = v;        // ... and what passes them by, high passed
            k[cDry] = 1.0f - mix;
            k[cDamping] = sallenLoop (r);
        }
        else if (kind_ == sDiffusor)
            k[cDamping] = 32.0f * std::exp2 (-9.0f * r);
        frequencyCoefs (p.cutoffHz[c], k);
        for (int i = 0; i < cCount; ++i)
            target_[i].v[c] = k[i];
    }
    bool moves = false;
    for (int i = 0; i < cCount; ++i)
        for (int c = 0; c < 2; ++c)
            moves = moves || cur_[i].v[c] != target_[i].v[c];
    if (rampSamples <= 0 || ! moves)
    {
        snap();
        return;
    }
    left_ = rampSamples;
    const float inv = 1.0f / static_cast<float> (rampSamples);
    for (int i = 0; i < cCount; ++i)
        for (int c = 0; c < 2; ++c)
            inc_[i].v[c] = (target_[i].v[c] - cur_[i].v[c]) * inv;
}

template <class V, int K>
void SpaceFilter::loop (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    constexpr bool lines = K == sComb2 || K == sFrench || isDist (K);
    V c[cCount];
    for (int i = 0; i < cCount; ++i)
        c[i] = load<V> (cur_[i]);
    HalfBandUp<V> up;
    HalfBandDown<V> down;
    for (int i = 0; i < 3; ++i) { up.p0[i] = load<V> (hb_.up0[i]); down.p0[i] = load<V> (hb_.down0[i]); }
    for (int i = 0; i < 2; ++i) { up.p1[i] = load<V> (hb_.up1[i]); down.p1[i] = load<V> (hb_.down1[i]); }
    down.previousOdd = load<V> (hb_.previousOdd);
    [[maybe_unused]] const V third = V::all (1.0f / 3.0f), lowCut = V::all (lowCutA_);
    const bool doubled = doubled_;
    const int sections = sections_;
    int filled = filled_;
    V damp[kLines], low[kLines], sa[kSections], sb[kSections];
    if constexpr (! lines)
        for (int i = 0; i < sections; ++i) { sa[i] = load<V> (a_[i]); sb[i] = load<V> (b_[i]); }
    else
        for (int i = 0; i < kLines; ++i) { damp[i] = load<V> (damp_[i]); low[i] = load<V> (low_[i]); }

    // the delays of each side in whole samples; the Comb 2 has two with a fraction
    int d[kLines][2] = {}, whole[2][2] = {};
    V part[2][4];   // the weights of the cubic interpolation
    [[maybe_unused]] const int longest = doubled_ ? kLongest : kLongest / 2;
    auto place = [&]() noexcept
    {
        if constexpr (K == sComb2)
        {
            const float most = static_cast<float> (lines_[0].frames - 4);
            float w[2][4][2];
            for (int s = 0; s < 2; ++s)
            {
                const float t[2] = { c[cPeriod].get (s), c[cPeriod].get (s) + c[cSecond].get (s) };
                for (int j = 0; j < 2; ++j)
                {
                    const float x = std::max (2.0f, std::min (t[j], most));
                    whole[j][s] = static_cast<int> (x);
                    const float f = x - static_cast<float> (whole[j][s]), f2 = f * f, f3 = f2 * f;
                    w[j][0][s] = 0.5f * (2.0f * f2 - f - f3);
                    w[j][1][s] = 0.5f * (2.0f - 5.0f * f2 + 3.0f * f3);
                    w[j][2][s] = 0.5f * (f + 4.0f * f2 - 3.0f * f3);
                    w[j][3][s] = 0.5f * (f3 - f2);
                }
            }
            for (int j = 0; j < 2; ++j)
                for (int k = 0; k < 4; ++k)
                    part[j][k] = V::set (w[j][k][0], w[j][k][1]);
        }
        else if constexpr (isDist (K))
            for (int s = 0; s < 2; ++s)
            {
                const int whole = static_cast<int> (c[cSecond].get (s));
                d[0][s] = d[1][s] = std::max (1, std::min (folded (whole, longest), lines_[0].frames - 1));
            }
        else if constexpr (K == sFrench)
            for (int s = 0; s < 2; ++s)
                d[0][s] = std::max (1, std::min (static_cast<int> (c[cPeriod].get (s)), lines_[0].frames - 1));
    };
    // the band passes at the start and the end of the block, a straight line between
    V band[5][4], bandInc[5][4];
    bool turning = false; // a section that moves works its inverse out per tick: between two ends it is no straight line
    if constexpr (K == sFormant)
    {
        const int ahead = std::min (n, std::max (left_, 0));
        Band end[5][2];
        for (int s = 0; s < 2; ++s)
        {
            Band b[5];
            const float* cut = s == 0 ? cutL : cutR;
            formantBands (cut != nullptr ? cut[n - 1] : c[cStep].get (s) + inc_[cStep].v[s] * static_cast<float> (ahead), b);
            for (int i = 0; i < sections; ++i)
                end[i][s] = b[i];
        }
        const float inv = 1.0f / static_cast<float> (doubled ? 2 * n : n);
        for (int i = 0; i < sections; ++i)
        {
            const Band (&b)[2] = haveBands_ ? bands_[i] : end[i];
            const V from[4] = { V::set (b[0].g, b[1].g), V::set (b[0].kg, b[1].kg), V::set (b[0].inv, b[1].inv), V::set (b[0].out, b[1].out) };
            const V to[4] = { V::set (end[i][0].g, end[i][1].g), V::set (end[i][0].kg, end[i][1].kg), V::set (end[i][0].inv, end[i][1].inv), V::set (end[i][0].out, end[i][1].out) };
            for (int j = 0; j < 4; ++j)
            {
                band[i][j] = from[j];
                bandInc[i][j] = (to[j] - from[j]) * V::all (inv);
            }
            turning = turning || b[0].g != end[i][0].g || b[1].g != end[i][1].g || b[0].kg != end[i][0].kg || b[1].kg != end[i][1].kg
                      || b[0].out != end[i][0].out || b[1].out != end[i][1].out;
            bands_[i][0] = end[i][0];
            bands_[i][1] = end[i][1];
        }
        haveBands_ = true;
    }
    // the drawn sections in the same way
    V drawn[PoleZeroGraph::kSections][6], drawnInc[PoleZeroGraph::kSections][6];
    if constexpr (K == sPoleZero)
    {
        const int ahead = std::min (n, std::max (left_, 0));
        Section end[2][PoleZeroGraph::kSections];
        float hz[2];
        for (int s = 0; s < 2; ++s)
        {
            const float* cut = s == 0 ? cutL : cutR;
            hz[s] = cut != nullptr ? cut[n - 1] : c[cStep].get (s) + inc_[cStep].v[s] * static_cast<float> (ahead);
        }
        drawnSections (hz[0], end[0]);
        if (hz[1] != hz[0])
            drawnSections (hz[1], end[1]);
        else
            std::copy (std::begin (end[0]), std::end (end[0]), std::begin (end[1]));
        const V inv = V::all (1.0f / static_cast<float> (doubled ? 2 * n : n));
        constexpr float Section::* fields[6] = { &Section::g, &Section::kg, &Section::inv, &Section::high, &Section::band, &Section::low };
        for (int i = 0; i < sections; ++i)
        {
            for (int j = 0; j < 6; ++j)
            {
                const V to = V::set (end[0][i].*fields[j], end[1][i].*fields[j]);
                drawn[i][j] = haveBands_ ? V::set (drawn_[i][0].*fields[j], drawn_[i][1].*fields[j]) : to;
                drawnInc[i][j] = (to - drawn[i][j]) * inv;
                turning = turning || drawn[i][j].get (0) != to.get (0) || drawn[i][j].get (1) != to.get (1);
            }
            drawn_[i][0] = end[0][i];
            drawn_[i][1] = end[1][i];
        }
        haveBands_ = true;
    }
    float phase[2] = { phase_[0], phase_[1] }, swing[2] = { swing_[0], swing_[1] }, phase2[2] = { phase2_[0], phase2_[1] }, swing2[2] = { swing2_[0], swing2_[1] };
    float held[2] = { held_[0], held_[1] };
    int wait = wait_;
    bool running = true;   // the carrier of the Ring Mod
    auto write = [&] (int i, V x) noexcept
    {
        Line& l = lines_[i];
        x = V::sanitized (x);
        storePair (&l.memory[2 * l.write], x);
        l.write = l.write + 1 == l.frames ? 0 : l.write + 1;
    };
    const int lows = K == sDist2 && ! bandOut_ ? 1 : 0;   // of the Dist.Combs
    const V distA = V::all (distA_[lows]), lowLoop = V::all (kDistLowLoop[lows]), lowAround = V::all (lows != 0 ? kDistLowAround : 0.0f);
    const bool bandOut = bandOut_;
    const V screamLow = V::all (screamLow_);
    auto carrier = [] (float step, float level, float& at, float& grown) noexcept
    {
        at += step;
        at -= at >= 1.0f ? 1.0f : 0.0f;
        const float s = level * std::sin (2.0f * kPi * at);
        if (grown >= kRingGrown)
            return s;
        grown *= std::exp (kRingGrowth * step);
        return s * grown / std::sqrt (1.0f + grown * grown);
    };

    int left = left_;
    V inc[cCount];
    if (left > 0)
        for (int i = 0; i < cCount; ++i)
            inc[i] = load<V> (inc_[i]);
    place();

    auto runSamples = [&] (auto allFilledTag, auto sameDelayTag) noexcept
    {
        constexpr bool kAllFilled = decltype (allFilledTag)::value;
        constexpr bool kSameDelay = decltype (sameDelayTag)::value;
        auto at = [&] (const Line& l, int s, int age) noexcept   // the value written `age` ticks ago
        {
            if constexpr (! kAllFilled)
                if (age > filled)
                    return 0.0f;
            int p = l.write - age;
            p += p < 0 ? l.frames : 0;
            return l.memory[2 * p + s];
        };
        auto read = [&] (int i) noexcept -> V
        {
            const Line& l = lines_[i];
            if constexpr (kAllFilled && kSameDelay)
            {
                int p = l.write - d[i][0];
                p += p < 0 ? l.frames : 0;
                return loadPair (&l.memory[2 * p], V {});
            }
            else if constexpr (kAllFilled)
            {
                if (d[i][0] == d[i][1])
                {
                    int p = l.write - d[i][0];
                    p += p < 0 ? l.frames : 0;
                    return loadPair (&l.memory[2 * p], V {});
                }
            }
            return V::set (at (l, 0, d[i][0]), at (l, 1, d[i][1]));
        };
        auto tick = [&] (V x) noexcept -> V
    {
        if constexpr (K == sPoleZero)
        {
            V y = x * c[cDrive];
            for (int i = 0; i < sections; ++i)
            {
                V (&s)[6] = drawn[i];
                if (turning)
                {
                    for (int j = 0; j < 6; ++j)
                        s[j] = s[j] + drawnInc[i][j];
                    s[2] = V::all (1.0f) / (V::all (1.0f) + s[0] * s[1]);
                }
                const V high = (y - s[1] * sa[i] - sb[i]) * s[2], d1 = s[0] * high, band = d1 + sa[i];
                sa[i] = band + d1;
                const V d2 = s[0] * band, low = d2 + sb[i];
                sb[i] = low + d2;
                y = s[3] * high + s[4] * band + s[5] * low;
            }
            // straight up to kPoleZeroLimit, then a parabola that ends level at three times that input
            const V u = V::clampedOne (y * V::all (1.0f / (3.0f * kPoleZeroLimit))) * V::all (3.0f), straight = V::clampedOne (u), over = u - straight;
            filled = std::min (filled + 1, 1 << 24);
            return c[cWet] * V::all (kPoleZeroLimit) * (u - over * over * straight * V::all (0.25f)) + c[cDry] * x;
        }
        if constexpr (isDist (K))
        {
            const V k = c[cBack], in = c[cIn] * (x * c[cDrive] + c[cIn] * V::all (kDistLoop) * damp[0]);
            V y;
            if constexpr (K == sDist1)
            {
                // (A - k) / (1 - k q A), A = (q - k) / (1 - k q), q = the delay
                const V u = in + k * read (1), late = read (0), v = u + k * late, a = late - k * v;
                write (0, v);
                write (1, a);
                y = a - k * u;
            }
            else
            {
                y = in;
                for (int i = 0; i < 2; ++i)   // both all passes have the high pass of the Allpasses and a low pass in the delay
                {
                    const V late = read (i);
                    damp[4 + i] = damp[4 + i] + c[cDamp] * (late - damp[4 + i]);
                    low[i] = low[i] + lowCut * (damp[4 + i] - low[i]);
                    const V cut = damp[4 + i] - low[i], v = y + k * cut;
                    write (i, v);
                    y = cut - k * v;
                }
            }
            const V limited = V::clampedOne (y * V::all (1.0f / kDistLimit)) * V::all (kDistLimit);
            low[2] = low[2] + distA * (limited - low[2]);
            damp[0] = limited - lowLoop * low[2];
            y = limited - low[2];
            // the output filter: its input goes in a straight line over the steps, its output is their mean
            const V part1 = V::all (1.0f / static_cast<float> (kDistSteps)), slope = (y - damp[3]) * part1;
            V at = damp[3], sum = V::all (0.0f);
            damp[3] = y;
            for (int i = 0; i < kDistSteps; ++i)
            {
                at = at + slope;
                damp[1] = damp[1] + c[cStep] * damp[2];
                damp[2] = damp[2] + c[cStep] * (at - damp[1] - c[cDamping] * damp[2]);
                sum = sum + (bandOut ? damp[2] : damp[1]);
            }
            filled = std::min (filled + 1, 1 << 24);
            return c[cWet] * V::all (kDistOut) * (part1 * sum - lowAround * low[2]) + c[cDry] * x * c[cDrive];
        }
        if constexpr (K == sFrench)
        {
            auto saturated = [&] (V u) noexcept { u = V::clampedOne (u); return u - u * u * u * third; };
            V back = saturated (read (0));
            for (int i = 0; i < 2; ++i)
            {
                low[i] = low[i] + lowCut * (back - low[i]);
                back = back - low[i];
            }
            low[2] = low[2] + c[cStep] * (back - low[2]);
            low[3] = low[3] + c[cStep] * (low[2] - low[3]);
            const V in = saturated (c[cIn] * c[cDrive] * x + c[cBack] * low[3]), half = V::all (0.5f);
            // the low pass of stage_filter.h: two steps, the first on the mean of the last two inputs
            V sum = V::all (0.0f);
            const V steps[] = { half * (in + damp[3]), in };
            for (const V& step : steps)
            {
                damp[1] = damp[1] + c[cStep] * damp[2];
                damp[2] = damp[2] + c[cStep] * (step - damp[1] - V::smaller (c[cDamping] + c[cSecond] * damp[2] * damp[2], c[cInv]) * damp[2]);
                sum = sum + damp[1];
            }
            damp[3] = in;
            const V y = half * sum;
            write (0, y);
            filled = std::min (filled + 1, 1 << 24);
            return c[cWet] * y + c[cDry] * x * c[cDrive];
        }
        if constexpr (K == sScream)
        {
            const int bp = bandOut ? 1 : 0;
            const V louder = V::all (kScreamLeast[bp]) + c[cDrive] * V::smaller (x, V::all (0.0f) - x);
            V s = V::smaller (louder, V::all (1.0f)) * (c[cIn] * x + c[cBack] * sb[0]);
            for (int i = 0; i < 2; ++i)
            {
                const V d1 = c[cSecond] * (s - sa[i]), lowPart = d1 + sa[i];
                sa[i] = lowPart + d1;
                s = lowPart + lowPart - s;
            }
            s = V::clampedOne (s);
            const V d1 = screamLow * (s - sa[2]), lowPart = d1 + sa[2];
            sa[2] = lowPart + d1;
            s = s - lowPart;
            sb[0] = s;
            V sum = V::all (0.0f);
            const V steps[] = { V::all (0.5f) * (s + sb[1]), s };
            for (const V& step : steps)
            {
                sa[3] = sa[3] + c[cStep] * sb[2];
                sb[2] = sb[2] + c[cStep] * (step - sa[3] - V::smaller (c[cDamping], c[cInv]) * sb[2]);
                sum = sum + (bandOut ? sb[2] : sa[3]);
            }
            sb[1] = s;
            filled = std::min (filled + 1, 1 << 24);
            return c[cWet] * sum + c[cDry] * x;
        }
        if constexpr (K == sSallen)
        {
            const V before = V::all (sallenLate_), now = V::all (1.0f - sallenLate_), half = V::all (0.5f), one = V::all (1.0f);
            const V dry = x, step = c[cStep];
            x = x * c[cDrive];
            const V first = V::clampedOne (sa[0]);
            const V pull1 = V::all (kSallenPullOut[0]) * first + V::all (kSallenPullIn[0]) * V::clampedOne (c[cIn] * x), pull2 = V::all (kSallenPullOut[1]) * sb[0] + V::all (kSallenPullIn[1]) * first;
            const V a1 = step * (one - pull1 * (one - step)), a2 = step * (one - pull2 * (one - step)), high = V::all (kSallenHigh) * a2;
            const V m = c[cSecond] * (one + step * pull1);
            // the input: its low passed part goes through both low passes (their averages over two ticks taken here), its high passed part straight to the output
            const V smooth = V::all (0.25f) * (x + sb[2] + sb[2] + sb[3]), d3 = half * high * (x - sa[3]), low3 = d3 + sa[3];
            sa[3] = low3 + d3;
            const V straight = c[cBack] * (one + V::all (0.2f) * high) * (x - low3);
            sb[3] = sb[2];
            sb[2] = x;
            // the change of the output comes back through both low passes; the output of this tick is solved with it
            const V t = sa[0] + a1 * (c[cIn] * c[cLevel] * smooth - sa[0]) - m * now * sb[0] + m * before * (sb[0] - sb[1]);
            const V held = sa[1] + a2 * (t - sa[1]), back = V::smaller (a2 * m * now, V::all (1.0f - kSallenRoom)), sum = held + straight, rest = one - back;
            const V y = V::set (diodes (sum.get (0), rest.get (0)), diodes (sum.get (1), rest.get (1)));
            sa[0] = t + m * now * y;
            sa[1] = held + back * y;
            sb[1] = sb[0];
            sb[0] = y;
            const V d1 = screamLow * (y - sa[2]), lowPart = d1 + sa[2];
            sa[2] = lowPart + d1;
            filled = std::min (filled + 1, 1 << 24);
            return c[cWet] * (y - lowPart) + c[cDry] * dry;
        }
        x = x * c[cDrive];
        if constexpr (K != sFormant)   // the vowels stay linear at every level
        {
            x = V::clampedOne (x);
            x = x - x * x * x * third;
        }
        V y = x;
        if constexpr (K == sComb2)
        {
            const Line& l = lines_[0];
            auto tap = [&] (int j) noexcept
            {
                V sum = part[j][0] * V::set (at (l, 0, whole[j][0] - 1), at (l, 1, whole[j][1] - 1));
                for (int k = 1; k < 4; ++k)
                    sum = sum + part[j][k] * V::set (at (l, 0, whole[j][0] - 1 + k), at (l, 1, whole[j][1] - 1 + k));
                return sum;
            };
            const V back = tap (0), late = tap (1);
            write (0, x + c[cBack] * back);
            y = c[cIn] * x + c[cWet] * late;
            filled = std::min (filled + 1, 1 << 24);
            return y + c[cDry] * x;
        }
        if constexpr (K == sFormant)
        {
            V sum = V::all (0.0f);
            for (int i = 0; i < sections; ++i)
            {
                if (turning)
                {
                    for (int j = 0; j < 4; ++j)
                        band[i][j] = band[i][j] + bandInc[i][j];
                    band[i][2] = V::all (1.0f) / (V::all (1.0f) + band[i][0] * band[i][1]);
                }
                const V high = (x - band[i][1] * sa[i] - sb[i]) * band[i][2], d1 = band[i][0] * high, b = d1 + sa[i];
                sa[i] = b + d1;
                const V d2 = band[i][0] * b;
                sb[i] = sb[i] + d2 + d2;
                sum = sum + band[i][3] * b;
            }
            y = sum;
        }
        else if constexpr (K == sRing || K == sRing2)
        {
            float s[2];
            const bool runs = running && wait == 0;
            wait -= wait > 0 ? 1 : 0;
            for (int i = 0; i < 2; ++i)
            {
                s[i] = carrier (runs ? c[cStep].get (i) : 0.0f, c[cLevel].get (i), phase[i], swing[i]);
                if constexpr (K == sRing2)
                    s[i] *= carrier (runs ? c[cSecond].get (i) : 0.0f, c[cSecondLevel].get (i), phase2[i], swing2[i]);
            }
            y = x * V::set (s[0], s[1]);
        }
        else if constexpr (K == sHold)
        {
            const bool runs = wait == 0;
            wait -= runs ? 0 : 1;
            for (int i = 0; i < 2 && runs; ++i)
            {
                phase[i] += c[cStep].get (i);
                if (phase[i] >= 1.0f)
                {
                    phase[i] -= 1.0f;
                    const float step = c[cBack].get (i);
                    held[i] = step * static_cast<float> (static_cast<int> (x.get (i) / step + 0.5f));   // towards zero after the half: the reference rounds so
                }
            }
            y = V::set (held[0], held[1]);
        }
        else
            filled = std::min (filled + 1, 1 << 24);
        return c[cWet] * y + c[cDry] * x;
    };

    for (int i = 0; i < n; ++i)
    {
        const bool moving = left > 0;
        if (moving)
        {
            if (--left == 0)
                for (int j = 0; j < cCount; ++j)
                    c[j] = load<V> (target_[j]);
            else
                for (int j = 0; j < cCount; ++j)
                    c[j] = c[j] + inc[j];
        }
        if (cutL != nullptr)
        {
            float a[cCount], b[cCount];
            for (int j = cPeriod; j < cCount; ++j) { a[j] = c[j].get (0); b[j] = c[j].get (1); }
            frequencyCoefs (cutL[i], a);
            frequencyCoefs (cutR[i], b);
            for (int j = cPeriod; j < cCount; ++j)
                c[j] = V::set (a[j], b[j]);
        }
        if (moving || cutL != nullptr)
        {
            if constexpr (K == sSallen)
                c[cSecond] = c[cDamping] * (V::all (1.0f) - V::all (0.5f) * c[cStep]);
            place();
        }
        const V x = V::sanitized (V::set (inL[i], inR[i]));
        if constexpr (K == sRing || K == sRing2)
            if (effect_)
            {
                if (std::max (std::fabs (x.get (0)), std::fabs (x.get (1))) > kRingRestLevel || i < awake_)
                    hold_ = static_cast<int> (kRingHoldSeconds * rate_);
                running = hold_ > 0;
                hold_ -= running ? 1 : 0;
            }
        V y;
        if (doubled)
        {
            V even, odd;
            up.step (x, even, odd);
            const V y0 = tick (even), y1 = tick (odd);
            y = down.step (y0, y1);
        }
        else
            y = tick (x);
        outL[i] = y.get (0);
        outR[i] = y.get (1);
    }
    };

    if constexpr (lines)
    {
        int maxDelay = 0;
        bool sameDelay = true;
        if (left == 0 && cutL == nullptr)
        {
            if constexpr (K == sComb2)
            {
                for (int j = 0; j < 2; ++j)
                    for (int s = 0; s < 2; ++s)
                        maxDelay = std::max (maxDelay, whole[j][s] + 2);
                sameDelay = false;
            }
            else
            {
                for (int i = 0; i < (isDist (K) ? 2 : 1); ++i)
                {
                    maxDelay = std::max (maxDelay, std::max (d[i][0], d[i][1]));
                    sameDelay = sameDelay && d[i][0] == d[i][1];
                }
            }
        }
        else
        {
            for (int i = 0; i < (isDist (K) ? 2 : 1); ++i)
                maxDelay = std::max (maxDelay, lines_[i].frames - 1);
            sameDelay = false;
        }
        if (filled >= maxDelay)
        {
            if (sameDelay)
                runSamples (std::true_type {}, std::true_type {});
            else
                runSamples (std::true_type {}, std::false_type {});
        }
        else
            runSamples (std::false_type {}, std::false_type {});
    }
    else
        runSamples (std::true_type {}, std::false_type {});

    followed_ = cutL != nullptr;
    left_ = left;
    filled_ = filled;
    phase_[0] = phase[0];
    phase_[1] = phase[1];
    swing_[0] = swing[0];
    swing_[1] = swing[1];
    wait_ = wait;
    for (int i = 0; i < 2; ++i) { phase2_[i] = phase2[i]; swing2_[i] = swing2[i]; held_[i] = held[i]; }
    for (int i = 0; i < cCount; ++i)
        store (cur_[i], c[i]);
    auto keep = [] (Lanes& a, V x) noexcept { store (a, V::sanitized (x)); };
    if constexpr (! lines)
        for (int i = 0; i < sections; ++i) { keep (a_[i], sa[i]); keep (b_[i], sb[i]); }
    else
        for (int i = 0; i < kLines; ++i) { keep (damp_[i], damp[i]); keep (low_[i], low[i]); }
    for (int i = 0; i < 3; ++i) { keep (hb_.up0[i], up.p0[i]); keep (hb_.down0[i], down.p0[i]); }
    for (int i = 0; i < 2; ++i) { keep (hb_.up1[i], up.p1[i]); keep (hb_.down1[i], down.p1[i]); }
    keep (hb_.previousOdd, down.previousOdd);
}

/** Diffusor, Combs, Reverb and Allpasses block by block: the input and the coefficients of all ticks first, then one group of sections or delay lines after the other over them (the Diffusor:
    diffusorSections; four combs side by side; the four all passes a tick), then the way down. Every section and line sees its ticks in order. */
template <class V, int K>
void SpaceFilter::blockwise (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    constexpr int kChunk = 32;
    constexpr bool diffusor = K == sDiffusor, combs = K == sReverb || K == sCombs, allpasses = K == sReverb || K == sAllpasses;
    constexpr int firstLine = combs ? 0 : kCombs, lastLine = allpasses ? kLines : kCombs;
    V c[cCount], inc[cCount];
    for (int i = 0; i < cCount; ++i)
        c[i] = load<V> (cur_[i]);
    HalfBandUp<V> up;
    HalfBandDown<V> down;
    for (int i = 0; i < 3; ++i) { up.p0[i] = load<V> (hb_.up0[i]); down.p0[i] = load<V> (hb_.down0[i]); }
    for (int i = 0; i < 2; ++i) { up.p1[i] = load<V> (hb_.up1[i]); down.p1[i] = load<V> (hb_.down1[i]); }
    down.previousOdd = load<V> (hb_.previousOdd);
    const int sections = diffusor ? sections_ : 0, shift = doubled_ ? 1 : 0;
    const V third = V::all (1.0f / 3.0f);
    Lanes2<V> state[kSections];
    for (int i = 0; i < sections; ++i)
        state[i] = { load<V> (a_[i]), load<V> (b_[i]) };
    int left = left_;
    if (left > 0)
        for (int i = 0; i < cCount; ++i)
            inc[i] = load<V> (inc_[i]);
    DiffusorTerms<V> term { c[cStep], c[cDamping] + c[cStep], c[cInv], c[cDamping] + c[cDamping] };

    V damp[kLines], low[kLines];
    if constexpr (! diffusor)
        for (int i = firstLine; i < lastLine; ++i) { damp[i] = load<V> (damp_[i]); low[i] = load<V> (low_[i]); }
    const V body = V::all (bodyA_), bodyPart = V::all (kBody), lowCut = V::all (lowCutA_);
    int filled = filled_;
    // the delays of each side in whole samples, of every sample or of the first alone where nothing moves
    int delays[kChunk][2][kLines], most[kLines] = {};
    const int longest = doubled_ ? kLongest : kLongest / 2;
    bool equal = true, written = true;   // over the block: both sides have the same delays; every line holds its longest delay
    for (int i = firstLine; i < lastLine; ++i)
        most[i] = lines_[i].frames - 1;
    auto place = [&] (int (&d)[2][kLines]) noexcept
    {
        const float period[2] = { c[cPeriod].get (0), c[cPeriod].get (1) };
        lengthsOf (firstLine, lastLine, period[0], longest, most, d[0]);
        if (period[1] == period[0])
            std::copy (d[0] + firstLine, d[0] + lastLine, d[1] + firstLine);
        else
        {
            equal = false;
            lengthsOf (firstLine, lastLine, period[1], longest, most, d[1]);
        }
    };
    V back[kChunk], damping[kChunk], sum[2 * kChunk];   // Reverb, Allpasses
    V y[2 * kChunk], fed[2 * kChunk], wet[kChunk], dry[kChunk];
    DiffusorTerms<V> terms[kChunk];
    for (int from = 0; from < n; from += kChunk)
    {
        const int count = std::min (kChunk, n - from), m = count << shift;
        const bool moves = left > 0 || cutL != nullptr;
        equal = written = true;
        for (int i = firstLine; i < lastLine; ++i)
            written = written && most[i] <= filled;
        for (int i = 0; i < count; ++i)
        {
            const bool moving = left > 0;
            if (moving)
            {
                if (--left == 0)
                    for (int j = 0; j < cCount; ++j)
                        c[j] = load<V> (target_[j]);
                else
                    for (int j = 0; j < cCount; ++j)
                        c[j] = c[j] + inc[j];
            }
            if (cutL != nullptr)
            {
                float a[cCount], b[cCount];
                for (int j = cPeriod; j < cCount; ++j) { a[j] = c[j].get (0); b[j] = c[j].get (1); }
                frequencyCoefs (cutL[from + i], a);
                frequencyCoefs (cutR[from + i], b);
                for (int j = cPeriod; j < cCount; ++j)
                    c[j] = V::set (a[j], b[j]);
            }
            if (diffusor && (moving || cutL != nullptr))
            {
                // from the g of this sample: with a value of its own ramp the sections are no all passes and build up
                c[cInv] = V::all (1.0f) / (V::all (1.0f) + c[cStep] * (c[cStep] + c[cDamping]));
                term = { c[cStep], c[cDamping] + c[cStep], c[cInv], c[cDamping] + c[cDamping] };
            }
            wet[i] = c[cWet];
            dry[i] = c[cDry];
            if constexpr (diffusor)
                terms[i] = term;
            else
            {
                if (moves || i == 0)
                    place (delays[i]);
                back[i] = c[cBack];
                damping[i] = c[cDamp];
            }
            auto driven = [&] (V x) noexcept { x = V::clampedOne (x * c[cDrive]); return x - x * x * x * third; };
            const V x = V::sanitized (V::set (inL[from + i], inR[from + i]));
            if (shift != 0)
            {
                V even, odd;
                up.step (x, even, odd);
                fed[2 * i] = driven (even);
                fed[2 * i + 1] = driven (odd);
            }
            else
                fed[i] = driven (x);
        }
        std::copy (fed, fed + m, y);
        if constexpr (diffusor)
        {
            if (moves)
                diffusorChain<true> (y, m, state, sections, terms, shift);
            else
                diffusorChain<false> (y, m, state, sections, terms, shift);
        }
        const int still = moves ? 1 : 0;   // times the sample: where its delays are
        if constexpr (combs)
        {
            std::fill (sum, sum + m, V::all (0.0f));
            constexpr int kSide = 4;   // combs side by side
            for (int first = 0; first < kCombs; first += kSide)
            {
                CombSide<V, kSide> side;
                bool held = ! moves;   // nothing moves, the delays of the two sides are equal and every line is written that far: a read place that walks with the write
                for (int j = 0; j < kSide; ++j)
                {
                    const Line& l = lines_[first + j];
                    side.memory[j] = l.memory; side.frames[j] = l.frames; side.write[j] = l.write;
                    side.damp[j] = damp[first + j]; side.low[j] = low[first + j];
                    held = held && equal && delays[0][0][first + j] <= filled;
                    side.read[j] = l.write - delays[0][0][first + j];
                    side.read[j] += side.read[j] < 0 ? l.frames : 0;
                }
                if (held)
                    combSide<true> (side, sum, fed, m, shift, back, damping, body, bodyPart, [] (int, int, int) noexcept { return V {}; });
                else if (equal && written)
                    combSide<false> (side, sum, fed, m, shift, back, damping, body, bodyPart, [&, first] (int j, int t, int w) noexcept
                                     {
                                         const int p = w - delays[still * (t >> shift)][0][first + j];
                                         return loadPair (&side.memory[j][2 * (p < 0 ? p + side.frames[j] : p)], V {});
                                     });
                else
                    combSide<false> (side, sum, fed, m, shift, back, damping, body, bodyPart, [&, first] (int j, int t, int w) noexcept
                                     {
                                         const auto& d = delays[still * (t >> shift)];
                                         return delayed<V> (side.memory[j], side.frames[j], w, d[0][first + j], d[1][first + j], filled + t);
                                     });
                for (int j = 0; j < kSide; ++j)
                {
                    lines_[first + j].write = side.write[j];
                    damp[first + j] = side.damp[j]; low[first + j] = side.low[j];
                }
            }
            std::copy (sum, sum + m, y);
        }
        if constexpr (allpasses)
        {
            V dp[kAllpasses], lw[kAllpasses];
            float* memory[kAllpasses];
            int frames[kAllpasses], w[kAllpasses];
            for (int j = 0; j < kAllpasses; ++j)
            {
                const Line& l = lines_[kCombs + j];
                memory[j] = l.memory; frames[j] = l.frames; w[j] = l.write;
                dp[j] = damp[kCombs + j]; lw[j] = low[kCombs + j];
            }
            for (int t = 0; t < m; ++t)
            {
                const int s = t >> shift;
                const V share = damping[s], feed = back[s];
                V x = y[t];
                for (int j = 0; j < kAllpasses; ++j)
                {
                    V out = delayed<V> (memory[j], frames[j], w[j], delays[still * s][0][kCombs + j], delays[still * s][1][kCombs + j], filled + t), g = V::all (kReverbAllpass);
                    if constexpr (K == sAllpasses)
                    {
                        dp[j] = out + share * (dp[j] - out);
                        lw[j] = lw[j] + lowCut * (dp[j] - lw[j]);
                        out = dp[j] - lw[j];
                        g = feed;
                    }
                    const V in = x + g * out;
                    storePair (&memory[j][2 * w[j]], V::sanitized (in));
                    w[j] = w[j] + 1 == frames[j] ? 0 : w[j] + 1;
                    x = out - g * in;
                }
                y[t] = x;
            }
            for (int j = 0; j < kAllpasses; ++j)
            {
                lines_[kCombs + j].write = w[j];
                damp[kCombs + j] = dp[j]; low[kCombs + j] = lw[j];
            }
        }
        if constexpr (! diffusor)
            filled = std::min (filled + m, 1 << 24);
        for (int i = 0; i < count; ++i)
        {
            auto mixed = [&] (int t) noexcept { return V (wet[i] * y[t] + dry[i] * fed[t]); };
            V out;
            if (shift != 0)
            {
                const V y0 = mixed (2 * i), y1 = mixed (2 * i + 1);
                out = down.step (y0, y1);
            }
            else
                out = mixed (i);
            outL[from + i] = out.get (0);
            outR[from + i] = out.get (1);
        }
    }

    followed_ = cutL != nullptr;
    left_ = left;
    for (int i = 0; i < cCount; ++i)
        store (cur_[i], c[i]);
    auto keep = [] (Lanes& a, V x) noexcept { store (a, V::sanitized (x)); };
    for (int i = 0; i < sections; ++i) { keep (a_[i], state[i].a); keep (b_[i], state[i].b); }
    if constexpr (! diffusor)
        for (int i = firstLine; i < lastLine; ++i) { keep (damp_[i], damp[i]); keep (low_[i], low[i]); }
    filled_ = filled;
    for (int i = 0; i < 3; ++i) { keep (hb_.up0[i], up.p0[i]); keep (hb_.down0[i], down.p0[i]); }
    for (int i = 0; i < 2; ++i) { keep (hb_.up1[i], up.p1[i]); keep (hb_.down1[i], down.p1[i]); }
    keep (hb_.previousOdd, down.previousOdd);
}

template <class V>
void SpaceFilter::run (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    if (needsDelay (type_) && lines_[kind_ == sAllpasses ? kCombs : 0].frames < 8)
    {
        std::copy (inL, inL + n, outL);
        std::copy (inR, inR + n, outR);
        return;
    }
    switch (kind_)
    {
        case sCombs: blockwise<V, sCombs> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sReverb: blockwise<V, sReverb> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sAllpasses: blockwise<V, sAllpasses> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sComb2: loop<V, sComb2> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sDiffusor: blockwise<V, sDiffusor> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sPoleZero: loop<V, sPoleZero> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sFormant: loop<V, sFormant> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sRing: loop<V, sRing> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sRing2: loop<V, sRing2> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sDist1: loop<V, sDist1> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sDist2: loop<V, sDist2> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sFrench: loop<V, sFrench> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sScream: loop<V, sScream> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sSallen: loop<V, sSallen> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sHold: loop<V, sHold> (inL, inR, outL, outR, n, cutL, cutR); break;
    }
}

void SpaceFilter::process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
#if SYNTHYBOY_FILTER_NEON
    run<NeonLanes> (inL, inR, outL, outR, n, cutL, cutR);
#else
    run<ScalarLanes> (inL, inR, outL, outR, n, cutL, cutR);
#endif
}

void SpaceFilter::processReference (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    run<ScalarLanes> (inL, inR, outL, outR, n, cutL, cutR);
}
} // namespace synthyboy::filters
