// SynthyBoy - engine: the compressor. One band (a peak compressor, at the top of Ratio a look-ahead limiter) or three bands with downward and upward compression.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "synthyboy/compressor_law.h"
#include "../dsp/fastmath.h"
#include "fx_dsp.h"

namespace synthyboy
{
namespace synth
{
class Compressor
{
public:
    bool fast = false; // tier low: the per sample powers by dsp/fastmath.h (relative error about 1e-6)
    struct Params { CompressorKnobs knobs; bool alignDry = true; // three bands: the dry part passes the crossovers too
                    float mix = 1.0f, attackMs = 90.1f, releaseMs = 90.1f, crossLow = 128.3f, crossHigh = 2500.0f; };
    static constexpr float kAttackTau = 0.492f;       // one band: time constant of the gain reduction / Attack
    static constexpr float kReleaseTau = 0.949f;      // and / Release
    static constexpr float kLimitReleaseTau = 0.27f;  // the same of the limiter
    static constexpr float kOneBandCeiling = 3.3244f;   // the hard ceiling behind the make-up of one band, compressor and limiter
    static constexpr float kMultibandCeiling = 2.0f * kOneBandCeiling; // and of three bands, before the mix and the DC blocker
    static constexpr float kMostUpwardGain = 63.0f;   // of a band

    void prepare (double sr)
    {
        sampleRate = sr;
        // two parts of the fade-in of the wet signal of the multiband mode
        wetFastDecay = static_cast<float> (std::exp (-48000.0 / (101.0 * sr)));
        wetSlowDecay = static_cast<float> (std::exp (-48000.0 / (729.0 * sr)));
        const float dc = std::tan (kPif * 12.0f / static_cast<float> (sr));
        for (auto& f : outputHighPass)
            f.set (1.0f, -1.0f, 0.0f, 1.0f + dc, dc - 1.0f, 0.0f);
        const int most = lookAheadFor (1000.0f) + 8;
        lim.prepare (most);
        for (auto& channel : dry)
            channel.prepare (most);
        designValid = lawValid = false;
        reset();
    }
    void reset() noexcept
    {
        for (auto& c : split) for (auto& b : c) b.reset();
        for (auto& b : outputHighPass) b.reset();
        lim.reset();
        for (auto& d : dry) d.reset();
        clearDetectors();
        mixRamp.reset();
    }
    void set (const Params& next) noexcept
    {
        const bool wasMultiband = p.knobs.multiband;
        p = next;
        mixRamp.set (p.mix);
        const float sr = static_cast<float> (sampleRate);
        if (! lawValid || std::memcmp (&p.knobs, &lawKnobs, sizeof lawKnobs) != 0)
        {
            const bool wasLimiter = law.limiter;
            std::memcpy (&lawKnobs, &p.knobs, sizeof lawKnobs);
            law = compressorLaw (p.knobs);
            if (lawValid && (wasMultiband != p.knobs.multiband || wasLimiter != law.limiter))
            {
                clearDetectors();
                for (auto& f : outputHighPass) f.reset();
            }
            for (int b = 0; b < 3; ++b)
            {
                upper[b] = std::pow (10.0f, law.band[b].upperDb * 0.1f);
                lower[b] = std::pow (10.0f, law.band[b].lowerDb * 0.1f);
            }
            ceiling = std::pow (10.0f, law.band[0].upperDb * 0.05f);
            lawValid = true;
        }
        const float attackSamples = std::max (p.attackMs, 0.1f) * 0.001f * sr, releaseSamples = std::max (std::max (p.releaseMs, 0.1f) * 0.001f * sr, 1.0f);
        if (p.knobs.multiband)
        {
            // the power average stays near 5 ms at every setting of Attack
            powerCo = -std::expm1 (-1.0f / (0.005f * sr));
            powerDecay[0] = powerDecay[1] = std::pow (10.0f, -0.868f / releaseSamples);
            powerDecay[2] = std::pow (10.0f, -1.854f / releaseSamples);
        }
        else
        {
            attackCo = 1.0f - std::exp (-1.0f / std::max (kAttackTau * attackSamples, 1.0e-3f));
            releaseCo = 1.0f - std::exp (-1.0f / std::max (kReleaseTau * releaseSamples, 1.0f));
            limitReleaseCo = 1.0f / std::max (kLimitReleaseTau * releaseSamples, 5.0f);
        }
        if (law.limiter)
            lookAhead = lookAheadFor (p.attackMs);
        if (! p.knobs.multiband || (designValid && designLow == p.crossLow && designHigh == p.crossHigh))
            return;
        // the filters are designed again only when a crossover moved; the right channel copies the left one
        designValid = true;
        designLow = p.crossLow;
        designHigh = p.crossHigh;
        static constexpr Biquad::Type kind[4] = { Biquad::lowpass, Biquad::highpass, Biquad::lowpass, Biquad::highpass };
        for (int k = 0; k < 4; ++k)
            split[0][2 * k].design (kind[k], k < 2 ? p.crossLow : p.crossHigh, 0.70710678f, 0.0f, sampleRate, 0.499f);
        for (int k = 0; k < 8; ++k)
        {
            if (k & 1) split[0][k].copyCoefficients (split[0][k - 1]);
            split[1][k].copyCoefficients (split[0][k]);
        }
    }
    int latencySamples() const noexcept { return law.limiter ? lookAhead : 0; }

