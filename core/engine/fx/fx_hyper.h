// SynthyBoy - engine: classic Hyper chorus DSP path (stereo-independent multi-voice delay modulation).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "fx_dsp.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace synthyboy::synth
{

/** Stereo-independent multi-voice chorus and wide Dimension delay stage used for classic Hyper/Dimension imports.
    Unlike native HyperDimension (which sums input to mono and pans voices across channels), each
    Hyper channel processes through its own DelayLine so a hard-panned input stays on its side, and
    the Dimension stage sums mono post-Hyper signal into four alternating-polarity pure-Side delay taps (`L = -R`).
    The Hyper voices follow the measured source law (m-296, m-343): delay is `20.4 ms * detune * triangle(phase)` (0 .. 20.4 ms at detune 100 %),
    advancing at `rate` Hz (per-voice L/R multipliers around `x^2` Hz from knob `x`) only once audio starts, from measured per-voice start
    phases (`kInitPhasesL/R`); the wet signal is `0.45 * input + 0.93 * sum of the voices` (1-pole 180 Hz HPF), crossfaded with `sin^2 / (1 - sin^2)`. */
class ClassicHyper
{
public:
    static constexpr int kMaxUnison = 7;

    void prepare (double sr)
    {
        sampleRate = sr > 8000.0 ? sr : 44100.0;
        const int capSamples = static_cast<int> (0.040 * sampleRate) + 16;
        line[0].prepare (capSamples);
        line[1].prepare (capSamples);
        const int dimCap = static_cast<int> (0.250 * sampleRate) + 16;
        dimLine.prepare (dimCap);
        reset();
    }

    void reset() noexcept
    {
        line[0].reset();
        line[1].reset();
        dimLine.reset();
        wetHpX[0] = wetHpX[1] = 0.0f;
        wetHpY[0] = wetHpY[1] = 0.0f;
        retrigger();
        primed = false;
        started = false;
    }

    // Measured L/R triangle start phases (0..1) and per-voice relative LFO rate multipliers
    // from Serum 2 FXHyperD click deconvolutions (u1, u4, u7).
    static constexpr std::array<float, kMaxUnison> kInitPhasesL = {
        0.140f, 0.733f, 0.308f, 0.328f, 0.809f, 0.174f, 0.374f
    };
    static constexpr std::array<float, kMaxUnison> kInitPhasesR = {
        0.131f, 0.885f, 0.213f, 0.291f, 0.355f, 0.441f, 0.828f
    };
    static constexpr std::array<float, kMaxUnison> kRateMultL = {
        1.00f, 1.13f, 1.40f, 0.95f, 0.76f, 0.64f, 1.66f
    };
    static constexpr std::array<float, kMaxUnison> kRateMultR = {
        1.043f, 0.82f, 1.00f, 1.19f, 1.52f, 0.70f, 1.04f
    };
    static constexpr float kDelayPerDetuneMs = 20.4f;
    static constexpr float kDryTap = 0.45f;
    static constexpr float kVoiceGain = 0.93f;
    static constexpr float kVoiceHighPassHz = 180.0f;

    void retrigger() noexcept
    {
        phases = kInitPhasesL;
        phasesR = kInitPhasesR;
    }

    void set (float mix01, int unisonCount, float detune01, float rateHz,
              float dimMix01 = 0.0f, float dimSize01 = 0.0f) noexcept
    {
        mixTarget = std::clamp (mix01, 0.0f, 1.0f);
        unison = std::clamp (unisonCount, 0, kMaxUnison);
        detune = std::clamp (detune01, 0.0f, 1.0f);
        rate = std::clamp (rateHz, 0.0f, 20.0f);
        dimMixTarget = std::clamp (dimMix01, 0.0f, 1.0f);
        dimSize = std::clamp (dimSize01, 0.0f, 1.0f);
        if (!primed)
        {
            mixCur = mixTarget;
            dimMixCur = dimMixTarget;
            primed = true;
        }
    }

    void process (float* l, float* r, int n, int period) noexcept
    {
        if (n <= 0)
            return;

        const float sr = static_cast<float> (sampleRate);
        const float invFs = 1.0f / sr;
        const float stepDen = static_cast<float> (std::max (period > 0 ? n : 1, 1));
        const float mixStep = (mixTarget - mixCur) / stepDen;
        const float dimStep = (dimMixTarget - dimMixCur) / stepDen;
        const bool hypActive = mixCur > 0.0f || mixTarget > 0.0f;
        const bool dimActive = dimMixCur > 0.0f || dimMixTarget > 0.0f;

        const float ppSamples = 0.001f * kDelayPerDetuneMs * detune * sr;
        const float baseInc = rate * invFs;
        const float hpAlpha = 1.0f / (1.0f + kTwoPif * kVoiceHighPassHz * invFs);
        auto tri = [] (float ph) { ph -= std::floor (ph); return 1.0f - std::fabs (2.0f * ph - 1.0f); };

        // Dimension wide pure-Side 4-tap delay fitted against Serum 2 DimESize 0..100%:
        const float dTap1a = (0.01502f + 0.1000f * dimSize) * sr;
        const float dTap2a = (0.02092f + 0.1392f * dimSize) * sr;
        const float dTap1b = dTap1a - 0.04604f * sr;
        const float dTap2b = dTap2a - 0.04604f * sr;

        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i];
            const float inR = r[i];
            if (!started)
            {
                if (inL == 0.0f && inR == 0.0f) continue;
                started = true;
            }
            line[0].push (inL);
            line[1].push (inR);

            float hypL = 0.0f;
            float hypR = 0.0f;

            if (unison > 0)
            {
                for (int v = 0; v < unison; ++v)
                {
                    const size_t uv = static_cast<size_t> (v);
                    if (hypActive)
                    {
                        hypL += line[0].readCubic (std::max (ppSamples * tri (phases[uv]), 1.0f));
                        hypR += line[1].readCubic (std::max (ppSamples * tri (phasesR[uv]), 1.0f));
                    }
                    phases[uv] += baseInc * kRateMultL[uv];
                    phasesR[uv] += baseInc * kRateMultR[uv];
                    if (phases[uv] >= 2.0f) phases[uv] -= 2.0f;
                    if (phasesR[uv] >= 2.0f) phasesR[uv] -= 2.0f;
                }
                if (hypActive)
                {
                    wetHpY[0] = hpAlpha * (wetHpY[0] + hypL - wetHpX[0]);
                    wetHpX[0] = hypL;
                    wetHpY[1] = hpAlpha * (wetHpY[1] + hypR - wetHpX[1]);
                    wetHpX[1] = hypR;
                    hypL = kDryTap * inL + kVoiceGain * wetHpY[0];
                    hypR = kDryTap * inR + kVoiceGain * wetHpY[1];
                }
            }

            float outL = inL;
            float outR = inR;
            if (hypActive)
            {
                const float s = std::sin (0.5f * kPif * mixCur);
                const float wetG = s * s;
                const float dryG = 1.0f - wetG;
                outL = inL * dryG + hypL * wetG;
                outR = inR * dryG + hypR * wetG;
            }

            dimLine.push (0.5f * (outL + outR));
            if (dimActive)
            {
                const float t1a = dimLine.readCubic (std::max (dTap1a, 1.0f));
                const float t2a = dimLine.readCubic (std::max (dTap2a, 1.0f));
                const float t1b = dTap1b >= 1.0f ? dimLine.readCubic (dTap1b) : 0.0f;
                const float t2b = dTap2b >= 1.0f ? dimLine.readCubic (dTap2b) : 0.0f;
                const float dim = 0.40f * (t1a - t2a + t1b - t2b) * dimMixCur;
                outL += dim;
                outR -= dim;
            }

            l[i] = outL;
            r[i] = outR;
            mixCur += mixStep;
            dimMixCur += dimStep;
        }
        mixCur = mixTarget;
        dimMixCur = dimMixTarget;
    }

private:
    DelayLine line[2];
    DelayLine dimLine;
    std::array<float, 2> wetHpX {};
    std::array<float, 2> wetHpY {};
    std::array<float, kMaxUnison> phases {};
    std::array<float, kMaxUnison> phasesR {};
    double sampleRate = 44100.0;
    float mixTarget = 0.0f;
    float mixCur = 0.0f;
    float dimMixTarget = 0.0f;
    float dimMixCur = 0.0f;
    float dimSize = 0.0f;
    float detune = 0.25f;
    float rate = 4.0f;
    int unison = 4;
    bool primed = false;
    bool started = false;
};

} // namespace synthyboy::synth
