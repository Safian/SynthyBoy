// SynthyBoy - the constants of the reverb: types, cut curves, lengths.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace synthyboy { namespace synth { namespace reverbmodel {

/** The values of `reverb.type`. */
enum Type { kPlate = 0, kHall = 1, kVintage = 2, kSpace = 3, kAbyss = 4, kTypes = 5 };

/** Corner frequencies of the two equal one pole filters of each Plate cut at knob positions (measured, docs/dsp-knowledge/reverb.md). */
inline float curveAt (const float (*points)[2], int count, float x) noexcept
{
    x = std::clamp (x, 0.0f, 1.0f) * 100.0f;
    int i = 0;
    while (i < count - 2 && x > points[i + 1][0]) ++i;
    const float f = std::clamp ((x - points[i][0]) / (points[i + 1][0] - points[i][0]), 0.0f, 1.0f);
    return points[i][1] * std::pow (points[i + 1][1] / points[i][1], f);
}
inline float plateLowCutHz (float x) noexcept
{
    static constexpr float k[][2] = { { 0, 59.6f }, { 1, 83.2f }, { 2, 112 }, { 3.5f, 163.7f }, { 5, 222.8f }, { 10, 499 }, { 15, 893 }, { 20, 1436 }, { 25, 2099 }, { 30, 2960 }, { 40, 5171 },
                                      { 50, 8312 }, { 60, 12007 }, { 70, 15775 }, { 75, 17553 }, { 80, 19073 }, { 85, 20462 }, { 90, 21579 }, { 95, 22480 }, { 97, 22794 }, { 100, 23186 } };
    return curveAt (k, static_cast<int> (sizeof k / sizeof k[0]), x);
}
inline float plateHighCutHz (float x) noexcept
{
    static constexpr float k[][2] = { { 0, 22750 }, { 2, 22519 }, { 5, 22108 }, { 10, 21226 }, { 15, 20070 }, { 20, 18626 }, { 25, 16939 }, { 30, 15223 }, { 40, 11182 }, { 50, 7470 },
                                      { 60, 4432 }, { 70, 2308 }, { 75, 1560 }, { 80, 982 }, { 85, 540 }, { 90, 230 }, { 95, 55 }, { 97, 12 }, { 100, 1 } };
    return curveAt (k, static_cast<int> (sizeof k / sizeof k[0]), x);
}

/** Abyss: the all-pass lengths (samples at 48 kHz, Size 0) of the five patterns, left and right; the last two patterns have twelve. */
inline constexpr float kAbyssLengths[5][2][24] = {
    { { 11.82f, 19.66f, 32.65f, 36.70f, 73.93f, 78.17f, 135.59f, 144.22f, 217.65f, 234.70f, 320.17f, 349.65f,
        443.00f, 489.08f, 586.32f, 653.00f, 841.44f, 1054.28f, 1291.67f, 1553.52f, 1839.82f, 2150.59f, 2485.90f, 2845.67f },
      { 18.20f, 19.66f, 32.89f, 36.70f, 67.91f, 78.17f, 123.33f, 144.22f, 199.22f, 234.70f, 295.47f, 349.65f,
        412.05f, 489.08f, 549.10f, 653.00f, 841.44f, 1054.28f, 1291.67f, 1553.52f, 1839.82f, 2150.59f, 2485.90f, 2845.67f } },
    { { 27.58f, 28.84f, 52.76f, 56.37f, 85.67f, 87.06f, 119.75f, 127.49f, 154.28f, 178.07f, 190.77f, 229.22f,
        237.58f, 269.50f, 306.01f, 383.31f, 469.43f, 564.50f, 668.38f, 781.17f, 902.89f, 1033.42f, 1172.85f, 1321.14f },
      { 28.84f, 30.03f, 49.21f, 52.76f, 69.81f, 85.67f, 91.92f, 115.48f, 127.49f, 140.33f, 166.78f, 178.07f,
        194.64f, 237.58f, 306.01f, 383.31f, 469.43f, 564.50f, 668.38f, 781.17f, 902.89f, 1033.42f, 1172.85f, 1321.14f } },
    { { 144.00f, 160.74f, 179.52f, 200.17f, 217.66f, 217.89f, 218.39f, 220.33f, 222.23f, 222.75f, 224.65f, 227.49f,
        230.90f, 247.21f, 273.59f, 301.92f, 332.13f, 364.30f, 398.38f, 434.41f, 472.33f, 512.13f, 553.93f, 597.58f },
      { 144.00f, 160.74f, 179.52f, 200.17f, 209.25f, 222.75f, 227.06f, 246.77f, 246.99f, 268.31f, 273.59f, 291.82f,
        301.92f, 317.23f, 332.13f, 344.65f, 364.30f, 373.93f, 398.38f, 434.41f, 472.33f, 512.13f, 553.93f, 597.58f } },
    { { 282.89f, 297.58f, 347.06f, 425.05f, 516.95f, 622.75f, 729.82f, 742.51f, 1176.95f, 1638.94f, 2115.83f, 2607.57f },
      { 255.83f, 297.58f, 318.49f, 396.70f, 490.55f, 599.97f, 725.06f, 729.82f, 1176.95f, 1638.94f, 2115.83f, 2607.57f } },
    { { 24.28f, 24.60f, 25.19f, 25.69f, 26.38f, 26.96f, 27.25f, 28.52f, 30.46f, 32.65f, 35.01f, 37.63f },
      { 24.60f, 25.43f, 25.31f, 26.85f, 28.06f, 28.52f, 30.59f, 30.67f, 32.82f, 33.24f, 35.01f, 37.63f } } };

}}} // namespace synthyboy::synth::reverbmodel
