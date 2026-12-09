// SynthyBoy - engine: measured transfer laws of the imported distortion modes Overdrive, Soft Saturation and Stomp Box.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Overdrive, Soft Saturation and Stomp Box, fitted by scripts/serum-dist-model-fit.py to the harmonics of a clean sine at 17 constant levels (scripts/serum-dist-sine.sh): a peak limiter followed by a soft saturator,
//   e = peak follower of |x| (instant attack, release kClassicLimiterReleaseDb dB per second), g = min (1, T / e), z = S g x, y = z / (1 + (|z| / L)^N)^(1 / N).
// One row per source Drive node (0, 25, 50, 75, 100 percent); between the nodes S and T follow a straight line in dB, L and N a straight line.
#pragma once

#include <algorithm>
#include <cmath>

namespace synthyboy
{
namespace synth
{
inline constexpr int kClassicCurveCount = 5;           // curve 0 is "none"; 1 Overdrive, 2 Soft Saturation, 3 Stomp Box, 4 Hard Clip
inline constexpr int kClassicCurveNodes = 5;
inline constexpr float kClassicLimiterReleaseDb = 26.0f;
// The curves are measured in the level at the input of the source rack. The imported chain renders 2.98 dB (the master trim of the importer, serum_map.cpp) quieter before the rack and adds it back
// after it, so a module with a curve raises its input by it and lowers its output again.
inline constexpr float kClassicCurveRackDb = 2.98f;
inline const float kClassicCurveRackGain = std::pow (10.0f, kClassicCurveRackDb / 20.0f);

struct ClassicCurveNode { float S, L, N, T; };
struct ClassicCurveLaw { float S = 1.0f, L = 1.0f, N = 2.0f, invN = 0.5f, T = 1.0e6f; };

// the unlimited end of a row: T beyond any level the rack carries
inline constexpr ClassicCurveNode kClassicCurves[kClassicCurveCount][kClassicCurveNodes] = {
    { { 1.0f, 1.0f, 2.0f, 1.0e6f }, { 1.0f, 1.0f, 2.0f, 1.0e6f }, { 1.0f, 1.0f, 2.0f, 1.0e6f }, { 1.0f, 1.0f, 2.0f, 1.0e6f }, { 1.0f, 1.0f, 2.0f, 1.0e6f } },
    // Overdrive
    { { 0.3686f, 100.0f, 2.0f, 1.0e6f }, { 1.1324f, 1.5302f, 36.98f, 8.0f }, { 3.4804f, 1.5407f, 26.43f, 0.6548f }, { 10.7098f, 1.5450f, 24.66f, 0.2597f }, { 31.7946f, 1.5456f, 17.75f, 0.1097f } },
    // Soft Saturation (no limiter)
    { { 0.5001f, 1.2000f, 4.8f, 1.0e6f }, { 1.0050f, 1.2242f, 4.4529f, 1.0e6f }, { 2.4918f, 1.2041f, 4.8241f, 1.0e6f }, { 4.9663f, 1.1843f, 5.2494f, 1.0e6f }, { 8.4225f, 1.1789f, 5.4630f, 1.0e6f } },
    // Stomp Box (a hard clipper at 0.96, no limiter)
    { { 0.5001f, 0.96f, 25.0f, 1.0e6f }, { 1.3789f, 0.96f, 25.0f, 1.0e6f }, { 2.2707f, 0.96f, 25.0f, 1.0e6f }, { 2.9775f, 0.96f, 25.0f, 1.0e6f }, { 4.0390f, 0.96f, 25.0f, 1.0e6f } },
    // Hard Clip (clamp (S x, -L, L), L 1.1815, no limiter; N >= kClassicHardN marks the exact clamp; S is linear below the ceiling at Drive 0 to 50: the clipper only acts from about 60 percent)
    { { 0.5048f, 1.1815f, 1000.0f, 1.0e6f }, { 0.5363f, 1.1815f, 1000.0f, 1.0e6f }, { 0.7572f, 1.1815f, 1000.0f, 1.0e6f }, { 1.3564f, 1.1815f, 1000.0f, 1.0e6f }, { 2.5237f, 1.1815f, 1000.0f, 1.0e6f } },
};
inline constexpr float kClassicHardN = 100.0f;

/** The law of the curve (1 .. kClassicCurveCount - 1) at the drive fraction u (0 .. 1). */
inline ClassicCurveLaw classicCurveLaw (int curve, float u) noexcept
{
    const ClassicCurveNode* row = kClassicCurves[std::clamp (curve, 0, kClassicCurveCount - 1)];
    const float pos = std::clamp (u, 0.0f, 1.0f) * static_cast<float> (kClassicCurveNodes - 1);
    const int i = std::min (static_cast<int> (pos), kClassicCurveNodes - 2);
    const float t = pos - static_cast<float> (i);
    const ClassicCurveNode& a = row[i];
    const ClassicCurveNode& b = row[i + 1];
    ClassicCurveLaw w;
    w.S = a.S * std::pow (b.S / a.S, t);
    w.T = a.T * std::pow (b.T / a.T, t);
    w.L = a.L + (b.L - a.L) * t;
    w.N = a.N + (b.N - a.N) * t;
    w.invN = 1.0f / w.N;
    return w;
}
} // namespace synth
} // namespace synthyboy
