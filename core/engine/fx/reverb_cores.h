// SynthyBoy - engine: the networks of the reverb (Plate, Hall, Vintage, Space, Abyss). Original code, built from impulse response measurements (docs/dsp-knowledge/reverb.md).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>

#include "fx_dsp.h"
#include "synthyboy/reverb_model.h"
#include "vintage_rate.h"

namespace synthyboy
{
namespace synth
{
/** The knobs of the reverb, all as positions 0 .. 1 but the pre-delay (seconds) and the type. */
struct ReverbSettings
{
    float mix = 0.2f, size = 0.35f, decay = 0.35f, predelay = 0.0f, lowCut = 0.0f, highCut = 0.35f, tone = 0.7f, shape = 0.7f, rate = 0.25f, width = 0.2f, scaleA = 0.7f, scaleB = 0.7f;
    int type = reverbmodel::kHall;
};

/** A delay ring on borrowed zeroed storage. The storage holds the longest delay of the knobs, the ring only what the present setting needs: it grows by doubling (the older half is the
    copy that keeps every age readable), so a short setting touches little memory. All rings of a core share one sample counter. */
struct ReverbRing
{
    float* p = nullptr;
    uint32_t mask = 63;
    uint32_t capacity = 64;

    static uint32_t sizeFor (double samples) noexcept
    {
        uint32_t n = 64;
        while (n < samples + 4.0)
            n <<= 1;
        return n;
    }
    /** Takes `samples` of the storage at `base + at`; a null base only measures. */
    void place (float* base, size_t& at, double samples) noexcept
    {
        capacity = sizeFor (samples);
        mask = 63;
        p = base != nullptr ? base + at : nullptr;
        at += capacity;
    }
    void need (float samples) noexcept
    {
        while (static_cast<float> (mask) < samples + 3.0f && mask + 1 < capacity)
        {
            std::memcpy (p + mask + 1, p, (static_cast<size_t> (mask) + 1) * sizeof (float));
            mask = 2 * mask + 1;
        }
    }
    void clear() noexcept
    {
        std::memset (p, 0, (static_cast<size_t> (mask) + 1) * sizeof (float));
        mask = 63;
    }
    /** Clears at most `left` floats of the ring from its far end; true when only the shortest length is left. The ring is not played meanwhile. `done`: how far the ring being wiped is. */
    bool wipe (size_t& done, size_t& left) noexcept
    {
        while (mask > 63 && left > 0)
        {
            const size_t half = (static_cast<size_t> (mask) + 1) / 2, count = std::min (half - done, left);
            std::memset (p + half + done, 0, count * sizeof (float));
            left -= count;
            done += count;
            if (done == half)
            {
                done = 0;
                mask >>= 1;
            }
        }
        return mask <= 63;
    }
    float& at (uint32_t t) const noexcept { return p[t & mask]; }
    float linear (uint32_t t, float delay) const noexcept
    {
        const int i = static_cast<int> (delay);
        const float a = at (t - static_cast<uint32_t> (i)), b = at (t - static_cast<uint32_t> (i) - 1);
        return a + (delay - static_cast<float> (i)) * (b - a);
    }
};

/** The two shelves behind the Low Cut and High Cut knobs of Hall, Space, Abyss and Vintage: second order shelves of Q 0.3, both -24 x^2 dB, at 90 + 270 x Hz (low) and 3333 - 1000 x^2 Hz
    (high). They sit inside the loops, so every pass is filtered again. */
class ReverbShelves
{
public:
    struct State { float lo1 = 0.0f, lo2 = 0.0f, hi1 = 0.0f, hi2 = 0.0f; };
    void set (double sampleRate, float lowCut, float highCut) noexcept
    {
        low = shelf (sampleRate, 90.0 + 270.0 * lowCut, -24.0 * lowCut * lowCut, false);
        high = shelf (sampleRate, 3333.0 - 1000.0 * highCut * highCut, -24.0 * highCut * highCut, true);
        lowOn = lowCut > 0.0f;
        highOn = highCut > 0.0f;
    }
    float step (float x, State& s) const noexcept
    {
        if (lowOn) x = low.step (x, s.lo1, s.lo2);
        if (highOn) x = high.step (x, s.hi1, s.hi2);
        return x;
    }

private:
    struct Section
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float step (float x, float& z1, float& z2) const noexcept
        {
            const float y = b0 * x + z1;
            z1 = flushDenormal (b1 * x - a1 * y + z2);
            z2 = flushDenormal (b2 * x - a2 * y);
            return y;
        }
    };
    static Section shelf (double sampleRate, double hz, double gainDb, bool isHigh) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = 6.283185307179586 * std::min (hz / sampleRate, 0.49);
        const double c = isHigh ? -std::cos (w) : std::cos (w), root = 2.0 * std::sqrt (A) * std::sin (w) / (2.0 * 0.3), odd = isHigh ? -1.0 : 1.0;
        const double inv = 1.0 / ((A + 1.0) + (A - 1.0) * c + root);
        Section s;
        s.b0 = static_cast<float> (A * ((A + 1.0) - (A - 1.0) * c + root) * inv);
        s.b1 = static_cast<float> (odd * 2.0 * A * ((A - 1.0) - (A + 1.0) * c) * inv);
        s.b2 = static_cast<float> (A * ((A + 1.0) - (A - 1.0) * c - root) * inv);
        s.a1 = static_cast<float> (odd * -2.0 * ((A - 1.0) + (A + 1.0) * c) * inv);
        s.a2 = static_cast<float> (((A + 1.0) + (A - 1.0) * c - root) * inv);
        return s;
    }
    Section low, high;
    bool lowOn = false, highOn = false;
};

