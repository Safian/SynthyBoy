// SynthyBoy - MPC overlay: the FX UI, the page of the FX tab: the chain of the effects of ONE rack at a time (Main, Bus 1 or Bus 2: the rack view of the screen header) and the page of the selected effect, wired to the
// engine's FX racks (fx_rack.h: the slots of the pool and the three splitters) and to the effect schema (fx_types.h: the name, the range and the unit of every parameter of a type come from
// its schema row: one source of truth). The C++ layer has no UI elements. Every control of the page (the tiles of the chain, the + tile, the header with its rack view, the move arrows, the
// power, the trash, the rack move dropdown, the choice dropdowns, the dials, the toggles) is a native component of the host skin; this page holds the DATA behind them (FxEditorModel: the table of the effect, the live controls,
// the geometry the skin lays out) and the native bridge (the chain, the header, the choices, the cells and the band lanes), the Q-Link groups (one per row of the effect) and the displays (ui::FxDisplay: the graph of every
// effect the host cannot draw). One object per (page view, plugin instance). Pure: no OS headers, no threads of its own; the overlay thread calls update () / touch () / tick () / draw (), with the instance as IInstanceView.
// Docs: docs/ui-components/screens/fx.md, mixer.md
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// What it shows: the page is always open. The screen header holds the rack view (MAIN | BUS 1 | BUS 2: the chain below shows that one serial rack) and, for the selected effect, the move arrows (< >: the effect moves one
// place earlier or later in its rack, a bypassed one too), the power and the trash (REMOVE: a slot of the pool is freed, a splitter is switched off). A native tap on a tile selects the effect; the
// + tile opens the native list of the effect types and adds the chosen one at the end of the viewed rack (an effect of a band: at the end of the band). Eight tiles are visible: the window of the chain slides with the
// selection. The panel of the effect has its rack dropdown (the effect moves to another rack and the view follows it), the tabs, up to four choice dropdowns, the display and up to ten dials / toggles in two rows (a row of
// four values is one Q group; the rows of the panel are the groups).
// THE RACKS OF THE BANDS: the page of a splitter has one lane per band (native BandLane component, components/native/band_lane, handles nativeui::fxbands). Its tile opens the chain of the band (scope_): the chain row
// then holds the effects of that band (engine racks 3 .. 9), the header shows "< SPLITTER" (ExitBand: the way up) and the place of the band, and the page of the selected effect is the same table page as in the Main chain.
// A card of a lane opens the chain with its effect selected; order, power and trash are in the header there. The + tile opens the list of the effect types and adds the chosen one at the end of the band. BYPASS is the
// bypass of the band in the engine. The rack dropdown of the page moves an effect to any of the ten racks; REMOVE takes it out of its band.
// LEAVING THE TAB suspends the four banks (suspendNativeFx: writes disarmed, the display values stay readable); prepareSnapshot () fills them before the tab is ever shown (cold pre-population).
#pragma once

#include <cstdint>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../native_fx_bands.h"
#include "../native_fx_chain.h"
#include "../native_fx_cells.h"
#include "../native_fx_header.h"
#include "../filter_style_groups.h"
#include "../q_router.h"
#include "../ui/binding.h"
#include "../ui/choice_names.h"
#include "../ui/content_name.h"
#include "../ui/native_apertures.h"
#include "fx_editor_model.h"
#include "impulse_list.h"
#include "instance_view.h"
#include "native_marker_covers.h"
#include "page_view.h"
#include "q_publish.h"
#include "touch_decoder.h"
#include "ui_bind.h"
#include "ui_stack.h"
#include "synthyboy/content_decode.h"
#include "synthyboy/filter_response.h"
#include "synthyboy/filters/filter_types.h"
#include "synthyboy/fx_rack.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/modulation.h"
#include "synthyboy/params.h"
#include "synthyboy/readout.h"

namespace synthyboy_mpc { namespace overlay {

class FxUi
{
public:
    static constexpr int kElementPage = 6;        // the page of the FX tab (the oscillator is 1, the envelope 2, the LFO 3, the filter 4)

    static constexpr int kCanvasW = 1280, kCanvasH = 800, kTabY = 110, kTabH = 628;

    enum class DrawPass : uint8_t { All, LiveOnly };

    // ---- the geometry of the native header and chain row (tab space + kTabY = screen.2: the rectangles the plugin leaves open) -----------------------------------------------
    static constexpr int kHeaderH = 56, kChainY = 64;
    static constexpr int kTileX = 12, kTileW = 132, kTileH = 84, kTilePitch = 148, kTileTop = 6, kAddTileW = 72;
    static constexpr int kVisibleTiles = nativeui::fxchain::kVisibleSlots;
    ui::Rect headerRect() const noexcept { return { 0, kTabY, w_, kHeaderH }; }
    ui::Rect chainTileRect (int i) const noexcept { return { kTileX + i * kTilePitch, kTabY + kChainY + kTileTop, kTileW, kTileH }; }
    ui::Rect chainAddRect (int count) const noexcept { return { kTileX + std::clamp (count, 0, kVisibleTiles) * kTilePitch, kTabY + kChainY + kTileTop, kAddTileW, kTileH }; }
    bool bandsShown() const noexcept { return editorShown_ && editor_.hasBands() && editor_.bands.bands > 0 && scope_ == 0; }
    FxUi()
    {
        plain_.assign (synthyboy::paramCount(), 0.0f);
        cardItems_.reserve (kMaxItems);
        setCanvas (kCanvasW, kCanvasH);
        setNativeControls (true);
    }

    void setCanvas (int w, int h)
    {
        w_ = w; h_ = h;
        editor_.setCanvas (w);
    }

    FxEditorModel& editor() noexcept { return editor_; }
    const FxEditorModel& editor() const noexcept { return editor_; }

    int selectedSlot() const noexcept { return selectedSlot_; }
    int numCards() const noexcept { return static_cast<int> (cardItems_.size()); }
    const synthyboy::FxRackItem& cardItem (int i) const noexcept { return cardItems_[static_cast<size_t> (i)]; }
    const int* qTargets() const noexcept { return qSlots_.data(); }
    int qSlotCount() const noexcept { return QRouter::kCount; }
    const char* qGroupName() const noexcept { return qName_; }
    void setHostBackground (bool on) noexcept { drawPass_ = on ? DrawPass::LiveOnly : DrawPass::All; }
    bool hostBackground() const noexcept { return &ui::theme::L() == &ui::theme::kLook1 && drawPass_ == DrawPass::LiveOnly; }
    void setNativeControls (bool on) noexcept { nativeControls_ = on; setHostBackground (on); }
    bool nativeControls() const noexcept { return nativeControls_; }
    /** The tab was left: the four banks and the choices stay readable but disarm their writes (page-load pattern rule 6); the root frame is the ordinary one. Nothing is reset to 0 or empty. */
    void leftTab (IInstanceView& inst) noexcept
    {
        inst.suspendNativeFx();
        inst.setUiFullOpen (false);
    }
    int topPage() const noexcept { return 0; }
    /** The chain on the page: 0 the chain of the viewed bus (activeRack ()), 3 .. 9 the chain of that band rack (fxl::bandOfRack). */
    int scope() const noexcept { return scope_; }
    /** The rack the chain row shows: 0 Main, 1 Bus 1, 2 Bus 2 (the rack view of the screen header). */
    int activeRack() const noexcept { return activeRack_; }

    /** Reads the instance: the chain (only when its structure changed), the selected effect with its cells, display data and Q group; takes the presses of the native controls; publishes the banks. */
    void update (IInstanceView& inst, const UiStack& stack, double nowMs, const page::Input& in)
    {
        (void) nowMs;
        (void) stack;
        live_ = in.live;
        fxBudget_ = {};
        inst.fxBudgetStatus (fxBudget_);
        // the structure of the chain: a signature of the parameters that decide it
        readRackStructure (inst);
        const uint64_t generation = inst.stateGeneration();
        const bool sameInstance = lastInstance_ == &inst;
        const bool bindingChanged = generation != stateGeneration_ || ! sameInstance;
        const uint32_t sig = structureSignature();
        if (bindingChanged)
        {
            inst.suspendNativeFx();   // the next publish renews the input revisions of the banks: a gesture of the previous state cannot be applied
            const bool preserve = sameInstance && renderedEditorStillLive();
            selectedItem_ = preserve ? renderedItem_ : Item { false, -1 };
            if (! preserve)
                editor_.setPage (0);
            stateGeneration_ = generation;
            lastInstance_ = &inst;
            selectedSlot_ = 0;
            selectionChanged_ = true;
            dropGesture();
            qSlots_.forget();
            impulses_.close (inst);
            impulseAsked_ = false;
        }
        refreshEditor (inst, sig);
        // The native editor uses the regular instance marker: the page never needs to mask the underlying tab.
        inst.setUiFullOpen (false);
        if (syncNativeChain (inst)
            || syncNativeBands (inst)
            || syncNativeHeader (inst)
            || syncNativeChoices (inst))
        {
            readRackStructure (inst);
            refreshEditor (inst, structureSignature());
        }
        serviceImpulseList (inst);
        syncNativeCells (inst);
        publishNative (inst);
        publishQGroup (inst);
    }
    /** The host popup of the IMPULSE list closed. */
    void closeOwnedList (UiStack&, IInstanceView& inst) { impulses_.close (inst); }

    /** Cold pre-population (page-load pattern rule 7): the data of the Main rack with its first effect (an empty chain when there is none) is read and published through `inst` BEFORE the tab is ever shown; `inst` publishes
        the banks read-only (a private view whose setNativeFx* calls publish with `interactive = false`, the banks then stay suspended). It claims no gesture, no Q group and no root frame. Called after every program or chunk
        change and at the start, with the same `in` as update (). */
    void prepareSnapshot (IInstanceView& inst, const page::Input& in)
    {
        live_ = in.live;
        fxBudget_ = {};
        inst.fxBudgetStatus (fxBudget_);
        readRackStructure (inst);
        stateGeneration_ = inst.stateGeneration();
        lastInstance_ = &inst;
        activeRack_ = 0;
        scope_ = 0;
        windowStart_ = 0;
        selectedItem_ = { false, -1 };
        selectedSlot_ = 0;
        selectionChanged_ = true;
        editor_.setPage (0);
        refreshEditor (inst, structureSignature());
        publishNative (inst);
        syncNativeCellsPublishOnly (inst);
    }

    void drawPageGround (gpu::SceneBuilder&) const noexcept {}

