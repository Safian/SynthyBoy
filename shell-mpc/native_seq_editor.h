// SynthyBoy - native host controls of the ARP / SEQ page that are no engine parameters: the step editor, its pages and the MORE list.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "choice_list_slots.h"
#include "native_fx_cells.h"
#include "synthyboy/content_state.h"
#include "synthyboy/sequencer.h"

#include <array>
#include <iterator>

namespace synthyboy_mpc::nativeui::seqeditor
{
/** The writable handles; between kButton's last one and kOffset stand the read-only ones (kView .. kStepCountText). */
enum Field
{
    kStep, kNote, kVelocity, kLength,
    kLane, kTab, kPrevious, kNext, kMore, kButton,
    kCount = kButton + kButtons,
    kOffset = kExtra, kChance, kRandom, kStrum, kStrumRandom, kSetup
};
/** The dials, in the order of the virtual Q-Link targets QRouter::seqKnob(). All but STEP belong to the notes of the selected step. */
constexpr int kKnobs[] { kStep, kNote, kVelocity, kLength, kOffset, kChance, kRandom, kStrum, kStrumRandom };
constexpr const char* kKnobNames[] { "STEP", "NOTE", "VELOCITY", "LENGTH", "OFFSET", "CHANCE", "RANDOM", "STRUM", "STRUM RND" };
constexpr int kNumKnobs = static_cast<int> (std::size (kKnobs));
static_assert (std::size (kKnobNames) == std::size (kKnobs));
/** The dial of a handle, -1: another control. */
constexpr int knobOf (int field) noexcept { return field >= kStep && field <= kLength ? field : field >= kOffset && field <= kStrumRandom ? field - kOffset + kLength + 1 : -1; }
constexpr bool isReadout (int handle) noexcept { return handle >= kView && handle <= kStepCountText; }
constexpr bool isFeel (int field) noexcept { return field >= kOffset && field <= kStrumRandom; }
/** What the page shows (kView, exact steps 0 .. kViewLast). The order makes one range of what a control shows in: the windows, the group TIME, the tabs NOTES, STEP and FEEL. */
enum View { kHidden, kArpSetup, kArp, kPatternNotes, kSeqNotes, kSeqStep, kPatternStep, kSeqFeel, kPatternFeel, kPatternSetup, kSeqSetup, kViewCount };
static_assert (kViewLast == kViewCount && kValues == 0 && kView == kValues + kCount && kHandles == kSetup + 1);
static_assert (choicelist::kSlotTable[choicelist::kSlots - 4].offset == kSeqEditor + kMore, "the fourth slot from the end lists MORE");
enum Lane { kLaneNote, kLaneVelocity, kLaneLength, kLanes };
/** The rows of MORE. The value of a row is command / kCommands. */
enum Command { kNoCommand, kClear, kCopyPage, kRandomNotes, kClipToSeq, kSeqToClip, kUndoEdit, kConfirmAppend, kCancelAppend, kCommands };

constexpr int kPages = synthyboy::kMaxSequencerSteps / kButtons;
constexpr int kSemitones = 127;        // the widest NOTE of the step sequencer (content_state.h)
constexpr int kPlaces = synthyboy::seq::kMaxHeld;   // the places over and under the lowest key that the NOTE of the arpeggiator reaches
constexpr int kLengthPercent = 1600;   // what the dial reaches; an imported pattern may hold longer notes

struct State
{
    uint64_t preset = 0;
    View view = kHidden;
    bool enabled = false;
    bool hasNote = false;            // the selected step holds a note: VELOCITY and LENGTH have something to change
    int step = 0, steps = 16, lane = kLaneNote;
    int note = 0;                    // ContentStepNote::note of the selected step
    float velocity = 0.5f, length = 1.0f;
    float offset = 0.0f, chance = 1.0f, random = 0.0f, strum = 0.0f, strumRandom = 0.0f;
    uint32_t buttons = 0;            // bit i: step i of the shown page plays
    uint32_t commands = 0;           // bit c: MORE offers command c
    int appendNotes = 0;             // the size of the append that waits for a confirmation