/** A triangle of -1 .. 1 that starts at 1. */
struct ReverbTriangle
{
    double phase = 0.0, inc = 0.0;
    /** The value now; the phase moves on only while the network sounds (the measured sweeps wait in silence). */
    float next (bool active) noexcept
    {
        const double v = std::fabs (4.0 * phase - 2.0) - 1.0;
        if (active) phase += inc;
        if (phase >= 1.0) phase -= std::floor (phase);
        return static_cast<float> (v);
    }
};

/** A length multiplier that follows its target with 65 ms. */
struct ReverbGlide
{
    float now = 1.0f, target = 1.0f, k = 0.0f;
    void prepare (double sampleRate) noexcept { k = static_cast<float> (1.0 - std::exp (-1.0 / (0.065 * sampleRate))); }
    bool moving() const noexcept { return now != target; }
    void step (int n = 1) noexcept
    {
        now += (target - now) * (n == 1 ? k : 1.0f - std::pow (1.0f - k, static_cast<float> (n)));
        if (std::fabs (target - now) < 1.0e-3f * target) now = target;
    }
};

// ---------------------------------------------------------------------------------------------------------------------------------- Plate
/** Static plate: a low and a high cut, six all-passes and one short stage per side, then five parallel recirculating lines per side. */
class ReverbPlate
{
public:
    void layout (float* base, size_t& at, double sampleRate) noexcept
    {
        rate = static_cast<float> (sampleRate / 48000.0);
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 7; ++k)
                in[c][k].place (base, at, (k < 6 ? kIn[c][k] : 727.0) * rate);
            for (int k = 0; k < 5; ++k)
                line[c][k].place (base, at, kLong[c][k] * rate);
        }
        sr = sampleRate;
    }
    template<class F> void eachRing (F&& f) noexcept { for (auto& c : in) for (auto& q : c) f (q); for (auto& c : line) for (auto& q : c) f (q); }
    void clear() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            for (auto& r : in[c]) r.clear();
            for (auto& r : line[c]) r.clear();
        }
        for (auto& z : cut) z = 0.0f;
        for (auto& side : lp) for (float& z : side) z = 0.0f;
        fresh = true;
    }
    void set (const ReverbSettings& p) noexcept
    {
        const float rest = 1.0f - p.size, r2 = rest * rest;
        shape = 1.0f - r2 * r2 * r2;
        loop = 0.97f * shape;
        damp = 0.8f * p.rate * p.rate;
        width = p.width;
        lowK = onePole (reverbmodel::plateLowCutHz (p.lowCut));
        highK = onePole (reverbmodel::plateHighCutHz (p.highCut));
        open = p.highCut < 0.985f ? 1.0f : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 7; ++k)
            {
                inLen[c][k] = static_cast<int> (std::lround ((k < 6 ? kIn[c][k] : 727.0f) * rate));
                in[c][k].need (static_cast<float> (inLen[c][k]));
            }
            for (int k = 0; k < 5; ++k)
            {
                goal[c][k] = std::round ((kLong[c][k] - (kLong[c][k] - kShort[c][k]) * (1.0f - shape)) * rate);
                line[c][k].need (goal[c][k]);
                if (fresh) len[c][k] = goal[c][k];
            }
        }
        fresh = false;
        glideK = static_cast<float> (1.0 - std::exp (-1.0 / (0.065 * sr)));
    }
    void step (float l, float r, float& outL, float& outR) noexcept
    {
        float x = 0.5f * (l + r) * open;
        x -= pole (pole (x, lowK, 0), lowK, 1);
        x = pole (pole (x, highK, 2), highK, 3);
        float y[2];
        for (int c = 0; c < 2; ++c)
        {
            float v = x;
            for (int k = 0; k < 6; ++k)
            {
                const float d = in[c][k].at (t - static_cast<uint32_t> (inLen[c][k])), w = flushDenormal (v + kApGain * d);
                in[c][k].at (t) = w;
                v = d - kApGain * w;
            }
            {
                const float d = in[c][6].at (t - static_cast<uint32_t> (inLen[c][6])), w = flushDenormal (v + 0.682f * d);
                in[c][6].at (t) = w;
                v = w - 0.558f * d;
            }
            float sum = 0.0f;
            for (int k = 0; k < 5; ++k)
            {
                float& now = len[c][k];
                if (now != goal[c][k])
                {
                    now += (goal[c][k] - now) * glideK;
                    if (std::fabs (goal[c][k] - now) < 0.01f) now = goal[c][k];
                }
                // the line repeats one sample earlier than its first tap
                sum += line[c][k].linear (t, now);
                const float fb = lp[c][k] = flushDenormal ((1.0f - damp) * line[c][k].linear (t, now - 1.0f) + damp * lp[c][k]);
                line[c][k].at (t) = flushDenormal (v + loop * fb);
            }
            y[c] = kOut * sum;
        }
        ++t;
        const float own = 0.5f + 0.5f * width, other = 0.5f - 0.5f * width;
        outL = own * y[0] + other * y[1];
        outR = own * y[1] + other * y[0];
    }

