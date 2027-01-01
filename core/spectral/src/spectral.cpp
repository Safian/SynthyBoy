// SynthyBoy - core/spectral: the spectral oscillator DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/spectral/spectral.h"
#include "synthyboy/spectral/kernels.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <cstring>

// No fused multiply-add: -ffp-contract=off comes from synthyboy_apply_cxx_flags (root CMakeLists.txt).

namespace synthyboy
{
namespace spectral
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kOutputScale = 1.0f / 1.25f; // 1.25: the sum of Hann (analysis) times squared Hann (output) at a quarter overlap
/** The voice stops when the play head runs out, with a fade of this length. */
constexpr int kEndFade = 48;
/** How far the bins of a frozen frame are pulled towards their own centres, a share of the distance. */
constexpr float kFrozenPull = 0.0225f;

const float* hannTable() noexcept
{
    static const struct Table
    {
        float w[kFftSize];
        Table()
        {
            for (int i = 0; i < kFftSize; ++i)
                w[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * kPi * i / kFftSize));
        }
    } table;
    return table.w;
}

float hannAt (int n) noexcept { return hannTable()[n]; }

/** What the bins of a partial do when it moves by a displacement that is not a whole number of bins (measured, docs/dsp-knowledge/spectral-frames.md): each one runs a little off the
    frequency of the partial, so that they drift apart and the partial beats, and its strength in the sum depends on the side it lies on. Rows: the part of the displacement over the whole number
    (-0.5 .. 0.5), columns: the bin minus the partial (-2.25 .. 2.25 bins). */
struct SpreadTable
{
    static constexpr int kRows = 41, kColumns = 73;
    static constexpr float kReach = 2.25f, kPerRow = 40.0f, kPerColumn = 16.0f;
    float error[kRows][kColumns];   // bins, for ratios from 1 up
    float gain[kRows][kColumns];

    SpreadTable()
    {
        // the errors in 1/1000 bin for a displacement 0, 0.1 .. 0.5 over a whole number, bins -2.25, -2 .. 2.25 from the partial
        static constexpr float kError[6][19] = {
            { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
            { -100, -95, -87, -70, -62, -63, -64, -40, -20, -21, -21, 23, 69, 97, 126, 228, 300, 310, 320 },
            { -190, -180, -167, -149, -129, -113, -114, -84, -46, -31, -28, 30, 106, 144, 169, 273, 404, 410, 420 },
            { -260, -247, -239, -215, -185, -162, -154, -110, -57, -29, -21, 52, 135, 195, 217, 314, 403, 430, 440 },
            { -340, -318, -301, -265, -220, -195, -170, -110, -38, -18, 15, 96, 179, 212, 259, 346, 400, 433, 440 },
            { -400, -380, -355, -309, -238, -213, -183, -107, -27, 0, 27, 107, 183, 213, 238, 309, 355, 380, 400 } };
        for (int row = 0; row < kRows; ++row)
            for (int column = 0; column < kColumns; ++column)
            {
                const float q = static_cast<float> (row) / kPerRow - 0.5f, u = static_cast<float> (column) / kPerColumn - kReach, side = q < 0.0f ? -1.0f : 1.0f;
                const float x = std::fabs (q) * 10.0f, y = (u * side + kReach) * 4.0f;
                const int a = std::min (4, static_cast<int> (x)), b = std::min (17, static_cast<int> (y));
                const float fx = x - static_cast<float> (a), fy = y - static_cast<float> (b);
                error[row][column] = side * 0.001f * ((1.0f - fx) * (kError[a][b] * (1.0f - fy) + kError[a][b + 1] * fy) + fx * (kError[a + 1][b] * (1.0f - fy) + kError[a + 1][b + 1] * fy));
                // the strength of the bin in the sum over what the window leaves of a bin that far beside the partial it plays; both sum up to the level of the partial that stands still
                const float v = std::fabs (u - q), window = v < 1.0e-3f ? 1.0f : std::fabs (v - 1.0f) < 1.0e-3f ? 2.0f / 3.0f : std::fabs (v - 2.0f) < 1.0e-3f ? 1.0f / 6.0f
                                  : 4.0f * std::sin (static_cast<float> (kPi) * v) / (static_cast<float> (kPi) * v * (1.0f - v * v) * (4.0f - v * v));
                const float level = std::pow (10.0f, 0.05f * (-2.4f + 2.5f * std::fabs (q) - 8.0f * (1.0f - 2.0f * std::fabs (q)) * side * u));
                const float full = std::min (kMaxGain, level / std::max (0.02f, window)), near = std::min (1.0f, std::fabs (q) * 10.0f);
                gain[row][column] = 1.0f + (full - 1.0f) * near * std::max (0.0f, std::min (1.0f, (kReach - std::fabs (u)) * 4.0f));
            }
    }
    static constexpr float kMaxGain = 1.7f;
    static const SpreadTable& instance() { static const SpreadTable table; return table; }
};

/** The bins `from` .. `to` around the peak `centre` of the analysis, which move by a displacement `over` bins over a whole number; `partial` = the place of the partial in bins. */
void spreadPartial (const SpreadTable& table, float* mag, float* freq, int from, int to, float partial, float over, float errorScale) noexcept
{
    const float x = (over + 0.5f) * SpreadTable::kPerRow;
    const int row = std::max (0, std::min (SpreadTable::kRows - 2, static_cast<int> (x)));
    const float fx = x - static_cast<float> (row);
    const float *e0 = table.error[row], *e1 = table.error[row + 1], *g0 = table.gain[row], *g1 = table.gain[row + 1];
    for (int k = from; k <= to; ++k)
    {
        const float y = std::max (0.0f, std::min (static_cast<float> (SpreadTable::kColumns - 1), (static_cast<float> (k) - partial + SpreadTable::kReach) * SpreadTable::kPerColumn));
        const int c = std::min (SpreadTable::kColumns - 2, static_cast<int> (y));
        const float fy = y - static_cast<float> (c);
        const float a0 = e0[c] + (e0[c + 1] - e0[c]) * fy, a1 = e1[c] + (e1[c + 1] - e1[c]) * fy;
        const float b0 = g0[c] + (g0[c + 1] - g0[c]) * fy, b1 = g1[c] + (g1[c + 1] - g1[c]) * fy;
        freq[k] += errorScale * (a0 + (a1 - a0) * fx);
        mag[k] *= b0 + (b1 - b0) * fx;
    }
}

float wrapPi (float x) noexcept
{
    while (x > 3.14159265f) x -= kTwoPi;
    while (x < -3.14159265f) x += kTwoPi;
    return x;
}

float clamp01 (float v) noexcept { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : (v == v ? v : 0.0f)); }
} // namespace

// ---- FFT ---------------------------------------------------------------------------------------------------------------------------

Fft::Fft()
{
    for (int i = 0; i < kFftSize / 2; ++i)
    {
        cosTable_[i] = static_cast<float> (std::cos (2.0 * kPi * i / kFftSize));
        sinTable_[i] = static_cast<float> (-std::sin (2.0 * kPi * i / kFftSize));
    }
    int bits = 0;
    while ((1 << bits) < kFftSize)
        ++bits;
    for (int i = 0; i < kFftSize; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            r |= ((i >> b) & 1) << (bits - 1 - b);
        bitReverse_[i] = static_cast<uint16_t> (r);
    }
}

const Fft& Fft::instance() noexcept
{
    static const Fft fft;
    return fft;
}

