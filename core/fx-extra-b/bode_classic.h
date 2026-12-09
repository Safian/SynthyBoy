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
    The in-phase cascade is fitted to the measured phase of the source at zero shift (scripts/serum-bode-inphase-fit.py, 22 sections behind a delay of 5 samples, 0.44 degrees rms), then both cascades are refitted together
    (scripts/serum-bode-quadrature-fit.py --n 30 --joint 0.3, docs/dsp-knowledge/fx-modulation.md, Bode): the quadrature phase is the in-phase phase minus 90 degrees within 0.03 degrees from 30 Hz to 18 kHz
    (image rejection at least 71 dB) and the in-phase phase moved by at most 0.9 degrees against the fit to the source.
    Corners are Hz at 48 kHz and are mapped to the rate of the module through the tangent, so the poles stay where they are in Hz. */
inline constexpr int kInPhaseSections = 22;
inline constexpr int kQuadratureSections = 30;
inline constexpr double kInPhaseCorners[kInPhaseSections] = {
    0.51685071651882508, 0.53103595868551312, 0.68622413641266189, 1.0917136715921931, 7.8460946003393781, 21.78091724720943, 21.846558529474166, 29.155923510159756, 79.656497427171644,
    119.18034174613001, 181.12291552522873, 480.70600515681684, 500.79259879522476, 1000.1229197203814, 2475.5419388300816, 2475.5643547610225, 5276.8009865185895, 12507.242336849382,
    19148.230245662991, 20759.477803530459, 20759.494349223496, 23519.999982849084 };
inline constexpr double kQuadratureCorners[kQuadratureSections] = {
    0.15515258520396044, 0.20028105005294533, 0.2061984597376362, 0.23253938796916276, 0.2438965777387215, 1.3994681749905002, 2.6722992246429556, 18.013654177984328, 20.569252376975857,
    20.569281280689367, 50.77823092301211, 119.32743460758303, 119.3283091655682, 284.14246840143454, 601.7278876145931, 601.72880402595274, 1509.9548376031451, 3029.9270745138265,
    3029.9731434115265, 8373.4026658319272, 17711.603529903245, 17712.13738437619, 23519.883774244223, 23519.883780968175, 23519.88439970644, 23519.976488986027, 23519.999983180831,
    23519.999983329155, 23519.999984022757, 23519.999984216167 };
/** The delay in front of both cascades (samples at 48 kHz): the integer part runs in a ring, the fraction in a first-order allpass (Thiran). */
inline constexpr double kInputDelay = 5;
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
