// SynthyBoy - MPC overlay: the PLAIN DATA of the Mod tab (the C++ layer has no UI elements). The Mod tab is made of native host cells; this header holds what the plugin still has to know about them:
// the slots of the matrix with their filter, scroll window and selected row, the rectangles of the native cells of a row / of the page of one slot (the targets page of a source is ModRowsPage, mod_rows_page.h), and the Q-Link value rules of those cells.
// No drawing, no touch widgets, no virtuals: every type is a struct of numbers and rectangles, every function a pure function of them. The gestures that are no control (a tap on a row selects it, a drag on the list scrolls it)
// are the three small functions of `Matrix` (scrollDown / scrollMove / scrollUp).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../ui/binding.h"
#include "../ui/core.h"
#include "../ui/mod_slot_layout.h"
#include "../ui/model.h"

namespace synthyboy_mpc { namespace overlay { namespace modmodel {

constexpr int kRowH = 72, kCtlH = 56, kGap = 4;
constexpr int kFaceH = 40;   // the box drawn in the middle of a cell (mod_row.face_height)
inline constexpr ui::Rect faceOf (const ui::Rect& r) noexcept { return { r.x, r.y + (r.h - kFaceH) / 2, r.w, kFaceH }; }
constexpr int kQLane = ui::kQLane;

/** Splits `r` into a row of n rectangles: an entry with fixed[i] > 0 has exactly that width, the others share the rest in proportion to weight[i]; `gap` pixels between them. */
inline void layoutRow (const ui::Rect& r, const int* fixed, const int* weight, int n, int gap, ui::Rect* out) noexcept
{
    int fixedSum = 0, weightSum = 0;
    for (int i = 0; i < n; ++i)
    {
        fixedSum += fixed[i] > 0 ? fixed[i] : 0;
        weightSum += fixed[i] > 0 ? 0 : weight[i];
    }
    const int free = std::max (0, r.w - fixedSum - gap * (n - 1));
    int x = r.x, usedWeight = 0;
    for (int i = 0; i < n; ++i)
    {
        int w;
        if (fixed[i] > 0)
            w = fixed[i];
        else
        {
            const int before = weightSum > 0 ? free * usedWeight / weightSum : 0;
            usedWeight += weight[i];
            w = (weightSum > 0 ? free * usedWeight / weightSum : 0) - before;
        }
        out[i] = { x, r.y, std::max (0, std::min (w, r.right() - x)), r.h };
        x += w + gap;
    }
}

// =============================================================================================================================================================
/** The cells of one row of the matrix (and of the summary row of the page of a slot): number, SOURCE, TARGET, AMOUNT, polarity, on / off, MORE. `r` is the row (kRowH high, the cells 56 px under the lane of the Q chips). */
struct RowCells
{
    ui::Rect source, dest, amount, polarity, bypass, detail;
    std::array<ui::Rect, 3> navigation() const noexcept { return { source, dest, detail }; }
    std::array<ui::Rect, 3> values() const noexcept { return { amount, polarity, bypass }; }
};
inline RowCells rowCells (const ui::Rect& r) noexcept
{
    RowCells c;
    const int y = r.y + kQLane, h = kCtlH, gap = 6;
    int x = r.x + 4;
    x += 56 + gap;   // the lane of the row number (drawn by the host)
    c.source = { x, y, 220, h };
    x += c.source.w + 26;
    c.dest = { x, y, 288, h };
    x += c.dest.w + gap;
    const int rightW = 72 + gap + 72 + gap + 76;
    const int barW = std::max (160, r.right() - 4 - rightW - gap - x);
    c.amount = { x, y, barW, h };
    x += barW + gap;
    c.polarity = { x, y, 72, h };
    x += 72 + gap;
    c.bypass = { x, y, 72, h };
    x += 72 + gap;
    c.detail = { x, y, std::max (56, r.right() - 4 - x), h };
    return c;
}


// =============================================================================================================================================================
/** The matrix of the 64 slots: the filter, the visible list, the scroll window and the selected row. */
class Matrix
{
public:
    static constexpr int kMaxSlots = 64, kWindowRows = 8;
    static constexpr int kBarH = 64, kHeaderH = 22;
    static constexpr int kZoneW = 56, kThumbW = 24;
    enum FilterMode : uint8_t { FilterAll = 0, FilterSource, FilterDest };

