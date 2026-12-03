// SynthyBoy - core/fx-extra-b: classic wavetable synth FX 'Convolve' implementation.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "convolve.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#if defined(__ARM_NEON) && !defined(SB_NO_NEON)
 #include <arm_neon.h>
 #define SB_CONVOLVE_NEON 1
#else
 #define SB_CONVOLVE_NEON 0
#endif

namespace synthyboy::fx
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline float sanitize (float v) noexcept
{
    constexpr float kTiny = 1.0e-15f;
    uint32_t u, tiny;
    std::memcpy (&u, &v, 4);
    std::memcpy (&tiny, &kTiny, 4);
    return ((u & 0x7fffffffu) - tiny < 0x7f800000u - tiny) ? v : 0.0f;
}

inline void accumulateComplexSoA (const float* xRe, const float* xIm,
                                  const float* hRe, const float* hIm,
                                  float* sumRe, float* sumIm, int stride) noexcept
{
#if SB_CONVOLVE_NEON
    for (int k = 0; k < stride; k += 4)
    {
        const float32x4_t xr = vld1q_f32 (xRe + k);
        const float32x4_t xi = vld1q_f32 (xIm + k);
        const float32x4_t hr = vld1q_f32 (hRe + k);
        const float32x4_t hi = vld1q_f32 (hIm + k);
        float32x4_t sr = vld1q_f32 (sumRe + k);
        float32x4_t si = vld1q_f32 (sumIm + k);
        sr = vmlaq_f32 (sr, xr, hr);
        sr = vmlsq_f32 (sr, xi, hi);
        si = vmlaq_f32 (si, xr, hi);
        si = vmlaq_f32 (si, xi, hr);
        vst1q_f32 (sumRe + k, sr);
        vst1q_f32 (sumIm + k, si);
    }
#else
    for (int k = 0; k < stride; ++k)
    {
        const float xr = xRe[k], xi = xIm[k], hr = hRe[k], hi = hIm[k];
        sumRe[k] += xr * hr - xi * hi;
        sumIm[k] += xr * hi + xi * hr;
    }
#endif
}

inline float dotProduct (const float* a, const float* b, int count) noexcept
{
    int k = 0;
    float acc = 0.0f;
#if SB_CONVOLVE_NEON
    float32x4_t vsum = vdupq_n_f32 (0.0f);
    for (; k + 4 <= count; k += 4)
        vsum = vmlaq_f32 (vsum, vld1q_f32 (a + k), vld1q_f32 (b + k));
    const float32x2_t pair = vadd_f32 (vget_low_f32 (vsum), vget_high_f32 (vsum));
    acc = vget_lane_f32 (vpadd_f32 (pair, pair), 0);
#endif
    for (; k < count; ++k)
        acc += a[k] * b[k];
    return acc;
}

/** 8-tap windowed-sinc resampler for high quality IR rate conversion and time stretching. */
void resampleSignal (const float* in, int inFrames, float* out, int outFrames, double ratio)
{
    if (in == nullptr || out == nullptr || inFrames <= 0 || outFrames <= 0)
        return;

    if (std::abs (ratio - 1.0) < 1.0e-9 && inFrames == outFrames)
    {
        std::copy (in, in + inFrames, out);
        return;
    }

    constexpr int taps = 8;
    const double cutoff = std::min (1.0, 1.0 / std::max (ratio, 0.01)) * 0.45;

    for (int i = 0; i < outFrames; ++i)
    {
        const double srcPos = static_cast<double> (i) * ratio;
        const int center = static_cast<int> (std::floor (srcPos));
        double val = 0.0;
        double weightSum = 0.0;

        for (int k = center - taps; k <= center + taps; ++k)
        {
            if (k >= 0 && k < inFrames)
            {
                const double delta = srcPos - static_cast<double> (k);
                double w = 1.0;
                if (std::abs (delta) > 1e-7)
                {
                    const double x = kPi * delta;
                    const double sinc = std::sin (x * 2.0 * cutoff) / x;
                    const double win = 0.5 + 0.5 * std::cos (kPi * delta / static_cast<double> (taps + 1));
                    w = sinc * win;
                }
                val += static_cast<double> (in[k]) * w;
                weightSum += w;
            }
        }
        out[i] = static_cast<float> (weightSum > 1e-7 ? val : 0.0);
    }
}
} // namespace

Convolve::Convolve()
{
    // Default to a unit impulse so processing without loadIr() acts as identity
    m_rawIr = { 1.0f };
    m_rawFrames = 1;
    m_rawChannels = 1;
    m_rawIrRate = 48000.0;

    prepare (48000.0, 512);
}

