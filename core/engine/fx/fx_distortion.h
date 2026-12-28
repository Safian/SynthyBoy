// SynthyBoy - engine: the distortion effect. Every type is one closed curve at four times the rate, with an optional state variable filter in front of or behind it.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// The curves, their drive laws, the filter and the oversampling filter are fits to measurements (a slow ramp through each type at 14 drives, harmonics at a small level):
// docs/dsp-knowledge/distortion.md has the figures and the errors. All curves work in units of the full scale: z = half of the input, 1 = kDistortionFullScale at the module.
#pragma once

#include "../dsp/fastmath.h"
#include "../dsp/util.h"
#include "fx_dsp.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace synthyboy
{
namespace synth
{
/** The level of the rack at which the curves reach 1. */
inline constexpr float kDistortionFullScale = 0.8306f;

/** The level into and out of the row of Overdrive stages. */
inline constexpr float kOverdriveIn = 0.505f, kOverdriveOut = 1.3205f, kOverdriveSlope = 0.9f; // the slope: 10 : 1 above the threshold

/** The entries of distortion.type, in the order of the list. */
enum DistortionType { kDistSoftClip, kDistHardClip, kDistLinearFold, kDistSineFold, kDistBitCrush, kDistDownSample, kDistTube, kDistDiode1, kDistDiode2, kDistZeroSquare, kDistAsym,
                      kDistRectify, kDistXShaper, kDistXShaperAsym, kDistOverdrive, kDistSoftSaturation, kDistStompBox, kDistSineShaper, kDistTape, kNumDistortionTypes };

/** What the Drive knob makes of a curve: usually the gain in front of it and one more figure (the meaning is given at each type in distortionDrive). */
struct DistortionDrive { float g = 1.0f, h = 0.0f; };

inline DistortionDrive distortionDrive (int type, float u, float sampleRate) noexcept
{
    u = std::clamp (u, 0.0f, 1.0f);
    const float u2 = u * u, u3 = u2 * u;
    switch (type)
    {
        case kDistSoftClip:       return { 1.0f + 2.948f * u3, 0.0f };
        case kDistHardClip:       return { 1.0f + 4.0f * u3, 0.0f };
        case kDistLinearFold:
        case kDistSineFold:       return { 1.0f + 2129.0f * u3, 0.0f };
        case kDistBitCrush:       return { 2.0f, std::clamp (u2, 1.5e-8f, 1.0f) };              // the step
        case kDistDownSample:     return { 2.0f, std::round (1.0f + 96.0f * u2 * (sampleRate / 48000.0f)) }; // the hold time in samples
        case kDistTube:           return { 1.0f, 1.0f / (1.0f - 0.989f * u) - 1.0f };           // the curvature
        case kDistDiode1:
        {
            const float t = std::max (u - 0.125f, 0.0f) * (1.0f / 0.875f);
            return { 20.97f + 100.0f * t * t * t, std::min (8.0f * u, 1.0f) };                  // the share of the curve
        }
        case kDistDiode2:         return { 21.65f * u, 0.0f };
        case kDistZeroSquare:     return { 1.0114f, 1.01325f * u };                             // the offset
        case kDistAsym:
        case kDistRectify:        return { 1.0f + 20.0f * u2, 0.0f };
        case kDistXShaper:
        case kDistXShaperAsym:    return { 2.0f, u };                                           // the morph from curve A to curve B
        case kDistOverdrive:      return { std::pow (10.0f, (39.0f * u + 0.88f) * 0.05f), std::pow (10.0f, (-1.04f - 34.0f * u) * 0.05f) }; // of one stage: h is the threshold of its compressor
        case kDistSoftSaturation: return { 1.0f + 16.0f * u2, 0.0f };
        case kDistStompBox:       return { 1.0f + 7.0f * u, 0.0f };
        case kDistSineShaper:     return { 1.0f + u2 * (32.0f + 228.0f * u2), 0.0f };
        case kDistTape:           return { 1.0f + 3.0f * u, u > 0.0f ? 2.5125f / (1.0f + 9.0f * u) : 0.0f }; // the rate of the fold
        default:                  return {};
    }
}

/** The curve of type T at z. `curves`: the drawn curves A and B of the X-Shaper (513 points each, null = a straight line). */
template <int T>
inline float distortionCurve (float z, float g, float h, const float* const* curves) noexcept
{
    const float q = z * g, a = std::fabs (q);
    if constexpr (T == kDistSoftClip) // straight up to 0.5, then a hyperbola towards 1.5
        return a <= 0.5f ? q : std::copysign (0.5f + (a - 0.5f) / (0.5f + a), q);
    else if constexpr (T == kDistHardClip)
        return std::clamp (q, -1.0f, 1.0f);
    else if constexpr (T == kDistLinearFold || T == kDistSineFold)
    {
        // straight up to the first turn, then folds that get wider with the level
        constexpr bool sine = T == kDistSineFold;
        constexpr float turn = sine ? 1.054f : 1.013f, rate = sine ? 0.0993f : 0.03723f, folds = sine ? 8.97f : 25.8f;
        if (a <= turn)
            return q;
        const float phase = 1.0f + (folds * 0.69314718f) * fastmath::log2 (1.0f + rate * (a - turn));
        if constexpr (sine)
            return std::copysign (1.0f, q) * fastmath::sinCycles (0.25f * phase);
        const float turns = 0.25f * (phase + 1.0f);
        return std::copysign (1.0f, q) * (1.0f - std::fabs (4.0f * (turns - ffloor (turns)) - 2.0f));
    }
    else if constexpr (T == kDistBitCrush)
        return std::round (q / h) * h;
    else if constexpr (T == kDistTube)
        return std::clamp ((1.0f + h) * z / (1.0f + h * std::fabs (z)), -1.0f, 1.0f);
    else if constexpr (T == kDistDiode1)
        return z + h * (q / (1.0f + a + 1.37f * std::fabs (z)) - z);
    else if constexpr (T == kDistDiode2)
    {
        if (a >= 2.4667f)
            return std::copysign (0.6248f, q) - 0.055f;
        const float c = a * 0.15915494f;
        return std::copysign (fastmath::sinCycles (c), q) + 0.08f * (fastmath::sinCycles (c + 0.25f) - 1.0f);
    }
    else if constexpr (T == kDistZeroSquare)
    {
        const float v = q + std::copysign (h, q), m = std::fabs (v);
        return m < 0.05f ? 0.98174f * v : 0.98174f * v * fastmath::pow (1.0f + fastmath::pow (m, 7.55f), -1.0f / 7.55f);
    }
    else if constexpr (T == kDistAsym)
        return q >= 0.0f ? a * (1.21506f + a * (1.67119f - 0.00142f * std::min (a, 60.0f))) / (1.0f + a * (0.947f + a * (1.86317f + a * 0.08019f)))
                         : -std::min (a * (1.26782f + a * (0.86584f + a * 0.6558f)) / (1.0f + a * (0.67643f + a * (1.43207f + a * 0.41819f))), 1.0f);
    else if constexpr (T == kDistRectify)
        return -std::min (a, 1.0f);
    else if constexpr (T == kDistXShaper || T == kDistXShaperAsym)
    {
        auto draw = [curves, h] (float x) noexcept
        {
            x = std::clamp (x, 0.0f, 1.0f);
            const float pos = 512.0f * x;
            const int i = std::min (static_cast<int> (pos), 511);
            const float t = pos - static_cast<float> (i);
            const float ya = curves[0] ? curves[0][i] + (curves[0][i + 1] - curves[0][i]) * t : x, yb = curves[1] ? curves[1][i] + (curves[1][i + 1] - curves[1][i]) * t : x;
            return ya + (yb - ya) * h;
        };
        if constexpr (T == kDistXShaperAsym)
            return 2.0f * draw (0.5f * (q + 1.0f)) - 1.0f;
        return q == 0.0f ? 0.0f : std::copysign (draw (a), q);
    }
    else if constexpr (T == kDistOverdrive) // behind the compressor of a stage: straight, with a narrow knee below 1
        return a < 0.4f ? q : q * fastmath::pow (1.0f + fastmath::pow (a, 24.0f), -1.0f / 24.0f);
    else if constexpr (T == kDistSoftSaturation) // straight up to half of the ceiling, then a parabola that is flat at 1.5 times the ceiling
    {
        constexpr float top = 1.0f;
        const float gap = std::max (0.0f, 1.5f * top - a);
        return a <= 0.5f * top ? q : std::copysign (top - gap * gap * (0.5f / top), q);
    }
    else if constexpr (T == kDistStompBox)
        return std::clamp (q, -0.808f, 0.808f);
    else if constexpr (T == kDistSineShaper) // a quick rise to 1, then slow waves between 1 and 0
    {
        constexpr float peak = 1.2415f;
        if (a < peak)
            return std::copysign (fastmath::sinCycles (std::min (0.25f * 1.41828f * 0.69314718f * fastmath::log2 (1.0f + 0.82474f * a), 0.25f)), q);
        const float turns = std::min ((6.25646f * 0.69314718f * 0.15915494f) * fastmath::log2 (1.0f + 0.17724f * (a - peak)), 1.5f);
        return std::copysign (0.5f + 0.5f * fastmath::sinCycles (turns + 0.25f), q);
    }
    else if constexpr (T == kDistTape) // straight up to 0.669, then a sine that folds
        return (a <= 0.6694f || h == 0.0f) ? q : std::copysign (1.0f, q) * fastmath::sinCycles ((0.733f + (a - 0.6694f) * h) * 0.15915494f);
    else
        return q;
}

/** The way to four times the rate and back: one four phase impulse for both directions (identified from small and clipped broadband captures; each phase has eight explicit taps and a tail of
    three stable poles; the way back uses the transposed filter, taken at the second oversampled point of each frame). */
class DistortionOversampler
{
public:
    static constexpr int kLatency = 7;

    template <class F> float process (float x, F&& curve) noexcept
    {
        float up[4] {};
        // history[pos] still holds x[n-8], the input to the common tails.
        for (int j = 0; j < 3; ++j)
        {
            upPole[j] = flushDenormal (history[pos] + pole[j] * upPole[j]);
            for (int c = 0; c < 4; ++c) up[c] += tail[j][c] * upPole[j];
        }
        history[pos] = x;
        for (int j = 1; j < 8; ++j)
        {
            const float delayed = history[(pos - j + 8) & 7];
            for (int c = 0; c < 4; ++c) up[c] += tap[j][c] * delayed;
        }
        pos = (pos + 1) & 7;
        for (float& sample : up) sample = curve (sample);

        // At decimation phase 1 the last two phases come from the preceding host frame.
        const float input[4] = { up[1], up[0], previous[1], previous[0] };
        previous[0] = up[2];
        previous[1] = up[3];
        const float out = down[0];
        for (int j = 1; j < 8; ++j)
            down[j - 1] = down[j] + dot (tap[j], input);
        float sum = 0.0f;
        for (int j = 0; j < 3; ++j)
        {
            downPole[j] = flushDenormal (dot (tail[j], input) + pole[j] * downPole[j]);
            sum += downPole[j];
        }
        down[7] = sum;
        return out * 0.2500421641f;
    }

private:
    static float dot (const float* a, const float* b) noexcept { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }
    static constexpr float tap[8][4] = {
        { 0.0f, 0.0f, 0.0f, 0.0f },
        { 0.0f, 0.000210783182f, 0.00168766585f, 0.00760365724f },
        { 0.0249519357f, 0.065342315f, 0.143071903f, 0.268992179f },
        { 0.440658134f, 0.63314336f, 0.797174368f, 0.870105231f },
        { 0.800065096f, 0.574360243f, 0.237235235f, -0.116119476f },
        { -0.372818871f, -0.450429384f, -0.336491324f, -0.0977840733f },
        { 0.148971311f, 0.292131236f, 0.277541848f, 0.131355952f },
        { -0.0586822078f, -0.192561974f, -0.20987454f, -0.116935584f },
    };
    static constexpr float pole[3] = { -0.733299431f, -0.374759804f, -0.158944553f };
    static constexpr float tail[3][4] = {
        { 0.00293081811f, 0.121555803f, 0.156586415f, 0.100811245f },
        { 0.0207260542f, 0.0105967756f, -0.000969293186f, -0.00755972022f },
        { -9.53417622e-05f, -0.00023604281f, -0.000172196059f, -5.82600706e-05f },
    };
    float history[8] {}, upPole[3] {}, down[8] {}, downPole[3] {}, previous[2] {};
    int pos = 0;
};

/** The filter of the distortion: a Chamberlin state variable filter at twice the rate, fed by linear interpolation, the mean of its two outputs. In units of the full scale (1): the input bends
    as x - 4/27 x^3 up to 1.5, and a cubic term damps the band state, which keeps the resonance bounded. */
struct DistortionFilter
{
    float low[2] {}, band[2] {}, last[2] {};
    float g = 0.0f, q = 1.0f, toBand = 0.0f, toHigh = 0.0f;
    void reset() noexcept { for (int c = 0; c < 2; ++c) low[c] = band[c] = last[c] = 0.0f; }
    /** blend: 0 low pass, 1 band pass, 2 high pass. */
    void set (float hz, float knobQ, float blend, float sampleRate) noexcept
    {
        g = std::min (kPif * hz / sampleRate, 1.0f);
        const float s = std::sqrt (std::clamp (knobQ, 0.075f, 7.575f));
        q = std::max (1.71746f + s * (-1.50167f + s * (0.90552f + s * (-0.42634f + s * (0.10578f - 0.01026f * s)))), 0.0056f);
        toBand = std::min (blend, 1.0f);
        toHigh = std::max (blend - 1.0f, 0.0f);
    }
    float process (int c, float x) noexcept
    {
        x = std::clamp (x, -1.5f, 1.5f);
        x -= (4.0f / 27.0f) * x * x * x;
        const float first = step (c, 0.5f * (last[c] + x));
        last[c] = x;
        return 0.5f * (first + step (c, x));
    }

private:
    float step (int c, float x) noexcept
    {
        low[c] = flushDenormal (low[c] + g * band[c]);
        const float high = x - low[c] - q * band[c];
        const float next = std::clamp (band[c] + g * high, -2.0f, 2.0f);
        band[c] = flushDenormal (next - 0.5f * g * next * next * next);
        const float lowBand = low[c] + (band[c] - low[c]) * toBand;
        return lowBand + (high - lowBand) * toHigh;
    }
};

class Distortion
{
public:
    static constexpr int kLatency = DistortionOversampler::kLatency; // the same for every type
    struct Params
    {
        int type = 0;
        float drive = 0.25f, mix = 1.0f;                       // 0 .. 1
        int stages = 1;                                        // Overdrive: 1 .. 16 in a row
        int order = 0;                                         // the filter: none, in front, behind
        float cutoff = 425.0f, resonance = 1.95f, blend = 0.0f; // Hz, the Q knob, 0 .. 2
    };
    void prepare (double sr) noexcept { rate = static_cast<float> (sr); attack = 1.0f - std::exp (-1.0f / (0.00915f * rate)); release = 1.0f - std::exp (-1.0f / (0.2327f * rate));
        cutG = kPif * 32.3f / rate; cutA = 1.0f / (1.0f + cutG * (cutG + 1.4142f)); turnK = kPif * 13.0f / (rate + kPif * 13.0f);
        p.type = -1; reset(); }
    void reset() noexcept
    {
        filter.reset();
        clearCurveState();
        for (auto& d : dryDelay) d = {};
        primed = false;
        mixRamp.reset();
    }
    /** The settings of the new control period: drive and mix are reached at its end (process: linear across it). The first set after a reset has no ramp. */
    void set (const Params& next) noexcept
    {
        if (next.type != p.type)
        {
            clearCurveState();
            primed = false; // the figures of two curves have different meanings
        }
        const bool same = primed && next.drive == p.drive;
        p = next;
        const int count = std::clamp (p.stages, 1, 16);
        for (int k = stages; k < count; ++k) stage[k] = {};
        stages = count;
        before = primed ? now : distortionDrive (p.type, p.drive, rate);
        if (!same) now = distortionDrive (p.type, p.drive, rate);
        primed = true;
        if (p.order != 0) filter.set (p.cutoff, p.resonance, std::clamp (p.blend, 0.0f, 2.0f), rate);
        const float sine = std::sin (std::clamp (p.mix, 0.0f, 1.0f) * 0.5f * kPif);
        mixRamp.set (sine * sine);
    }
    /** The drawn curves of the X-Shaper: 513 points each, null = a straight line. */
    void setShaper (const float* a, const float* b) noexcept { curves[0] = a; curves[1] = b; }
    /** t0 / period: the position of the call in the control period; period 0: no ramps. */
    void process (float* l, float* r, int n, int t0 = 0, int period = 0) noexcept
    {
        switch (p.type)
        {
#define SB_DIST(T) case T: run<T> (l, r, n, t0, period); break;
            SB_DIST (kDistSoftClip) SB_DIST (kDistHardClip) SB_DIST (kDistLinearFold) SB_DIST (kDistSineFold) SB_DIST (kDistBitCrush) SB_DIST (kDistDownSample) SB_DIST (kDistTube)
            SB_DIST (kDistDiode1) SB_DIST (kDistDiode2) SB_DIST (kDistZeroSquare) SB_DIST (kDistAsym) SB_DIST (kDistRectify) SB_DIST (kDistXShaper) SB_DIST (kDistXShaperAsym)
            SB_DIST (kDistOverdrive) SB_DIST (kDistSoftSaturation) SB_DIST (kDistStompBox) SB_DIST (kDistSineShaper) SB_DIST (kDistTape)
#undef SB_DIST
            default: break;
        }
    }

private:
    struct Delay
    {
        float buffer[kLatency] {};
        int pos = 0;
        float process (float x) noexcept
        {
            const float out = buffer[pos];
            buffer[pos] = x;
            if (++pos == kLatency) pos = 0;
            return out;
        }
    };
    template <int T>
    void run (float* l, float* r, int n, int t0, int period) noexcept
    {
        constexpr bool lofi = T == kDistBitCrush || T == kDistDownSample; // no oversampling: the steps are the effect. DownSample delays wet by kLatency to align with dry; BitCrush and Overdrive have no wet delay
        const bool ramp = period > 0 && (before.g != now.g || before.h != now.h), rampMix = mixRamp.active (period);
        const float invP = 1.0f / static_cast<float> (std::max (period, 1));
        const int order = p.order;
        const float dcA = kTwoPif * 12.0f / rate;
        float* io[2] = { l, r };
        constexpr bool linked = T == kDistOverdrive; // its compressor hears both channels: sample by sample, not channel by channel
        float other = 0.0f;                          // the right channel, worked out together with the left one
        for (int a = 0; a < (linked ? n : 2); ++a)
            for (int b = 0; b < (linked ? 2 : n); ++b)
            {
                const int c = linked ? b : a, i = linked ? a : b;
                float g = now.g, h = now.h;
                if (ramp)
                {
                    const float t = std::min (static_cast<float> (t0 + i + 1) * invP, 1.0f);
                    g = before.g + (now.g - before.g) * t;
                    h = before.h + (now.h - before.h) * t;
                }
                const float in = io[c][i], dry = dryDelay[c].process (in);
                float z = in * (0.5f / kDistortionFullScale), wet;
                if (order == 1 && !(linked && c == 1)) z = filter.process (c, z);
                if constexpr (lofi)
                {
                    if constexpr (T == kDistDownSample)
                    {
                        if ((holdPhase[c] += 1.0f) >= h) { holdPhase[c] = holdPhase[c] < 2.0f * h ? holdPhase[c] - h : 0.0f; held[c] = z * g; }
                        wet = held[c];
                    }
                    else
                        wet = distortionCurve<T> (z, g, h, curves);
                }
                else if constexpr (T == kDistOverdrive) // at the host rate, as measured (its wet part has no trace of the oversampling filter)
                {
                    if (c == 0)
                    {
                        other = r[i] * (0.5f / kDistortionFullScale);
                        if (order == 1) other = filter.process (1, other);
                        z *= kOverdriveIn;
                        other *= kOverdriveIn;
                        for (int k = 0; k < stages; ++k)
                            overdriveStage (stage[k], z, other, g, h);
                        wet = kOverdriveOut * z;
                    }
                    else
                        wet = kOverdriveOut * other;
                }
                else
                    wet = oversampler[c].process (z, [this, g, h] (float x) noexcept { return distortionCurve<T> (x, g, h, curves); });
                if constexpr (T == kDistSineShaper)
                {
                    dc[c] = flushDenormal (dc[c] + dcA * (wet - dc[c]));
                    wet -= dc[c];
                }
                if (order == 2) wet = filter.process (c, wet);
                if constexpr (T == kDistDownSample) wet = wetDelay[c].process (wet);
                wet *= kDistortionFullScale;
                const float mix = rampMix ? mixRamp.at (t0, i, invP) : mixRamp.cur;
                io[c][i] = dry * (1.0f - mix * mix) + wet * mix;
            }
    }
    struct Stage { float cut[2][3] {}, level = 0.0f; };
    /** The filters of an Overdrive stage: a 12 dB high pass at 32.3 Hz (Butterworth) and an all pass at 13 Hz. */
    float overdriveFilters (float (&s)[3], float x) const noexcept
    {
        const float high = (x - (cutG + 1.4142f) * s[0] - s[1]) * cutA, mid = cutG * high + s[0], low = cutG * mid + s[1];
        s[0] = flushDenormal (cutG * high + mid);
        s[1] = flushDenormal (cutG * mid + low);
        const float v = (high - s[2]) * turnK, below = v + s[2];
        s[2] = flushDenormal (below + v);
        return high - 2.0f * below;
    }
    /** One stage of the Overdrive: the filters, a 10 : 1 compressor on the mean level of the louder channel, one gain for both, the drive and the knee. */
    void overdriveStage (Stage& s, float& left, float& right, float g, float h) const noexcept
    {
        left = overdriveFilters (s.cut[0], left);
        right = overdriveFilters (s.cut[1], right);
        const float a = std::max (std::fabs (left), std::fabs (right));
        s.level = flushDenormal (s.level + (a > s.level ? attack : release) * (a - s.level));
        const float turn = s.level > h ? fastmath::pow (h / s.level, kOverdriveSlope) : 1.0f;
        left = distortionCurve<kDistOverdrive> (left * turn, g, 0.0f, nullptr);
        right = distortionCurve<kDistOverdrive> (right * turn, g, 0.0f, nullptr);
    }
    void clearCurveState() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            oversampler[c] = {};
            wetDelay[c] = {};
            held[c] = holdPhase[c] = dc[c] = 0.0f;
        }
        for (auto& s : stage) s = {};
    }
    Params p;
    float rate = 48000.0f, attack = 1.0f, release = 1.0f;
    DistortionDrive before, now;
    bool primed = false;
    ControlRamp mixRamp;
    DistortionFilter filter;
    DistortionOversampler oversampler[2];
    Delay dryDelay[2], wetDelay[2];
    float held[2] {}, holdPhase[2] {}, dc[2] {};
    Stage stage[16];
    int stages = 1;
    float cutG = 0.0f, cutA = 1.0f, turnK = 0.0f;
    const float* curves[2] {};
};
} // namespace synth
} // namespace synthyboy