private:
    static constexpr float kApGain = 0.68f, kOut = 0.3523f;
    static constexpr float kIn[2][6] = { { 557, 593, 631, 673, 719, 757 }, { 587, 617, 659, 701, 751, 797 } };
    static constexpr float kShort[2][5] = { { 816, 861, 922, 978, 1046 }, { 818, 877, 929, 997, 1049 } };
    static constexpr float kLong[2][5] = { { 2015, 2128.45f, 2279, 2415.51f, 2585.65f }, { 2011.45f, 2158.49f, 2286.0f, 2452.45f, 2579.8f } };
    float onePole (float hz) const noexcept
    {
        const double w = std::tan (3.141592653589793 * std::min (static_cast<double> (hz) / sr, 0.4999));
        return static_cast<float> (w / (1.0 + w));
    }
    float pole (float x, float k, int i) noexcept
    {
        const float v = (x - cut[i]) * k, y = v + cut[i];
        cut[i] = flushDenormal (y + v);
        return y;
    }
    ReverbRing in[2][7], line[2][5];
    int inLen[2][7] = {};
    float len[2][5] = {}, goal[2][5] = {}, lp[2][5] = {}, cut[4] = {};
    float rate = 1.0f, shape = 0.0f, loop = 0.0f, damp = 0.0f, width = 1.0f, lowK = 0.0f, highK = 1.0f, open = 1.0f, glideK = 0.0f;
    double sr = 48000.0;
    uint32_t t = 0;
    bool fresh = true;
};

