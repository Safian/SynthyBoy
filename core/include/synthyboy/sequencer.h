// SynthyBoy - core: the laws of the arpeggiator and the step sequencer, shared by the engine and the ARP / SEQ page.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "content_state.h"
#include "notes.h"

namespace synthyboy
{
struct ParamValues;

namespace seq
{
constexpr double kBeatRetrigs[] = { 0.0, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 3.5, 4.0 };   // beats of seq.beat_retrig

enum Engine { kArp = 0, kSeq = 1 };
enum Motion { kForward = 0, kReverse = 1, kPingPong = 2, kRandom = 3 };
using notes::kStraight;
using notes::kDotted;
using notes::kTriplet;
/** Key: the steps count from the first key. Song: they sit on the grid of the song and have its numbers. Grid: they sit on that grid too (on a beat clock that runs on while the host stands still); a pattern
    has the numbers of the song, the other modes play their first step with the key and count from there. */
enum Start { kStartKey = 0, kStartSong = 1, kStartGrid = 2 };

constexpr int kNumDivisions = 10;   // 2 bars, 1 bar, 1/2 .. 1/256
constexpr int kNumNotes = 3 * kNumDivisions;   // seq.rate_beat: every division straight, dotted and triplet, from the longest to the shortest
/** The place of a division with its feel in seq.rate_beat. */
constexpr int noteOf (int division, int feel) noexcept { return notes::noteOf (division, feel, kNumDivisions); }
constexpr int feelOf (int note) noexcept { return notes::feelOf (note, kNumDivisions); }
constexpr int divisionOf (int note) noexcept { return notes::divisionOf (note, kNumDivisions); }
constexpr int kMaxHeld = 64;        // keys under the hand
constexpr int kMaxChord = kMaxHeld;

/** The settings (parameters seq.*) in plain values. */
struct Config
{
    bool on = false, hold = false, sync = true;
    int engine = kArp, mode = 0, motion = kForward, start = kStartKey, note = noteOf (5, kStraight);
    float rateHz = 8.0f, gate = 100.0f, chance = 100.0f;
    int range = 0, shift = 12, transpose = 0, keyLow = 0, keyHigh = 127, steps = 16;
    bool retrig = false, chordSteps = false, fold = false, velRamp = false, velRetrig = false;
    double beatRetrig = 0.0;        // > 0: a pattern starts again on every multiple of this many beats
    int wrap = 24, foldKey = 60;
    float velSeconds = 1.0f, velTarget = 1.0f;

