// SynthyBoy - oscillator transfer curves used for imported wavetable patches.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace synthyboy::synth
{
inline float tubeDrive (float amount) noexcept { return 0.989f * amount; }
inline float tubeTransfer (float x, float amount) noexcept
{
    const float drive = tubeDrive (amount);
    return x / (1.0f - drive * (1.0f - std::fabs (x)));
}

inline float softSatTransfer (float x, float amount) noexcept
{
    if (!std::isfinite (x) || !std::isfinite (amount))
        return 0.0f;

    const float gain = 1.0f + 16.0f * amount * amount;
    const float v = std::fabs (x) * gain;
    float out = v;
    if (v >= 1.5f)
        out = 1.0f;
    else if (v > 0.5f)
    {
        const float u = v - 0.5f;
        out = 0.5f + u - 0.5f * u * u;
    }
    return x < 0.0f ? -out : out;
}

/** The Soft Clip warp of the source: one static curve F of the scaled input u = x (1 + 3 amount^3) (measured at nine amounts, the curves agree within 0.008), odd, tabulated at steps of 0.02
    up to u = 3.82 and flat beyond; it passes 0.834 at u = 1 and keeps rising slowly (1.003 at 1.5, 1.22 at 3), so it exceeds 1. */
inline float softClipTransfer (float x, float amount) noexcept
{
    if (!std::isfinite (x) || !std::isfinite (amount))
        return 0.0f;

    static constexpr int kCount = 192;
    static constexpr float kStep = 0.02f;
    static constexpr uint16_t table[kCount] = {
#include "warp_softclip_transfer.inc"
    };
    const float u = std::min (std::fabs (x) * (1.0f + 3.0f * amount * amount * amount), (kCount - 1) * kStep);
    const float pos = u * (1.0f / kStep);
    const int i = std::min (static_cast<int> (pos), kCount - 2);
    const float lo = static_cast<float> (table[i]), hi = static_cast<float> (table[i + 1]);
    const float out = (lo + (hi - lo) * (pos - static_cast<float> (i))) * (1.0f / 32767.0f);
    return x < 0.0f ? -out : out;
}

/** The Diode 2 warp of the source: one static curve F of the scaled input u = x (1 + 19 amount) (the input gain is linear in the amount, measured at six amounts), tabulated at
    steps of 0.02 over +-2.6 and flat beyond (the output is the constant 0.5700 above and -0.6760 below; between 1.4 and 2.3 the curve falls from its peak 0.916 and jumps to the plateau). */
inline float diode2Transfer (float x, float amount) noexcept
{
    if (!std::isfinite (x) || !std::isfinite (amount))
        return 0.0f;

    static constexpr int kCount = 261;
    static constexpr float kStep = 0.02f, kLimit = 2.6f;
    static constexpr float table[kCount] = {
#include "warp_diode2_transfer.inc"
    };
    const float u = std::clamp (x * (1.0f + 19.0f * std::clamp (amount, 0.0f, 1.0f)), -kLimit, kLimit);
    const float pos = (u + kLimit) * (1.0f / kStep);
    const int i = std::min (static_cast<int> (pos), kCount - 2);
    return table[i] + (table[i + 1] - table[i]) * (pos - static_cast<float> (i));
}

/** The Diode 1 warp of the source: an odd curve of the input magnitude and the amount, measured on 33 amounts (steps of 1/32) at input magnitudes (j / 128)^2, interpolated bilinearly
    (the small-signal gain is 1 + 152 amount up to the amount 0.125, 20 .. 97 above it; the output saturates near 0.90 .. 0.98 of full scale). */
inline float diode1Transfer (float x, float amount) noexcept
{
    if (!std::isfinite (x) || !std::isfinite (amount))
        return 0.0f;

    static constexpr int kRows = 33, kCols = 129;
    static constexpr int16_t table[kRows][kCols] = {
#include "warp_diode1_transfer.inc"
    };
    const float input = std::sqrt (std::min (std::fabs (x), 1.0f)) * (kCols - 1);
    const float setting = std::clamp (amount, 0.0f, 1.0f) * (kRows - 1);
    const int col = std::min (static_cast<int> (input), kCols - 2);
    const int row = std::min (static_cast<int> (setting), kRows - 2);
    const float partial = input - static_cast<float> (col);
    const auto at = [col, partial] (int r) noexcept
    {
        return table[r][col] + (table[r][col + 1] - table[r][col]) * partial;
    };
    const float low = at (row), high = at (row + 1), part = setting - static_cast<float> (row);
    float out = low + (high - low) * part;
    if (const float beyond = std::fabs (x) - 1.0f; beyond > 0.0f) // past full scale (the spectral oscillator gets there) the curve goes on with its last slope: at the amount 0 it stays a line
    {
        const float a0 = static_cast<float> (table[row][kCols - 1] - table[row][kCols - 9]), a1 = static_cast<float> (table[row + 1][kCols - 1] - table[row + 1][kCols - 9]);
        out += beyond * std::max (0.0f, a0 + (a1 - a0) * part) * (1.0f / (1.0f - 0.87890625f)); // the column kCols - 9 lies at (120 / 128)^2
    }
    return (x < 0.0f ? -1.0f : 1.0f) * out * (1.0f / 16384.0f);
}

inline float sineTransfer (float x, float amount) noexcept
{
    if (!std::isfinite (x) || !std::isfinite (amount))
        return 0.0f;

    // The transfer is odd. Bilinear interpolation covers the full input and amount ranges.
    static constexpr int kInputSteps = 256, kAmountSteps = 256;
    static constexpr int16_t table[kAmountSteps + 1][kInputSteps + 1] = {
#include "warp_sine_transfer.inc"
    };
    const float input = std::min (std::fabs (x), 1.0f) * kInputSteps;
    const float setting = std::clamp (amount, 0.0f, 1.0f) * kAmountSteps;
    const int col = std::min (static_cast<int> (input), kInputSteps - 1);
    const int row = std::min (static_cast<int> (setting), kAmountSteps - 1);
    const float partial = input - col;
    const auto at = [col, partial] (int r) noexcept
    {
        return table[r][col] + (table[r][col + 1] - table[r][col]) * partial;
    };
    const float low = at (row), high = at (row + 1);
    return (x < 0.0f ? -1.0f : 1.0f) * (low + (high - low) * (setting - row)) * (1.0f / 32767.0f);
}
/** The full scale of the measured curves below in units of the table sample. */
inline constexpr float kWarpUnit = 1.0091f;

inline float hardClipTransfer (float x, float a) noexcept
{
    return std::clamp (x * kWarpUnit * (1.0f + 4.0f * a * a * a), -1.0f, 1.0f) * (1.0f / kWarpUnit);
}

/** The folds: the gain 1 + 2130 a^3, then the wave turns back at 1 and at every further turn; each stretch from turn to turn is `ratio` times as long as the one before it. Returns the
    place between two turns, 0 .. 1, and the sign of the turn it comes from. */
inline float foldPlace (float u, float ratio, float invLogRatio, float& sign) noexcept
{
    const float k = (ratio - 1.0f) * 0.5f;                                  // the first stretch behind 1 is 2 ratio long
    const float r = 1.0f + (u - 1.0f) * k / ratio;                          // ratio^n at turn n
    const int n = static_cast<int> (std::log2 (r) * invLogRatio);
    const float start = std::pow (ratio, static_cast<float> (n));
    sign = (n & 1) != 0 ? -1.0f : 1.0f;
    return std::clamp ((r - start) / (start * (ratio - 1.0f)), 0.0f, 1.0f);
}

inline float foldGain (float a) noexcept
{
    return kWarpUnit * (1.0f + 2130.0f * a * a * a);
}

inline float linearFoldTransfer (float x, float a) noexcept
{
    const float u = std::fabs (x) * foldGain (a);
    if (u <= 1.0f)
        return std::copysign (u * (1.0f / kWarpUnit), x);
    float sign;
    const float t = foldPlace (u, 1.081f, 8.899361f, sign);
    return std::copysign (1.0f / kWarpUnit, x) * sign * (1.0f - 2.0f * t);
}

inline float sineFoldTransfer (float x, float a) noexcept
{
    const float u = std::fabs (x) * foldGain (a);
    if (u <= 1.0f)
        return std::copysign (u * (1.0f / kWarpUnit), x);
    float sign;
    const float t = foldPlace (u, 1.25f, 3.106284f, sign);
    return std::copysign (1.0f / kWarpUnit, x) * sign * std::cos (3.14159265f * t);
}

inline float zeroSquareTransfer (float x, float a) noexcept
{
    static constexpr float table[41] = {
#include "warp_zerosquare_transfer.inc"
    };
    if (x == 0.0f)
        return 0.0f;
    const float pos = std::min (a + std::fabs (x) * kWarpUnit, 1.9999f) * 20.0f;
    const int i = static_cast<int> (pos);
    return std::copysign ((table[i] + (table[i + 1] - table[i]) * (pos - static_cast<float> (i))) * (1.0f / kWarpUnit), x);
}

inline float asymTransfer (float x, float a) noexcept
{
    static constexpr float table[237] = {
#include "warp_asym_transfer.inc"
    };
    const float u = std::clamp (x * kWarpUnit * (1.0f + 20.0f * a * a), -2.6f, 20.999f);
    const float pos = (u + 2.6f) * 10.0f;
    const int i = std::min (static_cast<int> (pos), 235);
    return (table[i] + (table[i + 1] - table[i]) * (pos - static_cast<float> (i))) * (1.0f / kWarpUnit);
}

inline float rectifyTransfer (float x, float a) noexcept
{
    return -std::min (std::fabs (x) * kWarpUnit * (1.0f + 20.0f * a * a), 1.0f) * (1.0f / kWarpUnit);
}

/** Gain 1 + `drive` a, linear up to `knee`; above it the rest of the input up to full scale fills the rest of the output: evenly (Stomp) or as a parabola that arrives flat (Tape). */
inline float kneeTransfer (float x, float a, float drive, float knee, bool round) noexcept
{
    const float in = std::min (std::fabs (x) * kWarpUnit, 1.0f), gain = 1.0f + drive * a, u = in * gain;
    if (u <= knee)
        return x * gain;
    const float from = knee / gain;
    float t = (in - from) / std::max (1.0f - from, 1.0e-6f);
    if (round)
        t *= 2.0f - t;
    return std::copysign ((knee + (1.0f - knee) * t) * (1.0f / kWarpUnit), x);
}

} // namespace synthyboy::synth
