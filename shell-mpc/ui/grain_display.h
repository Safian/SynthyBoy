// SynthyBoy - MPC plugin-drawn layer: the grains of a granular oscillator: GrainWindowDisplay (the loudness of one grain over its length, with the two limits of its randomness) and GrainCloudDisplay (the
// play head and the windows of a few grains over the wave overview). The window function is the engine's (core/granular windowValue). Read only. The window is native; the drawing stays inside it.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "core.h"
#include "detail_parts.h"
#include "sample_region_display.h"
#include "synthyboy/granular/granular.h"

namespace synthyboy_mpc { namespace ui {

namespace grainparts
{
constexpr int kPoints = 200;
/** The rows of one window over `n` points: row = base - value * height. */
inline void windowRows (float* rows, int n, int shape, float amount, float skew, float base, float height) noexcept
{
    const auto s = static_cast<synthyboy::granular::WindowShape> (std::clamp (shape, 0, synthyboy::granular::kNumWindowShapes - 1));
    for (int i = 0; i < n; ++i)
        rows[i] = base - std::clamp (synthyboy::granular::windowValue (s, static_cast<float> (i) / static_cast<float> (n - 1), amount, skew), 0.0f, 1.0f) * height;
}
}

class GrainWindowDisplay : public Component
{
public:
    struct State
    {
        int shape = 0;                                // oscN.gran.window_shape
        float amount = 50.0f, skew = 0.0f;            // oscN.gran.window_amount (%), window_skew (-100 .. 100 %)
        float randAmount = 0.0f, randSkew = 0.0f;     // oscN.gran.rand_window, rand_skew (%)
        bool enabled = true;
    };
    State state;

    Size minSize() const override { return { 300, 160 }; }
    Rect plot() const noexcept { return { rect_.x + 32, rect_.y + 30, std::max (0, rect_.w - 64), std::max (0, rect_.h - 58) }; }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, enabled_ && state.enabled);
        const Cell cell (sb, rect_);
        const Rect p = plot();
        if (p.w <= 0 || p.h <= 0)
            return;
        const uint32_t grid = pen.c (T.grid, 255);
        for (int i = 0; i <= 4; ++i)
        {
            const float x = static_cast<float> (p.x + p.w * i / 4);
            pen.line (x, static_cast<float> (p.y), x, static_cast<float> (p.bottom()), T.hair, grid);
        }
        for (int i = 0; i <= 2; ++i)
        {
            const float y = static_cast<float> (p.y + p.h * i / 2);
            pen.line (static_cast<float> (p.x), y, static_cast<float> (p.right()), y, T.hair, grid);
        }
        float rows[grainparts::kPoints];
        const float x0 = static_cast<float> (p.x), x1 = static_cast<float> (p.right()), base = static_cast<float> (p.bottom()), height = static_cast<float> (p.h);
        const float amount = state.amount * 0.01f, skew = state.skew * 0.01f;
        pen.style (1.0f, true);
        grainparts::windowRows (rows, grainparts::kPoints, state.shape, amount, skew, base, height);
        sb.curve (rows, grainparts::kPoints, p.x, p.w);
        pen.paintX (x0, x1, T.flow, 36);
        sb.fill (base, pen.c (T.text, 255));
        pen.paintX (x0, x1, T.flow, 255);
        sb.stroke (T.curveHi * 0.75f, pen.c (T.text, 255));
        pen.paintOff();
        // the two limits a grain's window can be drawn between (granular.cpp: amount +- half of its random value, skew +- the whole of it)
        if (state.randAmount > 0.0f || state.randSkew > 0.0f)
            for (const float side : { -1.0f, 1.0f })
            {
                grainparts::windowRows (rows, grainparts::kPoints, state.shape, std::clamp (amount + side * state.randAmount * 0.005f, 0.0f, 1.0f),
                                        std::clamp (skew + side * state.randSkew * 0.01f, -1.0f, 1.0f), base, height);
                sb.curve (rows, grainparts::kPoints, p.x, p.w);
                sb.stroke (T.curve * 0.6f, pen.c (T.text, 255));
            }
        pen.style (1.0f, false);
    }

protected:
    void drawBody (Pen&) const override {}
};