// ---------------------------------------------------------------------------------------------------------------------------------- Hall
/** Two chains of three all-passes, each fed back into the other side: lengths x 2^(5 Size), fall time 0.2 s x 2^(10 Decay), a 0.5 Hz sweep of the all-passes by Width. */
class ReverbHall
{
public:
    void layout (float* base, size_t& at, double sampleRate) noexcept
    {
        sr = sampleRate;
        sweep = static_cast<float> (0.0019535 * sr);
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 3; ++k)
                ap[c][k].place (base, at, 32.0 * kAp[c][k] * sr + sweep);
            back[c].place (base, at, 32.0 * kBack[c] * sr);
        }
        mul.prepare (sr);
    }
    template<class F> void eachRing (F&& f) noexcept { for (auto& c : ap) for (auto& q : c) f (q); for (auto& q : back) f (q); }
    void clear() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            for (auto& r : ap[c]) r.clear();
            back[c].clear();
            tone[c] = {};
            held[c] = 0.0f;
            for (float& y : apY[c]) y = 0.0f;
        }
        lfoC = 1.0;
        lfoS = 0.0;
        fresh = true;
    }
    void settle() noexcept { startSettled = true; }
    void set (const ReverbSettings& p) noexcept
    {
        mul.target = std::exp2 (5.0f * p.size);
        if (fresh)
            mul.now = startSettled ? mul.target : std::exp2 (5.0f * kStartSize);
        fresh = false;
        depth = sweep * p.width;
        const double w = 6.283185307179586 * (2.0 * p.rate) / sr;
        stepC = std::cos (w);
        stepS = std::sin (w);
        shelves.set (sr, p.lowCut, p.highCut);
        for (int c = 0; c < 2; ++c)
        {
            // the feedback into a side is the loss over the length of the chain it comes from
            gain[c] = std::exp (-kLoss[c] * mul.target * std::exp2 (-10.0f * p.decay));
            const float longest = std::max (mul.now, mul.target);
            for (int k = 0; k < 3; ++k)
                ap[c][k].need (static_cast<float> (kAp[c][k] * sr) * longest + depth + 2.0f);
            back[c].need (static_cast<float> (kBack[c] * sr) * longest + 2.0f);
        }
        place();
    }
    void step (float l, float r, float& outL, float& outR) noexcept
    {
        const float level = std::max (std::max (std::fabs (l), std::fabs (r)), std::max (std::fabs (held[0]), std::fabs (held[1])));
        const bool active = level > kRackRestLevel;
        if (active && mul.moving())
        {
            mul.step();
            place();
        }
        const float s = static_cast<float> (lfoS), c0 = static_cast<float> (lfoC);
        if (active && depth > 0.0f)
        {
            const double nc = lfoC * stepC - lfoS * stepS;
            lfoS = lfoS * stepC + lfoC * stepS;
            lfoC = nc;
        }
        const float x[2] = { l, r };
        float u[2];
        for (int c = 0; c < 2; ++c)
        {
            float v = shelves.step (x[c] + gain[c] * back[c].linear (t, backLen[c]), tone[c]);
            for (int k = 0; k < 3; ++k)
            {
                float d = apLen[c][k];
                if (depth > 0.0f)
                    d = std::max (d + (c == 0 ? depth : -depth) * (kSweepC[k] * s + kSweepS[k] * c0), 1.0f);
                const int i = static_cast<int> (d);
                const float f = d - static_cast<float> (i), x0 = ap[c][k].at (t - static_cast<uint32_t> (i)), x1 = ap[c][k].at (t - static_cast<uint32_t> (i) - 1);
                const float z = apY[c][k] = flushDenormal ((1.0f - f) / (1.0f + f) * (x0 - apY[c][k]) + x1);
                const float w = flushDenormal (v + kGain * z);
                ap[c][k].at (t) = w;
                v = z - kGain * w;
            }
            u[c] = v;
        }
        back[0].at (t) = u[1];
        back[1].at (t) = u[0];
        ++t;
        outL = held[0];
        outR = held[1];
        held[0] = u[0];
        held[1] = u[1];
    }

private:
    void place() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 3; ++k)
                apLen[c][k] = static_cast<float> (kAp[c][k] * sr) * mul.now;
            backLen[c] = static_cast<float> (kBack[c] * sr) * mul.now + 1.0f;
        }
    }
    static constexpr float kGain = 0.625f, kStartSize = 0.42f;
    static constexpr double kAp[2][3] = { { 0.013620, 0.017160, 0.021621 }, { 0.012134, 0.015288, 0.019262 } };   // seconds at Size 0
    static constexpr double kBack[2] = { 28.858 / 48000.0, 32.39 / 48000.0 };                                      // into the left, into the right
    static constexpr float kLoss[2] = { 1.6297f, 1.8293f };
    // cos and sin of the start phases -0.187 - 0.451 k of the three sweeps (the right side is the opposite)
    static constexpr float kSweepC[3] = { 0.982566f, 0.803243f, 0.462844f }, kSweepS[3] = { -0.185912f, -0.595652f, -0.886440f };
    ReverbRing ap[2][3], back[2];
    ReverbShelves shelves;
    ReverbShelves::State tone[2];
    ReverbGlide mul;
    float apLen[2][3] = {}, apY[2][3] = {}, backLen[2] = {}, gain[2] = {}, held[2] = {};
    float depth = 0.0f, sweep = 0.0f;
    double sr = 48000.0, lfoC = 1.0, lfoS = 0.0, stepC = 1.0, stepS = 0.0;
    uint32_t t = 0;
    bool fresh = true, startSettled = false;
};

// ---------------------------------------------------------------------------------------------------------------------------------- Space
/** One loop: input line -> shelves -> two all-passes -> output, and back through a second line. The network runs at 44.1 kHz whatever the host does (lengths 8192, 2352 and 3792 samples x Size);
    at a host rate of 44.1 kHz it needs no conversion. Sources: docs/dsp-knowledge/reverb.md. */
