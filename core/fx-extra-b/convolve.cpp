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

/** Linear interpolation resampler of the source law (measured: the impulse extracted from the source convolution equals this resampling of the library file, not a windowed sinc one, to 0.05 dB over 25
    files and every Size): output sample i takes the input at (i - delay) * ratio, `delay` shifts the result later by that many output samples, outside the input the impulse is zero. */
void resampleLinear (const float* in, int inFrames, float* out, int outFrames, double ratio, double delay)
{
    if (in == nullptr || out == nullptr || inFrames <= 0 || outFrames <= 0)
        return;
    const auto at = [&] (int k) { return (k >= 0 && k < inFrames) ? static_cast<double> (in[k]) : 0.0; };
    for (int i = 0; i < outFrames; ++i)
    {
        const double p = (static_cast<double> (i) - delay) * ratio;
        const int k = static_cast<int> (std::floor (p));
        const double f = p - static_cast<double> (k);
        out[i] = static_cast<float> (at (k) * (1.0 - f) + at (k + 1) * f);
    }
}

} // namespace

void Convolve::StageState::clear()
{
    blockSize = 0;
    fftSize = 0;
    binStride = 0;
    numPartitions = 0;
    fdlHead = 0;
    specReL.clear();
    specImL.clear();
    specReR.clear();
    specImR.clear();
    fdlReL.clear();
    fdlImL.clear();
    fdlReR.clear();
    fdlImR.clear();
    overlapL.clear();
    overlapR.clear();
    for (int i = 0; i < 2; ++i)
    {
        inBufL[i].clear();
        inBufR[i].clear();
        outBufL[i].clear();
        outBufR[i].clear();
    }
    accumReL.clear();
    accumImL.clear();
    accumReR.clear();
    accumImR.clear();
}

void Convolve::StageState::resetState() noexcept
{
    std::fill (fdlReL.begin(), fdlReL.end(), 0.0f);
    std::fill (fdlImL.begin(), fdlImL.end(), 0.0f);
    std::fill (fdlReR.begin(), fdlReR.end(), 0.0f);
    std::fill (fdlImR.begin(), fdlImR.end(), 0.0f);
    std::fill (overlapL.begin(), overlapL.end(), 0.0f);
    std::fill (overlapR.begin(), overlapR.end(), 0.0f);
    for (int i = 0; i < 2; ++i)
    {
        std::fill (inBufL[i].begin(), inBufL[i].end(), 0.0f);
        std::fill (inBufR[i].begin(), inBufR[i].end(), 0.0f);
        std::fill (outBufL[i].begin(), outBufL[i].end(), 0.0f);
        std::fill (outBufR[i].begin(), outBufR[i].end(), 0.0f);
    }
    std::fill (accumReL.begin(), accumReL.end(), 0.0f);
    std::fill (accumImL.begin(), accumImL.end(), 0.0f);
    std::fill (accumReR.begin(), accumReR.end(), 0.0f);
    std::fill (accumImR.begin(), accumImR.end(), 0.0f);
    fdlHead = 0;
}

size_t Convolve::StageState::bytes() const noexcept
{
    const size_t floats = specReL.size() + specImL.size() + specReR.size() + specImR.size()
                        + fdlReL.size() + fdlImL.size() + fdlReR.size() + fdlImR.size()
                        + overlapL.size() + overlapR.size()
                        + inBufL[0].size() + inBufL[1].size() + inBufR[0].size() + inBufR[1].size()
                        + outBufL[0].size() + outBufL[1].size() + outBufR[0].size() + outBufR[1].size()
                        + accumReL.size() + accumImL.size() + accumReR.size() + accumImR.size();
    return floats * sizeof (float);
}

Convolve::Convolve()
{
    // Default to a unit impulse so processing without loadIr() acts as identity
    m_rawIr = { 1.0f };
    m_rawFrames = 1;
    m_rawChannels = 1;
    m_rawIrRate = 48000.0;

    prepare (48000.0, 512);
}

