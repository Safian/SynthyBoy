// SynthyBoy - core: clean-room wavetable renderer (docs/ui-design/11-vital-preset-import.md 1.3.1, Annex A.5).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Written from the procedure of the design document and the field list of 1.1 only. The design fixes the render model (frames = last
// keyframe position + 1, per frame every group runs its components in order, groups are summed, then the post-process) but gives no
// formulas for the individual components: every formula below is an own definition and is marked "SPEC-GAP:" (see
// grep SPEC-GAP core/). The golden references of Annex C.2 decide later whether a definition has to change.

#include "synthyboy/wavetable_render.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstring>
#include <new>

namespace synthyboy
{
namespace wtrender
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr int N = kFrameSize;
using Cx = std::complex<double>;

bool finite (double v) noexcept { return std::isfinite (v); }
double clampd (double v, double lo, double hi) noexcept { return ! finite (v) ? lo : (v < lo ? lo : (v > hi ? hi : v)); }

// ---------------------------------------------------------------------------------------------------------------------
// Precomputed tables & radix-2 FFT (size 2048): zero per-call cos/sin or heap allocations.
// ---------------------------------------------------------------------------------------------------------------------
struct RenderTables
{
    uint16_t bitRev[N] {};
    Cx twiddle[N] {};          // forward stage twiddles packed at offset half (1, 2, 4, ..., N/2)
    double sinTab[N] {};       // sin (2 pi i / N)
    double hannTab[N] {};      // 0.5 - 0.5 cos (2 pi i / N)
    double log2Bin[N / 2] {};  // log2 (n) for n = 1 .. N/2 - 1

