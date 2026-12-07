// SynthyBoy - MPC plugin-drawn layer: modular FX Bode frequency-shifter display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct BodeState { float shift = 0.0f, rangeHz = 100.0f, dir = 1.0f, balance = 0.0f, feedback = 0.0f, mix = 0.5f; };

inline void drawBode (Pen& p, gpu::SceneBuilder& sb, const Rect& plot, const BodeState& s)
{
    const theme::Look& T = theme::L();
    drawSubtleGrid (p, plot, 6, 4);
    const float baseY = static_cast<float> (plot.bottom() - 4);
    const float maxH = static_cast<float> (plot.h - 14);
    p.line (static_cast<float> (plot.x), baseY, static_cast<float> (plot.right()), baseY, 1.0f, p.c (T.grid, 185));

    const float shiftPx = (s.shift * std::clamp (s.rangeHz / 5000.0f, 0.05f, 1.0f)) * s.dir * static_cast<float> (plot.w) * 0.28f;
    const float upperW = std::clamp (0.5f + 0.5f * s.balance, 0.1f, 1.0f);
    const float lowerW = std::clamp (0.5f - 0.5f * s.balance, 0.1f, 1.0f);
    const float mixN = std::clamp (s.mix, 0.0f, 1.0f);
    static constexpr int kHarmonics = 9;
    for (int h = 1; h <= kHarmonics; ++h)
    {
        const float x0 = static_cast<float> (plot.x) + (static_cast<float> (h) / static_cast<float> (kHarmonics + 1)) * static_cast<float> (plot.w);
        const float amp = 1.0f / std::pow (static_cast<float> (h), 0.55f);
        p.line (x0, baseY, x0, baseY - maxH * amp * 0.65f, 1.5f, p.c (T.textFaint, 110));

        const float xu = std::clamp (x0 + shiftPx, static_cast<float> (plot.x + 4), static_cast<float> (plot.right() - 4));
        const float xl = std::clamp (x0 - shiftPx * 0.7f, static_cast<float> (plot.x + 4), static_cast<float> (plot.right() - 4));
        const float hu = maxH * amp * upperW * (0.3f + 0.7f * mixN);
        const float hl = maxH * amp * lowerW * (0.3f + 0.7f * mixN);
        sb.gradientRect (xu - 2.0f, baseY - hu, xu + 2.0f, baseY, p.c (T.flow[0], 240), p.c (T.flow[0], 45));
        sb.gradientRect (xl - 1.5f, baseY - hl, xl + 1.5f, baseY, p.c (T.flow[2], 195), p.c (T.flow[2], 40));
        if (s.feedback > 0.05f)
        {
            const float xf = std::clamp (xu + shiftPx * 0.65f, static_cast<float> (plot.x + 4), static_cast<float> (plot.right() - 4));
            p.line (xf, baseY, xf, baseY - hu * std::clamp (s.feedback, 0.0f, 0.9f), 1.5f, p.c (T.flow[1], 165));
        }
    }
}

}}} // namespace synthyboy_mpc::ui::fxdisp