    void draw (gpu::SceneBuilder& sb) const
    {
        if (! hostBackground())
        {
            page::ground (sb);
            clearNativeApertures (sb);
        }
        else
            drawNativeMarkerCovers (sb, "fx");
        // the display (the graph the host cannot draw): its static part, then the live parts
        if (editorShown_ && editor_.hasDisplay() && editor_.display.kind != ui::FxDisplay::Kind::None)
        {
            editor_.display.draw (sb);
            editor_.display.drawLive (sb);
        }
        // The CPU markers (the tile outline with its CPU badge, the CPU LIMIT pill) are skin Images gated by the nativeui::fxcpu flags (cpuMarkers ()).
    }

    bool covers (int x, int y) const noexcept
    {
        const ui::Rect bounds { 0, kTabY, w_, kTabH };
        const bool inTab = bounds.contains (x, y);
        if (! inTab)
            return false;
        bool found = editorShown_ && editor_.isNativeControl (x, y);
        visitNativeChainControls ([&] (ui::Rect area) { found = found || area.contains (x, y); });
        return ! found;
    }

    bool touch (const TouchEvent& ev, UiStack& stack, IInstanceView& inst, double nowMs)
    {
        (void) stack;
        (void) nowMs;
        if (inst.stateGeneration() != stateGeneration_)
        {
            const bool held = gestureDown_;
            dropGesture();
            return held;
        }
        if (ev.kind == TouchEvent::Down)
        {
            dropGesture();
            if (! covers (ev.x, ev.y))
                return false;
            dragSignature_ = chainSig_;
            gestureDown_ = true;   // the touch of a part of the page the overlay owns (the display): swallowed
            beginDisplayDrag (ev, inst);
            return true;
        }
        if (! gestureDown_)
            return false;
        if (displayDrag_.active)
        {
            applyDisplayDrag (ev, inst);
            if (ev.kind == TouchEvent::Up)
                dropGesture();
            return true;
        }
        if (ev.kind == TouchEvent::Up)
            gestureDown_ = false;
        return true;
    }

    void tick (double, UiStack&, IInstanceView&) {}

    /** The mouse wheel: every control of the page is a native cell of the host; the overlay takes no wheel. */
    bool wheel (int, int, int, UiStack&, IInstanceView&, double) { return false; }

    bool fingerDown() const noexcept { return gestureDown_; }
    void dropGesture() noexcept
    {
        gestureDown_ = false;
        displayDrag_ = {};
    }
    void forgetQGroup() noexcept { qSlots_.forget(); }
    /** The hardware knob `knobIndex` (0 .. 3) of the active row turned by `delta`: the member of the row in that slot. A knob moves by `delta` (normalised units), a number or a choice by whole steps, a toggle on / off by the sign. */
    void turnQ (int knobIndex, double delta, UiStack&, IInstanceView& inst)
    {
        if (! editorShown_ || ! editor_.powerOn || selectedSlot_ < 0 || selectedSlot_ >= numCards())
            return;
        const Item item = cardItems_[static_cast<size_t> (selectedSlot_)];
        const int p = editor_.memberControl (editor_.activeRow(), knobIndex);
        const int idx = p >= 0 ? paramIndexOf (item, p) : -1;
        const synthyboy::ParamInfo* pi = editor_.infoOf (p);
        if (idx < 0 || pi == nullptr)
            return;
        const float plain = plainOfControl (item, inst, p);
        if (editor_.isChoice (p) || editor_.baseKind (p) == FxEditorModel::Kind::Number)
        {
            const bool toggle = editor_.baseKind (p) == FxEditorModel::Kind::Toggle;
            const long step = toggle ? (delta > 0.0 ? 1 : (delta < 0.0 ? -1 : 0)) : std::clamp<long> (std::lround (delta), -100000, 100000);
            if (step == 0)
                return;
            if (editor_.isChoice (p))
            {
                int count = pi->numChoices;
                if (std::strcmp (pi->key, "fxfilter.style") == 0)
                    count = synthyboy::filters::filterModelStyleCount (static_cast<int> (std::lround (plainOfKey (item, kindOfItem (item), inst, "fxfilter.model", 0.0f))));
                const int next = binding::turnChoice (static_cast<int> (std::lround (plain)), static_cast<int> (step), std::max (1, count));
                writeChoice (inst, item, p, next);
            }
            else
            {
                const double next = std::clamp (std::round (static_cast<double> (plain)) + static_cast<double> (step), static_cast<double> (pi->min), static_cast<double> (pi->max));
                inst.writeParam (idx, static_cast<float> (synthyboy::toNormalised (*pi, static_cast<float> (next))));
            }
            return;
        }
        const double cur = synthyboy::toNormalised (*pi, plain);
        const double next = binding::turnNorm (cur, delta);
        if (std::fabs (next - cur) >= 1.0e-12)
            uibind::writeNorm (inst, idx, next);
    }

    /** The table index of control p of the effect on the page (-1 none): the parameter of the slot of the pool for a control that is one of the type's own, else the parameter with the control's key (the splitters,
        the force enable of the reverb). The page is the one of `item` (the selected effect). */
    int paramIndexOf (const synthyboy::FxRackItem& item, int p) const noexcept
    {
        const synthyboy::ParamInfo* pi = editor_.infoOf (p);
        if (pi == nullptr)
            return -1;
        const int kind = kindOfItem (item);
        if (item.pool && kind < synthyboy::kNumFxInstanceTypes && p < synthyboy::fxTypeDescriptor (kind).count)
            return synthyboy::fxInstanceKeys (item.index).p[p];
        return static_cast<int> (pi - synthyboy::paramTable());
    }

    // ---- the commands of the native header (power, rack, panel, remove, band) and of the lanes of a splitter ------------------------------------------------------------------------------------------------
    /** POWER of the effect on the page. */
    void setPower (IInstanceView& inst, bool on) { if (selectedItem_.index >= 0) powerCard (inst, selectedItem_, on); }
    /** The rack switch of the page: the effect moves to rack `target` (the page follows it into a band or back to the buses). */
    void moveToRack (IInstanceView& inst, int target)
    {
        if (cardItems_.empty() || selectedSlot_ < 0 || selectedSlot_ >= numCards())
            return;
        const Item item = cardItems_[static_cast<size_t> (selectedSlot_)];
        const synthyboy::FxRacks racks = synthyboy::fxRacks (plain_.data());
        target = std::clamp (target, 0, rackLimit (item));
        int count = 0;
        for (const Item& o : racks.rack[static_cast<size_t> (target)])
            count += ! (o == item);
        std::vector<synthyboy::FxWrite> writes;
        if (synthyboy::fxMove (plain_.data(), item, target, count, writes))
        {
            applyWrites (inst, writes);
            selectedItem_ = item;
            selectionChanged_ = true;
            scope_ = target >= ui::fxl::kFirstBandRack ? target : 0;   // the page follows the effect: into the band it went to, or back to the chain of the buses
            if (target < synthyboy::kNumBusRacks)
                activeRack_ = target;   // the rack view follows it too
            windowStart_ = 0;
        }
    }
    /** The `<` / `>` of the header: the selected effect moves one place earlier (delta -1) or later (+1) in its rack, past the next effect of the chain row (a bypassed effect moves too). The effect stays selected and in the window. */
    void moveSelected (IInstanceView& inst, int delta)
    {
        if (delta != -1 && delta != 1)
            return;
        if (cardItems_.empty() || selectedSlot_ < 0 || selectedSlot_ >= numCards())
            return;
        const int neighbour = selectedSlot_ + delta;
        if (neighbour < 0 || neighbour >= numCards())
            return;
        const Item item = cardItems_[static_cast<size_t> (selectedSlot_)];
        const Item at = cardItems_[static_cast<size_t> (neighbour)];
        const synthyboy::FxRacks racks = synthyboy::fxRacks (plain_.data());
        const int rack = std::clamp (synthyboy::fxItemRack (plain_.data(), item), 0, ui::fxl::kNumRacks - 1);
        int index = -1;   // the final place of the effect: where the neighbour stands in the whole rack (the effects the chain row does not show stay in their places)
        for (size_t i = 0; i < racks.rack[static_cast<size_t> (rack)].size(); ++i)
            if (racks.rack[static_cast<size_t> (rack)][i] == at)
                index = static_cast<int> (i);
        if (index < 0)
            return;
        std::vector<synthyboy::FxWrite> writes;
        if (synthyboy::fxMove (plain_.data(), item, rack, index, writes))
        {
            applyWrites (inst, writes);
            selectedItem_ = item;
            selectionChanged_ = true;
        }
    }
    /** REMOVE: a slot of the pool is freed, a splitter is switched off. */
    void removeSelected (IInstanceView& inst)
    {
        if (cardItems_.empty() || selectedSlot_ < 0 || selectedSlot_ >= numCards())
            return;
        const Item item = cardItems_[static_cast<size_t> (selectedSlot_)];
        std::vector<synthyboy::FxWrite> writes;
        bool removed = false;
        if (item.pool)
        {
            readSlotParameters (inst, item.index);
            removed = synthyboy::fxRemoveSlot (plain_.data(), item.index, writes);
        }
        else
        {   // an off splitter is not on the page
            synthyboy::fxSetOn (plain_.data(), item, false, writes);
            removed = true;
        }
        if (removed)
        {
            applyWrites (inst, writes);
            selectedItem_ = { false, -1 };
            selectedSlot_ = std::max (0, selectedSlot_ - 1);
            selectionChanged_ = true;
        }
    }
    /** A cell of an effect wrote the plain value `index` of a choice (a model change of the FX filter clamps the style to the styles of the model). */
    void writeChoice (IInstanceView& inst, const synthyboy::FxRackItem& item, int p, int index)
    {
        const synthyboy::ParamInfo* pi = editor_.infoOf (p);
        const int idx = paramIndexOf (item, p);
        if (idx < 0 || pi == nullptr)
            return;
        inst.writeParam (idx, static_cast<float> (synthyboy::toNormalised (*pi, static_cast<float> (index))));
        if (std::strcmp (pi->key, "fxfilter.model") == 0)
            clampStyle (inst, item, filtersStyleCount (index));
    }