void Convolve::prepare (double sampleRate, int)
{
    m_sampleRate = std::clamp (sampleRate, 22050.0, 192000.0);

    m_realFft[0].init (kFftSize);
    m_scratchTime.assign (static_cast<size_t> (kFftSize), 0.0f);

    // Pre-allocate all real-time state buffers once so reset() never allocates
    m_headHistoryL.assign (static_cast<size_t> (kPartitionSize * 2), 0.0f);
    m_headHistoryR.assign (static_cast<size_t> (kPartitionSize * 2), 0.0f);
    m_blockInL.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_blockInR.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_currentTailBlockL.assign (static_cast<size_t> (kPartitionSize), 0.0f);
    m_currentTailBlockR.assign (static_cast<size_t> (kPartitionSize), 0.0f);

    // Pre-delay buffer (up to 2.5 seconds)
    m_preDelayCapacity = static_cast<int> (std::ceil ((kConvolveMaxPredelaySec + 0.01) * m_sampleRate));
    m_preDelayBufL.assign (static_cast<size_t> (m_preDelayCapacity), 0.0f);
    m_preDelayBufR.assign (static_cast<size_t> (m_preDelayCapacity), 0.0f);
    m_preDelayWritePos = 0;
    m_preDelayNow = m_preDelayNext = -1;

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
    m_tick = 0;

    std::fill (m_currentTailBlockL.begin(), m_currentTailBlockL.end(), 0.0f);
    std::fill (m_currentTailBlockR.begin(), m_currentTailBlockR.end(), 0.0f);

    for (auto& st : m_stages)
        st.resetState();

    std::fill (m_preDelayBufL.begin(), m_preDelayBufL.end(), 0.0f);
    std::fill (m_preDelayBufR.begin(), m_preDelayBufR.end(), 0.0f);
    m_preDelayWritePos = 0;
    m_preDelayNow = m_preDelayNext = -1;

    for (auto& channel : m_toneState)
        channel[0] = channel[1] = 0.0;

    m_hasProcessed = false;
    m_lastWetL = 0.0f;
    m_lastWetR = 0.0f;
    m_xfadeFromL = 0.0f;
    m_xfadeFromR = 0.0f;
    m_xfadeRemaining = 0;
}