class GrainCloudDisplay : public Component
{
public:
    static constexpr int kMaxGrains = 8, kGrainPoints = 48;
    struct State
    {
        float head = 0.0f;                             // the play head, 0 .. 1 of the sample
        float lengthSeconds = 0.625f, rateHz = 12.0f;  // of one grain and of the grains (granular::GrainRates::resolve)
        float sampleSeconds = 0.0f;                    // the length of the sample; 0: no sample, only the head is drawn
        int shape = 0;                                 // oscN.gran.window_shape
        float amount = 50.0f, skew = 0.0f;             // oscN.gran.window_amount (%), window_skew (%)
        bool enabled = true;
    };
    State state;

    Size minSize() const override { return { 300, 160 }; }
    /** The rectangle of the wave overview. */
    Rect plot() const noexcept { return samplePlot (rect_); }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, enabled_ && state.enabled);
        const Cell cell (sb, rect_);
        const Rect p = plot();
        if (p.w <= 1 || p.h <= 0)
            return;
        const float head = std::clamp (state.head, 0.0f, 1.0f), wide = static_cast<float> (p.w - 1);
        const float length = state.sampleSeconds > 0.0f ? std::max (0.0f, state.lengthSeconds) / state.sampleSeconds : 0.0f;
        // as many grains as sound at once, one spawn period apart, the group centred on the head
        const int n = length > 0.0f ? std::clamp (static_cast<int> (std::lround (state.rateHz * state.lengthSeconds)), 1, kMaxGrains) : 0;
        const float step = n > 0 && state.rateHz > 0.0f ? 1.0f / (state.rateHz * state.sampleSeconds) : 0.0f;
        const float first = head - 0.5f * length - 0.5f * step * static_cast<float> (std::max (0, n - 1)), lastEnd = first + step * static_cast<float> (std::max (0, n - 1)) + length;
        if (n > 0)   // the sample away from the grains is dimmed
        {
            const int a = sampleColumn (p, first), b = sampleColumn (p, lastEnd);
            detailparts::veil (pen, rect_, { p.x, p.y, a - p.x, p.h }, 185);
            detailparts::veil (pen, rect_, { b + 1, p.y, p.right() - b - 1, p.h }, 185);
        }
        const float base = static_cast<float> (p.bottom() - 52), height = std::max (0.0f, base - static_cast<float> (p.y + 54));
        {
            const gpu::ScopedClip clip (sb, static_cast<float> (p.x), static_cast<float> (p.y), static_cast<float> (p.right()), static_cast<float> (p.bottom()));
            float rows[kGrainPoints];
            grainparts::windowRows (rows, kGrainPoints, state.shape, state.amount * 0.01f, state.skew * 0.01f, base, height);
            pen.style (1.0f, true);
            for (int i = 0; i < n; ++i)
            {
                const float x = static_cast<float> (p.x) + (first + step * static_cast<float> (i)) * wide;
                sb.curve (rows, kGrainPoints, static_cast<int> (std::lround (x)), std::max (2, static_cast<int> (std::lround (length * wide)) + 1));
                sb.fill (base, pen.c (T.flow[0], 36));
                sb.stroke (T.curve * 0.8f, pen.c (T.flow[0], 255));
            }
            pen.style (1.0f, false);
        }
        const int x = sampleColumn (p, head);
        detailparts::marker (pen, x, p.y, p.bottom(), T.text);
        const bool left = x > p.right() - 100;
        detailparts::markerName (pen, rect_, x, p.y + 6, "PLAY HEAD", left, T.text);
    }

protected:
    void drawBody (Pen&) const override {}
};

}} // namespace synthyboy_mpc::ui
