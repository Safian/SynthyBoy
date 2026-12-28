// SynthyBoy - MPC plugin-drawn layer: what lies over the wave overview of a sample: SampleRegionDisplay (the region, the loop and its crossfade, with their handles) and SliceDisplay (the slices with the
// name of each one's key). The overview is ui::display::draw with `Data::area` = the plot() of the component and Part::Data; the window is native; the drawing stays inside it.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "core.h"
#include "detail_parts.h"
#include "scalar_curve_editor.h"

namespace synthyboy_mpc { namespace ui {

/** The rectangle of the wave overview in the window. */
inline Rect samplePlot (const Rect& window) noexcept { return { window.x + 16, window.y + 16, std::max (0, window.w - 32), std::max (0, window.h - 32) }; }
/** The column of the place t (0 .. 1 of the sample), the same as the overview's. */
inline int sampleColumn (const Rect& plot, float t) noexcept { return plot.x + static_cast<int> (std::lround (std::clamp (t, 0.0f, 1.0f) * static_cast<float> (std::max (0, plot.w - 1)))); }

class SampleRegionDisplay : public Component
{
public:
    enum Id : int { kStart = 0, kEnd, kLoopStart, kLoopEnd, kNumIds };
    struct State
    {
        float start = 0.0f, end = 100.0f;                 // oscN.sample.start / end (%)
        float loopStart = 0.0f, loopEnd = 100.0f;         // oscN.sample.loop_start / loop_end (%)
        float loopXfade = 0.0f;                           // oscN.sample.loop_xfade (%); 0 where the engine has no crossfade (Reverse loop)
        bool loopOn = false;                              // loop_mode != 0
        bool enabled = true;
    };
    State state;

    Size minSize() const override { return { 300, 160 }; }
    Rect plot() const noexcept { return samplePlot (rect_); }
    bool dragging() const noexcept { return drag_ >= 0; }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, on());
        const Cell cell (sb, rect_);
        const Rect p = plot();
        if (p.w <= 0 || p.h <= 0)
            return;
        const int xs = column (state.start * 0.01f), xe = column (state.end * 0.01f);
        const int from = std::min (xs, xe), to = std::max (xs, xe);
        detailparts::veil (pen, rect_, { p.x, p.y, from - p.x, p.h }, 200);
        detailparts::veil (pen, rect_, { to + 1, p.y, p.right() - to - 1, p.h }, 200);
        if (state.loopOn)
        {
            const Loop l = loop();
            const int a = column (l.lo), b = column (l.hi);
            pen.rect (a, p.y, b, p.bottom(), pen.c (T.flow[0], 30));
            const float xfade = std::clamp (state.loopXfade * 0.01f, 0.0f, 0.49f);
            if (xfade > 0.0f && l.hi > l.lo)
                pen.line (static_cast<float> (column (l.hi - xfade * (l.hi - l.lo))), static_cast<float> (p.bottom()), static_cast<float> (b), static_cast<float> (p.y + 34), T.curveHi, pen.c (T.flow[0], 200));
            detailparts::marker (pen, a, p.y, p.bottom(), T.flow[0]);
            detailparts::marker (pen, b, p.y, p.bottom(), T.flow[0]);
            // the name stands below START's where the two lines are near
            detailparts::markerName (pen, rect_, a, p.y + (std::abs (a - xs) < 70 ? 26 : 6), "LOOP", false, T.flow[0]);
        }
        detailparts::marker (pen, xs, p.y, p.bottom(), T.text);
        detailparts::marker (pen, xe, p.y, p.bottom(), T.text);
        detailparts::markerName (pen, rect_, xs, p.y + 6, "START", false, T.text);
        detailparts::markerName (pen, rect_, xe, p.y + 6, "END", true, T.text);
        for (int i = 0; i < kNumIds; ++i)
            if (i < kLoopStart || state.loopOn)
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
            if (i < kLoopStart || state.loopOn)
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
            if (i >= kLoopStart && ! state.loopOn)
                continue;
            int hx, hy;
            handle (i, hx, hy);
            const int d = detailparts::hitDistance (rect_, hx, hy, x, y);
            const bool side = (i == kEnd || i == kLoopEnd) && x > hx;   // two handles on each other: the side of the finger chooses
            if (d >= 0 && (best < 0 || d < best || (d == best && side)))
            {
                best = d;
                drag_ = i;
            }
        }
        if (drag_ < 0)
            return Change::none();
        captured_ = true;
        downX_ = x;
        const Loop l = loop();
        // the bounds of the drag, in places of the sample: the two ends of a pair do not pass each other
        const float s = state.start * 0.01f, e = state.end * 0.01f;
        switch (drag_)
        {
            case kStart: lo_ = 0.0f; hi_ = std::max (s, e); from_ = s; break;
            case kEnd: lo_ = std::min (s, e); hi_ = 1.0f; from_ = e; break;
            case kLoopStart: lo_ = std::min (s, e); hi_ = l.hi; from_ = l.lo; break;
            default: lo_ = l.lo; hi_ = std::max (s, e); from_ = l.hi; break;
        }
        swapped_ = l.swapped;
        last_ = paramOf (from_);
        return Change::none();
    }

    Change touchMove (int x, int) override
    {
        const Rect p = plot();
        if (! captured_ || ! on() || drag_ < 0 || p.w < 2)
            return Change::none();
        const float place = std::clamp (from_ + static_cast<float> (x - downX_) / static_cast<float> (p.w - 1), lo_, std::max (lo_, hi_));
        const float v = paramOf (place);
        if (v == last_)
            return Change::none();
        last_ = v;
        // a loop whose ends stand the other way round: the marker on the left is the END parameter
        const int id = drag_ >= kLoopStart && swapped_ ? (drag_ == kLoopStart ? kLoopEnd : kLoopStart) : drag_;
        return Change::normalised (id, v);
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
    /** The loop as the voice plays it (sample_voice.cpp loopBounds): places of the sample, in order and inside the region. */
    struct Loop { float lo, hi; bool swapped; };
    Loop loop() const noexcept
    {
        const float s = state.start * 0.01f, e = state.end * 0.01f;
        float a = state.loopStart * 0.01f, b = state.loopEnd * 0.01f;
        const bool swapped = b < a;
        if (swapped)
            std::swap (a, b);
        const float first = std::min (s, e), lastPlace = std::max (s, e);
        return { std::clamp (a, first, lastPlace), std::clamp (b, first, lastPlace), swapped };
    }
    /** The parameter (%, two decimals) that puts the dragged marker at `place`. */
    static float paramOf (float place) noexcept { return std::round (place * 10000.0f) / 100.0f; }
    bool on() const noexcept { return enabled_ && state.enabled; }
    int column (float t) const noexcept { return sampleColumn (plot(), t); }
    /** The handles stand at the foot of their lines; a loop handle that would lie on a region handle stands one touch box higher. */
    void handle (int id, int& x, int& y) const noexcept
    {
        const Rect p = plot();
        const int foot = p.bottom() - 14;
        const int xs = column (state.start * 0.01f), xe = column (state.end * 0.01f);
        y = foot;
        if (id == kStart || id == kEnd)
        {
            x = id == kStart ? xs : xe;
            return;
        }
        const Loop l = loop();
        x = column (id == kLoopStart ? l.lo : l.hi);
        if (std::abs (x - xs) < detailparts::kHit || std::abs (x - xe) < detailparts::kHit)
            y = foot - detailparts::kHit;
    }

    int drag_ = -1, downX_ = 0;
    float from_ = 0.0f, lo_ = 0.0f, hi_ = 1.0f, last_ = 0.0f;
    bool swapped_ = false;
};

