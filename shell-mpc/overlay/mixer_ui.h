// SynthyBoy - MPC overlay: the MIXER UI, the page of the Mixer tab (the plugin draws the whole tab, page_view.h): ten channel strips (A, B, C, D, Noise, Filter 1, Filter 2, Bus 1, Bus 2, Master) over the whole
// tab (the native skin strips; this page holds only the LEVEL Q banks, the meters and the native bridge) wired to the engine's parameters. One object per (page view, plugin
// instance). Pure: no OS headers, no threads of its own; the overlay thread calls update () / touch () / tick () / draw (), with the instance as IInstanceView. Docs: docs/ui-components/screens/mixer.md.
// DIRECT (the level of the Direct Out bus) is a native cell under the MAIN fader; it is dimmed while nothing is routed there.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Values: every value is written with the parameter's own format (uibind::formatValue): the level of a strip in % or dB as the parameter is, the pan as C / L 35 / R 35, the sends in %. The meters are the
// engine's stereo peak, hold and clip readouts. The Q groups are the LEVELS only (fixed strip order on Q 1 .. 10, DIRECT on Q 11; Key 61 banks: [A, B, C, D], [NOISE, F1, F2, BUS 1], [BUS 2, MAIN, DIRECT]; PAN and the sends are touch only); a member the engine has no parameter for
// (the buses and the master have a level only; the master has no destination either) is left out: not drawn, no chip, no touch (hidden, never a dimmed dummy). The destination is a native dropdown (the host list); the page draws no control.
#pragma once

#include <array>
#include <cstdint>
#include <algorithm>

#include "../native_ui_params.h"
#include "../ui/binding.h"
#include "../ui/native_apertures.h"
#include "../ui/qgroup.h"
#include "instance_view.h"
#include "native_marker_covers.h"
#include "page_view.h"
#include "q_publish.h"
#include "touch_decoder.h"
#include "ui_bind.h"
#include "ui_stack.h"
#include "synthyboy/mixer_routing.h"
#include "synthyboy/params.h"
#include "synthyboy/readout.h"

namespace synthyboy_mpc { namespace overlay {

class MixerUi
{
public:
    static constexpr int kElementPage = 5;          // the page of the Mixer tab (the oscillator is 1, the envelope 2, the LFO 3, the filter 4)

    static constexpr int kCanvasW = 1280, kCanvasH = 800, kTabY = 110, kTabH = 628;
    static constexpr int kStrips = 10, kMaxGroups = 3;
    static constexpr int kDirect = kStrips, kLevels = kStrips + 1;   // the levels: one per strip, then DIRECT
    // Native tab-relative strip contract; pinned against the ten skin/TUI.json frame bounds.
    static constexpr int kStripX = 8, kStripY = 8, kStripW = 115, kStripH = 612, kStripSpan = 1149;   // the ten strips stand evenly from x 8 to 1272: kStripSpan is the distance of the last one from the first

    enum class DrawPass : uint8_t { All, LiveOnly };

    /** The only parameters routed by the overlay are the LEVELs. Native skin cells own all other bindings. */
    static constexpr const char* kLevelKeys[kLevels] = {
        "osc1.level", "osc2.level", "osc3.level", "osc4.level", "noise.level",
        "filter1.level", "filter2.level", "bus1.level", "bus2.level", "master.volume", "direct.level"
    };
    /** Q bank entries index kLevelKeys directly. */
    static constexpr binding::QTable<kMaxGroups> kQ { { { 0, 1, 2, 3 }, { 4, 5, 6, 7 }, { 8, 9, kDirect, -1 } } };
    static int stripOfSlot (int group, int slot) noexcept { return kQ.row (group, slot); }
    static int groupOfStrip (int strip) noexcept
    {
        int g = 0, s = 0;
        return kQ.find (strip, g, s) ? g : 0;
    }

    MixerUi()
    {
        for (int s = 0; s < kLevels; ++s)
            levelParams_[s] = uibind::indexOfKey (kLevelKeys[s]);
        setCanvas (kCanvasW, kCanvasH);
        selectStrip (0);
    }

    void setCanvas (int w, int h) { w_ = w; h_ = h; }

    // ---- the geometry of the native cells (the rectangles of the host skin the page leaves open) ------------------------------------------------------------------------------------------------
    ui::Rect tabRect() const noexcept { return { 0, kTabY, w_, kTabH }; }
    ui::Rect stripRect (int s) const noexcept
    {
        return { kStripX + (s * kStripSpan + (kStrips - 1) / 2) / (kStrips - 1), kTabY + kStripY, kStripW, kStripH };
    }

