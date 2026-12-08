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
    Both cascades come from one joint fit (scripts/serum-bode-quadrature-fit.py --n 20 --joint 0.02, docs/dsp-knowledge/fx-modulation.md, Bode): the quadrature phase is the in-phase phase minus 90 degrees
    within 0.03 degrees from 30 Hz to 18 kHz (image rejection at least 71 dB, measured 72 .. 98 dB), and the in-phase phase stays within 13 degrees of the waveform fit of the source output at zero shift
    to the source input (the earlier in-phase corners, -46 dB waveform error on the h-bass phrase).
    Corners are Hz at 48 kHz and are mapped to the rate of the module through the tangent, so the poles stay where they are in Hz. */
inline constexpr int kInPhaseSections = 18;
inline constexpr int kQuadratureSections = 20;
inline constexpr double kInPhaseCorners[kInPhaseSections] = {
    1.6688744426853812, 2.9958321652560111, 10.245230090737678, 10.626450122920312, 23.725837120402119, 37.756595376812854, 72.476621754240995, 150.47453512684837, 150.4757804314315,
    368.73313982395928, 770.57906417831202, 1223.2802496622423, 1223.3850299619724, 2996.4829886852121, 8111.5328530260558, 15974.925763290903, 21133.23828772924, 23519.999984010941 };
inline constexpr double kQuadratureCorners[kQuadratureSections] = {
    0.92529949377049814, 1.5288413468960607, 7.4352383578761323, 7.9504267031854319, 22.644926293220401, 22.64493610431191, 59.135247203571531, 88.278797133955251, 192.11710841780271,
    192.1233219072875, 646.38326002943086, 760.60946195107113, 1573.7970930259362, 1573.9055253883712, 5041.4783486767592, 12049.720730887748, 18981.737962007537, 23519.999982919107,
    23519.999983860187, 23519.999984781909 };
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
