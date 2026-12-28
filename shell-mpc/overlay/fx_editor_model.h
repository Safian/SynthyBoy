// SynthyBoy - MPC overlay: the DATA of the effect page of the FX tab (the C++ layer has no UI elements). The page of the selected effect is a table of rows of four cells (ui/fx_layout.h);
// every control of it is a native cell of the host skin. This header holds what the plugin still has to know about that page: which control stands in which cell (the table, the conditions under which a control is live,
// the functional panels, the rows that close up), the engine parameter behind each control, how the skin lays the cells out (nativeLayout, the rectangles the page leaves open), the header facts (title, place, notice,
// power, rack), the compressor's view-local band choice, the lanes of a splitter (data only) and the display (ui::FxDisplay, a graph the host cannot draw). No touch, no drawing of a control.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../native_fx_bands.h"
#include "../native_fx_cells.h"
#include "../ui/fx_display.h"
#include "../ui/fx_layout.h"
#include "../ui/qgroup.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace overlay {

class FxEditorModel
{
public:
    static constexpr int kMaxParams = synthyboy::kFxInstanceParams;
    static constexpr int kMaxRows = ui::fxl::kMaxRows;                 // Q-Link rows (4 values each)
    static constexpr int kSel = kMaxParams;                            // Compressor @band selector (Choice 2)
    static constexpr int kTabY = 110, kTabH = 628;
    static constexpr int kHeaderH = 56, kMargin = 8;
    static constexpr int kEditorY = kTabY + 168;                       // Effect panel top (tab y = 168 -> screen y = 278)

    // ---- the header of the page: the facts the native header publishes -----------------------------------------------------------------------------------------------------------------------------------------
    bool powerOn = true;
    int rackIndex = 0, rackCount = 3;
    char notice[128] = {};                       // Convolve missing-content notice; empty = none
    ui::FxDisplay display;                       // the graph of the effect, when it has one
    nativeui::fxbands::State bands;              // the lanes of a splitter

    FxEditorModel() { setType (synthyboy::kFxTypeChorus, true); }

    void setCanvas (int w) noexcept { w_ = w; layout(); }

    // ---- fixed 1280x628 geometry -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
    ui::Rect editorRect() const noexcept { return { kMargin, kEditorY, std::max (100, w_ - 2 * kMargin), 452 }; }
    ui::Rect panelHeaderRect() const noexcept { const auto ed = editorRect(); return { ed.x, ed.y, ed.w, kHeaderH }; }
    ui::Rect displayRect() const noexcept { return displayRect_; }
    static constexpr int kGridCols = 5, kGridRowPitch = 206;
    /** The effect has no dial in the fifth column on any of its panels: the graph takes the place of the column. */
    bool wideDisplay() const noexcept
    {
        if (! hasDisplay())
            return false;
        for (int panel = 0; panel < numPages(); ++panel)
            for (int slot = kGridCols - 1; slot < ui::fxl::kPanelSlots; slot += kGridCols)
                if (lay_->panel[panel].slot[slot].alt[0].key != nullptr)
                    return false;
        return true;
    }
    ui::Rect slotRect (int slot) const noexcept
    {
        return slot >= 0 && slot < nativeui::kFxSlotCount
            ? ui::Rect { 24 + (slot % kGridCols) * 160, kTabY + 230 + (slot / kGridCols) * kGridRowPitch, 136, 168 }
            : ui::Rect {};
    }
    /** The place of the bands of a splitter: right of the dials, as high as a graph (the lanes of components/native/band_lane stand in it). */
    static constexpr ui::Rect bandsRect() noexcept { return { 352, kTabY + 230, 904, 374 }; }

    /** Calls `visit` with the rectangle of every native control of the panel (displayRect stays open). */
    template <typename Visit>
    void visitNativeControls (Visit&& visit) const
    {
        if (nativeLayout() == 0)
            return;
        visit (panelHeaderRect());   // the native choice dropdowns are also in the header
        if (hasBands())
            visit (bandsRect());
        for (int s = 0; s < nativeui::kFxSlotCount; ++s)
            if (slotControl (s) >= 0)
                visit (slotRect (s));
    }
    bool isNativeControl (int x, int y) const noexcept
    {
        bool found = false;
        visitNativeControls ([&] (ui::Rect area) { found = found || area.contains (x, y); });
        return found;
    }

