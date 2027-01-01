// SynthyBoy - core: the note values of every tempo-synced rate and time, straight, dotted and triplet in one row from the longest to the shortest.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>

namespace synthyboy::notes
{
enum Feel { kStraight = 0, kDotted = 1, kTriplet = 2 };

/** The place of a division (0 = the longest of `divisions`, each half as long as the one before) with its feel in a row of 3 * divisions notes. */
constexpr int noteOf (int division, int feel, int divisions) noexcept
{
    const int d = std::clamp (division, 0, divisions - 1);
    return feel == kDotted ? std::max (0, 3 * d - 1) : feel == kTriplet ? std::min (3 * divisions - 1, 3 * d + 3) : 3 * d + 1;
}
constexpr int feelOf (int note, int divisions) noexcept { return note <= 0 ? kDotted : note >= 3 * divisions - 1 || note % 3 == 0 ? kTriplet : note % 3 == 1 ? kStraight : kDotted; }
constexpr int divisionOf (int note, int divisions) noexcept
{
    return note <= 0 ? 0 : note >= 3 * divisions - 1 ? divisions - 1 : note % 3 == 0 ? note / 3 - 1 : (note + 1) / 3;
}

// The row of the LFOs, the effects and the grains (rows::kNotes of core/src/param_rows.h has the names): 0 = Freeze, then 32 bars .. 1/512. A parameter shows a window of it.
constexpr int kDivisions = 15;
constexpr int kCount = 1 + 3 * kDivisions;
enum Division { k32Bars, k16Bars, k8Bars, k4Bars, k2Bars, kBar, kHalf, kQuarter, kEighth, kSixteenth, k32nd, k64th, k128th, k256th, k512th };

constexpr int at (int division, int feel = kStraight) noexcept { return 1 + noteOf (division, feel, kDivisions); }
/** The straight division of the note (kDivisions of an index above 0) and its feel. */
constexpr int division (int note) noexcept { return divisionOf (note - 1, kDivisions); }
constexpr int feel (int note) noexcept { return feelOf (note - 1, kDivisions); }

/** The windows of the parameters: the first note and the number of notes. */
struct Window { int first, count; };
constexpr Window kLfo { 0, at (k64th, kTriplet) + 1 };
constexpr Window kFxRate { 0, at (kSixteenth, kTriplet) + 1 };
constexpr Window kFxTime { at (k4Bars, kDotted), at (k64th, kTriplet) + 1 - at (k4Bars, kDotted) };
constexpr Window kGrain { 1, kCount - 1 };

/** The length of a note in quarter notes, 0 = Freeze. */
template <typename T>
constexpr T beats (int note) noexcept
{
    if (note <= 0)
        return T (0);
    const int d = division (note), f = feel (note);
    const T straight = d <= 7 ? T (1 << (7 - d)) : T (1) / T (1 << (d - 7));
    return f == kDotted ? straight * T (1.5) : f == kTriplet ? straight * (T (2) / T (3)) : straight;
}
/** Cycles per quarter note, 0 = Freeze. */
template <typename T>
constexpr T perBeat (int note) noexcept
{
    if (note <= 0)
        return T (0);
    const int d = division (note), f = feel (note);
    const T straight = d <= 7 ? T (1) / T (1 << (7 - d)) : T (1 << (d - 7));
    return f == kDotted ? straight * (T (1) / T (1.5)) : f == kTriplet ? straight * T (1.5) : straight;
}
static_assert (beats<float> (at (kQuarter)) == 1.0f && beats<float> (at (kEighth, kDotted)) == 0.75f && perBeat<float> (at (kEighth, kTriplet)) == 3.0f);
}
