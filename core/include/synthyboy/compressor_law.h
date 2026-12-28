// SynthyBoy - what the knobs of the compressor mean: thresholds, ratios and make-up of the three modes. Shared by the engine and the display.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Fits to measurements (static gain per band against level, 19 threshold positions, 10 ratios): docs/dsp-knowledge/compressor.md has the figures and the errors.
#pragma once

#include <algorithm>
#include <cmath>

namespace synthyboy
{
struct CompressorKnobs
{
    struct Band { float gainDb = 0.0f, offset = 1.0f, deadbandDb = 7.0f, ratio = 1.0f, upward = 1.0f; }; // offset 0 .. 2, ratio and upward 0 .. 1
    float threshold = 0.5f, ratio = 4.0f, makeup = 1.0f, upward = 0.0f;                                  // threshold and upward 0 .. 1, ratio 1 .. 64 (the top is Limit), makeup 1 .. 31
    bool multiband = false;
    Band band[3];
};

struct CompressorLaw
{
    struct Band { float upperDb = 0.0f, lowerDb = -120.0f, down = 0.0f, up = 0.0f; }; // dB of change per dB beyond the threshold
    bool limiter = false; // one band only: the look-ahead limiter in place of the compressor
    Band band[3];         // one band: band[0]
    float makeup[3] = { 1.0f, 1.0f, 1.0f };
};

inline constexpr float kCompressorLimitRatio = 64.0f;
inline constexpr float kCompressorMostReductionDb = 40.0f; // of a band of the multiband mode

inline CompressorLaw compressorLaw (const CompressorKnobs& k) noexcept
{
    CompressorLaw r;
    const float t = std::clamp (k.threshold, 0.0f, 1.0f), ratio = std::max (k.ratio, 1.0f);
    const bool limit = ratio >= kCompressorLimitRatio * 0.9999f;
    const float down = limit ? 1.0f : 1.0f - 1.0f / ratio;
    const float makeup = 1.0f + (limit ? 2.1f : 31.0f / 30.0f) * (std::max (k.makeup, 1.0f) - 1.0f);
    if (! k.multiband)
    {
        const float u = 1.0f - t, ceiling = 3.43f * u * u * u + 3.44e-6f;
        r.limiter = limit;
        r.band[0].upperDb = 20.0f * std::log10 (ceiling) - (limit ? 0.0f : 0.4f);
        r.band[0].down = down;
        r.makeup[0] = makeup;
        return r;
    }
    static constexpr float kTopDb[3] = { 6.28f, 7.52f, 7.42f }, kSpanDb[3] = { 130.7f, 121.2f, 142.0f }; // at the threshold 0, and what t^2 takes away
    for (int b = 0; b < 3; ++b)
    {
        const CompressorKnobs::Band& in = k.band[b];
        CompressorLaw::Band& out = r.band[b];
        out.upperDb = kTopDb[b] - t * t * (kSpanDb[b] - 96.0f * (std::clamp (in.offset, 0.0f, 2.0f) - 1.0f));
        out.lowerDb = out.upperDb - std::clamp (in.deadbandDb, 3.0f, 24.0f);
        out.down = down * std::clamp (in.ratio, 0.0f, 1.0f);
        out.up = std::clamp (k.upward, 0.0f, 1.0f) * (2.0f * std::clamp (in.upward, 0.0f, 1.0f) - 1.0f);
        r.makeup[b] = makeup * std::pow (10.0f, std::clamp (in.gainDb, -24.0f, 24.0f) * 0.05f);
    }
    return r;
}
} // namespace synthyboy
