// SynthyBoy - MPC plugin-drawn layer: modular FX Compressor transfer-curve display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "common.h"
#include "synthyboy/compressor_law.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

constexpr float kCompLowDb = -72.0f;   // the left and lower end of the plot; the other end is 0 dB
struct CompState { synthyboy::CompressorKnobs knobs; synthyboy::CompressorLaw law; int activeBand = 1; float mix = 1.0f; };

/** The settled output level of band `b` for the input level x (dB). */
inline float compOut (const CompState& s, int b, float x) noexcept
{
    const synthyboy::CompressorLaw::Band& k = s.law.band[b];
    float change = -k.down * std::max (x - k.upperDb, 0.0f);
    if (s.knobs.multiband)
        change = std::max (change, -synthyboy::kCompressorMostReductionDb) + k.up * std::max (k.lowerDb - x, 0.0f);
    const float y = x + change + 20.0f * std::log10 (std::max (s.law.makeup[b], 1.0e-6f)), mix = std::clamp (s.mix, 0.0f, 1.0f);
    if (mix >= 1.0f)
        return y;
    return 20.0f * std::log10 (std::max (std::pow (10.0f, x / 20.0f) * (1.0f - mix) + std::pow (10.0f, y / 20.0f) * mix, 1.0e-9f));
}
/** The Threshold (0 .. 1) that puts the threshold of band `b` at `db`: the law is monotonic, so a bisection inverts it. */
inline float compThresholdAt (synthyboy::CompressorKnobs knobs, int b, float db) noexcept
{
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 20; ++i)
    {
        knobs.threshold = 0.5f * (lo + hi);
        (synthyboy::compressorLaw (knobs).band[b].upperDb > db ? lo : hi) = knobs.threshold;
    }
    return 0.5f * (lo + hi);
}

inline void drawCompressor (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const CompState& comp, int points)
{
    const theme::Look& T = theme::L();
    const float lo = kCompLowDb, hi = 0.0f;
    static const char* const kName[3] = { "LOW", "MID", "HIGH" };
    const uint32_t kCol[3] = { T.flow[0], T.flow[1], T.flow[3] };
    const bool multi = comp.knobs.multiband;
    const int n = std::clamp (points, 32, static_cast<int> (gpu::kMaxCurve));

    const Rect sq { plot.x, plot.y + 18, plot.w, std::max (30, plot.h - 18) };
    drawSubtleGrid (p, sq, 4, 4);
    auto xOf = [&] (float db) { return static_cast<float> (sq.x) + std::clamp ((db - lo) / (hi - lo), 0.0f, 1.0f) * static_cast<float> (sq.w); };
    auto yOf = [&] (float db) { return static_cast<float> (sq.bottom()) - std::clamp ((db - lo) / (hi - lo), 0.0f, 1.0f) * static_cast<float> (sq.h); };
    p.line (static_cast<float> (sq.x), static_cast<float> (sq.bottom()), static_cast<float> (sq.right()), static_cast<float> (sq.y), 1.0f, p.c (T.textFaint, 100));

    int lx = plot.x + 2;
    for (int b = 0; b < 3; ++b)
    {
        if (! multi && b > 0)
            break;
        float rows[gpu::kMaxCurve];
        for (int i = 0; i < n; ++i)
            rows[i] = yOf (compOut (comp, b, lo + (hi - lo) * static_cast<float> (i) / static_cast<float> (n - 1)));
        const bool active = ! multi || b == comp.activeBand;
        if (active)
            drawGlowCurve (p, sb, frame, sq, rows, n, kCol[b], 1.7f, static_cast<float> (sq.bottom()), 62, 6);
        else
        {
            sb.curve (rows, n, sq.x, sq.w);
            sb.stroke (1.0f, p.c (kCol[b], 180));
        }
        const synthyboy::CompressorLaw::Band& band = comp.law.band[b];
        drawGlowNode (p, xOf (band.upperDb), yOf (compOut (comp, b, band.upperDb)), active ? 3.2f : 2.4f, kCol[b], active ? 255 : 190);
        if (multi)
            drawGlowNode (p, xOf (band.lowerDb), yOf (compOut (comp, b, band.lowerDb)), active ? 3.2f : 2.4f, kCol[b], active ? 255 : 190);
        if (multi)
        {
            p.line (static_cast<float> (lx), static_cast<float> (plot.y + 8), static_cast<float> (lx + 14), static_cast<float> (plot.y + 8), 2.0f, p.c (kCol[b], active ? 255 : 170));
            p.textLeft ({ lx + 18, plot.y, 46, 16 }, kName[b], T.fSmall, p.c (active ? T.text : T.textDim, 255), T.fMin, T.faceSmall);
            lx += 68;
        }
    }
}

}}} // namespace synthyboy_mpc::ui::fxdisp
