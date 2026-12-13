// SynthyBoy - MPC plugin-drawn layer: modular FX Chorus layered-wave display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

struct ChorusState
{
    int voices = 4;
    float rateHz = 0.4f, depth = 0.5f, feedback = 0.4f, delay1Ms = 2.0f, delay2Ms = 8.0f, cutoffHz = 260.0f, spread = 1.0f, mix = 0.5f;
};

/** Multi-voice layered glowing cyan sine ribbons matching the Chorus concept screen. */
inline void drawChorus (Pen& p, gpu::SceneBuilder& sb, const Rect& frame, const Rect& plot, const ChorusState& s, int points)
{
    const theme::Look& T = theme::L();
    const int n = std::clamp (points, 32, static_cast<int> (gpu::kMaxCurve));
    const int ribbons = std::clamp (s.voices + 2, 4, 7);
    const float depthN = std::clamp (s.depth, 0.0f, 1.0f);
    const float mixN = std::clamp (s.mix, 0.0f, 1.0f);
    const float fbN = std::clamp (std::fabs (s.feedback), 0.0f, 1.0f);
    const float delayDiff = std::clamp (std::fabs (s.delay2Ms - s.delay1Ms) / 16.0f, 0.08f, 1.0f);
    const float midY = static_cast<float> (plot.y) + static_cast<float> (plot.h) * 0.5f;
    const float maxAmp = static_cast<float> (plot.h) * (0.20f + 0.24f * depthN) * (0.45f + 0.55f * mixN);
    const float cycles = 1.65f + 0.35f * std::clamp (s.rateHz / 5.0f, 0.0f, 1.0f);
    const float phaseSpread = 0.35f + 0.85f * delayDiff + 0.35f * fbN;

    float rows[gpu::kMaxCurve];
    const int centerIdx = ribbons / 2;

    // Back ribbons first, front-most centre ribbon last with glow
    for (int r = 0; r < ribbons; ++r)
    {
        if (r == centerIdx)
            continue;
        const float rel = ribbons <= 1 ? 0.0f : (static_cast<float> (r) / static_cast<float> (ribbons - 1) - 0.5f) * 2.0f;
        const float dist = std::fabs (rel);
        const float phase = rel * phaseSpread;
        const float amp = maxAmp * (1.0f - 0.16f * dist);
        const float yShift = rel * static_cast<float> (plot.h) * 0.055f;
        for (int i = 0; i < n; ++i)
        {
            const float u = static_cast<float> (i) / static_cast<float> (n - 1);
            const float env = std::sin (kPi * u);
            const float w = std::sin (2.0f * kPi * cycles * u + phase);
            rows[i] = midY + yShift - amp * (0.28f + 0.72f * env) * w;
        }
        const int alpha = std::clamp (static_cast<int> (165.0f - 95.0f * dist), 45, 190);
        sb.curve (rows, n, plot.x, plot.w);
        sb.stroke (1.0f + 0.35f * (1.0f - dist), p.c (T.flow[0], alpha));
    }

    // Primary centre ribbon with soft translucent gradient fill + glow
    for (int i = 0; i < n; ++i)
    {
        const float u = static_cast<float> (i) / static_cast<float> (n - 1);
        const float env = std::sin (kPi * u);
        rows[i] = midY - maxAmp * (0.32f + 0.68f * env) * std::sin (2.0f * kPi * cycles * u);
    }
    drawGlowCurve (p, sb, frame, plot, rows, n, T.flow[0], 1.7f, midY, 54, 6);
}

}}} // namespace synthyboy_mpc::ui::fxdisp
