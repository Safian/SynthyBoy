// SynthyBoy - core/fx-extra-b: the frequency shifter (Bode).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "bode.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace synthyboy::fx
{
namespace
{
constexpr double kTwoPi = 6.28318530717958647692;

inline float sanitize (float v) noexcept
{
    // Bit-pattern range check: keeps finite |v| >= 1e-15f, zeroes NaN/Inf/subnormals/tiny values without VFP flag stalls on ARMv7.
    constexpr float kTiny = 1.0e-15f;
    uint32_t u, tiny;
    std::memcpy (&u, &v, 4);
    std::memcpy (&tiny, &kTiny, 4);
    return ((u & 0x7fffffffu) - tiny < 0x7f800000u - tiny) ? v : 0.0f;
}

constexpr float kLoopLimit = 8.0f; // as the delay effects (fx_effects.h): at Feedback 100 % the loop gain is 1

// The delays of the blur at Blur 100 %: four outer ones, then the inner one of each. Samples at 48 kHz.
constexpr float kBlurDown[8] = { 318.26f, 207.93f, 128.26f, 110.70f, 203.33f, 179.05f, 164.34f, 144.53f };
constexpr float kBlurUp[8] = { 254.22f, 181.88f, 148.93f, 107.25f, 230.38f, 197.94f, 177.90f, 157.90f };
constexpr double kBlurGlide = 0.146; // seconds: the time constant of the blur's delays
constexpr double kDelayOffset = 22.96, kShortestDelay = 3.0; // samples at 48 kHz: the loop is this much shorter than Delay

} // namespace

double Bode::realShift (double hz) noexcept
{
    const double f = std::fabs (hz);
    return hz / (1.0 + f * std::sqrt (f) * (2.145e-7 - 2.4e-11 * std::pow (f, 0.8)));
}

void BodeBlur::prepare (double sampleRate)
{
    scale = std::min (sampleRate, 192000.0) / 48000.0;
    for (Line& l : line)
        l.buf.assign (static_cast<size_t> (kSize), 0.0f);
    step = 1.0 - std::exp (-1.0 / (kBlurGlide * std::min (sampleRate, 192000.0)));
    on = false;
    reset();
}

void BodeBlur::reset() noexcept
{
    for (Line& l : line)
    {
        std::fill (l.buf.begin(), l.buf.end(), 0.0f);
        l.last = 0.0f;
    }
    length.fill (0.0);
    now = -1.0f;
    heard = false;
}

void BodeBlur::set (float blur, const float (&lengths)[8]) noexcept
{
    blur = std::clamp (blur, 0.0f, 1.0f);
    if (blur == now)
        return;
    now = blur;
    const bool next = blur > 0.0f;
    if (next && !on)
    {
        for (Line& l : line)
        {
            std::fill (l.buf.begin(), l.buf.end(), 0.0f);
            l.last = 0.0f;
        }
        length.fill (0.0);
    }
    on = next;
    gliding = next;
    for (int k = 0; k < 8; ++k)
    {
        target[static_cast<size_t> (k)] = lengths[k] * static_cast<double> (blur) * blur;
        tune (k);
    }
}

void BodeBlur::tune (int k) noexcept
{
    // the measured lengths are one sample longer where the fraction is below a half
    double d = std::max (1.5, length[static_cast<size_t> (k)]);
    d = (d - std::floor (d) < 0.5 ? d + 1.0 : d) * scale;
    d = std::clamp (d, 1.5, kSize - 2.0);
    Line& l = line[static_cast<size_t> (k)];
    l.whole = static_cast<int> (d - 0.5);
    const double frac = d - l.whole; // 0.5 .. 1.5
    l.c = static_cast<float> ((1.0 - frac) / (1.0 + frac));
}

void BodeBlur::glide() noexcept
{
    bool moving = false;
    for (int k = 0; k < 8; ++k)
    {
        const auto i = static_cast<size_t> (k);
        const double left = target[i] - length[i];
        const bool far = std::fabs (left) > 0.01;
        length[i] = far ? length[i] + step * left : target[i];
        moving = moving || far;
        tune (k);
    }
    gliding = moving;
}

Bode::Bode() noexcept
{
}

void Bode::prepare (double sampleRate, int)
{
    m_sampleRate = std::clamp (sampleRate, 22050.0, 192000.0);
    m_delay.assign (static_cast<size_t> (std::ceil (5.2 * m_sampleRate)), 0.0f);
    for (int c = 0; c < 2; ++c)
    {
        m_pair[c].prepare (m_sampleRate);
        m_blur[c].prepare (m_sampleRate);
    }
    classicDryDelay = std::clamp (static_cast<int> (std::lround (bode_classic::kDryDelay * m_sampleRate / 48000.0)), 1, 63);
    reset();
}

void Bode::reset() noexcept
{
    std::fill (m_delay.begin(), m_delay.end(), 0.0f);
    m_delayWritePos = 0;
    for (int c = 0; c < 2; ++c)
    {
        m_pair[c].reset();
        m_blur[c].reset();
    }
    m_dryL.fill (0.0f);
    m_dryR.fill (0.0f);
    m_dryPos = 0;
    m_carrierPhase = 0.0;
    m_smooth = {};
}

void Bode::retrig() noexcept
{
    m_carrierPhase = 0.0;
}

void Bode::process (float* l, float* r, int n) noexcept
{
    const int size = static_cast<int> (m_delay.size());
    if (l == nullptr || r == nullptr || n <= 0 || size == 0)
        return;

    const double phaseIncTarget = kTwoPi * realShift (static_cast<double> (std::clamp (params.shift, -1.0f, 1.0f)) * std::clamp (params.range, 0.0f, 5000.0f)) / m_sampleRate;
    float upLTarget, upRTarget;
    upShares (params.outMix, params.width, params.swap, upLTarget, upRTarget);
    const float feedbackTarget = std::clamp (params.feedback, 0.0f, 1.0f), upBackTarget = 0.5f * (1.0f + std::clamp (params.balance, -1.0f, 1.0f));
    const float mixTarget = std::clamp (params.mix, 0.0f, 1.0f);
    const float levelTarget = params.level == 0.0f ? 1.0f : std::pow (10.0f, std::clamp (params.level, -60.0f, 24.0f) * 0.05f);
    const bool monoInput = params.monoInput;

    double seconds = params.bpm && params.tempoBpm > 10.0 ? params.delayBeats * (60.0 / params.tempoBpm) : static_cast<double> (params.delay);
    seconds = std::clamp (seconds, 0.0, 5.0);
    const double rate = m_sampleRate / 48000.0, samplesTarget = std::max (kShortestDelay * rate, seconds * m_sampleRate - kDelayOffset * rate);
    if (! m_smooth.valid)
    {
        m_smooth = { feedbackTarget, upBackTarget, upLTarget, upRTarget, mixTarget, levelTarget, samplesTarget, phaseIncTarget, true };
    }
    const SmoothState start = m_smooth;
    const double invN = 1.0 / static_cast<double> (n);
    const bool phaseRamping = start.phaseInc != phaseIncTarget;
    const bool anyFeedback = start.feedback != 0.0f || feedbackTarget != 0.0f;
    float* const delay = m_delay.data();
    int w = m_delayWritePos;

    m_blur[0].set (params.blur, kBlurDown);
    m_blur[1].set (params.blur, kBlurUp);

    // the carrier as a rotating phasor in doubles, set again from the phase every 64 samples
    double phase = m_carrierPhase, c = std::cos (phase), s = std::sin (phase);
    const bool staticMoves = ! phaseRamping && phaseIncTarget != 0.0;
    const double stepC = staticMoves ? std::cos (phaseIncTarget) : 1.0, stepS = staticMoves ? std::sin (phaseIncTarget) : 0.0;

    for (int i = 0; i < n; ++i)
    {
        const double alpha = static_cast<double> (i + 1) * invN;
        const float af = static_cast<float> (alpha);
        const float feedback = start.feedback + (feedbackTarget - start.feedback) * af;
        const float upBack = start.upBack + (upBackTarget - start.upBack) * af;
        const float upL = start.upL + (upLTarget - start.upL) * af;
        const float upR = start.upR + (upRTarget - start.upR) * af;
        const float mix = start.mix + (mixTarget - start.mix) * af, dryMix = 1.0f - mix;
        const float level = start.level + (levelTarget - start.level) * af;
        const double samples = start.samples + (samplesTarget - start.samples) * alpha;
        const double phaseInc = phaseRamping ? start.phaseInc + (phaseIncTarget - start.phaseInc) * alpha : phaseIncTarget;
        const int whole = static_cast<int> (samples);
        const float frac = static_cast<float> (samples - whole);

        if (! phaseRamping && staticMoves && i != 0 && (i & 63) == 0)
        {
            c = std::cos (phase);
            s = std::sin (phase);
        }
        else if (phaseRamping)
        {
            c = std::cos (phase);
            s = std::sin (phase);
        }
        float inL = sanitize (l[i]), inR = sanitize (r[i]);

        // the dry signal waits for the all-pass pair
        const auto at = static_cast<size_t> (m_dryPos), from = static_cast<size_t> ((m_dryPos - classicDryDelay) & 63);
        m_dryL[at] = inL;
        m_dryR[at] = inR;
        const float dryL = m_dryL[from], dryR = m_dryR[from];
        m_dryPos = (m_dryPos + 1) & 63;
        if (monoInput)   // the shifters only: the dry signal stays stereo
            inL = inR = 0.5f * (inL + inR);

        if (anyFeedback && feedback != 0.0f)
        {
            int a = w - whole;
            if (a < 0) a += size;
            const int b = a == 0 ? size - 1 : a - 1;
            const float back = feedback * (delay[a] + (delay[b] - delay[a]) * frac);
            inL += back;
            inR += back;
        }
        inL = std::clamp (inL, -kLoopLimit, kLoopLimit);
        inR = std::clamp (inR, -kLoopLimit, kLoopLimit);

        double i0, q0, i1, q1;
        m_pair[0].process (static_cast<double> (m_blur[0].process (inL)), i0, q0);
        m_pair[1].process (static_cast<double> (m_blur[1].process (inR)), i1, q1);
        if ((i & 1023) == 1023)
        {
            m_pair[0].flushTiny();
            m_pair[1].flushTiny();
        }
        const float down = static_cast<float> (i0 * c + q0 * s), up = static_cast<float> (i1 * c - q1 * s);
        if (phaseInc != 0.0)
        {
            phase += phaseInc;
            if (phase >= kTwoPi) phase -= kTwoPi;
            if (phase < 0.0) phase += kTwoPi;
            if (! phaseRamping)
            {
                const double next = c * stepC - s * stepS;
                s = s * stepC + c * stepS;
                c = next;
            }
        }
        delay[w] = sanitize (down + (up - down) * upBack);
        if (++w == size)
            w = 0;
        l[i] = sanitize ((dryMix * dryL + mix * (down + (up - down) * upL)) * level);
        r[i] = sanitize ((dryMix * dryR + mix * (down + (up - down) * upR)) * level);
    }
    m_smooth = { feedbackTarget, upBackTarget, upLTarget, upRTarget, mixTarget, levelTarget, samplesTarget, phaseIncTarget, true };
    m_delayWritePos = w;
    m_carrierPhase = phase;
}
} // namespace synthyboy::fx
