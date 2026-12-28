// SynthyBoy - MPC editor of the drawn poles and zeros of the PZ SVF filter (ContentFilterDrawing).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "core.h"
#include "pz_native_layout.h"
#include "synthyboy/filter_drawing.h"

namespace synthyboy_mpc::ui
{
/** One graph of the drawing: the response of its sections at a cutoff and a resonance of 50 % and a point for every section (x = the frequency, y = the resonance). The strip above the plot picks the graph
    (the corners A to D of the X / Y pad). A tap on an empty place adds a section, a tap on the chosen point gives it the next kind; the ring of a ZEROS section is its zero pair. The point at the left edge is the gain of the graph. */
class PoleZeroCanvas final : public Component
{
public:
    using Drawing = synthyboy::ContentFilterDrawing;
    using Section = synthyboy::ContentFilterSection;
    static constexpr int kOff = 2, kZeros = 7, kKinds = 8;
    static constexpr float kDbLimit = 60.0f;

    PoleZeroCanvas() { refresh(); }
    Size minSize() const override { return { 360, 276 }; }
    const Drawing& drawing() const noexcept { return drawing_; }
    int graph() const noexcept { return graph_; }
    int selected() const noexcept { return selected_; }
    Rect plot() const noexcept { return inWindow (pzlayout::kPlot); }
    Rect graphTab (int g) const noexcept { const Rect a = inWindow (pzlayout::kGraph); return { a.x + g * pzlayout::kGraphPitch, a.y, a.w, a.h }; }

    void load (const Drawing* drawing)
    {
        drawing_.graphs = drawing != nullptr ? drawing->graphs : Drawing {}.graphs;
        selected_ = -1;
        held_ = Hold::none;
        refresh();
    }
    void removeSelected()
    {
        if (selected_ >= 0)
            section (selected_) = Section {};
        selected_ = -1;
        refresh();
    }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const Rect r = plot();
        const auto& t = theme::L();
        Cell cell (sb, rect_);
        Pen pen (sb, enabled_);
        const uint32_t colour = pen.c (t.flow[0], 255), grid = pen.c (t.grid, 255), dim = pen.c (t.textDim, 255);
        static constexpr const char* corners[] = { "A", "B", "C", "D" };
        for (int g = 0; g < synthyboy::kFilterDrawingGraphs; ++g)
        {
            const Rect tab = graphTab (g);
            pen.block (tab);
            pen.textCentered (tab, corners[g], t.fLabel, g == graph_ ? colour : dim, t.fMin, t.faceLabel);
        }
        if (selected_ >= 0)
        {
            static constexpr const char* kinds[kKinds] = { "HIGH PASS", "LOW PASS", "", "ALL PASS", "BAND CUT", "NOTCH", "SOFT NOTCH", "ZEROS" };
            pen.textLeft (inWindow (pzlayout::kKind), kinds[drawing_.graphs[static_cast<size_t> (graph_)].sections[static_cast<size_t> (selected_)].kind], t.fLabel, pen.c (t.text, 255), t.fMin, t.faceLabel);
        }
        static constexpr const char* gains[] = { "+60", "+30", "0 dB", "-30", "-60" };
        static constexpr const char* offsets[] = { "-5.6 oct", "-2.8 oct", "CUTOFF", "+2.8 oct", "+5.6 oct" };
        for (int i = 0; i < 5; ++i)
        {
            const float y = yOfDb (kDbLimit - static_cast<float> (i) * 30.0f);
            pen.line (static_cast<float> (r.x), y, static_cast<float> (r.right() - 1), y, t.hair, grid);
            pen.textRight ({ rect_.x + 8, static_cast<int> (y) - 10, r.x - rect_.x - 18, 20 }, gains[i], t.fLabel, dim, t.fMin, t.faceSmall);
            const int x = px (static_cast<float> (i) * 0.25f);
            pen.line (static_cast<float> (x), static_cast<float> (r.y), static_cast<float> (x), static_cast<float> (r.bottom() - 1), t.hair, i == 2 ? pen.c (t.keyline, 255) : grid);
            const Rect box { i == 0 ? x : i == 4 ? x - 90 : x - 45, r.bottom() + 6, 90, 20 };   // the first and the last end on the plot's edges
            if (i == 0)
                pen.textLeft (box, offsets[i], t.fLabel, dim, t.fMin, t.faceSmall);
            else if (i == 4)
                pen.textRight (box, offsets[i], t.fLabel, dim, t.fMin, t.faceSmall);
            else
                pen.textCentered (box, offsets[i], t.fLabel, dim, t.fMin, t.faceSmall);
        }
        float rows[kPoints];
        for (int i = 0; i < kPoints; ++i)
            rows[i] = yOfDb (db_[static_cast<size_t> (i)]);
        pen.paintX (static_cast<float> (r.x), static_cast<float> (r.right()), t.flow, 255);
        if (sb.curve (rows, kPoints, r.x, r.w) >= 0)
        {
            sb.fill (static_cast<float> (r.bottom()), pen.c (t.text, 30));
            pen.style (1.0f, true);
            sb.stroke (t.curveHi * 0.75f, pen.c (t.text, 255));
        }
        pen.plain();
        const auto& g = drawing_.graphs[static_cast<size_t> (graph_)];
        pen.disc (static_cast<float> (r.x), static_cast<float> (py (g.gain)), 8.0f, dim);
        for (int i = 0; i < synthyboy::kFilterDrawingSections; ++i)
        {
            const Section& s = g.sections[static_cast<size_t> (i)];
            if (s.kind == kOff)
                continue;
            const auto x = static_cast<float> (px (s.poleFreq)), y = static_cast<float> (py (s.poleReso));
            const float radius = i == selected_ ? 13.0f : 8.0f;
            pen.disc (x, y, radius + 2.0f, pen.c (t.bg1, 255));
            pen.disc (x, y, radius, pen.c (t.text, 255));
            if (s.kind == kZeros)
                pen.arc (static_cast<float> (px (s.zeroFreq)), static_cast<float> (py (s.zeroReso)), radius, 0.0f, 6.2831853f, 1.6f, pen.c (t.text, 255));
        }
        pen.plain();
    }

protected:
    void drawBody (Pen&) const override {}

