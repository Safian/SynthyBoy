// SynthyBoy - the Master and Tuning pages. Every control is a native cell (components/native/tabs/tabs.py, skin/TUI.json) at the places of master_native_layout.h; this class holds the parameter rows and
// the Q banks as tables, draws the window of the Master page (ui/master_display.h: output level, voices, glide) and the cents of the Tuning page (ui/tuning_display.h) and serves the native handles of both (which side is up, CLIP, the scale root).
// Read: master.*, the tuning of the content, LiveValues::activeVoices, IInstanceView::takeOutputPeak, voiceCap, outputLimiter.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "../native_ui_params.h"

#include "native_marker_covers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../native_master_controls.h"
#include "../q_router.h"
#include "../ui/binding.h"
#include "../ui/master_display.h"
#include "../ui/master_native_layout.h"
#include "../ui/qgroup.h"
#include "../ui/theme.h"
#include "../ui/tuning_display.h"
#include "../../core/engine/voice/note_tuning.h"   // the tuning tables as the engine builds them
#include "instance_view.h"
#include "master_rules.h"
#include "page_view.h"
#include "play_osc.h"
#include "q_publish.h"
#include "touch_decoder.h"
#include "ui_bind.h"
#include "ui_stack.h"
#include "synthyboy/params.h"
#include "synthyboy/readout.h"

namespace synthyboy_mpc { namespace overlay {

class MasterUi
{
public:
    static constexpr int kElementPage = 9;           // the page of the Master tab

    /** The page-local ids of the rows (the cell ids of the native bridge). */
    enum Id : int
    {
        // OUTPUT
        kVolume = 100, kSpread, kStereoRouting, kVoiceOverride,
        // PITCH
        kTune = 110, kTranspose, kBendUp, kBendDown,
        // VOICES
        kPolyphony = 120, kLegato, kPhaseLegato, kSameNote, kStealPriority, kVelocityTrack,
        // GLIDE
        kPortaTime = 130, kPortaSlope, kPortaAlways, kPortaScaled,
        // SCALE, TUNING
        kScaleType = 140, kScaleKey, kScaleMode, kTuningA4, kTuningScale,
        // MPE
        kMpeOn = 150, kMpeBend, kMpeMacro, kMpeYModwheel, kMpeBendToX, kMpeYBipolar,
        // the plugin-wide pad pressure layer, the output limiter (shell parameters of the plugin, not of the engine: no Q group) and the QUALITY pair (engine parameters, touch only)
        kPadPressure = 160, kPadAmount, kLimiter, kNoSmoothing, kOversample4x,
    };

    static constexpr int kCanvasW = 1280, kCanvasH = 800, kTabY = 110, kTabH = 628;
    static constexpr int kMaxGroups = 8, kFirstTuningGroup = 5, kBlocks = ui::masterlayout::kBlocks;
    enum Side : int { SideMain = 0, SideTuning = 1 };