    bool stepped() const noexcept { return engine == kSeq || mode == static_cast<int> (ContentArpMode::pattern); }
    bool inZone (int key) const noexcept { return key >= std::min (keyLow, keyHigh) && key <= std::max (keyLow, keyHigh); }
    bool songGrid() const noexcept { return sync && (start != kStartKey || cycleSteps() > 0.0); }
    /** The first step plays with its key and the count starts there, the others follow on the grid. */
    bool countsFromKey() const noexcept { return start == kStartKey ? cycleSteps() <= 0.0 : start == kStartGrid && ! stepped(); }
    /** Length of one step in quarter notes (not without the sync). */
    double stepBeats() const noexcept
    {
        const double beats = 4.0 * std::exp2 (1 - divisionOf (note));
        return feelOf (note) == kDotted ? beats * 1.5 : feelOf (note) == kTriplet ? beats * (2.0 / 3.0) : beats;
    }
    double stepSeconds (double bpm) const noexcept
    {
        return ! sync ? 1.0 / std::max (0.1, static_cast<double> (rateHz)) : stepBeats() * 60.0 / std::max (20.0, bpm);
    }
    /** The steps between two beat retriggers, 0 = none. A pattern with them that starts with its key sits on the grid from the first retrigger on. */
    double cycleSteps() const noexcept { return beatRetrig > 0.0 && stepped() && sync ? beatRetrig / stepBeats() : 0.0; }
    /** The beat retrigger starts the count again with step k: how many quarter notes before the step its beat lies, below 0 when it does not. It is the first step of a cycle of a pattern, and in the
        other modes the first one at or after a multiple of the beats. */
    double restartedAgo (int64_t k) const noexcept
    {
        if (beatRetrig <= 0.0 || ! sync)
            return -1.0;
        if (stepped())
            return inCycle (k) == 0 ? 0.0 : -1.0;
        const double at = stepTime (k) * stepBeats() / beatRetrig, last = std::floor (at + 1.0e-6);
        return k > 0 && stepTime (k - 1) * stepBeats() / beatRetrig + 1.0e-6 >= last ? -1.0 : std::max (0.0, (at - last) * beatRetrig);
    }
    static int64_t stepsOfCycle (double cycle) noexcept { return std::max<int64_t> (1, static_cast<int64_t> (std::ceil (cycle - 1.0e-6))); }
    /** The number of step k inside its cycle. */
    int64_t inCycle (int64_t k) const noexcept { const double cycle = cycleSteps(); return cycle > 0.0 ? k % stepsOfCycle (cycle) : k; }
    /** When step k starts, in steps. The last step of a cycle is cut by the next cycle. */
    double stepTime (int64_t k) const noexcept
    {
        const double cycle = cycleSteps();
        const int64_t n = cycle > 0.0 ? stepsOfCycle (cycle) : 1, i = cycle > 0.0 ? k % n : k;
        return (cycle > 0.0 ? static_cast<double> (k / n) * cycle : 0.0) + static_cast<double> (i);
    }
    /** The first step at or after `at` (in steps from the start of the song). */
    int64_t firstStep (double at) const noexcept
    {
        const double cycle = cycleSteps();
        int64_t k = std::max<int64_t> (0, static_cast<int64_t> (std::floor (at)));
        if (cycle > 0.0)
        {
            const int64_t n = stepsOfCycle (cycle), c = std::max<int64_t> (0, static_cast<int64_t> (std::floor (at / cycle)));
            k = c * n + std::clamp<int64_t> (static_cast<int64_t> (std::floor (at - static_cast<double> (c) * cycle)), 0, n - 1);
        }
        while (stepTime (k) < at)
            ++k;
        return k;
    }
};

/** The parameters of the table that a modulation can move, in the order of Modulation. */
constexpr int kNumModulated = 10;
const int* modulatedParams() noexcept;

/** The settings from the table values `plain` (indexed like paramTable()). `modulation`: what the matrix adds to each of modulatedParams(), in the units of
    their destination laws (mod_matrix.h); nullptr = none. */
Config configOf (const float* plain, const float* modulation = nullptr) noexcept;

struct Held
{
    int key = 0, channel = 0;
    float velocity = 0.0f;
    bool down = true;               // false: kept by HOLD after the key was released
};

/** The notes the arpeggiator walks through: the held keys, sorted or in the order they were played. The fold of a pattern first moves every key by octaves into the octave above foldKey. Returns the count. */
inline int buildChord (const Config& c, const Held* held, int nHeld, Held* chord) noexcept
{
    const bool pattern = c.mode == static_cast<int> (ContentArpMode::pattern);
    const int n = std::clamp (nHeld, 0, kMaxHeld);
    std::copy_n (held, n, chord);
    if (pattern && c.fold)
        for (int i = 0; i < n; ++i)
            chord[i].key += 12 * static_cast<int> (std::ceil ((c.foldKey - chord[i].key) / 12.0));
    if (c.mode != static_cast<int> (ContentArpMode::played))
        for (int i = 1; i < n; ++i)   // a stable insertion sort: no allocation, at most 64 keys
        {
            const Held h = chord[i];
            int j = i;
            for (; j > 0 && chord[j - 1].key > h.key; --j)
                chord[j] = chord[j - 1];
            chord[j] = h;
        }
    if (c.mode == static_cast<int> (ContentArpMode::down))
        std::reverse (chord, chord + n);
    return n;
}

/** The steps of one pass over `n` keys; up + down plays its end keys once. */
inline int passLength (int mode, int n) noexcept
{
    return mode == static_cast<int> (ContentArpMode::upDown) ? std::max (1, 2 * n - 2) : std::max (1, n);
}

/** Semitones the pass of the count `k` is moved by: SHIFT further with every pass, RANGE times, then from the start again. Every pass keeps the direction of the mode. */
inline int shiftAt (const Config& c, int64_t k, int n) noexcept
{
    return static_cast<int> (k / passLength (c.mode, n) % (std::clamp (c.range, 0, 8) + 1)) * c.shift;
}

/** The place in the chord of `n` notes at the count `k` for the modes without chance (up, down, up + down, as played). */
inline int orderAt (int mode, int64_t k, int n) noexcept
{
    if (n <= 1)
        return 0;
    if (mode != static_cast<int> (ContentArpMode::upDown))
        return static_cast<int> (k % n);
    const int period = 2 * n - 2, pos = static_cast<int> (k % period);
    return pos < n ? pos : period - pos;
}

inline bool randomMode (int mode) noexcept
{
    return mode >= static_cast<int> (ContentArpMode::randNoDup) && mode <= static_cast<int> (ContentArpMode::randDrift);
}

/** The step of a pattern of `steps` steps at the count `k`; the motion RANDOM is drawn by the caller. */
inline int patternStep (int motion, int64_t k, int steps) noexcept
{
    const int n = std::max (1, steps);
    if (motion == kPingPong)
        return orderAt (static_cast<int> (ContentArpMode::upDown), k, n);
    const int pos = static_cast<int> (k % n);
    return motion == kReverse ? n - 1 - pos : pos;
}

/** The number of a pattern note in the chord, 0 = the lowest key: the notes below kStepAllKeys count down from -1. */
inline int chordIndex (int note) noexcept { return note < kStepAllKeys ? note + 1 : note; }
inline int chordNote (int index) noexcept { return index < 0 ? index - 1 : index; }

/** The key of the arpeggiator pattern at `index` over a chord of n keys. Past the ends of the chord it starts again, moved by SHIFT with every wrap; the wraps count up to WRAP and begin again at 0 (0: no
    move). A folded chord has no upper count. `up` keys above it plays the further keys of the step action Chord; those past the top of the chord move by SHIFT. */
inline int chordKey (const Config& c, const Held* chord, int n, int index, int up = 0) noexcept
{
    if (n <= 0)
        return 0;
    const int wraps = index >= 0 ? index / n : -((n - 1 - index) / n), at = index - wraps * n + up;
    const int moved = c.wrap <= 0 ? 0 : c.fold ? wraps : wraps % (c.wrap + 1);
    return chord[at % n].key + (moved + at / n) * c.shift + c.transpose;
}
/** The held key that chordKey plays, for its velocity and channel. */
inline int chordPlace (int n, int index, int up = 0) noexcept { return n > 0 ? ((index % n + n) + up) % n : 0; }
} // namespace seq

/** An arpeggiator of an imported preset (StateContent::arp) becomes the parameters seq.* and the pattern StateContent::arpSteps; the import record is cleared.
    False: there was none. The loader of a state calls it, so the engine knows one arpeggiator only. */
bool adoptImportedArp (StateContent& content, ParamValues& values);
} // namespace synthyboy