    void process (float* l, float* r, int n, int t0 = 0, int period = 0) noexcept
    {
        const bool ramp = mixRamp.active (period);
        const float invP = 1.0f / static_cast<float> (std::max (period, 1));
        if (law.limiter)
            lim.resumNext(); // the running sum of the limiter's box filter is made exactly once per call
        for (int i = 0; i < n; ++i)
        {
            float wet[2] = { l[i], r[i] }, clean[2] = { l[i], r[i] };
            if (p.knobs.multiband)
                multiband (wet, clean);
            else if (law.limiter)
                limit (wet, clean);
            else
                compress (wet);
            const float mix = ramp ? mixRamp.at (t0, i, invP) : p.mix;
            l[i] = outputHighPass[0].process (clean[0] + (wet[0] - clean[0]) * mix);
            r[i] = outputHighPass[1].process (clean[1] + (wet[1] - clean[1]) * mix);
        }
    }

private:
    float power (float x, float y) const noexcept { return fast ? fastmath::pow (x, y) : std::pow (x, y); }
    /** One band: the gain reduction in dB follows the instantaneous stereo peak through two one pole smoothers; the settled depth depends on both because the target falls to zero between the peaks. */
    void compress (float (&x)[2]) noexcept
    {
        const float pk = std::max (std::fabs (x[0]), std::fabs (x[1]));
        float target = 0.0f;
        if (law.band[0].down > 0.0f && pk > ceiling)
            target = law.band[0].down * std::max ((fast ? 6.0205999f * fastmath::log2 (pk) : 20.0f * std::log10 (pk)) - law.band[0].upperDb, 0.0f);
        reduction = flushDenormal (reduction + (target - reduction) * (target > reduction ? attackCo : releaseCo));
        const float g = law.makeup[0] * (reduction == 0.0f ? 1.0f : power (10.0f, -reduction * 0.05f));
        x[0] = std::clamp (x[0] * g, -kOneBandCeiling, kOneBandCeiling);
        x[1] = std::clamp (x[1] * g, -kOneBandCeiling, kOneBandCeiling);
    }
    void limit (float (&x)[2], float (&clean)[2]) noexcept
    {
        lim.process (x[0], x[1], ceiling, limitReleaseCo, lookAhead, x[0], x[1]);
        for (int c = 0; c < 2; ++c)
        {
            x[c] = std::clamp (x[c] * law.makeup[0], -kOneBandCeiling, kOneBandCeiling);
            dry[c].push (clean[c]);
            clean[c] = dry[c].readInt (lookAhead);
        }
    }
    void multiband (float (&x)[2], float (&clean)[2]) noexcept
    {
        float band[3][2];
        for (int c = 0; c < 2; ++c)
        {
            Biquad* f = split[c];
            band[0][c] = f[1].process (f[0].process (x[c]));
            const float rest = f[3].process (f[2].process (x[c])); // only the upper branch passes the second crossover
            band[1][c] = f[5].process (f[4].process (rest));
            band[2][c] = f[7].process (f[6].process (rest));
            if (p.alignDry)
                clean[c] = band[0][c] + band[1][c] + band[2][c];
        }
        const float start = wetGain (x[0], x[1]);
        x[0] = x[1] = 0.0f;
        for (int b = 0; b < 3; ++b)
        {
            const CompressorLaw::Band& k = law.band[b];
            const float now = 0.5f * (band[b][0] * band[b][0] + band[b][1] * band[b][1]);
            // the mean stereo power, then its peak with a release that is linear in dB
            mean[b] = flushDenormal (mean[b] + (now - mean[b]) * powerCo);
            held[b] = flushDenormal (std::max (mean[b], held[b] * powerDecay[b]));
            float g = 1.0f;
            if (k.down > 0.0f && held[b] > upper[b])
                g = std::max (power (upper[b] / held[b], 0.5f * k.down), kLeastBandGain);
            else if (k.up != 0.0f && held[b] < lower[b])
                g = std::min (power (lower[b] / std::max (held[b], 1.0e-20f), 0.5f * k.up), kMostUpwardGain);
            g *= law.makeup[b] * start;
            x[0] += band[b][0] * g;
            x[1] += band[b][1] * g;
        }
        x[0] = std::clamp (x[0], -kMultibandCeiling, kMultibandCeiling);
        x[1] = std::clamp (x[1], -kMultibandCeiling, kMultibandCeiling);
    }
    static constexpr float kLeastBandGain = 0.01f; // -kCompressorMostReductionDb
    void clearDetectors() noexcept
    {
        for (int b = 0; b < 3; ++b) mean[b] = held[b] = 0.0f;
        reduction = 0.0f;
        wetStarted = false;
        wetFastRemaining = 1.0f - kWetSlowShare;
        wetSlowRemaining = kWetSlowShare;
    }
    // The three bands share the same measured wet gain before the output DC blocker.
    static constexpr float kWetSettled = 1.0005605f, kWetSlowShare = 0.00525f;
    float wetGain (float left, float right) noexcept
    {
        if (wetSlowRemaining == 0.0f)
            return kWetSettled;
        if (! wetStarted)
        {
            if (left == 0.0f && right == 0.0f)
                return 0.0f;
            wetStarted = true;
        }
        wetFastRemaining = flushDenormal (wetFastRemaining * wetFastDecay);
        wetSlowRemaining *= wetSlowDecay;
        if (wetSlowRemaining < 1.0e-8f)
            wetSlowRemaining = 0.0f;
        return kWetSettled * (1.0f - wetFastRemaining - wetSlowRemaining);
    }
    int lookAheadFor (float attackMs) const noexcept { return static_cast<int> (sampleRate * (0.00099 + 0.000005 * static_cast<double> (std::clamp (attackMs, 0.1f, 1000.0f)))); }
    friend struct CompressorOptTest;
    /** The look-ahead brickwall limiter of one band: min filter of the required gain over the look-ahead, release, a box filter of the look-ahead length.
        The min filter is a monotone deque of the entries below 1 (an empty deque is the minimum 1.0f), the box filter a running sum in double that is made exactly again at least every
        kSumPeriod samples and while the window may hold a gain outside kMinGain .. 1. The box filter is not bit identical to the serial float sum it replaces (CPU review item 1): the
        gain differs by at most 1.4e-6 relative (measured, test_compressor_opt.cpp); the min filter, the release and the required gain stay bit identical, and nothing feeds the gain back. */
    struct Limiter
    {
        std::vector<float> xl, xr, req, g1;
        std::vector<float> dqVal;
        std::vector<uint32_t> dqTick;
        int pos = 0, cap = 8;
        float relGain = 1.0f, prevL = 0.0f, prevR = 0.0f, prev2L = 0.0f, prev2R = 0.0f;
        void prepare (int c)
        {
            cap = c;
            xl.assign (static_cast<size_t> (c), 0.0f);
            xr.assign (static_cast<size_t> (c), 0.0f);
            req.assign (static_cast<size_t> (c), 1.0f);
            g1.assign (static_cast<size_t> (c), 1.0f);
            dqVal.assign (static_cast<size_t> (c), 1.0f);
            dqTick.assign (static_cast<size_t> (c), 0u);
            reset();
        }
        void reset() noexcept
        {
            std::fill (xl.begin(), xl.end(), 0.0f);
            std::fill (xr.begin(), xr.end(), 0.0f);
            std::fill (req.begin(), req.end(), 1.0f);
            std::fill (g1.begin(), g1.end(), 1.0f);
            pos = 0;
            oddLeft = 0;
            relGain = 1.0f;
            prevL = prevR = prev2L = prev2R = 0.0f;
            dqValid = false;
            sumValid = false;
            sumOddLeft = 0;
            onesRun = cap; // the ring holds only ones
            lastGain = 1.0f;
        }
        /** True: the code as it was before the CPU review item M1 (a `%` per index), kept for the comparison test only. */
        bool reference = false;
        /** Samples for which the window may still hold a value the min filter does not treat like std::min (a NaN, an infinity, a subnormal or a negative zero). */
        int oddLeft = 0;
        /** The next sample sums the window again exactly (Compressor::process calls it at the start of every call: at most one control period of samples between two exact sums). */
        void resumNext() noexcept { sumValid = false; }
        /** The box filter output (the gain) of the last sample; the test compares it with the reference. */
        float lastGain = 1.0f;
        static constexpr int kSumPeriod = 32;
        static constexpr float kMinGain = 1.0f / 65536.0f; // a window that holds a smaller released gain is summed serially in float, as the reference does