    // ---- the parameter rows: X (name, key, kind, min, max, step, default, format, qGroup, qSlot); min == max: the engine's range. The row index of X (Name) is kRow##Name.
#define SB_MASTER_ROWS(X) \
    X (Volume, "master.volume", Continuous, 0, 0, 0, 0, Engine, 0, 0) \
    X (Spread, "master.stereo_spread", Continuous, 0, 0, 0, 0, Engine, 0, 2) \
    X (StereoRouting, "master.stereo_routing", Continuous, 0, 0, 0, 0, Engine, 0, 1) \
    X (VoiceOverride, "master.voice_override", Choice, 0, 0, 0, 0, ChoiceName, -1, -1) \
    X (Tune, "master.tune", Continuous, 0, 0, 0, 0, Engine, 1, 0) \
    X (Transpose, "master.transpose", Continuous, 0, 0, 1, 0, IntSigned, 1, 1) \
    X (BendUp, "master.bend_range", Continuous, 0, 0, 1, 0, IntPlain, 1, 2) \
    X (BendDown, "master.bend_down_range", Continuous, 0, 0, 1, 0, IntPlain, 1, 3) \
    X (Polyphony, "master.polyphony", Continuous, 0, 0, 1, 0, IntPlain, 2, 0) \
    X (Legato, "master.legato", Toggle, 0, 0, 0, 0, Engine, -1, -1) \
    X (PhaseLegato, "master.phase_legato", Toggle, 0, 0, 0, 0, Engine, -1, -1) \
    X (SameNote, "master.same_note", Choice, 0, 0, 0, 0, ChoiceName, -1, -1) \
    X (StealPriority, "master.steal_priority", Choice, 0, 0, 0, 0, ChoiceName, -1, -1) \
    X (VelocityTrack, "master.velocity_track", Continuous, 0, 0, 1, 0, IntSigned, 2, 1) \
    X (PortaTime, "master.portamento.time", Continuous, 0, 0, 0, 0, Engine, 4, 0) \
    X (PortaSlope, "master.portamento.slope", Continuous, 0, 0, 0, 0, Engine, 4, 1) \
    X (PortaAlways, "master.portamento.always", Toggle, 0, 0, 0, 0, Engine, 4, 2) \
    X (PortaScaled, "master.portamento.scaled", Toggle, 0, 0, 0, 0, Engine, 4, 3) \
    X (ScaleType, "master.scale.type", Choice, 0, 0, 0, 0, ChoiceName, 5, 0) \
    X (ScaleKey, "master.scale.key", Choice, 0, 0, 0, 0, ChoiceName, 5, 1) \
    X (ScaleMode, "master.scale.mode", Choice, 0, 0, 0, 0, ChoiceName, 5, 3) \
    X (TuningA4, "master.tuning.a4", Continuous, 0, 0, 0.01f, 0, Decimal2, 6, 0) \
    X (TuningScale, "master.tuning.scale", Choice, 0, 0, 0, 0, ChoiceName, 5, 2) \
    X (MpeOn, "master.mpe.on", Toggle, 0, 0, 0, 0, Engine, 6, 1) \
    X (MpeBend, "master.mpe.bend_range", Continuous, 0, 0, 1, 0, IntPlain, 6, 2) \
    X (MpeMacro, "master.mpe.xyz_macro", Choice, 0, 0, 0, 0, ChoiceName, 6, 3) \
    X (MpeYModwheel, "master.mpe.y_modwheel", Toggle, 0, 0, 0, 0, Engine, 7, 0) \
    X (MpeBendToX, "master.mpe.bend_to_x", Toggle, 0, 0, 0, 0, Engine, 7, 1) \
    X (MpeYBipolar, "master.mpe.y_bipolar", Toggle, 0, 0, 0, 0, Engine, 7, 2) \
    X (PadPressure, "", Toggle, 0, 0, 0, 0, Engine, -1, -1) \
    X (PadAmount, "", Continuous, 0, 100, 1, 35, IntPlain, -1, -1) \
    X (Limiter, "", Toggle, 0, 0, 0, 0, Engine, -1, -1) \
    X (NoSmoothing, "quality.no_smoothing", Toggle, 0, 0, 0, 0, Engine, -1, -1) \
    X (Oversample4x, "quality.oversample", Toggle, 0, 0, 0, 0, Engine, -1, -1) \

    enum RowIndex : int
    {
#define SB_MASTER_ENUM(N, ...) kRow##N,
        SB_MASTER_ROWS (SB_MASTER_ENUM)
#undef SB_MASTER_ENUM
        kNumRows
    };
#define SB_MASTER_ROW(N, KEY, KIND, MIN, MAX, STEP, DEF, FMT, QG, QS) binding::Row { k##N, KEY, binding::Kind::KIND, MIN, MAX, STEP, DEF, binding::Format::FMT, nullptr, 0, QG, QS, false },
    static constexpr binding::Row kRows[kNumRows] = { SB_MASTER_ROWS (SB_MASTER_ROW) };
#undef SB_MASTER_ROW
#undef SB_MASTER_ROWS

    /** The Q groups as row indices: 0 OUTPUT, 1 PITCH and BEND, 2 POLY and VEL, 3 no members, 4 GLIDE; on Tuning 5 SCALE (type, key, tuning, other keys), 6 A4 and MPE, 7 MPE axes. The members that do not apply are left out by the page (the others close up). */
    static constexpr binding::QTable<kMaxGroups> kQ { { { kRowVolume, kRowStereoRouting, kRowSpread, -1 },
                                                     { kRowTune, kRowTranspose, kRowBendUp, kRowBendDown },
                                                     { kRowPolyphony, kRowVelocityTrack, -1, -1 },
                                                     { -1, -1, -1, -1 },
                                                     { kRowPortaTime, kRowPortaSlope, kRowPortaAlways, kRowPortaScaled },
                                                     { kRowScaleType, kRowScaleKey, kRowTuningScale, kRowScaleMode },
                                                     { kRowTuningA4, kRowMpeOn, kRowMpeBend, kRowMpeMacro },
                                                     { kRowMpeYModwheel, kRowMpeBendToX, kRowMpeYBipolar, -1 } } };
    static int sideOfGroup (int g) noexcept { return g < kFirstTuningGroup ? SideMain : SideTuning; }