/** The slices of a sample: read only. */
class SliceDisplay : public Component
{
public:
    static constexpr int kMaxSlices = 128;
    struct State
    {
        int count = 0;
        float cut[kMaxSlices] = {};   // the start of each slice, 0 .. 1 of the sample, rising
        int selected = -1;            // the selected or sounding slice (-1: none)
        int firstKey = 36;            // oscN.sample.slice_root
        bool enabled = true;
    };
    State state;

    Size minSize() const override { return { 300, 160 }; }
    Rect plot() const noexcept { return samplePlot (rect_); }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, enabled_ && state.enabled);
        const Cell cell (sb, rect_);
        const Rect p = plot();
        const int n = std::clamp (state.count, 0, kMaxSlices);
        if (p.w <= 0 || p.h <= 0 || n == 0)
            return;
        const int sel = state.selected >= 0 && state.selected < n ? state.selected : -1;
        if (sel >= 0)   // the last slice ends at the end of the file (lib_osc.cpp)
            pen.rect (sampleColumn (p, state.cut[sel]), p.y, sel + 1 < n ? sampleColumn (p, state.cut[sel + 1]) : p.right(), p.bottom(), pen.c (T.flow[0], 40));
        for (int i = 0; i < n; ++i)
        {
            const int x = sampleColumn (p, state.cut[i]);
            pen.line (static_cast<float> (x), static_cast<float> (p.y), static_cast<float> (x), static_cast<float> (p.bottom()), T.curveHi, pen.c (i == sel ? T.flow[0] : T.textDim, 230));
        }
        constexpr int kGap = 6;
        int from = 0, to = 0;   // the columns of the selected slice's name: it is written first, the others keep clear of it
        if (sel >= 0)
            name (pen, p, sel, T.flow[0], from, to);
        int end = p.x;
        for (int i = 0; i < n; ++i)
        {
            if (i == sel)
                continue;
            char text[8];
            const int x = sampleColumn (p, state.cut[i]) + kGap, width = nameOf (i, text);
            if (width == 0 || x < end || x + width > p.right() || (sel >= 0 && x < to + kGap && x + width + kGap > from))
                continue;
            int a, b;
            name (pen, p, i, T.textDim, a, b);
            end = b + kGap;
        }
    }

protected:
    void drawBody (Pen&) const override {}

private:
    /** The key name of slice i and its width; 0 for a slice past the last key. */
    int nameOf (int i, char (&text)[8]) const noexcept
    {
        const int key = state.firstKey + i;
        if (key > 127)
            return 0;
        scurve::keyName (key, text, sizeof text);
        return static_cast<int> (std::ceil (Pen::textWidth (text, theme::L().fLabel, theme::L().faceLabel)));
    }
    void name (Pen& pen, const Rect& p, int i, uint32_t rgb, int& from, int& to) const
    {
        const theme::Look& T = theme::L();
        char text[8];
        const int width = nameOf (i, text);
        from = sampleColumn (p, state.cut[i]) + 6;
        to = from + width;
        if (width > 0 && to <= p.right())
            pen.textLeft ({ from, p.y + 4, width + 2, 20 }, text, T.fLabel, pen.c (rgb, 255), T.fMin, T.faceLabel);
    }
};

}} // namespace synthyboy_mpc::ui