    /** The lane of band `band` of the splitter on the page: the chain of the band opens. */
    void openBand (int band)
    {
        const int rack = bandRackOfSelected (band);
        if (rack >= 0)
            enterBand (rack, { false, -1 });
    }
    /** The type the list of a lane's + tile chose: it is added at the end of the band and the chain of the band opens with it. */
    bool bandAdd (IInstanceView& inst, int band, int type)
    {
        const int rack = bandRackOfSelected (band);
        if (rack < 0 || type <= synthyboy::kFxTypeNone || type >= ui::fxl::kKindSplitterLh || poolFull())
            return false;
        enterBand (rack, { false, -1 });
        return addEffect (inst, type);
    }
    /** A tap on card `card` of a lane: the band opens with that effect selected. */
    void bandSelect (int band, int card)
    {
        const int rack = bandRackOfSelected (band);
        if (rack < 0)
            return;
        const std::vector<Item>& items = bandItems_[static_cast<size_t> (rack - ui::fxl::kFirstBandRack)];
        if (card >= 0 && card < static_cast<int> (items.size()))
            enterBand (rack, items[static_cast<size_t> (card)]);
    }
    /** The BYPASS switch of a lane: the engine parameter of the band. */
    void bandBypass (IInstanceView& inst, int band, bool on)
    {
        const int kind = editor_.currentType();
        const char* key = ui::fxl::bandBypassKey (kind, band);
        if (key != nullptr && editor_.powerOn)
            writePlainOfKey (inst, key, on ? 1.0f : 0.0f);
    }

private:
    using Item = synthyboy::FxRackItem;
    static constexpr int kMaxItems = nativeui::fxheader::kItems;   // room for every effect of a chain: the slots of the pool and the splitters
    static int itemCode (const Item& item) noexcept { return item.pool ? nativeui::fxheader::kPoolItem + item.index : item.index; }
    int firstCard() const noexcept { return windowStart_; }
    int visibleCards() const noexcept { return std::clamp (numCards() - firstCard(), 0, kVisibleTiles); }
    /** The window of eight tiles slides with the selection: the selected effect is always in it, and an effect on the edge of the window shows its neighbour beyond (so every effect of a long chain can be reached by taps). */
    void slideWindow() noexcept
    {
        const int n = numCards();
        windowStart_ = std::clamp (windowStart_, 0, std::max (0, n - kVisibleTiles));
        if (selectedSlot_ < 0 || selectedSlot_ >= n)
            return;
        if (selectedSlot_ < windowStart_)
            windowStart_ = selectedSlot_;
        else if (selectedSlot_ >= windowStart_ + kVisibleTiles)
            windowStart_ = selectedSlot_ - kVisibleTiles + 1;
        if (selectedSlot_ == windowStart_ + kVisibleTiles - 1 && selectedSlot_ < n - 1)
            ++windowStart_;
        else if (selectedSlot_ == windowStart_ && windowStart_ > 0)
            --windowStart_;
        windowStart_ = std::clamp (windowStart_, 0, std::max (0, n - kVisibleTiles));
    }

    uint32_t structureSignature() const noexcept
    {
        uint32_t h = 2166136261u ^ static_cast<uint32_t> (scope_ * 7919 + activeRack_ * 104729);
        for (int index : synthyboy::fxRackStructureIndices())
        {
            uint32_t bits;
            const float value = plain_[static_cast<size_t> (index)];
            std::memcpy (&bits, &value, sizeof bits);
            h = (h ^ bits) * 16777619u;
        }
        return h;
    }

    /** The page of an item: the type of a slot, or the kind of a splitter. */
    int kindOfItem (const Item& item) const noexcept
    {
        const int type = synthyboy::fxItemType (plain_.data(), item);
        if (type != synthyboy::kFxTypeNone)
            return type;
        return ! item.pool && item.index >= 0 && item.index < synthyboy::kNumFxSplitters ? ui::fxl::kKindSplitterLh + item.index : synthyboy::kFxTypeNone;
    }

    /** The cards of the chain row: the items of the viewed rack in processing order (the selected splitter stays while it is off); in a band the slots of that band rack. */
    void rebuildChain()
    {
        const synthyboy::FxRacks racks = synthyboy::fxRacks (plain_.data());
        cardItems_.clear();
        for (int r = ui::fxl::kFirstBandRack; r < ui::fxl::kNumRacks; ++r)
            bandItems_[static_cast<size_t> (r - ui::fxl::kFirstBandRack)] = racks.rack[static_cast<size_t> (r)];
        if (scope_ != 0)   // the chain of a band: every module that sits in the rack (a bypassed one stays on the page, its power is off)
        {
            for (const synthyboy::FxRackItem& item : racks.rack[static_cast<size_t> (scope_)])
                if (numCards() < kMaxItems)
                    cardItems_.push_back (item);
        }
        else
        {
            const synthyboy::FxRacks* shown = &racks;
            synthyboy::FxRacks withSelected;
            if (selectedItem_.index >= 0 && ! selectedItem_.pool && ! synthyboy::fxItemOn (plain_.data(), selectedItem_))
            {   // the selected splitter keeps its place while it is off
                std::vector<synthyboy::FxWrite> writes;
                synthyboy::fxSetOn (plain_.data(), selectedItem_, true, writes);
                std::vector<float> view = plain_;
                synthyboy::fxApply (view.data(), writes);
                withSelected = synthyboy::fxRacks (view.data());
                shown = &withSelected;
            }
            for (const synthyboy::FxRackItem& item : shown->rack[static_cast<size_t> (activeRack_)])
                if (numCards() < kMaxItems)
                    cardItems_.push_back (item);
        }
        if (cardItems_.empty())
        {
            selectedSlot_ = 0;
            selectedItem_ = { false, -1 };
            windowStart_ = 0;
            return;
        }
        int found = -1;
        for (size_t i = 0; i < cardItems_.size(); ++i)
            if (selectedItem_.index >= 0 && cardItems_[i] == selectedItem_)
                found = static_cast<int> (i);
        if (found >= 0)
            selectedSlot_ = found;
        else
        {
            selectedSlot_ = std::clamp (selectedSlot_, 0, static_cast<int> (cardItems_.size()) - 1);
            selectedItem_ = cardItems_[static_cast<size_t> (selectedSlot_)];
        }
    }

    static void upper (char* out, size_t cap, const char* in)
    {
        size_t i = 0;
        for (; in != nullptr && in[i] != '\0' && i + 1 < cap; ++i)
            out[i] = static_cast<char> (std::toupper (static_cast<unsigned char> (in[i])));
        out[i] = '\0';
    }

    /** The kinds the + tile list offers: every type and splitter in the Main chain, every type in a band; with a full pool only the splitters that are off. */
    int offeredKinds (int* out) const noexcept
    {
        int n = 0;
        for (int k = 1; k < ui::fxl::kNumKinds; ++k)
        {
            const bool splitter = k >= ui::fxl::kKindSplitterLh;
            if (splitter ? scope_ == 0 && (! poolFull() || ! synthyboy::fxItemOn (plain_.data(), { false, k - ui::fxl::kKindSplitterLh })) : ! poolFull())
                out[n++] = k;
        }
        return n;
    }

    /** The value (plain) of control p of the item, from the instance: a slot of the pool stores the normalised value of the type's own parameters (fxInstancePlain turns it into the plain value of its schema row), the other
        controls (the splitters, the force enable of the reverb) are parameters of their own. */
    float plainOfControl (const Item& item, IInstanceView& inst, int p) const
    {
        const synthyboy::ParamInfo* pi = editor_.infoOf (p);
        const int idx = paramIndexOf (item, p);
        if (pi == nullptr || idx < 0)
            return 0.0f;
        const float v = inst.param (idx);
        const int kind = kindOfItem (item);
        const bool own = item.pool && kind < synthyboy::kNumFxInstanceTypes && p < synthyboy::fxTypeDescriptor (kind).count;
        return own ? synthyboy::fxInstancePlain (kind, p, v) : v;
    }

    /** The value of the parameter with the key `key` of the selected effect (plain), or `def` when the effect has no such control. */
    float plainOfKey (const Item& item, int, IInstanceView& inst, const char* key, float def) const
    {
        const int p = editor_.controlOfKey (key);
        return p >= 0 && paramIndexOf (item, p) >= 0 ? plainOfControl (item, inst, p) : def;
    }

    // Keep table indexing for the rack helpers. The editor reads its live controls directly.
    void readRackStructure (const IInstanceView& inst)
    {
        for (int index : synthyboy::fxRackStructureIndices())
            plain_[static_cast<size_t> (index)] = inst.param (index);
    }

    // ADD and REMOVE compare the slot payload and targeting modulation routes to their defaults before emitting writes.
    void readSlotParameters (const IInstanceView& inst, int slot)
    {
        for (int index : synthyboy::fxInstanceKeys (slot).p)
            plain_[static_cast<size_t> (index)] = inst.param (index);
        for (int route = 0; route < synthyboy::kNumModSlots; ++route)
            for (int index : synthyboy::modSlotParams (route).indices())
                if (index >= 0)
                    plain_[static_cast<size_t> (index)] = inst.param (index);
    }

    void refreshEditor (IInstanceView& inst, uint32_t signature)
    {
        if (signature != chainSig_ || selectionChanged_)
        {
            if (displayDrag_.active)
                dropGesture();
            chainSig_ = signature;
            selectionChanged_ = false;
            rebuildChain();
            slideWindow();
        }
        pullEditor (inst);
        if (numCards() > kVisibleTiles)
            std::snprintf (chainPath_, sizeof chainPath_, "%s%sFX %d-%d / %d",
                           scope_ != 0 ? editor_.path() : "", scope_ != 0 ? "   |   " : "",
                           firstCard() + 1, firstCard() + visibleCards(), numCards());
        else
            ui::setText (chainPath_, sizeof chainPath_, scope_ != 0 ? editor_.path() : "");
        editorShown_ = ! cardItems_.empty();
        renderedItem_ = editorShown_ ? selectedItem_ : Item { false, -1 };
    }

    bool nativeAddAvailable() const noexcept
    {
        if (! poolFull())
            return true;
        int kinds[ui::fxl::kNumKinds];
        return offeredKinds (kinds) > 0;
    }
    bool poolFull() const noexcept { return synthyboy::fxFirstFreeSlot (plain_.data()) < 0; }

    /** The rectangles of the native controls of the header, the chain row and the band lanes (the plugin leaves them open and takes no touch there). */
    template <typename Visit>
    void visitNativeChainControls (Visit&& visit) const
    {
        visit (headerRect());
        visit (chainAddRect (visibleCards()));
        for (int i = 0; i < visibleCards(); ++i)
            visit (chainTileRect (i));
    }

    nativeui::fxbands::State nativeBands() const noexcept
    {
        if (! bandsShown())
            return {};
        nativeui::fxbands::State state = editor_.bands;
        state.shown = true;
        state.structure = chainSig_ ^ 0x5bd1e995u;
        return state;
    }

