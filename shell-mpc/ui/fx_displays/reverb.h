// SynthyBoy - MPC plugin-drawn layer: modular FX Reverb tail display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct ReverbState
{
    float predelayMs = 0.0f, decayMs = 1500.0f, dampDb = -1.0f, size = 0.5f, mix = 0.25f;
};

/** Exponentially decaying cyan reflection bars matching the Reverb concept screen. */
inline void drawReverb (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const ReverbState& s)
{
    const theme::Look& T = theme::L();
    const float sizeN = std::clamp (s.size, 0.0f, 1.0f);
    const float mixN = std::clamp (s.mix, 0.0f, 1.0f);
    const float preFrac = std::clamp (s.predelayMs / 600.0f, 0.0f, 0.34f);
    const float decayLog = std::clamp (std::log10 (std::max (s.decayMs, 20.0f) / 20.0f) / std::log10 (1500.0f), 0.0f, 1.0f);
    const float dampSteep = 1.0f + std::clamp (-s.dampDb / 6.0f, 0.0f, 1.0f) * 1.45f;
    const float tau = (0.14f + 0.92f * decayLog) / dampSteep;
    const int nBars = std::clamp (static_cast<int> (std::lround (20.0f + 14.0f * sizeN)), 18, 34);
    const int startX = plot.x + static_cast<int> (std::lround (preFrac * static_cast<float> (plot.w)));
    const int spanW = std::max (24, plot.right() - startX);
    const float step = static_cast<float> (spanW) / static_cast<float> (nBars);
    const float barW = std::max (2.0f, std::floor (step * 0.56f));
    const float baseY = static_cast<float> (plot.bottom());
    const float maxH = static_cast<float> (plot.h) * (0.28f + 0.68f * mixN);

    float envRows[64];
    const int envN = std::min (64, std::max (16, nBars * 2));
    for (int i = 0; i < envN; ++i)
    {
        const float u = static_cast<float> (i) / static_cast<float> (envN - 1);
        const float env = std::exp (-u / std::max (0.10f, tau));
        envRows[i] = baseY - maxH * env * 0.85f;
    }
    sb.curve (envRows, envN, startX, spanW);
    sb.fillGradient (baseY, static_cast<float> (plot.y), baseY, p.c (T.flow[0], 56), p.c (T.flow[0], 8));

    auto drawBars = [&] (int alphaBoost)
    {
        for (int i = 0; i < nBars; ++i)
        {
            const float u = static_cast<float> (i) / static_cast<float> (std::max (1, nBars - 1));
            const float ripple = 1.0f - 0.14f * static_cast<float> ((i * 7 + 1) % 3) * 0.5f;
            const float amp = std::exp (-u / std::max (0.10f, tau)) * ripple;
            const float h = std::max (2.0f, maxH * amp);
            const float bx = static_cast<float> (startX) + static_cast<float> (i) * step;
            const float topY = baseY - h;
            const int topA = std::min (255, static_cast<int> ((110.0f + 115.0f * amp) * (alphaBoost > 0 ? 1.0f : 0.85f)));
            const int botA = std::min (255, 210 + alphaBoost);
            sb.gradientRect (bx, topY, bx + barW, baseY, p.c (T.flow[0], topA), p.c (T.flow[0], botA));
        }
    };

    if (theme::D().glow && T.backGlow > 0.0f)
    {
        sb.glowBegin (2);
        drawBars (30);
        sb.glowEnd (std::clamp (T.backGlow, 0.2f, 0.8f), 1.4f, p.c (T.flow[0], 255),
                    frame.x, frame.y, frame.right(), frame.bottom());
    }
    drawBars (0);
}

}}} // namespace synthyboy_mpc::ui::fxdisp