void Convolve::prepare (double sampleRate, int maxBlock)
{
    m_sampleRate = std::clamp (sampleRate, 22050.0, 192000.0);
    m_maxBlock = std::clamp (maxBlock, 1, 4096);

    m_realFft.init (kFftSize);
    m_scratchSumRe.assign (static_cast<size_t> (kBinStride), 0.0f);
    m_scratchSumIm.assign (static_cast<size_t> (kBinStride), 0.0f);
    m_scratchTime.assign (static_cast<size_t> (kFftSize), 0.0f);

    // Pre-allocate all real-time state buffers once so reset() never allocates
    m_headHistoryL.assign (static_cast<size_t> (kPartitionSize * 2), 0.0f);
    m_headHistoryR.assign (static_cast<size_t> (kPartitionSize * 2), 0.0f);
    m_blockInL.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_blockInR.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_currentTailBlockL.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_currentTailBlockR.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_overlapL.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_overlapR.assign (static_cast<size_t> (kPartitionSize), 0.0f);

    // Pre-delay buffer (up to 2.5 seconds)
    m_preDelayCapacity = static_cast<int> (std::ceil (2.5 * m_sampleRate));
    m_preDelayBufL.assign (static_cast<size_t> (m_preDelayCapacity), 0.0f);
    m_preDelayBufR.assign (static_cast<size_t> (m_preDelayCapacity), 0.0f);
    m_preDelayWritePos = 0;

    m_tiltAlpha = static_cast<float> (1.0 - std::exp (-kTwoPi * 1000.0 / m_sampleRate));
    m_toneCacheValid = false;

    rebuildPartitions();
    reset();
}

void Convolve::reset() noexcept
{
    std::fill (m_headHistoryL.begin(), m_headHistoryL.end(), 0.0f);
    std::fill (m_headHistoryR.begin(), m_headHistoryR.end(), 0.0f);
    m_headHistPos = 0;

    std::fill (m_blockInL.begin(), m_blockInL.end(), 0.0f);
    std::fill (m_blockInR.begin(), m_blockInR.end(), 0.0f);
    m_blockPos = 0;

    std::fill (m_currentTailBlockL.begin(), m_currentTailBlockL.end(), 0.0f);
    std::fill (m_currentTailBlockR.begin(), m_currentTailBlockR.end(), 0.0f);
    std::fill (m_overlapL.begin(), m_overlapL.end(), 0.0f);
    std::fill (m_overlapR.begin(), m_overlapR.end(), 0.0f);

    std::fill (m_tailHistReL.begin(), m_tailHistReL.end(), 0.0f);
    std::fill (m_tailHistImL.begin(), m_tailHistImL.end(), 0.0f);
    std::fill (m_tailHistReR.begin(), m_tailHistReR.end(), 0.0f);
    std::fill (m_tailHistImR.begin(), m_tailHistImR.end(), 0.0f);
    m_tailFftHistHead = 0;

    std::fill (m_preDelayBufL.begin(), m_preDelayBufL.end(), 0.0f);
    std::fill (m_preDelayBufR.begin(), m_preDelayBufR.end(), 0.0f);
    m_preDelayWritePos = 0;

    m_toneStateL = 0.0f;
    m_toneStateR = 0.0f;

    m_hasProcessed = false;
    m_lastWetL = 0.0f;
    m_lastWetR = 0.0f;
    m_xfadeFromL = 0.0f;
    m_xfadeFromR = 0.0f;
    m_xfadeRemaining = 0;
}

bool Convolve::loadIr (const float* data, int frames, int channels, double irRate)
{
    if (data == nullptr || frames <= 0 || (channels != 1 && channels != 2) || irRate <= 0.0)
        return false;

    const int clampedFrames = std::min (frames, kMaxIrFrames);
    const size_t totalSamples = static_cast<size_t> (clampedFrames * channels);

    m_rawIr.assign (data, data + totalSamples);
    m_rawFrames = clampedFrames;
    m_rawChannels = channels;
    m_rawIrRate = irRate;

    const bool shouldCrossfade = m_hasProcessed;
    const float prevWetL = m_lastWetL;
    const float prevWetR = m_lastWetR;

    rebuildPartitions();
    reset();

    if (shouldCrossfade)
    {
        m_xfadeFromL = prevWetL;
        m_xfadeFromR = prevWetR;
        m_xfadeRemaining = kIrCrossfadeSamples;
    }
    return true;
}

int Convolve::shapedIr (const float* data, int frames, int channels, double irRate, std::vector<float>& irL, std::vector<float>& irR)
{
    if (data == nullptr || frames <= 0 || (channels != 1 && channels != 2) || irRate <= 0.0)
        return 0;
    const int clampedFrames = std::min (frames, kMaxIrFrames);
    m_rawIr.assign (data, data + static_cast<size_t> (clampedFrames * channels));
    m_rawFrames = clampedFrames;
    m_rawChannels = channels;
    m_rawIrRate = irRate;
    return shapeIr (irL, irR);
}