    /** The presses of the native lanes: the tile opens the band, a card opens it with its effect, BYPASS switches the band, the list of the + tile adds an effect. */
    bool syncNativeBands (IInstanceView& inst)
    {
        namespace b = nativeui::fxbands;
        const auto state = nativeBands();
        if (! state.shown)
            return false;
        for (int handle = 0; handle < b::kHandles; ++handle)
        {
            float value;
            if (! inst.takeNativeFxBands (handle, state, value))
                continue;
            const int lane = handle / b::kLaneHandles, field = handle % b::kLaneHandles;
            bool applied = false;
            if (field == b::Open && value >= 0.5f)
            {
                openBand (lane);
                applied = true;
            }
            else if (field == b::Add)
                applied = bandAdd (inst, lane, static_cast<int> (std::lround (value * b::kAddTypes)));
            else if (field >= b::Select && field < b::Select + b::kCards && value >= 0.5f)
            {
                bandSelect (lane, field - b::Select);
                applied = true;
            }
            else if (field == b::Bypass && state.lane[static_cast<size_t> (lane)].bypassed != (value >= 0.5f))
            {
                bandBypass (inst, lane, value >= 0.5f);
                applied = true;
            }
            if (applied)
            {
                dropGesture();
                return true;
            }
        }
        return false;
    }

    /** The chain row: eight tiles of the viewed rack (the window), the + tile when something can still be added. */
    nativeui::fxchain::State nativeChain() const noexcept
    {
        namespace c = nativeui::fxchain;
        c::State state;
        int kinds[ui::fxl::kNumKinds];
        const int offered = offeredKinds (kinds);
        state.mode = nativeAddAvailable() ? c::CanAdd : c::Full;
        state.scope = scope_;
        state.structure = chainSig_ ^ (static_cast<uint32_t> (windowStart_) * 2654435761u);
        state.count = visibleCards();
        const int selected = selectedSlot_ - firstCard();
        state.selected = ! cardItems_.empty() && selected >= 0 && selected < state.count ? selected + 1 : 0;
        for (int i = 0; i < offered; ++i)
            state.offered |= 1u << (kinds[i] - 1);
        for (int i = 0; i < state.count; ++i)
        {
            const auto& item = cardItem (firstCard() + i);
            state.cards[static_cast<size_t> (i)] = { itemCode (item),
                kindOfItem (item), synthyboy::fxItemRack (plain_.data(), item), synthyboy::fxItemOn (plain_.data(), item) };
        }
        return state;
    }

    /** The presses of the chain row: a tap on a tile selects it (the window slides), the + tile adds the type the native list chose. */
    bool syncNativeChain (IInstanceView& inst)
    {
        namespace c = nativeui::fxchain;
        const auto state = nativeChain();
        for (int action = c::Select; action <= c::Menu; ++action)
        {
            if (action >= c::Select + c::kVisibleSlots && action < c::Menu)
                continue;
            float value;
            if (! inst.takeNativeFxChain (action, state, value))
                continue;
            bool applied = false;
            if (action < c::Select + c::kVisibleSlots)
            {
                const int slot = action - c::Select;
                if (value >= 0.5f && slot < state.count && firstCard() + slot != selectedSlot_)
                {
                    selectCard (firstCard() + slot);
                    applied = true;
                }
            }
            else
            {
                const int type = static_cast<int> (std::lround (value * c::kTypes));
                applied = type > 0 && state.available (type - 1) && addEffect (inst, type);
            }
            if (applied)
            {
                dropGesture();
                return true;
            }
        }
        return false;
    }

    /** The header of the page: the rack view and the way up from a band are always there; the rest belongs to the selected effect. */
    nativeui::fxheader::State nativeHeader() const noexcept
    {
        namespace h = nativeui::fxheader;
        h::State state;
        state.activeRack = std::clamp (activeRack_, 0, synthyboy::kNumBusRacks - 1);
        state.inBand = scope_ != 0;
        state.path = chainPath_;
        state.hasSelection = editorShown_ && selectedItem_.index >= 0 && editor_.nativeLayout() != 0;
        if (! state.hasSelection)
            return state;
        const auto& ed = editor_;
        state.item = itemCode (selectedItem_);
        state.kind = kindOfItem (selectedItem_);
        state.layout = ed.nativeLayout() == 2 ? h::SplitterLanes : h::EffectPanel;
        state.rack = ed.rackIndex;
        state.bandMode = ed.nativeBandShown() ? h::AllBands : h::NoBand;
        state.band = state.bandMode != h::NoBand ? ed.effectiveBand() : -1;
        state.tab = ed.pageIndex();
        state.panelCount = ed.numPages();
        state.powerOn = ed.powerOn;
        state.canMoveLeft = selectedSlot_ > 0;
        state.canMoveRight = selectedSlot_ >= 0 && selectedSlot_ < numCards() - 1;
        for (int i = 0; i < nativeui::kFxChoices; ++i)
        {
            const nativeui::ChoiceSlot slot = nativeChoice (i);
            const auto* source = slot.isBand() || slot.source < 0 ? nullptr : nativeui::fxSourceInfo (slot.source);
            state.choiceGate[i] = ! slot.live() ? h::NoChoice : h::choiceLookOf (source != nullptr ? source->key : nullptr, source != nullptr ? source->numChoices : 0);
        }
        state.title = ed.title();
        state.notice = ed.notice;
        for (int i = 0; i < 3 && i < ed.numPages(); ++i)
            state.tabLabels[i] = ed.pageName (i);
        return state;
    }

    /** The presses of the header: the rack view, the way up from a band, the move arrows, the power, the trash, the rack move dropdown and the panel tabs. */
    bool syncNativeHeader (IInstanceView& inst)
    {
        namespace h = nativeui::fxheader;
        const auto state = nativeHeader();
        for (int field = h::Power; field < h::kFields; ++field)
        {
            float value;
            if (! inst.takeNativeFxHeader (field, state, value))
                continue;
            bool applied = false;
            if (field == h::ActiveRack)
            {
                const int rack = std::clamp (static_cast<int> (std::lround (value * 2.0f)), 0, synthyboy::kNumBusRacks - 1);
                if (rack != activeRack_ && scope_ == 0)
                {
                    viewRack (rack);
                    applied = true;
                }
            }
            else if (field == h::ExitBand)
            {
                if (value >= 0.5f && scope_ != 0)
                {
                    leaveBand();
                    applied = true;
                }
            }
            else if (field == h::Power)
            {
                if ((value >= 0.5f) != state.on())
                {
                    setPower (inst, value >= 0.5f);
                    applied = true;
                }
            }
            else if (field == h::Rack)
            {
                const int rack = static_cast<int> (std::lround (value * (state.rackCount() - 1)));
                if (rack != state.rack)
                {
                    moveToRack (inst, rack);
                    applied = true;
                }
            }
            else if (field == h::Page)
            {
                const int panel = static_cast<int> (std::lround (value * 2.0f));
                if (panel >= 0 && panel < state.tabCount() && panel != state.tabIndex())
                {
                    editor_.setPage (panel);
                    applied = true;
                }
            }
            else if (field == h::Remove)
            {
                if (value >= 0.5f)
                {
                    removeSelected (inst);
                    applied = true;
                }
            }
            else if (field == h::MoveLeft || field == h::MoveRight)
            {
                if (value >= 0.5f)
                {
                    moveSelected (inst, field == h::MoveLeft ? -1 : 1);
                    applied = true;
                }
            }
            if (applied)
            {
                dropGesture();
                return true;
            }
        }
        return false;
    }

    /** The four choices of the panel (Choice 0 .. 3, the look: fxheader::choiceLookOf): the live control of each slot of the table of the effect, or the view-local BAND selector of the compressor. */
    nativeui::ChoiceSlot nativeChoice (int index) const noexcept
    {
        nativeui::ChoiceSlot slot;
        const auto& ed = editor_;
        if (! editorShown_ || ed.nativeLayout() != 1)
            return slot;
        const int p = ed.choiceControl (index);
        if (p < 0)
            return slot;
        ed.nameOf (p, slot.label, sizeof slot.label);
        if (p == FxEditorModel::kSel)
        {
            slot.target = nativeui::ChoiceSlot::kBandTarget;
            slot.kind = nativeui::kFxDial;
            return slot;
        }
        const auto* source = ed.infoOf (p);
        if (source == nullptr)
            return slot;
        slot.target = paramIndexOf (selectedItem_, p);
        slot.source = nativeui::fxSourceOf (source->key);
        slot.kind = ed.nativeKindOf (p);
        return slot;
    }

    /** The presses of the choice dropdowns: a choice is written to the engine at once (a model change of the FX filter clamps the style); BAND selects the band the Q groups and the display follow. */
    bool syncNativeChoices (IInstanceView& inst)
    {
        auto& ed = editor_;
        for (int index = 0; index < nativeui::kFxChoices; ++index)
        {
            const nativeui::ChoiceSlot slot = nativeChoice (index);
            float value;
            if (! slot.live() || ! inst.takeNativeFxChoice (index, slot, value))
                continue;
            if (ed.isIgnored (ed.choiceControl (index)))
                continue;
            if (slot.isBand())
            {
                const int band = std::clamp (static_cast<int> (std::lround (value * 2.0f)), 0, 2);
                if (nativeHeader().permitsBand (band))
                {
                    dropGesture();
                    ed.setBand (band);   // a view-local choice, no parameter: the next refresh publishes the Q groups of the band
                    return true;
                }
                continue;
            }
            if (slot.target < 0 || slot.source < 0)
                continue;
            const nativeui::FxCell cell { slot.target, slot.source, slot.kind };
            if (std::strcmp (nativeui::fxSourceInfo (slot.source)->key, "fxfilter.style") == 0)
            {
                // the grouped list: the row is a (model, style) pair, both parameters of the effect are written together
                int model = 0, style = 0;
                const int modelP = ed.controlOfKey ("fxfilter.model");
                const int modelIdx = modelP >= 0 ? paramIndexOf (selectedItem_, modelP) : -1;
                if (modelIdx < 0 || ! nativeui::filterstyles::decode (value, model, style))
                    continue;
                const auto& modelInfo = *ed.infoOf (modelP);
                const auto& styleInfo = *nativeui::fxSourceInfo (cell.source);
                const float modelNorm = synthyboy::toNormalised (modelInfo, static_cast<float> (model));
                const float styleNorm = synthyboy::toNormalised (styleInfo, static_cast<float> (style));
                if (std::fabs (synthyboy::toNormalised (modelInfo, inst.param (modelIdx)) - modelNorm) <= 1.0e-6f
                    && std::fabs (synthyboy::toNormalised (styleInfo, inst.param (cell.target)) - styleNorm) <= 1.0e-6f)
                    continue;
                ed.focusNativeControl (ed.choiceControl (index));
                inst.writeParam (modelIdx, modelNorm);
                inst.writeParam (cell.target, styleNorm);
                pullEditor (inst);
                return true;
            }
            const float norm = nativeui::fxEngineValue (cell, value);
            const auto& real = synthyboy::paramTable()[cell.target];
            if (std::fabs (synthyboy::toNormalised (real, inst.param (cell.target)) - norm) > 1.0e-6f)
            {
                ed.focusNativeControl (ed.choiceControl (index));
                inst.writeParam (cell.target, norm);
                pullEditor (inst);
                return true;
            }
        }
        return false;
    }