    Change onDown (int x, int y, double now) override
    {
        tap_.down (x, y, now);
        held_ = Hold::none;
        again_ = false;
        for (int g = 0; g < synthyboy::kFilterDrawingGraphs; ++g)
            if (graphTab (g).contains (x, y))
            {
                held_ = Hold::tab;
                graph_ = g;
                selected_ = -1;
                refresh();
                return Change::request (id_);
            }
        int nearest = 24 * 24, found = -1;
        auto offer = [&] (int hx, int hy, Hold hold, int index)
        {
            const int d = (hx - x) * (hx - x) + (hy - y) * (hy - y);
            if (d >= nearest)
                return;
            nearest = d;
            held_ = hold;
            found = index;
            offX_ = hx - x;
            offY_ = hy - y;
        };
        for (int i = 0; i < synthyboy::kFilterDrawingSections; ++i)
            if (const Section& s = section (i); s.kind != kOff)
            {
                offer (px (s.poleFreq), py (s.poleReso), Hold::pole, i);
                if (s.kind == kZeros)
                    offer (px (s.zeroFreq), py (s.zeroReso), Hold::zero, i);
            }
        offer (plot().x, py (gain()), Hold::gain, -1);
        if (held_ == Hold::none)
            return Change::none();
        again_ = held_ == Hold::pole && found == selected_;
        selected_ = found;
        return Change::request (id_);
    }

    Change onMove (int x, int y) override
    {
        if (! tap_.move (x, y) || held_ == Hold::none || held_ == Hold::tab)
            return Change::none();
        again_ = false;
        const float u = unit (x + offX_, plot().x, plot().w), v = 1.0f - unit (y + offY_, plot().y, plot().h);
        if (held_ == Hold::gain)
            gain() = v;
        else if (held_ == Hold::pole)
            section (selected_).poleFreq = u, section (selected_).poleReso = v;
        else
            section (selected_).zeroFreq = u, section (selected_).zeroReso = v;
        refresh();
        return Change::request (id_);
    }

    Change onUp (int x, int y) override
    {
        const Hold was = held_;
        held_ = Hold::none;
        if (! tap_.up())
            return Change::none();
        if (was == Hold::pole && again_)   // the next kind; "off" is left out, the point stays
        {
            int& kind = section (selected_).kind;
            kind = (kind + 1) % kKinds;
            kind += kind == kOff ? 1 : 0;
        }
        else if (was == Hold::none && plot().contains (tap_.startX(), tap_.startY()) && plot().contains (x, y))
        {
            const auto& all = drawing_.graphs[static_cast<size_t> (graph_)].sections;
            const auto free = std::find_if (all.begin(), all.end(), [] (const Section& s) { return s.kind == kOff; });
            if (free == all.end())
                return Change::none();
            selected_ = static_cast<int> (free - all.begin());
            Section& s = section (selected_);
            s = Section {};
            s.kind = 5;
            s.poleFreq = s.zeroFreq = unit (x, plot().x, plot().w);
            s.poleReso = 1.0f - unit (y, plot().y, plot().h);
        }
        else
            return Change::none();
        refresh();
        return Change::request (id_);
    }

private:
    enum class Hold { none, tab, pole, zero, gain };
    static constexpr int kPoints = 256;

