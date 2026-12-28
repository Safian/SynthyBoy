// SynthyBoy - MPC plugin-drawn layer: the REMAP of a wavetable oscillator (RemapDisplay): the frame position that comes in (across) and the one that plays (up). Read only.
// The window is native; the drawing stays inside it.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "core.h"

namespace synthyboy_mpc { namespace ui {

class RemapDisplay : public Component
{
public:
    static constexpr int kMaxPoints = 64;
    struct State
    {
        int count = 0;                                    // 0: a slot without a drawn curve, the identity
        float x[kMaxPoints] = {}, y[kMaxPoints] = {};     // 0 .. 1, x rising
        float position = -1.0f;                           // the frame position that comes in, 0 .. 1 (-1: not shown)
        bool enabled = true;                              // off: the frame position passes unchanged
    };
    State state;

    Size minSize() const override { return { 240, 160 }; }
    Rect plot() const noexcept { return { rect_.x + 20, rect_.y + 34, std::max (0, rect_.w - 40), std::max (0, rect_.h - 70) }; }

    /** What the curve makes of the position t. */
    float valueAt (float t) const noexcept
    {
        const int n = std::min (state.count, kMaxPoints);
        if (n < 2)
            return t;
        if (t <= state.x[0])
            return state.y[0];
        for (int i = 1; i < n; ++i)
            if (t <= state.x[i])
            {
                const float width = state.x[i] - state.x[i - 1];
                return width > 0.0f ? state.y[i - 1] + (state.y[i] - state.y[i - 1]) * (t - state.x[i - 1]) / width : state.y[i];
            }
        return state.y[n - 1];
    }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, enabled_ && state.enabled);
        const Cell cell (sb, rect_);
        const Rect p = plot();
        if (p.w <= 0 || p.h <= 0)
            return;
        const uint32_t grid = pen.c (T.grid, 255), dim = pen.c (T.textDim, 255);
        const float x0 = static_cast<float> (p.x), x1 = static_cast<float> (p.right()), y0 = static_cast<float> (p.y), y1 = static_cast<float> (p.bottom());
        for (int i = 0; i <= 4; ++i)
        {
            const float x = static_cast<float> (p.x + p.w * i / 4), y = static_cast<float> (p.y + p.h * i / 4);
            pen.line (x, y0, x, y1, T.hair, grid);
            pen.line (x0, y, x1, y, T.hair, grid);
        }
        pen.textLeft ({ p.x, p.y - 26, 160, 20 }, "FRAME OUT", T.fLabel, dim, T.fMin, T.faceSmall);
        pen.textRight ({ p.right() - 160, p.bottom() + 10, 160, 20 }, "FRAME IN", T.fLabel, dim, T.fMin, T.faceSmall);
        const auto px = [&] (float t) { return x0 + std::clamp (t, 0.0f, 1.0f) * (x1 - x0); };
        const auto py = [&] (float t) { return y1 - std::clamp (t, 0.0f, 1.0f) * (y1 - y0); };
        pen.style (1.0f, true);
        pen.paintX (x0, x1, T.flow, 255);
        const int n = std::min (state.count, kMaxPoints);
        if (n < 2)
            pen.line (x0, y1, x1, y0, T.curveHi, pen.c (T.text, 255));
        else
        {
            pen.line (x0, py (state.y[0]), px (state.x[0]), py (state.y[0]), T.curveHi, pen.c (T.text, 255));
            for (int i = 1; i < n; ++i)
                pen.line (px (state.x[i - 1]), py (state.y[i - 1]), px (state.x[i]), py (state.y[i]), T.curveHi, pen.c (T.text, 255));
            pen.line (px (state.x[n - 1]), py (state.y[n - 1]), x1, py (state.y[n - 1]), T.curveHi, pen.c (T.text, 255));
        }
        pen.paintOff();
        pen.style (1.0f, false);
        if (state.position >= 0.0f)
        {
            const float x = px (state.position), y = py (state.enabled ? valueAt (state.position) : state.position);
            pen.line (x, y1, x, y, T.curveHi, dim);
            pen.disc (x, y, 6.0f, pen.c (T.text, 255));
        }
    }

protected:
    void drawBody (Pen&) const override {}
};

}} // namespace synthyboy_mpc::ui