void Fft::run (float* re, float* im, bool inverse) const noexcept
{
    for (int i = 0; i < kFftSize; ++i)
    {
        const int j = bitReverse_[i];
        if (j > i)
        {
            std::swap (re[i], re[j]);
            std::swap (im[i], im[j]);
        }
    }
    // Stage len == 2: twiddle is exact (1, 0), zero multiplications.
    for (int start = 0; start < kFftSize; start += 2)
    {
        const float ra = re[start], ia = im[start], rb = re[start + 1], ib = im[start + 1];
        re[start] = ra + rb;
        im[start] = ia + ib;
        re[start + 1] = ra - rb;
        im[start + 1] = ia - ib;
    }
    int step = kFftSize >> 2;
    for (int len = 4; len <= kFftSize; len <<= 1, step >>= 1)
    {
        const int half = len >> 1;
        for (int start = 0; start < kFftSize; start += len)
        {
            // k == 0: twiddle is exact (1, 0)
            {
                const int b = start + half;
                const float ra = re[start], ia = im[start], rb = re[b], ib = im[b];
                re[start] = ra + rb;
                im[start] = ia + ib;
                re[b] = ra - rb;
                im[b] = ia - ib;
            }
            int tw = step;
            for (int k = 1; k < half; ++k, tw += step)
            {
                const float wr = cosTable_[tw], wi = inverse ? -sinTable_[tw] : sinTable_[tw];
                const int a = start + k, b = a + half;
                const float ra = re[a], ia = im[a], rb = re[b], ib = im[b];
                const float tr = rb * wr - ib * wi, ti = rb * wi + ib * wr;
                re[b] = ra - tr;
                im[b] = ia - ti;
                re[a] = ra + tr;
                im[a] = ia + ti;
            }
        }
    }
    if (inverse)
        for (int i = 0; i < kFftSize; ++i)
        {
            re[i] *= 1.0f / kFftSize;
            im[i] *= 1.0f / kFftSize;
        }
}

void Fft::forward (float* re, float* im) const noexcept { run (re, im, false); }
void Fft::inverse (float* re, float* im) const noexcept { run (re, im, true); }

// ---- analysis ----------------------------------------------------------------------------------------------------------------------

bool Analysis::build (const SampleView& sample) noexcept
{
    static std::atomic<uint64_t> nextId { 1 };
    id_ = nextId.fetch_add (1);
    fileFrames_ = 0;
    channels_ = 0;
    if (! sample.isValid())
        return false;
    channels_ = std::min (2, sample.numChannels);
    for (int ch = 0; ch < channels_; ++ch)
        data_[ch] = sample.channelData[ch];
    fileFrames_ = sample.numFrames;
    fileRate_ = sample.sampleRate;
    return true;
}

/** kFftSize samples from `at` on, silence outside of the file; reversed: the last one first. */
void Analysis::cut (int ch, int64_t at, float* out, bool reversed) const noexcept
{
    const int64_t from = std::max<int64_t> (0, std::min<int64_t> (kFftSize, -at)), to = std::max<int64_t> (from, std::min<int64_t> (kFftSize, fileFrames_ - at));
    std::fill (out, out + from, 0.0f);
    if (to > from)
        std::memcpy (out + from, data_[ch] + at + from, sizeof (float) * static_cast<size_t> (to - from));
    std::fill (out + to, out + kFftSize, 0.0f);
    if (reversed)
        std::reverse (out, out + kFftSize);
}

void Analysis::read (int ch, int64_t at, float* mag, float* phase, float* freq, Scratch& scratch, float* last, int64_t* lastAt, bool reversed) const noexcept
{
    const int64_t earlier = reversed ? at + kHop : at - kHop;
    const bool neon = kernels::haveNeon();
    const kernels::RealIfft& fft = kernels::RealIfft::instance();
    float* const samples = scratch.re;
    cut (ch, at, samples, reversed);
    fft.analyse (samples, hannTable(), mag, phase, scratch.zr, scratch.zi, neon);
    const float* before = last;
    if (last == nullptr || *lastAt != earlier)
    {
        cut (ch, earlier, samples, reversed);
        fft.analyse (samples, hannTable(), nullptr, scratch.im, scratch.zr, scratch.zi, neon);
        before = scratch.im;
    }
    kernels::binFrequencies (phase, before, freq, kBins, neon);
    if (last != nullptr)
    {
        std::memcpy (last, phase, sizeof (float) * kBins);
        *lastAt = at;
    }
}

double Analysis::energyCentre (int64_t at, bool reversed) const noexcept
{
    const float* const w = hannTable();
    const int from = static_cast<int> (std::max<int64_t> (0, std::min<int64_t> (kFftSize, -at))), to = static_cast<int> (std::max<int64_t> (from, std::min<int64_t> (kFftSize, fileFrames_ - at)));
    double energy = 1.0e-12, moment = 0.0;
    for (int ch = 0; ch < channels_; ++ch)
    {
        const float* x = data_[ch] + at;
        // blocks of 32 samples: the centre is needed to a few samples only
        for (int b = from & ~31; b < to; b += 32)
        {
            float e = 0.0f;
            for (int n = std::max (b, from); n < std::min (b + 32, to); ++n)
            {
                const float v = x[n] * w[n];
                e += v * v;
            }
            energy += e;
            moment += static_cast<double> (e) * (b + 16 - kFftSize / 2);
        }
    }
    return (reversed ? -moment : moment) / energy;
}

// ---- spectral filter ---------------------------------------------------------------------------------------------------------------

void buildFilterGains (float* gains, const float* x, const float* y, int numPoints, float shift, float mix, double binHz) noexcept
{
    mix = clamp01 (mix);
    if (numPoints < 1 || x == nullptr || y == nullptr)
    {
        for (int k = 0; k < kBins; ++k)
            gains[k] = 1.0f;
        return;
    }
    const float offset = std::max (-1.0f, std::min (1.0f, shift)) * 0.5f;
    static const double kInvLog1000 = 1.0 / std::log (1000.0);
    int segment = 0; // pos is non-decreasing with k, so the walk is O(kBins + numPoints)
    for (int k = 0; k < kBins; ++k)
    {
        const double f = std::max (20.0, static_cast<double> (k) * binHz);
        const float pos = std::min (1.0f, std::max (0.0f, static_cast<float> (std::log (f * 0.05) * kInvLog1000))) - offset;
        float value;
        if (pos <= x[0])
            value = y[0];
        else if (pos >= x[numPoints - 1])
            value = y[numPoints - 1];
        else
        {
            while (segment + 1 < numPoints - 1 && pos > x[segment + 1])
                ++segment;
            const float span = x[segment + 1] - x[segment];
            const float t = span > 1.0e-9f ? (pos - x[segment]) / span : 0.0f;
            value = y[segment] + (y[segment + 1] - y[segment]) * t;
        }
        const float gain = std::max (0.0f, 2.0f * value);
        gains[k] = (1.0f - mix) + mix * gain * gain * gain;
    }
}

// ---- spectral warps ----------------------------------------------------------------------------------------------------------------

namespace testhooks
{
/** Tests only (core/tests/test_spectral_add_harmonics.cpp declares it): the Add Harmonics warp with the division of every harmonic, as it was before the multiplications by 0.5 and 0.25. */
bool referenceAddHarmonics = false;
} // namespace testhooks

