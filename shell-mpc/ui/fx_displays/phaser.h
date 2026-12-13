// SynthyBoy - MPC plugin-drawn layer: modular FX Phaser allpass-notch display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct PhaserState { float centerHz = 2000.0f, depthSt = 24.0f, depth2St = 0.0f, blend = 0.5f, feedback = 0.5f, phaseDeg = 120.0f, mix = 0.5f; };

inline void drawPhaser (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const PhaserState& s, int points)
{
    const theme::Look& T = theme::L();
    drawSubtleGrid (p, plot, 6, 4);
    const float baseY = static_cast<float> (plot.bottom());
    const float centerLog = std::clamp (std::log10 (std::max (s.centerHz, 20.0f) / 20.0f) / 3.0f, 0.05f, 0.95f);
    const float span = 0.06f + 0.24f * std::clamp (s.depthSt / 48.0f, 0.0f, 1.0f);
    const float shift2 = (s.depth2St / 48.0f) * 0.14f;
    const float notchQ = 18.0f + 36.0f * std::clamp (s.feedback, 0.0f, 1.0f);
    const float depthScale = (0.35f + 0.65f * std::clamp (s.blend, 0.0f, 1.0f)) * std::clamp (s.mix, 0.0f, 1.0f);
    const float stereoOffset = 0.03f * std::sin (s.phaseDeg * kPi / 180.0f);
    float rowsL[gpu::kMaxCurve], rowsR[gpu::kMaxCurve];
    const int n = std::clamp (points, 32, static_cast<int> (gpu::kMaxCurve));
    for (int i = 0; i < n; ++i)
    {
        const float u = static_cast<float> (i) / static_cast<float> (n - 1);
        auto resp = [&] (float cShift)
        {
            float dip = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                const float nf = centerLog + cShift + (static_cast<float> (k) - 1.5f) * (span * 0.5f) + (k >= 2 ? shift2 : 0.0f);
                const float d = (u - nf) * notchQ;
                dip = std::max (dip, std::exp (-d * d));
            }
            const float level = std::clamp (0.85f - 0.72f * depthScale * dip, 0.06f, 0.95f);
            return baseY - level * static_cast<float> (plot.h - 6);
        };
        rowsL[i] = resp (0.0f);
        rowsR[i] = resp (stereoOffset);
    }
    sb.curve (rowsR, n, plot.x, plot.w);
    sb.stroke (1.0f, p.c (T.flow[2], 170));
    drawGlowCurve (p, sb, frame, plot, rowsL, n, T.flow[0], 1.6f, baseY, 72, 8);
}

}}} // namespace synthyboy_mpc::ui::fxdisp