    MasterUi()
    {
        for (int i = 0; i < kNumRows; ++i)
            params_[i] = kRows[i].hasParam() ? uibind::indexOfKey (kRows[i].key) : -1;
        setCanvas (kCanvasW);
    }

    void setCanvas (int w) { w_ = w; }

    /** Reads the instance: the side, the conditions, the window, the pages of the stack, the Q group. True when the picture of the page changed. */
    bool update (IInstanceView& inst, const UiStack& stack, double nowMs, const page::Input& in)
    {
        pageTop_ = stack.depth() >= 2 ? stack.id (stack.depth() - 1) : 0;
        // the side is the page's: the hardware sub-tab Master (view index 1) is the MAIN side, the sub-tab Tuning (index 2) the TUNING & MPE side; there are no side buttons
        setSide (in.instance >= 2 ? SideTuning : SideMain);
        if (nativeView() == nativeui::master::Tuning)
        {
            const int root = inst.takeMasterScaleRoot();
            if (root >= 0 && params_[kRowScaleKey] >= 0)
                uibind::writePlain (inst, params_[kRowScaleKey], static_cast<float> (root));
        }
        // what does not apply is dimmed in the skin and has no Q target: OTHER KEYS while the scale is Chromatic, SLOPE, ALWAYS and SCALED without a glide, the MPE controls while MPE is off
        mpeOn_ = readOn (inst, kRowMpeOn);
        scaleOff_ = params_[kRowScaleType] >= 0 && std::lround (inst.param (params_[kRowScaleType])) <= 0;
        if (nativeView() == nativeui::master::Tuning)
            updateTuning (inst);
        glides_ = masterrules::glides ([&inst] (int p) { return inst.param (p); });
        if (nativeView() == nativeui::master::Main)
            updateWindow (inst, nowMs, in.live);
        inst.setUiFullOpen (pageTop_ != 0);
        inst.setNativeMasterView (nativeView());
        publishQGroup (inst);
        const bool dirty = ! drawn_ || ! (shown_ == window_) || ! (shownCents_ == cents_) || shownGroup_ != activeGroup_ || shownSide_ != side_ || shownPage_ != pageTop_;
        shown_ = window_;
        shownCents_ = cents_;
        shownGroup_ = activeGroup_;
        shownSide_ = side_;
        shownPage_ = pageTop_;
        drawn_ = true;
        return dirty;
    }

    nativeui::master::View nativeView() const noexcept
    {
        using namespace nativeui::master;
        if (pageTop_ != 0)
            return Hidden;
        return side_ == SideMain ? Main : Tuning;
    }

    void leftTab (IInstanceView& inst) noexcept
    {
        inst.leaveNativeMasterView (side_ == SideMain ? nativeui::master::Main : nativeui::master::Tuning);
        lastInstance_ = nullptr;
    }

