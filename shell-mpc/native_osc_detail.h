// SynthyBoy - the native cells of the detail pages of an oscillator.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "native_fx_cells.h"
#include "synthyboy/tuning.h"


namespace synthyboy_mpc::nativeui::oscdetail
{
/** The pages follow the order of ui::oscdetail::Page (ui/osc_detail_layout.h): the frame of a page is kFirstPage + page - 1. */
constexpr int kPages = 11;
enum Frame { Hidden, Root, RootSmall, kFirstPage, LastFrame = RootSmall + kPages };
/** Value: a parameter. Choice: a parameter whose list the host opens. Action: a button. Gate: a presence flag of a group of the page. Snap .. SnapHardware: the parts of the transpose snap mask. */
enum Kind { Empty, Value, Choice, Action, Gate, Snap, SnapRoot, SnapScale, SnapHardware, LastKind = SnapHardware };
constexpr int kCells = 32;
constexpr int kBack = kCells, kLoad = kBack + 1;   // the fields after the cells: BACK and LOAD
constexpr int kRootLoad = kLoad + 1, kBindings = kRootLoad + 1;
// The handles: the view, the values, the states, the two navigation handles (back, load). The numbers after them are reserved on the host list.
constexpr int kView = 0, kValue = 1, kKind = kValue + kCells;
constexpr int kNavigation = kKind + kCells, kHandles = kNavigation + 2;
static_assert (kHandles == kOscDetailHandles);
/** What a cell looks like on the page. A dimmed cell has a readout and no target. */
enum CellState { Absent, Live, Dimmed, kLastState = Dimmed };
constexpr int state (const FxCell& cell) noexcept { return cell.target >= 0 ? Live : cell.source >= 0 ? Dimmed : Absent; }

namespace snap
{
enum Scale { Off = 0, Major = 1, NaturalMinor = 2, MajorPentatonic = 3, MinorPentatonic = 4, Custom = 5, kScales = 6 };
constexpr const char* kScaleNames[kScales] = { "Off", "Major", "Natural minor", "Major pentatonic", "Minor pentatonic", "Custom" };
constexpr const char* kRootNames[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
constexpr uint16_t kPresetMasks[] {
    0, synthyboy::tuning::kScalePitchMasks[1], synthyboy::tuning::kScalePitchMasks[2],
    synthyboy::tuning::kScalePitchMasks[10], synthyboy::tuning::kScalePitchMasks[11]
};

constexpr uint16_t rotateMask (uint16_t mask, int root) noexcept
{
    const int r = ((root % 12) + 12) % 12;
    return static_cast<uint16_t> (((mask << r) | (mask >> (12 - r))) & 0xfffu);
}

constexpr Scale matchScale (uint16_t bits, int& rootOut) noexcept
{
    const uint16_t m = bits & 0xfffu;
    if (m == 0)
        return Off;
    for (int pass = 0; pass < 13; ++pass)
    {
        const int r = pass == 0 ? (((rootOut % 12) + 12) % 12) : (pass - 1);
        for (int s = 1; s <= 4; ++s)
            if (rotateMask (kPresetMasks[s], r) == m)
            {
                rootOut = r;
                return static_cast<Scale> (s);
            }
    }
    return Custom;
}
}

/** The MIDI thread accumulates pitch-class parity, and Setup consumes it as one edit.
    Session changes invalidate in-flight MIDI events before they can affect another oscillator. */
class SnapInput
{
    static_assert (std::atomic<uint64_t>::is_always_lock_free, "MIDI note capture requires a lock-free session");

public:
    using Ticket = uint64_t;

    void bind (int target) noexcept
    {
        auto state = state_.load (std::memory_order_relaxed);
        while (targetOf (state) != target
               && ! state_.compare_exchange_weak (state, nextSession (state, target, false))) {}
    }

    bool armed (int target) const noexcept
    {
        const auto state = state_.load (std::memory_order_relaxed);
        return (state & kArmed) != 0 && targetOf (state) == target;
    }

    void arm (int target, bool on) noexcept
    {
        auto state = state_.load (std::memory_order_relaxed);
        while (target >= 0 && targetOf (state) == target && ((state & kArmed) != 0) != on
               && ! state_.compare_exchange_weak (state, nextSession (state, target, on))) {}
    }

    Ticket ticket() const noexcept
    {
        const auto state = state_.load (std::memory_order_relaxed);
        return (state & kArmed) != 0 ? state & ~kNotes : 0;
    }