    bool seq() const noexcept { return isSeq (view); }
    static constexpr bool isSeq (View v) noexcept { return v == kSeqNotes || v == kSeqStep || v == kSeqFeel || v == kSeqSetup; }
    bool stepped() const noexcept { return view >= kPatternNotes; }
    bool setup() const noexcept { return view == kArpSetup || view == kPatternSetup || view == kSeqSetup; }
    /** 0 NOTES, 1 STEP, 2 FEEL. */
    int tab() const noexcept { return view == kSeqStep || view == kPatternStep ? 1 : view == kSeqFeel || view == kPatternFeel ? 2 : 0; }
    int page() const noexcept { return step / kButtons; }
    int pages() const noexcept { return (steps + kButtons - 1) / kButtons; }
    bool allows (int field) const noexcept
    {
        if (view == kHidden || ! enabled)
            return false;
        if (field == kMore)
            return commands != 0;
        if (field == kSetup)
            return true;
        if (! stepped() || isReadout (field))
            return false;
        if (isFeel (field))
            return tab() == 2 && hasNote && (field < kStrum || ! seq());   // the step sequencer plays its notes together
        if (field >= kButton)
            return page() * kButtons + field - kButton < steps;
        if (field == kPrevious)
            return page() > 0;
        if (field == kNext)
            return page() + 1 < pages();
        if (field == kStep)
            return tab() != 0;
        return field > kLength || (tab() == 1 && (field == kNote || hasNote));
    }
    /** The binding names what a write changes, so a queued write never reaches another step or page. */
    FxCell cell (int field) const noexcept
    {
        if (! allows (field))
            return {};
        const int engine = seq() ? 1 : 0;
        const int source = field >= kButton && field < kCount ? engine * kPages + page()
                         : knobOf (field) > 0 ? engine * synthyboy::kMaxSequencerSteps + step : 0;
        return { field, source, kFxDial };
    }
};
static_assert (2 * synthyboy::kMaxSequencerSteps <= static_cast<int> (synthyboy::kMaxParams));

struct Range
{
    int min = 0, max = 1;
    float encode (double plain) const noexcept { return static_cast<float> (std::clamp ((plain - min) / (max - min), 0.0, 1.0)); }
    int decode (float value) const noexcept { return min + static_cast<int> (std::lround (value * static_cast<float> (max - min))); }
};
/** The plain values: STEP counts from 1, VELOCITY 1 .. 127, LENGTH in percent of one step's gate, OFFSET and STRUM in percent of a step (STRUM: from key to key, below 0 from the top), CHANCE, RANDOM (of the
    velocity) and STRUM RND in percent. NOTE: semitones, or the place in the held chord as ContentStepNote::note has it (0 the lowest key, -1 all keys, -2 the first place below the lowest key). */
constexpr Range rangeOf (int field, bool seq, int steps) noexcept
{
    switch (field)
    {
        case kStep: return { 1, steps > 2 ? steps : 2 };
        case kNote: return seq ? Range { -kSemitones, kSemitones } : Range { -kPlaces - 1, kPlaces - 1 };
        case kVelocity: return { 1, 127 };
        case kLength: return { 1, kLengthPercent };
        case kLane: return { 0, kLanes - 1 };
        case kTab: return { 0, 2 };
        case kOffset: case kChance: case kRandom: case kStrumRandom: return { 0, 100 };
        case kStrum: return { -kLengthPercent, kLengthPercent };
        default: return {};
    }
}

/** The overlay thread publishes and takes, the host threads read the values and post. */
class Bank : public PresetCellBank<kHandles>
{
public:
    struct Display
    {
        View view = kHidden;
        bool seq = false;
        int page = 0, pages = 1, steps = 16, note = 0;
    };

    void publish (const State& s) noexcept
    {
        std::array<FxCell, kHandles> cells {};
        for (int field = 0; field < kHandles; ++field)
        {
            values_[field].store (valueOf (s, field), std::memory_order_relaxed);
            cells[static_cast<size_t> (field)] = s.cell (field);
        }
        commands_.store (s.commands, std::memory_order_relaxed);
        appendNotes_.store (s.appendNotes, std::memory_order_relaxed);
        note_.store (s.note, std::memory_order_relaxed);
        display_.store (static_cast<uint32_t> (s.view) | static_cast<uint32_t> (s.page()) << 4 | static_cast<uint32_t> (s.steps) << 8, std::memory_order_release);
        publishPreset (s.preset, s.view == kHidden ? 0 : 1, cells.data());
    }
    Display display() const noexcept
    {
        const uint32_t bits = display_.load (std::memory_order_acquire);
        const auto view = static_cast<View> (bits & 15u);
        const int steps = std::max (1, static_cast<int> (bits >> 8));
        return { view, State::isSeq (view), static_cast<int> (bits >> 4 & 15u), (steps + kButtons - 1) / kButtons, steps, note_.load (std::memory_order_relaxed) };
    }
    uint32_t commands() const noexcept { return commands_.load (std::memory_order_relaxed); }
    int appendNotes() const noexcept { return appendNotes_.load (std::memory_order_relaxed); }
    float value (int field) const noexcept { return values_[field].load (std::memory_order_relaxed); }