namespace
{
/** One spectral warp on the magnitudes m and the frequencies f (radians per file sample) of a frame. Returns an extra pitch ratio (1 = none). `twist` receives the phase twist. */
float applyWarp (int w, float a, float v, float* m, float* f, float* tm, float* tf, float* smear, float& twist, Scratch* cache) noexcept
{
    a = clamp01 (a);
    v = clamp01 (v);
    const auto copyOut = [&]
    {
        std::memcpy (tm, m, sizeof (float) * kBins);
        std::memcpy (tf, f, sizeof (float) * kBins);
    };
    const auto copyBack = [&]
    {
        std::memcpy (m, tm, sizeof (float) * kBins);
        std::memcpy (f, tf, sizeof (float) * kBins);
    };
    // the regions around the peaks move as a whole to `factor` times the frequency of their peak, over `dry` times the spectrum itself; keepStrongest: the region of the strongest peak stays
    const auto movePeaks = [&] (float factor, float dry, bool keepStrongest)
    {
        int strongest = -1;
        if (keepStrongest)
        {
            strongest = 1;
            for (int k = 2; k < kBins; ++k)
                if (m[k] > m[strongest])
                    strongest = k;
        }
        for (int k = 0; k < kBins; ++k)
        {
            tm[k] = dry * m[k];
            tf[k] = f[k];
        }
        const float wet = (1.0f - dry) * (keepStrongest || factor > 1.0f ? 1.0f : 0.68f); // (the octave below is 3 dB quieter)
        for (int first = 1; first < kBins;)
        {
            int peak = first;
            while (peak + 1 < kBins && m[peak + 1] > m[peak])
                ++peak;
            int last = peak;
            while (last + 1 < kBins && m[last + 1] <= m[last])
                ++last;
            const float ratio = peak == strongest ? 1.0f : factor;
            const int offset = static_cast<int> (std::lround (static_cast<float> (peak) * (ratio - 1.0f)));
            const float turn = f[peak] * (ratio - 1.0f);
            for (int k = std::max (first, 1 - offset); k <= last && k + offset < kBins; ++k)
                if (const float value = wet * m[k]; value > tm[k + offset])
                {
                    tm[k + offset] = value;
                    tf[k + offset] = f[k] + turn;
                }
            first = last + 1;
        }
        copyBack();
    };
    switch (static_cast<Warp> (w))
    {
        case Warp::comb:
        {
            // teeth of 50 .. 1000 bins (the amount): over the first half of a tooth the level falls from +6 dB to 0 dB, over the second half from 0 dB to -12 dB; the variation makes both bends steeper. A bin with an edge of a tooth in it gets the mean of both sides (m-1265)
            const float period = 50.0f + 950.0f * a, bend = 0.5f + 4.5f * v;
            const auto shape = [bend] (float u) noexcept { return u < 1.0f ? 1.0f + std::exp (-bend * u) : 1.0f - 0.75f * std::exp (-bend * (2.0f - u)); };
            const auto gainOf = [&] (int k) noexcept
            {
                const float lo = 2.0f * std::max (0.0f, static_cast<float> (k) - 0.25f) / period, hi = 2.0f * (static_cast<float> (k) + 0.25f) / period;
                const auto place = [] (float at) noexcept { return at - 2.0f * std::floor (0.5f * at); };
                if (std::floor (lo) == std::floor (hi))
                    return shape (place (2.0f * static_cast<float> (k) / period));
                return 0.5f * (shape (place (lo)) + shape (place (hi)));   // an edge of a tooth inside the bin
            };
            if (cache != nullptr)
            {
                // the gain of every bin depends on the amount and the variation only: made when they change, not for every frame of every voice
                if (cache->combA != a || cache->combV != v)
                {
                    for (int k = 0; k < kBins; ++k)
                        cache->combGain[k] = gainOf (k);
                    cache->combA = a;
                    cache->combV = v;
                }
                kernels::mulBins (m, cache->combGain, kBins, kernels::haveNeon());
                break;
            }
            for (int k = 0; k < kBins; ++k)
                m[k] *= gainOf (k);
            break;
        }
        case Warp::addHarmonics:
        {
            const int n = 1 + static_cast<int> (v * 3.99f);
            copyOut();
            if (testhooks::referenceAddHarmonics)
            {
                for (int k = 1; k < kBins; ++k)
                    for (int h = 2; h <= n + 1 && k * h < kBins; ++h)
                    {
                        const float value = a * m[k] / static_cast<float> (h);
                        if (value > tm[k * h])
                        {
                            tm[k * h] = value;
                            tf[k * h] = f[k] * static_cast<float> (h);
                        }
                    }
            }
            else
                for (int k = 1; k < kBins; ++k)
                {
                    const float am = a * m[k]; // the product of the division below, formed once for the bin
                    for (int h = 2; h <= n + 1 && k * h < kBins; ++h)
                    {
                        // x / 2 and x / 4 are x * 0.5 and x * 0.25 exactly (the same correctly rounded value of the same real number, subnormals included); 3 and 5 keep the division
                        const float value = h == 2 ? am * 0.5f : (h == 4 ? am * 0.25f : am / static_cast<float> (h));
                        if (value > tm[k * h])
                        {
                            tm[k * h] = value;
                            tf[k * h] = f[k] * static_cast<float> (h);
                        }
                    }
                }
            copyBack();
            break;
        }
        case Warp::addSubharmonics:
        {
            const int n = 1 + static_cast<int> (v * 3.99f);
            copyOut();
            if (cache != nullptr)
            {
                // the multiples of each target in the order of the loop below (k = t h rises with h), without a division or a remainder per bin
                for (int h = 2; h <= n + 1; ++h)
                    for (int t = 1; t * h < kBins; ++t)
                    {
                        const int k = t * h;
                        const float value = a * m[k] * 0.7f;
                        if (value > tm[t])
                        {
                            tm[t] = value;
                            tf[t] = f[k] / static_cast<float> (h);
                        }
                    }
                copyBack();
                break;
            }
            for (int k = 2; k < kBins; ++k)
                for (int h = 2; h <= n + 1; ++h)
                    if (k % h == 0)
                    {
                        const int t = k / h;
                        const float value = a * m[k] * 0.7f;
                        if (value > tm[t])
                        {
                            tm[t] = value;
                            tf[t] = f[k] / static_cast<float> (h);
                        }
                    }
            copyBack();
            break;
        }
        case Warp::detune:
        {
            // the strongest partial stays where it is, everything else moves to 4^(2 a - 1) times its frequency: the middle of the amount is neutral
            if (a == 0.5f)
                break;
            movePeaks (std::exp2 (4.0f * a - 2.0f), 0.0f, true);
            break;
        }
        case Warp::shepardNarrow:
        case Warp::shepardFilter:
        {
            // log2(k) depends only on k: precomputed once
            static const struct Log2BinTable
            {
                float v[kBins];
                Log2BinTable() noexcept
                {
                    v[0] = 0.0f;
                    for (int k = 1; k < kBins; ++k)
                        v[k] = std::log2 (static_cast<float> (k));
                }
            } tab;
            // one band per 1 .. 2 octaves (the variation); the amount moves the bands up by one spacing, so that 0 and 1 are the same
            const float perOctave = 1.0f / (1.0f + v);
            const bool narrow = static_cast<Warp> (w) == Warp::shepardNarrow;
            for (int k = 1; k < kBins; ++k)
            {
                const float x = tab.v[k] * perOctave - a, t = x - std::floor (x);
                // narrow: a band of a tenth of the spacing; filter: a notch after the first quarter that opens again up to 0.8 of the spacing
                m[k] *= narrow ? clamp01 ((0.055f - std::fabs (t < 0.485f ? t + 0.015f : t - 0.985f)) * 25.0f)
                               : (t < 0.28f ? clamp01 ((0.28f - t) * 66.0f) : clamp01 ((t - 0.34f) * (1.0f / 0.46f)));
            }
            break;
        }
        case Warp::peakOctaveDown:
        case Warp::peakOctaveUp:
        case Warp::peakHarmonicDown:
        case Warp::peakHarmonicUp:
        {
            // a linear crossfade from the spectrum to the spectrum an octave lower or higher
            const Warp kind = static_cast<Warp> (w);
            if (a > 0.0f)
                movePeaks (kind == Warp::peakOctaveDown || kind == Warp::peakHarmonicDown ? 0.5f : 2.0f, 1.0f - a, false);
            break;
        }
        case Warp::gate:
        {
            float mx = 0.0f;
            if (cache != nullptr)
                mx = kernels::maxBins (m, kBins, kernels::haveNeon());
            else
                for (int k = 0; k < kBins; ++k)
                    mx = std::max (mx, m[k]);
            // the threshold rises with the frequency (twice as high at bin 1024) and by about 6 dB per quarter of the amount
            const float threshold = mx * 0.0573f * (std::exp2 (4.0f * a) - 1.0f);
            for (int k = 0; k < kBins; ++k)
                if (m[k] < threshold * (1.0f + static_cast<float> (k) * (1.0f / 1024.0f)))
                    m[k] = 0.0f;
            break;
        }
        case Warp::pitchShift:
            return std::exp2 ((a - 0.5f) * 24.0f / 12.0f);
        case Warp::phaseTwist:
            twist = a;
            break;
        case Warp::spread:
        {
            const int width = 1 + static_cast<int> (std::fabs (2.0f * a - 1.0f) * (2.0f + v * 14.0f));   // the middle of the amount is neutral
            if (width <= 1)
                break;
            const int half = width / 2;
            for (int k = 0; k < kBins; ++k)
            {
                float sum = 0.0f;
                const int lo = std::max (0, k - half), hi = std::min (kBins - 1, k + half);
                for (int j = lo; j <= hi; ++j)
                    sum += m[j];
                tm[k] = sum / static_cast<float> (hi - lo + 1);
            }
            std::memcpy (m, tm, sizeof (float) * kBins);
            break;
        }
        case Warp::spectralShift:
        {
            const int delta = static_cast<int> (std::lround (2048.0f * a * a * a * a));
            const float level = delta != 0 ? 0.79f : 1.0f; // the moved frames overlap with phases that no longer fit: 2 dB less
            std::memset (tm, 0, sizeof (float) * kBins);
            std::memset (tf, 0, sizeof (float) * kBins);
            for (int k = 1; k < kBins; ++k)
            {
                const int t = k + delta;
                if (t >= 1 && t < kBins)
                {
                    tm[t] = level * m[k];
                    tf[t] = f[k] + kTwoPi * static_cast<float> (delta) / kFftSize;
                }
            }
            copyBack();
            break;
        }
        case Warp::smear:
        {
            // a one pole over the frames of the bin; the phases of successive frames do not line up, so the powers add
            const float c = std::min (1.0f, a * (1.0f + v)), in2 = (1.0f - c) * (1.0f - c), keep2 = c * c;
            for (int k = 0; k < kBins; ++k)
            {
                smear[k] = in2 * m[k] * m[k] + (c < 1.0f ? keep2 * smear[k] : 0.0f);
                m[k] = std::sqrt (smear[k]);
            }
            break;
        }
        case Warp::mirror:
        {
            copyOut();
            for (int k = 1; k < kBins; ++k)
            {
                const float value = a * m[kBins - 1 - k];
                if (value > m[k])
                {
                    tm[k] = value;
                    tf[k] = kTwoPi * static_cast<float> (k) / kFftSize;
                }
            }
            copyBack();
            break;
        }
        case Warp::maskFirst: case Warp::maskSecond: case Warp::maskNoise:
        case Warp::vocodeFirst: case Warp::vocodeSecond: case Warp::vocodeNoise:
            break;   // these act on the bins the frame plays (applyExternalWarp ())
    }
    return 1.0f;
}

/** Mask and Vocode on the magnitudes `m` of the bins as they are played (behind the pitch), `external` = the magnitudes of the source at the same bins. Mask takes the source away from the
    frame, max (0, m - kMaskDepth a^2 external); the noise, which the voice hands over at its level as a modulator, counts more. Vocode multiplies the frame with the source read against its largest bin, so that the level of the source does not count, whatever the amount
    is; at amount 0, or with a silent source, it is silent. */
void applyExternalWarp (int w, float a, float* m, const float* external) noexcept
{
    constexpr float kMaskDepth = 11.2f, kNoiseMaskDepth = 52.0f, kVocodeGain = 1.04f;
    a = clamp01 (a);
    if (w < static_cast<int> (Warp::vocodeFirst))
    {
        const float depth = (w == static_cast<int> (Warp::maskNoise) ? kNoiseMaskDepth : kMaskDepth) * a * a;
        for (int k = 0; k < kBins; ++k)
            m[k] = std::max (0.0f, m[k] - depth * external[k]);
    }
    else
    {
        const float largest = kernels::maxBins (external, kBins, true);
        const float gain = a > 0.0f && largest > 1.0e-6f ? kVocodeGain / largest : 0.0f;
        for (int k = 0; k < kBins; ++k)
            m[k] *= gain * external[k];
    }
}
} // namespace