    bool hostConfirmed() const noexcept
    {
        return &ui::theme::L() == &ui::theme::kLook1 && drawPass_ == DrawPass::LiveOnly;
    }

    bool nativeBase() const noexcept { return useNativeCells(); }


    int topPage() const noexcept { return 0; }
    const int* qTargets() const noexcept { return qSlots_.data(); }
    int qSlotCount() const noexcept { return QRouter::kCount; }
    void setHostBackground (bool on) noexcept { drawPass_ = on ? DrawPass::LiveOnly : DrawPass::All; }
    bool hostBackground() const noexcept { return hostConfirmed(); }

    /** Reads the instance: the switches, the meters, the pages of the stack, the Q group. */
    bool update (IInstanceView& inst, UiStack& stack, double nowMs, const page::Input& in)
    {
        (void) stack;
        nativeCellsAvailable_ = inst.nativeMixerCellsAvailable();
        inst.requestMeters();   // the source strips of this page: the engine measures them only while a page asks (every update of the page)
        for (int s = 0; s < kLevels; ++s)
            levelEnabled_[s] = stripLevelEditable (s, inst);

        // the meters of the engine: the six stereo fields of every channel strip (all 10 channels)
        (void) nowMs;
        for (int s = 0; s < kStrips; ++s)
        {
            if (nativeBase())
            {
                float stereo[6] {};
                if (in.live != nullptr)
                {
                    stereo[0] = in.live->stripPeakL[s]; stereo[1] = in.live->stripPeakR[s];
                    stereo[2] = in.live->stripHoldL[s]; stereo[3] = in.live->stripHoldR[s];
                    stereo[4] = in.live->stripClipL[s]; stereo[5] = in.live->stripClipR[s];
                }
                inst.setNativeMixerStereoMeter (s, stereo);
            }
        }
        inst.setUiFullOpen (! nativeBase());   // a native root keeps the ordinary Overlay Instance frame, never Frame 24
        inst.setNativeMixerActive (nativeBase());
        publishQGroup (inst);
        const uint32_t sig = (nativeBase() ? 1u : 0u) | (hostBackground() ? 2u : 0u) | (static_cast<uint32_t> (activeGroup_ + 2) << 2);
        const bool dirty = ! hasDrawSig_ || sig != lastDrawSig_;
        lastDrawSig_ = sig;
        hasDrawSig_ = true;
        return dirty;
    }

    /** The cover of the host's stale pixels (page_view_base.h drawGround; it is no drawing of the page): until the sentinel of the host's background is read the tab is covered by the canvas colour around the native strips, and the marker
        squares and the instance picture of the skin (they lie under the transparent plane) always. */
    void drawPageGround (gpu::SceneBuilder& sb) const
    {
        if (! nativeBase())
            page::ground (sb);
        else if (! hostBackground())
        {
            // A native channel strip includes its header, meters and controls.
            std::array<ui::Rect, kStrips> holes;
            for (int s = 0; s < kStrips; ++s)
                holes[s] = stripRect (s);
            ui::drawNativeCanvas (sb, tabRect(), holes);
        }
        if (nativeBase())
            drawNativeMarkerCovers (sb, "mixer");
    }

    /** Every control and the Q frame are the host's. */
    void draw (gpu::SceneBuilder&) const noexcept {}

    /** Every control of the page is a native cell of the host skin: the overlay claims no touch of the tab. */
    bool covers (int, int) const noexcept { return false; }

    /** A touch on a strip only selects it (its group becomes the active Q bank); the gesture itself belongs to the host's native control. */
    bool touch (const TouchEvent& ev, UiStack&, IInstanceView& inst, double)
    {
        if (ev.kind != TouchEvent::Down || ! tabRect().contains (ev.x, ev.y))
            return false;
        for (int s = 0; s < kStrips; ++s)
            if (stripRect (s).contains (ev.x, ev.y))
            {
                if (selectedStrip_ != s)
                {
                    selectStrip (s);
                    publishQGroup (inst);
                }
                break;
            }
        return false;
    }


    void leftTab (IInstanceView& inst) noexcept
    {
        inst.setNativeMixerActive (false);
        inst.setUiFullOpen (false);   // never leak Frame 24 into the next tab (page-load pattern P7)
        for (int s = 0; s < kStrips; ++s)
        {
            const float stereo[6] {};
            inst.setNativeMixerStereoMeter (s, stereo);
        }
    }