class ReverbSpace
{
public:
    void layout (float* base, size_t& at, double sampleRate) noexcept
    {
        same = std::fabs (sampleRate - kInner) < 1.0;
        rate.prepare (sampleRate, kInner, true);
        wait = same ? 0.0f : static_cast<float> (std::max (0.0, std::round ((kTransport - 1.0 - rate.latencySamples()) * kInner / sampleRate)));
        input.place (base, at, kTransport + kLoop + 2.0);
        loop.place (base, at, kLoop + 2.0);
        for (int k = 0; k < 2; ++k) ap[k].place (base, at, kAp[k] + 2.0);
        size.prepare (kInner);
    }
    template<class F> void eachRing (F&& f) noexcept { f (input); f (loop); for (auto& q : ap) f (q); }
    void clear() noexcept
    {
        rate.reset();
        input.clear();
        loop.clear();
        for (auto& r : ap) r.clear();
        tone = {};
        held = 0.0f;
        tri.phase = 0.0;
        fresh = true;
    }
    void set (const ReverbSettings& p) noexcept
    {
        size.target = p.size;
        if (fresh) size.now = p.size;
        fresh = false;
        gain = p.decay;
        depth = 0.5f * 0.05f * kLoop * p.width;
        tri.inc = 5.5125 * p.rate / kInner;
        shelves.set (kInner, p.lowCut, p.highCut);
        const float longest = std::max (size.now, size.target), of = longest <= 0.0f ? 1.0f : longest;   // at Size 0 the lines run at their full length
        input.need (wait + of * kLoop + 2.0f);
        loop.need (of * kLoop + 2.0f);
        for (int k = 0; k < 2; ++k) ap[k].need (kAp[k] * of + 2.0f);
        place();
    }
    float step (float l, float r) noexcept
    {
        const float x = 0.5f * (l + r);
        if (same) return tick (x);
        float a = 0.0f, b = 0.0f;
        rate.process (x, [this] (float in, float& outL, float& outR) noexcept { outL = outR = tick (in); }, a, b);
        return a;
    }

private:
    float tick (float x) noexcept
    {
        if (size.moving())
        {
            size.step();
            place();
        }
        const bool active = std::max (std::fabs (x), std::fabs (held)) > kRackRestLevel;
        input.at (t) = x;
        const float moved = depth > 0.0f ? depth * (1.0f - tri.next (active)) : 0.0f;
        const float in = input.linear (t, std::max (wait + len - moved, 0.0f));
        float v = shelves.step (in + gain * loop.linear (t, len), tone);
        for (int k = 1; k >= 0; --k)
        {
            const float d = ap[k].linear (t, apLen[k]), w = flushDenormal (v - 0.625f * d);
            ap[k].at (t) = w;
            v = 0.625f * w + d;
        }
        loop.at (t) = v;
        ++t;
        const float out = held;
        held = v;
        return out;
    }
    void place() noexcept
    {
        const float of = size.now <= 0.0f ? 1.0f : size.now;
        len = std::max (of * kLoop, 1.0f);
        for (int k = 0; k < 2; ++k) apLen[k] = std::max (kAp[k] * of, 1.0f);
    }
    static constexpr double kInner = 44100.0, kTransport = 303.9;   // the measured delay of the conversion there and back, host frames
    static constexpr float kLoop = 8192.0f, kAp[2] = { 2352.0f, 3792.0f };
    VintageRate rate;
    ReverbRing input, loop, ap[2];
    ReverbShelves shelves;
    ReverbShelves::State tone;
    ReverbTriangle tri;
    ReverbGlide size;
    float apLen[2] = { 1.0f, 1.0f };
    float len = 1.0f, wait = 0.0f, gain = 0.0f, depth = 0.0f, held = 0.0f;
    uint32_t t = 0;
    bool fresh = true, same = false;
};