// ---- the voice ---------------------------------------------------------------------------------------------------------------------

void SpectralVoice::prepare (double hostSampleRate) noexcept
{
    Fft::instance();
    hannAt (0);
    SpreadTable::instance();
    kernels::warmTables();   // the tables are built here, not on the audio thread
    hostRate_ = hostSampleRate > 1000.0 ? hostSampleRate : 48000.0;
}

void SpectralVoice::reset() noexcept
{
    active_ = false;
    analysis_ = nullptr;
}

void SpectralVoice::noteOn (const Analysis* analysis, const SpectralParams& p, float startFraction, int step, bool late) noexcept
{
    active_ = false;
    analysis_ = nullptr;
    if (analysis == nullptr || ! analysis->valid() || p.scratch == nullptr)
        return;
    // what a note needs cleared: the smear memory and the ring of the channels it uses (the phases are set by the first frame, `finished` is written before it is read)
    for (int ch = 0; ch < (analysis->channels() > 1 ? 2 : 1); ++ch)
    {
        std::fill (channel_[ch].smear, channel_[ch].smear + kBins, 0.0f);
        std::fill (channel_[ch].ring, channel_[ch].ring + kFftSize, 0.0f);
        std::fill (channel_[ch].synthPhase, channel_[ch].synthPhase + kBins, 0.0f);
    }
    analysis_ = analysis;
    hostRate_ = p.hostRate > 1000.0 ? p.hostRate : hostRate_;
    active_ = true;
    released_ = false;
    headDone_ = false;
    headDirection_ = 1;
    outPos_ = kHop;
    ola_ = 0;
    step = std::max (0, step) % kStartSteps;
    lead_ = step * kStartStep;
    wait_ = late ? (step % kLateSteps) * kStartStep : 0;
    firstSkip_ = p.transients ? 0 : wait_;   // an attack is played later, not cut
    made_ = false;
    entry_ = Entry::none;
    entryArmed_ = true;
    channel_[0].lastAt = channel_[1].lastAt = INT64_MIN;
    firstFrame_ = true;
    endAt_ = -1;
    phaseInit_[0] = phaseInit_[1] = false;
    const float lo = std::min (p.regionLo, p.regionHi), hi = std::max (p.regionLo, p.regionHi);
    const bool backwards = p.scanSpeed < 0.0f;
    head_ = backwards ? hi : lo;
    head_ += static_cast<double> (clamp01 (startFraction)) * (hi - lo) * (backwards ? -1.0 : 1.0);
    head_ = std::max (static_cast<double> (lo), std::min (static_cast<double> (hi), head_));
    if (p.manual)
        head_ = lo + (hi - lo) * clamp01 (p.position);
}