    /** The list of the IMPULSE field: a row of the preset is chosen at once, a file is loaded in the background and chosen when it is there. */
    void serviceImpulseList (IInstanceView& inst)
    {
        const int p = editorShown_ ? editor_.controlOfKey ("convolve.ir") : -1;
        const int param = p >= 0 ? paramIndexOf (selectedItem_, p) : -1;
        if (inst.takeImpulseBrowse() && param >= 0)
            impulses_.open (inst, param, static_cast<int> (std::lround (plainOfControl (selectedItem_, inst, p))));
        if (! impulses_.isOpen())
            return;
        if (impulses_.param() != param)   // another effect is on the page now
        {
            impulses_.close (inst);
            inst.requestScreenListClose();
            return;
        }
        impulses_.publish (inst,
            [&] (int choice)
            {
                inst.cancelImpulse();
                editor_.focusNativeControl (p);
                writeChoice (inst, selectedItem_, p, choice);
                pullEditor (inst);
            },
            [&] (const std::string& path)
            {
                editor_.focusNativeControl (p);
                inst.requestImpulse (param, path);
                impulseAsked_ = true;
                pullEditor (inst);
            });
    }

    /** Publishes the four banks and the choices (the cells follow in syncNativeCells): the values and texts first, the gates and the layout last. */
    void publishNative (IInstanceView& inst) const
    {
        nativeui::ChoiceSlot choices[nativeui::kFxChoices];
        for (int i = 0; i < nativeui::kFxChoices; ++i)
            choices[i] = nativeChoice (i);
        inst.setNativeFxChoices (choices, nativeui::kFxChoices);
        inst.setNativeFxChain (nativeChain());
        inst.setNativeFxBands (nativeBands());
        inst.setNativeFxHeader (nativeHeader());
        inst.setNativeFxCpu (cpuMarkers());
    }

    /** The flags of the FX tab the skin gates on (native_fx_cpu.h): bit i = the effect in chain tile i is bypassed by the tier-low 35% FX CPU budget, bit `fxcpu::kDisplay` = the effect of the open
        panel is. */
    uint32_t cpuMarkers() const noexcept
    {
        uint32_t bits = 0u;
        if (fxBudget_.overSlots == 0u)
            return bits;
        const int n = std::min (visibleCards(), nativeui::fxcpu::kTiles);
        for (int i = 0; i < n; ++i)
            if (itemOverBudget (cardItem (firstCard() + i)))
                bits |= 1u << i;
        if (editorShown_ && itemOverBudget (selectedItem_))
            bits |= 1u << nativeui::fxcpu::kDisplay;
        return bits;
    }

    void clearNativeApertures (gpu::SceneBuilder& sb) const
    {
        const auto clear = [&] (ui::Rect area) { ui::clearNativeCell (sb, area); };
        visitNativeChainControls (clear);
        if (editorShown_)
            editor_.visitNativeControls (clear);
    }

    /** The control of slot `slot` (0 .. 9) of the grid of the panel: the engine parameter behind it, the format of its source and the kind of cell. */
    nativeui::FxCell nativeCell (int slot) const noexcept
    {
        const auto& ed = editor_;
        if (! editorShown_)
            return {};
        const int p = ed.slotControl (slot);
        const int kind = ed.nativeKindOf (p);
        if (kind == nativeui::kFxHidden)
            return {};
        const auto* source = ed.infoOf (p);
        return { paramIndexOf (selectedItem_, p), nativeui::fxSourceOf (source->key), kind };
    }

    /** The cells of the grid: the presses of the dials and toggles are written to the engine, then the cells of the (possibly changed) page are published. A page, rack or power change swaps the cells in one publish: no empty pass. */
    void syncNativeCells (IInstanceView& inst)
    {
        auto& ed = editor_;
        const int layout = editorShown_ ? ed.nativeLayout() : 0;
        if (layout == 0)
        {
            nativeui::FxCell none[nativeui::kFxSlotCount];
            inst.setNativeFxCells (0, none);
            return;
        }
        for (int slot = 0; slot < nativeui::kFxSlotCount; ++slot)
        {
            const auto cell = nativeCell (slot);
            float value;
            if (inst.takeNativeFxCell (slot, cell, value) && cell.target >= 0 && ! ed.isIgnored (ed.slotControl (slot)))
            {
                const float norm = nativeui::fxEngineValue (cell, value);
                const auto& real = synthyboy::paramTable()[cell.target];
                const float before = synthyboy::toNormalised (real, inst.param (cell.target));
                if (std::fabs (before - norm) > 1.0e-6f)
                {
                    ed.focusNativeControl (ed.slotControl (slot));
                    inst.writeParam (cell.target, norm);
                    // A change to SYNC, BAND MODE or MODEL can replace cells;
                    // the following queued writes see only that updated layout.
                    pullEditor (inst);
                    if (ed.nativeLayout() != layout)
                        break;
                }
            }
        }
        syncNativeCellsPublishOnly (inst);
    }
    void syncNativeCellsPublishOnly (IInstanceView& inst) const
    {
        const int layout = editorShown_ ? editor_.nativeLayout() : 0;
        nativeui::FxCell cells[nativeui::kFxSlotCount];
        const char* names[nativeui::kFxSlotCount] = {};
        if (layout != 0)
            for (int slot = 0; slot < nativeui::kFxSlotCount; ++slot)
            {
                cells[slot] = nativeCell (slot);
                names[slot] = editor_.tableNameOf (editor_.slotControl (slot));
            }
        inst.setNativeFxCells (layout, cells, names);
    }

    /** The rack view of the header: the chain row shows rack `rack` (0 Main, 1 Bus 1, 2 Bus 2), its first effect is selected. */
    void viewRack (int rack) noexcept
    {
        activeRack_ = std::clamp (rack, 0, synthyboy::kNumBusRacks - 1);
        selectedItem_ = { false, -1 };
        selectedSlot_ = 0;
        windowStart_ = 0;
        selectionChanged_ = true;
        editor_.setActiveRow (0);
        qSlots_.forget();
    }

    /** The style count of a model of the FX filter. */
    static int filtersStyleCount (int model) noexcept { return synthyboy::filters::filterModelStyleCount (model); }

    /** A style beyond the styles of the model is written back to the last one of them. */
    void clampStyle (IInstanceView& inst, const Item& item, int count)
    {
        const int styleP = editor_.controlOfKey ("fxfilter.style");
        const int styleIdx = styleP >= 0 ? paramIndexOf (item, styleP) : -1;
        if (styleIdx < 0 || count <= 0)
            return;
        if (static_cast<int> (std::lround (plainOfControl (item, inst, styleP))) >= count)
        {
            const synthyboy::ParamInfo* spi = editor_.infoOf (styleP);
            if (spi != nullptr)
                inst.writeParam (styleIdx, static_cast<float> (synthyboy::toNormalised (*spi, static_cast<float> (count - 1))));
        }
    }

    /** The page of the selected effect from the instance: the table of its controls, which ones are live, the header facts, the display. The values of the cells are the host's own (the native bridge reads the engine). */
    void pullEditor (IInstanceView& inst)
    {
        if (cardItems_.empty() || selectedSlot_ >= static_cast<int> (cardItems_.size()))
        {
            // An empty band still has a route and a way back to its splitter.
            pullPath (editor_, scope_ != 0 ? scope_ : activeRack_);
            return;
        }
        const Item item = cardItems_[static_cast<size_t> (selectedSlot_)];
        const int kind = kindOfItem (item);
        FxEditorModel& ed = editor_;
        ed.notice[0] = '\0';
        std::string failure;
        const int load = impulseAsked_ ? inst.contentLoad (&failure) : 0;
        impulseAsked_ = load == 1 || load == 3;
        if (kind == synthyboy::kFxTypeConvolve && impulseAsked_)
            std::snprintf (ed.notice, sizeof ed.notice, "%s", load == 1 ? "loading ..." : failure.c_str());
        else if (const int choice = kind == synthyboy::kFxTypeConvolve ? static_cast<int> (std::lround (plainOfKey (item, kind, inst, "convolve.ir", 0.0f))) : 0; choice > 0)
        {
            // the impulse this Convolve asks for is not there: the effect is bypassed, the page says which file it wants
            const auto content = inst.oscContent();
            const auto at = static_cast<size_t> (choice - 1);
            if (content.prepared == nullptr || ! synthyboy::contentSlotUsable (*content.prepared, synthyboy::ContentSlotKind::impulse, choice - 1))
            {
                const bool named = content.state != nullptr && at < content.state->impulses.size() && ! content.state->impulses[at].file.empty();
                if (named)
                    std::snprintf (ed.notice, sizeof ed.notice, "content missing: %s", ui::contentname::display (content.state->impulses[at].name, content.state->impulses[at].file).c_str());
                else
                    std::snprintf (ed.notice, sizeof ed.notice, "no impulse loaded");
            }
        }
        ed.setType (kind, true);   // every effect can be removed
        // the state of the effect decides which controls are live (the table of the effect, ui/fx_layout.h): the rows that have nothing live close up
        auto valueOf = [&] (const char* key) { return plainOfKey (item, kind, inst, key, 0.0f); };
        if (displayDrag_.active && ! ed.sameConditions (valueOf))
            dropGesture();
        ed.setState (valueOf);
        const int styleP = ed.controlOfKey ("fxfilter.style");
        if (styleP >= 0 && paramIndexOf (item, styleP) >= 0)   // a model with fewer styles than the stored one: the style is the last of the model
            clampStyle (inst, item, filtersStyleCount (static_cast<int> (std::lround (plainOfKey (item, kind, inst, "fxfilter.model", 0.0f)))));
        // the power, the rack
        ed.powerOn = synthyboy::fxItemOn (plain_.data(), item);
        ed.setModuleEnabled (ed.powerOn);
        ed.display.setInactive (! ed.powerOn);
        const int rack = synthyboy::fxItemRack (plain_.data(), item);
        ed.rackCount = rackChoices (item);
        ed.rackIndex = std::clamp (rack, 0, ed.rackCount - 1);
        pullPath (ed, rack);
        if (ed.hasBands())
            pullBands (inst, item, kind);
        pullDisplay (inst, item, kind, ed.display);
    }

