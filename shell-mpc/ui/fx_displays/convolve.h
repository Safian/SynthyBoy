// SynthyBoy - MPC plugin-drawn layer: modular FX Convolve IR-envelope display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct ConvolveState { float predelayMs = 0.0f, attackMs = 0.0f, decay = 1.0f, size = 0.5f, tone = 0.0f, damp = 0.0f, mix = 0.3f; };

inline void drawConvolve (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const ConvolveState& s, int points)
{
    const theme::Look& T = theme::L();
    const float baseY = static_cast<float> (plot.bottom() - 2);
    const float preFrac = std::clamp (s.predelayMs / 1000.0f, 0.0f, 0.30f);
    const float atkFrac = std::clamp (s.attackMs / 2500.0f, 0.02f, 0.40f);
    const float lenScale = std::clamp ((0.30f + 0.70f * s.size) * (0.25f + 0.75f * s.decay), 0.15f, 1.0f);
    const float dampSlope = 1.0f + std::clamp (s.damp, 0.0f, 1.0f) * 1.4f - std::clamp (s.tone, -1.0f, 1.0f) * 0.3f;
    const float maxH = static_cast<float> (plot.h - 10) * (0.28f + 0.70f * std::clamp (s.mix, 0.0f, 1.0f));
    float rows[gpu::kMaxCurve];
    const int n = std::clamp (points, 32, static_cast<int> (gpu::kMaxCurve));
    for (int i = 0; i < n; ++i)
    {
        const float u = static_cast<float> (i) / static_cast<float> (n - 1);
        float env = 0.0f;
        if (u >= preFrac)
        {
            const float t = (u - preFrac) / std::max (0.10f, lenScale);
            const float atk = std::clamp ((u - preFrac) / atkFrac, 0.0f, 1.0f);
            env = atk * std::exp (-t * 3.2f * std::max (0.4f, dampSlope));
        }
        rows[i] = baseY - maxH * std::clamp (env, 0.0f, 1.0f);
    }
    drawGlowCurve (p, sb, frame, plot, rows, n, T.flow[0], 1.6f, baseY, 76, 8);
    for (int b = 0; b < 22; ++b)
    {
        const int idx = std::min (n - 1, b * (n / 22));
        const float x = static_cast<float> (plot.x) + (static_cast<float> (idx) / static_cast<float> (n - 1)) * static_cast<float> (plot.w);
        sb.gradientRect (x - 1.0f, rows[idx], x + 1.0f, baseY, p.c (T.flow[0], 175), p.c (T.flow[0], 45));
    }
}

}}} // namespace synthyboy_mpc::ui::fxdisp