    RenderTables() noexcept
    {
        for (int i = 0; i < N; ++i)
        {
            int r = 0, v = i;
            for (int b = 1; b < N; b <<= 1) { r = (r << 1) | (v & 1); v >>= 1; }
            bitRev[i] = static_cast<uint16_t> (r);
            const double ang = 2.0 * kPi * static_cast<double> (i) / static_cast<double> (N);
            sinTab[i] = std::sin (ang);
            hannTab[i] = 0.5 - 0.5 * std::cos (ang);
        }
        for (int half = 1; half < N; half <<= 1)
        {
            const double step = -kPi / static_cast<double> (half);
            for (int k = 0; k < half; ++k)
                twiddle[half + k] = Cx (std::cos (step * k), std::sin (step * k));
        }
        log2Bin[0] = 0.0;
        for (int n = 1; n < N / 2; ++n)
            log2Bin[n] = std::log2 (static_cast<double> (n));
    }
};

const RenderTables& tables() noexcept
{
    static const RenderTables t;
    return t;
}

void fft (Cx* a, bool inverse) noexcept
{
    const RenderTables& tbl = tables();
    for (int i = 1; i < N; ++i)
    {
        const int j = tbl.bitRev[i];
        if (i < j)
            std::swap (a[i], a[j]);
    }
    if (! inverse)
    {
        for (int half = 1; half < N; half <<= 1)
        {
            const int len = half << 1;
            const Cx* const tw = tbl.twiddle + half;
            for (int i = 0; i < N; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const Cx u = a[i + k], v = a[i + k + half] * tw[k];
                    a[i + k] = u + v;
                    a[i + k + half] = u - v;
                }
        }
    }
    else
    {
        for (int half = 1; half < N; half <<= 1)
        {
            const int len = half << 1;
            const Cx* const tw = tbl.twiddle + half;
            for (int i = 0; i < N; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const Cx u = a[i + k], v = a[i + k + half] * std::conj (tw[k]);
                    a[i + k] = u + v;
                    a[i + k + half] = u - v;
                }
        }
        constexpr double invN = 1.0 / static_cast<double> (N);
        for (int i = 0; i < N; ++i)
            a[i] *= invN;
    }
}

void toSpectrum (const float* x, Cx* s) noexcept
{
    for (int i = 0; i < N; ++i)
        s[i] = Cx (finite (x[i]) ? static_cast<double> (x[i]) : 0.0, 0.0);
    fft (s, false);
}

void fromSpectrum (Cx* s, float* x) noexcept
{
    // keep the signal real: enforce conjugate symmetry from the lower half
    s[0] = Cx (s[0].real(), 0.0);
    s[N / 2] = Cx (s[N / 2].real(), 0.0);
    for (int n = 1; n < N / 2; ++n)
        s[N - n] = std::conj (s[n]);
    fft (s, true);
    for (int i = 0; i < N; ++i)
        x[i] = static_cast<float> (s[i].real());
}

double powerCurve (double t, double p) noexcept
{
    p = clampd (p, -50.0, 50.0);
    t = clampd (t, 0.0, 1.0);
    if (std::fabs (p) < 1.0e-3)
        return t;
    return std::expm1 (p * t) / std::expm1 (p);
}

inline double powerCurveFast (double t, double p, double invDen) noexcept
{
    t = clampd (t, 0.0, 1.0);
    if (invDen == 0.0)
        return t;
    return std::expm1 (p * t) * invDen;
}

float sampleAt (const float* buf, double pos) noexcept // cyclic, linear interpolation, pos in samples
{
    if (! finite (pos))
        return 0.0f;
    pos -= std::floor (pos * (1.0 / static_cast<double> (N))) * static_cast<double> (N);
    const int i0 = std::clamp (static_cast<int> (pos), 0, N - 1);
    const double f = clampd (pos - static_cast<double> (i0), 0.0, 1.0);
    const int i1 = (i0 + 1) & (N - 1);
    return static_cast<float> (buf[i0] * (1.0 - f) + buf[i1] * f);
}

struct RenderScratch
{
    std::vector<Cx> sp;
    std::vector<float> tmp;
    RenderScratch() : sp (N), tmp (N) {}
};

// ---------------------------------------------------------------------------------------------------------------------
// Keyframe interpolation
// ---------------------------------------------------------------------------------------------------------------------
struct Blend
{
    int idx[4] = { 0, 0, 0, 0 };
    double w[4] = { 0, 1, 0, 0 };
};

using KeyList = std::vector<const Keyframe*>;

Blend makeBlend (const KeyList& ks, int frame, Interpolation style) noexcept
{
    Blend b;
    const int n = static_cast<int> (ks.size());
    if (n == 0)
        return b;
    if (frame <= ks[0]->position || n == 1)
    {
        b.idx[0] = b.idx[1] = b.idx[2] = b.idx[3] = 0;
        return b;
    }
    if (frame >= ks[static_cast<size_t> (n - 1)]->position)
    {
        b.idx[0] = b.idx[1] = b.idx[2] = b.idx[3] = n - 1;
        return b;
    }
    int i = 0;
    while (i + 1 < n - 1 && ks[static_cast<size_t> (i + 1)]->position <= frame)
        ++i;
    const double p0 = static_cast<double> (ks[static_cast<size_t> (i)]->position);
    const double p1 = static_cast<double> (ks[static_cast<size_t> (i + 1)]->position);
    const double span = p1 - p0;
    const double t = span > 0.0 ? clampd ((static_cast<double> (frame) - p0) / span, 0.0, 1.0) : 0.0;
    b.idx[0] = std::max (i - 1, 0);
    b.idx[1] = i;
    b.idx[2] = i + 1;
    b.idx[3] = std::min (i + 2, n - 1);
    switch (style)
    {
        case Interpolation::none:   b.w[0] = 0; b.w[1] = 1; b.w[2] = 0; b.w[3] = 0; break;
        case Interpolation::linear: b.w[0] = 0; b.w[1] = 1.0 - t; b.w[2] = t; b.w[3] = 0; break;
        case Interpolation::cubic: // Catmull-Rom
        {
            const double t2 = t * t, t3 = t2 * t;
            b.w[0] = -0.5 * t3 + t2 - 0.5 * t;
            b.w[1] = 1.5 * t3 - 2.5 * t2 + 1.0;
            b.w[2] = -1.5 * t3 + 2.0 * t2 + 0.5 * t;
            b.w[3] = 0.5 * t3 - 0.5 * t2;
            break;
        }
    }
    return b;
}

template <class Get>
double blendScalar (const Blend& b, const KeyList& ks, Get get) noexcept
{
    double v = 0.0;
    for (int j = 0; j < 4; ++j)
        if (b.w[j] != 0.0)
            v += b.w[j] * static_cast<double> (get (*ks[static_cast<size_t> (b.idx[j])]));
    return v;
}

/** Per component data prepared once per render. */
struct CompState
{
    KeyList keys;                              // sorted by position, stable
    std::vector<std::vector<float>> waves;     // time domain wave per keyframe (Wave Source, Line Source)
    std::vector<std::vector<double>> specMag;  // Wave Source in frequency mode (N/2 + 1 bins)
    std::vector<std::vector<double>> specPh;   // Wave Source in frequency mode (N/2 + 1 bins)
};

float keyWave (const Keyframe& k, int i) noexcept
{
    if (static_cast<size_t> (i) >= k.wave.size())
        return 0.0f;
    const float v = k.wave[static_cast<size_t> (i)];
    return std::isfinite (v) ? v : 0.0f;
}

void prepare (const Component& c, CompState& s, RenderScratch& scratch)
{
    s.keys.clear();
    for (const auto& k : c.keyframes)
        s.keys.push_back (&k);
    std::stable_sort (s.keys.begin(), s.keys.end(), [] (const Keyframe* a, const Keyframe* b) { return a->position < b->position; });

    if (c.type == ComponentType::waveSource)
    {
        s.waves.resize (s.keys.size());
        if (c.frequencyInterpolation)
        {
            s.specMag.resize (s.keys.size());
            s.specPh.resize (s.keys.size());
        }
        for (size_t i = 0; i < s.keys.size(); ++i)
        {
            s.waves[i].resize (N);
            for (int j = 0; j < N; ++j)
                s.waves[i][static_cast<size_t> (j)] = keyWave (*s.keys[i], j);
            if (c.frequencyInterpolation)
            {
                toSpectrum (s.waves[i].data(), scratch.sp.data());
                s.specMag[i].resize (N / 2 + 1);
                s.specPh[i].resize (N / 2 + 1);
                for (int n = 0; n <= N / 2; ++n)
                {
                    const Cx& x = scratch.sp[static_cast<size_t> (n)];
                    s.specMag[i][static_cast<size_t> (n)] = std::abs (x);
                    s.specPh[i][static_cast<size_t> (n)] = std::arg (x);
                }
            }
        }
    }
    else if (c.type == ComponentType::lineSource)
    {
        s.waves.resize (s.keys.size());
        std::vector<float> line (N);
        for (size_t i = 0; i < s.keys.size(); ++i)
        {
            s.waves[i].resize (N);
            renderLine (s.keys[i]->line, line.data(), N);
            // SPEC-GAP: the design gives `pull_power` but not its meaning. Defined here as a power curve applied to the horizontal axis
            // before the line is read; 0 = none. The line's y (0..1, like an LFO line) becomes -1..1 for a wavetable.
            for (int j = 0; j < N; ++j)
            {
                const double x = static_cast<double> (j) / N;
                const double xw = powerCurve (x, s.keys[i]->pullPower) * N;
                s.waves[i][static_cast<size_t> (j)] = sampleAt (line.data(), xw) * 2.0f - 1.0f;
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The components. Each takes the interpolated state and works on buf[N].
// ---------------------------------------------------------------------------------------------------------------------
void phaseWrap (double& d) noexcept
{
    d -= 2.0 * kPi * std::floor (d / (2.0 * kPi) + 0.5);
}

void doWaveSource (const Component& c, const CompState& s, const Blend& b, float* buf, RenderScratch& scratch) noexcept
{
    if (s.keys.empty())
        return;
    // Fast exact-keyframe path (common for Interpolation::none and endpoints): direct copy, skips FFT too.
    if (b.w[0] == 0.0 && b.w[1] == 1.0 && b.w[2] == 0.0 && b.w[3] == 0.0)
    {
        std::memcpy (buf, s.waves[static_cast<size_t> (b.idx[1])].data(), sizeof (float) * N);
        return;
    }
    if (! c.frequencyInterpolation)
    {
        for (int i = 0; i < N; ++i)
        {
            double v = 0.0;
            for (int j = 0; j < 4; ++j)
                if (b.w[j] != 0.0)
                    v += b.w[j] * s.waves[static_cast<size_t> (b.idx[j])][static_cast<size_t> (i)];
            buf[i] = static_cast<float> (v);
        }
        return;
    }
    // frequency mode: magnitudes are blended linearly with the weights, phases along the shortest arc relative to keyframe idx[1]
    Cx* const out = scratch.sp.data();
    const double* const refPh = s.specPh[static_cast<size_t> (b.idx[1])].data();
    for (int n = 0; n <= N / 2; ++n)
    {
        double mag = 0.0, dphase = 0.0;
        const double refPhase = refPh[n];
        for (int j = 0; j < 4; ++j)
        {
            if (b.w[j] == 0.0)
                continue;
            const size_t ki = static_cast<size_t> (b.idx[j]);
            mag += b.w[j] * s.specMag[ki][static_cast<size_t> (n)];
            double d = s.specPh[ki][static_cast<size_t> (n)] - refPhase;
            phaseWrap (d);
            dphase += b.w[j] * d;
        }
        // SPEC-GAP: a cubic weight may be negative; a negative magnitude is clamped to 0 (the design does not say).
        out[n] = std::polar (std::max (mag, 0.0), refPhase + dphase);
    }
    fromSpectrum (out, buf);
}

void doLineSource (const Component&, const CompState& s, const Blend& b, float* buf)
{
    if (s.keys.empty())
        return;
    for (int i = 0; i < N; ++i)
    {
        double v = 0.0;
        for (int j = 0; j < 4; ++j)
            if (b.w[j] != 0.0)
                v += b.w[j] * s.waves[static_cast<size_t> (b.idx[j])][static_cast<size_t> (i)];
        buf[i] = static_cast<float> (v);
    }
}

double hann (double u) noexcept { return 0.5 - 0.5 * std::cos (2.0 * kPi * u); }

void doAudioFile (const Component& c, const CompState& s, const Blend& b, float* buf, RenderScratch& scratch) noexcept
{
    if (s.keys.empty() || c.audio.empty())
    {
        std::fill (buf, buf + N, 0.0f);
        return;
    }
    const size_t audioSize = c.audio.size();
    const double len = static_cast<double> (audioSize);
    const double start = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.startPosition; }), 0.0, std::max (0.0, len - 1.0));
    const double fade = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.windowFade; }), 0.0, 1.0);
    // SPEC-GAP: the design lists window_size per keyframe and per component; the keyframe value wins, the component's is the default
    // of a keyframe that has none (the parser stores it in that case).
    const double w = clampd (std::floor (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.windowSize; }) + 0.5), 2.0, 1048576.0);

    // SPEC-GAP: start_position is read as a sample index into the audio, the window as one cycle that is resampled to 2048 samples.
    constexpr double kInv32768 = 1.0 / 32768.0;
    const double step = w * (1.0 / static_cast<double> (N));
    const int16_t* const pcm = c.audio.data();
    float* const seg = buf;
    for (int k = 0; k < N; ++k)
    {
        const double p = start + static_cast<double> (k) * step;
        const int64_t i0 = static_cast<int64_t> (p);
        const double f = p - static_cast<double> (i0);
        const double a = (i0 >= 0 && static_cast<size_t> (i0) < audioSize) ? static_cast<double> (pcm[static_cast<size_t> (i0)]) * kInv32768 : 0.0;
        const double bb = (i0 + 1 >= 0 && static_cast<size_t> (i0 + 1) < audioSize) ? static_cast<double> (pcm[static_cast<size_t> (i0 + 1)]) * kInv32768 : 0.0;
        seg[k] = static_cast<float> (a * (1.0 - f) + bb * f);
    }

    // SPEC-GAP: the meaning of the four fade styles is not in the design; defined here: 0 wave blend = the cycle crossfaded with its
    // half-cycle rotation by a Hann window, 1 none, 2 time = Hann window in time, 3 frequency = Hann roll-off over the harmonics.
    const double* const hannTbl = tables().hannTab;
    if (c.fadeStyle == 0)
    {
        float* const src = scratch.tmp.data();
        std::memcpy (src, seg, sizeof (float) * N);
        for (int k = 0; k < N; ++k)
        {
            const int half = (k + N / 2) & (N - 1);
            const double blended = hannTbl[k] * src[k] + hannTbl[half] * src[half];
            seg[k] = static_cast<float> ((1.0 - fade) * src[k] + fade * blended);
        }
    }
    else if (c.fadeStyle == 2)
    {
        for (int k = 0; k < N; ++k)
            seg[k] = static_cast<float> (seg[k] * ((1.0 - fade) + fade * hannTbl[k]));
    }

    if (c.fadeStyle == 3 || c.phaseStyle == 1 || c.phaseStyle == 2)
    {
        Cx* const sp = scratch.sp.data();
        toSpectrum (seg, sp);
        for (int n = 1; n < N / 2; ++n)
        {
            Cx& x = sp[n];
            double mag = std::abs (x), ph = std::arg (x);
            if (c.fadeStyle == 3)
                mag *= (1.0 - fade) + fade * (1.0 - hannTbl[n]); // 0.5 + 0.5 cos(pi n / (N/2)) == 1 - hann(n / N)
            if (c.phaseStyle == 1)
                ph = 0.0;
            else if (c.phaseStyle == 2)
            {
                // SPEC-GAP: "vocode" phase style: deterministic pseudo-random phases (seeded by random_seed), magnitudes kept.
                uint32_t h = c.randomSeed * 2654435761u + static_cast<uint32_t> (n) * 40503u + 12345u;
                h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
                ph = (static_cast<double> (h) * (1.0 / 4294967296.0)) * 2.0 * kPi;
            }
            x = std::polar (mag, ph);
        }
        fromSpectrum (sp, seg);
    }

    // normalize_mult (a switch): scale the frame so that its peak is 1. Without normalize_gain a frame below full scale is left alone (the
    // factor never exceeds 1); with it the frame is raised to full scale. Both off: the PCM level of the audio.
    if (c.normalizeMult)
    {
        double peak = 0.0;
        for (int k = 0; k < N; ++k)
            peak = std::max (peak, static_cast<double> (std::fabs (seg[k])));
        const double g = 1.0 / std::max (c.normalizeGain ? 1.0e-7 : 1.0, peak);
        if (g != 1.0)
            for (int k = 0; k < N; ++k)
                seg[k] = static_cast<float> (seg[k] * g);
    }
}

