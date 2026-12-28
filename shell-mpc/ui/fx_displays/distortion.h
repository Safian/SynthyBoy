// SynthyBoy - MPC plugin-drawn layer: modular FX Distortion waveshaper display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <memory>

#include "common.h"
#include "synthyboy/fx_picture.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct DistState
{
    int type = 0, stages = 1;
    float drive = 0.25f, mix = 1.0f;
    float inLevel = -1.0f;                              // below 0: not known
    const float* shaper[2] = { nullptr, nullptr };      // the drawn curves of the X-Shaper (null: a straight line)
    std::shared_ptr<const void> content;                // keeps them
};

inline float distX (const Rect& p, float value) noexcept
{
    const float half = static_cast<float> (p.w) * 0.5f;
    return static_cast<float> (p.x) + half + half * value;
}

inline float distY (const Rect& p, float value) noexcept
{
    const float half = static_cast<float> (p.h) * 0.5f;
    return static_cast<float> (p.y) + half - (half - 4.0f) * value;
}

/** The output for a held input, 1 = full scale. The filter is not in it. */
inline float distOutput (const DistState& s, float sample) noexcept
{
    const auto mix = synthyboy::fxpicture::rackMix (s.mix);
    return std::clamp (mix.dry * sample + mix.wet * synthyboy::fxpicture::distortion (s.type, s.drive, s.stages, sample, s.shaper), -1.0f, 1.0f);
}

/** Waveshaper transfer curve in dark-glass inset frame with subtle grid, cyan gradient fill, and backGlow. */
inline void drawDistortion (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const DistState& s, int points)
{
    const theme::Look& T = theme::L();
    drawSubtleGrid (p, plot, 6, 4);
    const float midX = distX (plot, 0.0f), midY = distY (plot, 0.0f);
    p.line (midX, static_cast<float> (plot.y), midX, static_cast<float> (plot.bottom()), 1.0f, p.c (T.grid, 145));
    p.line (static_cast<float> (plot.x), midY, static_cast<float> (plot.right()), midY, 1.0f, p.c (T.grid, 145));

    // Faint dashed 1:1 identity reference
    {
        const float x0 = distX (plot, -1.0f), y0 = distY (plot, -1.0f), x1 = distX (plot, 1.0f), y1 = distY (plot, 1.0f);
        const float len = std::sqrt ((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
        const float dash = 8.0f, gap = 8.0f;
        for (float at = 0.0f; at < len; at += dash + gap)
        {
            const float a = at / len, b = std::min (at + dash, len) / len;
            p.line (x0 + (x1 - x0) * a, y0 + (y1 - y0) * a, x0 + (x1 - x0) * b, y0 + (y1 - y0) * b, 1.0f, p.c (T.textFaint, 95));
        }
    }

    float rows[gpu::kMaxCurve];
    const int n = std::clamp (points, 16, static_cast<int> (gpu::kMaxCurve));
    for (int i = 0; i < n; ++i)
    {
        const float x = -1.0f + 2.0f * static_cast<float> (i) / static_cast<float> (n - 1);
        rows[i] = distY (plot, distOutput (s, x));
    }
    drawGlowCurve (p, sb, frame, plot, rows, n, T.flow[0], 2.0f, static_cast<float> (plot.bottom()), 98, 10);
}

/** Real-time input signal swing markers drawn on top of the cached transfer curve. */
inline void drawDistortionLive (Pen& p, const Rect& plot, const DistState& s)
{
    if (s.inLevel <= 0.0f || plot.w < 40 || plot.h < 30)
        return;
    const uint32_t accent = theme::L().flow[3];
    const float level = std::clamp (s.inLevel, 0.0f, 1.0f);
    for (float sample : { -level, level })
    {
        const float x = distX (plot, sample);
        const float y = distY (plot, distOutput (s, sample));
        p.line (x, distY (plot, 0.0f), x, y, 1.0f, p.c (accent, 130));
        drawGlowNode (p, x, y, 3.5f, accent, 255);
    }
}

}}} // namespace synthyboy_mpc::ui::fxdisp
