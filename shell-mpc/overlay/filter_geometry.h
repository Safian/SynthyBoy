// SynthyBoy - MPC overlay: the GEOMETRY of the native cells of the Filter page (the tab is 1280 x 628): where the host skin draws the controls (the power switch, the nine dials, ENV 1, ROUTING, MODEL, STYLE, CLEAN, the four
// FORMANT dials, the VIEW / NOTE | VELO selectors, F1+F2, EXPAND), where the response display lies and the blocks of the Q groups (MAIN, TRACK, OUT; the Formant model: FORMANT, MAIN, OUT). Pure rectangles computed from the flags of the page (split or
// full width, filter or curve view, Formant / Comb model): no control, no drawing, no touch (the C++ layer has no UI elements). The cells are indexed by nativeui::FilterSlot.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "../native_filter_controls.h"
#include "../ui/core.h"
#include "../ui/model.h"
#include "page_layout.h"

namespace synthyboy_mpc { namespace overlay {

class FilterGeometry
{
public:
    static constexpr int kGroups = 4;      // MAIN, SHAPE, TRACK, OUT (the Formant model: FORMANT, MAIN, no TRACK, OUT)
    static constexpr int kTopH = 56, kMarkerBandH = 8, kTopBarH = kMarkerBandH + kTopH;
    static constexpr int kGraphY = 60, kGraphH = 338, kGroupY = 408, kGroupH = 212, kDialY = 443, kDialH = 168;   // the page grid (page.grid): the window, the groups under it, their dials
    static constexpr int kDialCellW = 114;                     // the width of a dial cell: `filterNativeDial_top_*_114x168` in `components/sizes.json`
    static constexpr int kGroupX[kGroups] { 8, 480, 724, 958 }, kGroupW[kGroups] { 456, 228, 218, 314 };
    static constexpr int kViewCellW = 72;   // width of one VIEW selector cell
    static constexpr int kHdrPowerX = 132, kHdrPowerSize = kTopH, kHdrDualX = 248, kHdrStyleX = 348, kHdrStyleW = 708, kHdrCleanX = 1060;   // the header row of the filter page (px from the left of the page; the title is at x 8)
    static constexpr int kSlots = nativeui::FilterPoint;       // the cells of the filter part: FilterPower .. FilterStyle

    // ---- the state the layout depends on
    void place (const ui::Rect& r)
    {
        rect_ = r;
        layout();
    }
    void setCurveView (bool curve) { if (curveView_ != curve) { curveView_ = curve; relayout(); } }
    void setSubTabPage (bool on) { if (subTabPage_ != on) { subTabPage_ = on; relayout(); } }
    void setPageMode (bool on) { if (pageMode_ != on) { pageMode_ = on; relayout(); } }
    void setFormantMode (bool on) { if (formant_ != on) { formant_ = on; if (on) comb_ = false; relayout(); } }
    void setCombMode (bool on) { const bool eff = on && ! formant_; if (comb_ != eff) { comb_ = eff; relayout(); } }
    bool curveView() const noexcept { return curveView_; }
    bool formantMode() const noexcept { return formant_; }
    bool combMode() const noexcept { return comb_; }

    // ---- the rectangles
    ui::Rect rect() const noexcept { return rect_; }
    /** The cell of a filter control (nativeui::FilterPower .. FilterStyle). */
    ui::Rect cell (int slot) const noexcept { return slot >= 0 && slot < kSlots ? cell_[slot] : ui::Rect {}; }
    ui::Rect displayRect() const noexcept { return graph_; }
    ui::Rect both() const noexcept { return both_; }
    ui::Rect view() const noexcept { return view_; }
    ui::Rect outReadout() const noexcept { return outReadout_; }
    /** The place of group i with its title. OUT has no dial, the Formant model has no TRACK. */
    ui::Rect block (int i) const noexcept { return i >= 0 && i < kGroups ? blocks_[i] : ui::Rect {}; }
    /** What the body of NOTE and VELO is drawn in: everything below the top bar (1280 x 556 on the page). On the page of a hardware sub-tab the top bar has nothing to hold (no selector: the sub-tab names the
        state, the chain, MODEL and STYLE belong to the filter pages), so the body is the page under the strip of the three page markers (kMarkerBandH: the markers of the detector are at the top edge, no
        control may touch them). */
    ui::Rect bodyRect() const noexcept
    {
        if (subTabPage_)
            return { rect_.x, rect_.y + kMarkerBandH, rect_.w, std::max (0, rect_.h - kMarkerBandH) };
        return { rect_.x, rect_.y + kTopBarH, rect_.w, std::max (0, rect_.h - kTopBarH) };
    }

