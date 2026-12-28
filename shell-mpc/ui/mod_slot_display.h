// SynthyBoy - MPC plugin-drawn layer: the two panes of the window of a modulation slot. SHAPE: the output of the slot over the input of its source (CURVE, POLARITY, AMOUNT) beside the straight
// line. TIME: a step of the source and what DELAY, RISE and FALL make of it. The window itself is native; the places are mod_slot_layout.h; the laws are the engine's (core/engine/matrix/mod_shape.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "core.h"
#include "mod_slot_layout.h"
#include "theme.h"
#include "../../core/engine/dsp/util.h"
#include "../../core/engine/matrix/mod_shape.h"

namespace synthyboy_mpc { namespace ui {

struct ModSlotDisplay
{
    static constexpr int kCurvePoints = 96, kTimePoints = 196;

    struct State
    {
        char source[24] {};
        float amount = 0.0f;                               // -1 .. 1: what the route takes of the range of the target at the full source value
        bool bipolar = false;
        float power = 0.0f;                                // the exponent of the CURVE knob (classicMatrixExponent), unused with a drawn curve
        bool drawn = false;                                // the slot has a drawn curve in the content
        std::array<float, kCurvePoints + 1> curve {};      // the drawn curve over the input 0 .. 1
        float delaySec = 0.0f, riseMs = 0.0f, fallMs = 0.0f;
    };

    /** The output of the slot for the source value `x` (0 .. 1) as a share of the full range: the drawn curve or the CURVE knob, POLARITY, AMOUNT (the law of ModMatrix::evaluate). */
    static float output (const State& s, float x) noexcept
    {
        float shaped = x;
        if (s.drawn)
            shaped = s.curve[static_cast<size_t> (std::lround (std::clamp (x, 0.0f, 1.0f) * kCurvePoints))];
        else
            shaped = synthyboy::synth::powerShape (x, -s.power);
        return (s.bipolar ? shaped - 0.5f : shaped) * s.amount;
    }

    /** The times of the TIME pane in seconds: the source steps up at the note on (0) and down at `off`; the pane ends at `end`. */
    struct Span { float off = 0.0f, end = 0.0f; };
    static Span span (const State& s) noexcept
    {
        const float rise = s.riseMs * 0.001f, fall = s.fallMs * 0.001f;
        const float core = std::max ({ s.delaySec + rise, fall, 0.2f });
        Span t;
        t.off = std::max (s.delaySec + 1.2f * rise, 0.8f * core);
        const float need = t.off + std::max (1.2f * fall, 0.4f * core);
        const float unit = std::pow (10.0f, std::floor (std::log10 (need)));
        for (const float step : { 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f, 10.0f })
            if ((t.end = step * unit) >= need)
                break;
        return t;
    }

    /** `top`: the row of the screen the tab starts at. */
    static void draw (gpu::SceneBuilder& sb, const State& s, int top)
    {
        const auto at = [top] (Rect r) { r.y += top; return r; };
        Pen pen (sb, true);
        const auto& T = theme::L();
        const Rect window = at (modslotlayout::kWindow), shape = at (modslotlayout::kShapeGraph), time = at (modslotlayout::kTimeGraph);
        const Cell cell (sb, window.inset (4));
        const uint32_t dim = pen.c (T.textDim, 255);
        const int split = (shape.right() + time.x) / 2;
        pen.line (static_cast<float> (split), static_cast<float> (window.y + 14), static_cast<float> (split), static_cast<float> (window.bottom() - 14), T.hair, pen.c (T.grid, 255));
        pen.textLeft ({ window.x + 20, window.y + 10, 120, 22 }, "SHAPE", T.fLabel, dim, T.fMin, T.faceLabel);
        pen.textLeft ({ split + 20, window.y + 10, 120, 22 }, "TIME", T.fLabel, dim, T.fMin, T.faceLabel);
        grid (pen, shape);
        grid (pen, time);
        drawShape (pen, s, shape);
        drawTime (pen, s, time);
    }

private:
    static void grid (Pen& pen, const Rect& r)
    {
        const auto& T = theme::L();
        const uint32_t ink = pen.c (T.grid, 255);
        for (int i = 0; i <= 4; ++i)
        {
            const float x = static_cast<float> (r.x + r.w * i / 4);
            pen.line (x, static_cast<float> (r.y), x, static_cast<float> (r.bottom()), T.hair, ink);
        }
        for (int i = 0; i <= 2; ++i)
        {
            const float y = static_cast<float> (r.y + r.h * i / 2);
            pen.line (static_cast<float> (r.x), y, static_cast<float> (r.right()), y, T.hair, ink);
        }
    }

    static void dashed (Pen& pen, float x0, float y0, float x1, float y1, uint32_t ink)
    {
        const auto& T = theme::L();
        const float length = std::hypot (x1 - x0, y1 - y0), dash = 6.0f;
        for (float d = 0.0f; d < length; d += 2.0f * dash)
        {
            const float a = d / length, b = std::min (d + dash, length) / length;
            pen.line (x0 + (x1 - x0) * a, y0 + (y1 - y0) * a, x0 + (x1 - x0) * b, y0 + (y1 - y0) * b, T.hair, ink);
        }
    }

