// SynthyBoy - MPC overlay: the ARP / SEQ page, the third page of the Play key. Every control is a native cell (components/native, components/native/tabs/tabs.py); this class draws the window
// (the next steps of the arpeggiator, the pattern over the held chord, the lanes of the step sequencer) with the step numbers under it, edits the step patterns and answers the page's own native handles.
// Read: the parameters seq.*, content().arpSteps / .seqSteps, LiveValues::seqStep / seqCount / seqHeld. Written: seq.*, the patterns through IInstanceView::setSequencerSteps.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "../native_seq_editor.h"
#include "../q_router.h"
#include "../ui/arp_native_layout.h"
#include "../ui/binding.h"
#include "../ui/scalar_curve_editor.h"
#include "../ui/step_pattern.h"
#include "../ui/theme.h"
#include "instance_view.h"
#include "native_marker_covers.h"
#include "master_rules.h"
#include "page_view.h"
#include "q_publish.h"
#include "touch_decoder.h"
#include "ui_bind.h"
#include "ui_stack.h"
#include "synthyboy/readout.h"
#include "synthyboy/sequencer.h"
#include "synthyboy/tuning.h"

namespace synthyboy_mpc { namespace overlay {

class ArpSeqUi
{
public:
    static constexpr int kElementPage = 11;   // the page of the Arp tab
    static constexpr int kTabY = 110, kTabW = 1280, kTabH = 628;

    /** The parameters of the page, in the order of kKeys. */
    enum Param
    {
        kOn, kEngine, kMode, kMotion, kHold, kTimingMode, kStartMode, kRate, kDivision, kGate, kChance, kRange, kShift, kTranspose, kLowKey, kHighKey, kSteps, kBeatRetrig, kWrap, kFold, kFoldKey,
        kRetrig, kStepAction, kVelRamp, kVelTime, kVelTarget, kGlobalSwing, kSwingDivision, kParams
    };
    static constexpr const char* kKeys[kParams] = { "seq.on", "seq.engine", "seq.mode", "seq.motion", "seq.hold", "seq.timing", "seq.start", "seq.rate", "seq.division", "seq.gate",
                                                    "seq.chance", "seq.range", "seq.shift", "seq.transpose", "seq.key_low", "seq.key_high", "seq.steps", "seq.beat_retrig", "seq.wrap", "seq.fold", "seq.fold_key",
                                                    "seq.retrig", "seq.step_action", "seq.vel_ramp", "seq.vel_time", "seq.vel_target", "master.swing", "master.swing_division" };

    ArpSeqUi()
    {
        for (int i = 0; i < kParams; ++i)
            params_[i] = uibind::indexOfKey (kKeys[i]);
    }

    bool update (IInstanceView& inst, const UiStack&, double nowMs, const page::Input& in)
    {
        const uint64_t preset = inst.stateGeneration();
        if (owner_ != &inst || preset != preset_)
            changeState (inst, preset);
        readConfig (inst);
        pull (inst);
        pollClip (inst);

        float x;
        for (int k = 0; k < nativeui::seqeditor::kNumKnobs; ++k)
            if (const int f = nativeui::seqeditor::kKnobs[k]; inst.takeQVirtual (QRouter::seqKnob (k), x) && state().allows (f))
                applyDial (f, range (f).decode (x));
        takeNative (inst, nowMs);
        follow (in.live);
        flush (inst, ! gesture_);

        const auto s = state();
        inst.setNativeSeqEditor (s);
        for (int k = 0; k < nativeui::seqeditor::kNumKnobs; ++k)
            inst.setQVirtual (QRouter::seqKnob (k), range (nativeui::seqeditor::kKnobs[k]).encode (dialValue (nativeui::seqeditor::kKnobs[k])));
        inst.setUiFullOpen (false);
        publishQGroup (inst);

        uint32_t sig = 2166136261u;
        const auto mix = [&sig] (int32_t v) noexcept { sig = (sig ^ static_cast<uint32_t> (v)) * 16777619u; };
        for (int i = 0; i < kParams; ++i)
            mix (static_cast<int32_t> (std::lround (inst.param (params_[i]) * 100.0f)));
        for (const int v : { static_cast<int> (s.view), selected_, lane_, revision_, activeGroup_, liveStep_, liveCount_, numHeld_, base_, wide_, lengthTop_, static_cast<int> (preset) })
            mix (v);
        for (int i = 0; i < numHeld_; ++i)
            mix (held_[i].key);
        const bool dirty = gesture_ || ! drawn_ || sig != signature_;
        signature_ = sig;
        drawn_ = true;
        return dirty;
    }

    /** The overlay owns the window of the step editor. Switched off, it takes every touch of the tab except the power button. */
    bool covers (int x, int y) const noexcept
    {
        if (! ui::Rect { 0, kTabY, kTabW, kTabH }.contains (x, y))
            return false;
        if (! config_.on)
            return ! at (ui::arplayout::kPower).contains (x, y);
        // the buttons behind the last step are veiled and take no touch
        return config_.stepped() && (window().contains (x, y) || (shownSteps() < kPageSteps && at (ui::arplayout::stepButton (shownSteps())).x <= x && at (ui::arplayout::stepButton (0)).y <= y
               && x < at (ui::arplayout::stepButton (kPageSteps - 1)).right() && y < at (ui::arplayout::stepButton (0)).bottom()));
    }

    bool touch (const TouchEvent& ev, UiStack&, IInstanceView& inst, double)
    {
        if (ev.kind == TouchEvent::Down)
        {
            gesture_ = false;
            message_.clear();
            ++revision_;
            if (config_.on && ev.y >= kTabY + ui::arplayout::kTimeBlock.y)
                activeGroup_ = ev.x < ui::arplayout::kNotesBlock.x ? 0 : 1;
            publishQGroup (inst);
            if (! covers (ev.x, ev.y))
                return false;
            if (config_.on && window().contains (ev.x, ev.y))
            {
                gesture_ = true;
                lastUndo_ = -1;
                touchWindow (ev.x, ev.y, true);
            }
            return true;
        }
        if (! gesture_)
            return ! config_.on;
        if (ev.kind == TouchEvent::Move)
            touchWindow (ev.x, ev.y, false);
        else
        {
            dropGesture();
            fitView();
        }
        return true;
    }

    void tick (double, UiStack&, IInstanceView&) {}
    bool wheel (int, int, int, UiStack&, IInstanceView&, double) { return false; }
    bool fingerDown() const noexcept { return gesture_; }
    void dropGesture() noexcept { gesture_ = false; dragNote_ = -1; lastUndo_ = -1; }
    void forgetQGroup() noexcept { activeGroup_ = 0; qSlots_.forget(); }
    int topPage() const noexcept { return 0; }
    void leftTab (IInstanceView& inst) noexcept
    {
        dropGesture();
        if (owner_ == &inst)
            flush (inst, true);
        inst.suspendNativeSeqEditor();
    }