void doShepard (const CompState& s, int frame, float* buf) noexcept
{
    // SPEC-GAP: nothing but "common fields" is specified. Defined: harmonics 1, 2, 4 .. 1024 (11 octaves) with a bell shaped weight
    // over the octave index; with t = frame / last keyframe position the weights glide to those of the next higher octave, so the
    // pattern at t = 1 is the one at t = 0 shifted up by an octave (a rising Shepard tone). Sine phases are zero.
    const int last = s.keys.empty() ? kMaxPosition : std::max (1, s.keys.back()->position);
    const double t = clampd (static_cast<double> (frame) / static_cast<double> (last), 0.0, 1.0);
    static const double kBell[12] = {
        std::pow (std::sin (kPi * 0.5 / 11.0), 2.0),  std::pow (std::sin (kPi * 1.5 / 11.0), 2.0),
        std::pow (std::sin (kPi * 2.5 / 11.0), 2.0),  std::pow (std::sin (kPi * 3.5 / 11.0), 2.0),
        std::pow (std::sin (kPi * 4.5 / 11.0), 2.0),  std::pow (std::sin (kPi * 5.5 / 11.0), 2.0),
        std::pow (std::sin (kPi * 6.5 / 11.0), 2.0),  std::pow (std::sin (kPi * 7.5 / 11.0), 2.0),
        std::pow (std::sin (kPi * 8.5 / 11.0), 2.0),  std::pow (std::sin (kPi * 9.5 / 11.0), 2.0),
        std::pow (std::sin (kPi * 10.5 / 11.0), 2.0), std::pow (std::sin (kPi * 11.5 / 11.0), 2.0),
    };
    const double* const sinTbl = tables().sinTab;
    std::fill (buf, buf + N, 0.0f);
    for (int k = 0; k <= 10; ++k)
    {
        const double amp = (1.0 - t) * kBell[k] + t * kBell[k + 1];
        for (int i = 0; i < N; ++i)
            buf[i] += static_cast<float> (amp * sinTbl[(i << k) & (N - 1)]);
    }
    float peak = 0.0f;
    for (int i = 0; i < N; ++i)
        peak = std::max (peak, std::fabs (buf[i]));
    if (peak > 1.0e-9f)
    {
        const float invPeak = 1.0f / peak;
        for (int i = 0; i < N; ++i)
            buf[i] *= invPeak;
    }
}