    /** The native layout of the page: 0 = Empty, 1 = EffectPanel, 2 = SplitterLanes. */
    int nativeLayout() const noexcept
    {
        if (! resolved_ || kind_ <= 0)
            return 0;
        return hasBands() ? 2 : 1;
    }

    /** The kind of native cell a control in Slot[0..9] or Choice[0..3] is (nativeui::kFxHidden: an empty place). */
    int nativeKindOf (int control) const noexcept
    {
        if (! exists (control) || nativeLayout() == 0)
            return nativeui::kFxHidden;
        if (control == kSel)
            return nativeui::kFxDial;
        const auto& pi = *infoOf (control);
        if (nativeui::fxIsDivision (pi.key))
            return nativeui::kFxDial;
        switch (baseKind (control))
        {
            case Kind::Dial: return pi.min < 0.0f && pi.max > 0.0f ? nativeui::kFxBipolar : nativeui::kFxDial;
            case Kind::Toggle: return nativeui::kFxToggle;
            case Kind::Number:   // a count without a list of its own is a dial that moves in whole steps
            {
                const int domain = nativeui::fxDomainKind (pi, styleModel_);
                return domain != nativeui::kFxHidden ? domain : nativeui::kFxDial;
            }
            default: return nativeui::fxDomainKind (pi, styleModel_);
        }
    }

    /** The control in panel Choice slot `index` (0..3); kSel for Compressor @band, -1 for an empty place. */
    int choiceControl (int index) const noexcept
    {
        return index >= 0 && index < nativeui::kFxChoices && page_ >= 0 && page_ < ui::fxl::kMaxPanels ? shownOf (panelChoice_[page_][index]) : -1;
    }

    /** The control in panel Control Grid slot `slot` (0..9); -1 for an empty place. */
    int slotControl (int slot) const noexcept
    {
        return slot >= 0 && slot < nativeui::kFxSlotCount && page_ >= 0 && page_ < ui::fxl::kMaxPanels ? shownOf (panelSlot_[page_][slot]) : -1;
    }
    /** The control of a place is there but the effect does not use it now (or the effect is off): dim, without touch, cursor and knob. */
    bool isIgnored (int p) const noexcept { return exists (p) && (! powerOn || ! isLive (p)); }

    // ---- the effect on the page ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
    /** How a parameter is shown by its values alone. */
    enum class Kind : uint8_t { Dial, Choice, Toggle, Number };

    int currentType() const noexcept { return kind_; }
    int numParams() const noexcept { return numParams_; }
    int numRows() const noexcept { return numVis_; }
    int numPages() const noexcept { return std::clamp (lay_->numPanels, 1, ui::fxl::kMaxPanels); }
    int pageIndex() const noexcept { return page_; }
    const char* pageName (int p) const noexcept { return p >= 0 && p < numPages() && lay_->panel[p].name != nullptr ? lay_->panel[p].name : ""; }
    int firstRowOfPage() const noexcept { return panelStart_[page_]; }
    int rowsOnPage() const noexcept { return panelStart_[page_ + 1] - panelStart_[page_]; }
    bool hasDisplay() const noexcept { return ! hasBands() && display.kind != ui::FxDisplay::Kind::None; }
    bool hasBands() const noexcept { return kind_ >= ui::fxl::kKindSplitterLh; }
    void setPath (const char* path) { ui::setText (path_, sizeof path_, path != nullptr ? path : ""); }
    const char* path() const noexcept { return path_; }
    const char* title() const noexcept { return name_; }
    bool removable() const noexcept { return removable_; }