    /** A place of the page (pz_native_layout.h) in the rectangle of the window. */
    Rect inWindow (Rect p) const noexcept
    {
        using pzlayout::kWindow;
        return { rect_.x + p.x - kWindow.x, rect_.y + p.y - kWindow.y, std::max (1, std::min (p.w, rect_.w)), std::max (1, std::min (p.h, rect_.h)) };
    }
    static float unit (int at, int from, int length) noexcept { return std::clamp (static_cast<float> (at - from) / static_cast<float> (std::max (1, length - 1)), 0.0f, 1.0f); }
    int px (float x) const noexcept { return plot().x + static_cast<int> (std::lround (x * static_cast<float> (plot().w - 1))); }
    int py (float y) const noexcept { return plot().y + static_cast<int> (std::lround ((1.0f - y) * static_cast<float> (plot().h - 1))); }
    float yOfDb (float db) const noexcept
    {
        const Rect r = plot();
        return static_cast<float> (r.y) + (kDbLimit - std::clamp (db, -kDbLimit, kDbLimit)) * static_cast<float> (r.h - 1) / (2.0f * kDbLimit);
    }
    Section& section (int i) noexcept { return drawing_.graphs[static_cast<size_t> (graph_)].sections[static_cast<size_t> (i)]; }
    float& gain() noexcept { return drawing_.graphs[static_cast<size_t> (graph_)].gain; }

    /** The response of the graph, whenever it changed. */
    void refresh()
    {
        synthyboy::filters::PoleZeroGraphs graphs;
        synthyboy::poleZeroGraphsOf (drawing_, graphs);
        const float x = (graph_ & 1) != 0 ? 1.0f : 0.0f, y = (graph_ & 2) != 0 ? 1.0f : 0.0f;
        for (int i = 0; i < kPoints; ++i)
        {
            const double hz = synthyboy::filters::poleZeroHz (static_cast<double> (i) / (kPoints - 1), 0.5);
            db_[static_cast<size_t> (i)] = 20.0f * std::log10 (std::max (1.0e-6f, synthyboy::filters::poleZeroMagnitude (graphs, x, y, 0.5f, 0.5f, 96000.0, static_cast<float> (hz))));
        }
    }

    Drawing drawing_;
    std::array<float, kPoints> db_ {};
    TapGesture tap_;
    Hold held_ = Hold::none;
    int graph_ = 0, selected_ = -1, offX_ = 0, offY_ = 0;
    bool again_ = false;   // the finger went down on the point that was chosen already
};

/** The PZ SVF editor: the canvas (the only part that takes touch) and the data of the four command cells of the native toolbar of the host skin (BACK, RESET, DELETE POINT, APPLY: ids, rectangles, enabled state; the skin
    draws and handles them, a tap arrives as the page's own action). */
class PoleZeroEditor final : public Component
{
public:
    ControlModel back, reset, remove, apply;
    PoleZeroCanvas canvas;

    PoleZeroEditor() = default;
    Size minSize() const override { return { 720, 400 }; }
    void place (const Rect& r) override { rect_ = r; layout(); }
    void showFilter (int filter, const PoleZeroCanvas::Drawing* drawing)
    {
        filter_ = filter;
        canvas.load (drawing);
        initial_ = canvas.drawing().graphs;
        refresh();
    }
    void refresh()
    {
        remove.setEnabled (canvas.selected() >= 0);
        apply.setEnabled (canvas.drawing().graphs != initial_);
    }
    void setNativeToolbar (bool native) noexcept { nativeToolbar_ = native; }
    std::array<Rect, 4> toolbarRects() const noexcept
    {
        return { back.rect(), reset.rect(), remove.rect(), apply.rect() };
    }

    Change touchDown (int x, int y, double nowMs) override
    {
        onCanvas_ = false;
        if (! enabled_ || ! canvas.rect().contains (x, y))
            return Change::none();
        onCanvas_ = true;
        return canvas.touchDown (x, y, nowMs);
    }
    Change touchMove (int x, int y) override { return onCanvas_ ? canvas.touchMove (x, y) : Change::none(); }
    Change touchMove (int x, int y, double nowMs) override { return onCanvas_ ? canvas.touchMove (x, y, nowMs) : Change::none(); }
    Change touchUp (int x, int y) override
    {
        const bool was = onCanvas_;
        onCanvas_ = false;
        return was ? canvas.touchUp (x, y) : Change::none();
    }
    Change tick (double nowMs) override { return onCanvas_ ? canvas.tick (nowMs) : Change::none(); }
    bool wheelOver (int x, int y, int notches, Change& out) override { return enabled_ && canvas.wheelOver (x, y, notches, out); }
    int touchTargets (Rect* out, int max) const override { if (max > 0) { out[0] = canvas.rect(); return 1; } return 0; }

    void draw (gpu::SceneBuilder& sb) const override
    {
        canvas.draw (sb);
    }

protected:
    void drawBody (Pen&) const override {}

private:
    Rect onPage (Rect r) const noexcept { return { rect_.x + r.x, rect_.y + r.y, r.w, r.h }; }
    void layout()
    {
        back.place (onPage (pzlayout::kBack));
        reset.place (onPage (pzlayout::kReset));
        remove.place (onPage (pzlayout::kRemove));
        apply.place (onPage (pzlayout::kApply));
        canvas.place (onPage (pzlayout::kWindow));
    }
    int filter_ = 1;
    bool onCanvas_ = false, nativeToolbar_ = false;
    decltype (PoleZeroCanvas::Drawing::graphs) initial_;
};
} // namespace synthyboy_mpc::ui