    void noteOn (Ticket ticket, int note) noexcept
    {
        if (ticket == 0)
            return;
        auto state = state_.load (std::memory_order_relaxed);
        const uint64_t bit = uint64_t { 1 } << (note % 12);
        while ((state & ~kNotes) == ticket
               && ! state_.compare_exchange_weak (state, state ^ bit)) {}
    }

    uint16_t take (int target) noexcept
    {
        auto state = state_.load (std::memory_order_relaxed);
        while (targetOf (state) == target && (state & kNotes) != 0)
            if (state_.compare_exchange_weak (state, state & ~kNotes))
                return static_cast<uint16_t> (state & kNotes);
        return 0;
    }

private:
    static constexpr uint64_t kNotes = 0xfff, kArmed = 1u << 12;
    static constexpr int kTargetShift = 13, kEpochShift = 32;
    static constexpr int targetOf (uint64_t state) noexcept
    {
        return static_cast<int> (static_cast<uint32_t> (state) >> kTargetShift) - 1;
    }
    static constexpr uint64_t nextSession (uint64_t state, int target, bool on) noexcept
    {
        const auto epoch = ((state >> kEpochShift) + 1) << kEpochShift;
        return epoch | (static_cast<uint64_t> (target + 1) << kTargetShift) | (on ? kArmed : 0);
    }
    std::atomic<uint64_t> state_ { 0 };
};

struct State
{
    Frame frame = Hidden;
    int source = 0, page = 0, type = 0;
    int snapRoot = 0;   // the root of the snap scale (0 .. 11), also while its list is dimmed
    uint64_t preset = 0;
    std::array<FxCell, kBindings> fields {};
    std::array<const char*, kBindings> labels {};
    std::array<int, kBindings> readout {};   // NativeCellBank stores a display-only source as parameter + 1, with no target or kind.
};

class Bank : public NativeCellBank<kBindings>
{
public:
    void suspend() noexcept
    {
        suspended_.store (true, std::memory_order_release);
        renewInputRevisions();
    }

    void publish (const State& next, bool interactive = true) noexcept
    {
        if (! interactive)
            suspended_.store (true, std::memory_order_release);
        if (suspended_.load (std::memory_order_relaxed))
            renewInputRevisions();
        if (source_ != next.source || page_ != next.page || type_ != next.type || preset_ != next.preset)
            invalidate();
        source_ = next.source;
        page_ = next.page;
        type_ = next.type;
        preset_ = next.preset;
        snapRoot_.store (std::clamp (next.snapRoot, 0, 11), std::memory_order_release);
        for (int i = 0; i < kBindings; ++i)
            names_[i].store (next.labels[i], std::memory_order_release);
        NativeCellBank<kBindings>::publish (next.frame, next.fields.data(), true, next.readout.data());
        announcedPreset_.store (next.preset, std::memory_order_release);
        suspended_.store (! interactive, std::memory_order_release);
    }

    bool suspended() const noexcept { return suspended_.load (std::memory_order_acquire); }
    int snapRoot() const noexcept { return snapRoot_.load (std::memory_order_acquire); }

    const char* name (int i) const noexcept
    {
        return i >= 0 && i < kBindings ? names_[i].load (std::memory_order_acquire) : nullptr;
    }

    void post (Snapshot link, float value, uint64_t preset) noexcept
    {
        if (suspended_.load (std::memory_order_acquire))
            return;
        if (announcedPreset_.load (std::memory_order_acquire) == preset)
            NativeCellBank<kBindings>::post (link, value);
    }

    bool take (const State& expected, int field, float& value) noexcept
    {
        if (suspended_.load (std::memory_order_relaxed) || field < 0 || field >= kBindings)
            return false;
        const bool match = source_ == expected.source && page_ == expected.page && type_ == expected.type && preset_ == expected.preset;
        return NativeCellBank<kBindings>::take (field, match ? expected.fields[field] : FxCell {}, value);
    }

private:
    std::atomic<bool> suspended_ { true };
    int source_ = 0, page_ = 0, type_ = 0;
    uint64_t preset_ = 0;
    std::atomic<uint64_t> announcedPreset_ { 0 };
    std::atomic<int> snapRoot_ { 0 };
    std::array<std::atomic<const char*>, kBindings> names_ {};
};
}