    const synthyboy::ParamInfo* infoOf (int p) const noexcept { return p >= 0 && p < kMaxParams ? ctl_[p].info : nullptr; }
    int controlOfKey (const char* key) const noexcept
    {
        for (int p = 0; p < kMaxParams; ++p)
            if (ctl_[p].info != nullptr && std::strcmp (ctl_[p].info->key, key) == 0)
                return p;
        return -1;
    }
    void nameOf (int p, char* out, size_t cap) const
    {
        if (p == kSel)
        {
            std::snprintf (out, cap, "%s", "BAND");
            return;
        }
        if (infoOf (p) == nullptr)
        {
            std::snprintf (out, cap, "%s", "");
            return;
        }
        ui::fxl::controlName (*ctl_[p].alt, *ctl_[p].info, lay_->name, out, cap);
    }
    /** The name the table gives the control in its present mode (static storage), or null. */
    const char* tableNameOf (int p) const noexcept { return p >= 0 && p <= kSel && ctl_[p].alt != nullptr ? ctl_[p].alt->name : nullptr; }
    bool exists (int p) const noexcept { return p >= 0 && p <= kSel && (p == kSel ? ctl_[p].alt != nullptr : ctl_[p].info != nullptr); }
    bool isLive (int p) const noexcept { return exists (p) && ctl_[p].live; }
    int controlInCell (int row, int col) const noexcept { return row >= 0 && row < numVis_ && col >= 0 && col < 4 ? shown_[vis_[row]][col] : -1; }
    /** The live control in a cell: the members of the Q group of the row. */
    int memberControl (int row, int col) const noexcept { const int p = controlInCell (row, col); return p >= 0 && p < kMaxParams && ctl_[p].live ? p : -1; }
    bool nativeBandShown() const noexcept { return hasBandSel_ && multiband_; }
    int effectiveBand() const noexcept { return effBand_; }
    void setBand (int sel)
    {
        sel = std::clamp (sel, 0, 2);
        if (sel == bandSel_ && flowed_)
            return;
        bandSel_ = sel;
        if (hasBandSel_ && flowed_)
            recomputeLive();
    }
    const char* rowTitle (int row) const noexcept { return row >= 0 && row < numVis_ ? lay_->row[vis_[row]].title : ""; }
    /** A native cell can belong to a Q row on another panel. Editing it must
        keep the current panel and its slot targets for the whole gesture. */
    void focusNativeControl (int p)
    {
        if (p < 0)
            return;
        for (int v = firstRowOfPage(); v < firstRowOfPage() + rowsOnPage(); ++v)
            for (int c = 0; c < 4; ++c)
                if (shown_[vis_[v]][c] == p)
                {
                    setActiveRow (v);
                    return;
                }
    }
    /** The Q banks of the panel on screen: the first four dials of the upper row, the first four of the lower row, the last dial of both rows, the choices. */
    static constexpr int kBanks = 4;
    int bankControl (int bank, int knob) const noexcept
    {
        switch (bank)
        {
            case 0: return slotControl (knob);
            case 1: return slotControl (kGridCols + knob);
            case 2: return knob < 2 ? slotControl (kGridCols - 1 + knob * kGridCols) : -1;
            case 3: return choiceControl (knob);
            default: return -1;
        }
    }
    bool isChoice (int p) const noexcept
    {
        const synthyboy::ParamInfo* pi = infoOf (p);
        return pi != nullptr && pi->numChoices > 0 && pi->choices != nullptr;
    }
    /** The kind a parameter is shown as by its values alone: a knob, a number (whole numbers), an on / off toggle, a dropdown for the other choices. */
    Kind baseKind (int p) const noexcept
    {
        const synthyboy::ParamInfo* pi = infoOf (p);
        if (pi == nullptr)
            return Kind::Dial;
        if (pi->numChoices <= 0 || pi->choices == nullptr)
            return pi->interval == 1.0f && pi->max - pi->min <= 100.0f ? Kind::Number : Kind::Dial;
        if (pi->numChoices == 2 && std::strcmp (pi->choices[0], "Off") == 0 && std::strcmp (pi->choices[1], "On") == 0)
            return Kind::Toggle;
        return Kind::Choice;
    }

    /** Disables the editing of the effect's parameters while POWER and panel navigation stay (the module is off). */
    void setModuleEnabled (bool on)
    {
        const bool changed = on != moduleEnabled_;
        moduleEnabled_ = on;
        if (changed)
            layout();
    }

    /** The effect on the page: `kind` is a type of the pool (1 .. 13) or a splitter (ui::fxl::kKindSplitter*), `removable` whether the trash is offered. */
    void setType (int kind, bool removable)
    {
        kind = std::clamp (kind, 0, ui::fxl::kNumKinds - 1);
        const bool changed = kind != kind_ || ! resolved_;
        if (! changed && removable == removable_)
            return;
        removable_ = removable;
        if (! changed)
            return;
        kind_ = kind;
        resolved_ = true;
        lay_ = &ui::fxl::layoutOf (kind);
        display.setKindFromType (kind);
        ui::setText (name_, sizeof name_, lay_->name);
        resolve();
        page_ = 0;
        activeTable_ = -1;
        reflow();
        setActiveRow (0);
    }