    void tick (double, UiStack&, IInstanceView&) {}
    bool wheel (int, int, int, UiStack&, IInstanceView&, double) { return false; }
    bool fingerDown() const noexcept { return false; }
    void dropGesture() noexcept {}
    void forgetQGroup() noexcept { qSlots_.forget(); }

private:
    int w_ = kCanvasW, h_ = kCanvasH;
    bool nativeCellsAvailable_ = false;
    uint32_t lastDrawSig_ = 0;
    bool hasDrawSig_ = false;
    DrawPass drawPass_ = DrawPass::All;
    int levelParams_[kLevels] {};
    bool levelEnabled_[kLevels] = {};
    int selectedStrip_ = 0, activeGroup_ = 0;
    QSlots qSlots_;

    /** A strip is selected: the group of its level is the active one. */
    void selectStrip (int strip) noexcept
    {
        if (strip < 0 || strip >= kStrips)
            return;
        selectedStrip_ = strip;
        activeGroup_ = groupOfStrip (strip);
    }

    /** Only generators actually stop their signal when powered off. A bypassed filter/FX still routes audio. */
    bool stripLevelEditable (int s, const IInstanceView& inst) const noexcept
    {
        const auto& route = synthyboy::MixerRouteParams::get();
        const int power = s < 4 ? route.oscOn[s] : s == 4 ? route.noiseOn : -1;
        return levelParams_[s] >= 0 && (power < 0 || inst.param (power) >= 0.5f) && (s != kDirect || directFed (inst));
    }

    /** Whether any routing leads to Direct Out: a source (destination 4), a filter that has an output of its own (1) or a bus (1). */
    static bool directFed (const IInstanceView& inst) noexcept
    {
        for (const char* key : { "osc1.destination", "osc2.destination", "osc3.destination", "osc4.destination", "noise.destination" })
            if (uibind::choiceOf (inst, key) == 4)
                return true;
        const int series = uibind::choiceOf (inst, "filter.routing");   // 1: 1 to 2, 2: 2 to 1
        return (series != 1 && uibind::choiceOf (inst, "filter1.destination") == 1) || (series != 2 && uibind::choiceOf (inst, "filter2.destination") == 1)
               || uibind::choiceOf (inst, "bus1.destination") == 1 || uibind::choiceOf (inst, "bus2.destination") == 1;
    }

    bool useNativeCells() const noexcept
    {
        return w_ == page::kW && h_ == page::kH
            && (nativeCellsAvailable_ || hostConfirmed());
    }

public:
    /** The controls the engine leaves out now (also for a page that is not shown, page-load pattern rule 7). */
    void markIgnored (IInstanceView& inst)
    {
        // a filter that is off passes its input on as it is; in series the first filter feeds the second and has no output of its own (core/engine/voice/voice.cpp)
        namespace ig = nativeui::ignored;
        const int series = uibind::choiceOf (inst, "filter.routing");   // 1: 1 to 2, 2: 2 to 1
        const bool off[2] = { uibind::choiceOf (inst, "filter1.on") == 0, uibind::choiceOf (inst, "filter2.on") == 0 };
        qSlots_.beginIgnored();
        qSlots_.ignore (inst, ig::MixFilter1Level, off[0], uibind::indexOfKey ("filter1.level"));
        qSlots_.ignore (inst, ig::MixFilter1Pan, off[0]);
        qSlots_.ignore (inst, ig::MixFilter1Out, series == 1);
        qSlots_.ignore (inst, ig::MixFilter2Level, off[1], uibind::indexOfKey ("filter2.level"));
        qSlots_.ignore (inst, ig::MixFilter2Pan, off[1]);
        qSlots_.ignore (inst, ig::MixFilter2Out, series == 2);
        qSlots_.ignore (inst, ig::MixDirect, ! directFed (inst), uibind::indexOfKey ("direct.level"));
    }
private:
    /** The banks of the page are the LEVELS of the strips, from left to right. PAN, the sends and the destinations are touch only. */
    void publishQGroup (IInstanceView& inst)
    {
        markIgnored (inst);
        qSlots_.publish (inst, kMaxGroups, [this] (int g, int* t)
        {
            for (int k = 0; k < binding::QTable<kMaxGroups>::kSlots; ++k)
            {
                const int strip = stripOfSlot (g, k);
                t[k] = strip >= 0 && levelEnabled_[strip] ? levelParams_[strip] : -1;
            }
        });
    }
};

}} // namespace synthyboy_mpc::overlay