void SpectralVoice::advanceHead (const SpectralParams& p) noexcept
{
    if (headDone_ || analysis_ == nullptr)
        return;
    const double fileSeconds = static_cast<double> (analysis_->fileFrames()) / analysis_->fileRate();
    double step = static_cast<double> (p.scanSpeed) * (static_cast<double> (kHop) / hostRate_) / fileSeconds;
    if (p.loopHi < p.loopLo)
        step = -step;
    const bool turns = p.loopMode == LoopMode::pingPong || p.loopMode == LoopMode::reverse;
    if (turns)
        step *= static_cast<double> (headDirection_);
    if (step == 0.0)
        return;
    // The loop takes the head when it reaches the end it moves towards from inside or from in front of it, also when the region ends inside the loop. A head that starts past that end, or whose
    // region ends in front of the loop, plays to the end of the region.
    const double lo = std::min (p.regionLo, p.regionHi), hi = std::max (p.regionLo, p.regionHi);
    const double l0 = std::min (p.loopLo, p.loopHi), l1 = std::max (p.loopLo, p.loopHi), length = l1 - l0;
    const bool looping = p.loopMode != LoopMode::none && ! (p.loopMode == LoopMode::tailed && released_) && (step > 0.0 ? head_ <= l1 && hi >= l0 : head_ >= l0 && lo <= l1);
    head_ += step;
    if (! looping)
    {
        const double past = step > 0.0 ? head_ - hi : lo - head_;
        if (past >= 0.0)
        {
            headDone_ = true;
            endAt_ = static_cast<int> (std::max (0.0, 1.0 - past / std::fabs (step)) * kHop);   // inside the hop that begins with this frame
            head_ = step > 0.0 ? hi : lo;
        }
        return;
    }
    const double past = step > 0.0 ? head_ - l1 : l0 - head_;
    if (past < 0.0)
        return;
    if (length < 1.0e-6)
    {
        head_ = l0;
        return;
    }
    const double inside = std::fmod (past, length);
    if (turns && (p.loopMode == LoopMode::pingPong || headDirection_ > 0))   // Reverse turns once, at the end it reaches first
    {
        headDirection_ = -headDirection_;
        head_ = step > 0.0 ? l1 - inside : l0 + inside;
        return;
    }
    head_ = step > 0.0 ? l0 + inside : l1 - inside;
}

/** The first half of a hop of one channel, shared by the voice and by the display (computeMagnitudeSpectrum): the frame of channel `src` at the exact place `frame` (in hops of the file), the
    spectral filter, the band, the warps and the pitch / frequency shift, down to the magnitudes (scratch.om), frequencies (scratch.of) and phases (scratch.oth) of the output bins.
    `smear`: the per channel state of the smear warp (kBins values). `twist`: the phase twist the warps ask for. `last`, `lastAt`: Analysis::read. One code for both, so that the display shows
    what the voice plays. */