    /** The hardware knob `slot` of the active group turned by `delta` (normalised units). */
    void turnQ (int slot, double delta, UiStack&, IInstanceView& inst)
    {
        const int code = groupTarget (activeGroup_, slot);
        if (! config_.on || code < 0)
            return;
        if (const int id = QRouter::virtualIdOfCode (code); id >= 0)
        {
            const int knob = QRouter::seqKnobOf (id);
            if (knob < 0)
                return;
            const int field = nativeui::seqeditor::kKnobs[knob];
            const auto r = range (field);
            const long n = std::lround (delta / binding::kQStep);
            const int turn = n != 0 ? static_cast<int> (n) : delta > 0.0 ? 1 : -1;
            applyDial (field, std::clamp (dialValue (field) + turn, r.min, r.max));
        }
        else
            uibind::writeNorm (inst, code, binding::turnNorm (uibind::normOf (code, inst.param (code)), delta));
    }

    void setHostBackground (bool) noexcept {}
    bool hostBackground() const noexcept { return true; }
    void drawPageGround (gpu::SceneBuilder& sb) const { drawNativeMarkerCovers (sb, "arpseq"); }

    void draw (gpu::SceneBuilder& sb) const
    {
        ui::Pen pen (sb, config_.on);
        if (config_.stepped())
        {
            drawGrid (sb, pen);
            drawSteps (sb, pen);
            drawButtons (sb, pen);
        }
        else
            drawArp (sb, pen);
        drawMessage (sb, pen);
    }

    void setActiveGroup (int g) noexcept { activeGroup_ = std::clamp (g, 0, 1); }
    const int* qTargets() const noexcept { return qSlots_.data(); }
    int qSlotCount() const noexcept { return QRouter::kCount; }

private:
    using Pattern = ui::steps::Pattern;
    static constexpr int kPageSteps = nativeui::seqeditor::kButtons;
    static constexpr int kRows = 8;             // the chord notes the pattern window shows above ALL
    static constexpr int kUndoDepth = 32;       // like the LFO shape editor (ui::lfo::Undo::kDepth)
    static constexpr int kHeadroom = 24;        // of the VELOCITY and LENGTH lanes: the caption over a full bar

    static ui::Rect at (const ui::Rect& r) noexcept { return { r.x, kTabY + r.y, r.w, r.h }; }
    ui::Rect window() const noexcept { return at (config_.stepped() ? ui::arplayout::kStepWindow : ui::arplayout::kArpWindow); }
    /** The lines of the window. The arpeggiator leaves a line of text above them. */
    ui::Rect plot() const noexcept
    {
        const ui::Rect w = window();
        const int top = config_.stepped() ? 10 : 30, bottom = config_.stepped() ? 10 : 24;
        return { ui::arplayout::kColumnX, w.y + top, ui::arplayout::kColumnsW, w.h - top - bottom };
    }
    static uint32_t ink (uint32_t rgb, int alpha = 255) noexcept { return ui::colour::rgba (rgb, static_cast<uint32_t> (alpha)); }

    int which() const noexcept { return config_.engine == synthyboy::seq::kSeq ? 1 : 0; }
    bool seq() const noexcept { return which() == 1; }
    Pattern& pattern() noexcept { return patterns_[which()]; }
    const Pattern& pattern() const noexcept { return patterns_[which()]; }
    int firstStep() const noexcept { return selected_ / kPageSteps * kPageSteps; }
    int shownSteps() const noexcept { return std::min (kPageSteps, config_.steps - firstStep()); }
    /** The note VELOCITY and LENGTH show and NOTE moves: the one touched last, else the first of the step. */
    int focusNote() const noexcept
    {
        const auto [a, b] = ui::steps::notesOf (pattern(), selected_);
        return a == b ? -1 : a + std::clamp (focus_, 0, b - a - 1);
    }

    nativeui::seqeditor::Range range (int field) const noexcept { return nativeui::seqeditor::rangeOf (field, seq(), config_.steps); }
    int dialValue (int field) const noexcept
    {
        namespace n = nativeui::seqeditor;
        const int i = focusNote();
        const synthyboy::ContentStepNote note = i >= 0 ? pattern()[static_cast<size_t> (i)] : synthyboy::ContentStepNote {};
        return field == n::kStep ? selected_ + 1 : field == n::kNote ? note.note : static_cast<int> (std::lround (note.*valueOf (field) * unitOf (field)));
    }
    /** The value of a note behind a dial, and the plain steps of the dial in one unit of it. */
    static float synthyboy::ContentStepNote::* valueOf (int field) noexcept
    {
        namespace n = nativeui::seqeditor;
        using Note = synthyboy::ContentStepNote;
        switch (field)
        {
            case n::kVelocity: return &Note::velocity;
            case n::kOffset: return &Note::offset;
            case n::kChance: return &Note::chance;
            case n::kRandom: return &Note::random;
            case n::kStrum: return &Note::strum;
            case n::kStrumRandom: return &Note::strumRandom;
            default: return &Note::length;
        }
    }
    static float unitOf (int field) noexcept { return field == nativeui::seqeditor::kVelocity ? 127.0f : 100.0f; }

    nativeui::seqeditor::State state() const noexcept
    {
        namespace n = nativeui::seqeditor;
        n::State s;
        s.preset = preset_;
        s.enabled = config_.on;
        static constexpr n::View kSeqViews[] { n::kSeqNotes, n::kSeqStep, n::kSeqFeel }, kPatternViews[] { n::kPatternNotes, n::kPatternStep, n::kPatternFeel };
        s.view = seq() ? (setup_ ? n::kSeqSetup : kSeqViews[tab_]) : ! config_.stepped() ? (setup_ ? n::kArpSetup : n::kArp) : setup_ ? n::kPatternSetup : kPatternViews[tab_];
        s.step = selected_;
        s.steps = config_.steps;
        s.lane = lane_;
        const Pattern& p = pattern();
        if (const int i = focusNote(); i >= 0)
        {
            const auto& note = p[static_cast<size_t> (i)];
            s.hasNote = true;
            s.note = note.note;
            s.velocity = note.velocity;
            s.length = note.length;
            s.offset = note.offset;
            s.chance = note.chance;
            s.random = note.random;
            s.strum = note.strum;
            s.strumRandom = note.strumRandom;
        }
        for (int i = 0; i < shownSteps(); ++i)
            if (ui::steps::plays (p, firstStep() + i))
                s.buttons |= 1u << i;
        const auto offer = [&s] (int command, bool on) { if (on) s.commands |= 1u << command; };
        const bool waiting = previewTicket_ != 0, idle = ! waiting && clipTicket_ == 0;
        offer (n::kConfirmAppend, waiting);
        offer (n::kCancelAppend, waiting);
        offer (n::kClear, config_.stepped() && ! p.empty());
        offer (n::kCopyPage, config_.stepped() && firstStep() + kPageSteps < config_.steps);
        offer (n::kRandomNotes, config_.stepped());
        offer (n::kClipToSeq, idle);
        offer (n::kSeqToClip, idle && ! patterns_[1].empty());
        offer (n::kUndoEdit, ! undo_.empty());
        s.appendNotes = appendNotes_;
        return s;
    }

