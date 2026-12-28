// SynthyBoy - core/filters-extra: the Comb, Flange and Phase filters at the double rate (stereo).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// x = the input after the drive (stage_filter.h), s = +1 or -1 (the "-" styles), r = the resonance, v = what comes back from the loop:
//  - Comb, Flange, Flange Phase: a delay of one period of the cutoff (cubic interpolation), all-pass sections (Flange Phase), the branch filter and a 1 Hz high pass in the loop;
//  - Phase: 2, 4, 6 or 8 all-pass sections in the loop, the branch filter and the high pass behind it.
// The sum that enters the loop is clipped. The laws are in docs/dsp-knowledge/filters.md.
#pragma once

#include <cstddef>

#include "synthyboy/filters/filter_types.h"
#include "synthyboy/filters/stage_filter.h"

namespace synthyboy::filters
{
class LoopFilter
{
public:
    /** The types this class makes. */
    static bool covers (int type) noexcept;
    /** True for the types with a delay line. */
    static bool needsDelay (int type) noexcept;

    void prepare (double sampleRate, bool doubleRate = true) noexcept;   // doubleRate: the voice filters; the filter effect runs at the rate of the host
    /** The memory of the delay line (not owned; `floats` of it). Without it the types with a delay give their dry part. */
    void attach (float* memory, size_t floats) noexcept;
    void reset() noexcept;
    /** The targets; the coefficients reach them in a straight line over `rampSamples` samples (0: at once). A change of the type or variant clears the loop. */
    void set (int type, const FilterVariant& variant, const StageFilterParams& p, int rampSamples) noexcept;
    void snap() noexcept;
    /** Filters a stereo block (in place is allowed). cutL / cutR: the cutoff of every sample in Hz instead of the one of set (); null = as set. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL = nullptr, const float* cutR = nullptr) noexcept;
    void processReference (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL = nullptr, const float* cutR = nullptr) noexcept;

private:
    enum Coef { cDrive, cDry, cIn, cBack, cWet, cAllpass, cLow, cHigh, cDelay, cCount };
    struct Lanes { float v[2] = {}; };
    struct HalfBand { Lanes up0[3], up1[2], down0[3], down1[2], previousOdd; };
    struct State { Lanes back, waiting, x, x2, low, high, dcIn, dcOut, allpass[9]; };

    template <class V, bool Phase> void loop (const float*, const float*, float*, float*, int, const float*, const float*) noexcept;
    void frequencyCoefs (float hz, float* c) const noexcept;

    Lanes cur_[cCount], target_[cCount], inc_[cCount];
    State st_;
    HalfBand hb_;
    float* line_ = nullptr;
    int frames_ = 0, write_ = 0, filled_ = 0;
    int type_ = -1, sections_ = 0, left_ = 0;
    FilterVariant variant_;
    bool delay_ = false, low_ = false, high_ = false, doubled_ = true;
    float rate_ = 96000.0f, lowRatio_ = 1.0f, highRatio_ = 1.0f, dcA_ = 1.0f, dcB_ = 1.0f;
};
} // namespace synthyboy::filters