size_t Convolve::memoryBytes() const noexcept
{
    size_t total = (m_rawIr.size() + m_headRevL.size() + m_headRevR.size()
                    + m_headHistoryL.size() + m_headHistoryR.size()
                    + m_blockInL.size() + m_blockInR.size()
                    + m_currentTailBlockL.size() + m_currentTailBlockR.size()
                    + m_scratchTime.size() + m_preDelayBufL.size() + m_preDelayBufR.size()) * sizeof (float);
    for (const auto& st : m_stages)
        total += st.bytes();
    return total;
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

/** Steps 0 .. 6 of the impulse: the stretched, shaped, gain scaled impulse (what the partitions are cut from). */
int Convolve::shapeIr (std::vector<float>& irL, std::vector<float>& irR) const
{
    // 1. Resample raw IR to engine sample rate and stretch/contract by params.size
    // the impulse of the source starts one sample (of the host) later than the resampled file (measured on the noise response of the source convolution)
    const double irDelay = (params.hostRate > 0.0 ? m_sampleRate / params.hostRate : 1.0);   // one sample of the host
    const float sizeParam = std::clamp (params.size, 0.1f, 10.0f);
    const double resampleRatio = (m_rawIrRate / m_sampleRate) / static_cast<double> (sizeParam);
    const int targetFrames = convolveTargetFrames (m_rawFrames, m_rawIrRate, m_sampleRate, params.size);

    irL.assign (static_cast<size_t> (targetFrames), 0.0f);
    irR.assign (static_cast<size_t> (targetFrames), 0.0f);

    if (m_rawChannels == 1)
    {
        resampleLinear (m_rawIr.data(), m_rawFrames, irL.data(), targetFrames, resampleRatio, irDelay);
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
        resampleLinear (srcL.data(), m_rawFrames, irL.data(), targetFrames, resampleRatio, irDelay);
        resampleLinear (srcR.data(), m_rawFrames, irR.data(), targetFrames, resampleRatio, irDelay);
    }

    // 2. Attack: a straight ramp (measured at 50 and 500 ms)
    if (params.attack > 0.0f)
    {
        const int attFrames = std::min (targetFrames, static_cast<int> (std::round (params.attack * m_sampleRate)));
        for (int i = 0; i < attFrames; ++i)
        {
            const float ramp = static_cast<float> (i) / static_cast<float> (attFrames);
            irL[static_cast<size_t> (i)] *= ramp;
            irR[static_cast<size_t> (i)] *= ramp;
        }
    }

    // 3. Decay shortening (exp (-6 t / decay), measured: 51.5 .. 52.3 dB per decay time at 0.178, 0.5 and 2 s)
    if (params.decay > 0.0f)
    {
        const double decayFactor = 6.0 / (static_cast<double> (params.decay) * m_sampleRate);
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

    // 4. Damping: a second order low pass (Butterworth) whose corner falls along the impulse, geometrically, from half the host rate to (1 - 0.99 damp) of that at the end
    //    (measured with white noise impulses of 1 and 3 s at ten knob values)
    if (params.damp > 0.0f)
    {
        const double nyquist = 0.5 * (params.hostRate > 0.0 ? static_cast<double> (params.hostRate) : m_sampleRate);
        const double fall = std::log (1.0 - 0.99 * static_cast<double> (std::clamp (params.damp, 0.0f, 1.0f))) / std::max (1, targetFrames);
        double state[2][2] = {}, a1 = 0.0, a2 = 0.0, a3 = 0.0;
        for (int i = 0; i < targetFrames; ++i)
        {
            if ((i & 31) == 0)
            {
                const double g = std::tan (0.5 * kTwoPi * std::min (nyquist * std::exp (fall * i), 0.49 * m_sampleRate) / m_sampleRate);
                a1 = 1.0 / (1.0 + g * (g + 1.4142135623730951));
                a2 = g * a1;
                a3 = g * a2;
            }
            const auto low = [&] (double* z, float x)
            {
                const double v3 = x - z[1], v1 = a1 * z[0] + a2 * v3, v2 = z[1] + a2 * z[0] + a3 * v3;
                z[0] = 2.0 * v1 - z[0];
                z[1] = 2.0 * v2 - z[1];
                return static_cast<float> (v2);
            };
            irL[static_cast<size_t> (i)] = low (state[0], irL[static_cast<size_t> (i)]);
            irR[static_cast<size_t> (i)] = low (state[1], irR[static_cast<size_t> (i)]);
        }
    }

    // 5. Minimum Phase conversion (phi MIN)
    if (params.minimumPhase)
    {
        // Preserve the short modern response. Pad long responses and classic IRs for the cepstrum.
        int minFftSize = 256;
        const int required = 2 * targetFrames;
        while (minFftSize < required)
            minFftSize <<= 1;
        Radix2FFT minFft (minFftSize);
        convertToMinimumPhase (irL, minFft);
        convertToMinimumPhase (irR, minFft);
    }

    // 6. IR Gain: the peak of the finished impulse over both channels, on the grid of the host rate. An impulse at twice the rate has twice the samples: hostRate / sampleRate keeps the gain.
    const int stride = params.hostRate > 0.0 ? std::max (1, static_cast<int> (std::lround (m_sampleRate / params.hostRate))) : 1;
    float peak = 0.0f;
    for (int i = 0; i < targetFrames; i += stride)
        peak = std::max ({ peak, std::fabs (irL[static_cast<size_t> (i)]), std::fabs (irR[static_cast<size_t> (i)]) });
    float irGainFactor = std::pow (10.0f, std::clamp (params.irGain, -40.0f, 24.0f) / 20.0f);
    if (peak > 1.0e-9f)
        irGainFactor /= peak;
    if (params.hostRate > 0.0)
        irGainFactor *= static_cast<float> (params.hostRate / m_sampleRate);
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
        m_plan = {};
        m_hasTail = false;
        for (auto& st : m_stages)
            st.clear();
        return;
    }

    std::vector<float> irL, irR;
    const int targetFrames = shapeIr (irL, irR);

    // 7. Partition into Head (first kPartitionSize samples, stored time-reversed) and non-uniform Tail stages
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

    m_plan = planFor (targetFrames);
    m_hasTail = (m_plan.n[0] > 0 || m_plan.n[1] > 0 || m_plan.n[2] > 0);
    int maxFftSize = kFftSize;

    for (int s = 0; s < 3; ++s)
    {
        StageState& st = m_stages[s];
        const int numP = m_plan.n[s];
        if (numP <= 0)
        {
            st.clear();
            continue;
        }

        const ConvStageSpec& spec = kConvStages[s];
        const int fftSize = spec.block * 2;
        const int bins = spec.block + 1;
        const int stride = (bins + 3) & ~3;
        maxFftSize = std::max (maxFftSize, fftSize);

        if (m_realFft[s].size() != fftSize)
            m_realFft[s].init (fftSize);

        st.blockSize = spec.block;
        st.fftSize = fftSize;
        st.binStride = stride;
        st.numPartitions = numP;
        st.fdlHead = 0;

        const size_t totalBins = static_cast<size_t> (numP) * static_cast<size_t> (stride);
        st.specReL.assign (totalBins, 0.0f);
        st.specImL.assign (totalBins, 0.0f);
        st.specReR.assign (totalBins, 0.0f);
        st.specImR.assign (totalBins, 0.0f);

        for (int p = 0; p < numP; ++p)
        {
            const int startFrame = spec.offset + p * spec.block;
            const int count = std::min (spec.block, targetFrames - startFrame);
            const size_t off = static_cast<size_t> (p) * static_cast<size_t> (stride);
            m_realFft[s].forward (irL.data() + startFrame, count, st.specReL.data() + off, st.specImL.data() + off);
            m_realFft[s].forward (irR.data() + startFrame, count, st.specReR.data() + off, st.specImR.data() + off);
        }

        st.fdlReL.assign (totalBins, 0.0f);
        st.fdlImL.assign (totalBins, 0.0f);
        st.fdlReR.assign (totalBins, 0.0f);
        st.fdlImR.assign (totalBins, 0.0f);
        st.overlapL.assign (static_cast<size_t> (spec.block), 0.0f);
        st.overlapR.assign (static_cast<size_t> (spec.block), 0.0f);
        st.accumReL.assign (static_cast<size_t> (stride), 0.0f);
        st.accumImL.assign (static_cast<size_t> (stride), 0.0f);
        st.accumReR.assign (static_cast<size_t> (stride), 0.0f);
        st.accumImR.assign (static_cast<size_t> (stride), 0.0f);

        for (int b = 0; b < 2; ++b)
        {
            if (s > 0)
            {
                st.inBufL[b].assign (static_cast<size_t> (spec.block), 0.0f);
                st.inBufR[b].assign (static_cast<size_t> (spec.block), 0.0f);
                st.outBufL[b].assign (static_cast<size_t> (spec.block), 0.0f);
                st.outBufR[b].assign (static_cast<size_t> (spec.block), 0.0f);
            }
            else
            {
                st.inBufL[b].clear();
                st.inBufR[b].clear();
                st.outBufL[b].clear();
                st.outBufR[b].clear();
            }
        }
    }

    m_scratchTime.assign (static_cast<size_t> (maxFftSize), 0.0f);
}

void Convolve::accumulateStageRange (int stageIdx, int channel, int pStart, int pEnd) noexcept
{
    StageState& st = m_stages[stageIdx];
    const int numP = st.numPartitions;
    const int stride = st.binStride;
    const float* const fdlRe = (channel == 0 ? st.fdlReL : st.fdlReR).data();
    const float* const fdlIm = (channel == 0 ? st.fdlImL : st.fdlImR).data();
    const float* const specRe = (channel == 0 ? st.specReL : st.specReR).data();
    const float* const specIm = (channel == 0 ? st.specImL : st.specImR).data();
    float* const sumRe = (channel == 0 ? st.accumReL : st.accumReR).data();
    float* const sumIm = (channel == 0 ? st.accumImL : st.accumImR).data();

    int histIdx = st.fdlHead - pStart;
    if (histIdx < 0)
        histIdx += numP;

    for (int p = pStart; p < pEnd; ++p)
    {
        const size_t xOff = static_cast<size_t> (histIdx) * static_cast<size_t> (stride);
        const size_t hOff = static_cast<size_t> (p) * static_cast<size_t> (stride);
        accumulateComplexSoA (fdlRe + xOff, fdlIm + xOff, specRe + hOff, specIm + hOff, sumRe, sumIm, stride);
        if (--histIdx < 0)
            histIdx = numP - 1;
    }
}

void Convolve::finishStageChannel (int stageIdx, int channel, float* outBlock) noexcept
{
    StageState& st = m_stages[stageIdx];
    const int B = st.blockSize;
    const float* const sumRe = (channel == 0 ? st.accumReL : st.accumReR).data();
    const float* const sumIm = (channel == 0 ? st.accumImL : st.accumImR).data();
    float* const overlap = (channel == 0 ? st.overlapL : st.overlapR).data();
    float* const timeOut = m_scratchTime.data();

    m_realFft[stageIdx].inverse (sumRe, sumIm, timeOut);
    int k = 0;
#if SB_CONVOLVE_NEON
    for (; k + 4 <= B; k += 4)
        vst1q_f32 (outBlock + k, vaddq_f32 (vld1q_f32 (timeOut + k), vld1q_f32 (overlap + k)));
#endif
    for (; k < B; ++k)
        outBlock[k] = timeOut[k] + overlap[k];
    std::memcpy (overlap, timeOut + B, static_cast<size_t> (B) * sizeof (float));
}

void Convolve::advanceTailTick() noexcept
{
    if (! m_hasTail)
        return;

    const uint64_t t = m_tick;

    // Copy completed 128-sample tick input into active higher-stage collection buffers
    for (int s = 1; s < 3; ++s)
    {
        StageState& st = m_stages[s];
        if (st.numPartitions <= 0)
            continue;
        const int ticks = kConvStages[s].ticks;
        const int shift = (s == 1) ? 3 : 6;
        const int slot = static_cast<int> ((t >> shift) & 1u);
        const size_t off = static_cast<size_t> (t & static_cast<uint64_t> (ticks - 1)) * static_cast<size_t> (kPartitionSize);
        std::memcpy (st.inBufL[slot].data() + off, m_blockInL.data(), static_cast<size_t> (kPartitionSize) * sizeof (float));
        std::memcpy (st.inBufR[slot].data() + off, m_blockInR.data(), static_cast<size_t> (kPartitionSize) * sizeof (float));
    }

    // Stage 0 (B=128, ticks=1, offset=128): synchronous per-tick convolution
    {
        StageState& st0 = m_stages[0];
        if (st0.numPartitions > 0)
        {
            const size_t headOff = static_cast<size_t> (st0.fdlHead) * static_cast<size_t> (st0.binStride);
            m_realFft[0].forward (m_blockInL.data(), kPartitionSize, st0.fdlReL.data() + headOff, st0.fdlImL.data() + headOff);
            std::fill (st0.accumReL.begin(), st0.accumReL.end(), 0.0f);
            std::fill (st0.accumImL.begin(), st0.accumImL.end(), 0.0f);
            accumulateStageRange (0, 0, 0, st0.numPartitions);
            finishStageChannel (0, 0, m_currentTailBlockL.data());

            m_realFft[0].forward (m_blockInR.data(), kPartitionSize, st0.fdlReR.data() + headOff, st0.fdlImR.data() + headOff);
            std::fill (st0.accumReR.begin(), st0.accumReR.end(), 0.0f);
            std::fill (st0.accumImR.begin(), st0.accumImR.end(), 0.0f);
            accumulateStageRange (0, 1, 0, st0.numPartitions);
            finishStageChannel (0, 1, m_currentTailBlockR.data());

            if (++st0.fdlHead == st0.numPartitions)
                st0.fdlHead = 0;
        }
        else
        {
            std::fill (m_currentTailBlockL.begin(), m_currentTailBlockL.end(), 0.0f);
            std::fill (m_currentTailBlockR.begin(), m_currentTailBlockR.end(), 0.0f);
        }
    }

    // Stage 1 (B=1024, ticks=8, stagger=4, offset=3072): FFT on r=0, MACs spread across r=1..6, IFFT on r=7
    {
        StageState& st1 = m_stages[1];
        if (st1.numPartitions > 0 && t >= 12u)
        {
            const uint64_t shifted = t - 4u;
            const int r = static_cast<int> (shifted & 7u);
            const int inSlot = static_cast<int> (((shifted >> 3) - 1u) & 1u);
            const int outSlot = inSlot ^ 1;
            const int numP = st1.numPartitions;
            if (r == 0)
            {
                const size_t headOff = static_cast<size_t> (st1.fdlHead) * static_cast<size_t> (st1.binStride);
                m_realFft[1].forward (st1.inBufL[inSlot].data(), st1.blockSize, st1.fdlReL.data() + headOff, st1.fdlImL.data() + headOff);
                m_realFft[1].forward (st1.inBufR[inSlot].data(), st1.blockSize, st1.fdlReR.data() + headOff, st1.fdlImR.data() + headOff);
            }
            else if (r <= 6)
            {
                if (r == 1)
                {
                    std::fill (st1.accumReL.begin(), st1.accumReL.end(), 0.0f);
                    std::fill (st1.accumImL.begin(), st1.accumImL.end(), 0.0f);
                    std::fill (st1.accumReR.begin(), st1.accumReR.end(), 0.0f);
                    std::fill (st1.accumImR.begin(), st1.accumImR.end(), 0.0f);
                }
                const int idx = r - 1;
                const int pStart = (idx * numP) / 6;
                const int pEnd = ((idx + 1) * numP) / 6;
                if (pStart < pEnd)
                {
                    accumulateStageRange (1, 0, pStart, pEnd);
                    accumulateStageRange (1, 1, pStart, pEnd);
                }
            }
            else
            {
                finishStageChannel (1, 0, st1.outBufL[outSlot].data());
                finishStageChannel (1, 1, st1.outBufR[outSlot].data());
                if (++st1.fdlHead == numP)
                    st1.fdlHead = 0;
            }
        }
    }

    // Stage 2 (B=8192, ticks=64, stagger=1, offset=24576): split L/R transforms onto separate ticks so at most one 16384-pt FFT runs per tick
    {
        StageState& st2 = m_stages[2];
        if (st2.numPartitions > 0 && t >= 65u)
        {
            const uint64_t shifted = t - 1u;
            const int r = static_cast<int> (shifted & 63u);
            const int inSlot = static_cast<int> (((shifted >> 6) - 1u) & 1u);
            const int outSlot = inSlot ^ 1;
            const int numP = st2.numPartitions;
            if (r == 0)
            {
                const size_t headOff = static_cast<size_t> (st2.fdlHead) * static_cast<size_t> (st2.binStride);
                m_realFft[2].forward (st2.inBufL[inSlot].data(), st2.blockSize, st2.fdlReL.data() + headOff, st2.fdlImL.data() + headOff);
            }
            else if (r == 1)
            {
                const size_t headOff = static_cast<size_t> (st2.fdlHead) * static_cast<size_t> (st2.binStride);
                m_realFft[2].forward (st2.inBufR[inSlot].data(), st2.blockSize, st2.fdlReR.data() + headOff, st2.fdlImR.data() + headOff);
            }
            else if (r <= 61)
            {
                if (r == 2)
                {
                    std::fill (st2.accumReL.begin(), st2.accumReL.end(), 0.0f);
                    std::fill (st2.accumImL.begin(), st2.accumImL.end(), 0.0f);
                    std::fill (st2.accumReR.begin(), st2.accumReR.end(), 0.0f);
                    std::fill (st2.accumImR.begin(), st2.accumImR.end(), 0.0f);
                }
                const int idx = r - 2;
                const int pStart = (idx * numP) / 60;
                const int pEnd = ((idx + 1) * numP) / 60;
                if (pStart < pEnd)
                {
                    accumulateStageRange (2, 0, pStart, pEnd);
                    accumulateStageRange (2, 1, pStart, pEnd);
                }
            }
            else if (r == 62)
                finishStageChannel (2, 0, st2.outBufL[outSlot].data());
            else
            {
                finishStageChannel (2, 1, st2.outBufR[outSlot].data());
                if (++st2.fdlHead == numP)
                    st2.fdlHead = 0;
            }
        }
    }

    // Fold Stage 1 & Stage 2 128-sample slices for the upcoming tick into m_currentTailBlockL/R
    const uint64_t tNext = ++m_tick;
    float* const dstL = m_currentTailBlockL.data();
    float* const dstR = m_currentTailBlockR.data();
    for (int s = 1; s < 3; ++s)
    {
        const StageState& st = m_stages[s];
        if (st.numPartitions <= 0)
            continue;
        const int ticks = kConvStages[s].ticks;
        const int shift = (s == 1) ? 3 : 6;
        const int slot = static_cast<int> ((tNext >> shift) & 1u);
        const size_t off = static_cast<size_t> (tNext & static_cast<uint64_t> (ticks - 1)) * static_cast<size_t> (kPartitionSize);
        const float* const srcL = st.outBufL[slot].data() + off;
        const float* const srcR = st.outBufR[slot].data() + off;
        int k = 0;
#if SB_CONVOLVE_NEON
        for (; k + 4 <= kPartitionSize; k += 4)
        {
            vst1q_f32 (dstL + k, vaddq_f32 (vld1q_f32 (dstL + k), vld1q_f32 (srcL + k)));
            vst1q_f32 (dstR + k, vaddq_f32 (vld1q_f32 (dstR + k), vld1q_f32 (srcR + k)));
        }
#endif
        for (; k < kPartitionSize; ++k)
        {
            dstL[k] += srcL[k];
            dstR[k] += srcR[k];
        }
    }
}

/** 40 Hz .. 18 kHz along the knob; the bandwidth falls from 13.65 octaves at the middle to 1.33 at both ends (measured at 25 knob values, 28 Hz .. 22.5 kHz, within 0.1 dB). */
Convolve::ToneFilter Convolve::toneFilter (double tone, double sampleRate) noexcept
{
    tone = std::clamp (tone, -1.0, 1.0);
    const double hz = 40.0 * std::pow (450.0, 0.5 * (tone + 1.0)), octaves = 13.65 - 12.32 * std::fabs (tone);
    const double w = kTwoPi * std::min (hz, 0.49 * sampleRate) / sampleRate, alpha = std::sin (w) * std::sinh (0.34657359027997264 * octaves), scale = 1.0 / (1.0 + alpha);
    return { alpha * scale, -2.0 * std::cos (w) * scale, (1.0 - alpha) * scale };
}

void Convolve::process (float* l, float* r, int n) noexcept
{
    if (l == nullptr || r == nullptr || n <= 0)
        return;

    const float mix = std::clamp (params.mix, 0.0f, 1.0f);
    const float omMix = 1.0f - mix;
    const float clampedLevel = std::clamp (params.level, -60.0f, 24.0f);
    const float outGain = (clampedLevel == 0.0f) ? 1.0f : std::pow (10.0f, clampedLevel * 0.05f);
    const bool fullWetUnity = (mix == 1.0f && outGain == 1.0f);

    // Tone: a band pass, off at the middle of the knob
    const float tone = std::clamp (params.tone, -1.0f, 1.0f);
    if (tone != 0.0f && (! m_toneCacheValid || m_cachedTone != tone))
    {
        m_tone = toneFilter (static_cast<double> (tone), m_sampleRate);
        m_cachedTone = tone;
        m_toneCacheValid = true;
    }

    // Pre-delay in samples
    double preDelaySec = 0.0;
    if (params.bpm && params.tempoBpm > 10.0)
        preDelaySec = params.preDelayBeats * (60.0 / params.tempoBpm);
    else
        preDelaySec = static_cast<double> (params.preDelay);
    preDelaySec = std::clamp (preDelaySec, 0.0, kConvolveMaxPredelaySec);
    const int preDelaySamples = static_cast<int> (std::round (preDelaySec * m_sampleRate));
    const int preDelayCap = m_preDelayCapacity;
    if (m_preDelayNow < 0)   // the line is new and its silence is real
    {
        m_preDelayNow = m_preDelayNext = preDelaySamples;
        m_preDelayHeld = preDelayCap;
    }
    const float preFadeStep = 1.0f / (0.030f * static_cast<float> (m_sampleRate));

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
    float* const preBufL = m_preDelayBufL.data();
    float* const preBufR = m_preDelayBufR.data();

    int headHistPos = m_headHistPos;
    int blockPos = m_blockPos;
    int preDelayWritePos = m_preDelayWritePos;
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
                advanceTailTick();
                blockPos = 0;
            }
        }

        if (tone != 0.0f)
        {
            const auto band = [this] (double (&z)[2], float x) noexcept
            {
                const double in = m_tone.b * static_cast<double> (sanitize (x)), y = in + z[0];
                z[0] = z[1] - m_tone.a1 * y;
                z[1] = -in - m_tone.a2 * y;
                return static_cast<float> (y);
            };
            wetL = band (m_toneState[0], wetL);
            wetR = band (m_toneState[1], wetR);
        }

        // The pre-delay: a moved one fades from the old place of the line to the new one, as soon as the line has recorded that
        if (m_preDelayNext != m_preDelayNow)
        {
            m_preDelayFade += preFadeStep;
            if (m_preDelayFade >= 1.0f)
                m_preDelayNow = m_preDelayNext;
        }
        else if (m_preDelayNow != preDelaySamples && m_preDelayHeld >= preDelaySamples)
        {
            m_preDelayNext = preDelaySamples;
            m_preDelayFade = 0.0f;
        }
        if (preDelayCap > 0 && (m_preDelayNow > 0 || m_preDelayNext > 0 || preDelaySamples > 0))
        {
            preBufL[preDelayWritePos] = wetL;
            preBufR[preDelayWritePos] = wetR;
            m_preDelayHeld = std::min (m_preDelayHeld + 1, preDelayCap);
            const auto tap = [&] (const float* buf, int delay) noexcept
            {
                const int readPos = preDelayWritePos - delay;
                return buf[readPos < 0 ? readPos + preDelayCap : readPos];
            };
            wetL = tap (preBufL, m_preDelayNow);
            wetR = tap (preBufR, m_preDelayNow);
            if (m_preDelayNext != m_preDelayNow)
            {
                const float s = m_preDelayFade * m_preDelayFade * (3.0f - 2.0f * m_preDelayFade);
                wetL += s * (tap (preBufL, m_preDelayNext) - wetL);
                wetR += s * (tap (preBufR, m_preDelayNext) - wetR);
            }
            if (++preDelayWritePos == preDelayCap)
                preDelayWritePos = 0;
        }
        else
            m_preDelayHeld = 0;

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
    m_xfadeRemaining = xfadeRemaining;
    m_lastWetL = lastWetL;
    m_lastWetR = lastWetR;
    for (auto& channel : m_toneState)
        for (double& z : channel)
            if (std::fabs (z) < 1.0e-20) z = 0.0;
    m_hasProcessed = true;
}
} // namespace synthyboy::fx