    /** The racks an item can be moved to: Main, Bus 1, Bus 2 and the seven band racks, for a splitter the three buses. */
    static int rackChoices (const Item& item) noexcept { return item.pool ? ui::fxl::kNumRacks : synthyboy::kNumBusRacks; }

    /** The place of the effect over its name: "MAIN CHAIN", "BUS 1 CHAIN", or for an effect of a band "SPLITTER L/M/H > MID BAND" (the text of a parameter holds 31 characters). */
    void pullPath (FxEditorModel& ed, int rack)
    {
        char path[72];
        int kind = 0, band = 0;
        if (rack >= ui::fxl::kFirstBandRack && ui::fxl::bandOfRack (rack, kind, band))
        {
            char sp[24];
            upper (sp, sizeof sp, ui::fxl::layoutOf (kind).name);
            std::snprintf (path, sizeof path, "%s  >  %s BAND", sp, ui::fxl::bandName (kind, band));
        }
        else
            std::snprintf (path, sizeof path, "%s CHAIN", ui::fxl::rackName (rack));
        ed.setPath (path);
    }

    /** The lanes of the page of a splitter: per band the facts of the tile and the cards of its rack. */
    void pullBands (IInstanceView& inst, const Item& item, int kind)
    {
        namespace b = nativeui::fxbands;
        b::State& board = editor_.bands;
        const auto val = [&] (const char* key) { return key != nullptr ? plainOfKey (item, kind, inst, key, 0.0f) : 0.0f; };
        const bool two = kind == ui::fxl::kKindSplitterLh, three = kind == ui::fxl::kKindSplitterLmh;
        const float low = two ? val ("splitter_lh.freq") : three ? val ("splitter_lmh.freq_low") : 0.0f;
        const float high = three ? val ("splitter_lmh.freq_high") : 0.0f;
        const bool splitterOn = synthyboy::fxItemOn (plain_.data(), item), room = ! poolFull();
        board.bands = std::min (ui::fxl::bandsOfSplitter (kind), b::kLanes);
        for (int band = 0; band < board.bands; ++band)
        {
            const std::vector<Item>& items = bandItems_[static_cast<size_t> (ui::fxl::bandRack (kind, band) - ui::fxl::kFirstBandRack)];
            b::Lane& lane = board.lane[static_cast<size_t> (band)];
            lane = {};
            lane.kind = kind;
            lane.band = band;
            lane.colour = band == 0 ? 0 : (band == board.bands - 1 ? 3 : 1);
            lane.count = static_cast<int> (items.size());
            lane.low = low;
            lane.high = high;
            lane.bypassed = val (ui::fxl::bandBypassKey (kind, band)) > 0.5f;
            lane.idle = ! splitterOn;
            lane.addAvail = room;
            for (int i = 0; i < std::min (lane.count, b::kCards); ++i)
            {
                const Item& card = items[static_cast<size_t> (i)];
                lane.cards[static_cast<size_t> (i)] = { itemCode (card), kindOfItem (card), synthyboy::fxItemOn (plain_.data(), card) };
            }
        }
    }


    static float beatsOfDivision (int d) noexcept
    {
        static const float kBeats[9] = { 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f };
        return kBeats[std::clamp (d, 0, 8)];
    }
    /** The delay time in milliseconds: free, or a note value at the tempo of the host (straight, dotted, triplet). */
    float delayMs (const Item& item, int type, IInstanceView& inst, const char* timeKey, const char* divKey) const
    {
        const int sync = static_cast<int> (std::lround (plainOfKey (item, type, inst, "delay.sync", 1.0f)));
        if (sync <= 0)
            return plainOfKey (item, type, inst, timeKey, 300.0f) - 1.0f;   // the free TIME counts from 1 ms (core/engine/fx/fx_effects.h)
        const float factor = sync == 2 ? 1.5f : (sync == 3 ? 2.0f / 3.0f : 1.0f);
        return beatsOfDivision (static_cast<int> (std::lround (plainOfKey (item, type, inst, divKey, 5.0f)))) * factor * static_cast<float> (60000.0 / std::max (20.0, inst.bpm()));
    }

    void pullDisplay (IInstanceView& inst, const Item& item, int type, ui::FxDisplay& d)
    {
        const float rate = inst.sampleRate() > 0.0 ? static_cast<float> (inst.sampleRate()) : 48000.0f;
        using K = ui::FxDisplay::Kind;
        switch (d.kind)
        {
            case K::Eq:
            {
                auto band = [&] (ui::FxDisplay::EqBand& b, const char* base, bool optional)
                {
                    char key[40];
                    std::snprintf (key, sizeof key, "%s.mode", base);
                    const int mode = static_cast<int> (std::lround (plainOfKey (item, type, inst, key, 0.0f)));
                    b.used = ! optional || mode > 0;
                    b.mode = optional ? std::max (0, mode - 1) : mode;
                    std::snprintf (key, sizeof key, "%s.cutoff", base);
                    b.freq = plainOfKey (item, type, inst, key, 1000.0f);
                    std::snprintf (key, sizeof key, "%s.gain", base);
                    b.gainDb = plainOfKey (item, type, inst, key, 0.0f);
                    std::snprintf (key, sizeof key, "%s.resonance", base);
                    b.resonance = plainOfKey (item, type, inst, key, 30.0f);
                };
                band (d.eq.low, "eq.low", false);
                band (d.eq.mid, "eq.mid", false);
                band (d.eq.mid2, "eq.mid2", true);
                band (d.eq.high, "eq.high", false);
                d.eq.sampleRate = rate;
                break;
            }
            case K::Compressor:
            {
                static const char* const kBand[3] = { "low", "mid", "high" };
                synthyboy::CompressorKnobs knobs;
                for (int b = 0; b < 3; ++b)
                {
                    auto of = [&] (const char* name, float fallback) { char key[48]; std::snprintf (key, sizeof key, "compressor.%s.%s", kBand[b], name); return plainOfKey (item, type, inst, key, fallback); };
                    knobs.band[b] = { of ("gain", 0.0f), of ("threshold", 100.0f) * 0.01f, of ("deadband", 7.0f), of ("ratio", 100.0f) * 0.01f, of ("upward", 100.0f) * 0.01f };
                }
                knobs.threshold = plainOfKey (item, type, inst, "compressor.threshold", 50.0f) * 0.01f;
                knobs.ratio = plainOfKey (item, type, inst, "compressor.ratio", 4.0f);
                knobs.makeup = plainOfKey (item, type, inst, "compressor.makeup", 1.0f);
                knobs.upward = plainOfKey (item, type, inst, "compressor.upward", 0.0f) * 0.01f;
                knobs.multiband = plainOfKey (item, type, inst, "compressor.multiband", 0.0f) >= 0.5f;
                d.comp.knobs = knobs;
                d.comp.law = synthyboy::compressorLaw (knobs);
                d.comp.mix = plainOfKey (item, type, inst, "compressor.mix", 100.0f) * 0.01f;
                // the band of the row of knobs that is on screen (the first live member of the active row names it)
                {
                    const FxEditorModel& ed = editor_;
                    const int first = ed.activeRow();
                    int pm = -1;
                    for (int c = 0; c < 4 && pm < 0; ++c)
                        pm = ed.controlInCell (first, c);
                    const char* k = pm >= 0 && ed.infoOf (pm) != nullptr ? ed.infoOf (pm)->key : "";
                    d.comp.activeBand = std::strstr (k, ".low.") != nullptr ? 0 : (std::strstr (k, ".high.") != nullptr ? 2 : ed.effectiveBand());   // a row of one band's values names it, else the band the BAND selector has
                }
                break;
            }
            case K::Delay:
            {
                d.delay.timeMs1 = delayMs (item, type, inst, "delay.time", "delay.division");
                d.delay.timeMs2 = delayMs (item, type, inst, "delay.time2", "delay.division2");
                d.delay.feedback = plainOfKey (item, type, inst, "delay.feedback", 40.0f) * 0.01f;
                d.delay.style = static_cast<int> (std::lround (plainOfKey (item, type, inst, "delay.style", 1.0f)));
                d.delay.offsetL = plainOfKey (item, type, inst, "delay.offset_left", 1.0f);
                d.delay.offsetR = plainOfKey (item, type, inst, "delay.offset", 1.0f);
                break;
            }
            case K::Filter:
                pullFilter (inst, item, type, d);
                break;
            case K::Distortion:
                d.dist.type = static_cast<int> (std::lround (plainOfKey (item, type, inst, "distortion.type", 0.0f)));
                d.dist.stages = static_cast<int> (std::lround (plainOfKey (item, type, inst, "distortion.stages", 1.0f)));
                d.dist.drive = plainOfKey (item, type, inst, "distortion.drive", 25.0f) * 0.01f;
                {
                    const auto snapshot = inst.oscContent();
                    for (int k = 0; k < 2; ++k)
                        d.dist.shaper[k] = snapshot.prepared ? synthyboy::contentShaper (*snapshot.prepared, k) : nullptr;
                    d.dist.content = snapshot.prepared;
                }
                d.dist.mix = plainOfKey (item, type, inst, "distortion.mix", 100.0f) * 0.01f;
                {   // where the signal is now: the meter of the rack's input (the bus meters are before their racks; the main rack: the master meter, after it), 0 = -60 dBFS .. 1 = full scale
                    const int rk = std::clamp (synthyboy::fxItemRack (plain_.data(), item), 0, 2);
                    const float pk = live_ != nullptr ? live_->stripPeak[rk == 0 ? 9 : 6 + rk] : 0.0f;
                    d.dist.inLevel = pk > 0.005f ? std::pow (10.0f, (pk * 60.0f - 60.0f) / 20.0f) : -1.0f;
                }
                break;
            default: break;
        }
    }
    /** The response of the FX filter: the engine's own filter code on an impulse (FilterResponse), with the parameters of the effect put into the slots of filter 1; computed again only when they changed. */
    void pullFilter (IInstanceView& inst, const Item& item, int type, ui::FxDisplay& d)
    {
        static const char* const kKeys[] = { "model", "style", "cutoff", "resonance", "drive", "blend", "mix", "keytrack", "comb_offset", "formant.x", "formant.y", "formant.resonance", "formant.spread", "formant.transpose", "var", "pan", "clean_mode" };
        constexpr int kN = sizeof kKeys / sizeof kKeys[0];
        float vals[kN];
        bool changed = ! haveFilter_ || inst.sampleRate() != filterRate_;
        for (int i = 0; i < kN; ++i)
        {
            char key[40];
            std::snprintf (key, sizeof key, "fxfilter.%s", kKeys[i]);
            vals[i] = plainOfKey (item, type, inst, key, 0.0f);
            changed = changed || vals[i] != filterVals_[i];
        }
        if (changed)
        {
            if (! response_ || inst.sampleRate() != filterRate_)
            {
                filterRate_ = inst.sampleRate();
                response_ = std::make_unique<synthyboy::FilterResponse> (filterRate_);
                filterValues_ = synthyboy::ParamValues::defaults();
            }
            std::memcpy (filterVals_, vals, sizeof vals);
            auto put = [&] (const char* suffix, float v)
            {
                const int idx = uibind::indexOfKey (std::string ("filter1.") + suffix);
                if (idx >= 0)
                    filterValues_.plain[idx] = v;
            };
            put ("on", 1.0f);
            for (int i = 0; i < kN; ++i)
                put (kKeys[i], vals[i]);
            synthyboy::FilterResponse::Request req;
            req.filter = 1;
            response_->compute (filterValues_, req, filterDb_, 256);
            haveFilter_ = true;
        }
        d.filter.db = haveFilter_ ? filterDb_ : nullptr;
        d.filter.n = 256;
        d.filter.cutoffHz = filterVals_[2];
        d.filter.cutoffActive = editor_.isLive (editor_.controlOfKey ("fxfilter.cutoff"));
    }

