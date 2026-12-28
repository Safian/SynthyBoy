// SynthyBoy - engine: the loudness models of the effects that a quality tier bypasses.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fx_makeup.h"
#include "convolve.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

#include "../dsp/util.h"
#include "fft.h"
#include "fx_makeup_tables.h"

namespace synthyboy
{
namespace synth
{
namespace makeup
{
namespace
{
constexpr double kLowestHz = 30.0;
constexpr double kBandsPerOctave = 6.0;

struct Table
{
    float freq[kBands], weight[kBands];
    Table()
    {
        double sum = 0.0;
        double w[kBands];
        for (int b = 0; b < kBands; ++b)
        {
            const double f = kLowestHz * std::exp2 (b / kBandsPerOctave);
            freq[b] = static_cast<float> (f);
            w[b] = std::pow (f, -1.5) * f; // power per Hz x bandwidth (proportional to f)
            sum += w[b];
        }
        for (int b = 0; b < kBands; ++b)
            weight[b] = static_cast<float> (w[b] / sum);
    }
};
const Table& table() noexcept
{
    static const Table t;
    return t;
}
} // namespace

float bandFreq (int band) noexcept { return table().freq[std::clamp (band, 0, kBands - 1)]; }
float bandWeight (int band) noexcept { return table().weight[std::clamp (band, 0, kBands - 1)]; }

float equalPowerMix (float mix, float wetPower) noexcept
{
    const float a = clamp01 (mix) * (kPif * 0.5f);
    const float c = std::cos (a), s = std::sin (a);
    return c * c + s * s * wetPower;
}

namespace
{
constexpr float kMeterCornerHz[4] = { 120.0f, 480.0f, 1900.0f, 7600.0f };
constexpr float kMeterKWeight[kMeterBands] = { 1.0f, 1.0f, 1.0f, 1.35f, 2.1f }; // the shelf of the K weighting above 1.7 kHz, as a gain of the energy of a band

int meterBandOf (float hz) noexcept
{
    int b = 0;
    while (b < 4 && hz > kMeterCornerHz[b])
        ++b;
    return b;
}
} // namespace

ProgramDesc standardProgram() noexcept
{
    static const ProgramDesc d = []
    {
        ProgramDesc out;
        double e[kMeterBands] = {}, total = 0.0;
        for (int b = 0; b < kBands; ++b)
            e[meterBandOf (bandFreq (b))] += bandWeight (b);
        for (int i = 0; i < kMeterBands; ++i)
        {
            e[i] *= kMeterKWeight[i];
            total += e[i];
        }
        for (int i = 0; i < kMeterBands; ++i)
            out.share[i] = static_cast<float> (e[i] / total);
        out.wide = 0.3f;
        out.valid = false;
        return out;
    }();
    return d;
}

float applyBands (const ProgramDesc& in, const BandGains& g) noexcept
{
    const ProgramDesc d = in.valid ? in : standardProgram();
    float p = 0.0f;
    for (int i = 0; i < kMeterBands; ++i)
        p += d.share[i] * ((1.0f - d.wide) * g.mono[i] + d.wide * g.wide[i]);
    return p;
}

void ProgramMeter::prepare (double sampleRate) noexcept
{
    sr = sampleRate;
    for (int i = 0; i < 4; ++i)
        coef[i] = static_cast<float> (1.0 - std::exp (-kTwoPi * kMeterCornerHz[i] / sampleRate));
    constPeriod = -1;
    reset();
}

void ProgramMeter::reset() noexcept
{
    for (auto& v : lp) v = 0.0f;
    for (auto& v : sum) v = 0.0;
    sumSide = 0.0;
    count = 0;
    for (auto& v : energy) v = 0.0;
    energySide = 0.0;
    slow = peak = fast = 0.0;
    seen = false;
}

void ProgramMeter::accumulate (const float* l, const float* r, int n) noexcept
{
    float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, a4 = 0.0f, side = 0.0f;
    float lp0 = lp[0], lp1 = lp[1], lp2 = lp[2], lp3 = lp[3];
    const float c0 = coef[0], c1 = coef[1], c2 = coef[2], c3 = coef[3];
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (l[i] + r[i]), sd = 0.5f * (l[i] - r[i]);
        side += sd * sd;
        lp0 += c0 * (m - lp0);
        lp1 += c1 * (m - lp1);
        lp2 += c2 * (m - lp2);
        lp3 += c3 * (m - lp3);
        const float b0 = lp0, b1 = lp1 - lp0, b2 = lp2 - lp1, b3 = lp3 - lp2, b4 = m - lp3;
        a0 += b0 * b0; a1 += b1 * b1; a2 += b2 * b2; a3 += b3 * b3; a4 += b4 * b4;
    }
    sum[0] += a0; sum[1] += a1; sum[2] += a2; sum[3] += a3; sum[4] += a4;
    sumSide += side;
    count += n;
    lp[0] = flushDenormal (lp0);
    lp[1] = flushDenormal (lp1);
    lp[2] = flushDenormal (lp2);
    lp[3] = flushDenormal (lp3);
}

void ProgramMeter::endPeriod (int periodSamples) noexcept
{
    if (count <= 0)
        return;
    double total = sumSide;
    for (int i = 0; i < kMeterBands; ++i)
        total += sum[i];
    if (constPeriod != periodSamples)
    {
        // (the constants depend on the period and the sample rate only: made again when either changes)
        kSlowC = 1.0 - std::exp (-static_cast<double> (periodSamples) / (1.0 * sr));
        kHoldC = std::exp (-static_cast<double> (periodSamples) / (4.0 * sr));
        kFastC = 1.0 - std::exp (-static_cast<double> (periodSamples) / (0.1 * sr));
        constPeriod = periodSamples;
    }
    {
        // the steadiness: a slow mean (a second) against the held peak of the loudest 100 ms (silence counts: a pluck line leaves gaps)
        const double kSlow = kSlowC, kHold = kHoldC;
        const double inst = total / static_cast<double> (count);
        slow += (inst - slow) * kSlow;
        fast += (inst - fast) * kFastC;
        peak = std::max (fast, peak * kHold);
    }
    if (total > 1.0e-12 * static_cast<double> (count))
    {
        const double k = seen ? kFastC : 1.0;   // (the same expression as the smoothing of `fast`)
        for (int i = 0; i < kMeterBands; ++i)
            energy[i] += (sum[i] / static_cast<double> (count) - energy[i]) * k;
        energySide += (sumSide / static_cast<double> (count) - energySide) * k;
        seen = true;
    }
    for (auto& v : sum) v = 0.0;
    sumSide = 0.0;
    count = 0;
}

ProgramDesc ProgramMeter::desc() const noexcept
{
    ProgramDesc d;
    if (!seen)
        return d;
    double total = 0.0, raw = energySide;
    double w[kMeterBands];
    for (int i = 0; i < kMeterBands; ++i)
    {
        w[i] = energy[i] * kMeterKWeight[i];
        total += w[i];
        raw += energy[i];
    }
    if (total <= 0.0)
        return d;
    for (int i = 0; i < kMeterBands; ++i)
        d.share[i] = static_cast<float> (w[i] / total);
    d.wide = static_cast<float> (std::min (1.0, 2.0 * energySide / std::max (raw, 1.0e-30)));
    d.steady = peak > 1.0e-18 ? static_cast<float> (std::clamp (slow / peak, 0.0, 1.0)) : 0.4f;
    d.valid = true;
    return d;
}

namespace
{
/** Linear interpolation of ys over xs (ascending), clamped at both ends. */
float interp (const float* xs, const float* ys, int n, float x) noexcept
{
    if (x <= xs[0])
        return ys[0];
    for (int i = 1; i < n; ++i)
        if (x <= xs[i])
            return ys[i - 1] + (ys[i] - ys[i - 1]) * (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
    return ys[n - 1];
}

/** Position of x in the ascending grid xs as an index and a fraction (clamped). */
void locate (const float* xs, int n, float x, int& i, float& f) noexcept
{
    if (x <= xs[0]) { i = 0; f = 0.0f; return; }
    if (x >= xs[n - 1]) { i = n - 2; f = 1.0f; return; }
    i = 0;
    while (i < n - 2 && x > xs[i + 1])
        ++i;
    f = (x - xs[i]) / (xs[i + 1] - xs[i]);
}

float fromDb (float db) noexcept { return std::pow (10.0f, db * 0.1f); }
} // namespace

float reverbWetDb (const ReverbIn& in) noexcept
{
    // what the two cuts take from the calibration program (dB): the first order cuts of the Plate, the shelves of the others (measured with bench/fx_makeup_calibrate)
    static constexpr float kPos[8] = { 0.0f, 0.1f, 0.2f, 0.35f, 0.5f, 0.65f, 0.8f, 1.0f };
    static constexpr float kPlateLow[8] = { 0.0f, -3.43f, -5.84f, -8.75f, -11.95f, -16.3f, -24.98f, -81.0f }, kPlateHigh[8] = { 0.0f, 0.0f, -0.01f, -0.07f, -0.19f, -0.45f, -1.09f, -90.0f };
    static constexpr float kShelfLow[8] = { 0.0f, -0.09f, -0.39f, -1.28f, -2.68f, -4.46f, -6.42f, -8.97f }, kShelfHigh[8] = { 0.0f, -0.02f, -0.09f, -0.27f, -0.52f, -0.82f, -1.18f, -1.78f };
    const bool plate = in.type == 0;
    const float cut = fromDb (interp (kPos, plate ? kPlateLow : kShelfLow, 8, in.lowCut) + interp (kPos, plate ? kPlateHigh : kShelfHigh, 8, in.highCut));
    const float mono = 0.85f;   // the mean of two channels that share 70 % of their power
    const auto loop = [cut] (float g) { return cut / std::max (1.0f - g * g * cut, 0.02f); };   // the cuts are inside the loop
    float power = 1.0f;
    switch (in.type)
    {
        case 0:
        {
            const float r = 1.0f - in.size;
            const float g = 0.97f * (1.0f - r * r * r * r * r * r);
            power = mono * 5.0f * 1.029f * 0.3523f * 0.3523f * cut / (1.0f - g * g) * 0.5f * (1.0f + in.width * in.width);
            break;
        }
        case 1: power = loop (std::exp (-1.7266f * std::exp2 (5.0f * in.size - 10.0f * in.decay))); break;
        case 2: power = mono * loop (std::pow (std::max (in.size, 0.0f), 0.8f)); break;
        case 3: power = mono * loop (in.decay); break;
        default: power = 0.78f * mono * cut / std::max (1.0f - in.decay * in.decay, 0.02f); break;
    }
    return 10.0f * std::log10 (std::max (power, 1.0e-9f));
}

float reverbPower (float mixPct, float wetDb, const ProgramDesc& d) noexcept
{
    const float kappa = kReverbLoudnessPluck + (kReverbLoudnessHeld - kReverbLoudnessPluck) * std::pow (clamp01 (d.steady), kReverbSteadyPower);
    const float s = std::sin (clamp01 (mixPct * 0.01f) * (kPif * 0.5f)), wet = s * s, dry = 1.0f - wet * wet;   // MixGains of fx_reverb.h
    return dry * dry + wet * wet * kappa * fromDb (wetDb);
}

namespace
{
/** One cell of a band table (dB, mono five then wide five) as gains in power. */
BandGains fromCell (const float* cell) noexcept
{
    BandGains g;
    for (int i = 0; i < kMeterBands; ++i)
    {
        g.mono[i] = fromDb (cell[i]);
        g.wide[i] = fromDb (cell[kMeterBands + i]);
    }
    return g;
}
BandGains mixGains (const BandGains& a, const BandGains& b, float t) noexcept
{
    BandGains g;
    for (int i = 0; i < kMeterBands; ++i)
    {
        g.mono[i] = a.mono[i] + (b.mono[i] - a.mono[i]) * t;
        g.wide[i] = a.wide[i] + (b.wide[i] - a.wide[i]) * t;
    }
    return g;
}
} // namespace

BandGains flangerBandGains (float feedbackPct, float centreHz) noexcept
{
    using namespace tables;
    int i, j;
    float fi, fj;
    locate (kFlangerFbPct, kFlangerFb, std::clamp (feedbackPct, -100.0f, 100.0f), i, fi);
    static const struct LogCentres
    {
        float v[kFlangerCentre];
        LogCentres() { for (int k = 0; k < kFlangerCentre; ++k) v[k] = std::log (kFlangerCentreHz[k]); }
    } lg;
    locate (lg.v, kFlangerCentre, std::clamp (std::log (std::max (centreHz, 20.0f)), lg.v[0], lg.v[kFlangerCentre - 1]), j, fj);
    return mixGains (mixGains (fromCell (kFlangerBands[i][j]), fromCell (kFlangerBands[i][j + 1]), fj),
                     mixGains (fromCell (kFlangerBands[i + 1][j]), fromCell (kFlangerBands[i + 1][j + 1]), fj), fi);
}

float flangerPower (float mixPct, const BandGains& wet, const ProgramDesc& d) noexcept
{
    return equalPowerMix (mixPct * 0.01f, kFlangerLoudness * applyBands (d, wet));
}

BandGains hyperBandGains (int unison, float hyperMixPct, float dimMixPct) noexcept
{
    // ClassicHyper (fx_hyper.h): dry (1 - w) + 0.45 w, `unison` delayed voices through a second order high pass at 240 Hz, unrelated to the dry signal and to each other
    // (w = sin^2 of the Mix knob; 1.5: between noise, 1.2, and held chords, 1.9, whose loudest 100 ms ride on the beating of the voices); the Dimension adds two unrelated taps of the mid to each side, their squared gains sum to 0.4765^2
    static const std::array<float, kMeterBands> voicePower = [] {
        std::array<float, kMeterBands> p {};
        std::array<float, kMeterBands> sum {};
        for (int b = 0; b < kBands; ++b)
        {
            const float x = bandFreq (b) / 240.0f, x4 = x * x * x * x;
            const size_t m = static_cast<size_t> (meterBandOf (bandFreq (b)));
            p[m] += bandWeight (b) * x4 / (1.0f + x4);
            sum[m] += bandWeight (b);
        }
        for (size_t m = 0; m < p.size(); ++m)
            p[m] = sum[m] > 0.0f ? p[m] / sum[m] : 1.0f;
        return p;
    }();
    const float u = static_cast<float> (std::clamp (unison, 0, 7));
    const float s = u > 0.0f ? std::sin (0.5f * kPif * clamp01 (hyperMixPct * 0.01f)) : 0.0f, w = s * s, dry = 1.0f - 0.55f * w;
    const float dim = 0.4765f * clamp01 (dimMixPct * 0.01f), side = 2.0f * dim * dim;
    BandGains g;
    for (int k = 0; k < kMeterBands; ++k)
    {
        const float voices = 1.5f * w * w * u * voicePower[static_cast<size_t> (k)];
        g.mono[k] = dry * dry + voices + side * (dry * dry + 0.5f * voices);   // the voices of the two sides are unrelated: the mid holds half of their power
        g.wide[k] = (dry * dry + voices) * (1.0f + 0.5f * side);
    }
    return g;
}

float hyperPower (const BandGains& whole, const ProgramDesc& d) noexcept
{
    return std::max (applyBands (d, whole), 1.0e-4f);
}

float bodeGain (float mixPct, float feedPct, float shiftHz) noexcept
{
    // the wet path is unrelated to the dry one (its delay); the feedback loop (0.96 of the knob) adds the power of its passes, less of it once each pass is shifted
    const float m = clamp01 (mixPct * 0.01f), feed = clamp01 (feedPct * 0.01f), loop = 0.96f * feed;
    const float t = clamp01 (shiftHz * 0.2f);
    const float wet = std::pow (1.0f - loop * loop, -(1.0f - t * (0.2f + 0.41f * feed)));
    return (1.0f - m) * (1.0f - m) + m * m * wet;
}

float bodePower (float gain, bool monoInput, const ProgramDesc& d) noexcept
{
    return monoInput ? gain * (1.0f - 0.5f * (d.valid ? d.wide : standardProgram().wide)) : gain;   // the mono sum (L + R) / 2 keeps the mid and drops the side, dry and wet alike
}

bool irBandSpectrum (const float* irL, const float* irR, int frames, double sampleRate, BandSpectrum& out)
{
    out = BandSpectrum();
    if (irL == nullptr || irR == nullptr || frames <= 0 || sampleRate <= 0.0)
        return false;
    int n = 1 << 16;
    while (n < frames && n < (1 << 21))
        n <<= 1;
    fx::Radix2FFT fft (n);
    std::vector<fx::Complex> spec (static_cast<size_t> (n));
    const int usable = std::min (frames, n);
    const double edge = std::exp2 (1.0 / (2.0 * kBandsPerOctave));
    double power[kBands] = {}, re[kBands] = {}, im[kBands] = {};
    int count[kBands] = {};
    for (int ch = 0; ch < 2; ++ch)
    {
        fft.forwardReal (ch == 0 ? irL : irR, usable, spec.data());
        for (int b = 0; b < kBands; ++b)
        {
            const double lo = table().freq[b] / edge, hi = table().freq[b] * edge;
            const int k0 = std::max (1, static_cast<int> (std::ceil (lo * n / sampleRate)));
            const int k1 = std::min (n / 2 - 1, static_cast<int> (std::floor (hi * n / sampleRate)));
            if (k1 < k0)
            {
                // a band narrower than a bin (cannot happen at 64 k, kept for safety): the nearest bin
                const int k = std::clamp (static_cast<int> (std::lround (table().freq[b] * n / sampleRate)), 1, n / 2 - 1);
                power[b] += spec[static_cast<size_t> (k)].norm();
                re[b] += spec[static_cast<size_t> (k)].r;
                im[b] += spec[static_cast<size_t> (k)].i;
                ++count[b];
                continue;
            }
            for (int k = k0; k <= k1; ++k)
            {
                power[b] += spec[static_cast<size_t> (k)].norm();
                re[b] += spec[static_cast<size_t> (k)].r;
                im[b] += spec[static_cast<size_t> (k)].i;
                ++count[b];
            }
        }
    }
    for (int b = 0; b < kBands; ++b)
    {
        const double c = std::max (count[b], 1);
        out.power[b] = static_cast<float> (power[b] / c);
        out.re[b] = static_cast<float> (re[b] / c);
        out.im[b] = static_cast<float> (im[b] / c);
    }
    out.valid = true;
    return true;
}

void convolveBandPowers (const BandSpectrum& spec, const WetShaping& sh, float mix, double sampleRate, float (&out)[kBands], float (&coherent)[kBands]) noexcept
{
    if (!spec.valid)
    {
        for (auto& v : out) v = 1.0f;
        for (auto& v : coherent) v = 1.0f;
        return;
    }
    const float a = clamp01 (mix) * (kPif * 0.5f);
    const float s = std::sin (a) * std::sin (a), c = 1.0f - s * s;
    const bool tone = sh.tone != 0.0f;
    const fx::Convolve::ToneFilter filter = tone ? fx::Convolve::toneFilter (static_cast<double> (sh.tone), sampleRate) : fx::Convolve::ToneFilter {};
    static const double kBandWidthFrac = std::exp2 (1.0 / kBandsPerOctave) - 1.0;
    const double delaySamples = static_cast<double> (sh.delaySeconds) * sampleRate;
    const double invSr = 1.0 / sampleRate;
    const Table& tab = table();
    for (int b = 0; b < kBands; ++b)
    {
        const double w = kTwoPi * tab.freq[b] * invSr; // rad per sample
        double hr = spec.re[b], hi = spec.im[b], pw = spec.power[b];
        if (tone)
        {
            // the band pass of the tone at the band centre
            const double c1 = std::cos (w), s1 = -std::sin (w), c2 = std::cos (2.0 * w), s2 = -std::sin (2.0 * w); // z^-1, z^-2
            const double ur = filter.b * (1.0 - c2), ui = -filter.b * s2, dr = 1.0 + filter.a1 * c1 + filter.a2 * c2, di = filter.a1 * s1 + filter.a2 * s2, dd = dr * dr + di * di;
            const double tr = (ur * dr + ui * di) / dd, ti = (ui * dr - ur * di) / dd;
            const double nr = hr * tr - hi * ti, ni = hr * ti + hi * tr;
            hr = nr;
            hi = ni;
            pw *= tr * tr + ti * ti;
        }
        if (sh.delaySeconds > 0.0f)
        {
            // pre delay: the phase of the band centre, and the loss of coherence across the width of the band (a sinc of half the phase spread)
            const double ph = w * delaySamples;
            const double spread = 0.5 * w * kBandWidthFrac * delaySamples;
            const double sinc = spread > 1.0e-6 ? std::sin (spread) / spread : 1.0;
            const double cr = std::cos (ph) * sinc, ci = -std::sin (ph) * sinc;
            const double nr = hr * cr - hi * ci, ni = hr * ci + hi * cr;
            hr = nr;
            hi = ni;
        }
        coherent[b] = static_cast<float> (c + s * hr);
        out[b] = static_cast<float> (std::max (static_cast<double> (c) * c + 2.0 * c * s * hr + static_cast<double> (s) * s * pw, 0.0));
    }
}

namespace
{
/** What the weights need of the band table: the meter band of every band and the (floored) weight of every meter band, made once. */
struct MeterMap
{
    int meterBand[kBands];
    double inBand[kMeterBands];
    MeterMap()
    {
        for (auto& v : inBand) v = 0.0;
        const Table& t = table();
        for (int b = 0; b < kBands; ++b)
        {
            meterBand[b] = meterBandOf (t.freq[b]);
            inBand[meterBand[b]] += t.weight[b];
        }
        for (auto& v : inBand) v = std::max (v, 1.0e-30);
    }
};
const MeterMap& meterMap() noexcept
{
    static const MeterMap m;
    return m;
}

float weightedMeanW (const float (&v)[kBands], const BandWeights& w) noexcept
{
    double total = 0.0;
    for (int b = 0; b < kBands; ++b)
        total += static_cast<double> (w.w[b]) * v[b];
    return static_cast<float> (total);
}
} // namespace

void updateWeights (BandWeights& out, const ProgramDesc& d) noexcept
{
    if (out.built && out.valid == d.valid)
    {
        bool same = true;
        for (int i = 0; i < kMeterBands && same; ++i)
            same = out.share[i] == d.share[i];
        if (same || ! d.valid)
            return;
    }
    const Table& t = table();
    if (d.valid)
    {
        const MeterMap& m = meterMap();
        for (int b = 0; b < kBands; ++b)
            out.w[b] = static_cast<float> (d.share[m.meterBand[b]] * t.weight[b] / m.inBand[m.meterBand[b]]);
    }
    else
        for (int b = 0; b < kBands; ++b)
            out.w[b] = t.weight[b];
    out.valid = d.valid;
    for (int i = 0; i < kMeterBands; ++i)
        out.share[i] = d.share[i];
    out.built = true;
}

float convolvePower (const float (&bandPower)[kBands], const BandWeights& weights) noexcept { return std::max (weightedMeanW (bandPower, weights), 1.0e-6f); }
float convolveCoherent (const float (&coherent)[kBands], const BandWeights& weights) noexcept { return weightedMeanW (coherent, weights); }
} // namespace makeup
} // namespace synth
} // namespace synthyboy