void doPhaseShift (const CompState& s, const Blend& b, float* buf, RenderScratch& scratch) noexcept
{
    const double rawPhase = blendScalar (b, s.keys, [] (const Keyframe& k) { return k.phase; });
    const double phase = finite (rawPhase) ? rawPhase : 0.0;
    const double mix = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.mix; }), 0.0, 1.0);
    if (mix <= 0.0)
        return;
    const int style = s.keys[static_cast<size_t> (b.idx[1])]->style;
    Cx* const sp = scratch.sp.data();
    toSpectrum (buf, sp);
    // SPEC-GAP: styles are not listed in the design. Defined: 0 normal = the same phase offset for every harmonic, 1 harmonic = offset
    // proportional to the harmonic number (a rotation of the cycle), 2 inharmonic = proportional to the square of the number.
    for (int n = 1; n < N / 2; ++n)
    {
        const double scale = style == 1 ? static_cast<double> (n) : (style == 2 ? static_cast<double> (n) * n : 1.0);
        const double th = std::fmod (2.0 * kPi * phase * scale, 2.0 * kPi);
        sp[n] *= Cx (std::cos (th), std::sin (th));
    }
    float* const wet = scratch.tmp.data();
    fromSpectrum (sp, wet);
    for (int i = 0; i < N; ++i)
        buf[i] = static_cast<float> ((1.0 - mix) * buf[i] + mix * wet[i]);
}