static void shapeFrame (const SpectralParams& p, const Analysis& an, int src, double frame, double hostRate, Scratch& scratch, float* smear, float& twist, bool fast,
                        float* last, int64_t* lastAt, bool reversed) noexcept
{
    float* const mag_ = scratch.mag; float* const freq_ = scratch.freq; float* const theta_ = scratch.theta;
    float* const om_ = scratch.om; float* const of_ = scratch.of; float* const oth_ = scratch.oth; float* const tm_ = scratch.tm; float* const tf_ = scratch.tf;
    const double fileRate = an.fileRate();
    const double hostBinHz = hostRate / kFftSize;

    const bool neon = kernels::haveNeon();
    an.read (src, static_cast<int64_t> (std::llround (std::max (-static_cast<double> (kPreFrames), std::min (static_cast<double> (an.numFrames()), frame)) * kHop)), mag_, theta_, freq_, scratch, last, lastAt, reversed);
    const auto band = [&] (float* m, double binHz)
    {
        const float lo = std::max (1.0f, p.freqLoHz), hi = std::max (lo, p.freqHiHz);
        if (fast)
        {
            // the gains depend on the settings and the bin spacing only: computed when they change, not for every frame of every voice
            if (scratch.bandLo != lo || scratch.bandHi != hi || scratch.bandBinHz != binHz || scratch.bandSmooth != p.bandSmooth)
            {
                for (int k = 0; k < kBins; ++k)
                {
                    const float f = static_cast<float> (k * binHz);
                    float g;
                    if (p.bandSmooth)
                    {
                        if (f <= 0.0f)
                            g = 0.0f;
                        else
                        {
                            const float a = lo / f, b = f / hi;
                            const float a2 = a * a, a4 = a2 * a2, b2 = b * b, b4 = b2 * b2;
                            g = 1.0f / std::sqrt ((1.0f + a4) * (1.0f + b4));
                        }
                    }
                    else
                        g = f >= lo && f <= hi ? 1.0f : 0.0f;
                    scratch.bandGain[k] = g;
                }
                scratch.bandLo = lo;
                scratch.bandHi = hi;
                scratch.bandBinHz = binHz;
                scratch.bandSmooth = p.bandSmooth;
            }
            kernels::mulBins (m, scratch.bandGain, kBins, neon);
            return;
        }
        for (int k = 0; k < kBins; ++k)
        {
            const float f = static_cast<float> (k * binHz);
            float g;
            if (p.bandSmooth)
            {
                if (f <= 0.0f)
                    g = 0.0f;
                else
                {
                    const float a = lo / f, b = f / hi;
                    const float a2 = a * a, a4 = a2 * a2, b2 = b * b, b4 = b2 * b2;
                    g = 1.0f / std::sqrt ((1.0f + a4) * (1.0f + b4));
                }
            }
            else
                g = f >= lo && f <= hi ? 1.0f : 0.0f;
            m[k] *= g;
        }
    };
    if (p.filterGain != nullptr)
    {
        if (fast)
            kernels::mulBins (mag_, p.filterGain, kBins, neon);
        else
            for (int k = 0; k < kBins; ++k)
                mag_[k] *= p.filterGain[k];
    }
    if (! p.bandPostWarp)
        band (mag_, hostBinHz); // the edges count in bins of the host rate, whatever the rate of the file is

    float extra = 1.0f;
    twist = 0.0f;
    for (int w = 0; w < 2; ++w)
        if (p.warpType[w] >= 0 && p.warpType[w] < static_cast<int> (Warp::maskFirst))
            extra *= applyWarp (p.warpType[w], p.warpAmount[w], p.warpVar[w], mag_, freq_, tm_, tf_, smear, twist, fast ? &scratch : nullptr);

    // the pitch: bin k goes to bin k * r (+ the frequency shift) with its frequency scaled the same way
    const double r = std::max (1.0 / 32.0, std::min (32.0, static_cast<double> (p.pitchRatio) * static_cast<double> (extra) * fileRate / hostRate));
    const float shiftRad = kTwoPi * p.freqShiftHz / static_cast<float> (hostRate);
    const double shiftBins = static_cast<double> (p.freqShiftHz) / hostBinHz;
    const bool shifted = std::fabs (r - 1.0) > 1.0e-5 || shiftRad != 0.0f;
    std::fill (om_, om_ + kBins, 0.0f);
    std::fill (of_, of_ + kBins, 0.0f);
    std::fill (oth_, oth_ + kBins, 0.0f);
    {
        // the regions around the peaks of the spectrum move as a whole (every bin by the offset of its peak), so that the shape of a partial's main lobe is kept
        // (Laroche / Dolson); the frequencies of the bins are scaled by the same ratio
        int peaks[kBins / 2];
        int numPeaks = 0;
        float top = 0.0f;
        if (fast)
        {
            top = kernels::maxBins (mag_, kBins, neon);
            numPeaks = kernels::findPeaks (mag_, kBins, top, peaks, kBins / 2, kernels::findPeaksVector());
        }
        else
        {
            for (int k = 0; k < kBins; ++k)
                top = std::max (top, mag_[k]);
            for (int k = 1; k < kBins - 1 && numPeaks < kBins / 2; ++k)
                if (mag_[k] > mag_[k - 1] && mag_[k] >= mag_[k + 1] && mag_[k] > 1.0e-5f * top)
                    peaks[numPeaks++] = k;
        }
        const float* played = freq_;   // the frequencies the bins play: of the partials, or a little beside them
        const auto place = [&] (int k, int offset)
        {
            const int j = k + offset;
            if (j >= 1 && j < kBins && mag_[k] > om_[j])
            {
                om_[j] = mag_[k];
                of_[j] = played[k] * static_cast<float> (r) + shiftRad;
                oth_[j] = theta_[k] + kernels::regionTurn (offset);
            }
        };
        constexpr double binsPerRadian = kFftSize / static_cast<double> (kTwoPi);
        if (shifted && ! p.phaseLock)
        {
            std::memcpy (tf_, freq_, sizeof (float) * kBins);
            played = tf_;
            const SpreadTable& table = SpreadTable::instance();
            const float errorScale = static_cast<float> (std::min (1.0, r) / (r * binsPerRadian));   // (the frequencies are scaled by r below)
            for (int i = 0; i < numPeaks; ++i)
            {
                const int centre = peaks[i];
                const int from = i == 0 ? 1 : (peaks[i - 1] + centre + 1) / 2, to = i + 1 == numPeaks ? kBins - 1 : (centre + peaks[i + 1]) / 2;
                const double target = kernels::peakTarget (centre, freq_[centre], r, shiftBins, binsPerRadian);
                const float beside = static_cast<float> (static_cast<double> (freq_[centre]) * binsPerRadian) - static_cast<float> (centre);
                spreadPartial (table, mag_, tf_, std::max (from, centre - 3), std::min (to, centre + 3), static_cast<float> (centre) + (std::fabs (beside) <= 0.5f ? beside : 0.0f),
                               static_cast<float> (target - std::floor (target + 0.5)), errorScale);
            }
        }
        if (fast)
            kernels::placeAll (mag_, played, theta_, om_, of_, oth_, peaks, numPeaks, r, shiftBins, shiftRad, kBins, neon, binsPerRadian, freq_);
        else
            for (int i = 0; i < numPeaks; ++i)
            {
                const int centre = peaks[i];
                const int from = i == 0 ? 1 : (peaks[i - 1] + centre + 1) / 2;
                const int to = i + 1 == numPeaks ? kBins - 1 : (centre + peaks[i + 1]) / 2;
                const int offset = static_cast<int> (std::lround (kernels::peakTarget (centre, freq_[centre], r, shiftBins, binsPerRadian))) - centre;
                for (int k = from; k <= to; ++k)
                    place (k, offset);
            }
    }
    // At the pitch of the sample a moving head plays the partials as they are; a frozen one lets their bins drift slowly towards their own centres.
    if (! shifted && ! p.phaseLock && (p.manual || p.scanSpeed == 0.0f))
    {
        constexpr float binStep = kTwoPi / static_cast<float> (kFftSize), reach = 3.0f * binStep;
        for (int j = 0; j < kBins; ++j)
        {
            const float d = static_cast<float> (j) * binStep - of_[j];
            of_[j] += d < reach && d > -reach ? kFrozenPull * d : 0.0f;
        }
    }
    for (int w = 0; w < 2; ++w)
        if (p.warpType[w] < kNumSpectralWarps && p.warpType[w] >= 0 && isExternalWarp (p.warpType[w]))
            if (const float* source = p.external[externalSource (p.warpType[w])])
                applyExternalWarp (p.warpType[w], p.warpAmount[w], om_, source);
    if (p.bandPostWarp)
        band (om_, hostBinHz);
}

/** The peaks of the phase lock: the bins j in 1 .. kBins - 2 with om[j] > om[j - 1], om[j] >= om[j + 1] and om[j] > 1e-6, in order. Returns their number. */
static int lockPeaks (const float* om, uint16_t* peaks) noexcept
{
    int numPeaks = 0;
    for (int j = 1; j < kBins - 1; ++j)
        if (om[j] > om[j - 1] && om[j] >= om[j + 1] && om[j] > 1.0e-6f)
            peaks[numPeaks++] = static_cast<uint16_t> (j);
    return numPeaks;
}

/** Identity phase locking (Laroche and Dolson, "Improved phase vocoder time-scale modification of audio", 1999): every bin of a peak's region of influence takes the peak's synthesis phase plus
    its analysis phase difference to the peak, phase[q] = phase[peak] + (oth[q] - oth[peak]). The regions are centred on the peaks with their boundaries at the midpoints: between the peaks a and b
    the bins a + 1 .. (a + b) / 2 follow a and (a + b) / 2 + 1 .. b - 1 follow b; bins 1 .. first peak - 1 follow the first peak, last peak + 1 .. kBins - 1 the last one. (The same midpoints
    as the regions the pitch shift moves together, shapeFrame ().) Only bin 0 and the peaks keep their own phase. Until round 13 the bins (a + b) / 2 + 1 .. b - 1 were left out (the half of
    every region left of its peak, after the first one, kept its own advanced phase). No peak: nothing. */
static void lockToPeaks (float* phase, const float* oth, const uint16_t* peaks, int numPeaks, bool neon) noexcept
{
    if (numPeaks == 0)
        return;
    // a recorded sound has a peak every three to four bins: most runs are one or two bins long and are written here, the longer ones by the kernel (the same expression, the same bits)
    const auto run = [&] (int from, int to, int peak)
    {
        const float p0 = phase[peak], o0 = oth[peak];
        if (to - from < 4)
            for (int q = from; q <= to; ++q)
                phase[q] = p0 + (oth[q] - o0);
        else
            kernels::lockRun (phase, oth, from, to, p0, o0, neon);
    };
    run (1, peaks[0] - 1, peaks[0]);
    for (int k = 1; k < numPeaks; ++k)
    {
        const int a = peaks[k - 1], b = peaks[k], mid = (a + b) / 2;
        run (a + 1, mid, a);
        run (mid + 1, b - 1, b);
    }
    run (peaks[numPeaks - 1] + 1, kBins - 1, peaks[numPeaks - 1]);
}

