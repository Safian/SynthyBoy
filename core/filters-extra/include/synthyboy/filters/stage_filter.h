// SynthyBoy - core/filters-extra: the filters built from state variable, one pole and ladder stages at the double rate (stereo).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// One loop serves the Normal types, the Multi SVF types and the Multi Morph types:
//  - the filter runs at twice the sample rate, and every stage makes two steps per sample of that rate: the first on the mean of the last two inputs, the second on the
//    input; its output is the mean of the two steps (the double stepped state variable filter of the music-dsp archive, docs/dsp-knowledge/sources.md);
//  - the drive is a gain of (1 + d)^4 with a cubic saturation in front of the first stage, at the double rate; the loops themselves are linear.
// The laws (cutoff, damping, output gain, morph weights) are in docs/dsp-knowledge/filters.md.
#pragma once

#include "synthyboy/filters/filter_types.h"

namespace synthyboy::filters
{
/** The cutoff knob: kStageCutoffMinHz * 2 ^ (kStageCutoffOctaves * knob). */
inline constexpr float kStageCutoffMinHz = 8.1758f, kStageCutoffMaxHz = 22094.6f;

/** The input of the saturation stage per unit of signal: the cubic reaches its limit at 1 / kStageDriveKnee. */
inline constexpr float kStageDriveKnee = 0.2f;
/** The growth of the damping of a state variable stage with the square of its band pass signal (measured at the resonance 80 .. 100 %, the same at every cutoff). */
inline constexpr float kStageBandDamping = 0.0455f;
inline constexpr float kStageCleanScale = 0.0631f;   // the clean mode: 24 dB of headroom in front of the saturation
/** The gain of the Drive knob (0 .. 1): 1 .. 16. */
inline constexpr float stageDriveGain (float drive) noexcept
{
    const float d = 1.0f + (drive < 0.0f ? 0.0f : (drive > 1.0f ? 1.0f : drive));
    return d * d * d * d;
}

struct StageFilterParams
{
    float cutoffHz[2] = { 1000.0f, 1000.0f };   // left, right
    float resonance = 0.0f, var = 0.0f, drive = 0.0f, mix = 1.0f;   // 0 .. 1; mix: the wet part, the rest is the signal after the drive
    bool clean = false;                         // the saturation starts 24 dB later
    float x = 0.0f, y = 0.0f;                   // the pad of the PZ SVF, 0 .. 1
};

class StageFilter
{
public:
    /** The types this class makes. */
    static bool covers (int type) noexcept;

    void prepare (double sampleRate, bool doubleRate = true) noexcept;   // doubleRate: the voice filters; the filter effect runs at the rate of the host
    void reset() noexcept;
    /** The targets; the coefficients reach them in a straight line over `rampSamples` samples (0: at once). A change of the type clears the loops. */
    void set (int type, const StageFilterParams& p, int rampSamples) noexcept;
    /** Ends a running ramp. */
    void snap() noexcept;
    /** Filters a stereo block (in place is allowed). cutL / cutR: the cutoff of every sample in Hz instead of the one of set (); null = as set. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL = nullptr, const float* cutR = nullptr) noexcept;
    /** The same with plain floats (tests: the NEON form is compared to it). */
    void processReference (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL = nullptr, const float* cutR = nullptr) noexcept;

private:
    enum Coef { cDrive, cG1, cK1, cL1, cB1, cH1, cG2, cK2, cL2, cB2, cH2, cOut, cDry, cG3, cG4, cInv, cN1, cCount };
    struct Lanes { float v[2] = {}; };
    struct HalfBand { Lanes up0[3], up1[2], down0[3], down1[2], previousOdd; };
    struct State { Lanes x1, l1, b1, x2, l2, b2, ladder[5]; };

    template <class V> void run (const float*, const float*, float*, float*, int, const float*, const float*) noexcept;
    template <class V, int Shape> void loop (const float*, const float*, float*, float*, int, const float*, const float*) noexcept;
    float stepOf (float hz, bool ladder) const noexcept;
    void followCutoff (float hz, float feedback, float* c) const noexcept;

    Lanes cur_[cCount], target_[cCount], inc_[cCount];
    State st_;
    HalfBand hb_;
    int type_ = -1, shape_ = 0, tap_ = 1, left_ = 0;
    StageFilterParams set_;   // the arguments of the last set ()
    bool followed_ = false;   // the last block read its cutoff per sample: the coefficients are not those of set_
    float feedback_ = 0.0f, resonance_ = 0.0f, lowRatio_ = 1.0f, highRatio_ = 1.0f;
    bool secondFollowsCutoff_ = false, doubled_ = true;
    float stepScale_ = 0.0f;   // pi / the step rate
};

/** A signal through the step to the double rate and back with nothing in between: a branch that sums with a filter that runs at the double rate goes through this, so the two keep
    their phase relation. In place is allowed. */
class RoundTrip
{
public:
    void reset() noexcept { *this = RoundTrip {}; }
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept;

private:
    float up0_[3][2] = {}, up1_[2][2] = {}, down0_[3][2] = {}, down1_[2][2] = {}, previousOdd_[2] = {};
};
} // namespace synthyboy::filters