double windowShapeValue (int shape, double u) noexcept
{
    // SPEC-GAP: window shapes are not listed in the design. Defined: 0 cosine (Hann), 1 half sine, 2 linear (triangle), 3 square, 4 wiggle.
    switch (shape)
    {
        case 0: return hann (u);
        case 1: return std::sin (kPi * u);
        case 2: return 1.0 - std::fabs (2.0 * u - 1.0);
        case 3: return 1.0;
        default: return std::sin (kPi * u) * (0.5 + 0.5 * std::cos (8.0 * kPi * u));
    }
}

void doWaveWindow (const CompState& s, const Blend& b, float* buf)
{
    double l = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.leftPosition; }), 0.0, 1.0);
    double r = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.rightPosition; }), 0.0, 1.0);
    if (l > r)
        std::swap (l, r);
    const double rawShape = clampd (static_cast<double> (s.keys[static_cast<size_t> (b.idx[1])]->windowShape), 0.0, 4.0);
    const int shape = static_cast<int> (std::floor (rawShape + 0.5));
    for (int i = 0; i < N; ++i)
    {
        const double x = static_cast<double> (i) / N;
        const double w = (r - l > 1.0e-6 && x >= l && x <= r) ? windowShapeValue (shape, (x - l) / (r - l)) : 0.0;
        buf[i] = static_cast<float> (buf[i] * w);
    }
}

void doFrequencyFilter (const Component& c, const CompState& s, const Blend& b, float* buf, RenderScratch& scratch) noexcept
{
    const double cutoff = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.cutoff; }), 0.0, 1.0);
    const double shape = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.shape; }), 0.0, 1.0);
    const int style = s.keys[static_cast<size_t> (b.idx[1])]->style;
    double inPeak = 0.0;
    for (int i = 0; i < N; ++i)
        inPeak = std::max (inPeak, static_cast<double> (std::fabs (buf[i])));
    Cx* const sp = scratch.sp.data();
    toSpectrum (buf, sp);
    // SPEC-GAP: cutoff / shape / style are not defined in the design. Defined: the cutoff is a harmonic number 2^(10 * cutoff) (1 .. 1024),
    // shape sets the steepness of a logistic gain over the distance in octaves (1 + 20 * shape), style 0 low pass, 1 band pass,
    // 2 high pass, 3 band reject.
    const double centre = cutoff * 10.0, k = 1.0 + 20.0 * shape;
    const double* const log2Tbl = tables().log2Bin;
    for (int n = 1; n < N / 2; ++n)
    {
        const double d = log2Tbl[n] - centre;
        double g;
        if (style == 1 || style >= 3)
        {
            const double u = clampd (d * k * 0.25, -30.0, 30.0);
            const double bp = std::exp (-(u * u));
            g = (style == 1) ? bp : (1.0 - bp);
        }
        else
        {
            const double lp = 1.0 / (1.0 + std::exp (clampd (k * d, -60.0, 60.0)));
            g = (style == 2) ? (1.0 - lp) : lp;
        }
        sp[n] *= g;
    }
    {
        const double dc = (style == 0 || style == 3) ? 1.0 : 0.0;
        sp[0] *= dc;
        sp[N / 2] *= (style == 0 ? 0.0 : 1.0);
    }
    fromSpectrum (sp, buf);
    if (c.normalize && inPeak > 1.0e-9)
    {
        double peak = 0.0;
        for (int i = 0; i < N; ++i)
            peak = std::max (peak, static_cast<double> (std::fabs (buf[i])));
        if (peak > 1.0e-9)
        {
            const double gain = inPeak / peak;
            for (int i = 0; i < N; ++i)
                buf[i] = static_cast<float> (buf[i] * gain);
        }
    }
}