// ---------------------------------------------------------------------------------------------------------------------------------- Abyss
/** One chain of 24 (or 12) all-passes per side, fed one sample later by the mean of both ends: five length patterns (Shape), lengths x (1 + 10 Size^2), and a sweep that stretches every all-pass alike. */
class ReverbAbyss
{
public:
    static constexpr int kMost = 24;
    void layout (float* base, size_t& at, double sampleRate) noexcept
    {
        sr = sampleRate;
        rate = static_cast<float> (sampleRate / 48000.0);
        for (int k = 0; k < kMost; ++k)
        {
            float longest = 0.0f;
            for (const auto& pattern : reverbmodel::kAbyssLengths)
                longest = std::max ({ longest, pattern[0][k], pattern[1][k] });
            for (int c = 0; c < 2; ++c)
                ring[c][k].place (base, at, (11.0 * longest + kSweep) * rate + 2.0);
        }
        size.prepare (sr);
        blockK = static_cast<float> (1.0 - 2.0 * 3.141592653589793 * 60.0 / sr / (1.0 + 3.141592653589793 * 60.0 / sr));
    }
    template<class F> void eachRing (F&& f) noexcept { for (auto& c : ring) for (auto& q : c) f (q); }
    void clear() noexcept
    {
        for (auto& side : ring)
            for (auto& r : side) r.clear();
        for (int c = 0; c < 2; ++c)
        {
            tone[c] = {};
            last[c] = blockX[c] = blockY[c] = 0.0f;
        }
        tri.phase = 0.0;
        fresh = true;
    }
    void set (const ReverbSettings& p) noexcept
    {
        size.target = p.size;
        if (fresh) size.now = p.size;
        const int next = std::min (static_cast<int> (5.0f * p.shape), 4);
        if (next != pattern && ! fresh)
            for (auto& side : ring)
                for (auto& r : side) r.clear();
        pattern = next;
        fresh = false;
        count = pattern < 3 ? 24 : 12;
        gain = p.decay;
        const float x = 2.0f * p.tone - 1.0f;
        sign = x < 0.0f ? 1.0f : -1.0f;
        ap = x < 0.0f ? 0.86f - 0.1f * x * x * x : 0.91f + 0.07f * x * x * x;
        const float w3 = p.width * p.width * p.width;
        depth = p.width > 0.0f ? 0.5f * (kSweep * w3 * w3 * w3 + 0.048f) * rate : 0.0f;   // 0.8 s x Width^9, and a floor of a microsecond
        const double r6 = std::pow (static_cast<double> (p.rate), 6.0);
        tri.inc = p.rate > 0.0f ? (0.0264 + 22300.0 * r6 * r6) / sr : 0.0;
        shelves.set (sr, p.lowCut, p.highCut);
        place();
    }
    void step (float l, float r, float& outL, float& outR) noexcept
    {
        const bool gliding = size.moving();
        if (gliding)
        {
            size.step();
            place();
        }
        const float x = 0.5f * (l + r), back = gain * 0.5f * (last[0] + last[1]);   // both sides are fed by their mean
        const bool active = std::max (std::max (std::fabs (l), std::fabs (r)), std::max (std::fabs (last[0]), std::fabs (last[1]))) > kRackRestLevel;
        float out[2];
        const float moved = depth > 0.0f ? depth * (1.0f + tri.next (active)) : 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            float d[kMost];
            for (int k = 0; k < count; ++k)
            {
                const ReverbRing& q = ring[c][k];
                const float total = moved + (gliding ? frac[c][k] : 0.0f);
                const int w = static_cast<int> (total);
                const float ff = total - static_cast<float> (w);
                const uint32_t i = t - static_cast<uint32_t> (w) - static_cast<uint32_t> (len[c][k]);
                const float a = q.at (i);
                d[k] = sign * (a + ff * (q.at (i - 1) - a));
            }
            float v = shelves.step (x, tone[c]) + back;
            const float y = v - blockX[c] + blockK * blockY[c];
            blockX[c] = v;
            blockY[c] = flushDenormal (y);
            v = y;
            for (int k = 0; k < count; ++k)
            {
                const float w = flushDenormal (v - ap * d[k]);
                ring[c][k].at (t) = w;
                v = ap * w + d[k];
            }
            out[c] = last[c];
            last[c] = v;
        }
        ++t;
        outL = out[0];
        outR = out[1];
    }

private:
    void place() noexcept
    {
        const float mul = (1.0f + 10.0f * size.now * size.now) * rate;
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < count; ++k)
            {
                const float exact = std::max (reverbmodel::kAbyssLengths[pattern][c][k] * mul - 1.0f, 1.0f);
                len[c][k] = static_cast<int> (exact);
                frac[c][k] = exact - static_cast<float> (len[c][k]);
                ring[c][k].need (static_cast<float> (len[c][k]) + 2.0f * depth + 3.0f);
            }
    }
    static constexpr float kSweep = 38400.0f;
    ReverbRing ring[2][kMost];
    ReverbShelves shelves;
    ReverbShelves::State tone[2];
    ReverbTriangle tri;
    ReverbGlide size;
    int len[2][kMost] = {}, count = 24, pattern = 0;
    float frac[2][kMost] = {};
    float last[2] = {}, blockX[2] = {}, blockY[2] = {}, blockK = 0.99f, rate = 1.0f, gain = 0.0f, sign = 1.0f, ap = 0.9f, depth = 0.0f;
    double sr = 48000.0;
    uint32_t t = 0;
    bool fresh = true;
};

