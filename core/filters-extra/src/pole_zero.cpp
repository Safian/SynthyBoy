// SynthyBoy - core/filters-extra: the drawn poles and zeros of the PZ SVF filter (pole_zero.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/filters/pole_zero.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>

namespace synthyboy::filters
{
namespace
{
constexpr double kCentreHz = 514.5, kOctaves = 11.287;   // of the cutoff knob and of the positions
constexpr double kLowestHz = 8.0, kHighestHz = 20000.0;
constexpr double kQLow = 0.5, kQMore = 52.983;           // Q = kQLow + kQMore u^4
constexpr double kSoftNotch = 1.6568;                    // the damping of the zeros of the soft notch: kSoftNotch u^4
constexpr double kPi = 3.14159265358979323846;

double knob01 (double u) noexcept { return std::max (0.0, std::min (u, 1.0)); }
double fourth (double u) noexcept { return u * u * u * u; }
/** The level of the band cut over half the damping, for u in steps of 0.05 (measured). */
constexpr double kBandCutMore[14] = { 0.0, 0.0007, 0.0095, 0.0361, 0.0590, 0.0538, 0.0342, 0.0179, 0.0086, 0.0039, 0.0017, 0.0006, 0.0, 0.0 };
double bandCutLevel (double u, double k) noexcept
{
    const double at = std::min (20.0 * u, 12.999);
    const int i = static_cast<int> (at);
    return 0.5 * k * (1.0 + kBandCutMore[i] + (at - i) * (kBandCutMore[i + 1] - kBandCutMore[i]));
}
double damping (double u) noexcept { return 1.0 / (kQLow + kQMore * fourth (u)); }
double tangent (double hz, double rate) noexcept { return std::tan (kPi * std::min (hz, 0.499 * rate) / rate); }

/** The poles as 1 - radius and 1 - cosine of the angle (both small for a low cutoff, so neither is formed as a difference from 1 there), the numerator as its values at DC and at half the
    rate and the difference of its outer coefficients. The blend of the corners is linear in all of them. */
struct Corner { double radius = 1.0, cosine = 0.0, dc = 1.0, top = 1.0, outer = 1.0; };   // off: the poles at the origin, the input as it is

Corner cornerOf (const PoleZeroSection& s, double cutoffKnob, double resonance, double rate) noexcept
{
    if (s.kind == PoleZeroKind::off)
        return {};
    const double shift = 2.0 * resonance - 1.0, u = knob01 (s.poleReso + shift), k = damping (u);
    const double g = tangent (std::max (kLowestHz, std::min (poleZeroHz (s.poleFreq, cutoffKnob), kHighestHz)), rate), g2 = g * g, d = 1.0 + k * g + g2;
    const double r = std::sqrt (std::max (0.0, 1.0 - k * g + g2) / d), rd = r * d;
    Corner c;
    c.radius = 2.0 * k * g / (d * (1.0 + r));
    c.cosine = g < 1.0 ? g2 * std::max (0.0, 4.0 - k * k) / ((rd + 1.0 - g2) * rd) : 1.0 - std::max (-1.0, (1.0 - g2) / std::max (rd, 1.0e-12));
    auto numerator = [&] (double high, double band, double low) noexcept
    {
        c.dc = 4.0 * low * g2 / d;
        c.top = 4.0 * high / d;
        c.outer = 2.0 * band * g / d;
    };
    switch (s.kind)
    {
        case PoleZeroKind::highPass:  numerator (1.0, 0.0, 0.0); break;
        case PoleZeroKind::lowPass:   numerator (0.0, 0.0, 1.0); break;
        case PoleZeroKind::allPass:   numerator (1.0, -k, 1.0); break;
        case PoleZeroKind::bandCut:
        {
            const double level = bandCutLevel (u, k);
            numerator (level, 2.0 * level, level);
            break;
        }
        case PoleZeroKind::notch:     numerator (1.0, 0.0, 1.0); break;
        case PoleZeroKind::softNotch: numerator (1.0, kSoftNotch * fourth (u), 1.0); break;
        case PoleZeroKind::zeros:
        {
            const double z = tangent (poleZeroHz (s.zeroFreq, cutoffKnob), rate), kz = damping (knob01 (s.zeroReso + shift)), scale = 4.0 * g2 / (d * (1.0 + kz * z + z * z));
            c.dc = 4.0 * z * z * scale;
            c.top = 4.0 * scale;
            c.outer = 2.0 * kz * z * scale;
            break;
        }
        case PoleZeroKind::off:
        case PoleZeroKind::count: break;
    }
    return c;
}
} // namespace

void PoleZeroGraphs::stamp() noexcept
{
    static std::atomic<uint64_t> next { 1 };
    serial = next.fetch_add (1, std::memory_order_relaxed);
}

double poleZeroHz (double position, double cutoffKnob) noexcept { return kCentreHz * std::exp2 (kOctaves * (position - 0.5 + cutoffKnob - 0.5)); }

void poleZeroWeights (float x, float y, float (&weight)[PoleZeroGraphs::kGraphs]) noexcept
{
    x = std::max (0.0f, std::min (x, 1.0f));
    y = std::max (0.0f, std::min (y, 1.0f));
    weight[0] = (1.0f - x) * (1.0f - y);
    weight[1] = x * (1.0f - y);
    weight[2] = (1.0f - x) * y;
    weight[3] = x * y;
}

float poleZeroGain (const PoleZeroGraphs& graphs, const float (&weight)[PoleZeroGraphs::kGraphs]) noexcept
{
    float gain = 0.0f;
    for (int i = 0; i < PoleZeroGraphs::kGraphs; ++i)
        gain += 2.0f * weight[i] * graphs.graph[i].gain;
    return gain * gain;
}

PoleZeroCoefs poleZeroSection (const PoleZeroGraphs& graphs, int index, const float (&weight)[PoleZeroGraphs::kGraphs], double cutoffKnob, double resonance, double rate) noexcept
{
    Corner sum { 0.0, 0.0, 0.0, 0.0, 0.0 };
    for (int i = 0; i < PoleZeroGraphs::kGraphs; ++i)
    {
        const double w = weight[i];
        if (w <= 0.0)
            continue;
        const Corner c = cornerOf (graphs.graph[i].section[index], cutoffKnob, resonance, rate);
        sum.radius += w * c.radius;
        sum.cosine += w * c.cosine;
        sum.dc += w * c.dc;
        sum.top += w * c.top;
        sum.outer += w * c.outer;
    }
    const double r = 1.0 - sum.radius, turn = 2.0 * r * sum.cosine;
    const double atDc = std::max (1.0e-14, sum.radius * sum.radius + turn), atTop = std::max (1.0e-14, (1.0 + r) * (1.0 + r) - turn);   // the denominator at both ends
    PoleZeroCoefs c;
    c.g = std::sqrt (atDc / atTop);
    const double d = 4.0 / atTop;
    c.k = 0.5 * d * sum.radius * (2.0 - sum.radius) / c.g;
    c.high = 0.25 * d * sum.top;
    c.band = 0.5 * d * sum.outer / c.g;
    c.low = sum.dc / atDc;
    return c;
}

float poleZeroMagnitude (const PoleZeroGraphs& graphs, float x, float y, float cutoffKnob, float resonance, double rate, float hz) noexcept
{
    float weight[PoleZeroGraphs::kGraphs];
    poleZeroWeights (x, y, weight);
    const std::complex<double> s (0.0, tangent (hz, rate));
    double all = poleZeroGain (graphs, weight);
    for (int i = 0; i < PoleZeroGraph::kSections; ++i)
    {
        const PoleZeroCoefs c = poleZeroSection (graphs, i, weight, cutoffKnob, resonance, rate);
        const std::complex<double> p = s / c.g;
        all *= std::abs ((c.high * p * p + c.band * p + c.low) / (p * p + c.k * p + 1.0));
    }
    return static_cast<float> (all);
}
} // namespace synthyboy::filters