    /** A graph drag belongs to the selector values shown on finger-down, even between host refreshes. */
    template <typename ValueOf>
    bool sameConditions (ValueOf&& valueOf) const
    {
        for (int p = 0; p <= kSel; ++p)
        {
            for (int a = 0; a < ctl_[p].numAlts; ++a)
            {
                const auto& lv = ctl_[p].alts[a]->live;
                auto changed = [&] (const char* key, int i)
                {
                    return key && ! ui::fxl::isView (key) && valueOf (key) != snap_[p][a][i];
                };
                if (changed (lv.key, 0) || changed (lv.key2, 1))
                    return false;
            }
        }
        return true;
    }

    /** The state of the effect: `valueOf (key)` is the plain value of the engine key of the open effect (the keys the conditions of the table name). Returns true when something changed on the page. */
    template <class ValueOf>
    bool setState (ValueOf&& valueOf)
    {
        styleModel_ = kind_ == synthyboy::kFxTypeFilter ? static_cast<int> (std::lround (valueOf ("fxfilter.model"))) : 0;
        for (int p = 0; p <= kSel; ++p)   // the values the conditions name, kept for the next change of the BAND selector
        {
            for (int a = 0; a < ctl_[p].numAlts; ++a)
            {
                const ui::fxl::Live& lv = ctl_[p].alts[a]->live;
                snap_[p][a][0] = lv.key != nullptr && ! ui::fxl::isView (lv.key) ? static_cast<float> (valueOf (lv.key)) : 0.0f;
                snap_[p][a][1] = lv.key2 != nullptr && ! ui::fxl::isView (lv.key2) ? static_cast<float> (valueOf (lv.key2)) : 0.0f;
            }
        }
        multiband_ = hasBandSel_ && valueOf ("compressor.multiband") >= 0.5f;
        return recomputeLive();
    }

    int activeRow() const noexcept
    {
        for (int v = 0; v < numVis_; ++v)
            if (vis_[v] == activeTable_)
                return v;
        return 0;
    }
    void setActiveRow (int r)
    {
        if (numVis_ <= 0)
        {
            activeTable_ = -1;
            return;
        }
        r = std::clamp (r, 0, numVis_ - 1);
        activeTable_ = vis_[r];
        if (r < firstRowOfPage() || r >= firstRowOfPage() + rowsOnPage())
        {
            for (int panel = 0; panel < numPages(); ++panel)
                if (r >= panelStart_[panel] && r < panelStart_[panel + 1])
                    page_ = panel;
            applyPage();
        }
    }
    void setPage (int p)
    {
        page_ = std::clamp (p, 0, numPages() - 1);
        applyPage();
        setActiveRow (firstRowOfPage());
    }

private:
    /** The control a place shows: the live one, else the one whose first condition holds (the band of the BAND selector), else the first. */
    int shownOf (const int (&alts)[ui::fxl::kAlts]) const noexcept
    {
        int shown = -1;
        for (const int p : alts)
        {
            if (! exists (p))
                continue;
            if (ctl_[p].live)
                return p;
            if (shown < 0 || (ctl_[p].near && ! ctl_[shown].near))
                shown = p;
        }
        return shown;
    }

    struct Ctl
    {
        const synthyboy::ParamInfo* info = nullptr;
        const ui::fxl::Alt* alts[ui::fxl::kAlts] = {};   // the entries of the panel cell that place it (a value may stand there under a name per mode), else the one of its Q row
        int numAlts = 0;
        const ui::fxl::Alt* alt = nullptr;   // the entry that holds now, else the first
        bool live = true;
        bool near = false;   // not live, but its first condition holds: the one a place shows when none of its controls is live
        Kind kind = Kind::Dial;

        void add (const ui::fxl::Alt& a) noexcept
        {
            if (numAlts < ui::fxl::kAlts)
                alts[numAlts++] = &a;
            alt = alts[0];
        }
    };