    void changeState (IInstanceView& inst, uint64_t preset)
    {
        dropGesture();
        dirty_ = pendingFinal_ = 0;
        undo_.clear();
        message_.clear();
        clipTicket_ = previewTicket_ = 0;
        owner_ = &inst;
        preset_ = preset;
        selected_ = focus_ = base_ = 0;
        content_.reset();
    }

    void readConfig (const IInstanceView& inst) noexcept
    {
        const auto value = [&] (int p) { return inst.param (params_[p]); };
        const auto whole = [&] (int p) { return static_cast<int> (std::lround (value (p))); };
        const bool stepped = config_.stepped();
        const int engine = config_.engine;
        config_.on = value (kOn) >= 0.5f;
        config_.hold = value (kHold) >= 0.5f;
        config_.engine = whole (kEngine);
        config_.mode = whole (kMode);
        config_.motion = whole (kMotion);
        config_.timing = whole (kTimingMode);
        config_.start = whole (kStartMode);
        config_.division = whole (kDivision);
        config_.rateHz = value (kRate);
        config_.gate = value (kGate);

        config_.chance = value (kChance);
        config_.range = whole (kRange);
        config_.shift = whole (kShift);
        config_.transpose = whole (kTranspose);
        config_.keyLow = whole (kLowKey);
        config_.keyHigh = whole (kHighKey);
        config_.steps = std::clamp (whole (kSteps), 1, synthyboy::kMaxSequencerSteps);
        config_.beatRetrig = synthyboy::seq::kBeatRetrigs[std::clamp (whole (kBeatRetrig), 0, static_cast<int> (std::size (synthyboy::seq::kBeatRetrigs)) - 1)];
        config_.wrap = whole (kWrap);
        config_.fold = value (kFold) >= 0.5f;
        config_.foldKey = whole (kFoldKey);
        config_.retrig = value (kRetrig) >= 0.5f;
        config_.chordSteps = value (kStepAction) >= 0.5f;
        config_.velRamp = whole (kVelRamp) > 0;
        selected_ = std::min (selected_, config_.steps - 1);
        if (! config_.on || stepped != config_.stepped() || engine != config_.engine)
        {
            dropGesture();
            fitView();
        }
    }

    /** Takes the patterns of the content when no edit of the page is on its way there. */
    void pull (const IInstanceView& inst)
    {
        if (gesture_ || dirty_ != 0 || pendingFinal_ != 0 || inst.sequencerStepsPending (0) || inst.sequencerStepsPending (1))
            return;
        const auto content = inst.content();
        if (content == nullptr || content == content_)
            return;
        content_ = content;
        if (content->arpSteps == patterns_[0] && content->seqSteps == patterns_[1])
            return;
        patterns_[0] = content->arpSteps;
        patterns_[1] = content->seqSteps;
        lastUndo_ = -1;
        ++revision_;
        fitView();
    }
    /** Hands the edited patterns over: a preview while the finger moves (one in flight), the final one after it. */
    void flush (IInstanceView& inst, bool final)
    {
        for (int w = 0; w < 2; ++w)
        {
            const unsigned bit = 1u << w;
            if (((dirty_ & bit) == 0 && ! (final && (pendingFinal_ & bit) != 0)) || (! final && inst.sequencerStepsPending (w)))
                continue;
            dirty_ &= ~bit;
            pendingFinal_ = final ? pendingFinal_ & ~bit : pendingFinal_ | bit;
            inst.setSequencerSteps (w, patterns_[w], final);
        }
    }
    void changed (int w) { dirty_ |= 1u << w; ++revision_; }
    /** Keeps the patterns before an edit. Edits with the same `key` (one dial on one step, one drag) are one step back. */
    void remember (int key)
    {
        if (key >= 0 && key == lastUndo_)
            return;
        lastUndo_ = key;
        if (undo_.size() >= kUndoDepth)
            undo_.erase (undo_.begin());
        undo_.push_back ({ { patterns_[0], patterns_[1] }, config_.steps });
    }

    void select (int step) noexcept
    {
        step = std::clamp (step, 0, config_.steps - 1);
        if (step != selected_)
            focus_ = 0;
        selected_ = step;
    }

    void applyDial (int field, int plain)
    {
        namespace n = nativeui::seqeditor;
        activeGroup_ = field == n::kOffset || field == n::kChance || field == n::kRandom ? 0 : 1;
        if (field == n::kStep)
        {
            select (plain - 1);
            fitView();
            return;
        }
        if (plain == dialValue (field) && focusNote() >= 0)
            return;
        remember (field * synthyboy::kMaxSequencerSteps + selected_);
        Pattern& p = pattern();
        if (field == n::kNote)
        {
            int i = focusNote();
            if (i < 0)
                i = ui::steps::add (p, { selected_, plain });
            if (i >= 0)
                p[static_cast<size_t> (i)].note = plain;
        }
        else
            setValue (selected_, field, static_cast<float> (plain) / unitOf (field));
        changed (which());
        fitView();
    }
    /** All but NOTE belong to the step: every note of it takes the value of the dial `field`. */
    bool setValue (int step, int field, float value) noexcept
    {
        Pattern& p = pattern();
        const auto [a, b] = ui::steps::notesOf (p, step);
        bool moved = false;
        for (int i = a; i < b; ++i)
        {
            float& v = p[static_cast<size_t> (i)].*valueOf (field);
            moved = moved || v != value;
            v = value;
        }
        return moved;
    }