void Convolve::convertToMinimumPhase (std::vector<float>& ir, const Radix2FFT& fft)
{
    const int N = fft.size();
    if (N <= 0 || ir.empty())
        return;

    std::vector<Complex> buf (static_cast<size_t> (N));
    fft.forwardReal (ir.data(), static_cast<int> (ir.size()), buf.data());

    // Cepstrum: ln(|H(k)|)
    for (int k = 0; k < N; ++k)
    {
        const float mag = std::max (buf[static_cast<size_t> (k)].abs(), 1.0e-12f);
        buf[static_cast<size_t> (k)] = Complex (std::log (mag), 0.0f);
    }

    fft.ifft (buf.data());

    // Minimum phase cepstrum windowing
    // c_min[0] = c[0], c_min[k] = 2*c[k] for 1 <= k < N/2, c_min[N/2] = c[N/2], rest 0
    buf[0].i = 0.0f;
    for (int k = 1; k < N / 2; ++k)
    {
        buf[static_cast<size_t> (k)].r *= 2.0f;
        buf[static_cast<size_t> (k)].i = 0.0f;
    }
    buf[static_cast<size_t> (N / 2)].i = 0.0f;
    for (int k = N / 2 + 1; k < N; ++k)
        buf[static_cast<size_t> (k)] = Complex (0.0f, 0.0f);

    fft.fft (buf.data());

    // Complex exponential: exp(C_min(k))
    for (int k = 0; k < N; ++k)
    {
        const float mag = std::exp (buf[static_cast<size_t> (k)].r);
        const float phase = buf[static_cast<size_t> (k)].i;
        buf[static_cast<size_t> (k)] = Complex (mag * std::cos (phase), mag * std::sin (phase));
    }

    fft.ifft (buf.data());

    for (size_t i = 0; i < ir.size() && i < static_cast<size_t> (N); ++i)
        ir[i] = buf[i].r;
}

namespace
{
/** The damping of classic wavetable synth (measured with an impulse of exponentially decaying noise: the wet signal at times 0.4 .. 4 s for the knob 0 .. 100 %, bands 300 Hz .. 17 kHz, fitted with three equal
    one pole low passes): the corner (log10 Hz) by knob and time. Below 50 % the corner stays above 20 kHz for the first seconds (the effect starts around 30 %). */
double dampLogCorner (double knob, double t) noexcept
{
    static const double kD[] = { 0.0, 30.0, 50.0, 60.0, 70.0, 80.0, 90.0, 100.0 };
    static const double kT[] = { 0.4, 1.0, 2.0, 3.0, 4.0 };
    static const double kL[8][5] = {
        { 9.0, 9.0, 9.0, 9.0, 9.0 },                       // 0 %: no damping
        { 6.5, 5.96, 5.38, 5.05, 4.81 },
        { 6.16, 5.41, 4.865, 4.60, 4.417 },
        { 5.94, 5.19, 4.68, 4.44, 4.277 },
        { 5.72, 4.98, 4.52, 4.30, 4.148 },
        { 5.49, 4.78, 4.365, 4.16, 4.01 },
        { 5.21, 4.56, 4.19, 3.99, 3.83 },
        { 4.69, 4.18, 3.82, 3.55, 3.31 } };
    const double d = std::max (0.0, std::min (100.0, knob));
    int di = 0;
    while (di < 6 && d > kD[di + 1])
        ++di;
    const double fd = (d - kD[di]) / (kD[di + 1] - kD[di]);
    const auto at = [&] (int row)
    {
        if (t <= kT[0])
            return kL[row][0];
        int ti = 0;
        while (ti < 3 && t > kT[ti + 1])
            ++ti;
        const double ft = (t - kT[ti]) / (kT[ti + 1] - kT[ti]);   // beyond 4 s the last slope goes on
        return kL[row][ti] + (kL[row][ti + 1] - kL[row][ti]) * ft;
    };
    return at (di) + (at (di + 1) - at (di)) * fd;
}

/** The level offset that goes with the damping of classic wavetable synth (dB). */
double dampGainDb (double knob) noexcept
{
    static const double kD[] = { 0.0, 25.0, 50.0, 75.0, 90.0, 100.0 };
    static const double kG[] = { 0.0, -0.1, -0.7, -1.1, -1.4, -1.7 };
    const double d = std::max (0.0, std::min (100.0, knob));
    int i = 0;
    while (i < 4 && d > kD[i + 1])
        ++i;
    return kG[i] + (kG[i + 1] - kG[i]) * (d - kD[i]) / (kD[i + 1] - kD[i]);
}
} // namespace