template <class ApplyEntry>
static void prepareChannelFrame (const SpectralParams& p, const Analysis& an, int ch, double frame, double hostRate,
    Scratch& scratch, float* smear, float* lastPhase, int64_t* lastAt, bool backwards, bool fast, ApplyEntry&& applyEntryFn) noexcept
{
    float twist = 0.0f;
    shapeFrame (p, an, std::min (ch, an.channels() - 1), frame, hostRate, scratch, smear, twist, fast, lastPhase, lastAt, backwards);
    applyEntryFn();
    if (twist != 0.0f)   // the phase twist turns every phase by this part of a cycle per frame
        for (int j = 0; j < kBins; ++j)
            scratch.of[j] += twist * kTwoPi / kHop;
}

static void finishChannelFrame (float* re, float* im, float* synthPhase, float* of, bool enter, bool fast, bool neon) noexcept
{
    re[0] = 0.0f;               // bin 0 is silent, and the Nyquist bin is real
    im[0] = 0.0f;
    im[kBins - 1] = 0.0f;
    if (! enter)
        return;
    if (fast)   // the next frame has the phases of this one once more (measured)
    {
        for (int j = 0; j < kBins; ++j)
            of[j] = -of[j];
        kernels::advancePhases (synthPhase, of, kBins, neon);
    }
    else
        for (int j = 0; j < kBins; ++j)
            synthPhase[j] = wrapPi (std::fmod (synthPhase[j] - of[j] * kHop, kTwoPi));
}

void SpectralVoice::renderChannel (const SpectralParams& p, int ch, double frame, int past) noexcept
{
    const Analysis& an = *analysis_;
    Channel& c = channel_[ch];
    Scratch& scratch = *p.scratch;
    float* const re_ = scratch.re; float* const im_ = scratch.im; float* const om_ = scratch.om; float* const of_ = scratch.of; float* const oth_ = scratch.oth;
    prepareChannelFrame (p, an, ch, frame, hostRate_, scratch, c.smear, c.lastPhase, &c.lastAt, backwards_, false,
        [&] () noexcept { applyEntry (p, ch, om_); });

    // phases: advance by the frequency of the partial; the first frame and the one with which a transient enters (Transients) take the phases of the analysis; Phase Lock ties the bins around a peak to it
    if (! phaseInit_[ch])
    {
        phaseInit_[ch] = true;
        for (int j = 0; j < kBins; ++j)
            c.synthPhase[j] = oth_[j];
    }
    else
        for (int j = 0; j < kBins; ++j)
        {
            float x = c.synthPhase[j] + of_[j] * kHop;
            if (x > 100.0f || x < -100.0f)
                x = wrapPi (std::fmod (x, kTwoPi));
            c.synthPhase[j] = x;
        }
    if (p.phaseLock)
    {
        uint16_t peaks[kBins];
        const int numPeaks = lockPeaks (om_, peaks);
        lockToPeaks (c.synthPhase, oth_, peaks, numPeaks, false);
    }

    for (int j = 0; j < kBins; ++j)
    {
        const float angle = c.synthPhase[j];
        const float magnitude = j == 0 ? 0.0f : om_[j];
        re_[j] = magnitude * std::cos (angle);
        im_[j] = j == kBins - 1 ? 0.0f : magnitude * std::sin (angle);
    }
    finishChannelFrame (re_, im_, c.synthPhase, of_, entry_ == Entry::enter, false, false);
    for (int j = 1; j < kFftSize / 2; ++j)
    {
        re_[kFftSize - j] = re_[j];
        im_[kFftSize - j] = -im_[j];
    }
    Fft::instance().inverse (re_, im_);
    for (int n = past; n < kFftSize; ++n)
        c.ring[(ola_ + n - past) & (kFftSize - 1)] += re_[n] * hannAt (n) * hannAt (n) * kOutputScale;
}

/** advancePhases () followed by the phase lock, for the bins that the lock does not overwrite only. The lock's peaks depend on the magnitudes only: with them found first, only the phases
    that the lock keeps are advanced: bin 0 and every peak (lockToPeaks () overwrites every other bin). They are gathered into `tmpPhase` / `tmpStep` (1 + the number of peaks values), advanced
    by the very kernel (the same bits per bin: no lane depends on its neighbours), and put back; then the lock runs on the peaks. With no peak the lock does nothing and every bin is advanced. */
static void advanceAndLock (float* phase, const float* step, const float* om, const float* oth, float* tmpPhase, float* tmpStep, bool neon) noexcept
{
    uint16_t peaks[kBins];
    const int numPeaks = lockPeaks (om, peaks);
    if (numPeaks == 0)
    {
        kernels::advancePhases (phase, step, kBins, neon);
        return;
    }
    tmpPhase[0] = phase[0];
    tmpStep[0] = step[0];
    for (int k = 0; k < numPeaks; ++k)
    {
        tmpPhase[k + 1] = phase[peaks[k]];
        tmpStep[k + 1] = step[peaks[k]];
    }
    kernels::advancePhases (tmpPhase, tmpStep, numPeaks + 1, neon);
    phase[0] = tmpPhase[0];
    for (int k = 0; k < numPeaks; ++k)
        phase[peaks[k]] = tmpPhase[k + 1];
    lockToPeaks (phase, oth, peaks, numPeaks, neon);
}

void SpectralVoice::renderChannelFast (const SpectralParams& p, int ch, double frame, int past) noexcept
{
    const Analysis& an = *analysis_;
    Channel& c = channel_[ch];
    Scratch& scratch = *p.scratch;
    float* const re_ = scratch.re; float* const im_ = scratch.im; float* const om_ = scratch.om; float* const of_ = scratch.of; float* const oth_ = scratch.oth;
    const bool neon = kernels::haveNeon();
    prepareChannelFrame (p, an, ch, frame, hostRate_, scratch, c.smear, c.lastPhase, &c.lastAt, backwards_, true,
        [&] () noexcept { applyEntry (p, ch, om_); });

    // phases: advance by the frequency of the partial; the first frame and the one with which a transient enters (Transients) take the phases of the analysis; Phase Lock ties the bins around a peak to it
    bool fusedAdvance = false, locked = false;
    if (! phaseInit_[ch])
    {
        phaseInit_[ch] = true;
        for (int j = 0; j < kBins; ++j)
            c.synthPhase[j] = oth_[j];
    }
    else if (p.phaseLock)
    {
        advanceAndLock (c.synthPhase, of_, om_, oth_, scratch.zr, scratch.zi, neon);   // (zr, zi are free until the transform below)
        locked = true;
    }
    else
        fusedAdvance = true;   // phase update, sine and cosine and the bins in one pass below
    if (p.phaseLock && ! locked)
    {
        uint16_t peaks[kBins];
        const int numPeaks = lockPeaks (om_, peaks);
        lockToPeaks (c.synthPhase, oth_, peaks, numPeaks, neon);
    }

    // the bins of the frame: magnitude * (cos, sin) of the phase (bin 0 silent, the Nyquist bin real), then the transform of the real signal and the overlap add
    if (fusedAdvance)
        kernels::advanceToSpectrum (c.synthPhase, of_, om_, re_, im_, kBins, neon);
    else
    {
        kernels::spectrumFromAngles (c.synthPhase, om_, re_, im_, kBins, neon);
    }
    finishChannelFrame (re_, im_, c.synthPhase, of_, entry_ == Entry::enter, true, neon);
    kernels::RealIfft::instance().inverse (re_, im_, scratch.zr, scratch.zi, neon);
    kernels::overlapAdd (c.ring, (ola_ - past) & (kFftSize - 1), scratch.zr, scratch.zi, kOutputScale, neon, past);
}

