// SynthyBoy - MPC plugin-drawn layer: what lies over the spectrum picture of a spectral oscillator (BandDisplay): the LOW and HIGH ends of its band with their handles, the parts outside dimmed, the
// filter curve, the frequency labels. The spectrum is ui::display::draw with `Data::area` = plot() and Part::Data: its axis is logarithmic, 20 Hz .. 20 kHz. The window is native.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "core.h"
#include "detail_parts.h"

namespace synthyboy_mpc { namespace ui {

class BandDisplay : public Component
{
public:
    enum Id : int { kLow = 0, kHigh, kNumIds };
    struct State
    {
        float low = 20.0f, high = 20000.0f;   // oscN.spec.freq_lo / freq_hi (Hz)
        // the filter curve (null / fewer than 2 points: none): x = the place on the frequency axis 0 .. 1 (rising, the shift of the filter CUT already applied), y = 0 .. 1 bottom to top
        const float* curveX = nullptr;
        const float* curveY = nullptr;
        int numCurve = 0;
        bool enabled = true;
    };
    State state;

    Size minSize() const override { return { 300, 160 }; }
    Rect plot() const noexcept { return { rect_.x + 20, rect_.y + 20, std::max (0, rect_.w - 40), std::max (0, rect_.h - 56) }; }
    bool dragging() const noexcept { return drag_ >= 0; }

    /** The place 0 .. 1 of a frequency on the axis, and the frequency of a place. */
    static float placeOf (float hz) noexcept { return std::clamp (std::log (std::max (20.0f, hz) / 20.0f) / std::log (1000.0f), 0.0f, 1.0f); }
    static float frequencyOf (float place) noexcept { return 20.0f * std::pow (1000.0f, std::clamp (place, 0.0f, 1.0f)); }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, on());
        const Cell cell (sb, rect_);
        const Rect p = plot();
        if (p.w <= 1 || p.h <= 0)
            return;
        const uint32_t grid = pen.c (T.grid, 255), dim = pen.c (T.textDim, 255);
        static const char* const kLabels[4] = { "20 Hz", "200 Hz", "2 kHz", "20 kHz" };
        for (int i = 0; i < 4; ++i)
        {
            const int x = column (static_cast<float> (i) / 3.0f);
            pen.line (static_cast<float> (x), static_cast<float> (p.y), static_cast<float> (x), static_cast<float> (p.bottom()), T.hair, grid);
            const Rect box { x - (i == 0 ? 0 : i == 3 ? 60 : 30), p.bottom() + 12, 60, 18 };
            if (i == 0)
                pen.textLeft (box, kLabels[i], T.fLabel, dim, T.fMin, T.faceSmall);
            else if (i == 3)
                pen.textRight (box, kLabels[i], T.fLabel, dim, T.fMin, T.faceSmall);
            else
                pen.textCentered (box, kLabels[i], T.fLabel, dim, T.fMin, T.faceSmall);
        }
        const int lo = column (placeOf (state.low)), hi = column (placeOf (state.high));
        detailparts::veil (pen, rect_, { p.x, p.y, lo - p.x, p.h }, 165);
        detailparts::veil (pen, rect_, { hi + 1, p.y, p.right() - hi - 1, p.h }, 165);
        if (state.curveX != nullptr && state.curveY != nullptr && state.numCurve >= 2)
        {
            const auto px = [&] (int i) { return static_cast<float> (p.x) + std::clamp (state.curveX[i], 0.0f, 1.0f) * static_cast<float> (p.w - 1); };
            const auto py = [&] (int i) { return static_cast<float> (p.bottom()) - std::clamp (state.curveY[i], 0.0f, 1.0f) * static_cast<float> (p.h); };
            pen.style (1.0f, true);
            for (int i = 1; i < state.numCurve; ++i)
                pen.line (px (i - 1), py (i - 1), px (i), py (i), T.curve * 1.2f, pen.c (T.text, 230));
            pen.style (1.0f, false);
        }
        detailparts::marker (pen, lo, p.y - 4, p.bottom(), T.text);
        detailparts::marker (pen, hi, p.y - 4, p.bottom(), T.text);
        detailparts::markerName (pen, rect_, lo, p.y + 2, "LOW", false, T.text);
        detailparts::markerName (pen, rect_, hi, p.y + 2, "HIGH", true, T.text);
        for (int i = 0; i < kNumIds; ++i)
        {
            int x, y;
            handle (i, x, y);
            detailparts::grip (pen, x, y);
        }
    }

    int touchTargets (Rect* out, int max) const override
    {
        int n = 0;
        for (int i = 0; i < kNumIds && n < max; ++i)
        {
            int x, y;
            handle (i, x, y);
            out[n++] = detailparts::hitBox (rect_, x, y);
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
            if (d >= 0 && (best < 0 || d < best || (d == best && i == kHigh && x > hx)))
            {
                best = d;
                drag_ = i;
            }
        }
        if (drag_ < 0)
            return Change::none();
        captured_ = true;
        downX_ = x;
        from_ = placeOf (drag_ == kLow ? state.low : state.high);
        last_ = std::round (drag_ == kLow ? state.low : state.high);
        return Change::none();
    }

    Change touchMove (int x, int) override
    {
        const Rect p = plot();
        if (! captured_ || ! on() || drag_ < 0 || p.w < 2)
            return Change::none();
        // the two ends do not pass each other
        const float lo = drag_ == kHigh ? placeOf (state.low) : 0.0f, hi = drag_ == kLow ? placeOf (state.high) : 1.0f;
        const float place = std::clamp (from_ + static_cast<float> (x - downX_) / static_cast<float> (p.w - 1), lo, std::max (lo, hi));
        const float hz = std::clamp (std::round (frequencyOf (place)), 20.0f, 20000.0f);
        if (hz == last_)
            return Change::none();
        last_ = hz;
        return Change::normalised (drag_, hz);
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
    int column (float place) const noexcept { const Rect p = plot(); return p.x + static_cast<int> (std::lround (place * static_cast<float> (std::max (0, p.w - 1)))); }
    void handle (int id, int& x, int& y) const noexcept
    {
        x = column (placeOf (id == kLow ? state.low : state.high));
        y = plot().bottom() - 14;
    }

    int drag_ = -1, downX_ = 0;
    float from_ = 0.0f, last_ = 0.0f;
};

}} // namespace synthyboy_mpc::ui
