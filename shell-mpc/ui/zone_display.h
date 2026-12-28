// SynthyBoy - MPC plugin-drawn layer: the ZONE of an oscillator (ZoneDisplay): the rectangle of keys x velocities it answers to, with a handle on each edge, over a strip of the 128 keys.
// The window is native; the drawing stays inside it.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "core.h"
#include "detail_parts.h"
#include "scalar_curve_editor.h"

namespace synthyboy_mpc { namespace ui {

class ZoneDisplay : public Component
{
public:
    enum Id : int { kKeyLow = 0, kKeyHigh, kVelLow, kVelHigh, kNumIds };
    struct State
    {
        int keyLow = 0, keyHigh = 127;    // oscN.map.key_low / key_high, 0 .. 127
        int velLow = 1, velHigh = 127;    // oscN.map.vel_low / vel_high, 1 .. 127
        bool enabled = true;
    };
    State state;

    Size minSize() const override { return { 500, 240 }; }
    /** The grid of keys (0 .. 128, left to right) and velocities (0 .. 127, bottom to top). */
    Rect plot() const noexcept { return { rect_.x + 32, rect_.y + 20, std::max (0, rect_.w - 64), std::max (0, rect_.h - 108) }; }
    Rect keyStrip() const noexcept { const Rect p = plot(); return { p.x, p.bottom() + 8, p.w, 42 }; }
    bool dragging() const noexcept { return drag_ >= 0; }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, on());
        const Cell cell (sb, rect_);
        const Rect p = plot(), strip = keyStrip();
        if (p.w <= 0 || p.h <= 0)
            return;
        const uint32_t grid = pen.c (T.grid, 255), dim = pen.c (T.textDim, 255);
        for (int i = 0; i <= 4; ++i)
        {
            const float x = static_cast<float> (p.x + p.w * i / 4), y = static_cast<float> (p.y + p.h * i / 4);
            pen.line (x, static_cast<float> (p.y), x, static_cast<float> (p.bottom()), T.hair, grid);
            pen.line (static_cast<float> (p.x), y, static_cast<float> (p.right()), y, T.hair, grid);
        }
        pen.textLeft ({ p.x + 8, p.y + 8, 120, 18 }, "VELOCITY", T.fLabel, dim, T.fMin, T.faceSmall);

        const Rect z = zone();
        if (! z.empty())
        {
            pen.paintX (static_cast<float> (p.x), static_cast<float> (p.right()), T.flow, 51);
            pen.rrect (z, T.rChip, pen.c (T.text, 255));
            pen.paintX (static_cast<float> (p.x), static_cast<float> (p.right()), T.flow, 255);
            pen.rrect (z, T.rChip, pen.c (T.text, 255), 3.0f);
            pen.paintOff();
        }
        // the keys: seven equal white ones to an octave, the black ones over the seams between them
        const float y0 = static_cast<float> (strip.y);
        for (int black = 0; black < 2; ++black)
            for (int k = 0; k < 128; ++k)
            {
                if (isBlack (k) != (black != 0))
                    continue;
                const float x0 = static_cast<float> (keyLeft (k)), x1 = static_cast<float> (keyRight (k));
                if (black != 0)
                    sb.rect (x0, y0, x1, y0 + static_cast<float> (strip.h) * 0.62f, pen.c (T.bg1, 255));
                else
                    sb.rect (x0, y0, x1 - 1.0f, static_cast<float> (strip.bottom()), pen.c (T.text, k >= state.keyLow && k <= state.keyHigh ? 190 : 40));
            }
        for (int k = 0; k < 128; k += 24)
        {
            char name[8];
            scurve::keyName (k, name, sizeof name);
            pen.textLeft ({ keyLeft (k), strip.bottom() + 12, 40, 18 }, name, T.fLabel, dim, T.fMin, T.faceSmall);
        }
        for (int i = 0; i < kNumIds; ++i)
        {
            int hx, hy;
            handle (i, hx, hy);
            detailparts::grip (pen, hx, hy);
        }
    }

    int touchTargets (Rect* out, int max) const override
    {
        int n = 0;
        for (int i = 0; i < kNumIds && n < max; ++i)
        {
            int hx, hy;
            handle (i, hx, hy);
            out[n++] = detailparts::hitBox (rect_, hx, hy);
        }
        return n;
    }