    struct SlotEntry
    {
        double amount = 0.0;
        int srcGroup = 0;      // the group of the source (0: none)
        int destModule = -1;
        bool active = false;
        bool bypassed = false;
    };

    void place (const ui::Rect& r) { rect_ = r; syncWindow(); }

    // ---- header cells (mode tabs, the filter choice, ADD) ----------------------------------------------------------------------------------------------------
    ui::Rect tabAll() const noexcept { return { rect_.x + 280, rect_.y + 4, 80, 56 }; }
    ui::Rect tabSource() const noexcept { return { rect_.x + 368, rect_.y + 4, 140, 56 }; }
    ui::Rect tabDest() const noexcept { return { rect_.x + 516, rect_.y + 4, 120, 56 }; }
    ui::Rect filterCell() const noexcept { return { rect_.x + 648, rect_.y + 4, 260, 56 }; }
    ui::Rect addCell() const noexcept { return { rect_.right() - 40 - 120, rect_.y + 4, 120, 56 }; }
    /** All three mode cells, ADD, and the current mode's dependent choice. */
    std::array<ui::Rect, 6> headerNavigation() const noexcept
    {
        return { tabAll(), tabSource(), tabDest(), addCell(),
                 filterMode_ == FilterSource ? filterCell() : ui::Rect {}, filterMode_ == FilterDest ? filterCell() : ui::Rect {} };
    }

    // ---- rows ---------------------------------------------------------------------------------------------------------------------------------------------
    ui::Rect listRect() const noexcept { return { rect_.x, rect_.y + kBarH + kHeaderH, rect_.w, rect_.h - kBarH - kHeaderH - 4 }; }
    int visibleRows() const noexcept { return std::min (kWindowRows, std::max (1, (listRect().h - 4) / kRowH)); }
    int maxScroll() const noexcept { return std::max (0, visibleSlotCount_ - visibleRows()); }
    bool scrolls() const noexcept { return visibleSlotCount_ > visibleRows(); }
    ui::Rect rowRect (int wIdx) const noexcept
    {
        return { rect_.x, listRect().y + wIdx * kRowH, rect_.w - (scrolls() ? kZoneW : 12), kRowH };
    }
    RowCells cells (int wIdx) const noexcept { return rowCells (rowRect (wIdx)); }

    bool isNativeNavigation (int x, int y) const noexcept
    {
        for (const ui::Rect& area : headerNavigation())
            if (area.contains (x, y))
                return true;
        for (int i = 0; i < visibleRows(); ++i)
            if (slotAtWindowIndex (i) >= 0)
                for (const ui::Rect& area : cells (i).navigation())
                    if (area.contains (x, y))
                        return true;
        return false;
    }
    /** The window row whose native value cell (amount, polarity, state) lies at (x, y); -1: none (and while the board of the sources is the page). */
    int nativeWindowRowAt (int x, int y) const noexcept
    {
        if (boardShown())
            return -1;
        for (int i = 0; i < visibleRows(); ++i)
            if (slotAtWindowIndex (i) >= 0)
                for (const ui::Rect& r : cells (i).values())
                    if (r.contains (x, y))
                        return i;
        return -1;
    }
    bool isNativeControl (int x, int y) const noexcept { return nativeWindowRowAt (x, y) >= 0; }

    // ---- the filter, the list -----------------------------------------------------------------------------------------------------------------------------
    void setFilterMode (FilterMode m)
    {
        filterMode_ = m;
        rebuildVisibleList();
    }
    FilterMode filterMode() const noexcept { return filterMode_; }
    void setSourceFilterChoice (int choice) { sourceFilterId_ = choice; rebuildVisibleList(); }
    void setDestModuleFilter (int modId) { destModuleFilterId_ = modId; rebuildVisibleList(); }

    /** How many sources the quick-add board offers (the engine's table; the owner sets it once). */
    void setBoardSources (int n) noexcept { boardSources_ = n; }
    /** True while the board of the sources is what the page shows: no slot is in use at all (with one in use the list is the page, whatever the filter says). */
    bool boardShown() const noexcept { return totalActive_ == 0 && boardSources_ > 0; }