    /** The banks of the page are the areas of the panel on screen (FxEditorModel::bankControl); a dim control has no knob. */
    void publishQGroup (IInstanceView& inst)
    {
        const char* name = "";
        FxEditorModel& ed = editor_;
        qSlots_.beginIgnored();
        const auto mark = [&] (int control, int p)
        {
            // FORCE ALL only lifts the effect budget: without one it does nothing
            const bool spare = p >= 0 && fxBudget_.budgetCenti == 0 && ed.infoOf (p) != nullptr && std::strcmp (ed.infoOf (p)->key, "reverb.force_enable") == 0;
            qSlots_.ignore (inst, control, editorShown_ && (spare || ed.isIgnored (p)), p >= 0 && p != FxEditorModel::kSel ? paramIndexOf (selectedItem_, p) : -1);
        };
        for (int slot = 0; slot < nativeui::kFxSlotCount; ++slot)
            mark (nativeui::ignored::FxSlot0 + slot, ed.slotControl (slot));
        for (int choice = 0; choice < nativeui::kFxChoices; ++choice)
            mark (nativeui::ignored::FxChoice0 + choice, ed.choiceControl (choice));
        qSlots_.ignore (inst, nativeui::ignored::FxBandBypass, bandsShown() && ! ed.powerOn, -1);   // a splitter that is off publishes no knob
        if (editorShown_ && selectedSlot_ >= 0 && selectedSlot_ < static_cast<int> (cardItems_.size()))
        {
            const int row = ed.activeRow();
            name = ed.rowTitle (row);
            const Item item = cardItems_[static_cast<size_t> (selectedSlot_)];
            // Keep the selected editor and the page navigable while OFF, but
            // never publish parameter targets that could be turned accidentally.
            if (! ed.powerOn)
            {
                qSlots_.publishNone (inst);
                ui::setText (qName_, sizeof qName_, name);
                return;
            }
            const int styleP = filtersStyleCount (static_cast<int> (std::lround (plainOfKey (item, kindOfItem (item), inst, "fxfilter.model", 0.0f)))) > 1 ? -1 : ed.controlOfKey ("fxfilter.style");   // one style: nothing to turn, the list also picks the model
            const auto param = [&] (int p) { return p >= 0 && p != styleP ? paramIndexOf (item, p) : -1; };
            const auto bank = [&] (int k, int* t) { for (int c = 0; c < 4; ++c) t[c] = param (ed.bankControl (k, c)); };
            if (ed.nativeLayout() != 1)   // a splitter: its lanes are on the page, its rows on the knobs
                qSlots_.publishUnframed (inst, std::min (ed.numRows(), QRouter::kGroups), [&] (int k, int* t) { for (int c = 0; c < 4; ++c) t[c] = param (ed.memberControl (k, c)); });
            else
                qSlots_.publish (inst, FxEditorModel::kBanks, bank);
        }
        else
            qSlots_.publishNone (inst);
        ui::setText (qName_, sizeof qName_, name);
    }


    void applyWrites (IInstanceView& inst, const std::vector<synthyboy::FxWrite>& writes)
    {
        for (const auto& w : writes)
        {
            const synthyboy::ParamInfo& pi = synthyboy::paramTable()[w.param];
            inst.writeParam (w.param, static_cast<float> (synthyboy::toNormalised (pi, w.value)));
        }
    }

    /** A new effect of `kind` (a type of the pool, synthyboy::FxInstanceType, or a splitter, ui::fxl::kKindSplitter*) at the end of the viewed rack (activeRack_: Main, Bus 1 or Bus 2; an effect of a band goes to the end of the
        band); it becomes the selected one. A type of the pool takes a free slot (false: the pool is full); a splitter is switched on and moved to the end of the viewed rack (one that is on already is selected, and
        the rack view follows it). */
    bool addEffect (IInstanceView& inst, int kind)
    {
        if (kind <= synthyboy::kFxTypeNone || kind >= ui::fxl::kNumKinds)
            return false;
        std::vector<synthyboy::FxWrite> writes;
        if (kind >= ui::fxl::kKindSplitterLh)
        {
            if (scope_ != 0)
                return false;   // a splitter only sits in a bus
            const Item item { false, kind - ui::fxl::kKindSplitterLh };
            if (! synthyboy::fxItemOn (plain_.data(), item))
            {
                synthyboy::fxSetOn (plain_.data(), item, true, writes);
                int inRack = 0;
                const synthyboy::FxRacks racks = synthyboy::fxRacks (plain_.data());
                for (const Item& o : racks.rack[static_cast<size_t> (activeRack_)])
                    inRack += ! (o == item);
                synthyboy::fxMove (plain_.data(), item, activeRack_, inRack, writes);
                applyWrites (inst, writes);
            }
            else
                activeRack_ = std::clamp (synthyboy::fxItemRack (plain_.data(), item), 0, synthyboy::kNumBusRacks - 1);
            selectedItem_ = item;
            selectionChanged_ = true;
            return true;
        }
        const int freeSlot = synthyboy::fxFirstFreeSlot (plain_.data());
        if (freeSlot < 0)
            return false;
        readSlotParameters (inst, freeSlot);
        const int newSlot = synthyboy::fxAddModule (plain_.data(), kind, scope_ != 0 ? scope_ : activeRack_, writes);
        if (newSlot < 0)
            return false;
        selectedItem_ = { true, newSlot };
        selectionChanged_ = true;
        applyWrites (inst, writes);
        return true;
    }

    /** Opens the chain of a band rack (3 .. 9): the chain bar then holds its cards; `item` is selected (none: the first one). */
    void enterBand (int rack, const Item& item)
    {
        scope_ = rack;
        selectedItem_ = item;
        selectedSlot_ = 0;
        windowStart_ = 0;
        selectionChanged_ = true;
        editor_.setActiveRow (0);
        qSlots_.forget();
    }
    /** The way up from a band: the chain of the splitter's rack, with the splitter selected (its page shows the lanes). */
    void leaveBand()
    {
        int kind = 0, band = 0;
        if (! ui::fxl::bandOfRack (scope_, kind, band))
            return;
        scope_ = 0;
        selectedItem_ = { false, kind - ui::fxl::kKindSplitterLh };
        activeRack_ = std::clamp (synthyboy::fxItemRack (plain_.data(), selectedItem_), 0, synthyboy::kNumBusRacks - 1);   // the rack view shows the chain the splitter sits in
        selectedSlot_ = 0;
        windowStart_ = 0;
        selectionChanged_ = true;
        editor_.setActiveRow (0);
        qSlots_.forget();
    }
    /** The highest rack an item can be moved to: the ten racks for a slot, the buses for a splitter. */
    static int rackLimit (const Item& item) noexcept { return rackChoices (item) - 1; }

    /** The engine rack of band `band` of the splitter that is on the page (-1: the page is no splitter's or the band does not exist). */
    int bandRackOfSelected (int band) const noexcept
    {
        if (cardItems_.empty() || selectedSlot_ < 0 || selectedSlot_ >= static_cast<int> (cardItems_.size()))
            return -1;
        return ui::fxl::bandRack (kindOfItem (cardItems_[static_cast<size_t> (selectedSlot_)]), band);
    }

    bool renderedEditorStillLive() const noexcept
    {
        // Card releases may refresh plain_ before the display tick. The
        // editor and renderedItem_ keep the last published type and power.
        return renderedItem_.index >= 0 && editor_.powerOn
            && synthyboy::fxItemOn (plain_.data(), renderedItem_)
            && kindOfItem (renderedItem_) == editor_.currentType();
    }


    /** A card or graph can only be dragged on the chain the finger went down on. */
    bool dragChainCurrent (IInstanceView& inst)
    {
        readRackStructure (inst);
        return inst.stateGeneration() == stateGeneration_ && structureSignature() == dragSignature_;
    }

    void selectCard (int slot) noexcept
    {
        selectedSlot_ = slot;
        selectedItem_ = cardItem (slot);
        slideWindow();
        editor_.setActiveRow (0);
        qSlots_.forget();
    }

    void powerCard (IInstanceView& inst, const Item& item, bool on)
    {
        std::vector<synthyboy::FxWrite> writes;
        synthyboy::fxSetOn (plain_.data(), item, on, writes);
        applyWrites (inst, writes);
    }