    void takeNative (IInstanceView& inst, double nowMs)
    {
        namespace n = nativeui::seqeditor;
        float x;
        // STEP first: the binding of the other dials names the step, so a write for the step before is dropped.
        for (const int f : n::kKnobs)
            if (inst.takeNativeSeqEditor (state(), f, x))
                applyDial (f, range (f).decode (x));
        if (inst.takeNativeSeqEditor (state(), n::kSetup, x))
        {
            setup_ = x >= 0.5f;
            activeGroup_ = 0;
        }
        if (inst.takeNativeSeqEditor (state(), n::kLane, x))
        {
            lane_ = range (n::kLane).decode (x);
            fitView();
        }
        if (inst.takeNativeSeqEditor (state(), n::kTab, x))
        {
            tab_ = range (n::kTab).decode (x);
            activeGroup_ = 1;
        }
        for (int i = 0; i < kPageSteps; ++i)
            if (inst.takeNativeSeqEditor (state(), n::kButton + i, x))
            {
                select (firstStep() + i);
                remember (-1);
                ui::steps::setOn (pattern(), selected_, x >= 0.5f, seq() ? 0 : synthyboy::kStepAllKeys);
                changed (which());
                fitView();
            }
        if (inst.takeNativeSeqEditor (state(), n::kPrevious, x) && x >= 0.5f)
            select (selected_ - kPageSteps);
        if (inst.takeNativeSeqEditor (state(), n::kNext, x) && x >= 0.5f)
            select (firstStep() + kPageSteps + selected_ % kPageSteps);
        if (inst.takeNativeSeqEditor (state(), n::kMore, x))
            run (inst, static_cast<int> (std::lround (x * n::kCommands)), nowMs);
    }

    // ---- MORE
    void say (const std::string& text) { message_ = text; ++revision_; }
    void run (IInstanceView& inst, int command, double nowMs)
    {
        namespace n = nativeui::seqeditor;
        if (command <= n::kNoCommand || command >= n::kCommands || (state().commands & 1u << command) == 0)
            return;
        message_.clear();
        switch (command)
        {
            case n::kClear:
                remember (-1);
                pattern().clear();
                changed (which());
                break;
            case n::kCopyPage:
                remember (-1);
                if (ui::steps::copyForward (pattern(), firstStep(), kPageSteps, config_.steps))
                    changed (which());
                else
                {
                    undo_.pop_back();
                    say ("TOO MANY NOTES");
                }
                break;
            case n::kRandomNotes:
                remember (-1);
                randomNotes (inst, nowMs);
                changed (which());
                break;
            case n::kClipToSeq:
                clipTicket_ = inst.requestClipShape();
                clipWrites_ = false;
                say (clipTicket_ != 0 ? "READING THE CLIP" : "CLIP BRIDGE BUSY");
                break;
            case n::kSeqToClip:
            {
                auto notes = ui::steps::toClip (config_, patterns_[1]);
                appendNotes_ = static_cast<int> (notes.size());
                clipTicket_ = notes.empty() ? 0 : inst.previewClipWrite (std::move (notes));
                clipWrites_ = true;
                say (clipTicket_ != 0 ? "READING THE CLIP" : appendNotes_ == 0 ? "NO NOTES" : "CLIP BRIDGE BUSY");
                break;
            }
            case n::kUndoEdit:
                patterns_[0] = undo_.back().patterns[0];
                patterns_[1] = undo_.back().patterns[1];
                if (undo_.back().steps != config_.steps)
                    uibind::writePlain (inst, params_[kSteps], undo_.back().steps);
                undo_.pop_back();
                changed (0);
                changed (1);
                break;
            case n::kConfirmAppend:
                clipTicket_ = inst.confirmClipWrite (previewTicket_);
                previewTicket_ = 0;
                say (clipTicket_ != 0 ? "WRITING THE CLIP" : "MPC CLIP CHANGED - RETRY");
                break;
            default:
                inst.cancelClipPreview();
                previewTicket_ = 0;
                break;
        }
        lastUndo_ = -1;
        fitView();
    }
    /** New pitches for the steps that have notes, every step of an empty pattern: from the scale of the Master page (major when it is off), an octave around the key; the pattern of the
        arpeggiator picks from the shown places of the chord. */
    void randomNotes (const IInstanceView& inst, double nowMs)
    {
        std::minstd_rand random (static_cast<unsigned> (static_cast<int64_t> (nowMs)) + static_cast<unsigned> (revision_) * 7919u + 1u);
        int choices[25], count = 0;
        if (seq())
        {
            const int scale = scaleParam_ >= 0 ? static_cast<int> (std::lround (inst.param (scaleParam_))) : 0;
            const uint16_t mask = synthyboy::tuning::kScalePitchMasks[static_cast<size_t> (std::clamp (scale <= 0 ? 1 : scale, 1, static_cast<int> (synthyboy::tuning::kScalePitchMasks.size()) - 1))];
            for (int n = -12; n <= 12; ++n)
                if ((mask >> ((n + 12) % 12) & 1u) != 0)
                    choices[count++] = n;
        }
        else
            for (int n = 0; n < kRows; ++n)
                choices[count++] = n;
        const auto pick = [&] { return choices[random() % static_cast<unsigned> (count)]; };
        Pattern& p = pattern();
        if (p.empty())
            for (int s = 0; s < config_.steps; ++s)
                ui::steps::add (p, { s, pick() });
        else
            for (size_t i = 0, first = 0; i < p.size(); ++i)
            {
                if (p[i].step != p[first].step)
                    first = i;
                // The notes of one step stay different: a taken pitch passes to the next one of the scale.
                const auto taken = [&] (int note) { return std::any_of (p.begin() + static_cast<std::ptrdiff_t> (first), p.begin() + static_cast<std::ptrdiff_t> (i), [note] (const auto& n) { return n.note == note; }); };
                int at = static_cast<int> (random() % static_cast<unsigned> (count));
                for (int tries = 1; tries < count && taken (choices[at]); ++tries)
                    at = (at + 1) % count;
                p[i].note = choices[at];
            }
    }
    void pollClip (IInstanceView& inst)
    {
        if (clipTicket_ == 0)
            return;
        const auto r = inst.clipShapeResult();
        if (r == nullptr || r->ticket != clipTicket_)
            return;
        clipTicket_ = 0;
        if (r->action == ClipAction::Preview && r->ok)
        {
            previewTicket_ = r->ticket;
            char text[96];
            std::snprintf (text, sizeof text, "MORE: APPEND %d NOTES TO TRACK %d ROW %d?", appendNotes_, r->plan.selection.col + 1, r->plan.selection.row + 1);
            say (text);
            return;
        }
        if (clipWrites_ || r->action != ClipAction::Import || r->notes.empty())
        {
            say (r->status);
            return;
        }
        Pattern next;
        const int need = ui::steps::fromClip (config_, r->notes, r->beats, next);
        remember (-1);
        patterns_[1] = std::move (next);
        changed (1);
        uibind::writePlain (inst, params_[kSteps], std::min (need, synthyboy::kMaxSequencerSteps));
        uibind::writePlain (inst, params_[kEngine], synthyboy::seq::kSeq);
        selected_ = focus_ = 0;
        say (need > synthyboy::kMaxSequencerSteps ? "THE CLIP IS LONGER THAN 128 STEPS" : "CLIP LOADED, C3 IS THE KEY");
    }