    void rebuildVisibleList()
    {
        const int previousSlot = selectedSlot();
        const int previousRow = selectedRow_;
        visibleSlotCount_ = 0;
        totalActive_ = 0;
        listDirty_ = false;
        for (int i = 0; i < kMaxSlots; ++i)
        {
            totalActive_ += slots_[i].active ? 1 : 0;
            bool match = false;
            if (filterMode_ == FilterAll)
                match = slots_[i].active;
            else if (filterMode_ == FilterSource)
                match = slots_[i].active && (sourceFilterId_ <= 0 || slots_[i].srcGroup == sourceFilterId_);
            else if (filterMode_ == FilterDest)
                match = slots_[i].active && (destModuleFilterId_ < 0 || slots_[i].destModule == destModuleFilterId_);
            if (match)
                visibleSlots_[visibleSlotCount_++] = i;
        }
        selectedRow_ = -1;
        for (int i = 0; i < visibleSlotCount_; ++i)
            if (visibleSlots_[i] == previousSlot)
                selectedRow_ = i;
        if (selectedRow_ < 0 && visibleSlotCount_ > 0)
            selectedRow_ = std::clamp (previousRow, 0, visibleSlotCount_ - 1);
        syncWindow();
    }

    void selectRow (int idx)
    {
        if (visibleSlotCount_ <= 0)
        {
            selectedRow_ = -1;
            return;
        }
        selectedRow_ = std::clamp (idx, 0, visibleSlotCount_ - 1);
        const int vRows = visibleRows();
        if (selectedRow_ < firstRow_)
            firstRow_ = selectedRow_;
        else if (selectedRow_ >= firstRow_ + vRows)
            firstRow_ = selectedRow_ - vRows + 1;
        syncWindow();
    }
    int selectedSlot() const noexcept { return selectedRow_ >= 0 && selectedRow_ < visibleSlotCount_ ? visibleSlots_[selectedRow_] : -1; }
    int selectedRow() const noexcept { return selectedRow_; }
    int firstRow() const noexcept { return firstRow_; }
    void setFirstRow (int r) noexcept { firstRow_ = std::clamp (r, 0, maxScroll()); syncWindow(); }
    int activeSlots() const noexcept { return totalActive_; }

    /** The data of slot `slot` (the owner calls it for all 64; an empty name is a slot that is not used): amount -1 .. +1, `srcGroup` the group of the source and `destModule` the module of the target (the filters). */
    void setSlotData (int slot, const char* src, const char* dst, double amount, int srcGroup, int destModule, bool bypassed = false)
    {
        if (slot < 0 || slot >= kMaxSlots)
            return;
        SlotEntry& e = slots_[slot];
        const bool active = src[0] != '\0' && dst[0] != '\0';
        listDirty_ |= e.active != active || (active && (e.srcGroup != srcGroup || e.destModule != destModule));
        e.amount = amount;
        e.srcGroup = srcGroup;
        e.destModule = destModule;
        e.active = active;
        e.bypassed = bypassed;
    }
    /** The owner is done with a round of setSlotData: the list is rebuilt only when what it lists changed. */
    void refresh()
    {
        if (listDirty_)
            rebuildVisibleList();
        else
            syncWindow();
    }
    bool bypassedAtWindowIndex (int row) const noexcept
    {
        const int slot = slotAtWindowIndex (row);
        return slot >= 0 && slots_[slot].bypassed;
    }
    int visibleSlotCount() const noexcept { return visibleSlotCount_; }
    int slotOfVisibleRow (int row) const noexcept { return row >= 0 && row < visibleSlotCount_ ? visibleSlots_[row] : -1; }
    int slotAtWindowIndex (int wIdx) const noexcept
    {
        const int vi = firstRow_ + wIdx;
        return wIdx >= 0 && wIdx < visibleRows() && vi < visibleSlotCount_ ? visibleSlots_[vi] : -1;
    }
    /** The window row of the selected row (-1: not shown). */
    int selectedWindowRow() const noexcept
    {
        const int w = selectedRow_ - firstRow_;
        return selectedRow_ >= 0 && selectedRow_ < visibleSlotCount_ && w >= 0 && w < visibleRows() ? w : -1;
    }
    /** The amount of the window row as the normalised value of its AMOUNT cell (0 .. 1). */
    double amountNorm (int wIdx) const noexcept
    {
        const int s = slotAtWindowIndex (wIdx);
        return s >= 0 ? (std::clamp (slots_[s].amount, -1.0, 1.0) + 1.0) * 0.5 : 0.5;
    }