/** Steps 0 .. 6 of the impulse: the stretched, shaped, gain scaled impulse (what the partitions are cut from). */
int Convolve::shapeIr (std::vector<float>& irL, std::vector<float>& irR) const
{
    // 0. The classic wavetable synth law: the impulse is normalised to the peak 1 over both channels (measured: the level of the wet signal is the level of the convolution with the peak
    //    normalised impulse times IR GAIN, whatever the level of the file; the default IR GAIN of classic wavetable synth is -18 dB)
    float normalise = 1.0f;
    if (params.classicLaw)
    {
        float peak = 0.0f;
        for (const float v : m_rawIr)
            peak = std::max (peak, std::fabs (v));
        if (peak > 1.0e-9f)
            normalise = 1.0f / peak;
        // classic wavetable synth convolves at the rate of the host; the engine at the oversampled rate: an impulse resampled to twice the rate has twice the samples, so it is scaled to keep the gain
        if (params.hostRate > 0.0)
            normalise *= static_cast<float> (params.hostRate / m_sampleRate);
    }

    // 1. Resample raw IR to engine sample rate and stretch/contract by params.size
    const float sizeParam = params.classicLaw ? std::clamp (params.size, 0.1f, 10.0f) : std::clamp (params.size, 0.25f, 4.0f);
    const double resampleRatio = (m_rawIrRate / m_sampleRate) / static_cast<double> (sizeParam);
    const int targetFrames = std::clamp (static_cast<int> (std::round (static_cast<double> (m_rawFrames) / resampleRatio)),
                                         1,
                                         kMaxIrFrames);

    irL.assign (static_cast<size_t> (targetFrames), 0.0f);
    irR.assign (static_cast<size_t> (targetFrames), 0.0f);

    if (m_rawChannels == 1)
    {
        resampleSignal (m_rawIr.data(), m_rawFrames, irL.data(), targetFrames, resampleRatio);
        irR = irL;
    }
    else
    {
        // De-interleave
        std::vector<float> srcL (static_cast<size_t> (m_rawFrames));
        std::vector<float> srcR (static_cast<size_t> (m_rawFrames));
        for (int i = 0; i < m_rawFrames; ++i)
        {
            srcL[static_cast<size_t> (i)] = m_rawIr[static_cast<size_t> (i * 2)];
            srcR[static_cast<size_t> (i)] = m_rawIr[static_cast<size_t> (i * 2 + 1)];
        }
        resampleSignal (srcL.data(), m_rawFrames, irL.data(), targetFrames, resampleRatio);
        resampleSignal (srcR.data(), m_rawFrames, irR.data(), targetFrames, resampleRatio);
    }

    // 2. Attack fade-in (the classic wavetable synth law: an amplitude ramp (t / attack) ^ 0.6, measured)
    if (params.attack > 0.0f && params.classicLaw)
    {
        const int attFrames = std::min (targetFrames, static_cast<int> (std::round (params.attack * m_sampleRate)));
        for (int i = 0; i < attFrames; ++i)
        {
            const float ramp = std::pow (static_cast<float> (i) / static_cast<float> (attFrames), 0.6f);
            irL[static_cast<size_t> (i)] *= ramp;
            irR[static_cast<size_t> (i)] *= ramp;
        }
    }
    else if (params.attack > 0.0f)
    {
        const int attFrames = std::min (targetFrames, static_cast<int> (std::round (params.attack * m_sampleRate)));
        for (int i = 0; i < attFrames; ++i)
        {
            const float ramp = 0.5f * (1.0f - std::cos (static_cast<float> (kPi * i / attFrames)));
            irL[static_cast<size_t> (i)] *= ramp;
            irR[static_cast<size_t> (i)] *= ramp;
        }
    }

    // 3. Decay shortening (the classic wavetable synth law: exp (-6.9078 t / T60) with the T60 = decay, measured on classic wavetable synth; ours: -26 dB after `decay` seconds)
    if (params.decay > 0.0f)
    {
        const double decaySec = std::max (params.classicLaw ? 0.0005 : 0.001, static_cast<double> (params.decay));
        const double decayFactor = (params.classicLaw ? 6.907755278982137 : 3.0) / (decaySec * m_sampleRate);
        const double step = std::exp (-decayFactor);
        double envD = 1.0;
        for (int i = 0; i < targetFrames; ++i)
        {
            if ((i & 4095) == 0)
                envD = std::exp (-decayFactor * static_cast<double> (i));
            const float env = static_cast<float> (envD);
            irL[static_cast<size_t> (i)] *= env;
            irR[static_cast<size_t> (i)] *= env;
            envD *= step;
        }
    }

    // 4. Damp (high frequency damping across time; the classic wavetable synth law: three one pole low passes whose corner falls with the time of the impulse, measured)
    if (params.damp > 0.0f && params.classicLaw)
    {
        const double knob = static_cast<double> (std::clamp (params.damp, 0.0f, 1.0f)) * 100.0;
        const float gain = static_cast<float> (std::pow (10.0, dampGainDb (knob) / 20.0));
        float sL[3] = { 0.0f, 0.0f, 0.0f }, sR[3] = { 0.0f, 0.0f, 0.0f };
        float alpha = 1.0f;
        for (int i = 0; i < targetFrames; ++i)
        {
            if ((i & 255) == 0)
            {
                const double fc = std::min (std::pow (10.0, dampLogCorner (knob, static_cast<double> (i) / m_sampleRate)), 0.45 * m_sampleRate);
                alpha = static_cast<float> (1.0 - std::exp (-kTwoPi * fc / m_sampleRate));
            }
            float xL = irL[static_cast<size_t> (i)], xR = irR[static_cast<size_t> (i)];
            for (int k = 0; k < 3; ++k)
            {
                sL[k] += alpha * (xL - sL[k]);
                sR[k] += alpha * (xR - sR[k]);
                xL = sL[k];
                xR = sR[k];
            }
            irL[static_cast<size_t> (i)] = xL * gain;
            irR[static_cast<size_t> (i)] = xR * gain;
        }
    }
    else if (params.damp > 0.0f)
    {
        const float dampAmount = std::clamp (params.damp, 0.0f, 1.0f);
        float stateL = 0.0f;
        float stateR = 0.0f;
        for (int i = 0; i < targetFrames; ++i)
        {
            const float progress = static_cast<float> (i) / static_cast<float> (targetFrames);
            const float alpha = std::clamp (1.0f - dampAmount * progress * 0.95f, 0.05f, 1.0f);
            stateL += alpha * (irL[static_cast<size_t> (i)] - stateL);
            stateR += alpha * (irR[static_cast<size_t> (i)] - stateR);
            irL[static_cast<size_t> (i)] = stateL;
            irR[static_cast<size_t> (i)] = stateR;
        }
    }

    // 5. Minimum Phase conversion (phi MIN)
    if (params.minimumPhase)
    {
        // Find next power of 2 >= targetFrames
        int minFftSize = 256;
        if (params.classicLaw)
        {
            while (minFftSize < 2 * targetFrames && minFftSize < (1 << 21))   // the whole impulse and room for the cepstrum (no time aliasing)
                minFftSize <<= 1;
        }
        else
            while (minFftSize < targetFrames && minFftSize < 65536)
                minFftSize <<= 1;
        Radix2FFT minFft (minFftSize);
        convertToMinimumPhase (irL, minFft);
        convertToMinimumPhase (irR, minFft);
        if (params.classicLaw)
        {
            // classic wavetable synth normalises the impulse after the minimum phase conversion (measured: the level of the wet signal falls by the ratio of the peaks, 0 .. 17 dB)
            float peak = 0.0f;
            for (int i = 0; i < targetFrames; ++i)
                peak = std::max ({ peak, std::fabs (irL[static_cast<size_t> (i)]), std::fabs (irR[static_cast<size_t> (i)]) });
            if (peak > 1.0e-9f)
                normalise = (params.hostRate > 0.0 ? static_cast<float> (params.hostRate / m_sampleRate) : 1.0f) / peak;
        }
    }

    // 6. IR Gain
    const float irGainFactor = std::pow (10.0f, std::clamp (params.irGain, -40.0f, 24.0f) / 20.0f) * normalise;
    for (int i = 0; i < targetFrames; ++i)
    {
        irL[static_cast<size_t> (i)] *= irGainFactor;
        irR[static_cast<size_t> (i)] *= irGainFactor;
    }

    return targetFrames;
}

