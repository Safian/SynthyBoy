// SynthyBoy - MPC plugin-drawn layer: modular FX Utility display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct UtilityState { float width = 1.0f, pan = 0.0f, hpfHz = 20.0f, lpfHz = 20000.0f, monoFreqHz = 120.0f, mix = 1.0f; bool monoBass = false, polL = false, polR = false; };

inline void drawUtility (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const UtilityState& s, int points)
{
    const theme::Look& T = theme::L();
    const int splitY = plot.y + static_cast<int> (static_cast<float> (plot.h) * 0.70f);
    const Rect eqR { plot.x, plot.y, plot.w, std::max (24, splitY - plot.y - 6) };
    drawSubtleGrid (p, eqR, 6, 3);
    const float baseY = static_cast<float> (eqR.bottom());

    if (s.monoBass)
    {
        const float mx = xOfHz (std::clamp (s.monoFreqHz, 20.0f, 500.0f), eqR);
        sb.gradientRect (static_cast<float> (eqR.x), static_cast<float> (eqR.y), mx, baseY, p.c (T.flow[1], 52), p.c (T.flow[1], 14));
        p.line (mx, static_cast<float> (eqR.y), mx, baseY, 1.5f, p.c (T.flow[1], 210));
    }
    float rows[gpu::kMaxCurve];
    const int n = std::clamp (points, 32, static_cast<int> (gpu::kMaxCurve));
    for (int i = 0; i < n; ++i)
    {
        const float f = 20.0f * std::pow (1000.0f, static_cast<float> (i) / static_cast<float> (n - 1));
        const float hp = s.hpfHz > 22.0f ? 1.0f / std::sqrt (1.0f + std::pow (s.hpfHz / f, 4.0f)) : 1.0f;
        const float lp = s.lpfHz < 19500.0f ? 1.0f / std::sqrt (1.0f + std::pow (f / s.lpfHz, 4.0f)) : 1.0f;
        const float mag = (1.0f - s.mix) + s.mix * hp * lp;
        rows[i] = baseY - std::clamp (mag, 0.04f, 1.0f) * static_cast<float> (eqR.h) * 0.72f;
    }
    drawGlowCurve (p, sb, frame, eqR, rows, n, T.flow[0], 1.6f, baseY, 68, 8);

    const int barY = splitY + std::max (8, (plot.bottom() - splitY) / 2);
    const float panX = static_cast<float> (plot.x) + (0.5f + 0.35f * std::clamp (s.pan, -1.0f, 1.0f)) * static_cast<float> (plot.w);
    const float halfSpan = static_cast<float> (plot.w) * 0.24f * std::clamp (s.width, 0.0f, 2.0f);
    p.line (static_cast<float> (plot.x), static_cast<float> (barY), static_cast<float> (plot.right()), static_cast<float> (barY), 1.5f, p.c (T.grid, 190));
    p.line (std::max (static_cast<float> (plot.x), panX - halfSpan), static_cast<float> (barY),
            std::min (static_cast<float> (plot.right()), panX + halfSpan), static_cast<float> (barY), 3.5f, p.c (T.flow[0], 235));
    drawGlowNode (p, panX, static_cast<float> (barY), 4.0f, s.polL || s.polR ? T.negative : T.flow[0], 255);
}

}}} // namespace synthyboy_mpc::ui::fxdisp