    // ---- the geometry of the native cells (master_native_layout.h, tab coordinates; the page is placed at kTabY) --------------------------------------------------------------------------------------------
    static ui::Rect at (const ui::Rect& r) noexcept { return { r.x, kTabY + r.y, r.w, r.h }; }
    /** The cell of row `id` on the page (the rectangle the skin places the native control at). */
    ui::Rect cellRect (int id) const noexcept
    {
        namespace L = ui::masterlayout;
        switch (id)
        {
            case kVolume: return at (L::kVolume);
            case kSpread: return at (L::kStereoSpread);
            case kStereoRouting: return at (L::kStereoRouting);
            case kVoiceOverride: return at (L::kVoiceOverride);
            case kLimiter: return at (L::kOutputLimiter);
            case kNoSmoothing: return at (L::kQualityNoSmoothing);
            case kOversample4x: return at (L::kQualityOversample4x);
            case kTune: return at (L::kTune);
            case kTranspose: return at (L::kTranspose);
            case kBendUp: return at (L::kBendRange);
            case kBendDown: return at (L::kBendDownRange);
            case kPolyphony: return at (L::kPolyphony);
            case kLegato: return at (L::kLegato);
            case kPhaseLegato: return at (L::kPhaseLegato);
            case kVelocityTrack: return at (L::kVelocityTrack);
            case kSameNote: return at (L::kVoiceSameNote);
            case kStealPriority: return at (L::kVoiceStealPriority);
            case kPadPressure: return at (L::kShellPadPressure);
            case kPadAmount: return at (L::kShellPadPressureAmount);
            case kPortaTime: return at (L::kPortamentoTime);
            case kPortaSlope: return at (L::kPortamentoSlope);
            case kPortaAlways: return at (L::kPortamentoAlways);
            case kPortaScaled: return at (L::kPortamentoScaled);
            case kScaleType: return at (L::kScaleType);
            case kScaleKey: return at (L::kScaleKey);
            case kScaleMode: return at (L::kScaleMode);
            case kTuningA4: return at (L::kTuningA4);
            case kTuningScale: return at (L::kTuningScale);
            case kMpeOn: return at (L::kMpeOn);
            case kMpeBend: return at (L::kMpeBendRange);
            case kMpeMacro: return at (L::kMpeXyzMacro);
            case kMpeYModwheel: return at (L::kMpeYModwheel);
            case kMpeBendToX: return at (L::kMpeBendToX);
            case kMpeYBipolar: return at (L::kMpeYBipolar);
            default: return {};
        }
    }
    /** The rectangle of block b (0 .. 6: the area of a Q bank) on its side. */
    static ui::Rect blockRect (int b) noexcept { return b >= 0 && b < kBlocks ? at (ui::masterlayout::kBlock[b]) : ui::Rect {}; }
    bool blockVisible (int b) const noexcept { return b >= 0 && b < kBlocks && ui::masterlayout::kBlockOnTuning[b] == (side_ == SideTuning); }
    /** True if (x, y) lies in a native cell of the side that is up: the touch belongs to the host. */
    bool isNativeControl (int x, int y) const noexcept
    {
        namespace L = ui::masterlayout;
        if (side_ == SideMain)
        {
            static constexpr int kIds[] = { kVolume, kSpread, kStereoRouting, kVoiceOverride, kNoSmoothing, kOversample4x, kTune, kTranspose, kBendUp, kPolyphony, kLegato, kPhaseLegato, kSameNote,
                                            kStealPriority, kVelocityTrack, kPortaTime, kPortaSlope, kPortaAlways, kPortaScaled, kBendDown, kPadPressure, kPadAmount, kLimiter };
            for (const int id : kIds)
                if (cellRect (id).contains (x, y))
                    return true;
            return at (L::kOutputClip).contains (x, y);
        }
        static constexpr int kIds[] = { kScaleType, kScaleKey, kScaleMode, kTuningA4, kTuningScale, kMpeOn, kMpeBend, kMpeMacro, kMpeYModwheel, kMpeBendToX, kMpeYBipolar };
        for (const int id : kIds)
            if (cellRect (id).contains (x, y))
                return true;
        return at (L::kScaleInput).contains (x, y);
    }

    bool covers (int x, int y) const noexcept
    {
        if (! ui::Rect { 0, kTabY, w_, kTabH }.contains (x, y))
            return false;
        return pageTop_ != 0 || ! isNativeControl (x, y);
    }

    bool touch (const TouchEvent& ev, UiStack&, IInstanceView& inst, double)
    {
        if (ev.kind == TouchEvent::Down)
            inst.nativeTouch (nativeView() == nativeui::master::Tuning && at (ui::masterlayout::kScaleInput).contains (ev.x, ev.y)
                                  ? nativeui::kMasterScaleInput : -1);
        else if (ev.kind == TouchEvent::Up)
            inst.nativeTouch (-1);
        const int x = ev.x, y = ev.y;
        if (ev.kind == TouchEvent::Down)
        {
            gestureDown_ = false;
            if (nativeView() != nativeui::master::Hidden && isNativeControl (x, y))
            {
                if (! ui::QGroup::wideDevice())
                {
                    activateGroupAt (x, y);
                    publishQGroup (inst);
                }
                return false;
            }
            if (! covers (x, y))
                return false;
            gestureDown_ = true;
            if (pageTop_ == 0)
                activateGroupAt (x, y);
            return true;
        }
        if (! gestureDown_)
            return false;
        if (ev.kind != TouchEvent::Move)
            gestureDown_ = false;
        return true;
    }

