// SynthyBoy - engine: where the unison voices of an oscillator sit (pitch offset, side, stack interval), the one law of the oscillators and of the unison display.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../dsp/util.h"
#include "classic_unison_law.h"

namespace synthyboy
{
namespace synth
{
namespace unison
{
/** The offset (semitones) of the outermost voice from Unison Detune and Range (both as their parameters): the spread of the voices rises a little faster than the number. */
inline float detuneSemis (float detunePercent, float range) noexcept
{
    const float detune = std::pow (clamp01 (detunePercent * 0.01f), 1.25f);
    return detune * std::max (range, 0.0f);
}

/** The stereo width 0 .. 1 from Unison Stereo Spread and the master Stereo Spread (percent). */
inline float stereoWidth (float spreadPercent, float masterPercent) noexcept { return clamp01 (spreadPercent * 0.01f) * clamp01 (masterPercent * 0.01f); }

/** The step of a voice in the stack: 0 for the centre voice or the inner pair, then the number of the pair. With an even number of voices the voice tuned down is one step ahead of its partner (m-1255). */
inline int stackStep (int pair, int voices, bool flat) noexcept { return pair == 0 ? 0 : pair + ((voices & 1) == 0 && flat ? 1 : 0); }

/** The interval (semitones) of the step `step` (stackStep) of the stack style, `repeat` = the index of Stack Repeat. */
inline float stackSemis (int style, int step, int repeat) noexcept
{
    static constexpr float kPower[8] = { 0.0f, 7.0f, 12.0f, 19.0f, 24.0f, 0.0f, 7.0f, 12.0f };
    static constexpr float kHarm3[3] = { 0.0f, 12.0f, 19.019550008653876f };
    static constexpr float kHarm8[8] = { 0.0f, 12.0f, 19.019550008653876f, 24.0f, 27.863137138648348f, 31.019550008653876f, 33.68825906469125f, 36.0f };
    static constexpr float kOdd8[8] = { 0.0f, 19.019550008653876f, 27.863137138648348f, 33.68825906469125f, 38.03910001730775f, 41.51317942364757f, 44.405276617693105f, 46.88268714730222f };
    const int i = step;
    switch (style)
    {
        case 1: return i == 0 ? -12.0f : 0.0f;                     // Center Drop 12
        case 2: return i == 0 ? -24.0f : 0.0f;                     // Center Drop 24
        case 3: return 12.0f * static_cast<float> ((repeat >= 0 ? (i % (repeat + 2)) : (i % 2)));   // Octaves (n = repeat + 1 octaves)
        case 4: return kHarm3[i % 3];                                                               // Octave + Twelfth: the harmonics 1, 2, 3
        case 5: return 12.0f * static_cast<float> (i % (std::max (repeat, 0) + 1)) + (i % 4 == 2 ? 7.0f : 0.0f); // Power Chord: the octaves of n = repeat + 1, a fifth on every fourth step (m-1255)
        case 6: return kPower[i % 8];                              // Power Chord x2: 1 1.4983 2 2.9966 4
        case 7: { static const float m[4] = { 0.0f, 4.0f, 7.0f, 12.0f }; return m[i % 4]; }      // Major
        case 8: { static const float m[4] = { 0.0f, 3.0f, 7.0f, 12.0f }; return m[i % 4]; }      // Minor
        case 9: return kHarm8[i % 8];                                                            // Harmonic series
        case 10: return kOdd8[i % 8];                                                            // Odd harmonics
        default: return 0.0f;
    }
}

/** Wavetable: the place `tt` (0 .. 1 from the centre outwards) of a voice pair bent by the Unison Mode (Linear, Super, Exp, Inv; m-1257). Random: `draw`, a number 0 .. 1 of the voice. */
inline float modeShape (float tt, int mode, float draw) noexcept
{
    switch (mode)
    {
        case 1: return std::tan (tt) * 0.64209262f; // tan (tt) / tan (1)
        case 2: return tt * tt;
        case 3: return std::sin (1.57079633f * tt);
        case 4: return draw;
        default: return tt;
    }
}

/** The draws of the Random mode: every voice of a note has its own. */
inline void randomDraws (uint32_t seed, float* draw, int count) noexcept
{
    Rng r;
    r.seed (seed);
    for (int i = 0; i < count; ++i) draw[i] = r.uni();
}

/** Wavetable and Sub: true where the voice of pair `pair` that goes to the left channel is the flat one. The left voice of the outermost pair is the sharp one, inwards the sides alternate (m-1256). */
inline bool leftIsFlat (int pair, int voices) noexcept { return (((voices + 1) / 2 - 1 - pair) & 1) != 0; }

/** The place of a voice of a pair in the order of rising pitch, 0 = the lowest of all voices. */
inline int pitchRank (int pair, int voices, bool flat) noexcept { return flat ? (voices + 1) / 2 - 1 - pair : voices / 2 + pair; }
/** The share of the unison spread of the table position that a voice gets, by its place in the order of rising pitch: 0, -1/2, +1/4, -1/4, +1/8, -1/8, +1/16 .. (m-1264). */
inline float frameShare (int rank) noexcept
{
    if (rank <= 0)
        return 0.0f;
    const float size = 1.0f / static_cast<float> (2 << (rank / 2));
    return (rank & 1) != 0 ? -size : size;
}
/** The same for the amount of a warp: 0, -1/2, +1/2, -1/4, +1/4, -1/8, +1/8 .. (m-1264). */
inline float warpShare (int rank) noexcept { return (rank & 1) != 0 ? frameShare (rank) : 2.0f * frameShare (rank); }

/** The voices of a note in the order left to right: `shape` = the share of the detune (sharp is positive), `stack` = the semitones of the stack. The library oscillators and the display read the
    law here; the wavetable makes the same places pair by pair (m-1256, m-1258). */
inline void placeLanes (int voices, float curve, int mode, int style, int repeat, const float* draw, float* shape, float* stack) noexcept
{
    const bool odd = (voices & 1) != 0;
    const int half = voices / 2;
    for (int u = 0; u < voices; ++u)
    {
        if (odd && u == half)
        {
            shape[u] = 0.0f;
            stack[u] = stackSemis (style, 0, repeat);
            continue;
        }
        const bool left = u < half;
        const int pair = left ? half - 1 - u + (odd ? 1 : 0) : u - half;
        const bool flat = leftIsFlat (pair, voices) == left;
        const float place = static_cast<float> (2 * pair + (odd ? 0 : 1)) / static_cast<float> (std::max (1, voices - 1));
        const float size = powerShape (modeShape (place, mode, draw[2 * pair + (left ? 0 : 1)]), curve);
        shape[u] = flat ? -size : size;
        stack[u] = stackSemis (style, stackStep (pair, voices, flat), repeat);
    }
}

/** The classic law: how far the side voices stand from the centre at the width 0 .. 1 (the difference of their two channel gains over the sum, 0 .. 1). */
inline float sideBalance (float width) noexcept
{
    using namespace classicunison;
    const float w = clamp01 (width);
    const float own = interp (kOwn, kSpreadAt, 7, w), other = interp (kOther, kSpreadAt, 7, w);
    return (own - other) / (own + other);
}
} // namespace unison
} // namespace synth
} // namespace synthyboy