    /** `placed`: the entry is a panel cell. Its condition and name count; a Q row only refers to the control. */
    int registerAlt (const synthyboy::FxTypeDescriptor& desc, int& nextExtra, const ui::fxl::Alt& alt, bool placed) noexcept
    {
        if (alt.key == nullptr)
            return -1;
        if (ui::fxl::isView (alt.key))
        {
            if (ctl_[kSel].numAlts == 0)
                ctl_[kSel].add (alt);
            hasBandSel_ = true;
            return kSel;
        }
        const int type = kind_ < synthyboy::kNumFxInstanceTypes ? kind_ : 0;
        int p = synthyboy::fxSchemaNumber (type, alt.key);   // a parameter of the type: its number is the control
        const synthyboy::ParamInfo* pi = p >= 0 ? synthyboy::fxInstanceSource (type, p) : synthyboy::findParamByKey (alt.key);
        if (pi == nullptr)
            return -1;
        if (p < 0)
        {
            for (int q = desc.count; q < nextExtra && q < kMaxParams; ++q)
                if (ctl_[q].info == pi)
                    p = q;
            if (p < 0)
                p = nextExtra++;
        }
        if (p >= kMaxParams)
            return -1;
        if (ctl_[p].info == nullptr)
        {
            ctl_[p].info = pi;
            ctl_[p].add (alt);
            numParams_ = std::max (numParams_, p + 1);
        }
        else if (placed)
            ctl_[p].add (alt);
        return p;
    }

    /** Resolve all panel Choices, panel Slots, and Q-Link rows for this effect kind. */
    void resolve()
    {
        for (Ctl& c : ctl_)
            c = Ctl {};
        bandSel_ = 1;
        for (auto& r : cellCtl_)
            for (auto& c : r)
                for (int& a : c)
                    a = -1;
        for (auto& pan : panelChoice_)
            for (auto& c : pan)
                for (int& a : c)
                    a = -1;
        for (auto& pan : panelSlot_)
            for (auto& s : pan)
                for (int& a : s)
                    a = -1;
        hasBandSel_ = false;
        const synthyboy::FxTypeDescriptor& desc = synthyboy::fxTypeDescriptor (kind_ < synthyboy::kNumFxInstanceTypes ? kind_ : 0);
        int nextExtra = desc.count;
        numParams_ = 0;

        for (int pan = 0; pan < lay_->numPanels && pan < ui::fxl::kMaxPanels; ++pan)
        {
            for (int c = 0; c < ui::fxl::kPanelChoices; ++c)
                for (int a = 0; a < ui::fxl::kAlts; ++a)
                    panelChoice_[pan][c][a] = registerAlt (desc, nextExtra, lay_->panel[pan].choice[c].alt[a], true);
            for (int s = 0; s < ui::fxl::kPanelSlots; ++s)
                for (int a = 0; a < ui::fxl::kAlts; ++a)
                    panelSlot_[pan][s][a] = registerAlt (desc, nextExtra, lay_->panel[pan].slot[s].alt[a], true);
        }
        for (int r = 0; r < lay_->numRows; ++r)
            for (int c = 0; c < 4; ++c)
                for (int a = 0; a < ui::fxl::kAlts; ++a)
                    cellCtl_[r][c][a] = registerAlt (desc, nextExtra, lay_->row[r].cell[c].alt[a], false);

        for (int p = 0; p < kMaxParams; ++p)
            ctl_[p].kind = baseKind (p);
        flowed_ = false;
    }

    /** The live state of every control from the values of the last `setState` and the BAND selector; reflows when something changed. */
    bool recomputeLive()
    {
        bool changed = ! flowed_;
        const int eff = multiband_ ? bandSel_ : 1;
        changed = changed || eff != effBand_;
        effBand_ = eff;
        for (int p = 0; p <= kSel; ++p)
        {
            if (p < kMaxParams ? ctl_[p].info == nullptr : ctl_[p].alt == nullptr)
                continue;
            bool live = false, near = false;
            const ui::fxl::Alt* alt = ctl_[p].alts[0];
            for (int a = 0; a < ctl_[p].numAlts && ! live; ++a)
            {
                const ui::fxl::Live& lv = ctl_[p].alts[a]->live;
                auto value = [&] (const char* key, int which) { return ui::fxl::isView (key) ? static_cast<float> (effBand_) : snap_[p][a][which]; };
                live = lv.always() || lv.holds (value (lv.key, 0), value (lv.key2, 1));
                near = near || (! lv.predicate && ui::fxl::Live::in (lv.modes, value (lv.key, 0)));
                if (live)
                    alt = ctl_[p].alts[a];
            }
            changed = changed || live != ctl_[p].live || near != ctl_[p].near || alt != ctl_[p].alt;
            ctl_[p].live = live;
            ctl_[p].near = near;
            ctl_[p].alt = alt;
        }
        if (changed)
            reflow();
        return changed;
    }