    void tick (double, UiStack&, IInstanceView&) {}
    bool wheel (int, int, int, UiStack&, IInstanceView&, double) { return false; }

    bool fingerDown() const noexcept { return gestureDown_; }
    void dropGesture() noexcept { gestureDown_ = false; }
    void forgetQGroup() noexcept
    {
        activeGroup_ = side_ == SideMain ? 0 : kFirstTuningGroup;
        qSlots_.forget();
    }
    int topPage() const noexcept { return pageTop_; }

    /** A touch selects the group of the control it lands on, or the group of the block it lies in (a control without a Q slot still selects its block's group). */
    void activateGroupAt (int x, int y) noexcept
    {
        if (side_ == SideTuning && scaleOff_ && cellRect (kScaleMode).contains (x, y))
            return;
        // A disabled expression field must not switch banks via the surrounding block.
        if (side_ == SideTuning && ! mpeOn_)
            for (int id = kMpeBend; id <= kMpeYBipolar; ++id)
                if (cellRect (id).contains (x, y))
                    return;
        for (int g = 0; g < kMaxGroups; ++g)
        {
            if (sideOfGroup (g) != side_)
                continue;
            for (int k = 0; k < binding::QTable<kMaxGroups>::kSlots; ++k)
            {
                const int r = liveRow (g, k);
                if (r >= 0 && cellRect (kRows[r].id).contains (x, y))
                {
                    setActiveGroup (g);
                    return;
                }
            }
        }
        constexpr int blockGroups[kBlocks] { 0, 1, 2, 4, 5, 6, 7 };
        for (int b = 0; b < kBlocks; ++b)
            if (blockVisible (b) && blockRect (b).contains (x, y))
            {
                setActiveGroup (blockGroups[b]);
                return;
            }
    }

    /** The hardware knob `slot` (0 .. 3) of the active group turned by `delta` (normalised units): the live member of the slot takes it by its kind. */
    void turnQ (int slot, double delta, UiStack&, IInstanceView& inst)
    {
        const int r = liveRow (activeGroup_, slot);
        if (r < 0 || params_[r] < 0)
            return;
        const binding::Row& row = kRows[r];
        if (requiresMpe (row.id) && ! readOn (inst, kRowMpeOn))
            return;
        const int p = params_[r];
        const synthyboy::ParamInfo& pi = uibind::info (p);
        const long n = std::lround (delta / binding::kQStep);
        const int detents = n != 0 ? static_cast<int> (n) : (delta > 0.0 ? 1 : delta < 0.0 ? -1 : 0);
        switch (row.kind)
        {
            case binding::Kind::Toggle:
                uibind::writePlain (inst, p, binding::toggleStore (delta > 0.0, row.inverted));
                break;
            case binding::Kind::Choice:
                uibind::writePlain (inst, p, binding::turnChoice (static_cast<int> (std::lround (inst.param (p))), detents, pi.numChoices));
                break;
            case binding::Kind::Continuous:
                if (row.step > 0.0f)   // a number: one detent = one step
                    uibind::writePlain (inst, p, std::clamp (static_cast<double> (inst.param (p)) + detents * static_cast<double> (row.step), static_cast<double> (pi.min), static_cast<double> (pi.max)));
                else
                {
                    const double cur = uibind::normOf (p, inst.param (p)), next = binding::turnNorm (cur, delta);
                    if (std::fabs (next - cur) >= 1.0e-12)
                        uibind::writeNorm (inst, p, next);
                }
                break;
            case binding::Kind::Command:
                break;
        }
    }

    bool hostBackground() const noexcept { return true; }

    /** The cover of the skin's marker squares and instance picture (page_view_base.h drawGround; no drawing of the page: they lie under the transparent plane). */
    void drawPageGround (gpu::SceneBuilder& sb) const
    {
        drawNativeMarkerCovers (sb, side_ == SideTuning ? "tuning" : "master");
    }

    /** The window of the Master page and, on the Key 61, the yellow Q-Link focus frame around the active block (wide devices map all banks at once). */
    void draw (gpu::SceneBuilder& sb) const
    {
        if (pageTop_ != 0)
            return;
        if (side_ == SideMain)
            ui::MasterDisplay::draw (sb, window_, kTabY);
        else
            ui::TuningDisplay::draw (sb, cents_, kTabY);
    }