void Convolve::rebuildPartitions()
{
    m_headRevL.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_headRevR.assign (static_cast<size_t> (kPartitionSize), 0.0f);

    if (m_rawIr.empty() || m_rawFrames <= 0)
    {
        m_headRevL[static_cast<size_t> (kPartitionSize - 1)] = 1.0f;
        m_headRevR[static_cast<size_t> (kPartitionSize - 1)] = 1.0f;
        m_headStart = (kPartitionSize - 1) & ~3;
        m_numTailPartitions = 0;
        m_hasTail = false;
        m_tailSpecReL.clear();
        m_tailSpecImL.clear();
        m_tailSpecReR.clear();
        m_tailSpecImR.clear();
        m_tailHistReL.clear();
        m_tailHistImL.clear();
        m_tailHistReR.clear();
        m_tailHistImR.clear();
        m_tailFftHistHead = 0;
        return;
    }

    std::vector<float> irL, irR;
    const int targetFrames = shapeIr (irL, irR);

    // 7. Partition into Head (first kPartitionSize samples, stored time-reversed) and Tail (remaining partitions)
    const int headCopy = std::min (targetFrames, kPartitionSize);
    int headLen = 0;
    for (int k = 0; k < headCopy; ++k)
    {
        const float vL = irL[static_cast<size_t> (k)];
        const float vR = irR[static_cast<size_t> (k)];
        m_headRevL[static_cast<size_t> (kPartitionSize - 1 - k)] = vL;
        m_headRevR[static_cast<size_t> (kPartitionSize - 1 - k)] = vR;
        if (vL != 0.0f || vR != 0.0f)
            headLen = k + 1;
    }
    m_headStart = headLen > 0 ? ((kPartitionSize - headLen) & ~3) : kPartitionSize;

    const int tailFrames = std::max (0, targetFrames - kPartitionSize);
    m_hasTail = tailFrames > 0;
    m_numTailPartitions = m_hasTail ? (tailFrames + kPartitionSize - 1) / kPartitionSize : 0;

    const size_t totalBins = static_cast<size_t> (m_numTailPartitions) * static_cast<size_t> (kBinStride);
    m_tailSpecReL.assign (totalBins, 0.0f);
    m_tailSpecImL.assign (totalBins, 0.0f);
    m_tailSpecReR.assign (totalBins, 0.0f);
    m_tailSpecImR.assign (totalBins, 0.0f);

    for (int p = 0; p < m_numTailPartitions; ++p)
    {
        const int startFrame = kPartitionSize + p * kPartitionSize;
        const int count = std::min (kPartitionSize, targetFrames - startFrame);
        const size_t off = static_cast<size_t> (p) * static_cast<size_t> (kBinStride);
        m_realFft.forward (irL.data() + startFrame, count, m_tailSpecReL.data() + off, m_tailSpecImL.data() + off);
        m_realFft.forward (irR.data() + startFrame, count, m_tailSpecReR.data() + off, m_tailSpecImR.data() + off);
    }

    // Allocate flat SoA tail FFT delay line history (4 contiguous vectors instead of 2*P heap allocations)
    m_tailHistReL.assign (totalBins, 0.0f);
    m_tailHistImL.assign (totalBins, 0.0f);
    m_tailHistReR.assign (totalBins, 0.0f);
    m_tailHistImR.assign (totalBins, 0.0f);
    m_tailFftHistHead = 0;
}