    // ---- the window
    /** Scrolls and scales the lanes to what the pattern holds; not while a finger draws. */
    void fitView() noexcept
    {
        if (gesture_)
            return;
        wide_ = 12;
        lengthTop_ = 2;
        for (const auto& n : pattern())
        {
            while (wide_ < nativeui::seqeditor::kSemitones && std::abs (n.note) > wide_)
                wide_ = std::min (2 * wide_, nativeui::seqeditor::kSemitones);
            while (n.length > static_cast<float> (lengthTop_))
                lengthTop_ *= 2;
        }
        if (seq())
            return;
        // the places below the lowest key can be reached as soon as the pattern has one
        int lowest = 0;
        for (const auto& n : pattern())
            if (n.note < synthyboy::kStepFixedKey)
                lowest = std::min (lowest, synthyboy::seq::chordIndex (n.note));
        if (const int i = focusNote(); i >= 0)
            if (const int note = pattern()[static_cast<size_t> (i)].note; note != synthyboy::kStepAllKeys && note < synthyboy::kStepFixedKey)
                base_ = std::clamp (base_, synthyboy::seq::chordIndex (note) - kRows + 1, synthyboy::seq::chordIndex (note));
        base_ = std::max (lowest, base_);
    }
    int noteY (int note) const noexcept
    {
        const ui::Rect r = plot();
        if (seq())
            return r.y + r.h / 2 - static_cast<int> (std::lround (static_cast<float> (std::clamp (note, -wide_, wide_) * r.h) / static_cast<float> (2 * wide_ + 2)));
        const int row = note == synthyboy::kStepAllKeys ? 0 : std::clamp (synthyboy::seq::chordIndex (note) - base_, 0, kRows - 1) + 1;
        return r.bottom() - (2 * row + 1) * r.h / (2 * (kRows + 1));
    }
    int noteOfY (int y) const noexcept
    {
        const ui::Rect r = plot();
        if (seq())
            return std::clamp (static_cast<int> (std::lround (static_cast<float> ((r.y + r.h / 2 - y) * (2 * wide_ + 2)) / static_cast<float> (r.h))), -wide_, wide_);
        const int row = std::clamp ((r.bottom() - y) * (kRows + 1) / r.h, 0, kRows);
        return row == 0 ? synthyboy::kStepAllKeys : synthyboy::seq::chordNote (base_ + row - 1);
    }
    /** Is the note outside the rows of the arpeggiator pattern window? */
    bool hidden (int note) const noexcept { return ! seq() && note < synthyboy::kStepFixedKey && note != synthyboy::kStepAllKeys && (synthyboy::seq::chordIndex (note) < base_ || synthyboy::seq::chordIndex (note) >= base_ + kRows); }

    void touchWindow (int x, int y, bool down)
    {
        const int column = static_cast<int> (std::floor (static_cast<float> (x - ui::arplayout::kColumnX) / ui::arplayout::kColumnW));
        const int step = firstStep() + std::clamp (column, 0, kPageSteps - 1);
        if (step >= config_.steps)
            return;
        activeGroup_ = 1;
        const bool entered = down || step != selected_;
        select (step);
        ++revision_;
        constexpr int kDragKey = 1 << 20;   // one undo step for the whole drag
        if (lane_ != nativeui::seqeditor::kLaneNote)
        {
            const ui::Rect r = plot();
            const float part = std::clamp (static_cast<float> (r.bottom() - y) / static_cast<float> (r.h - kHeadroom), 0.0f, 1.0f);
            if (focusNote() < 0)
                return;
            remember (kDragKey);
            const float value = lane_ == nativeui::seqeditor::kLaneVelocity ? static_cast<float> (std::max (1L, std::lround (part * 127.0f))) / 127.0f
                                                                            : static_cast<float> (std::max (1L, std::lround (part * static_cast<float> (lengthTop_) * 100.0f))) * 0.01f;
            if (setValue (step, lane_ == nativeui::seqeditor::kLaneVelocity ? nativeui::seqeditor::kVelocity : nativeui::seqeditor::kLength, value))
                changed (which());
            return;
        }
        Pattern& p = pattern();
        const int note = noteOfY (y);
        const auto [a, b] = ui::steps::notesOf (p, step);
        if (! seq())   // the pattern over the chord is a grid: the first cell says whether the drag sets or clears
        {
            int found = -1;
            for (int i = a; i < b; ++i)
                if (p[static_cast<size_t> (i)].note == note)
                    found = i;
            if (down)
                clearing_ = found >= 0;
            if (clearing_ == (found < 0))
                return;
            remember (kDragKey);
            if (clearing_)
                p.erase (p.begin() + found);
            else
            {
                ui::steps::setOn (p, step, true, note);   // a rest takes the note itself, a step that was off plays again
                if (a != b)   // a further note of the step: its velocity, length and feel
                {
                    auto more = p[static_cast<size_t> (a)];
                    more.note = note;
                    ui::steps::add (p, more);
                }
                focus_ = std::max (0, ui::steps::notesOf (p, step).second - a - 1);
            }
            changed (which());
            return;
        }
        if (entered)
        {
            dragNote_ = -1;
            for (int i = a; i < b; ++i)
                if (dragNote_ < 0 || std::abs (p[static_cast<size_t> (i)].note - note) < std::abs (p[static_cast<size_t> (dragNote_)].note - note))
                    dragNote_ = i;
            if (dragNote_ < 0 && down)
            {
                remember (kDragKey);
                dragNote_ = ui::steps::add (p, { step, note });
                changed (which());
            }
            if (dragNote_ >= 0)
                focus_ = dragNote_ - a;
        }
        if (dragNote_ >= 0 && p[static_cast<size_t> (dragNote_)].note != note)
        {
            remember (kDragKey);
            p[static_cast<size_t> (dragNote_)].note = note;
            changed (which());
        }
    }

    // ---- the running steps
    void follow (const synthyboy::LiveValues* live) noexcept
    {
        const int step = live != nullptr && config_.on ? live->seqStep : -1, count = live != nullptr && config_.on ? live->seqCount : -1;
        numHeld_ = live != nullptr ? std::clamp (live->numSeqHeld, 0, synthyboy::seq::kMaxHeld) : 0;
        for (int i = 0; i < numHeld_; ++i)
            held_[i].key = live->seqHeld[i];
        if (count < 0 || count < liveCount_ || count / kPageSteps != liveCount_ / kPageSteps)
            played_.fill (-1);
        liveStep_ = step;
        liveCount_ = count;
        if (count >= 0)
            played_[static_cast<size_t> (count % kPageSteps)] = step;
        chordLen_ = numHeld_ > 0 ? synthyboy::seq::buildChord (config_, held_.data(), numHeld_, chord_.data()) : 0;
    }