    // ---- the scroll zone and the gestures that are no control (row tap, list drag, thumb) ---------------------------------------------------------------------------
    ui::Rect zoneRect() const noexcept { const ui::Rect lr = listRect(); return { rect_.right() - kZoneW, lr.y + 4, kZoneW, lr.h - 8 }; }
    ui::Rect thumbRect() const noexcept
    {
        const ui::Rect z = zoneRect();
        const int trackH = z.h;
        const int n = std::max (1, visibleSlotCount_);
        const int thumbH = std::max (28, trackH * visibleRows() / n);
        const int thumbY = (trackH - thumbH) * firstRow_ / std::max (1, n - visibleRows());
        return { z.x + kZoneW / 2 - kThumbW / 2, z.y + thumbY, kThumbW, thumbH };
    }
    /** A finger down on the list or the scroll zone: selects the row, starts a drag. true: the touch is the matrix's (not a native cell). */
    bool scrollDown (int x, int y)
    {
        if (boardShown())
            return false;
        const ui::Rect lr = listRect();
        if (y >= lr.y && y < lr.bottom() && x < rect_.right() - (scrolls() ? kZoneW : 0))
        {
            const int clicked = firstRow_ + (y - lr.y) / kRowH;
            if (clicked >= 0 && clicked < visibleSlotCount_)
                selectRow (clicked);
            dragStartY_ = y;
            startFirstRow_ = firstRow_;
            dragList_ = true;
            return true;
        }
        if (scrolls() && zoneRect().contains (x, y))
        {
            const ui::Rect th = thumbRect();
            if (th.contains (x, y))
            {
                dragThumb_ = true;
                dragStartY_ = y;
                startFirstRow_ = firstRow_;
            }
            else
                setFirstRow (y < th.y ? firstRow_ - visibleRows() : firstRow_ + visibleRows());
            return true;
        }
        return false;
    }
    void scrollMove (int, int y)
    {
        if (dragList_ && std::abs (y - dragStartY_) > ui::TapGesture::kSlop)
            setFirstRow (std::clamp (startFirstRow_ + -(y - dragStartY_) / kRowH, 0, maxScroll()));
        else if (dragThumb_)
        {
            const int travel = zoneRect().h - thumbRect().h;
            const int n = maxScroll();
            setFirstRow (std::clamp (startFirstRow_ + static_cast<int> (std::lround (double (y - dragStartY_) * n / std::max (1, travel))), 0, n));
        }
    }
    void scrollUp() noexcept { dragList_ = dragThumb_ = false; }
    /** The mouse wheel over the list: one row a notch (the wheel up shows the earlier rows). true: taken. */
    bool wheel (int x, int y, int notches)
    {
        if (notches == 0 || boardShown() || ! scrolls() || ! listRect().contains (x, y))
            return false;
        setFirstRow (firstRow_ - notches);
        return true;
    }

    /** One Q-Link detent of the AMOUNT of the selected row / one step of the row number: the change the page writes. `baseId` is the id of the window row's first cell. */
    ui::Change turnRow (double delta) const noexcept
    {
        if (visibleSlotCount_ <= 0 || selectedRow_ < 0)
            return ui::Change::none();
        const int step = delta > 0.0 ? 1 : (delta < 0.0 ? -1 : 0);
        const int next = std::clamp (selectedRow_ + step, 0, visibleSlotCount_ - 1);
        if (step == 0 || next == selectedRow_)
            return ui::Change::none();
        return ui::Change::indexed (0, next, static_cast<double> (next));
    }

private:
    ui::Rect rect_ {};
    FilterMode filterMode_ = FilterAll;
    int sourceFilterId_ = 0, destModuleFilterId_ = -1;
    SlotEntry slots_[kMaxSlots];
    int visibleSlots_[kMaxSlots + 1] = {};
    int visibleSlotCount_ = 0, totalActive_ = 0;
    bool listDirty_ = true;
    int firstRow_ = 0, selectedRow_ = 0, boardSources_ = 0;
    bool dragList_ = false, dragThumb_ = false;
    int dragStartY_ = 0, startFirstRow_ = 0;