        /** The old process (): the same arithmetic in the same order, kept as the reference and for a look-ahead that is not below the capacity. */
        void processReference (float inL, float inR, float ceilAmp, float relCoef, int la, float& outL, float& outR) noexcept
        {
            // the required gain of this sample: the peak of the stereo pair with an estimate between the samples
            const float mL = -0.125f * prev2L + 0.75f * prevL + 0.375f * inL, mR = -0.125f * prev2R + 0.75f * prevR + 0.375f * inR;
            const float pk = std::max ({ std::fabs (inL), std::fabs (inR), std::fabs (mL), std::fabs (mR) });
            prev2L = prevL; prev2R = prevR; prevL = inL; prevR = inR;
            const float r = pk > ceilAmp ? ceilAmp / pk : 1.0f;
            pos = (pos + 1) % cap;
            xl[static_cast<size_t> (pos)] = inL;
            xr[static_cast<size_t> (pos)] = inR;
            req[static_cast<size_t> (pos)] = r;
            // min over the look-ahead window (this sample and the la before it)
            float m = 1.0f;
            for (int k = 0; k <= la; ++k)
                m = std::min (m, req[static_cast<size_t> ((pos - k + cap * 4) % cap)]);
            relGain = std::min (m, relGain + (1.0f - relGain) * relCoef);
            g1[static_cast<size_t> (pos)] = relGain;
            float sum = 0.0f;
            for (int k = 0; k <= la; ++k)
                sum += g1[static_cast<size_t> ((pos - k + cap * 4) % cap)];
            const float gSm = sum / static_cast<float> (la + 1);
            lastGain = gSm;
            const size_t di = static_cast<size_t> ((pos - la + cap * 4) % cap);
            outL = xl[di] * gSm;
            outR = xr[di] * gSm;
        }