void doSlewLimiter (const CompState& s, const Blend& b, float* buf, RenderScratch& scratch) noexcept
{
    // SPEC-GAP: "up_run_rise" / "down_run_rise" are not defined. Defined: v in 0..1, largest step per sample = 2 * 2^(-10 v), so 0 does
    // not limit and 1 allows 2 / 1024 per sample. Two passes over the cycle make the result periodic.
    const double up = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.upRunRise; }), 0.0, 1.0);
    const double down = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.downRunRise; }), 0.0, 1.0);
    const double lu = 2.0 * std::exp2 (-10.0 * up), ld = 2.0 * std::exp2 (-10.0 * down);
    float* const in = scratch.tmp.data();
    std::memcpy (in, buf, sizeof (float) * N);
    double y = finite (in[0]) ? static_cast<double> (in[0]) : 0.0;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < N; ++i)
        {
            const double target = finite (in[i]) ? static_cast<double> (in[i]) : 0.0;
            double d = target - y;
            d = std::min (d, lu);
            d = std::max (d, -ld);
            y += d;
            if (pass == 1)
                buf[i] = static_cast<float> (y);
        }
}

void doWaveFolder (const CompState& s, const Blend& b, float* buf) noexcept
{
    // SPEC-GAP: gain mapping of fold_boost. Defined: gain = 1 + 9 * boost (boost clamped to 0 .. 4), triangle fold into -1 .. 1.
    const double boost = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.foldBoost; }), 0.0, 4.0);
    const double g = 1.0 + 9.0 * boost;
    for (int i = 0; i < N; ++i)
    {
        const double x = finite (buf[i]) ? static_cast<double> (buf[i]) : 0.0;
        double t = (x * g + 1.0) * 0.25;
        t -= std::floor (t);
        buf[i] = static_cast<float> (1.0 - std::fabs (4.0 * t - 2.0));
    }
}

void doWaveWarp (const CompState& s, const Blend& b, float* buf, RenderScratch& scratch) noexcept
{
    // SPEC-GAP: warp curve definitions. Defined: pwr(t, p) = (e^(p t) - 1) / (e^p - 1). Horizontal: symmetric = each half cycle warped
    // towards its own centre, asymmetric = the whole cycle. Vertical: symmetric = on |y| keeping the sign, asymmetric = on (y + 1) / 2.
    const double hp = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.horizontalPower; }), -50.0, 50.0);
    const double vp = clampd (blendScalar (b, s.keys, [] (const Keyframe& k) { return k.verticalPower; }), -50.0, 50.0);
    const double invDenH = std::fabs (hp) < 1.0e-3 ? 0.0 : (1.0 / std::expm1 (hp));
    const double invDenV = std::fabs (vp) < 1.0e-3 ? 0.0 : (1.0 / std::expm1 (vp));
    const Keyframe& kf = *s.keys[static_cast<size_t> (b.idx[1])];
    float* const in = scratch.tmp.data();
    std::memcpy (in, buf, sizeof (float) * N);
    constexpr double invN = 1.0 / static_cast<double> (N);
    for (int i = 0; i < N; ++i)
    {
        const double x = static_cast<double> (i) * invN;
        double xw;
        if (kf.horizontalAsymmetric)
            xw = powerCurveFast (x, hp, invDenH);
        else
            xw = x < 0.5 ? 0.5 * powerCurveFast (2.0 * x, hp, invDenH) : 1.0 - 0.5 * powerCurveFast (2.0 * (1.0 - x), hp, invDenH);
        const double y = sampleAt (in, xw * static_cast<double> (N));
        double yw;
        if (kf.verticalAsymmetric)
            yw = 2.0 * powerCurveFast ((clampd (y, -1.0, 1.0) + 1.0) * 0.5, vp, invDenV) - 1.0;
        else
            yw = (y < 0.0 ? -1.0 : 1.0) * powerCurveFast (std::min (std::fabs (y), 1.0), vp, invDenV);
        buf[i] = static_cast<float> (yw);
    }
}