    // ---- drawing
    static float columnX (float i) noexcept { return ui::arplayout::columnX (i); }
    void drawColumns (ui::Pen& pen, const ui::Rect& r) const
    {
        const auto& T = ui::theme::L();
        for (int i = 0; i <= kPageSteps; ++i)
        {
            const float x = columnX (static_cast<float> (i));
            pen.line (x, static_cast<float> (r.y), x, static_cast<float> (r.bottom()), T.hair, pen.c (i % 4 == 0 ? T.keyline : T.grid, 255));
        }
    }
    void drawRow (ui::Pen& pen, const ui::Rect& r, int y, const char* label, bool strong = false) const
    {
        const auto& T = ui::theme::L();
        pen.line (static_cast<float> (r.x), static_cast<float> (y), static_cast<float> (r.right()), static_cast<float> (y), T.hair, pen.c (strong ? T.keyline : T.grid, 255));
        const ui::Rect w = window();
        pen.textRight ({ w.x + 2, y - 10, r.x - w.x - 8, 20 }, label, T.fSmall, pen.c (ink (T.textDim)), T.fMin, T.faceSmall);
    }
    /** A note bar in the signal gradient, the playing one in the text colour. */
    void drawBar (ui::Pen& pen, float x0, float x1, float y0, float y1, bool playing, int alpha) const
    {
        const auto& T = ui::theme::L();
        const float right = static_cast<float> (ui::arplayout::kColumnX + ui::arplayout::kColumnsW);
        const ui::Rect bar { static_cast<int> (x0), static_cast<int> (y0), static_cast<int> (std::max (4.0f, std::min (x1, right) - x0)), std::max (2, static_cast<int> (y1 - y0)) };
        if (! playing)
            pen.paintX (static_cast<float> (ui::arplayout::kColumnX), right, T.flow, alpha);
        pen.rrect (bar, T.rChip, pen.c (ink (T.text, alpha)));
        pen.paintOff();
    }
    void drawPlayhead (gpu::SceneBuilder& sb, ui::Pen& pen, const ui::Rect& r, float column) const
    {
        const auto& T = ui::theme::L();
        const int x = static_cast<int> (columnX (column));
        const ui::Cell cell (sb, { x - 2, r.y, 6, r.h });
        pen.rect (x, r.y, x + 2, r.bottom(), pen.c (ink (T.text)));
    }

    void drawArp (gpu::SceneBuilder& sb, ui::Pen& pen) const
    {
        const auto& T = ui::theme::L();
        const ui::Rect r = plot(), w = window();
        const auto keyOf = [&] (int place, int shift) { return std::clamp (chord_[static_cast<size_t> (place)].key + shift + config_.transpose, 0, 127); };
        bool used[128] = {};
        for (int i = 0; i < chordLen_; ++i)
            for (int pass = 0; pass <= std::clamp (config_.range, 0, 8); ++pass)
                used[keyOf (i, pass * config_.shift)] = true;
        int rows[128], n = 0;
        for (int key = 0; key < 128; ++key)
            if (used[key])
                rows[n++] = key;
        const auto yOf = [&] (int key)
        {
            const int row = static_cast<int> (std::lower_bound (rows, rows + n, key) - rows);
            return static_cast<float> (r.bottom()) - (static_cast<float> (row) + 0.5f) * static_cast<float> (r.h) / static_cast<float> (n);
        };
        {
            const ui::Cell cell (sb, w);
            drawColumns (pen, r);
            char name[16];
            const int every = n > 0 ? std::max (1, (n * 20 + r.h - 1) / r.h) : 1;   // a label is 20 px high
            for (int i = 0; i < n; i += every)
            {
                ui::scurve::keyName (rows[i], name, sizeof name);
                drawRow (pen, r, static_cast<int> (yOf (rows[i])), name);
            }
            const ui::Rect line { r.x, w.y + 4, r.w, 22 };
            if (n == 0)
                pen.textCentered (r, "HOLD KEYS TO SEE THE NEXT STEPS", T.fLabel, pen.c (ink (T.textDim)), T.fMin, T.faceLabel);
            else
            {
                char held[256] = "HELD";
                size_t at = 4;
                for (int i = 0; i < numHeld_ && at + 8 < sizeof held; ++i)
                {
                    ui::scurve::keyName (held_[static_cast<size_t> (i)].key, name, sizeof name);
                    at += static_cast<size_t> (std::snprintf (held + at, sizeof held - at, "  %s", name));
                }
                pen.textLeft (line, held, T.fSmall, pen.c (ink (T.textDim)), T.fMin, T.faceSmall);
            }
        }
        if (n == 0)
            return;
        const int first = std::max (0, liveCount_) / kPageSteps * kPageSteps, now = liveCount_ >= 0 ? liveCount_ - first : -1;
        const bool random = synthyboy::seq::randomMode (config_.mode);
        const float half = std::min (9.0f, 0.4f * static_cast<float> (r.h) / static_cast<float> (n));
        {
            const ui::Cell cell (sb, w);
            if (random)   // chance draws the next note: every note of the chord may come
                for (int i = 0; i < n; ++i)
                    pen.rect (r.x, static_cast<int> (yOf (rows[i]) - half), r.right(), static_cast<int> (yOf (rows[i]) + half), pen.c (ink (T.keylineHi, 26)));
            for (int i = 0; i < kPageSteps; ++i)
            {
                const int place = random ? played_[static_cast<size_t> (i)] : synthyboy::seq::orderAt (config_.mode, first + i, chordLen_);
                if (place < 0 || place >= chordLen_)
                    continue;
                const float x = static_cast<float> (config_.stepTime (first + i) - first), y = yOf (keyOf (place, synthyboy::seq::shiftAt (config_, first + i, chordLen_)));
                drawBar (pen, columnX (x) + 2.0f, columnX (x + config_.gate * 0.01f), y - half, y + half, i == now, 255);
            }
        }
        if (now >= 0)
            drawPlayhead (sb, pen, r, static_cast<float> (config_.stepTime (first + now) - first));
    }