void Convolve::computeTailFftBlock() noexcept
{
    if (! m_hasTail)
        return;

    const int numP = m_numTailPartitions;
    const size_t headOff = static_cast<size_t> (m_tailFftHistHead) * static_cast<size_t> (kBinStride);
    float* const sumRe = m_scratchSumRe.data();
    float* const sumIm = m_scratchSumIm.data();
    float* const timeOut = m_scratchTime.data();

    // Channel L: real FFT directly into FDL slot (no intermediate copy), then SoA complex MAC over 129 unique bins
    m_realFft.forward (m_blockInL.data(), kPartitionSize, m_tailHistReL.data() + headOff, m_tailHistImL.data() + headOff);
    std::fill_n (sumRe, kBinStride, 0.0f);
    std::fill_n (sumIm, kBinStride, 0.0f);

    int histIdx = m_tailFftHistHead;
    for (int p = 0; p < numP; ++p)
    {
        const size_t xOff = static_cast<size_t> (histIdx) * static_cast<size_t> (kBinStride);
        const size_t hOff = static_cast<size_t> (p) * static_cast<size_t> (kBinStride);
        accumulateComplexSoA (m_tailHistReL.data() + xOff, m_tailHistImL.data() + xOff,
                              m_tailSpecReL.data() + hOff, m_tailSpecImL.data() + hOff,
                              sumRe, sumIm, kBinStride);
        if (--histIdx < 0)
            histIdx = numP - 1;
    }

    m_realFft.inverse (sumRe, sumIm, timeOut);
    for (int k = 0; k < kPartitionSize; ++k)
    {
        m_currentTailBlockL[static_cast<size_t> (k)] = timeOut[k] + m_overlapL[static_cast<size_t> (k)];
        m_overlapL[static_cast<size_t> (k)] = timeOut[k + kPartitionSize];
    }

    // Channel R
    m_realFft.forward (m_blockInR.data(), kPartitionSize, m_tailHistReR.data() + headOff, m_tailHistImR.data() + headOff);
    std::fill_n (sumRe, kBinStride, 0.0f);
    std::fill_n (sumIm, kBinStride, 0.0f);

    histIdx = m_tailFftHistHead;
    for (int p = 0; p < numP; ++p)
    {
        const size_t xOff = static_cast<size_t> (histIdx) * static_cast<size_t> (kBinStride);
        const size_t hOff = static_cast<size_t> (p) * static_cast<size_t> (kBinStride);
        accumulateComplexSoA (m_tailHistReR.data() + xOff, m_tailHistImR.data() + xOff,
                              m_tailSpecReR.data() + hOff, m_tailSpecImR.data() + hOff,
                              sumRe, sumIm, kBinStride);
        if (--histIdx < 0)
            histIdx = numP - 1;
    }

    m_realFft.inverse (sumRe, sumIm, timeOut);
    for (int k = 0; k < kPartitionSize; ++k)
    {
        m_currentTailBlockR[static_cast<size_t> (k)] = timeOut[k] + m_overlapR[static_cast<size_t> (k)];
        m_overlapR[static_cast<size_t> (k)] = timeOut[k + kPartitionSize];
    }

    if (++m_tailFftHistHead == numP)
        m_tailFftHistHead = 0;
}

