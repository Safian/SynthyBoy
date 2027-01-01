// SynthyBoy - engine: the FilterSettings of a filter from the values of its parameter group (original code).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// The one place that turns the parameters of a filter (filter 1 / 2 or the FX filter) into FilterSettings: Voice::tick, the display's
// FilterResponse (core/src/filter_response.cpp) and FilterModule::configure (core/engine/fx/fx_modules.cpp) all share it.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#include "filter_unit.h"
#include "filter_span.h"
#include "param_index.h"

namespace synthyboy
{
namespace synth
{
/** Key at which the cutoff with key tracking equals the cutoff knob (one octave per octave above it at 100 %; measured). */
inline constexpr float kKeyTrackOriginKey = 32.0f;

/** The bottom of the level knob is silence. */
inline constexpr float kFilterLevelOffDb = -119.0f;
inline float filterLevelGain (float db) noexcept { return db > kFilterLevelOffDb ? dbToGain (db) : 0.0f; }

/** Everything about a filter that follows from its model and style alone. */
struct FilterKind
{
    int type = -1;                    // the FilterType, -1 = one of the eight models of classic_filters.h
    bool is (filters::FilterType t) const noexcept { return type == static_cast<int> (t); }
};

inline FilterKind filterKindOf (int model, int style) noexcept
{
    FilterKind k;
    if (model < filters::kFirstExtraModel)
        return k;
    k.type = filters::extraFilterTypeOf (model, style);
    return k;
}

/** The last results of the exp2 calls of fillFilterSettings () with the bit patterns of their arguments (a voice keeps one per filter): the key track, the voice control cutoff and the pan
    shift are the same period after period while the patch and the note stay, so the calls are made again only when an argument changed. An argument of exactly +-0 gives exp2 (+-0) = 1
    without a call. Each result is the function of its argument alone (the same libm in the same mode), so a hit returns the bits a call would. */
struct FilterSetupMemo
{
    uint32_t ktKey = 0, vcKey = 0, panKey = 0;   // +0.0f: the arguments the results below belong to (exp2 (0) = 1)
    float kt = 1.0f, vcCut = 1.0f, panMinus = 1.0f, panPlus = 1.0f;
};

namespace detail
{
/** semitonesToRatio (st) with the result kept under the bit pattern of st. */
inline float memoRatio (float st, uint32_t& key, float& value) noexcept
{
    uint32_t bits;
    std::memcpy (&bits, &st, sizeof bits);
    if ((bits << 1) == 0u) // +-0: exp2 (+-0 * 1/12) = 1
        return 1.0f;
    if (bits != key)
    {
        value = semitonesToRatio (st);
        key = bits;
    }
    return value;
}
} // namespace detail

/** Populates every field of `s` shared by the voice filters and the FX filter (all fields except `mix`, `noSmoothing` and `scalarOnly`). P (index) is the value
    of a parameter in its plain unit for the left lane, PR (index) for the right lane (they differ only where a modulation slot has the stereo flag); cleanMode is the
    (unmodulated) clean mode switch, noteSemis the key of the note with its glide (key tracking is relative to kKeyTrackOriginKey), vcCutSemis the cutoff offset of the
    voice control, fast the quality tier low flag; memo (null: every call is made) keeps the results of the exp2 calls of the voice between the periods. */
template <class GetL, class GetR>
inline void fillFilterBase (FilterSettings& s, const FilterIdx& fi, GetL&& P, GetR&& PR, bool cleanMode, float noteSemis, float vcCutSemis, bool fast, FilterSetupMemo* memo = nullptr) noexcept
{
    s.fast = fast;
    s.model = static_cast<int> (P (fi.model) + 0.5f);
    s.style = static_cast<int> (P (fi.style) + 0.5f);
    // the cutoff follows the note from the origin key
    const float ktArg = (noteSemis - kKeyTrackOriginKey) * P (fi.keytrack) * 0.01f;
    const float pan = fi.pan >= 0 ? P (fi.pan) * 0.01f : 0.0f;
    const float panShift = pan * pan * pan * (32.0f / 12.0f);   // the Stereo control is cubic and spans 32 semitones on each side
    float kt, vcCut, panMinus, panPlus;
    if (memo != nullptr)
    {
        kt = detail::memoRatio (ktArg, memo->ktKey, memo->kt);
        vcCut = detail::memoRatio (vcCutSemis, memo->vcKey, memo->vcCut);
        uint32_t panBits;
        std::memcpy (&panBits, &panShift, sizeof panBits);
        if ((panBits << 1) == 0u) // exp2 (-0) = exp2 (+0) = 1
            panMinus = panPlus = 1.0f;
        else
        {
            if (panBits != memo->panKey)
            {
                memo->panMinus = std::exp2 (-panShift);
                memo->panPlus = std::exp2 (panShift);
                memo->panKey = panBits;
            }
            panMinus = memo->panMinus;
            panPlus = memo->panPlus;
        }
    }
    else
    {
        kt = (ktArg == 0.0f) ? 1.0f : semitonesToRatio (ktArg);
        vcCut = (vcCutSemis == 0.0f) ? 1.0f : semitonesToRatio (vcCutSemis);
        panMinus = (panShift == 0.0f) ? 1.0f : std::exp2 (-panShift);
        panPlus = (panShift == 0.0f) ? 1.0f : std::exp2 (panShift);
    }
    s.cutoffHz = P (fi.cutoff) * kt * vcCut * panMinus;
    s.cutoffHzR = PR (fi.cutoff) * kt * vcCut * panPlus;
    s.clean = cleanMode;
    s.resonance = P (fi.resonance) * 0.01f;
    s.driveKnob = P (fi.drive) * 0.01f;
    s.driveDb = 0.2f * P (fi.drive);   // the eight classic models: 100 % = 20 dB
    s.combOffset = P (fi.combOffset);
    s.formantX = P (fi.formantX) * 0.01f;
    s.formantY = P (fi.formantY) * 0.01f;
    s.formantRes = P (fi.formantRes) * 0.01f;
    s.formantSpread = P (fi.formantSpread) * 0.01f;
    s.formantTranspose = P (fi.formantTranspose);
    s.blend = P (fi.blend) * 0.01f;
    s.var = P (fi.var) * 0.01f;
}

/** Fills `s` from the parameters of voice filter group `fi` (including `mix`). */
template <class GetL, class GetR>
inline void fillFilterSettings (FilterSettings& s, const FilterIdx& fi, GetL&& P, GetR&& PR, bool cleanMode, float noteSemis, float vcCutSemis, bool fast, FilterSetupMemo* memo = nullptr) noexcept
{
    fillFilterBase (s, fi, P, PR, cleanMode, noteSemis, vcCutSemis, fast, memo);
    s.mix = P (fi.mix) * 0.01f;
}
} // namespace synth
} // namespace synthyboy