        /** True for a value that is not a normal number and not +0: the min filter (flush to zero, the sign of a zero) could differ from std::min on it. */
        static bool oddValue (float v) noexcept
        {
            uint32_t u;
            std::memcpy (&u, &v, 4);
            const uint32_t e = (u >> 23) & 0xffu;
            return (e == 0xffu || e == 0u) && u != 0u;
        }

        void process (float inL, float inR, float ceilAmp, float relCoef, int la, float& outL, float& outR) noexcept
        {
            // the old code wrapped with `% cap` (a library call on 32 bit ARM); for la >= cap it wrapped several times, which only the reference reproduces (never reached: cap = la + 8)
            if (reference || la >= cap || la < 0)
            {
                oddLeft = cap; // conservative if the fast path runs again later
                dqValid = false;
                sumValid = false;
                sumOddLeft = cap;
                onesRun = 0;
                processReference (inL, inR, ceilAmp, relCoef, la, outL, outR);
                return;
            }
            const float mL = -0.125f * prev2L + 0.75f * prevL + 0.375f * inL, mR = -0.125f * prev2R + 0.75f * prevR + 0.375f * inR;
            const float pk = std::max ({ std::fabs (inL), std::fabs (inR), std::fabs (mL), std::fabs (mR) });
            prev2L = prevL; prev2R = prevR; prevL = inL; prevR = inR;
            const float r = pk > ceilAmp ? ceilAmp / pk : 1.0f;
            pos = pos + 1 == cap ? 0 : pos + 1;
            ++tick;
            xl[static_cast<size_t> (pos)] = inL;
            xr[static_cast<size_t> (pos)] = inR;
            req[static_cast<size_t> (pos)] = r;
            if (oddValue (r))
                oddLeft = cap;
            const int W = la + 1;
            // the window (this sample and the la before it) is at most two contiguous runs of the ring: [lo1, pos] and, when it wraps, [cap - wrapped, cap - 1]
            const int lo1 = pos - la < 0 ? 0 : pos - la;
            const int wrapped = pos - la < 0 ? la - pos : 0;
            float m = 1.0f;
            if (oddLeft > 0)
            {
                --oddLeft;
                dqValid = false;
                for (int j = pos; j >= lo1; --j)
                    m = std::min (m, req[static_cast<size_t> (j)]);
                for (int j = cap - 1; j >= cap - wrapped; --j)
                    m = std::min (m, req[static_cast<size_t> (j)]);
            }
            else
            {
                // every value of the window is a normal number or +0: the minimum is the same bits in any order, so the deque of the entries below 1 gives it (1.0f when it is empty)
                if (!dqValid || dqLa != la)
                    rebuildDeque (la);
                else
                {
                    while (dqCount > 0 && tick - dqTick[static_cast<size_t> (dqHead)] >= static_cast<uint32_t> (W))
                        popFront();
                    if (r < 1.0f)
                        pushBack (r);
                }
                if (dqCount > 0)
                    m = dqVal[static_cast<size_t> (dqHead)];
            }
            relGain = std::min (m, relGain + (1.0f - relGain) * relCoef);
            const float g = relGain;
            const bool oddG = !(g >= kMinGain && g <= 1.0f); // outside the range where a running sum keeps its relative accuracy (a gain 96 dB down or more, negative, NaN, infinity)
            const int dLeave = pos - W < 0 ? pos - W + cap : pos - W; // the entry that leaves the window with this sample (read before the write: for la = cap - 1 it is the same cell)
            const float leaving = g1[static_cast<size_t> (dLeave)];
            g1[static_cast<size_t> (pos)] = g;
            onesRun = g == 1.0f ? std::min (onesRun + 1, cap) : 0;
            if (oddG)
                sumOddLeft = cap;
            float gSm;
            if (sumOddLeft > 0)
            {
                // a gain outside kMinGain .. 1 (tiny, negative, NaN, infinity) may be in the window: the serial float sum of the reference
                --sumOddLeft;
                sumValid = false;
                float sum = 0.0f;
                for (int j = pos; j >= lo1; --j)
                    sum += g1[static_cast<size_t> (j)];
                for (int j = cap - 1; j >= cap - wrapped; --j)
                    sum += g1[static_cast<size_t> (j)];
                gSm = sum / static_cast<float> (W);
            }
            else if (onesRun >= W)
            {
                // the whole window is exactly 1.0f: the sum and the gain are exact
                runSum = static_cast<double> (W);
                sumValid = true;
                sinceSum = 0;
                sumLa = la;
                gSm = 1.0f;
            }
            else
            {
                if (!sumValid || sumLa != la || sinceSum >= kSumPeriod)
                {
                    double s = 0.0;
                    for (int j = pos; j >= lo1; --j)
                        s += static_cast<double> (g1[static_cast<size_t> (j)]);
                    for (int j = cap - 1; j >= cap - wrapped; --j)
                        s += static_cast<double> (g1[static_cast<size_t> (j)]);
                    runSum = s;
                    sumValid = true;
                    sinceSum = 0;
                    sumLa = la;
                }
                else
                {
                    runSum += static_cast<double> (g) - static_cast<double> (leaving);
                    ++sinceSum;
                }
                gSm = static_cast<float> (runSum) / static_cast<float> (W);
            }
            lastGain = gSm;
            const int di = pos - la < 0 ? pos - la + cap : pos - la;
            outL = xl[static_cast<size_t> (di)] * gSm;
            outR = xr[static_cast<size_t> (di)] * gSm;
        }

