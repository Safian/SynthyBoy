// SynthyBoy - wavetable-edit: resampling of one cycle to a wavetable frame.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/wavetable_edit.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace synthyboy::wtedit
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr size_t kBins = kWaveformSize / 2;         // harmonics 0 .. 1023
constexpr size_t kBlock = kWaveformSize - kBins + 1; // input samples per transform: block + bins - 1 = one FFT, so the circular convolution does not wrap
} // namespace

// The Fourier method: the cycle's own harmonics 0 .. 1023 are measured and written into a 2048 sample frame, so it is periodic and nothing folds back.
// The cycle may have any length, hence a chirp-z transform (nk = (n^2 + k^2 - (k - n)^2) / 2) in blocks of kBlock samples: fixed memory, no allocation.
void resampleCycle(const float* in, size_t inLength, float* out) noexcept
{
    if (in == nullptr || out == nullptr || inLength == 0)
        return;

    if (inLength == kWaveformSize)
    {
        std::memmove(out, in, kWaveformSize * sizeof(float));
        return;
    }

    // chirp[m] = exp(-i pi m^2 / N); m^2 is reduced as an integer, so the angle stays exact
    float chirpRe[kBlock], chirpIm[kBlock];
    const uint64_t turn = 2u * static_cast<uint64_t>(inLength);
    for (size_t m = 0; m < kBlock; ++m)
    {
        const double angle = -kPi * static_cast<double>((static_cast<uint64_t>(m) * m) % turn) / static_cast<double>(inLength);
        chirpRe[m] = static_cast<float>(std::cos(angle));
        chirpIm[m] = static_cast<float>(std::sin(angle));
    }

    // spectrum of the conjugate chirp over k - n = -(kBlock - 1) .. kBins - 1
    float kernelRe[kWaveformSize], kernelIm[kWaveformSize];
    for (size_t m = 0; m < kBlock; ++m)
    {
        const size_t negative = (kWaveformSize - m) % kWaveformSize;
        kernelRe[negative] = chirpRe[m];
        kernelIm[negative] = -chirpIm[m];
        if (m < kBins)
        {
            kernelRe[m] = chirpRe[m];
            kernelIm[m] = -chirpIm[m];
        }
    }
    Radix2Fft::forward(kernelRe, kernelIm, kWaveformSize);

    double sumRe[kBins] {}, sumIm[kBins] {};
    float re[kWaveformSize], im[kWaveformSize];
    for (size_t start = 0; start < inLength; start += kBlock)
    {
        const size_t count = std::min(kBlock, inLength - start);
        for (size_t n = 0; n < count; ++n)
        {
            re[n] = in[start + n] * chirpRe[n];
            im[n] = in[start + n] * chirpIm[n];
        }
        std::fill(re + count, re + kWaveformSize, 0.0f);
        std::fill(im + count, im + kWaveformSize, 0.0f);
        Radix2Fft::forward(re, im, kWaveformSize);
        for (size_t i = 0; i < kWaveformSize; ++i)
        {
            const float r = re[i] * kernelRe[i] - im[i] * kernelIm[i];
            im[i] = re[i] * kernelIm[i] + im[i] * kernelRe[i];
            re[i] = r;
        }
        Radix2Fft::inverse(re, im, kWaveformSize);

        // the block starts at `start`: harmonic k is turned by exp(-2 pi i k start / N)
        const double step = -2.0 * kPi * static_cast<double>(start) / static_cast<double>(inLength);
        const double stepRe = std::cos(step), stepIm = std::sin(step);
        double turnRe = 1.0, turnIm = 0.0;
        for (size_t k = 0; k < kBins; ++k)
        {
            const double r = static_cast<double>(re[k]) * chirpRe[k] - static_cast<double>(im[k]) * chirpIm[k];
            const double i = static_cast<double>(re[k]) * chirpIm[k] + static_cast<double>(im[k]) * chirpRe[k];
            sumRe[k] += r * turnRe - i * turnIm;
            sumIm[k] += r * turnIm + i * turnRe;
            const double nextRe = turnRe * stepRe - turnIm * stepIm;
            turnIm = turnRe * stepIm + turnIm * stepRe;
            turnRe = nextRe;
        }
    }

    // a short cycle has harmonics up to N / 2 only; an even one holds its top harmonic in one bin, which is shared between the two sides
    std::fill(re, re + kWaveformSize, 0.0f);
    std::fill(im, im + kWaveformSize, 0.0f);
    const double scale = static_cast<double>(kWaveformSize) / static_cast<double>(inLength);
    re[0] = static_cast<float>(sumRe[0] * scale);
    for (size_t k = 1; k < kBins && 2 * k <= inLength; ++k)
    {
        const double gain = 2 * k == inLength ? 0.5 * scale : scale;
        re[k] = re[kWaveformSize - k] = static_cast<float>(sumRe[k] * gain);
        im[k] = static_cast<float>(sumIm[k] * gain);
        im[kWaveformSize - k] = -im[k];
    }
    Radix2Fft::inverse(re, im, kWaveformSize);
    std::memcpy(out, re, kWaveformSize * sizeof(float));
}
} // namespace synthyboy::wtedit