    void syncWindow() noexcept
    {
        firstRow_ = std::clamp (firstRow_, 0, maxScroll());
    }
};

// =============================================================================================================================================================
/** The page of one slot: the places of its native cells (ui/mod_slot_layout.h), what applies to the slot, the Q groups, the delete confirmation and the values of the Q members. */
class Detail
{
public:
    enum Block : uint8_t { BlockRoute = 0, BlockShape, BlockTime, BlockScale };
    static constexpr int kBlocks = 4;
    /** The controls a Q-Link can turn; None: the knob does nothing. */
    enum class Member : uint8_t { None, Amount, Polarity, Route, Stereo, ShapeCurve, Delay, Rise, Fall, AuxSource, AuxInvert, AuxCurve };

    /** The normalised values of the knob cells (0 .. 1) as the owner read them from the instance. */
    struct Values
    {
        double amount = 0.5, auxPower = 0.5, power = 0.5, rise = 0, fall = 0, delay = 0;
        bool bipolar = false, on = true, auxInv = false, stereo = false;
    };
    Values values;
    /** What the slot has: a control the engine ignores is dimmed and has no Q target. */
    struct Applies
    {
        bool on = true;          // the route is on: without it only SOURCE, TARGET and ROUTE do something
        bool aux = false;        // an auxiliary source is chosen: its CURVE and INVERT apply
        bool stereo = true;      // an internal target
        bool curve = true;       // no drawn curve: the CURVE knob applies
        bool auxCurve = false;   // an auxiliary source without a drawn curve of its own
        unsigned bits() const noexcept { return (aux ? 1u : 0u) | (stereo ? 2u : 0u) | (curve ? 4u : 0u) | (auxCurve ? 8u : 0u); }
    };
    Applies applies;

    void place (const ui::Rect& r)
    {
        namespace L = ui::modslotlayout;
        const auto at = [&r] (ui::Rect x) { x.x += r.x; x.y += r.y; return x; };
        const std::array<ui::Rect, kDetailCells> cells { L::kAmount, L::kPolarity, L::kRoute, L::kAuxInvert, L::kAuxCurve, L::kShapeCurve, L::kStereo, L::kRise, L::kFall, L::kDelay };
        for (int i = 0; i < kDetailCells; ++i)
            apertures_[static_cast<size_t> (i)] = at (cells[static_cast<size_t> (i)]);
        // the areas of the Q groups; ROUTE lies in two places
        areas_[BlockRoute] = { at ({ L::kAmount.x, L::kRouteGroup.y, L::kAmount.w, L::kAmount.bottom() - L::kRouteGroup.y }),
                               at ({ L::kPolarityGroup.x, L::kPolarityGroup.y, r.w - L::kPolarityGroup.x, L::kStereo.bottom() - L::kPolarityGroup.y }) };
        areas_[BlockShape] = { at ({ L::kShapeGroup.x, L::kShapeGroup.y, L::kShapeGroup.w, L::kShapeCurve.bottom() - L::kShapeGroup.y }), ui::Rect {} };
        areas_[BlockTime] = { at ({ L::kTimeGroup.x, L::kTimeGroup.y, L::kTimeGroup.w, L::kShapeCurve.bottom() - L::kTimeGroup.y }), ui::Rect {} };
        areas_[BlockScale] = { at ({ L::kScaledGroup.x, L::kScaledGroup.y, L::kScaledGroup.w, L::kAuxCurve.bottom() - L::kScaledGroup.y }), ui::Rect {} };
    }

    bool blockContains (int b, int x, int y) const noexcept
    {
        return b >= 0 && b < kBlocks && (areas_[b][0].contains (x, y) || areas_[b][1].contains (x, y));
    }
    /** The native value cells in the order of nativeui::mod::DetailField. */
    const std::array<ui::Rect, 10>& nativeApertures() const noexcept { return apertures_; }
    bool isNativeControl (int x, int y) const noexcept
    {
        for (const ui::Rect& r : nativeApertures())
            if (r.contains (x, y))
                return true;
        return false;
    }