    void drawGrid (gpu::SceneBuilder& sb, ui::Pen& pen) const
    {
        namespace n = nativeui::seqeditor;
        const auto& T = ui::theme::L();
        const ui::Rect r = plot();
        const ui::Cell cell (sb, window());
        const int x = static_cast<int> (columnX (static_cast<float> (selected_ - firstStep())));
        pen.rect (x, r.y, x + static_cast<int> (ui::arplayout::kColumnW), r.bottom(), pen.c (ink (T.keylineHi, 51)));
        if (shownSteps() < kPageSteps)
            pen.rect (static_cast<int> (columnX (static_cast<float> (shownSteps()))), r.y, r.right(), r.bottom(), pen.c (ink (T.track, 90)));
        drawColumns (pen, r);
        char text[16];
        if (lane_ != n::kLaneNote)
        {
            for (int i = 0; i < 3; ++i)
            {
                const int y = r.bottom() - (r.h - kHeadroom) * i / 2;
                std::snprintf (text, sizeof text, lane_ == n::kLaneVelocity ? "%d" : "%d%%", lane_ == n::kLaneVelocity ? (i == 0 ? 1 : i == 1 ? 64 : 127) : lengthTop_ * 50 * i);
                drawRow (pen, r, i == 0 ? y - 8 : y, text);
            }
            return;
        }
        if (seq())
        {
            for (const int k : { wide_, wide_ == 12 ? 7 : wide_ / 2, 0, wide_ == 12 ? -7 : -wide_ / 2, -wide_ })
            {
                std::snprintf (text, sizeof text, k != 0 ? "%+d" : "KEY", k);
                drawRow (pen, r, noteY (k), text, k == 0);
            }
            return;
        }
        drawRow (pen, r, noteY (synthyboy::kStepAllKeys), "ALL");
        for (int i = base_; i < base_ + kRows; ++i)
        {
            if (chordLen_ > 0)
                ui::scurve::keyName (std::clamp (synthyboy::seq::chordKey (config_, chord_.data(), chordLen_, i), 0, 127), text, sizeof text);
            else
                std::snprintf (text, sizeof text, "%d", i < 0 ? i : i + 1);
            drawRow (pen, r, noteY (synthyboy::seq::chordNote (i)), text);
        }
    }

    void drawSteps (gpu::SceneBuilder& sb, ui::Pen& pen) const
    {
        namespace n = nativeui::seqeditor;
        const auto& T = ui::theme::L();
        const ui::Rect r = plot();
        const Pattern& p = pattern();
        const int first = firstStep(), last = first + shownSteps();
        {
            const ui::Cell cell (sb, window());
            if (p.empty())
                pen.textCentered (r, seq() ? "TOUCH A COLUMN TO SET A NOTE" : "TOUCH A CELL TO SET A NOTE", T.fLabel, pen.c (ink (T.textDim)), T.fMin, T.faceLabel);
            int captioned = -1;
            for (int i = ui::steps::notesOf (p, first).first; i < static_cast<int> (p.size()) && p[static_cast<size_t> (i)].step < last; ++i)
            {
                const auto& note = p[static_cast<size_t> (i)];
                const int column = note.step - first;
                const bool playing = note.on && note.step == liveStep_, chosen = note.step == selected_, caption = captioned != note.step;
                const float x = columnX (static_cast<float> (column));
                const int alpha = note.on ? 255 : 70;
                const uint32_t captionInk = pen.c (ink (chosen ? T.text : T.textDim));
                char text[16];
                if (lane_ == n::kLaneNote)
                {
                    if (hidden (note.note))
                        continue;
                    const bool fixed = ! seq() && note.note >= synthyboy::kStepFixedKey;
                    const int y = fixed ? r.y + 9 : noteY (note.note);
                    drawBar (pen, x + 2.0f, x + ui::arplayout::kColumnW * note.length * config_.gate * 0.01f, static_cast<float> (y - 8), static_cast<float> (y + 8), playing, alpha);
                    if (fixed)
                        ui::scurve::keyName (note.note - synthyboy::kStepFixedKey, text, sizeof text);
                    else if (seq())
                        std::snprintf (text, sizeof text, note.note != 0 ? "%+d" : "%d", note.note);
                    else
                        continue;
                    pen.textLeft ({ static_cast<int> (x) + 6, y - 28 < r.y - 6 ? y + 9 : y - 28, static_cast<int> (ui::arplayout::kColumnW) - 6, 18 }, text, T.fSmall, captionInk, T.fMin, T.faceSmall);
                }
                else if (caption)
                {
                    const float part = lane_ == n::kLaneVelocity ? note.velocity : note.length / static_cast<float> (lengthTop_);
                    const float top = static_cast<float> (r.bottom()) - std::clamp (part, 0.0f, 1.0f) * static_cast<float> (r.h - kHeadroom);
                    drawBar (pen, x + 8.0f, x + ui::arplayout::kColumnW - 8.0f, top, static_cast<float> (r.bottom()), playing, alpha);
                    std::snprintf (text, sizeof text, lane_ == n::kLaneVelocity ? "%ld" : "%ld%%", std::lround (lane_ == n::kLaneVelocity ? note.velocity * 127.0f : note.length * 100.0f));
                    pen.textCentered ({ static_cast<int> (x), static_cast<int> (top) - 20, static_cast<int> (ui::arplayout::kColumnW), 18 }, text, T.fSmall, captionInk, T.fMin, T.faceSmall);
                }
                captioned = note.step;
            }
        }
        if (liveStep_ >= first && liveStep_ < last)
            drawPlayhead (sb, pen, r, static_cast<float> (liveStep_ - first));
    }

    /** The numbers on the native step buttons and the line under the one that plays. */
    void drawButtons (gpu::SceneBuilder& sb, ui::Pen& pen) const
    {
        const auto& T = ui::theme::L();
        const Pattern& p = pattern();
        const ui::Rect a = at (ui::arplayout::stepButton (0)), z = at (ui::arplayout::stepButton (kPageSteps - 1));
        const ui::Cell cell (sb, { a.x, a.y, z.right() - a.x, a.h + 6 });
        for (int i = 0; i < kPageSteps; ++i)
        {
            const ui::Rect r = at (ui::arplayout::stepButton (i));
            const int step = firstStep() + i;
            if (step >= config_.steps)
            {
                pen.rect (r, pen.c (ink (ui::theme::kNativeCanvas, 200)));   // no step here: the button is veiled
                continue;
            }
            char text[16];
            std::snprintf (text, sizeof text, "%d", step + 1);
            pen.textCentered (r, text, T.fItem, pen.c (ui::steps::plays (p, step) ? ink (T.onBright) : ink (T.text, config_.on ? 255 : 90)), T.fMin, T.faceItem);
            if (step == liveStep_)
                pen.rect (r.x, r.bottom() + 2, r.right(), r.bottom() + 6, pen.c (ink (T.text)));
        }
    }
    void drawMessage (gpu::SceneBuilder& sb, ui::Pen& pen) const
    {
        if (message_.empty())
            return;
        const auto& T = ui::theme::L();
        const ui::Rect w = window();
        const int width = std::min (w.w - 80, static_cast<int> (ui::Pen::textWidth (message_.c_str(), T.fLabel, T.faceLabel)) + 40);
        const ui::Rect box { w.x + (w.w - width) / 2, w.y + 12, width, 36 };
        const ui::Cell cell (sb, box);
        pen.block (box, true);
        pen.textCentered (box.inset (6), message_.c_str(), T.fLabel, pen.c (ink (T.text)), T.fMin, T.faceLabel);
    }