    /** The width a toggle with this name needs in a row (the dot, the gap, the text, the padding; at least 96 px). */
    static int toggleWidthFor (const char* name) noexcept
    {
        const int w = 25 + 6 + 2 + static_cast<int> (std::ceil (ui::Pen::textWidth (name, ui::theme::L().fLabel + 3.0f)));
        return std::max (96, w);
    }

private:
    void relayout() { if (rect_.w > 0) layout(); }

    void clearCells()
    {
        cell_.fill ({});
        both_ = view_ = outReadout_ = graph_ = {};
        blocks_.fill ({});
    }

    void layout()
    {
        using namespace nativeui;
        clearCells();
        const int m = 8, W = rect_.w;
        const bool isExpCurve = curveView_;
        const ui::Rect top { rect_.x + m, rect_.y + (isExpCurve ? kMarkerBandH : 0), W - 2 * m - (isExpCurve ? 62 : 0), kTopH };
        ui::Rect r[7];
        const int fixed[7] = { pageMode_ ? 0 : 84, isExpCurve ? 0 : 56, 4 * kViewCellW, toggleWidthFor ("F1+F2"), 0, 0, toggleWidthFor ("CLEAN") }, weight[7] = { 0, 0, 0, 0, 5, 4, 0 };
        pagegeo::layoutRow (top, fixed, weight, 7, pagegeo::kGap, r);
        view_ = r[2];
        both_ = r[3];
        cell_[FilterModel] = r[4];
        cell_[FilterStyle] = r[5];
        cell_[FilterClean] = r[6];
        if (! isExpCurve)
        {
            // the header row of the page: the title FILTER n, the power switch, then the chain, F1 + F2, the one STYLE dropdown (the model is its group) and CLEAN in a flow from the left;
            // the same x as the skin cells (`skin/defs_filter.json`; the faces of STYLE / CLEAN are pictures of a fixed width)
            both_ = { rect_.x + kHdrDualX, top.y, 96, kTopH };
            cell_[FilterModel] = {};   // the model is the group of the STYLE dropdown: one cell, the style cell spans both
            cell_[FilterPower] = { rect_.x + kHdrPowerX, top.y + (kTopH - kHdrPowerSize) / 2, kHdrPowerSize, kHdrPowerSize };
            cell_[FilterStyle] = { rect_.x + kHdrStyleX, top.y, kHdrStyleW, kTopH };
            cell_[FilterClean] = { rect_.x + kHdrCleanX, top.y, 96, kTopH };
        }
        if (isExpCurve)
        {
            cell_[FilterModel] = cell_[FilterStyle] = cell_[FilterClean] = {};
            return;
        }

        // 2. the groups under the window, one Q group each: a title with its keyline and the dials (114 px each). A control the style does not read is dim in its place (nativeui::ignored).
        for (int i = 0; i < kGroups; ++i)
            blocks_[i] = { rect_.x + kGroupX[i], rect_.y + kGroupY, kGroupW[i], kGroupH };
        auto dials = [&] (int group, std::initializer_list<int> slots)
        {
            int x = blocks_[group].x;
            for (const int slot : slots)
            {
                cell_[slot] = { x, rect_.y + kDialY, kDialCellW, kDialH };
                x += kDialCellW;
            }
        };
        if (formant_)   // the four formant dials, then the formant RESONANCE with MIX
        {
            dials (0, { FilterFormantX, FilterFormantY, FilterFormantTranspose, FilterFormantSpread });
            dials (1, { FilterFormantResonance, FilterMix });
        }
        else
        {
            dials (0, { FilterCutoff, FilterResonance, FilterMix, FilterDrive });
            dials (1, { FilterBlend, comb_ ? FilterCombOffset : FilterVar });
        }
        dials (2, { FilterKeytrack });
        cell_[FilterEnv1] = { rect_.x + kGroupX[2] + kDialCellW + 4, rect_.y + 499, 100, 56 };
        outReadout_ = { rect_.x + kGroupX[3], rect_.y + kDialY, kGroupW[3], kDialH };

        // 3. the window: the response display; the Formant model shares it between the XY pad and the response (ui::FilterDisplay)
        graph_ = { rect_.x + m, rect_.y + kGraphY, W - 2 * m, kGraphH };
    }

    ui::Rect rect_;
    std::array<ui::Rect, nativeui::FilterPoint> cell_ {};
    ui::Rect both_, view_, outReadout_, graph_;
    std::array<ui::Rect, kGroups> blocks_ {};
    bool curveView_ = false, subTabPage_ = false, pageMode_ = false, formant_ = false, comb_ = false;
};

}} // namespace synthyboy_mpc::overlay