        // the monotone deque (a ring of cap entries, the sample number and the value; the values rise from the front to the back) and the running sum
        uint32_t tick = 0;
        int dqHead = 0, dqCount = 0, dqLa = -1;
        bool dqValid = false;
        double runSum = 0.0;
        bool sumValid = false;
        int sumLa = -1, sinceSum = 0, sumOddLeft = 0, onesRun = 0;
        void popFront() noexcept { dqHead = dqHead + 1 == cap ? 0 : dqHead + 1; --dqCount; }
        void pushBack (float v) noexcept
        {
            while (dqCount > 0)
            {
                const int back = dqHead + dqCount - 1 >= cap ? dqHead + dqCount - 1 - cap : dqHead + dqCount - 1;
                if (dqVal[static_cast<size_t> (back)] < v)
                    break;
                --dqCount;
            }
            const int at = dqHead + dqCount >= cap ? dqHead + dqCount - cap : dqHead + dqCount;
            dqVal[static_cast<size_t> (at)] = v;
            dqTick[static_cast<size_t> (at)] = tick;
            ++dqCount;
        }
        /** The deque of the window that ends at the current sample, oldest entry first (every value of the window is a normal number or +0). */
        void rebuildDeque (int la) noexcept
        {
            dqHead = 0;
            dqCount = 0;
            const uint32_t now = tick;
            for (int age = la; age >= 0; --age)
            {
                const int j = pos - age < 0 ? pos - age + cap : pos - age;
                const float v = req[static_cast<size_t> (j)];
                if (v < 1.0f)
                {
                    tick = now - static_cast<uint32_t> (age);
                    pushBack (v);
                }
            }
            tick = now;
            dqValid = true;
            dqLa = la;
        }
    };

    Params p;
    CompressorKnobs lawKnobs;
    CompressorLaw law;
    bool lawValid = false, designValid = false;
    double sampleRate = 48000.0;
    float designLow = 0.0f, designHigh = 0.0f;
    float upper[3] {}, lower[3] {}, ceiling = 1.0f;                  // the band thresholds as powers, the one of the single band as an amplitude
    float attackCo = 1.0f, releaseCo = 1.0f, limitReleaseCo = 0.2f, powerCo = 1.0f, powerDecay[3] {};
    int lookAhead = 0;
    Biquad split[2][8], outputHighPass[2];
    float mean[3] {}, held[3] {}, reduction = 0.0f;
    float wetFastDecay = 1.0f, wetSlowDecay = 1.0f, wetFastRemaining = 1.0f - kWetSlowShare, wetSlowRemaining = kWetSlowShare;
    bool wetStarted = false;
    Limiter lim;
    DelayLine dry[2];
    ControlRamp mixRamp;
};
} // namespace synth
} // namespace synthyboy
