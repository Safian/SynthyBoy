// SynthyBoy - core/filters-extra: the Comb, Flange and Phase filters at the double rate (loop_filter.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/filters/loop_filter.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "filter_lanes.h"
#include "half_band.h"

namespace synthyboy::filters
{
namespace
{
constexpr float kLoopClip = 5.0f / 9.0f;     // of the unit of the drive cubic (its largest output is 2 / 3)
constexpr float kBranchOctaves = 128.0f / 12.0f;
constexpr float kDcHz = 1.0f;

template <class V, class L> V load (const L& a) noexcept { return V::set (a.v[0], a.v[1]); }
template <class V, class L> void store (L& a, V x) noexcept { a.v[0] = x.get (0); a.v[1] = x.get (1); }
template <class V> V clip (V x) noexcept { return V::all (kLoopClip) * V::clampedOne (x * V::all (1.0f / kLoopClip)); }
} // namespace

bool LoopFilter::covers (int type) noexcept
{
    return type >= static_cast<int> (FilterType::CmbL) && type <= static_cast<int> (FilterType::PhsHL);
}

bool LoopFilter::needsDelay (int type) noexcept { return covers (type); }   // (the Flange Phase styles are of a Phase type)

void LoopFilter::prepare (double sampleRate, bool doubleRate) noexcept
{
    doubled_ = doubleRate && sampleRate < 64000.0;
    rate_ = static_cast<float> (sampleRate * (doubled_ ? 2.0 : 1.0));
    const float t = kPi * kDcHz / rate_;
    dcB_ = 1.0f / (1.0f + t);
    dcA_ = (1.0f - t) * dcB_;
    line_ = nullptr;
    frames_ = 0;
    type_ = -1;
    reset();
}

void LoopFilter::attach (float* memory, size_t floats) noexcept
{
    line_ = memory;
    frames_ = memory != nullptr ? static_cast<int> (floats / 2) : 0;
    write_ = filled_ = 0;
}

void LoopFilter::reset() noexcept
{
    st_ = State {};
    hb_ = HalfBand {};
    write_ = filled_ = 0;   // what was not written since is read as silence
    snap();
}

void LoopFilter::snap() noexcept
{
    std::copy (std::begin (target_), std::end (target_), std::begin (cur_));
    left_ = 0;
}

/** The coefficients that follow the cutoff. */
void LoopFilter::frequencyCoefs (float hz, float* c) const noexcept
{
    const float f = std::max (kStageCutoffMinHz, std::min (hz, kStageCutoffMaxHz));
    // the one pole stages make two steps per sample; their frequency goes up to half the rate
    auto step = [&] (float x) noexcept
    {
        const float h = kPi * 0.5f * std::min (x, 0.5f * rate_) / rate_, h2 = h * h;
        return 2.0f * h * (1.0f - h2 * (1.0f / 6.0f) * (1.0f - h2 * 0.05f * (1.0f - h2 * (1.0f / 42.0f))));
    };
    if (delay_)
        c[cDelay] = rate_ / f;
    if (sections_ > 0)
        c[cAllpass] = 1.0f - std::min (std::tan (kPi * std::min (f / rate_, 0.49f)), 0.5f * kPi);   // the end the reference gives it: from a tangent of 2 on the all pass grows by itself (only reached at the rate of the host)
    if (low_)
        c[cLow] = step (f * lowRatio_);
    if (high_)
        c[cHigh] = step (f * highRatio_);
}

void LoopFilter::set (int type, const FilterVariant& variant, const StageFilterParams& p, int rampSamples) noexcept
{
    using FT = FilterType;
    const auto t = static_cast<FT> (type);
    if (type != type_ || variant.stages != variant_.stages || variant.negative != variant_.negative || variant.branchFilter != variant_.branchFilter)
    {
        type_ = type;
        variant_ = variant;
        const bool phase = t == FT::PhsL || t == FT::PhsH || t == FT::PhsHL;
        const bool both = t == FT::CmbHL || t == FT::FlgHL || t == FT::PhsHL;
        const bool flangePhase = t == FT::PhsHL && variant.stages == 2;
        sections_ = phase ? variant.stages : 0;
        delay_ = ! phase || flangePhase;
        low_ = variant.branchFilter && (both || t == FT::CmbL || t == FT::FlgL || t == FT::PhsL);
        high_ = variant.branchFilter && ((both && delay_) || t == FT::CmbH || t == FT::FlgH || t == FT::PhsH);   // Phase 48 HL6 has the low pass only
        std::fill (std::begin (target_), std::end (target_), Lanes {});
        reset();
        rampSamples = 0;
    }
    const float r = std::max (0.0f, std::min (p.resonance, 1.0f)), v = std::max (0.0f, std::min (p.var, 1.0f)), mix = std::max (0.0f, std::min (p.mix, 1.0f));
    const bool both = t == FT::CmbHL || t == FT::FlgHL || t == FT::PhsHL;
    const bool comb = t == FT::CmbL || t == FT::CmbH || t == FT::CmbHL;
    const float sign = variant.negative ? -1.0f : 1.0f;
    lowRatio_ = std::exp2 ((both ? v : 2.0f * v - 1.0f) * kBranchOctaves);
    highRatio_ = both ? 1.0f / lowRatio_ : lowRatio_;
    for (int c = 0; c < 2; ++c)
    {
        float k[cCount] = {};
        k[cDrive] = stageDriveGain (p.drive) * kStageDriveKnee * (p.clean ? kStageCleanScale : 1.0f);
        const float out = 0.5f / (kStageDriveKnee * (p.clean ? kStageCleanScale : 1.0f));
        // the whole output is divided by 1 + r, the dry part of the mix too
        k[cDry] = out * (2.0f - mix) / (1.0f + r);
        k[cWet] = out * mix * sign;
        k[cIn] = comb ? r : 1.0f;
        k[cBack] = r * sign;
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

template <class V, bool Phase>
void LoopFilter::loop (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    V c[cCount];
    for (int i = 0; i < cCount; ++i)
        c[i] = load<V> (cur_[i]);
    V back = load<V> (st_.back), waiting = load<V> (st_.waiting), x1 = load<V> (st_.x), lowState = load<V> (st_.low), highState = load<V> (st_.high);
    V dcIn = load<V> (st_.dcIn), dcOut = load<V> (st_.dcOut), st2 = load<V> (st_.x2), ap[9];
    const int sections = sections_;
    for (int i = 0; i <= sections; ++i)
        ap[i] = load<V> (st_.allpass[i]);
    HalfBandUp<V> up;
    HalfBandDown<V> down;
    for (int i = 0; i < 3; ++i) { up.p0[i] = load<V> (hb_.up0[i]); down.p0[i] = load<V> (hb_.down0[i]); }
    for (int i = 0; i < 2; ++i) { up.p1[i] = load<V> (hb_.up1[i]); down.p1[i] = load<V> (hb_.down1[i]); }
    down.previousOdd = load<V> (hb_.previousOdd);
    const V half = V::all (0.5f), third = V::all (1.0f / 3.0f), dcA = V::all (dcA_), dcB = V::all (dcB_);
    const bool low = low_, high = high_, doubled = doubled_;
    float* const line = line_;
    const int frames = frames_;
    int write = write_, filled = filled_;

    // the read position of each side: whole samples and the four weights of the cubic interpolation (the same on both sides when the delays are)
    int whole[2] = { 1, 1 };
    V h[4];
    auto place = [&] (float dL, float dR) noexcept
    {
        float w[2][4];
        const float d[2] = { dL, dR };
        for (int s = 0; s < 2; ++s)
        {
            whole[s] = static_cast<int> (d[s]);
            const float f = d[s] - static_cast<float> (whole[s]), f2 = f * f, f3 = f2 * f;
            w[s][0] = 0.5f * (2.0f * f2 - f - f3);
            w[s][1] = 0.5f * (2.0f - 5.0f * f2 + 3.0f * f3);
            w[s][2] = 0.5f * (f + 4.0f * f2 - 3.0f * f3);
            w[s][3] = 0.5f * (f3 - f2);
        }
        for (int i = 0; i < 4; ++i)
            h[i] = V::set (w[0][i], w[1][i]);
    };
    auto read = [&] (int s, int age, float* a) noexcept   // the values of side s at the ages age - 1 .. age + 2
    {
        if (age + 2 > filled)
        {
            for (int i = 0; i < 4; ++i)
            {
                const int g = age - 1 + i;
                int at = write - (g - 1);
                at += at < 0 ? frames : 0;
                a[i] = g <= filled ? line[2 * at + s] : 0.0f;
            }
            return;
        }
        int at = write - (age - 2);
        at += at < 0 ? frames : 0;
        for (int i = 0; i < 4; ++i)
        {
            a[i] = line[2 * at + s];
            at = at == 0 ? frames - 1 : at - 1;
        }
    };
    auto allpass = [&] (V u) noexcept
    {
        // (z^-1 - a) / (1 - a z^-1) per section; the last input of a section is the last output of the one in front of it
        for (int i = 0; i < sections; ++i)
        {
            const V y = ap[i] + c[cAllpass] * (ap[i + 1] - u);
            ap[i] = u;
            u = y;
        }
        ap[sections] = u;
        return u;
    };
    auto branch = [&] (V u) noexcept
    {
        // the one pole stages of stage_filter.h, then the high pass at 1 Hz
        const V mean = half * (x1 + u);
        V y = u;
        if (low)
        {
            x1 = u;
            const V la = lowState, lb = la + c[cLow] * (mean - la);
            lowState = lb + c[cLow] * (u - lb);
            y = half * (la + lb);
        }
        if (high)
        {
            const V in = y, m = low ? half * (st2 + in) : mean;
            if (low)
                st2 = in;
            else
                x1 = in;
            const V la = highState, ha = m - la;
            const V lb = la + c[cHigh] * ha, hb = in - lb;
            highState = lb + c[cHigh] * hb;
            y = half * (ha + hb);
        }
        dcOut = dcA * dcOut + dcB * (y - dcIn);
        dcIn = y;
        return dcOut;
    };
    auto tick = [&] (V x) noexcept -> V
    {
        x = V::clampedOne (x * c[cDrive]);
        x = x - x * x * x * third;
        if constexpr (Phase)
        {
            const V w = allpass (clip (branch (x) + c[cBack] * back));
            back = w;
            return c[cDry] * x + c[cWet] * w;
        }
        else
        {
            float a[2][4];
            // the newest value in the line has the age 1
            read (0, whole[0], a[0]);
            read (1, whole[1], a[1]);
            V v = h[0] * V::set (a[0][0], a[1][0]) + h[1] * V::set (a[0][1], a[1][1]) + h[2] * V::set (a[0][2], a[1][2]) + h[3] * V::set (a[0][3], a[1][3]);
            if (sections > 0)
                v = allpass (clip (branch (v)));
            else
                v = branch (v);
            const V u = V::sanitized (clip (c[cIn] * x + c[cBack] * v));
            write = write + 1 == frames ? 0 : write + 1;
            line[2 * write] = u.get (0);
            line[2 * write + 1] = u.get (1);
            filled = std::min (filled + 1, frames - 1);
            const V y = waiting;
            waiting = c[cDry] * x + c[cWet] * v;
            return y;
        }
    };

    int left = left_;
    V inc[cCount];
    if (left > 0)
        for (int i = 0; i < cCount; ++i)
            inc[i] = load<V> (inc_[i]);
    const float longest = static_cast<float> (frames - 4);
    auto placeNow = [&]() noexcept { place (std::max (2.0f, std::min (c[cDelay].get (0), longest)), std::max (2.0f, std::min (c[cDelay].get (1), longest))); };
    if constexpr (! Phase)
        placeNow();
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
            for (int j = cAllpass; j < cCount; ++j) { a[j] = c[j].get (0); b[j] = c[j].get (1); }
            frequencyCoefs (cutL[i], a);
            frequencyCoefs (cutR[i], b);
            for (int j = cAllpass; j < cCount; ++j)
                c[j] = V::set (a[j], b[j]);
        }
        if constexpr (! Phase)
            if (moving || cutL != nullptr)
                placeNow();
        const V x = V::sanitized (V::set (inL[i], inR[i]));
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

    left_ = left;
    write_ = write;
    filled_ = filled;
    for (int i = 0; i < cCount; ++i)
        store (cur_[i], c[i]);
    auto keep = [] (Lanes& a, V x) noexcept { store (a, V::sanitized (x)); };
    keep (st_.back, back); keep (st_.waiting, waiting); keep (st_.x, x1); keep (st_.low, lowState); keep (st_.high, highState); keep (st_.dcIn, dcIn); keep (st_.dcOut, dcOut); keep (st_.x2, st2);
    for (int i = 0; i <= sections; ++i)
        keep (st_.allpass[i], ap[i]);
    for (int i = 0; i < 3; ++i) { keep (hb_.up0[i], up.p0[i]); keep (hb_.down0[i], down.p0[i]); }
    for (int i = 0; i < 2; ++i) { keep (hb_.up1[i], up.p1[i]); keep (hb_.down1[i], down.p1[i]); }
    keep (hb_.previousOdd, down.previousOdd);
}

void LoopFilter::process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
#if SYNTHYBOY_FILTER_NEON
    using V = NeonLanes;
#else
    using V = ScalarLanes;
#endif
    if (! delay_)
        loop<V, true> (inL, inR, outL, outR, n, cutL, cutR);
    else if (frames_ > 8)
        loop<V, false> (inL, inR, outL, outR, n, cutL, cutR);
    else
    {
        std::copy (inL, inL + n, outL);
        std::copy (inR, inR + n, outR);
    }
}

void LoopFilter::processReference (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    if (! delay_)
        loop<ScalarLanes, true> (inL, inR, outL, outR, n, cutL, cutR);
    else if (frames_ > 8)
        loop<ScalarLanes, false> (inL, inR, outL, outR, n, cutL, cutR);
}
} // namespace synthyboy::filters
