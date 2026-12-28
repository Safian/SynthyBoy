// SynthyBoy - MPC plugin-drawn layer: modular FX Delay L/R echo-rail display component.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "common.h"

namespace synthyboy_mpc { namespace ui { namespace fxdisp {

/** style: 0 mono, 1 stereo, 2 ping pong, 3 mid ping pong, 4 tap -> delay; offsetL / offsetR scale the two times. */
struct DelayState
{
    float timeMs1 = 300.0f, timeMs2 = 300.0f, feedback = 0.4f;
    int style = 1;
    float offsetL = 1.0f, offsetR = 1.0f;
};

struct DelayEcho
{
    float ms = 0.0f;
    int side = 0;
    float amp = 0.0f;
};

static constexpr int kMaxDelayEchoes = 48;

inline void delayLines (const DelayState& d, float& left, float& right) noexcept
{
    left = std::clamp (d.timeMs1 * d.offsetL, 0.0625f, 4000.0f);
    right = std::clamp ((d.style == 0 ? d.timeMs1 : d.timeMs2) * d.offsetR, 0.0625f, 4000.0f);
}

/** The echoes of a click on both inputs (core/engine/fx/fx_effects.h Delay::process), without the band filter of the loop. */
inline int delayEchoes (const DelayState& d, float spanMs, DelayEcho* out) noexcept
{
    float tl = 0.0f, tr = 0.0f;
    delayLines (d, tl, tr);
    const float fb = std::clamp (d.feedback, 0.0f, 1.0f);
    int n = 0;
    // one row of echoes: the first at `first`, each next one `step` later and `gain` times as loud; bounded per row so that no row takes the places of another
    const auto row = [&] (int side, float first, float step, float gain, float amp)
    {
        for (int k = 0; k < kMaxDelayEchoes / 4 && first <= spanMs && amp >= 0.02f; ++k, first += step, amp *= gain)
            out[n++] = { first, side, amp };
    };
    // Stereo: the longer side has as much less feedback as it repeats more seldom; Ping pong: the loop, when the left time is the longer one
    const float slowL = tl > tr ? std::pow (fb, tl / tr) : fb, slowR = tr > tl ? std::pow (fb, tr / tl) : fb;
    switch (d.style)
    {
        case 2: // the mean of the input goes left, then right, and from there back to the left
            row (0, tl, tl + tr, slowL, 1.0f);
            row (1, tl + tr, tl + tr, slowL, 1.0f);
            break;
        case 3: // the sum through the left time into the loop of the right time; only the loop is heard, in the middle
            row (0, tl + tr, tr, fb, 2.0f);
            row (1, tl + tr, tr, fb, 2.0f);
            break;
        case 4: // one tap at the left time, which also feeds the loop of the right time, both in the middle
            for (int side = 0; side < 2; ++side)
            {
                row (side, tl, 0.0f, 0.0f, 1.41421356f);
                row (side, tl + tr, tr, fb, 1.41421356f);
            }
            break;
        default:
            row (0, tl, tl, d.style == 1 ? slowL : fb, 1.0f);
            row (1, tr, tr, d.style == 1 ? slowR : fb, 1.0f);
            break;
    }
    return n;
}

/** Dual L / R horizontal rails with decaying luminous cyan echo nodes matching the Delay concept screen. */
inline void drawDelay (Pen& p, gpu::SceneBuilder&, const Rect& plot, const DelayState& d)
{
    const theme::Look& T = theme::L();
    float t1 = 0.0f, t2 = 0.0f;
    delayLines (d, t1, t2);
    const float span = std::clamp (std::max (t1, t2) * 5.2f, 500.0f, 8000.0f);

    const int labelW = 24;
    const float railX0 = static_cast<float> (plot.x + labelW);
    const float railX1 = static_cast<float> (plot.right() - 6);
    const float railW = std::max (20.0f, railX1 - railX0);
    const float yL = static_cast<float> (plot.y) + static_cast<float> (plot.h) * 0.34f;
    const float yR = static_cast<float> (plot.y) + static_cast<float> (plot.h) * 0.68f;

    p.textCentered ({ plot.x, static_cast<int> (yL) - 10, labelW - 2, 20 }, "L", T.fLabel, p.c (T.textDim, 235), T.fMin, T.faceLabel);
    p.textCentered ({ plot.x, static_cast<int> (yR) - 10, labelW - 2, 20 }, "R", T.fLabel, p.c (T.textDim, 235), T.fMin, T.faceLabel);

    p.line (railX0, yL, railX1, yL, 1.3f, p.c (T.flow[0], 105));
    p.line (railX0, yR, railX1, yR, 1.3f, p.c (T.flow[0], 105));

    DelayEcho echoes[kMaxDelayEchoes];
    const int n = delayEchoes (d, span, echoes);
    float scale = 1.0f;
    for (int i = 0; i < n; ++i)
        scale = std::max (scale, std::fabs (echoes[i].amp));

    for (int i = 0; i < n; ++i)
    {
        const DelayEcho& e = echoes[i];
        if (e.ms >= span || std::fabs (e.amp) < 0.02f)
            continue;
        const float norm = std::clamp (std::fabs (e.amp) / scale, 0.08f, 1.0f);
        const float x = railX0 + (e.ms / span) * railW;
        const float y = e.side == 0 ? yL : yR;
        const uint32_t col = e.amp < 0.0f ? T.flow[2] : T.flow[0];
        const float coreR = 1.8f + 3.6f * std::sqrt (norm);
        const int alpha = std::clamp (static_cast<int> (95.0f + 160.0f * norm), 80, 255);
        drawGlowNode (p, x, y, coreR, col, alpha);
    }
}

}}} // namespace synthyboy_mpc::ui::fxdisp