    // ---- the delete confirmation ------------------------------------------------------------------------------------------------------------------------
    void confirmDelete() noexcept { confirmDelete_ = true; }
    void cancelDeleteConfirmation() noexcept { confirmDelete_ = false; }
    bool isDeleteConfirmed() const noexcept { return confirmDelete_; }
    /** The slot the page shows: a new slot cancels a pending confirmation. */
    void setSlot (int idx) noexcept
    {
        if (slotIndex_ != idx)
        {
            slotIndex_ = idx;
            confirmDelete_ = false;
        }
    }


    void setActiveBlock (Block b) noexcept { activeBlock_ = b; }
    Block activeBlock() const noexcept { return activeBlock_; }
    static const char* blockName (int b) noexcept { static const char* const n[kBlocks] = { "ROUTE", "SHAPE", "TIME", "SCALED BY" }; return b >= 0 && b < kBlocks ? n[b] : ""; }

    /** The members of block `b` in reading order; one that does not apply leaves its knob empty. */
    std::array<Member, 4> members (int b) const noexcept
    {
        using M = Member;
        std::array<M, 4> all {};
        if (b == BlockRoute)
            all = { applies.on ? M::Amount : M::None, applies.on ? M::Polarity : M::None, M::Route, applies.stereo ? M::Stereo : M::None };
        else if (b == BlockShape)
            all = { applies.curve ? M::ShapeCurve : M::None };
        else if (b == BlockTime && applies.on)
            all = { M::Delay, M::Rise, M::Fall };
        else if (b == BlockScale && applies.on)
            all = { M::AuxSource, applies.aux ? M::AuxInvert : M::None, applies.auxCurve ? M::AuxCurve : M::None };
        return all;
    }

    /** The change of the Q-Link `knobIndex` of the active block: the page writes it. `baseId` of the page ids is given by the owner (ids are the owner's, see ModUi::Id). */
    struct Ids { int amount, polarity, route, auxInv, auxPower, power, stereo, rise, fall, delay; };
    ui::Change turnQ (int knobIndex, double delta, const Ids& id) const noexcept
    {
        auto knob = [&] (int cid, double v) {
            const double n = std::clamp (v + delta, 0.0, 1.0);
            return std::fabs (n - std::clamp (v, 0.0, 1.0)) < 1.0e-12 ? ui::Change::none() : ui::Change::normalised (cid, n);
        };
        auto toggle = [&] (int cid, bool on) {
            if (delta == 0.0) return ui::Change::none();
            const bool next = delta > 0.0;
            return next == on ? ui::Change::none() : ui::Change::indexed (cid, next ? 1 : 0, next ? 1.0 : 0.0);
        };
        if (knobIndex < 0 || knobIndex > 3)
            return ui::Change::none();
        switch (members (activeBlock_)[static_cast<size_t> (knobIndex)])
        {
            case Member::Amount: return knob (id.amount, values.amount);
            case Member::Polarity: return toggle (id.polarity, values.bipolar);
            case Member::Route: return toggle (id.route, values.on);
            case Member::Stereo: return toggle (id.stereo, values.stereo);
            case Member::ShapeCurve: return knob (id.power, values.power);
            case Member::Delay: return knob (id.delay, values.delay);
            case Member::Rise: return knob (id.rise, values.rise);
            case Member::Fall: return knob (id.fall, values.fall);

            case Member::AuxInvert: return toggle (id.auxInv, values.auxInv);

            case Member::AuxCurve: return knob (id.auxPower, values.auxPower);
            case Member::AuxSource:   // chosen from its list
            case Member::None: break;
        }
        return ui::Change::none();
    }

private:
    static constexpr int kDetailCells = 10;
    std::array<ui::Rect, kDetailCells> apertures_ {};
    std::array<ui::Rect, 2> areas_[kBlocks] {};
    Block activeBlock_ = BlockRoute;
    bool confirmDelete_ = false;
    int slotIndex_ = -1;
};

}}} // namespace synthyboy_mpc::overlay::modmodel