namespace
{
/** The corner of the TONE filter of classic wavetable synth (measured with an impulse of exponentially decaying noise: first order filters, fitted to the transfer function of the wet signal): TONE < 0 a low pass,
    TONE > 0 a high pass, log10 (Hz) piecewise linear over the knob (-100 .. 100); 0 is off. */
double toneCorner (double toneKnob) noexcept
{
    static const double kKnob[] = { -100.0, -80.0, -70.0, -60.0, -40.0, -20.0, -10.0, 0.0, 20.0, 40.0, 60.0, 80.0, 90.0, 95.0, 100.0 };
    static const double kLog[]  = {   1.497,  2.374,  2.70, 3.019, 3.613, 4.178, 4.471, 5.0, 1.50, 2.305, 2.797, 3.508, 3.846, 4.123, 4.561 };
    const double t = std::max (-100.0, std::min (100.0, toneKnob));
    if (t > 0.0)
    {
        // the high pass starts at 5 Hz (log10 0.7) at the middle of the knob
        if (t < 20.0)
            return std::pow (10.0, 0.7 + (kLog[8] - 0.7) * t / 20.0);
        for (int i = 8; i < 14; ++i)
            if (t <= kKnob[i + 1])
                return std::pow (10.0, kLog[i] + (kLog[i + 1] - kLog[i]) * (t - kKnob[i]) / (kKnob[i + 1] - kKnob[i]));
        return std::pow (10.0, kLog[14]);
    }
    for (int i = 0; i < 7; ++i)
        if (t <= kKnob[i + 1])
            return std::pow (10.0, kLog[i] + (kLog[i + 1] - kLog[i]) * (t - kKnob[i]) / (kKnob[i + 1] - kKnob[i]));
    return std::pow (10.0, kLog[7]);
}
} // namespace

double Convolve::toneCornerHz (double toneKnob) noexcept { return toneCorner (toneKnob); }

