// SynthyBoy - native control context for the Voice step sequence.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "native_fx_cells.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace synthyboy_mpc::nativeui::voice
{
enum Field { kRow, kStep, kValue, kCount };
static_assert (kCount == kVoiceSequenceCount);
constexpr int kRows = 6, kSteps = 8;
static_assert (kRows == kVoiceShownRows);
constexpr const char* kNames[kCount] { "Voice Row List", "Voice Step Select", "Voice Step Value" };
constexpr const char* kRowNames[kRows] { "PAN", "DETUNE", "CUTOFF", "ENV", "MOD 1", "MOD 2" };

// Shared by the overlay rows, the host proxy bindings and the automation map.
#define SB_VOICE_STEP_KEYS(N) { "voicectl.s" #N ".pan", "voicectl.s" #N ".detune", "voicectl.s" #N ".cutoff", "voicectl.s" #N ".env", "voicectl.s" #N ".mod1", "voicectl.s" #N ".mod2" }
constexpr const char* kStepKeys[kSteps][kRows] {
    SB_VOICE_STEP_KEYS (1), SB_VOICE_STEP_KEYS (2), SB_VOICE_STEP_KEYS (3), SB_VOICE_STEP_KEYS (4),
    SB_VOICE_STEP_KEYS (5), SB_VOICE_STEP_KEYS (6), SB_VOICE_STEP_KEYS (7), SB_VOICE_STEP_KEYS (8)
};
#undef SB_VOICE_STEP_KEYS
constexpr int kBindings = kCount + kRows;
constexpr int shownSlot (int offset) noexcept { return isVoiceShownOffset (offset) ? kCount + offset - kVoiceShownRow : -1; }

struct ViewState
{
    bool active = false;
    int row = 0, step = 0, target = -1;
    uint64_t preset = 0;

    FxCell cell (int field) const noexcept
    {
        if (! active)
            return {};
        switch (field)
        {
            case kRow: return { row, step, kFxDial };
            case kStep: return { step, row, kFxDial };
            case kValue: return { target, row * kSteps + step, kFxBipolar };
            default: return {};
        }
    }
};

/** One editor per plugin instance. A native write belongs to the reported
    binding, including its row, step and preset, until the overlay takes it. */
class Bank : public PresetCellBank<kBindings>
{
public:
    Bank() noexcept
    {
        for (int step = 0; step < kSteps; ++step)
            for (int row = 0; row < kRows; ++row)
            {
                const auto* info = synthyboy::findParamByKey (kStepKeys[step][row]);
                targets_[step][row] = static_cast<int16_t> (info ? info - synthyboy::paramTable() : -1);
            }
        display_.store ({targets_[0][0], 0, 0});
    }

    // The host can paint the new tab before the overlay recognises it. Retain
    // the selection for readout only. Writes still need a live, reported link.
    FxCell displayCell (int field) const noexcept
    {
        const auto selected = display_.load (std::memory_order_relaxed);
        return ViewState {true, selected.row, selected.step, selected.target}.cell (field);
    }

    // A selected cell's source packs the row and step, independent of engine table order.
    FxCell shown (int offset, FxCell selected, int* shownRow = nullptr) const noexcept
    {
        if (! isVoiceShownOffset (offset) || selected.source < 0 || selected.source >= kRows * kSteps || selected.target < 0)
            return {};
        const int row = selected.source / kSteps, step = selected.source % kSteps;
        if (targets_[step][row] != selected.target)
            return {};
        const int r = offset - kVoiceShownRow;
        if (shownRow) *shownRow = r;
        return { targets_[step][r], selected.source, kFxBipolar };
    }

    FxCell displayShown (int offset, int* row = nullptr) const noexcept
    {
        return shown (offset, displayCell (kValue), row);
    }

    void cancelEdits() noexcept { suspend(); }

    void publish (const ViewState& next) noexcept
    {
        if (next.active)
            display_.store ({static_cast<int16_t> (next.target), static_cast<uint8_t> (next.row),
                             static_cast<uint8_t> (next.step)}, std::memory_order_relaxed);
        FxCell cells[kBindings] { next.cell (kRow), next.cell (kStep), next.cell (kValue) };
        if (next.active)
            for (int field = kCount; field < kBindings; ++field)
                cells[field] = shown (kVoiceShownRow + field - kCount, cells[kValue]);
        publishPreset (next.preset, next.active ? 1 : 0, cells);
    }

    // Consume on the overlay after selection changes have been published. A delayed
    // write must still match both its original revision and the current preset.
    template <class Write>
    void takeShown (const ViewState& state, Write write) noexcept
    {
        if (! state.active || ! matches (state.preset)) return;
        for (int field = kCount; field < kBindings; ++field)
        {
            if (! hasPending (field)) continue;
            const auto cell = shown (kVoiceShownRow + field - kCount, state.cell (kValue));
            float value;
            if (takeForPreset (field, cell, value, state.preset))
                write (cell.target, value);
        }
    }

    bool take (const ViewState& expected, int field, float& value) noexcept
    {
        return takeForPreset (field, expected.cell (field), value, expected.preset);
    }

private:
    struct Selection { int16_t target; uint8_t row, step; };
    static_assert (synthyboy::kMaxParams <= INT16_MAX);
    std::atomic<Selection> display_ {};
    int16_t targets_[kSteps][kRows] {};   // immutable after construction
};
}