    /** The value of a read-only handle (kView ..). */
    float readout (int handle) const noexcept
    {
        const Display d = display();
        switch (handle)
        {
            case kView: return static_cast<float> (d.view) / kViewLast;
            case kPreviousOn: return d.page > 0 ? 1.0f : 0.0f;
            case kNextOn: return d.page + 1 < d.pages ? 1.0f : 0.0f;
            // The host reads a text again when its value changes: the value carries everything the text shows.
            case kPageText: return static_cast<float> (d.page * synthyboy::kMaxSequencerSteps + d.steps) / static_cast<float> ((kPages + 1) * synthyboy::kMaxSequencerSteps);
            case kStepCountText: return static_cast<float> (d.steps) / synthyboy::kMaxSequencerSteps;
            default: return 0.0f;
        }
    }

private:
    static float valueOf (const State& s, int field) noexcept
    {
        if (field >= kButton && field < kCount)
            return (s.buttons >> (field - kButton) & 1u) != 0 ? 1.0f : 0.0f;
        const Range range = rangeOf (field, s.seq(), s.steps);
        switch (field)
        {
            case kStep: return range.encode (s.step + 1);
            case kNote: return range.encode (s.note);
            case kVelocity: return range.encode (std::lround (s.velocity * 127.0f));
            case kLength: return range.encode (std::lround (s.length * 100.0f));
            case kLane: return range.encode (s.lane);
            case kTab: return range.encode (s.tab());
            case kOffset: return range.encode (std::lround (s.offset * 100.0f));
            case kChance: return range.encode (std::lround (s.chance * 100.0f));
            case kRandom: return range.encode (std::lround (s.random * 100.0f));
            case kStrum: return range.encode (std::lround (s.strum * 100.0f));
            case kStrumRandom: return range.encode (std::lround (s.strumRandom * 100.0f));
            case kSetup: return s.setup() ? 1.0f : 0.0f;
            default: return 0.0f;
        }
    }

    std::atomic<uint32_t> display_ { 16u << 8 }, commands_ { 0 };
    std::atomic<int> appendNotes_ { 0 }, note_ { 0 };
    std::atomic<float> values_[kHandles] {};
};

/** The text of a value as the dial and the Q-Link show it. */
inline void formatValue (int field, const Bank& bank, char* out, size_t cap) noexcept
{
    const Bank::Display d = bank.display();
    const int plain = rangeOf (field, d.seq, d.steps).decode (bank.value (field));
    if (field == kNote && d.seq)
        std::snprintf (out, cap, plain != 0 ? "%+d" : "%d", plain);
    else if (field == kNote && d.note >= synthyboy::kStepFixedKey)
        std::snprintf (out, cap, "KEY %d", d.note - synthyboy::kStepFixedKey);
    else if (field == kNote)
        plain == synthyboy::kStepAllKeys ? std::snprintf (out, cap, "ALL") : std::snprintf (out, cap, "%d", synthyboy::seq::chordIndex (plain) + (plain >= 0 ? 1 : 0));
    else
        std::snprintf (out, cap, field == kStrum && plain != 0 ? "%+d%%" : field == kLength || isFeel (field) ? "%d%%" : "%d", plain);
}
/** The name of a row of MORE. */
inline void commandName (int command, const Bank& bank, char* out, size_t cap) noexcept
{
    const int first = bank.display().page * kButtons + 1;
    switch (command)
    {
        case kClear: std::snprintf (out, cap, "Clear pattern"); break;
        case kCopyPage: std::snprintf (out, cap, "Copy steps %d-%d to %d-%d", first, first + kButtons - 1, first + kButtons, first + 2 * kButtons - 1); break;
        case kRandomNotes: std::snprintf (out, cap, "Random notes in scale"); break;
        case kClipToSeq: std::snprintf (out, cap, "Selected MPC clip to SEQ"); break;
        case kSeqToClip: std::snprintf (out, cap, "SEQ to selected MPC clip"); break;
        case kUndoEdit: std::snprintf (out, cap, "Undo"); break;
        case kConfirmAppend: std::snprintf (out, cap, "Append %d notes to the clip", bank.appendNotes()); break;
        case kCancelAppend: std::snprintf (out, cap, "Do not append"); break;
        default: if (cap > 0) out[0] = '\0'; break;
    }
}
}
