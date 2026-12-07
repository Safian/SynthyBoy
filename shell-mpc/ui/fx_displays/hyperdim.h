// SynthyBoy - MPC plugin-drawn layer: modular FX Hyper/Dimension display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct HyperDimState { int unison = 4; float detune = 0.5f, hyperMix = 0.5f, dimSize = 0.5f, dimMix = 0.0f; };

inline void drawHyperDim (Pen& p, gpu::SceneBuilder& sb, const Rect& plot, const HyperDimState& s)
{
    const theme::Look& T = theme::L();
    const int midY = plot.y + static_cast<int> (static_cast<float> (plot.h) * 0.62f);
    p.line (static_cast<float> (plot.x), static_cast<float> (midY), static_cast<float> (plot.right()), static_cast<float> (midY), 1.0f, p.c (T.grid, 160));

    const float cx = static_cast<float> (plot.x) + static_cast<float> (plot.w) * 0.5f;
    const int voices = std::clamp (s.unison + 1, 1, 8);
    const float spread = 0.08f + 0.85f * std::clamp (s.detune, 0.0f, 1.0f);
    const float halfW = static_cast<float> (plot.w) * 0.44f * spread;
    const float topY = static_cast<float> (plot.y + 8);
    const float h = static_cast<float> (midY - plot.y - 14) * (0.35f + 0.65f * std::clamp (s.hyperMix, 0.0f, 1.0f));
    for (int v = 0; v < voices; ++v)
    {
        const float norm = voices == 1 ? 0.0f : (static_cast<float> (v) / static_cast<float> (voices - 1) - 0.5f) * 2.0f;
        const float x = cx + norm * halfW;
        const float vh = h * (1.0f - 0.25f * std::fabs (norm));
        const uint32_t col = v == voices / 2 ? T.flow[0] : T.flow[1];
        sb.gradientRect (x - 2.5f, static_cast<float> (midY) - vh, x + 2.5f, static_cast<float> (midY), p.c (col, 235), p.c (col, 40));
        drawGlowNode (p, x, std::max (topY, static_cast<float> (midY) - vh), 2.5f, col, 245);
    }

    const Rect dimR { plot.x, midY + 10, plot.w, std::max (20, plot.bottom() - (midY + 10)) };
    const float dimSpan = static_cast<float> (dimR.w) * 0.45f * (0.15f + 0.85f * std::clamp (s.dimSize, 0.0f, 1.0f));
    const int dimAlpha = static_cast<int> (70.0f + 175.0f * std::clamp (s.dimMix, 0.0f, 1.0f));
    const float barY = static_cast<float> (dimR.y + dimR.h / 2);
    for (int k = 0; k < 3; ++k)
    {
        const float f = static_cast<float> (k + 1) / 3.0f;
        const float bh = static_cast<float> (dimR.h) * (0.30f - 0.06f * static_cast<float> (k));
        const float lx = cx - dimSpan * f, rx = cx + dimSpan * f;
        p.line (lx, barY - bh, lx, barY + bh, 3.0f, p.c (T.flow[0], dimAlpha));
        p.line (rx, barY - bh, rx, barY + bh, 3.0f, p.c (T.flow[0], dimAlpha));
    }
    p.line (cx - dimSpan, barY, cx + dimSpan, barY, 1.5f, p.c (T.flow[0], dimAlpha));
}

}}} // namespace synthyboy_mpc::ui::fxdisp