    /** `points` + 1 values of `value` (0 .. 1, 0 at the bottom of `r`) over the width of `r`, in the flow colours. */
    template <class Value>
    static void trace (Pen& pen, const Rect& r, int points, const Value& value)
    {
        const auto& T = theme::L();
        pen.paintX (static_cast<float> (r.x), static_cast<float> (r.right()), T.flow, 255);
        pen.style (1.0f, true);
        const uint32_t ink = pen.c (T.text, 255);
        const float x0 = static_cast<float> (r.x), y0 = static_cast<float> (r.bottom()), w = static_cast<float> (r.w), h = static_cast<float> (r.h);
        float x = x0, y = y0 - h * value (0);
        for (int i = 1; i <= points; ++i)
        {
            const float nx = x0 + w * static_cast<float> (i) / static_cast<float> (points), ny = y0 - h * value (i);
            pen.line (x, y, nx, ny, T.curveHi, ink);
            x = nx;
            y = ny;
        }
        pen.style (1.0f, false);
        pen.paintOff();
    }

    static void drawShape (Pen& pen, const State& s, const Rect& r)
    {
        const auto& T = theme::L();
        const uint32_t dim = pen.c (T.textDim, 255);
        // the pane spans the whole range a route of this polarity and direction moves through: 0 .. 1, -1 .. 0 or -0.5 .. 0.5 of |AMOUNT|
        const float size = std::fabs (s.amount), sign = s.amount < 0.0f ? -1.0f : 1.0f, low = s.bipolar ? -0.5f : s.amount < 0.0f ? -1.0f : 0.0f;
        const auto place = [&] (float v) { return std::clamp ((size > 0.0f ? v / size : 0.0f) - low, 0.0f, 1.0f); };
        const float zero = s.bipolar ? 0.5f : 0.0f;
        const auto y = [&] (float share) { return static_cast<float> (r.bottom()) - static_cast<float> (r.h) * share; };
        dashed (pen, static_cast<float> (r.x), y (place (-zero * sign * size)), static_cast<float> (r.right()), y (place ((1.0f - zero) * sign * size)), dim);
        trace (pen, r, kCurvePoints, [&] (int i) { return place (output (s, static_cast<float> (i) / kCurvePoints)); });
        char amount[32];
        std::snprintf (amount, sizeof amount, "%+d%% OF THE RANGE", static_cast<int> (std::lround (s.amount * 100.0f)));
        const Rect ends { r.x, r.bottom() + 5, r.w, 18 };
        pen.textLeft ({ ends.x, ends.y, ends.w / 2, ends.h }, s.source, T.fSmall, dim, T.fMin, T.faceSmall);
        pen.textRight ({ ends.x + ends.w / 2, ends.y, ends.w / 2, ends.h }, amount, T.fSmall, dim, T.fMin, T.faceSmall);
    }

    static void drawTime (Pen& pen, const State& s, const Rect& r)
    {
        const auto& T = theme::L();
        const uint32_t dim = pen.c (T.textDim, 255);
        const Span t = span (s);
        const float lead = 0.06f * t.end, total = t.end + lead, height = 0.94f;
        const auto x = [&] (float seconds) { return static_cast<float> (r.x) + static_cast<float> (r.w) * (seconds + lead) / total; };
        const float low = static_cast<float> (r.bottom()), high = low - height * static_cast<float> (r.h);
        dashed (pen, x (-lead), low, x (0.0f), low, dim);
        dashed (pen, x (0.0f), low, x (0.0f), high, dim);
        dashed (pen, x (0.0f), high, x (t.off), high, dim);
        dashed (pen, x (t.off), high, x (t.off), low, dim);
        dashed (pen, x (t.off), low, x (t.end), low, dim);
        // the slew runs from the note on; DELAY only closes the output until then (ModMatrix::evaluate)
        std::array<float, kTimePoints + 1> out {};
        const float step = total / kTimePoints;
        float held = 0.0f, last = 0.0f;
        for (int i = 0; i <= kTimePoints; ++i)
        {
            const float now = static_cast<float> (i) * step - lead;
            if (now > 0.0f)
            {
                const float to = now <= t.off ? 1.0f : 0.0f, ms = to > held ? s.riseMs : s.fallMs, dt = std::min (step, now - last);
                held = ms > 0.0f ? held + (to - held) * synthyboy::synth::modSlewAlpha (dt, ms) : to;
                last = now;
            }
            out[static_cast<size_t> (i)] = now > 0.0f && now >= s.delaySec ? held * height : 0.0f;
        }
        trace (pen, r, kTimePoints, [&] (int i) { return out[static_cast<size_t> (i)]; });
        char end[24];
        if (t.end < 1.0f)
            std::snprintf (end, sizeof end, "%d ms", static_cast<int> (std::lround (t.end * 1000.0f)));
        else
            std::snprintf (end, sizeof end, "%g s", static_cast<double> (t.end));
        const Rect ends { r.x, r.bottom() + 5, r.w, 18 };
        pen.textLeft ({ ends.x, ends.y, ends.w / 2, ends.h }, "NOTE ON", T.fSmall, dim, T.fMin, T.faceSmall);
        pen.textRight ({ ends.x + ends.w / 2, ends.y, ends.w / 2, ends.h }, end, T.fSmall, dim, T.fMin, T.faceSmall);
    }
};

}} // namespace synthyboy_mpc::ui