    int w_ = kCanvasW, h_ = kCanvasH;
    FxEditorModel editor_;
    DrawPass drawPass_ = DrawPass::All;
    bool selectionChanged_ = true, editorShown_ = false;
    int selectedSlot_ = 0;
    int activeRack_ = 0;                                    // the rack the chain row shows: 0 Main, 1 Bus 1, 2 Bus 2 (the rack view of the header)
    char chainPath_[128] = {};                             // band breadcrumb and visible range of a long chain
    int windowStart_ = 0;                                   // the first of the eight visible tiles of the viewed chain
    Item selectedItem_ { false, -1 }, renderedItem_ { false, -1 };
    ImpulseList impulses_;
    bool impulseAsked_ = false;   // this page asked for an impulse: the title bar says that it loads, or why it could not
    std::vector<Item> cardItems_;
    std::vector<Item> bandItems_[ui::fxl::kNumBandRacks];   // the modules of the band racks 3 .. 9 (the lanes of the page of a splitter)
    bool nativeControls_ = false;
    const IInstanceView* lastInstance_ = nullptr;
    int scope_ = 0;                                         // 0: the chain of the viewed bus; 3 .. 9: the chain of a band rack
    std::vector<float> plain_;
    const synthyboy::LiveValues* live_ = nullptr;   // the readout of the last update (the meters)
    synthyboy::FxBudgetStatus fxBudget_ {};
    uint32_t chainSig_ = 0;

    bool itemOverBudget (const Item& item) const noexcept
    {
        if (item.index < 0 || item.index >= 32)
            return false;
        const uint32_t bit = 1u << item.index;
        return item.pool && (fxBudget_.overSlots & bit) != 0u;
    }
    uint64_t stateGeneration_ = 0;

    // the response of the FX filter
    std::unique_ptr<synthyboy::FilterResponse> response_;
    synthyboy::ParamValues filterValues_ = synthyboy::ParamValues::defaults();
    float filterDb_[256] = {}, filterVals_[17] = {};
    double filterRate_ = 0.0;
    bool haveFilter_ = false;

    // The effect descriptor defines physical units even when the target is
    // a normalized pool slot. Both graph paths obey the native cell conditions.
    void writePlainOfKey (IInstanceView& inst, const char* key, float plain) const
    {
        const int p = editor_.controlOfKey (key);
        if (editor_.isLive (p))
            writeGraphControl (inst, p, synthyboy::toNormalised (*editor_.infoOf (p), plain));
    }

    void writeNormOfKey (IInstanceView& inst, const char* key, float norm) const
    {
        const int p = editor_.controlOfKey (key);
        if (editor_.isLive (p))
            writeGraphControl (inst, p, norm);
    }

    void writeGraphControl (IInstanceView& inst, int p, float norm) const
    {
        if (selectedSlot_ < 0 || selectedSlot_ >= numCards())
            return;
        const int idx = paramIndexOf (cardItems_[static_cast<size_t> (selectedSlot_)], p);
        if (idx >= 0)
            inst.writeParam (idx, std::clamp (norm, 0.0f, 1.0f));
    }

    void beginDisplayDrag (const TouchEvent& ev, IInstanceView& inst)
    {
        if (! editorShown_ || ! editor_.powerOn || ! editor_.hasDisplay())
            return;
        const ui::FxDisplay& d = editor_.display;
        if (d.kind == ui::FxDisplay::Kind::None)
            return;
        const ui::Rect plot = ui::fxdisp::innerRect (d.rect(), 12, 12);
        if (plot.w < 40 || plot.h < 30 || ! d.rect().contains (ev.x, ev.y))
            return;
        using K = ui::FxDisplay::Kind;
        switch (d.kind)
        {
            case K::Eq:
            {
                const ui::fxdisp::EqBand* bands[4] = { &d.eq.low, &d.eq.mid, &d.eq.mid2, &d.eq.high };
                int best = -1;
                float bestD2 = 1.0e12f;
                for (int b = 0; b < 4; ++b)
                {
                    if (! bands[b]->used)
                        continue;
                    const float x = ui::fxdisp::xOfHz (std::clamp (bands[b]->freq, 20.0f, 20000.0f), plot);
                    const float y = static_cast<float> (plot.y) + (0.5f - std::clamp (ui::fxdisp::eqNodeDb (d.eq, b), -24.0f, 24.0f) / 48.0f) * static_cast<float> (plot.h);
                    const float dx = static_cast<float> (ev.x) - x, dy = static_cast<float> (ev.y) - y;
                    const float d2 = dx * dx + dy * dy;
                    if (d2 < bestD2) { bestD2 = d2; best = b; }
                }
                if (best >= 0)
                {
                    displayDrag_ = { true, d.kind, best, 0 };
                    applyDisplayDrag (ev, inst);
                }
                break;
            }
            case K::Compressor:
            {
                const ui::Rect sq { plot.x, plot.y + 18, plot.w, std::max (30, plot.h - 18) };
                const int b = d.comp.knobs.multiband ? std::clamp (d.comp.activeBand, 0, 2) : 0;
                auto xOf = [&] (float db) { return static_cast<float> (sq.x) + std::clamp ((db - ui::fxdisp::kCompLowDb) / -ui::fxdisp::kCompLowDb, 0.0f, 1.0f) * static_cast<float> (sq.w); };
                const synthyboy::CompressorLaw::Band& band = d.comp.law.band[b];
                const int thrKind = ! d.comp.knobs.multiband || std::fabs (static_cast<float> (ev.x) - xOf (band.upperDb)) <= std::fabs (static_cast<float> (ev.x) - xOf (band.lowerDb)) ? 0 : 1;
                displayDrag_ = { true, d.kind, b, thrKind };
                applyDisplayDrag (ev, inst);
                break;
            }
            case K::Delay:
            {
                const float yL = static_cast<float> (plot.y) + static_cast<float> (plot.h) * 0.34f;
                const float yR = static_cast<float> (plot.y) + static_cast<float> (plot.h) * 0.68f;
                const int rail = (d.delay.style == 0 || std::fabs (static_cast<float> (ev.y) - yL) <= std::fabs (static_cast<float> (ev.y) - yR)) ? 0 : 1;
                displayDrag_ = { true, d.kind, rail, 0 };
                applyDisplayDrag (ev, inst);
                break;
            }
            case K::Filter:
                if (! d.filter.cutoffActive)
                    break;
                [[fallthrough]];
            case K::Distortion:
                displayDrag_ = { true, d.kind, 0, 0 };
                applyDisplayDrag (ev, inst);
                break;
            default:
                break;
        }
    }

    void applyDisplayDrag (const TouchEvent& ev, IInstanceView& inst)
    {
        if (! displayDrag_.active || ! editorShown_ || ! editor_.powerOn)
            return;
        // An automation change can arrive between refreshEditor and the next touch event.
        const auto valueOf = [&] (const char* key) { return plainOfKey (selectedItem_, editor_.currentType(), inst, key, 0.0f); };
        if (selectionChanged_ || ! dragChainCurrent (inst) || ! editor_.sameConditions (valueOf))
        {
            dropGesture();
            return;
        }
        const ui::Rect plot = ui::fxdisp::innerRect (editor_.display.rect(), 12, 12);
        if (plot.w < 40 || plot.h < 30)
            return;
        using K = ui::FxDisplay::Kind;
        switch (displayDrag_.kind)
        {
            case K::Eq:
            {
                static const char* const kBase[4] = { "eq.low", "eq.mid", "eq.mid2", "eq.high" };
                const int b = std::clamp (displayDrag_.part, 0, 3);
                const float u = std::clamp (static_cast<float> (ev.x - plot.x) / static_cast<float> (plot.w), 0.0f, 1.0f);
                const float hz = 20.0f * std::pow (1000.0f, u);
                const float v = std::clamp (0.5f - static_cast<float> (ev.y - plot.y) / static_cast<float> (plot.h), -0.5f, 0.5f);
                const float db = v * 48.0f;
                char key[40];
                std::snprintf (key, sizeof key, "%s.cutoff", kBase[b]);
                writePlainOfKey (inst, key, hz);
                std::snprintf (key, sizeof key, "%s.gain", kBase[b]);
                writePlainOfKey (inst, key, db);
                break;
            }
            case K::Compressor:
            {
                static const char* const kBand[3] = { "low", "mid", "high" };
                const int b = std::clamp (displayDrag_.part, 0, 2);
                const ui::Rect sq { plot.x, plot.y + 18, plot.w, std::max (30, plot.h - 18) };
                const float u = std::clamp (static_cast<float> (ev.x - sq.x) / static_cast<float> (sq.w), 0.0f, 1.0f);
                const ui::FxDisplay::CompState& comp = editor_.display.comp;
                const float db = ui::fxdisp::kCompLowDb * (1.0f - u);
                if (displayDrag_.sub == 0)
                    writePlainOfKey (inst, "compressor.threshold", 100.0f * ui::fxdisp::compThresholdAt (comp.knobs, b, db));   // the knob of all bands
                else
                {
                    char key[48];
                    std::snprintf (key, sizeof key, "compressor.%s.deadband", kBand[b]);
                    writePlainOfKey (inst, key, std::clamp (comp.law.band[b].upperDb - db, 3.0f, 24.0f));
                }
                break;
            }
            case K::Delay:
            {
                const float railX0 = static_cast<float> (plot.x + 24);
                const float railW = std::max (20.0f, static_cast<float> (plot.right() - 6) - railX0);
                const float u = std::clamp ((static_cast<float> (ev.x) - railX0) / railW, 0.0f, 1.0f);
                writeNormOfKey (inst, displayDrag_.part == 0 ? "delay.time" : "delay.time2", u);
                break;
            }
            case K::Filter:
            {
                const float u = std::clamp (static_cast<float> (ev.x - plot.x) / static_cast<float> (plot.w), 0.0f, 1.0f);
                const float hz = 20.0f * std::pow (1000.0f, u);
                const float v = std::clamp (1.0f - static_cast<float> (ev.y - plot.y) / static_cast<float> (plot.h), 0.0f, 1.0f);
                writePlainOfKey (inst, "fxfilter.cutoff", hz);
                writeNormOfKey (inst, "fxfilter.resonance", v);
                break;
            }
            case K::Distortion:
            {
                const float v = std::clamp (1.0f - static_cast<float> (ev.y - plot.y) / static_cast<float> (plot.h), 0.0f, 1.0f);
                writeNormOfKey (inst, "distortion.drive", v);
                break;
            }
            default:
                break;
        }
    }

    struct DisplayDrag { bool active = false; ui::FxDisplay::Kind kind = ui::FxDisplay::Kind::None; int part = 0; int sub = 0; } displayDrag_;
    uint32_t dragSignature_ = 0;
    bool gestureDown_ = false;
    QSlots qSlots_;
    char qName_[24] = {};
};

}} // namespace synthyboy_mpc::overlay