    // ---- the Q-Links: TIME and, by the tab, NOTES or STEP; the two halves of FEEL; the two halves of SETUP
    int groupTarget (int group, int slot) const noexcept
    {
        if (slot < 0 || slot > 3)
            return -1;
        namespace n = nativeui::seqeditor;
        const auto knob = [this] (int field) { return field >= 0 && state().allows (field) ? QRouter::encode (QRouter::seqKnob (n::knobOf (field)), QRouter::kVirtual) : -1; };
        if (setup_)
        {
            static constexpr int kSetupTargets[2][4] { { kBeatRetrig, kWrap, kFoldKey, -1 }, { kVelTime, kVelTarget, -1, -1 } };
            const int p = kSetupTargets[group][slot];
            return p < 0 ? -1 : params_[p];
        }
        if (config_.stepped() && tab_ == 2)
        {
            static constexpr int kFeel[2][4] { { n::kOffset, n::kChance, n::kRandom, -1 }, { n::kStep, n::kStrum, n::kStrumRandom, -1 } };
            return knob (kFeel[group][slot]);
        }
        if (group == 0)
            return params_[slot == 0 ? (config_.timing == synthyboy::seq::kHz ? kRate : kDivision) : slot == 1 ? kGate : slot == 2 ? kGlobalSwing : kChance];
        if (config_.stepped() && tab_ == 1)
            return knob (slot);
        static constexpr int kArpNotes[] { kRange, kShift, kTranspose, kLowKey }, kPatternNotes[] { kSteps, kShift, kTranspose, kLowKey }, kSeqNotes[] { kSteps, kTranspose, kLowKey, kHighKey };
        return params_[(seq() ? kSeqNotes : config_.stepped() ? kPatternNotes : kArpNotes)[slot]];
    }
    void publishQGroup (IInstanceView& inst)
    {
        qSlots_.beginIgnored();
        qSlots_.ignore (inst, nativeui::ignored::ArpStart, config_.timing == synthyboy::seq::kHz && ! config_.retrig);   // a rate in Hz has no beat to start on
        namespace g = nativeui::ignored;
        const bool hz = config_.timing == synthyboy::seq::kHz, pattern = ! seq() && config_.stepped();
        const auto s = state();
        // Off the key a new key starts only what counts from it: the ramp and the order of the notes.
        qSlots_.ignore (inst, g::ArpRetrig, ! hz && config_.start != synthyboy::seq::kStartKey && ! config_.velRamp
            && (config_.stepped() || (config_.start == synthyboy::seq::kStartSong && config_.beatRetrig <= 0.0 && ! synthyboy::seq::randomMode (config_.mode))));
        qSlots_.ignore (inst, g::ArpBeatRetrig, hz, params_[kBeatRetrig]);
        qSlots_.ignore (inst, g::ArpChord, ! pattern);
        qSlots_.ignore (inst, g::ArpFold, ! pattern);
        qSlots_.ignore (inst, g::ArpFoldKey, ! pattern || ! config_.fold, params_[kFoldKey]);
        qSlots_.ignore (inst, g::ArpShift, ! seq() && ! pattern && config_.range == 0 && ! masterrules::modulated ([&inst] (int p) { return inst.param (p); }, params_[kRange]), params_[kShift]);   // no repeat to shift
        qSlots_.ignore (inst, g::ArpWrap, ! pattern || config_.shift == 0, params_[kWrap]);
        qSlots_.ignore (inst, g::ArpVelTime, ! config_.velRamp, params_[kVelTime]);
        qSlots_.ignore (inst, g::ArpVelTarget, ! config_.velRamp, params_[kVelTarget]);
        qSlots_.ignore (inst, g::ArpSwingDivision, inst.param (params_[kGlobalSwing]) == 50.0f, params_[kSwingDivision]);
        qSlots_.ignore (inst, g::ArpNote, ! s.hasNote);
        qSlots_.ignore (inst, g::ArpStrum, ! s.hasNote || seq());
        qSlots_.ignore (inst, g::ArpStrumRandom, ! s.hasNote || seq() || s.strum == 0.0f);
        qSlots_.publish (inst, config_.on ? 2 : 0, [this] (int k, int* t)
        {
            for (int s = 0; s < 4; ++s)
                t[s] = groupTarget (k, s);
        });
    }

    struct Undo { Pattern patterns[2]; int steps; };

    int params_[kParams] {};
    const int scaleParam_ = uibind::indexOfKey ("master.scale.type");
    synthyboy::seq::Config config_ {};
    const void* owner_ = nullptr;
    uint64_t preset_ = 0;
    std::shared_ptr<const synthyboy::StateContent> content_;
    Pattern patterns_[2];
    std::vector<Undo> undo_;
    int lastUndo_ = -1;
    unsigned dirty_ = 0, pendingFinal_ = 0;   // bit 0 arpeggiator, bit 1 step sequencer

    int selected_ = 0, focus_ = 0, lane_ = 0, activeGroup_ = 0;
    int base_ = 0, wide_ = 12, lengthTop_ = 2;   // the first chord place of the pattern window; the ends of the NOTE (semitones) and LENGTH (steps) lanes
    int tab_ = 0;   // 0 NOTES, 1 STEP, 2 FEEL
    bool setup_ = false, gesture_ = false, clearing_ = false;
    int dragNote_ = -1;

    uint64_t clipTicket_ = 0, previewTicket_ = 0;
    bool clipWrites_ = false;
    int appendNotes_ = 0;
    std::string message_;

    int liveStep_ = -1, liveCount_ = -1, numHeld_ = 0, chordLen_ = 0;
    std::array<int, kPageSteps> played_ {};   // the chord places that played in the shown steps (the random modes)
    std::array<synthyboy::seq::Held, synthyboy::seq::kMaxHeld> held_ {};
    std::array<synthyboy::seq::Held, synthyboy::seq::kMaxChord> chord_ {};

    int revision_ = 0;
    uint32_t signature_ = 0;
    bool drawn_ = false;
    QSlots qSlots_;
};

}} // namespace synthyboy_mpc::overlay
