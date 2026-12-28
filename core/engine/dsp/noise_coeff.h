// SynthyBoy - engine: the per period coefficients of the noise source (noise.pitch and noise.filter) and their cache, and the noise colour
// generator with its per sample rate constants (original code).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "util.h"

namespace synthyboy
{
namespace synth
{
struct NoiseCoeffs
{
    float pitchGain = 1.0f, lpC = 1.0f;
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
};

/** The generator played at another rate (down: the band shrinks, up: white but quieter) and the noise.filter pole: six library calls that depend on the pitch, the filter
    amount and the sample rate only. */
inline void computeNoisePitchCoeffs (float pitchSemis, float& pitchGain, float& lpC) noexcept
{
    if (pitchSemis == 0.0f)
    {
        pitchGain = 1.0f;
        lpC = 1.0f;
        return;
    }
    const float rate = std::exp2 (pitchSemis * (1.0f / 12.0f));
    if (pitchSemis <= 0.0f)
    {
        pitchGain = 1.0f;
        lpC = rate < 0.999f ? 1.0f - std::exp (-kTwoPif * std::min (0.45f, 0.4f * rate)) : 1.0f;
    }
    else
    {
        const float oct = std::log2 (std::max (rate, 1.0e-3f));
        pitchGain = oct <= 0.0f ? 1.0f : (oct <= 1.0f ? lerp (1.0f, 0.757f, oct) : (oct <= 2.0f ? lerp (0.757f, 0.628f, oct - 1.0f) : 0.628f * std::pow (0.83f, oct - 2.0f)));
        lpC = 1.0f;
    }
}

/** The Color knob of the noise: a Butterworth low pass left of its middle, a high pass right of it, 12 dB per octave. The measured filter runs at twice the rate:
    power high pass r / (1 + r), low pass 1 / (1 + r), r = (tan (w / 4) / T)^4, T the same tangent at the corner. One second order section takes it exactly at 0 Hz, at Nyquist and at
    the corner (at most a third of the rate); both types share the poles, so their powers add up to one. In double: at a low corner the coefficients are differences of nearly equal numbers. */
inline void computeNoiseBiquad (float filterAmount, double sampleRate, NoiseCoeffs& c) noexcept
{
    const double fa = std::clamp (static_cast<double> (filterAmount), -1.0, 1.0), pi = 3.14159265358979323846;
    if (std::fabs (fa) <= 1.0e-4)
    {
        c.b0 = 1.0f; c.b1 = 0.0f; c.b2 = 0.0f; c.a1 = 0.0f; c.a2 = 0.0f;
        return;
    }
    const double rate = std::max (1000.0, sampleRate);
    const double corner = std::min ((fa < 0.0 ? 20.09 * std::exp2 (11.1 * (1.0 + fa)) : 19.82 * std::exp2 (11.114 * fa)) / rate, 0.9156);   // over the rate; the end of the knob at 48 kHz
    const double tangent = std::tan (0.5 * pi * corner), t2 = tangent * tangent, t4 = t2 * t2;
    // |1 / H|^2 of the high pass over phi = sin^2 (w / 2), times 16 phi^2: d0 (1 - phi) + d1 phi + 4 d2 phi (1 - phi)
    const double mid = std::min (corner, 0.33), sine = std::sin (pi * mid), phi = sine * sine, m = std::tan (0.5 * pi * mid), m4 = m * m * m * m;
    const double d0 = 256.0 * t4, d1 = 16.0 * (1.0 + t4);
    const double d2 = (16.0 * phi * phi * (1.0 + t4 / m4) - d0 * (1.0 - phi) - d1 * phi) / (4.0 * phi * (1.0 - phi));
    const double root0 = 16.0 * t2, root1 = std::sqrt (d1), half = 0.5 * (root0 + root1);
    const double g = 2.0 / (half + std::sqrt (std::max (0.0, half * half + d2)));
    c.a1 = static_cast<float> (0.5 * (root0 - root1) * g);
    c.a2 = static_cast<float> (-0.25 * d2 * g * g);
    if (fa > 0.0)
    {
        c.b0 = c.b2 = static_cast<float> (g);
        c.b1 = static_cast<float> (-2.0 * g);
        return;
    }
    const double sum = 10.0 * t2, first = 0.5 * (sum + std::sqrt (std::max (0.0, sum * sum + d2 + 4.0)));   // what the high pass leaves: d1 - 16, d2 + 4
    c.b0 = static_cast<float> (first * g);
    c.b1 = static_cast<float> (6.0 * t2 * g);
    c.b2 = static_cast<float> ((sum - first) * g);
}

inline NoiseCoeffs computeNoiseCoeffs (float pitchSemis, float filterAmount, double sampleRate) noexcept
{
    NoiseCoeffs c;
    computeNoisePitchCoeffs (pitchSemis, c.pitchGain, c.lpC);
    computeNoiseBiquad (filterAmount, sampleRate, c);
    return c;
}

/** Caches pitch and filter noise coefficients independently (compared by bits): modulating pitch no longer recomputes filter pow/exp and vice versa. */
class NoiseCoeffCache
{
public:
    const NoiseCoeffs& get (float pitchSemis, float filterAmount, double sampleRate) noexcept
    {
        if (!pitchOk || !same (pitch, pitchSemis))
        {
            computeNoisePitchCoeffs (pitchSemis, coeffs.pitchGain, coeffs.lpC);
            pitch = pitchSemis;
            pitchOk = true;
        }
        if (!filterOk || !same (filter, filterAmount) || rate != sampleRate)
        {
            computeNoiseBiquad (filterAmount, sampleRate, coeffs);
            filter = filterAmount;
            rate = sampleRate;
            filterOk = true;
        }
        return coeffs;
    }

private:
    static bool same (float a, float b) noexcept { uint32_t x, y; std::memcpy (&x, &a, 4); std::memcpy (&y, &b, 4); return x == y; }
    bool pitchOk = false, filterOk = false;
    float pitch = 0.0f, filter = 0.0f;
    double rate = 0.0;
    NoiseCoeffs coeffs;
};

/** The constants of the noise colours (noiseSample () below) for one engine sample rate. The defaults are the values the colours were tuned with at 44.1 kHz; makeNoiseColour ()
    returns them untouched at that rate (the same bits as the code with the literals) and at any other rate the values that keep the spectrum, the event rate and the decay time:
    with r = 44100 / rate, a pole a becomes a^r (the same corner frequency) and its input gain keeps the gain at 0 Hz, a probability per sample p becomes p * r (the same events
    per second), a single sample impulse grows by 1 / r (the same area, so the same spectrum below the old Nyquist), a hold of n samples becomes n / r, and white noise grows by
    sqrt (1 / r) (the same power per Hz). Computed where the sample rate is set (Voice::prepare), never per sample. */
struct NoiseColour
{
    float white = 1.0f;                                              // gain of the white noise (colour 0)
    float pinkA[3] = { 0.99759f, 0.96518f, 0.61664f };               // pink: the three poles
    float pinkB[3] = { 0.0789971f, 0.2572882f, 0.9806376f };         //       their input gains
    float pinkDirect = 0.28870f;                                     //       the unfiltered part
    float brownIn = 0.03305f, brownA = 0.98571f;                     // brown: s = (s + in * w) * a
    float geigerRate = 1.05f / 44100.0f, geigerAmp = 20.1f;          // Geiger: clicks per sample and height of a click at the lowest Color (geigerClicks ())
    int tapeDelay = 1;                                               // tape hiss: w (t) - w (t - 1 / 44100 s), the delay in whole samples ...
    float tapeFrac = 0.0f, tapeGain = 0.5f;                          //            ... and its fraction (linear between two samples); the gain
    float vinylClickP = 0.0004f, vinylDecay = 0.96f;                 // vinyl: click probability, decay per sample
    float vinylDustP = 0.02f, vinylDust = 0.05f;                     //        dust probability, dust gain
    float hashHold = 6.0f;                                           // digital hash: hold length in samples (may be fractional: the remainder is carried)
    float velvetP = 0.015f, velvetAmp = 1.76f;                       // velvet: impulse probability, height
    float atmosK = 0.02f, atmosIn = 1.0f;                            // atmosphere: the coefficient of the two low passes, the input gain
};

/** Samples of the tape hiss delay line a generator keeps (NoiseColour::tapeDelay + 1 at most): 44.1 kHz up to 6 x 44.1 kHz. */
constexpr int kNoiseTapeMax = 6;
/** Floats of state of one noise generator. */
constexpr int kNoiseStateSize = 8;

inline NoiseColour makeNoiseColour (double sampleRate) noexcept
{
    NoiseColour c;
    if (sampleRate == 44100.0 || !(sampleRate > 0.0))
        return c; // the tuning rate: the literals themselves
    const double r = 44100.0 / sampleRate;
    const double white = std::sqrt (1.0 / r);
    const NoiseColour ref;
    auto pole = [r] (float a) noexcept { return std::pow (static_cast<double> (a), r); };
    c.white = static_cast<float> (white);
    for (int i = 0; i < 3; ++i)
    {
        const double a = pole (ref.pinkA[i]);
        c.pinkA[i] = static_cast<float> (a);
        c.pinkB[i] = static_cast<float> (static_cast<double> (ref.pinkB[i]) * (1.0 - a) / (1.0 - static_cast<double> (ref.pinkA[i])) * white);
    }
    c.pinkDirect = static_cast<float> (static_cast<double> (ref.pinkDirect) * white);
    {
        // s = (s + in * w) * a is the pole a with the input gain in * a
        const double a0 = static_cast<double> (ref.brownA), b0 = static_cast<double> (ref.brownIn) * a0;
        const double a = pole (ref.brownA), b = b0 * (1.0 - a) / (1.0 - a0) * white;
        c.brownA = static_cast<float> (a);
        c.brownIn = static_cast<float> (b / a);
    }
    c.geigerRate = static_cast<float> (static_cast<double> (ref.geigerRate) * r);
    c.geigerAmp = static_cast<float> (static_cast<double> (ref.geigerAmp) / r);
    {
        const double d = std::min (1.0 / r, static_cast<double> (kNoiseTapeMax));
        c.tapeDelay = static_cast<int> (d);
        c.tapeFrac = static_cast<float> (d - static_cast<double> (c.tapeDelay));
        c.tapeGain = static_cast<float> (static_cast<double> (ref.tapeGain) * white);
    }
    c.vinylClickP = static_cast<float> (static_cast<double> (ref.vinylClickP) * r);
    c.vinylDecay = static_cast<float> (pole (ref.vinylDecay));
    c.vinylDustP = static_cast<float> (static_cast<double> (ref.vinylDustP) * r);
    c.vinylDust = static_cast<float> (static_cast<double> (ref.vinylDust) / r);
    c.hashHold = static_cast<float> (static_cast<double> (ref.hashHold) / r);
    c.velvetP = static_cast<float> (static_cast<double> (ref.velvetP) * r);
    c.velvetAmp = static_cast<float> (static_cast<double> (ref.velvetAmp) / r);
    c.atmosK = static_cast<float> (1.0 - std::pow (1.0 - static_cast<double> (ref.atmosK), r));
    c.atmosIn = static_cast<float> (white);
    return c;
}

/** The clicks of the Geiger noise at a Color `c` (0 .. 1): their probability per sample and their height. Color has no filter here: it makes the clicks denser, from one per second to about 15 000,
    and lower. Two clicks cannot share a sample, which thins them out at the dense end. */
struct GeigerClicks { float probability = 0.0f, height = 0.0f; };
inline GeigerClicks geigerClicks (const NoiseColour& k, float c) noexcept
{
    const float d = 1.0f + 10.0f * std::clamp (c, 0.0f, 1.0f), d2 = d * d;
    const float q = k.geigerRate * d2 * d2;
    return { q / (1.0f + 0.7f * q), k.geigerAmp / (9.7f + c * (12.7f + 3.5f * c)) };
}

/** One sample of the noise generator of `colour` (noise.type 0 .. 8); `s`: kNoiseStateSize floats of state, zero at a note start. */
inline float noiseSample (int colour, float* s, Rng& r, const NoiseColour& c, bool fast, const GeigerClicks& geiger) noexcept
{
    // approximately Gaussian white noise (sum of six uniform numbers), level matched to the reference engine by measurement
    float w;
    if (fast)
    {
        // tier low: the six uniform numbers come from three draws of the generator (a 16 bit uniform number from each half of a draw): the same sum, half the generator work
        const uint32_t x0 = r.next(), x1 = r.next(), x2 = r.next();
        const float u = static_cast<float> (x0 >> 16) + static_cast<float> (x0 & 0xffffu) + static_cast<float> (x1 >> 16) + static_cast<float> (x1 & 0xffffu)
                      + static_cast<float> (x2 >> 16) + static_cast<float> (x2 & 0xffffu);
        w = (u * (1.0f / 65536.0f) - 3.0f) * 0.78f;
    }
    else
        w = (r.uni() + r.uni() + r.uni() + r.uni() + r.uni() + r.uni() - 3.0f) * 0.78f;
    // (the factor 0.78: in band density of the reference, its noise is band limited at the top: bands 20 .. 20 kHz measured +0.7 dB at equal total power)
    switch (colour)
    {
        case 1: // pink (three pole filter of white noise)
        {
            s[0] = c.pinkA[0] * s[0] + w * c.pinkB[0];
            s[1] = c.pinkA[1] * s[1] + w * c.pinkB[1];
            s[2] = c.pinkA[2] * s[2] + w * c.pinkB[2];
            return (s[0] + s[1] + s[2] + w * c.pinkDirect) * 0.25f * 0.82f;
        }
        case 2: // brown
            s[0] = (s[0] + c.brownIn * w) * c.brownA;
            return s[0] * 3.5f * 1.12f;
        case 3: // Geiger counter: single clicks of one height and either sign
            return r.uni() < geiger.probability ? (r.next() & 1u ? geiger.height : -geiger.height) : 0.0f;
        case 4: // tape hiss: high passed white noise, w (t) - w (t - 1 / 44100 s); s[j] is the sample j + 1 periods ago
        {
            const int k = c.tapeDelay;
            float d = k > 0 ? s[k - 1] : w;
            if (c.tapeFrac != 0.0f)
                d += c.tapeFrac * (s[k] - d);
            const float y = (w - d) * c.tapeGain;
            for (int j = k; j > 0; --j)
                s[j] = s[j - 1];
            s[0] = w;
            return y * 0.8f;
        }
        case 5: // vinyl: crackle with a decaying click
        {
            if (r.uni() < c.vinylClickP)
                s[0] = r.bi();
            s[0] *= c.vinylDecay;
            return (s[0] + (r.uni() < c.vinylDustP ? w * c.vinylDust : 0.0f)) * 1.93f;
        }
        case 6: // digital hash: sample and hold at 7350 Hz (a sixth of 44.1 kHz); the count goes down by one per sample and a new hold adds its length to what is left of it
        {
            if (--s[1] <= 0.0f)
            {
                s[0] = w;
                s[1] = s[1] <= -1.0f ? c.hashHold : s[1] + c.hashHold; // (-1: the first sample of a note, the count starts from zero)
            }
            return s[0];
        }
        case 7: // velvet noise
            return r.uni() < c.velvetP ? (r.next() & 1u ? c.velvetAmp : -c.velvetAmp) : 0.0f;
        case 8: // atmosphere: low passed noise
        {
            s[0] += c.atmosK * (w * c.atmosIn - s[0]);
            s[1] += c.atmosK * (s[0] - s[1]);
            return s[1] * 6.0f;
        }
        default:
            return w * c.white;
    }
}
} // namespace synth
} // namespace synthyboy
