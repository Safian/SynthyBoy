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
    Hyper channel processes through its own DelayLine with small opposite-phase LFO excursions so
    stereo separation and panning are preserved without L/R crosstalk, and the Dimension stage
    sums mono post-Hyper signal into two wide opposite-polarity delay taps (`L = -R`). */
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

    void retrigger() noexcept
    {
        for (int v = 0; v < kMaxUnison; ++v)
            phases[static_cast<size_t> (v)] = kTwoPif * static_cast<float> (v) / static_cast<float> (kMaxUnison);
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

        static constexpr std::array<float, kMaxUnison> kRateSpreads = {
            0.85f, 0.93f, 1.0f, 1.07f, 1.15f, 1.22f, 1.30f
        };

        const float sr = static_cast<float> (sampleRate);
        const float invFs = 1.0f / sr;
        const float stepDen = static_cast<float> (std::max (period > 0 ? n : 1, 1));
        const float mixStep = (mixTarget - mixCur) / stepDen;
        const float dimStep = (dimMixTarget - dimMixCur) / stepDen;
        const bool hypActive = mixCur > 0.0f || mixTarget > 0.0f;
        const bool dimActive = dimMixCur > 0.0f || dimMixTarget > 0.0f;

        // Voice normalization, excursions, and 175 Hz wet HPF fitted against Serum 2 FXHyperD.
        const float voiceNorm = unison == 0 ? 0.0f
                              : (unison == 2 ? 1.12f : 2.05f / std::sqrt (static_cast<float> (unison)));
        const float baseMs = 0.0005f + 0.0075f * detune;
        const float spanMs = 0.0040f * detune;
        const float excursion = 0.0012f * detune * sr;

        // Dimension wide pure-Side delay taps fitted against Serum 2 DimESize 0..64.5%:
        // tap1 (~16..93 ms) inverted on L, tap2 (~20.5..131 ms) inverted on R.
        const float dTap1 = std::max ((0.0155f + 0.1200f * dimSize) * sr, 1.0f);
        const float dTap2 = std::max ((0.0200f + 0.1720f * dimSize) * sr, 1.0f);
        const float hpG = std::tan (kPif * 175.0f * invFs);
        const float hpK = 1.41421356f;
        const auto hpC = Svf::coefficients (hpG, hpK);

        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i];
            const float inR = r[i];
            line[0].push (inL);
            line[1].push (inR);

            float hypL = 0.0f;
            float hypR = 0.0f;

            if (hypActive && unison > 0)
            {
                const float halfSpan = 0.5f * static_cast<float> (std::max (unison - 1, 1));
                for (int v = 0; v < unison; ++v)
                {
                    const size_t uv = static_cast<size_t> (v);
                    const float normV = unison > 1 ? (static_cast<float> (v) - halfSpan) / halfSpan : 0.0f;
                    const float s = std::sin (phases[uv]);
                    const float center = (baseMs + 0.5f * spanMs * normV) * sr;
                    const float dL = std::max (center + excursion * s + 0.00012f * normV * sr, 1.0f);
                    const float dR = std::max (center - excursion * s - 0.00012f * normV * sr, 1.0f);

                    hypL += line[0].readCubic (dL);
                    hypR += line[1].readCubic (dR);

                    phases[uv] += kTwoPif * rate * kRateSpreads[uv] * invFs;
                    if (phases[uv] >= kTwoPif)
                        phases[uv] -= kTwoPif;
                }
                hypL *= voiceNorm;
                hypR *= voiceNorm;
                wetHp[0].step (hypL, hpC, hpK);
                wetHp[1].step (hypR, hpC, hpK);
                hypL = wetHp[0].hp;
                hypR = wetHp[1].hp;
            }
            else if (unison > 0)
            {
                for (int v = 0; v < unison; ++v)
                {
                    const size_t uv = static_cast<size_t> (v);
                    phases[uv] += kTwoPif * rate * kRateSpreads[uv] * invFs;
                    if (phases[uv] >= kTwoPif)
                        phases[uv] -= kTwoPif;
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