// ---------------------------------------------------------------------------------------------------------------------------------- Vintage
/** The figure eight tank of J. Dattorro (Effect Design Part 1, JAES 45 (9), 1997, Fig. 1 and Table 2) at its own clock of 29761 Hz, with every length scaled by Scale A (tank) and
    Scale B (input), a one pole damping by Decay, the tank gain on Size, the input diffusion on Tone and Shape. */
class ReverbVintage
{
public:
    void layout (float* base, size_t& at, double sampleRate) noexcept
    {
        sr = sampleRate;
        rate.prepare (sr);
        wakeFrames = static_cast<int> (147 + 146 * std::max (sr, 44100.0) / VintageRate::kRate);
        const auto place = [&] (DelayLine& d, int samples)
        {
            const int n = DelayLine::storageSize (samples);
            if (base != nullptr) d.bind (base + at, n);
            at += static_cast<size_t> (n);
        };
        for (int i = 0; i < 4; ++i) place (in[i], 2 * kIn[i] + 4);
        for (int b = 0; b < 2; ++b)
        {
            place (modAp[b], kMod[b] + 24);
            place (d1[b], 2 * kD1[b] + 4);
            place (ap2[b], 2 * kAp[b] + 4);
            place (d2[b], 2 * kD2[b] + 4);
        }
    }
    void clear() noexcept
    {
        for (auto& d : in) d.reset();
        for (int b = 0; b < 2; ++b)
        {
            modAp[b].reset(); d1[b].reset(); ap2[b].reset(); d2[b].reset();
            damp[b] = feed[b] = tapState[b] = heldDry[b] = 0.0f;
        }
        tone = {};
        rate.reset();
        lfoC = 1.0;
        lfoS = 0.0;
        wake = wakeFrames;
    }
    /** The delay (samples) of the output line that makes the transport of the clock conversion the measured one. */
    float transport() const noexcept
    {
        return static_cast<float> (147.0 + std::floor (146.0 * sr / VintageRate::kRate) + 15.0 * sr / VintageRate::kRate - rate.latencySamples());
    }
    void set (const ReverbSettings& p) noexcept
    {
        // the shelves of the other networks, computed for 44.1 kHz and run at the clock of the tank
        shelves.set (44100.0, p.lowCut, p.highCut);
        const auto active = [] (int maximum, float scale) { return scale >= 1.0f ? maximum : std::max (12, static_cast<int> ((maximum - 1) * scale)); };
        // the full length read position wraps inside each active delay
        const auto wrapped = [&] (int maximum, float scale, int output = 0)
        {
            const int length = active (maximum, scale), behind = maximum - static_cast<int> (output * scale), offset = length - behind % length;
            return output && offset == length ? 0 : offset;
        };
        const auto delayed = [] (int n) { return std::max (1, n - 1); };
        for (int i = 0; i < 4; ++i) inTap[i] = delayed (wrapped (2 * kIn[i], p.scaleB));
        inGain[0] = p.tone;
        inGain[1] = p.shape;
        modGain = -p.shape;
        tank = p.size;
        fixGain = std::clamp (tank + 0.15f, 0.25f, 0.5f);
        dampK = p.decay;
        depth = 16.0f * p.width;
        angle = 2.0 * 3.14159265358979323846 * 16.0 / 44100.0 * p.rate * p.rate;
        for (int b = 0; b < 2; ++b)
        {
            d1Tap[b] = std::max (1, active (2 * kD1[b], p.scaleA));
            ap2Tap[b] = delayed (wrapped (2 * kAp[b], p.scaleA));
            // the write has already advanced the line when the cross-feedback return is read
            d2Tap[b] = delayed (b == 0 ? active (2 * kD2[b], p.scaleA) : wrapped (2 * kD2[b], p.scaleA));
        }
        static constexpr int out[2][7] = { { 266, 2974, 1913, 1996, 1990, 187, 1066 }, { 353, 3627, 1228, 2673, 2111, 335, 121 } };
        for (int c = 0; c < 2; ++c)
        {
            const int b = 1 - c;
            const int lines[] = { kD1[b], kD1[b], kAp[b], kD2[b], kD1[c], kAp[c], kD2[c] };
            for (int i = 0; i < 7; ++i)
                outTap[c][i] = std::max (1, wrapped (2 * lines[i], p.scaleA, out[c][i]));
        }
    }
    /** True once a signal has started the clock: a sub-threshold attack must not start the free running converter, and it keeps its phase through silence and the tail. */
    bool running (float l, float r) const noexcept { return wake != wakeFrames || std::max (std::fabs (l), std::fabs (r)) > 1.0e-8f; }
    void step (float l, float r, float& outL, float& outR) noexcept
    {
        outL = outR = 0.0f;
        if (! running (l, r))
            return;
        if (wake == wakeFrames)
        {
            // the modulation clock leads the first input tick at wake-up
            lfoC = std::cos (15.0 * angle);
            lfoS = std::sin (15.0 * angle);
        }
        const double dc = std::cos (angle), ds = std::sin (angle);
        rate.process (0.5f * (l + r), [&] (float x, float& wl, float& wr)
        {
            tick (shelves.step (x, tone), wl, wr);
            const double next = lfoC * dc - lfoS * ds;
            lfoS = lfoS * dc + lfoC * ds;
            lfoC = next;
        }, outL, outR);
    }
    /** While the clock starts, the output is the dry signal of the sample before. */
    void startOutput (float l, float r, float& wetL, float& wetR) noexcept
    {
        if (wake <= 0)
            return;
        wetL = heldDry[0];
        wetR = heldDry[1];
        heldDry[0] = l;
        heldDry[1] = r;
        if (running (l, r)) --wake;
    }

private:
    static constexpr int kIn[4] = { 142, 107, 379, 277 }, kMod[2] = { 672, 908 }, kD1[2] = { 4453, 4217 }, kAp[2] = { 1800, 2656 }, kD2[2] = { 3720, 3163 };
    /** Schroeder all-pass w = x - c z, y = z + c w on a tap read before the write. */
    static float allPass (DelayLine& line, float x, int tap, float c) noexcept
    {
        const float z = line.readInt (tap), w = x - c * z;
        line.push (flushDenormal (w));
        return z + c * w;
    }
    void tick (float x, float& outL, float& outR) noexcept
    {
        for (int i = 0; i < 4; ++i)
            x = allPass (in[i], x, inTap[i], inGain[i / 2]);
        float branch[2];
        for (int b = 0; b < 2; ++b)
        {
            const float delay = static_cast<float> (kMod[b]) + depth * static_cast<float> (b == 0 ? lfoS : lfoC) - 1.0f;
            const int i = static_cast<int> (delay);
            // fourth order expansion of the all-pass interpolator about half a tick: its small end point offsets are there on a stationary tap too
            const float s = (1.0f - 2.0f * (delay - static_cast<float> (i))) / 3.0f, eta = (4.0f / 3.0f) * (1.0f + s * (1.0f + s * (1.0f + s * (1.0f + s)))) - 1.0f;
            const float z = tapState[b] = flushDenormal (eta * (modAp[b].readInt (i) - tapState[b]) + modAp[b].readInt (i + 1));
            const float w = x + feed[1 - b] - modGain * z;
            modAp[b].push (flushDenormal (w));
            d1[b].push (flushDenormal (z + modGain * w));
            damp[b] = flushDenormal (damp[b] + dampK * (d1[b].readInt (d1Tap[b]) - damp[b]));
            d2[b].push (flushDenormal (allPass (ap2[b], damp[b] * tank, ap2Tap[b], fixGain)));
            branch[b] = d2[b].readInt (d2Tap[b]);
        }
        for (int b = 0; b < 2; ++b) feed[b] = branch[b] * tank;
        const auto output = [&] (int b, const int (&k)[7])
        {
            return 0.6f * (d1[b].readInt (k[0]) + d1[b].readInt (k[1]) - ap2[b].readInt (k[2]) + d2[b].readInt (k[3])
                           - d1[1 - b].readInt (k[4]) - ap2[1 - b].readInt (k[5]) - d2[1 - b].readInt (k[6]));
        };
        outL = output (1, outTap[0]);
        outR = output (0, outTap[1]);
    }
    VintageRate rate;
    DelayLine in[4], modAp[2], d1[2], ap2[2], d2[2];
    ReverbShelves shelves;
    ReverbShelves::State tone;
    int inTap[4] = {}, d1Tap[2] = {}, ap2Tap[2] = {}, d2Tap[2] = {}, outTap[2][7] = {};
    float inGain[2] = {}, modGain = 0.0f, fixGain = 0.5f, tank = 0.5f, dampK = 1.0f, depth = 0.0f, damp[2] = {}, feed[2] = {}, tapState[2] = {}, heldDry[2] = {};
    double sr = 48000.0, angle = 0.0, lfoC = 1.0, lfoS = 0.0;
    int wakeFrames = 0, wake = 0;
};
} // namespace synth
} // namespace synthyboy