    Change touchDown (int x, int y, double) override
    {
        drag_ = -1;
        captured_ = false;
        if (! on() || ! rect_.contains (x, y))
            return Change::none();
        int best = -1;
        for (int i = 0; i < kNumIds; ++i)
        {
            int hx, hy;
            handle (i, hx, hy);
            const int d = detailparts::hitDistance (rect_, hx, hy, x, y);
            if (d >= 0 && (best < 0 || d < best))
            {
                best = d;
                drag_ = i;
            }
        }
        if (drag_ < 0)
            return Change::none();
        captured_ = true;
        downX_ = x; downY_ = y;
        start_ = last_ = valueOf (drag_);
        return Change::none();
    }

    Change touchMove (int x, int y) override
    {
        const Rect p = plot();
        if (! captured_ || ! on() || drag_ < 0 || p.w <= 0 || p.h <= 0)
            return Change::none();
        const bool keys = drag_ == kKeyLow || drag_ == kKeyHigh;
        const double delta = keys ? (x - downX_) * 128.0 / p.w : (downY_ - y) * 127.0 / p.h;
        int lo = keys ? 0 : 1, hi = 127;
        if (drag_ == kKeyLow) hi = std::max (lo, state.keyHigh);
        if (drag_ == kKeyHigh) lo = std::min (hi, state.keyLow);
        if (drag_ == kVelLow) hi = std::max (lo, state.velHigh);
        if (drag_ == kVelHigh) lo = std::min (hi, state.velLow);
        const int v = std::clamp (start_ + static_cast<int> (std::lround (delta)), lo, hi);
        if (v == last_)
            return Change::none();
        last_ = v;
        return Change::normalised (drag_, v);
    }

    Change touchUp (int, int) override
    {
        captured_ = false;
        drag_ = -1;
        return Change::none();
    }

protected:
    void drawBody (Pen&) const override {}

private:
    bool on() const noexcept { return enabled_ && state.enabled; }
    int valueOf (int id) const noexcept { return id == kKeyLow ? state.keyLow : id == kKeyHigh ? state.keyHigh : id == kVelLow ? state.velLow : state.velHigh; }
    static bool isBlack (int k) noexcept { const int n = k % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
    int keyX (double semitones) const noexcept { const Rect p = plot(); return p.x + static_cast<int> (std::lround (p.w * std::min (semitones, 128.0) / 128.0)); }
    /** The drawn edges of a key. An octave is twelve semitones wide: a black key fills its own semitone, a white one a seventh of the octave. The edges of the zone lie on them. */
    int keyLeft (int k) const noexcept { return keyX (isBlack (k) ? k : k - k % 12 + whiteIndex (k) * 12.0 / 7.0); }
    int keyRight (int k) const noexcept { return keyX (isBlack (k) ? k + 1 : k - k % 12 + (whiteIndex (k) + 1) * 12.0 / 7.0); }
    static int whiteIndex (int k) noexcept { const int n = k % 12; return (n + (n >= 5 ? 1 : 0)) / 2; }
    int velY (int v) const noexcept { const Rect p = plot(); return p.bottom() - static_cast<int> (std::lround (p.h * v / 127.0)); }
    /** Empty where the low end is above the high end (nothing sounds there). */
    Rect zone() const noexcept
    {
        const int x0 = keyLeft (state.keyLow), x1 = keyRight (state.keyHigh), y0 = velY (state.velHigh), y1 = velY (state.velLow - 1);
        return { x0, y0, std::max (0, x1 - x0), std::max (0, y1 - y0) };
    }
    void handle (int id, int& x, int& y) const noexcept
    {
        const int x0 = keyLeft (state.keyLow), x1 = keyRight (state.keyHigh), y0 = velY (state.velHigh), y1 = velY (state.velLow - 1);
        const int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, apart = detailparts::kHit / 2;
        // the handles of a small zone stand off its edges, so that each of the four can be taken
        x = id == kKeyLow ? std::min (x0, cx - apart) : id == kKeyHigh ? std::max (x1, cx + apart) : cx;
        y = id == kVelHigh ? std::min (y0, cy - apart) : id == kVelLow ? std::max (y1, cy + apart) : cy;
        x = std::clamp (x, rect_.x + 10, std::max (rect_.x + 10, rect_.right() - 10));
        y = std::clamp (y, rect_.y + 10, std::max (rect_.y + 10, rect_.bottom() - 10));
    }

    int drag_ = -1, downX_ = 0, downY_ = 0, start_ = 0, last_ = 0;
};

}} // namespace synthyboy_mpc::ui
