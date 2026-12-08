// SynthyBoy - core/fx-extra-b: the allpass pair of the imported (classic) Bode shifter.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <cmath>

namespace synthyboy::fx::bode_classic
{
/** The in-phase and the quadrature path of the source frequency shifter: two cascades of first-order allpass sections (a + z^-1) / (1 + a z^-1), a = (tan (pi fc / rate) - 1) / (tan (pi fc / rate) + 1),
    in front of which the input runs through a delay of kInputDelay samples at 48 kHz.
    The in-phase corners are the fit of the source output at zero shift to the source input (docs/dsp-knowledge/fx-modulation.md, Bode: -46 dB waveform error on the h-bass phrase,
    three units in series 0.10 dB spectrum); the quadrature corners are the allpass cascade whose phase is that of the in-phase cascade minus 90 degrees between 5 Hz and 19 kHz (rms 0.38 degrees).
    Corners are Hz at 48 kHz and are mapped to the rate of the module through the tangent, so the poles stay where they are in Hz. */
inline constexpr int kInPhaseSections = 18;
inline constexpr int kQuadratureSections = 20;
inline constexpr double kInPhaseCorners[kInPhaseSections] = {
    1.4843153697516167, 3.6462200774377296, 8.361703310509897, 11.027806541598759, 31.04785721987169, 31.04787655192116, 72.64079323063552, 120.74466410117732, 199.30131152195918,
    382.21857412193873, 586.098772624369, 1074.282649047147, 2331.9546055793653, 2331.954667177297, 6223.673613341751, 19637.159980869765, 19802.95281662663, 23519.999999999985 };
inline constexpr double kQuadratureCorners[kQuadratureSections] = {
    1.0, 1.59050714721784, 7.571450339174368, 7.571452706028208, 17.424646541332873, 39.282293956545544, 39.354593566150555, 109.17791757304639, 137.66762623904168, 274.45220120979945,
    599.3722176571903, 599.3723308714211, 1662.9901194907466, 2839.8262313564974, 2839.9978354629047, 12450.71121252743, 20124.639241664117, 23519.999999999985, 23519.999999999985, 23519.999999999985 };
/** The delay in front of both cascades (samples at 48 kHz): the integer part runs in a ring, the fraction in a first-order allpass (Thiran). */
inline constexpr double kInputDelay = 6.265198434567931;
/** The dry path of the module is delayed by this many samples at 48 kHz (measured, the source delays the dry signal as long as the wet path at high frequencies). */
inline constexpr double kDryDelay = 11.0;

/** One channel of the pair. States are doubles: the lowest corners are at 1 Hz, where the coefficient is within 1e-4 of -1. */
class Channel
{
public:
    void prepare (double sampleRate) noexcept
    {
        const double scale = sampleRate / 48000.0;
        const double limit = 0.49 * sampleRate;
        for (int i = 0; i < kInPhaseSections; ++i)
            coefA[i] = coefficient (std::min (kInPhaseCorners[i], limit), sampleRate);
        for (int i = 0; i < kQuadratureSections; ++i)
            coefB[i] = coefficient (std::min (kQuadratureCorners[i], limit), sampleRate);
        const double delay = kInputDelay * scale;
        intDelay = static_cast<int> (delay);
        const double frac = delay - intDelay;
        thiran = (1.0 - frac) / (1.0 + frac);
        reset();
    }
    void reset() noexcept
    {
        ring.fill (0.0);
        pos = 0;
        tx = ty = 0.0;
        xa.fill (0.0);
        ya.fill (0.0);
        xb.fill (0.0);
        yb.fill (0.0);
    }
    /** One sample: the in-phase and the quadrature output for the input x. */
    void process (double x, double& inPhase, double& quadrature) noexcept
    {
        ring[static_cast<size_t> (pos & kRingMask)] = x;
        const double d = ring[static_cast<size_t> ((pos - intDelay) & kRingMask)];
        ++pos;
        double v = thiran * d + tx - thiran * ty; // the fractional delay: (c + z^-1) / (1 + c z^-1)
        tx = d;
        ty = v;
        double a = v, b = v;
        for (int i = 0; i < kInPhaseSections; ++i)
        {
            const double y = coefA[i] * a + xa[i] - coefA[i] * ya[i];
            xa[i] = a;
            ya[i] = y;
            a = y;
        }
        for (int i = 0; i < kQuadratureSections; ++i)
        {
            const double y = coefB[i] * b + xb[i] - coefB[i] * yb[i];
            xb[i] = b;
            yb[i] = y;
            b = y;
        }
        inPhase = a;
        quadrature = b;
    }
    /** Flushes the states that decayed to nothing (a long silence leaves denormals in the slow poles). */
    void flushTiny() noexcept
    {
        for (double& s : ya) if (std::fabs (s) < 1.0e-30) s = 0.0;
        for (double& s : yb) if (std::fabs (s) < 1.0e-30) s = 0.0;
    }

private:
    static double coefficient (double hz, double sampleRate) noexcept
    {
        const double t = std::tan (3.14159265358979323846 * hz / sampleRate);
        return (t - 1.0) / (t + 1.0);
    }
    static constexpr int kRingMask = 63;
    std::array<double, kInPhaseSections> coefA {}, xa {}, ya {};
    std::array<double, kQuadratureSections> coefB {}, xb {}, yb {};
    std::array<double, 64> ring {};
    int pos = 0, intDelay = 6;
    double thiran = 0.0, tx = 0.0, ty = 0.0;
};
} // namespace synthyboy::fx::bode_classic