/** Transients inside the sound (measured, docs/dsp-knowledge/spectral-frames.md). While a loud new sound lies at the end of the window only, a slow scan would smear it over many frames: it waits
    instead, and enters with the frame that has it near its middle. The sign is where the energy of the frame lies, against the way the head moves in a hop. */
SpectralVoice::Entry SpectralVoice::nextEntry (const SpectralParams& p, double frame) const noexcept
{
    const double step = std::fabs (static_cast<double> (p.scanSpeed)) * kHop * analysis_->fileRate() / hostRate_;
    if (p.manual || step < 1.0)
        return Entry::none;
    if (entry_ != Entry::hold && ! entryArmed_)
        return Entry::none;
    const double centre = analysis_->energyCentre (static_cast<int64_t> (std::llround (frame * kHop)), backwards_);
    if (entry_ == Entry::hold)
        return centre < std::min (step, 256.0) ? Entry::enter : Entry::hold;
    return centre > 0.63 * step ? Entry::hold : Entry::none;
}

void SpectralVoice::applyEntry (const SpectralParams& p, int ch, float* om) noexcept
{
    if (! p.transients)
        return;
    constexpr float kEntryGain = 1.6f;   // the frames before it, which have nothing of the new sound, are missing in the overlap
    float* const before = channel_[ch].before;
    if (entry_ == Entry::hold)
    {
        for (int j = 0; j < kBins; ++j)
            om[j] = std::min (om[j], before[j]);
        return;
    }
    for (int j = 0; j < kBins; ++j)
    {
        const float now = om[j];
        if (entry_ == Entry::enter && now > 1.2f * before[j])
            om[j] = now * kEntryGain;
        before[j] = now;
    }
    if (entry_ == Entry::enter)
        phaseInit_[ch] = false;
}

/** The next frame, at the play head, into the overlap buffer: it starts with the hop that is output next. */
void SpectralVoice::makeFrame (const SpectralParams& p) noexcept
{
    made_ = true;
    const int channels = analysis_->channels() > 1 ? 2 : 1;
    if (p.manual)
        head_ = std::min (p.regionLo, p.regionHi) + std::fabs (static_cast<double> (p.regionHi) - static_cast<double> (p.regionLo)) * clamp01 (p.position);
    // the window of a frame lies in front of the head, on the side it moves to: a head that moves backwards reads the samples before it, the nearest first
    const bool backwards = ! p.manual && (p.scanSpeed < 0.0f) != (headDirection_ < 0);
    const double frame = head_ * static_cast<double> (analysis_->fileFrames()) / kHop - (backwards ? static_cast<double> (kFftSize / kHop) : 0.0);
    if (backwards != backwards_)
        channel_[0].lastAt = channel_[1].lastAt = INT64_MIN;
    backwards_ = backwards;
    if (headDone_)
        return;   // the play head ran out: the voice has ended (takeHop)
    // Transients at the note start: the sound does not fade in with the window of its first frame. The three frames that would lie before it are made too, from the sample before the play head.
    // The attack is played at the speed of the sample, whatever the speed of the scan.
    const bool start = firstFrame_ && p.transients;
    entry_ = p.transients && ! firstFrame_ ? nextEntry (p, frame) : Entry::none;
    firstFrame_ = false;
    const double stepBack = analysis_->fileRate() / hostRate_ * (backwards ? -1.0 : 1.0);
    for (int ch = 0; ch < channels; ++ch)
        for (int back = start ? kPreFrames : 0; back >= 0; --back)
        {
            const double at = frame - back * stepBack;
            if (at < -static_cast<double> (kPreFrames))
                continue;
            if (reference_)
                renderChannel (p, ch, at, back * kHop);
            else
                renderChannelFast (p, ch, at, back * kHop);
        }
    if (entry_ == Entry::enter)
        entryArmed_ = false;
    else if (! entryArmed_ && p.transients)
        entryArmed_ = std::fabs (analysis_->energyCentre (static_cast<int64_t> (std::llround (frame * kHop)), backwards_)) < 0.3 * std::fabs (p.scanSpeed) * kHop * analysis_->fileRate() / hostRate_;
    if (! p.manual)
        advanceHead (p);
}

/** The next hop of the overlap buffer becomes the one that is read. False: the voice has ended. */
bool SpectralVoice::takeHop() noexcept
{
    if (headDone_ && endAt_ < 0)
    {
        active_ = false;
        return false;
    }
    const int channels = analysis_->channels() > 1 ? 2 : 1;
    for (int ch = 0; ch < channels; ++ch)
    {
        Channel& c = channel_[ch];
        std::memcpy (c.finished, c.ring + ola_, sizeof (float) * kHop);
        std::memset (c.ring + ola_, 0, sizeof (float) * kHop);
        if (headDone_)   // the last hop is cut where the play head ran out
            for (int n = std::min (endAt_, kHop - kEndFade); n < kHop; ++n)
                c.finished[n] *= std::max (0.0f, 1.0f - static_cast<float> (n - std::min (endAt_, kHop - kEndFade)) / kEndFade);
    }
    endAt_ = -1;
    ola_ = (ola_ + kHop) & (kFftSize - 1);
    outPos_ = firstSkip_;
    firstSkip_ = 0;
    made_ = false;
    return true;
}

void SpectralVoice::process (const SpectralParams& p, float* left, float* right, int numFrames) noexcept
{
    if (numFrames <= 0 || left == nullptr || right == nullptr)
        return;
    std::fill (left, left + numFrames, 0.0f);
    std::fill (right, right + numFrames, 0.0f);
    if (! active_ || analysis_ == nullptr || p.scratch == nullptr)
        return;
    const bool stereo = analysis_->channels() > 1, useNeon = kernels::haveNeon();
    int i = std::min (wait_, numFrames);
    wait_ -= i;
    while (i < numFrames)
    {
        if (! made_ && outPos_ >= kHop - lead_)
            makeFrame (p);
        if (outPos_ >= kHop && ! takeHop())
            return;
        // up to the next event (the end of the hop, the point where the next frame is made) the finished hop is read in one run through the output stage
        const int end = made_ || outPos_ >= kHop - lead_ ? kHop : kHop - lead_;
        const int run = std::min (numFrames - i, end - outPos_);
        kernels::gainClamp (left + i, channel_[0].finished + outPos_, p.gain, run, useNeon);
        if (stereo)
            kernels::gainClamp (right + i, channel_[1].finished + outPos_, p.gain, run, useNeon);
        else
            std::memcpy (right + i, left + i, sizeof (float) * static_cast<size_t> (run));
        outPos_ += run;
        i += run;
    }
}

void computeMagnitudeSpectrum (const Analysis& an, const SpectralParams& p, double frame, float* om, Scratch& scratch) noexcept
{
    if (om == nullptr)
        return;
    std::fill (om, om + kBins, 0.0f);
    if (! an.valid() || an.numFrames() <= 0)
        return;
    // the very code the voice runs for one hop (shapeFrame), on channel 0, with a smear memory of its own that starts empty
    float smear[kBins] = {};
    float twist = 0.0f;
    frame = std::max (0.0, std::min (static_cast<double> (an.numFrames() - 1), frame));
    shapeFrame (p, an, 0, frame, p.hostRate > 0.0 ? p.hostRate : 48000.0, scratch, smear, twist, false, nullptr, nullptr, false);
    std::copy (scratch.om, scratch.om + kBins, om);
}
} // namespace spectral
} // namespace synthyboy
