// SynthyBoy - MPC plugin-drawn layer: modular FX Flanger comb-response display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct FlangerState { float centerHz = 330.0f, depth = 0.5f, feedback = 0.5f, phaseDeg = 120.0f, mix = 0.5f; };

inline void drawFlanger (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const FlangerState& s, int points)
{
    const theme::Look& T = theme::L();
    drawSubtleGrid (p, plot, 6, 4);
    const float baseY = static_cast<float> (plot.bottom());
    const float fb = std::clamp (s.feedback, -0.98f, 0.98f);
    const float mixN = std::clamp (s.mix, 0.0f, 1.0f);
    const float tauL = 1.0f / std::max (20.0f, s.centerHz * (1.0f + 0.25f * std::clamp (s.depth, 0.0f, 1.0f)));
    const float phaseShift = std::cos (s.phaseDeg * kPi / 180.0f);
    const float tauR = tauL * (1.0f + 0.14f * std::clamp (s.depth, 0.0f, 1.0f) * phaseShift);
    float rowsL[gpu::kMaxCurve], rowsR[gpu::kMaxCurve];
    const int n = std::clamp (points, 32, static_cast<int> (gpu::kMaxCurve));
    for (int i = 0; i < n; ++i)
    {
        const float f = 20.0f * std::pow (1000.0f, static_cast<float> (i) / static_cast<float> (n - 1));
        auto mag = [&] (float tau)
        {
            const float w = 2.0f * kPi * f * tau;
            const float re = 1.0f + fb * std::cos (w), im = -fb * std::sin (w);
            const float dryWet = (1.0f - mixN) + mixN * std::sqrt (re * re + im * im) * 0.5f;
            return std::clamp (dryWet, 0.05f, 1.25f) / 1.25f;
        };
        rowsL[i] = baseY - mag (tauL) * static_cast<float> (plot.h - 6);
        rowsR[i] = baseY - mag (tauR) * static_cast<float> (plot.h - 6);
    }
    sb.curve (rowsR, n, plot.x, plot.w);
    sb.stroke (1.0f, p.c (T.flow[2], 170));
    drawGlowCurve (p, sb, frame, plot, rowsL, n, T.flow[0], 1.6f, baseY, 72, 8);
}

}}} // namespace synthyboy_mpc::ui::fxdisp