    // ---- access
    int side() const noexcept { return side_; }
    void setSide (int s)
    {
        const int next = s == SideTuning ? SideTuning : SideMain;
        if (next == side_)
            return;
        side_ = next;
        activeGroup_ = side_ == SideMain ? 0 : kFirstTuningGroup;
        qSlots_.forget();
    }
    void setActiveGroup (int g) noexcept { activeGroup_ = std::clamp (g, 0, kMaxGroups - 1); }
    /** The row index in slot `slot` of group `g` after the members that do not apply are left out and the others closed up (-1: empty). */
    int liveRow (int g, int slot) const noexcept
    {
        const int r = kQ.row (g, slot);
        return r < 0 || hidden (kRows[r].id) ? -1 : r;
    }
    /** True if the control of row `id` does not apply now: it has no Q target. */
    bool hidden (int id) const noexcept
    {
        return (id == kScaleMode && scaleOff_) || (id >= kPortaSlope && id <= kPortaScaled && ! glides_) || (requiresMpe (id) && ! mpeOn_);
    }
    const int* qTargets() const noexcept { return qSlots_.data(); }
    int qSlotCount() const noexcept { return QRouter::kCount; }

private:
    static bool requiresMpe (int id) noexcept { return id >= kMpeBend && id <= kMpeYBipolar; }

    bool readOn (IInstanceView& inst, int rowIndex) const noexcept
    {
        return params_[rowIndex] >= 0 && inst.param (params_[rowIndex]) >= 0.5f;
    }

    /** The cents of the twelve notes of octave 4 (keys 60 .. 71) from equal temperament, from the table the engine plays (A4 cancels out). Built again only for another choice or content. */
    void updateTuning (IInstanceView& inst)
    {
        const int choice = params_[kRowTuningScale] >= 0 ? static_cast<int> (std::lround (inst.param (params_[kRowTuningScale]))) : 0;
        const bool user = choice == 3;
        auto content = user ? inst.content() : nullptr;
        if (choice == tuningChoice_ && content == tuningContent_)
            return;
        tuningChoice_ = choice;
        tuningContent_ = std::move (content);
        cents_ = {};
        if (user && ! tuningContent_)
        {
            cents_.source = ui::TuningDisplay::State::Unreadable;
            return;
        }
        if (user)
        {
            tuning_.setContent (tuningContent_->tuning);
            if (! tuningContent_->tuning.present)
                cents_.source = ui::TuningDisplay::State::NoFile;
        }
        float notes[128];
        tuning_.compute (notes, choice, 440.0f);
        for (int i = 0; i < ui::TuningDisplay::kNotes; ++i)
        {
            const float note = notes[60 + i];
            cents_.mapped[i] = ! std::isnan (note);
            cents_.cents[i] = cents_.mapped[i] ? static_cast<int> (std::lround ((note - static_cast<float> (60 + i)) * 100.0f)) : 0;
        }
    }

    /** What the window shows, and the CLIP light: it answers a sample at full scale or above at the output, and the safety stage of the engine. */
    void updateWindow (IInstanceView& inst, double nowMs, const synthyboy::LiveValues* live)
    {
        float peak[2];
        inst.takeOutputPeak (peak);
        if (lastInstance_ != &inst)   // what came before the page was up is not shown as new
        {
            inst.takeClipFlag();
            peak[0] = peak[1] = 0.0f;
            bars_[0] = bars_[1] = {};
            lastMs_ = nowMs;
            lastInstance_ = &inst;
        }
        inst.setNativeMasterClip (inst.pollMasterClip (std::max (peak[0], peak[1]) >= 1.0f, nowMs));
        for (int c = 0; c < 2; ++c)
        {
            bars_[c].update (peak[c], nowMs, nowMs - lastMs_);
            window_.level[c] = ui::MasterDisplay::pixels (bars_[c].level);
            window_.hold[c] = ui::MasterDisplay::pixels (bars_[c].hold);
        }
        lastMs_ = nowMs;
        window_.limiter = inst.outputLimiter();
        window_.cap = std::max (1, inst.voiceCap());
        window_.limit = std::clamp (static_cast<int> (std::lround (inst.param (params_[kRowPolyphony]))), 1, window_.cap);
        window_.voices = live != nullptr ? std::clamp (live->activeVoices, 0, window_.cap) : 0;
        window_.glides = glides_;
        window_.scaled = readOn (inst, kRowPortaScaled);
        window_.slope = inst.param (params_[kRowPortaSlope]);
    }