uint64_t opsOf (ComponentType t, bool freq) noexcept
{
    const uint64_t fftOps = static_cast<uint64_t> (N) * 40;
    switch (t)
    {
        case ComponentType::waveSource:        return static_cast<uint64_t> (N) * 6 + (freq ? 2 * fftOps : 0);
        case ComponentType::audioFileSource:   return static_cast<uint64_t> (N) * 30 + 2 * fftOps;
        case ComponentType::shepardToneSource: return static_cast<uint64_t> (N) * 11 * 8;
        case ComponentType::phaseShift:
        case ComponentType::frequencyFilter:   return 2 * fftOps + static_cast<uint64_t> (N) * 20;
        default:                               return static_cast<uint64_t> (N) * 12;
    }
}
} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Public
// ---------------------------------------------------------------------------------------------------------------------
namespace
{
constexpr const char* kTypeNames[] = { "Wave Source", "Line Source", "Audio File Source", "Shepard Tone Source", "Phase Shift",
                                       "Wave Window", "Frequency Filter", "Slew Limiter", "Wave Folder", "Wave Warp" };
}

const char* componentTypeName (ComponentType type) noexcept
{
    const int idx = static_cast<int> (type);
    return (idx >= 0 && idx < 10) ? kTypeNames[idx] : "";
}

bool componentTypeFromName (const char* name, ComponentType& out) noexcept
{
    if (name == nullptr)
        return false;
    for (int i = 0; i < 10; ++i)
        if (std::strcmp (name, kTypeNames[i]) == 0)
        {
            out = static_cast<ComponentType> (i);
            return true;
        }
    return false;
}

void renderLine (const Line& line, float* out, int n) noexcept
{
    if (out == nullptr || n <= 0)
        return;
    const size_t np = std::min (line.x.size(), line.y.size());
    if (np == 0)
    {
        std::fill (out, out + n, 0.0f);
        return;
    }
    // SPEC-GAP: the point semantics are only fixed "by black-box golden" (design 1.3.2): defined here as y held before the first and
    // after the last point; between points y0 + (y1 - y0) * s with s the power curve of the segment's power; `smooth` additionally
    // eases s with smoothstep. x is made non-decreasing on the fly, y and x clamped to 0 .. 1.
    size_t seg = 0;
    for (int i = 0; i < n; ++i)
    {
        const double x = static_cast<double> (i) / n;
        const auto px = [&] (size_t j) { return clampd (line.x[j], 0.0, 1.0); };
        const auto py = [&] (size_t j) { return clampd (line.y[j], 0.0, 1.0); };
        double y;
        if (x <= px (0))
            y = py (0);
        else if (x >= px (np - 1))
            y = py (np - 1);
        else
        {
            while (seg + 1 < np - 1 && px (seg + 1) <= x)
                ++seg;
            double x0 = px (seg), x1 = px (seg + 1);
            if (x1 < x0)
                x1 = x0;
            const double span = x1 - x0;
            double s = span > 1.0e-12 ? (x - x0) / span : 1.0;
            const double p = seg < line.power.size() ? line.power[seg] : 0.0;
            s = powerCurve (s, p);
            if (line.smooth)
                s = s * s * (3.0 - 2.0 * s);
            y = py (seg) + (py (seg + 1) - py (seg)) * s;
        }
        out[i] = static_cast<float> (y);
    }
}

void synthesizeHarmonics (const double* cosCoef, const double* sinCoef, int count, float* out) noexcept
{
    if (out == nullptr)
        return;
    std::array<Cx, N> sp {};
    count = std::min (std::max (count, 0), N / 2 - 1);
    if (cosCoef != nullptr && sinCoef != nullptr)
        for (int k = 1; k <= count; ++k) // a cos(kt) + b sin(kt) = Re((a - i b) e^{ikt}) -> bin k = (a - i b) / 2
            sp[static_cast<size_t> (k)] = Cx (cosCoef[k], -sinCoef[k]) * (0.5 * N);
    fromSpectrum (sp.data(), out);
}

void analyzeHarmonics (const float* frame, int count, double* cosCoef, double* sinCoef) noexcept
{
    if (frame == nullptr || cosCoef == nullptr || sinCoef == nullptr)
        return;
    std::array<Cx, N> sp;
    toSpectrum (frame, sp.data());
    count = std::min (std::max (count, 0), N / 2 - 1);
    constexpr double invN = 1.0 / static_cast<double> (N);
    constexpr double twoInvN = 2.0 * invN;
    cosCoef[0] = sp[0].real() * invN;
    sinCoef[0] = 0.0;
    for (int k = 1; k <= count; ++k) // X_k = N/2 (a - i b)
    {
        cosCoef[k] = twoInvN * sp[static_cast<size_t> (k)].real();
        sinCoef[k] = -twoInvN * sp[static_cast<size_t> (k)].imag();
    }
}