void Convolve::process (float* l, float* r, int n) noexcept
{
    if (l == nullptr || r == nullptr || n <= 0)
        return;

    const float mix = std::clamp (params.mix, 0.0f, 1.0f);
    const float omMix = 1.0f - mix;
    const float clampedLevel = std::clamp (params.level, -60.0f, 24.0f);
    const float outGain = (clampedLevel == 0.0f) ? 1.0f : std::pow (10.0f, clampedLevel * 0.05f);
    const bool fullWetUnity = (mix == 1.0f && outGain == 1.0f);

    // Tone tilt / classic wavetable synth LP-HP filter parameters (cached across calls to avoid per-block pow/exp)
    const float tone = std::clamp (params.tone, -1.0f, 1.0f);
    const bool classicLaw = params.classicLaw;
    if (tone != 0.0f && (! m_toneCacheValid || m_cachedTone != tone || m_cachedSerumLaw != classicLaw))
    {
        if (classicLaw)
            m_cachedSerumAlpha = static_cast<float> (1.0 - std::exp (-kTwoPi * std::min (toneCorner (static_cast<double> (tone) * 100.0), 0.45 * m_sampleRate) / m_sampleRate));
        else
        {
            m_cachedLowGain = std::pow (10.0f, -tone * 0.3f);
            m_cachedHighGain = 1.0f / m_cachedLowGain;
        }
        m_cachedTone = tone;
        m_cachedSerumLaw = classicLaw;
        m_toneCacheValid = true;
    }
    const float lowGain = m_cachedLowGain;
    const float highGain = m_cachedHighGain;
    const float tiltAlpha = m_tiltAlpha;
    const float dampAlpha = m_cachedSerumAlpha;

    // Pre-delay in samples
    double preDelaySec = 0.0;
    if (params.bpm && params.tempoBpm > 10.0)
        preDelaySec = params.preDelayBeats * (60.0 / params.tempoBpm);
    else
        preDelaySec = static_cast<double> (params.preDelay);
    preDelaySec = std::clamp (preDelaySec, 0.0, 2.0);
    const int preDelaySamples = static_cast<int> (std::round (preDelaySec * m_sampleRate));
    const int preDelayCap = m_preDelayCapacity;
    const bool hasPreDelay = preDelaySamples > 0 && preDelayCap > 0;

    const int headStart = m_headStart;
    const int headCount = kPartitionSize - headStart;
    const float* const hRevL = m_headRevL.data() + headStart;
    const float* const hRevR = m_headRevR.data() + headStart;
    float* const histL = m_headHistoryL.data();
    float* const histR = m_headHistoryR.data();
    float* const blockInL = m_blockInL.data();
    float* const blockInR = m_blockInR.data();
    const float* const tailL = m_currentTailBlockL.data();
    const float* const tailR = m_currentTailBlockR.data();
    float* const preBufL = hasPreDelay ? m_preDelayBufL.data() : nullptr;
    float* const preBufR = hasPreDelay ? m_preDelayBufR.data() : nullptr;

    int headHistPos = m_headHistPos;
    int blockPos = m_blockPos;
    int preDelayWritePos = m_preDelayWritePos;
    float toneStateL = m_toneStateL;
    float toneStateR = m_toneStateR;
    const bool hasTail = m_hasTail;
    int xfadeRemaining = m_xfadeRemaining;
    const float xfadeFromL = m_xfadeFromL;
    const float xfadeFromR = m_xfadeFromR;
    float lastWetL = m_lastWetL;
    float lastWetR = m_lastWetR;

    for (int i = 0; i < n; ++i)
    {
        const float inL = sanitize (l[i]);
        const float inR = sanitize (r[i]);

        // Push input into duplicate ring buffer for branchless contiguous access
        histL[headHistPos] = inL;
        histL[headHistPos + kPartitionSize] = inL;
        histR[headHistPos] = inR;
        histR[headHistPos + kPartitionSize] = inR;

        // Forward sequential Head FIR convolution (SIMD dot product over non-zero tail of reversed head)
        float headOutL = 0.0f;
        float headOutR = 0.0f;
        if (headCount > 0)
        {
            const float* const pL = histL + (headHistPos + 1 + headStart);
            const float* const pR = histR + (headHistPos + 1 + headStart);
            headOutL = dotProduct (hRevL, pL, headCount);
            headOutR = dotProduct (hRevR, pR, headCount);
        }

        headHistPos = (headHistPos + 1) & (kPartitionSize - 1);

        // Add tail block output (skipped when IR fits inside head partition)
        float wetL = headOutL;
        float wetR = headOutR;
        if (hasTail)
        {
            wetL += tailL[blockPos];
            wetR += tailR[blockPos];

            blockInL[blockPos] = inL;
            blockInR[blockPos] = inR;
            ++blockPos;

            if (blockPos == kPartitionSize)
            {
                computeTailFftBlock();
                blockPos = 0;
            }
        }

        // Apply Tone (1-pole spectral tilt; the classic wavetable synth law: a 1-pole low / high pass)
        if (tone != 0.0f)
        {
            if (classicLaw)
            {
                toneStateL = sanitize (toneStateL + dampAlpha * (wetL - toneStateL));
                toneStateR = sanitize (toneStateR + dampAlpha * (wetR - toneStateR));
                if (tone < 0.0f)
                {
                    wetL = toneStateL;
                    wetR = toneStateR;
                }
                else
                {
                    wetL -= toneStateL;
                    wetR -= toneStateR;
                }
            }
            else
            {
                toneStateL = sanitize (toneStateL + tiltAlpha * (wetL - toneStateL));
                toneStateR = sanitize (toneStateR + tiltAlpha * (wetR - toneStateR));
                const float highL = wetL - toneStateL;
                const float highR = wetR - toneStateR;
                wetL = toneStateL * lowGain + highL * highGain;
                wetR = toneStateR * lowGain + highR * highGain;
            }
        }

        // Apply Pre-Delay (branchless wrap, no integer division)
        if (hasPreDelay)
        {
            int readPos = preDelayWritePos - preDelaySamples;
            if (readPos < 0) readPos += preDelayCap;
            const float delayedL = preBufL[readPos];
            const float delayedR = preBufR[readPos];
            preBufL[preDelayWritePos] = wetL;
            preBufR[preDelayWritePos] = wetR;
            if (++preDelayWritePos == preDelayCap)
                preDelayWritePos = 0;
            wetL = delayedL;
            wetR = delayedR;
        }

        if (xfadeRemaining > 0)
        {
            const float alpha = 1.0f - static_cast<float> (xfadeRemaining) / static_cast<float> (kIrCrossfadeSamples);
            wetL = xfadeFromL + alpha * (wetL - xfadeFromL);
            wetR = xfadeFromR + alpha * (wetR - xfadeFromR);
            --xfadeRemaining;
        }
        lastWetL = wetL;
        lastWetR = wetR;

        // Wet/Dry mix and output level
        if (fullWetUnity)
        {
            l[i] = sanitize (wetL);
            r[i] = sanitize (wetR);
        }
        else
        {
            l[i] = sanitize ((omMix * inL + mix * wetL) * outGain);
            r[i] = sanitize ((omMix * inR + mix * wetR) * outGain);
        }
    }

    m_headHistPos = headHistPos;
    m_blockPos = blockPos;
    m_preDelayWritePos = preDelayWritePos;
    m_toneStateL = toneStateL;
    m_toneStateR = toneStateR;
    m_xfadeRemaining = xfadeRemaining;
    m_lastWetL = lastWetL;
    m_lastWetR = lastWetR;
    m_hasProcessed = true;
}
} // namespace synthyboy::fx
