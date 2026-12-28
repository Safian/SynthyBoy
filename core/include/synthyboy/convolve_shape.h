// SynthyBoy - Convolve's parameter-to-IR-shaping law.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace synthyboy::fx
{
inline constexpr int kConvolveMaxIrFrames = 524288;
inline constexpr double kConvolvePi = 3.14159265358979323846;

struct ConvolveShape
{
    float size = 1.0f, attack = 0.0f, decay = 0.0f;
};

/** The longest pre-delay of the convolution, in seconds. */
inline constexpr double kConvolveMaxPredelaySec = 2.5;

/** The impulse shaping of the knobs: Size 10 .. 1000 %, Attack in ms, Decay (the T60 of an exponential) in ms, 40 s = no decay. */
inline ConvolveShape convolveShape (float sizePercent, float attackMs, float decayMs) noexcept
{
    ConvolveShape p;
    // The stretch factor 5 ^ log10 (Size / 100 %) follows the measured impulse duration.
    p.size = std::pow (5.0f, std::log10 (std::clamp (sizePercent, 10.0f, 1000.0f) * 0.01f));
    p.attack = attackMs * 0.001f;
    if (decayMs < 39996.0f)
        p.decay = std::max (0.0001f, decayMs) * 0.001f; // 0 is silence; 40 s, stored as 0, is no decay
    // steps, so that a knob in motion does not rebuild the impulse for nothing: Size 0.005 %, Attack 1 ms, Decay 0.1 %
    p.size = std::exp (std::round (std::log (p.size) / 0.00005f) * 0.00005f);
    p.attack = std::round (p.attack * 1000.0f) / 1000.0f;
    if (p.decay > 0.0f)
        p.decay = std::exp (std::round (std::log (p.decay) * 1000.0f) * 0.001f);
    return p;
}

inline int convolveTargetFrames (int rawFrames, double rawRate, double sampleRate, float size) noexcept
{
    if (rawFrames <= 0 || rawRate <= 0.0 || sampleRate <= 0.0)
        return 0;
    const float factor = std::clamp (size, 0.1f, 10.0f);
    const double ratio = (rawRate / sampleRate) / static_cast<double> (factor);
    return static_cast<int> (std::clamp (std::round (static_cast<double> (std::min (rawFrames, kConvolveMaxIrFrames)) / ratio), 1.0,
                                         static_cast<double> (kConvolveMaxIrFrames)));
}
} // namespace synthyboy::fx