void harmonicMagnitudes (const float* frame, int count, double* mag) noexcept
{
    if (frame == nullptr || mag == nullptr)
        return;
    std::array<Cx, N> sp;
    toSpectrum (frame, sp.data());
    count = std::min (std::max (count, 0), N / 2 - 1);
    constexpr double invN = 1.0 / static_cast<double> (N);
    constexpr double twoInvN = 2.0 * invN;
    mag[0] = sp[0].real() * invN;
    for (int k = 1; k <= count; ++k)
        mag[k] = twoInvN * std::abs (sp[static_cast<size_t> (k)]);
}

int frameCount (const Description& d) noexcept
{
    int last = 0;
    for (const auto& g : d.groups)
        for (const auto& c : g.components)
            for (const auto& k : c.keyframes)
                last = std::max (last, std::min (std::max (k.position, 0), kMaxPosition));
    return last + 1;
}

Status render (const Description& d, const Options& o, Result& result) noexcept
{
    try
    {
        const int frames = frameCount (d);
        result.numFrames = frames;
        result.frames.assign (static_cast<size_t> (frames) * N, 0.0f);

        // prepare all components once, reusing one scratch buffer across all keyframes and frames
        RenderScratch scratch;
        std::vector<std::vector<CompState>> states (d.groups.size());
        uint64_t ops = 0;
        for (size_t g = 0; g < d.groups.size(); ++g)
        {
            states[g].resize (d.groups[g].components.size());
            for (size_t c = 0; c < d.groups[g].components.size(); ++c)
            {
                if (o.cancel && o.cancel())
                    return Status::cancelled;
                prepare (d.groups[g].components[c], states[g][c], scratch);
                if (d.groups[g].components[c].frequencyInterpolation)
                {
                    ops += d.groups[g].components[c].keyframes.size() * N * 40ull;
                    if (ops > o.maxOps)
                        return Status::budgetExceeded;
                }
            }
        }

        std::vector<float> buf (N), acc (N);
        for (int f = 0; f < frames; ++f)
        {
            std::fill (acc.begin(), acc.end(), 0.0f);
            for (size_t g = 0; g < d.groups.size(); ++g)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (size_t ci = 0; ci < d.groups[g].components.size(); ++ci)
                {
                    const Component& c = d.groups[g].components[ci];
                    const CompState& s = states[g][ci];
                    if (o.cancel && o.cancel())
                        return Status::cancelled;
                    ops += opsOf (c.type, c.frequencyInterpolation);
                    if (ops > o.maxOps)
                        return Status::budgetExceeded;
                    if (s.keys.empty() && c.type != ComponentType::shepardToneSource)
                        continue; // a component without keyframes does nothing
                    const Blend b = makeBlend (s.keys, f, c.interpolationStyle);
                    switch (c.type)
                    {
                        case ComponentType::waveSource:        doWaveSource (c, s, b, buf.data(), scratch); break;
                        case ComponentType::lineSource:        doLineSource (c, s, b, buf.data()); break;
                        case ComponentType::audioFileSource:   doAudioFile (c, s, b, buf.data(), scratch); break;
                        case ComponentType::shepardToneSource: doShepard (s, f, buf.data()); break;
                        case ComponentType::phaseShift:        doPhaseShift (s, b, buf.data(), scratch); break;
                        case ComponentType::waveWindow:        doWaveWindow (s, b, buf.data()); break;
                        case ComponentType::frequencyFilter:   doFrequencyFilter (c, s, b, buf.data(), scratch); break;
                        case ComponentType::slewLimiter:       doSlewLimiter (s, b, buf.data(), scratch); break;
                        case ComponentType::waveFolder:        doWaveFolder (s, b, buf.data()); break;
                        case ComponentType::waveWarp:          doWaveWarp (s, b, buf.data(), scratch); break;
                    }
                }
                for (int i = 0; i < N; ++i)
                    acc[static_cast<size_t> (i)] += buf[static_cast<size_t> (i)];
            }
            std::memcpy (result.frames.data() + static_cast<size_t> (f) * N, acc.data(), sizeof (float) * N);
        }

        // post-process. SPEC-GAP: the design names `remove_all_dc` and `full_normalize` without formulas. Defined: remove_all_dc subtracts the
        // mean of every frame; full_normalize scales the whole table by one factor so that its largest absolute sample is 1.
        if (d.removeAllDc)
            for (int f = 0; f < frames; ++f)
            {
                float* p = result.frames.data() + static_cast<size_t> (f) * N;
                double mean = 0.0;
                for (int i = 0; i < N; ++i)
                    mean += p[i];
                mean /= N;
                for (int i = 0; i < N; ++i)
                    p[i] = static_cast<float> (p[i] - mean);
            }
        if (d.fullNormalize)
        {
            float peak = 0.0f;
            for (float v : result.frames)
                peak = std::max (peak, std::fabs (v));
            if (peak > 1.0e-9f)
                for (float& v : result.frames)
                    v /= peak;
        }
        for (float& v : result.frames)
            if (! std::isfinite (v))
                v = 0.0f;
        return Status::ok;
    }
    catch (const std::bad_alloc&)
    {
        result.numFrames = 0;
        result.frames.clear();
        return Status::budgetExceeded;
    }
}
} // namespace wtrender
} // namespace synthyboy