    /** The groups of the page are the groups of the side that is up (Main: OUTPUT .. GLIDE, Tuning: SCALE .. MPE Y) in reading order, one bank each.
        The targets of a group are the parameters of its LIVE members (a dimmed control and the touch-only ones are no member, so no slot is wasted on them); a group with no member is not mapped. */
    void publishQGroup (IInstanceView& inst)
    {
        if (pageTop_ != 0)
            qSlots_.publishNone (inst);   // a page above has no group: no slot has a target
        else
        {
            markIgnored (inst);
            qSlots_.publish (inst, side_ == SideMain ? 4 : 3, [&] (int k, int* t)
            {
                static constexpr int kMainBanks[] { 0, 1, 2, 4 };
                for (int i = 0; i < 4; ++i)
                {
                    const int r = liveRow (side_ == SideMain ? kMainBanks[k] : kFirstTuningGroup + k, i);
                    t[i] = r >= 0 ? params_[r] : -1;
                }
            });
        }
    }

    /** The same for a page that is not shown (page-load pattern rule 7): both sides, from the instance. */
public:
    void prepareSnapshot (IInstanceView& inst)
    {
        mpeOn_ = readOn (inst, kRowMpeOn);
        scaleOff_ = params_[kRowScaleType] >= 0 && std::lround (inst.param (params_[kRowScaleType])) <= 0;
        for (const int side : { SideTuning, SideMain })
        {
            side_ = side;
            markIgnored (inst);
        }
    }
private:
    /** The controls the engine leaves out now, beside the ones the native handles of the page dim (liveRow). */
    void markIgnored (IInstanceView& inst)
    {
        namespace ig = nativeui::ignored;
        qSlots_.beginIgnored();
        if (side_ == SideTuning)
        {
            qSlots_.ignore (inst, ig::TuningKey, scaleOff_, params_[kRowScaleKey]);   // the root of a chromatic scale moves no key
            qSlots_.ignore (inst, ig::TuningInput, scaleOff_);
            qSlots_.ignore (inst, ig::TuningYBipolar, mpeOn_ && std::lround (inst.param (params_[kRowMpeMacro])) == 0 && ! readOn (inst, kRowMpeYModwheel), params_[kRowMpeYBipolar]);   // Y goes nowhere
            return;
        }
        bool phase = false, spread = false;   // an oscillator that is on reads PHASE legato; the width of the unison
        for (int o = 1; o <= playosc::kD; ++o)
        {
            const std::string osc = "osc" + std::to_string (o) + ".";
            if (uibind::choiceOf (inst, osc + "on") == 0)
                continue;
            const int type = uibind::choiceOf (inst, osc + "type");
            phase = phase || (type == synthyboy::kOscTypeWavetable && uibind::choiceOf (inst, osc + "phase_memory") == 0);
            spread = spread || type == synthyboy::kOscTypeSub || std::min (uibind::choiceOf (inst, osc + "unison.voices"), inst.unisonLimit()) > 1;
        }
        qSlots_.ignore (inst, ig::MasterPhase, ! phase, params_[kRowPhaseLegato]);
        qSlots_.ignore (inst, ig::MasterSpread, ! spread, params_[kRowSpread]);
    }

    int params_[kNumRows] {};
    int side_ = SideMain, activeGroup_ = 0;
    bool mpeOn_ = true, glides_ = true, scaleOff_ = false;   // what the page has read from the instance
    int w_ = kCanvasW;
    int pageTop_ = 0;
    const IInstanceView* lastInstance_ = nullptr;
    double lastMs_ = 0.0;
    ui::PeakBar bars_[2];
    ui::MasterDisplay::State window_, shown_;
    ui::TuningDisplay::State cents_, shownCents_;
    synthyboy::synth::NoteTuning tuning_;
    std::shared_ptr<const synthyboy::StateContent> tuningContent_;   // the content tuning_ holds the file of
    int tuningChoice_ = -1;
    int shownGroup_ = -1, shownSide_ = -1, shownPage_ = -1;
    bool drawn_ = false;
    bool gestureDown_ = false;

    QSlots qSlots_;
};

}} // namespace synthyboy_mpc::overlay
