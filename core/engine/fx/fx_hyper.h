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
    the Dimension stage sums mono post-Hyper signal into two wide opposite-polarity delay taps (`L = -R`).
    The Hyper voices are the measured source law (m-296): a voice delay is `20.4 ms * detune * triangle(phase)` (0 .. 20.4 ms at detune 100 %),
    the triangle runs at `rate` Hz (the importer gives `x^2` Hz for the knob `x` of 0 .. 1), voice `v` starts at phase `0.125 + 0.086 v`
    and the R channel runs 4.3 % faster than L and is offset from L by a per-voice phase (the stereo spread); the wet signal is
    `0.58 * input + 0.93 * sum of the voices` (voices high-passed at 60 Hz), crossfaded with `sin^2 / cos^2`. */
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
        wetHp[0].reset();
        wetHp[1].reset();
        retrigger();
        primed = false;
    }

    // Triangle phases (1 = one period) of the voices at a note start.
    static constexpr float kStartPhase = 0.125f;
    static constexpr float kVoicePhaseStep = 0.086f;
    static constexpr float kStereoPhase = 0.03f;           // half the L/R phase offset of voice 0; voice v adds kStereoPhaseStep * v
    static constexpr float kStereoPhaseStep = 0.03f;
    static constexpr float kRightRateRatio = 1.043f;
    static constexpr float kDelayPerDetuneMs = 20.4f;
    static constexpr float kDryTap = 0.58f;
    static constexpr float kVoiceGain = 0.93f;
    static constexpr float kVoiceHighPassHz = 60.0f;

    void retrigger() noexcept
    {
        for (int v = 0; v < kMaxUnison; ++v)
        {
            const float base = kStartPhase + kVoicePhaseStep * static_cast<float> (v);
            const float e = 0.5f * (kStereoPhase + kStereoPhaseStep * static_cast<float> (v));
            phases[static_cast<size_t> (v)] = base + e;
            phasesR[static_cast<size_t> (v)] = base - e;
        }
    }

    void set (float mix01, int unisonCount, float detune01, float rateHz,
              float dimMix01 = 0.0f, float dimSize01 = 0.0f) noexcept
    {
        mixTarget = std::clamp (mix01, 0.0f, 1.0f);
        unison = std::clamp (unisonCount, 0, kMaxUnison);
        detune = std::clamp (detune01, 0.0f, 1.0f);
        rate = std::clamp (rateHz, 0.05f, 20.0f);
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
        const float incL = rate * invFs;
        const float incR = rate * kRightRateRatio * invFs;
        const float hpK = 1.41421356f;
        const auto hpC = Svf::coefficients (std::tan (kPif * kVoiceHighPassHz * invFs), hpK);
        auto tri = [] (float ph) { ph -= std::floor (ph); return 1.0f - std::fabs (2.0f * ph - 1.0f); };

        // Dimension wide pure-Side delay taps fitted against Serum 2 DimESize 0..64.5%:
        // tap1 (~16..93 ms) inverted on L, tap2 (~20.5..131 ms) inverted on R.
        const float dTap1 = std::max ((0.0155f + 0.1200f * dimSize) * sr, 1.0f);
        const float dTap2 = std::max ((0.0200f + 0.1720f * dimSize) * sr, 1.0f);

        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i];
            const float inR = r[i];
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
                    phases[uv] += incL;
                    phasesR[uv] += incR;
                    if (phases[uv] >= 2.0f) phases[uv] -= 2.0f;
                    if (phasesR[uv] >= 2.0f) phasesR[uv] -= 2.0f;
                }
                if (hypActive)
                {
                    wetHp[0].step (hypL, hpC, hpK);
                    wetHp[1].step (hypR, hpC, hpK);
                    hypL = kDryTap * inL + kVoiceGain * wetHp[0].hp;
                    hypR = kDryTap * inR + kVoiceGain * wetHp[1].hp;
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
                const float t1 = dimLine.readCubic (dTap1);
                const float t2 = dimLine.readCubic (dTap2);
                const float dim = (-0.58f * t1 + 0.58f * t2) * dimMixCur;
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
    Svf wetHp[2];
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
};

} // namespace synthyboy::synth