    /** Reflow Q-Link rows with live controls, then place the fixed display aperture. */
    void reflow()
    {
        numVis_ = 0;
        for (auto& r : shown_)
            for (int& c : r)
                c = -1;
        const auto panels = ui::fxl::panelsOf (kind_);
        for (int panel = 0; panel < panels.count; ++panel)
        {
            panelStart_[panel] = numVis_;
            for (int r = 0; r < lay_->numRows; ++r)
            {
                if (panels.rows[r] != panel)
                    continue;
                int n = 0;
                for (int c = 0; c < 4; ++c)
                    for (int a = 0; a < ui::fxl::kAlts; ++a)
                    {
                        const int p = cellCtl_[r][c][a];
                        if (p >= 0 && ctl_[p].live)
                        {
                            shown_[r][n] = p;
                            ++n;
                            break;
                        }
                    }
                if (n == 0)
                    continue;
                vis_[numVis_++] = r;
            }
        }
        panelStart_[panels.count] = numVis_;
        flowed_ = true;
        page_ = std::clamp (page_, 0, numPages() - 1);
        const int act = activeRow();
        const bool known = numVis_ > 0 && vis_[act] == activeTable_;
        if (! known)
            activeTable_ = numVis_ > 0 ? vis_[std::min (std::max (0, firstRowOfPage()), numVis_ - 1)] : -1;
        applyPage();
    }

    void applyPage()
    {
        page_ = std::clamp (page_, 0, numPages() - 1);
        const int act = activeRow();
        if (numVis_ > 0 && (act < firstRowOfPage() || act >= firstRowOfPage() + rowsOnPage()))
            activeTable_ = vis_[std::min (firstRowOfPage(), numVis_ - 1)];
        layout();
    }

    void layout()
    {
        // The display window (components/sizes.json fx_panel.display_rect): its top and bottom are those of the two rows of controls beside it (slotRect).
        const int x = wideDisplay() ? slotRect (kGridCols - 1).x : 824;
        displayRect_ = hasDisplay() ? ui::Rect { x, kTabY + 230, 1256 - x, 374 } : ui::Rect {};
        display.place (displayRect_);
        // The frame of the third Q-Link bank (page.q_zones, 658 226 148 382) would stand around the column the graph takes: the ground of the panel lies over it.
        display.ground = wideDisplay() ? ui::Rect { x - 8, displayRect_.y - 6, displayRect_.w + 8, displayRect_.h + 12 } : ui::Rect {};
    }

    int w_ = 1280;
    int kind_ = -1;
    const ui::fxl::Layout* lay_ = &ui::fxl::layoutOf (0);
    bool resolved_ = false, flowed_ = false;
    int numParams_ = 0;
    Ctl ctl_[kMaxParams + 1];   // the parameters' controls, then the selector (kSel)
    int cellCtl_[kMaxRows][4][ui::fxl::kAlts] = {};
    int panelChoice_[ui::fxl::kMaxPanels][ui::fxl::kPanelChoices][ui::fxl::kAlts] = {};
    int panelSlot_[ui::fxl::kMaxPanels][ui::fxl::kPanelSlots][ui::fxl::kAlts] = {};
    float snap_[kMaxParams + 1][ui::fxl::kAlts][2] = {};   // the values the conditions of the controls name, as of the last `setState`
    bool hasBandSel_ = false;
    int bandSel_ = 1, effBand_ = 1;
    bool multiband_ = false;
    int shown_[kMaxRows][4] = {};
    int vis_[kMaxRows] = {};
    int numVis_ = 0;
    int panelStart_[4] = {};
    int activeTable_ = -1, page_ = 0;
    bool removable_ = false, moduleEnabled_ = true;
    char name_[24] = {}, path_[72] = {};
    ui::Rect displayRect_;
    int styleModel_ = 0;
};

}} // namespace synthyboy_mpc::overlay
