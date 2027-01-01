// SynthyBoy - core/filters-extra: the Combs, Allpasses, Reverb, Comb 2, Diffusor, PZ SVF, Formant, Ring Mod, Sample Hold, Dist.Comb, French LP, Scream and K35 filters at the double rate (stereo).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// x = the input after the drive (stage_filter.h):
//  - Combs: eight parallel feedback combs with a damping filter in every loop (Var); Reverb: four all-pass sections behind them;
//  - Allpasses: the four all-pass sections alone, a high pass and a damping filter (Var) in every one;
//  - Comb 2: one feedback comb, heard after a second delay of its own (Var);
//  - Diffusor: 1 to 64 (Var) equal all-pass sections of the second order;
//  - PZ SVF: the drawn sections in series (pole_zero.h), none = the input as it is. Its saturation follows the sections and its dry part is the input before the drive;
//  - Formant I / II / III: five / three / four band passes side by side at the formants of a vowel (cutoff) and a voice (Var; III: a factor of all the frequencies);
//  - Ring Mod: the input times a sine at the cutoff that builds up from the start of the note (a self-starting oscillator); x2: times a second one
//    as well, Var sets it 128 semitones below to 128 above the first;
//  - Dist.Comb 1: an all-pass comb inside a second one of the same delay (Var), Dist.Comb 2: two all-pass combs in series; Drive amplifies, a hard limit and a loop of one tick
//    around the whole follow, then a low or band pass at the cutoff. Resonance is the coefficient of the all passes;
//  - French LP: a 12 dB low pass in a second loop: its output comes back late, without the lows and the top (Var: how much), and Drive amplifies it with the input;
//  - Scream: a loop of one tick with two all passes at the note of Var, a hard limit and a high pass; Drive amplifies its input and what comes back, from about 45 % on it oscillates.
//    A low or band pass at the cutoff follows. Its input is the signal without the drive;
//  - K35: two one pole low passes in a loop whose way back is a high pass (a Sallen-Key filter); a soft limit holds its output. Var goes from the low to the high pass;
//  - SampHold: the input held at twice the cutoff, in steps that grow with the resonance; SampHold-: the input minus that.
// The delays follow the period of the cutoff. The laws are in docs/dsp-knowledge/filters.md.
#pragma once

#include <cstddef>

#include "synthyboy/filters/filter_types.h"
#include "synthyboy/filters/pole_zero.h"
#include "synthyboy/filters/stage_filter.h"

namespace synthyboy::filters
{
class SpaceFilter
{
public:
    /** The types this class makes. */
    static bool covers (int type) noexcept;
    /** True for the types with delay lines. */
    static bool needsDelay (int type) noexcept;
    /** The floats every type has enough of, down to the lowest cutoff. */
    static constexpr size_t kMemoryFloats = 2 * 80000;

    void prepare (double sampleRate, bool doubleRate = true) noexcept;   // doubleRate: the voice filters; the filter effect runs at the rate of the host
    /** The effect only: its Ring Mod carrier stands still on silence, and runs for this many samples of the next block whatever the input (the units behind it still sound). */
    void setAwake (int samples) noexcept { awake_ = samples; }
    /** The memory of the delay lines (not owned; `floats` of it). With less than kMemoryFloats the delays stop growing at a cutoff above the lowest one; without any the types with a
        delay give their input. */
    void attach (float* memory, size_t floats) noexcept;
    void reset() noexcept;
    /** The targets; the coefficients reach them in a straight line over `rampSamples` samples (0: at once). A change of the type clears the state. */
    void set (int type, const StageFilterParams& p, int rampSamples) noexcept;
    void snap() noexcept;
    /** The drawing of the PZ SVF (copied when its serial number is new); null = none. Before set (). */
    void draw (const PoleZeroGraphs* graphs) noexcept;
    /** Filters a stereo block (in place is allowed). cutL / cutR: the cutoff of every sample in Hz instead of the one of set (); null = as set. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL = nullptr, const float* cutR = nullptr) noexcept;
    void processReference (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL = nullptr, const float* cutR = nullptr) noexcept;

private:
    static constexpr int kCombs = 8, kAllpasses = 4, kLines = kCombs + kAllpasses, kSections = 64;
    enum Kind { sCombs, sReverb, sAllpasses, sComb2, sDiffusor, sPoleZero, sFormant, sRing, sRing2, sHold, sDist1, sDist2, sFrench, sScream, sSallen };
    static constexpr bool isDist (int k) noexcept { return k == sDist1 || k == sDist2; }
    enum Coef { cDrive, cDry, cIn, cWet, cBack, cDamp, cPeriod, cSecond, cStep, cDamping, cInv, cLevel, cSecondLevel, cCount };
    struct Lanes { float v[2] = {}; };
    struct HalfBand { Lanes up0[3], up1[2], down0[3], down1[2], previousOdd; };
    struct Band { float g = 0.0f, kg = 0.0f, inv = 0.0f, out = 0.0f; };
    struct Section { float g = 0.0f, kg = 0.0f, inv = 0.0f, high = 0.0f, band = 0.0f, low = 0.0f; };
    struct Line { float* memory = nullptr; int frames = 0, write = 0; };

    template <class V, int K> void loop (const float*, const float*, float*, float*, int, const float*, const float*) noexcept;
    template <class V, int K> void blockwise (const float*, const float*, float*, float*, int, const float*, const float*) noexcept;
    template <class V> void run (const float*, const float*, float*, float*, int, const float*, const float*) noexcept;
    void frequencyCoefs (float hz, float* c) const noexcept;
    void layOut() noexcept;
    void formantBands (float hz, Band* b) const noexcept;
    void drawnSections (float hz, Section* s) const noexcept;

    Lanes cur_[cCount], target_[cCount], inc_[cCount];
    Lanes damp_[kLines], low_[kLines], a_[kSections], b_[kSections];
    HalfBand hb_;
    Line lines_[kLines];
    float* memory_ = nullptr;
    size_t floats_ = 0;
    Band bands_[5][2];
    bool bandOut_ = false;   // the Dist.Combs and the Scream: the band pass
    bool haveBands_ = false;   // bands_ or drawn_ hold the end of the block before
    PoleZeroGraphs graphs_;
    Section drawn_[PoleZeroGraph::kSections][2];
    int used_[PoleZeroGraph::kSections] = {};   // the sections a graph has something in
    float weight_[PoleZeroGraphs::kGraphs] = { 1.0f, 0.0f, 0.0f, 0.0f };
    float resonance_ = 0.0f, var_ = 0.0f, phase_[2] = {}, swing_[2] = {}, phase2_[2] = {}, swing2_[2] = {}, held_[2] = {};
    int filled_ = 0, type_ = -1, left_ = 0, sections_ = 1;
    Kind kind_ = sCombs;
    StageFilterParams set_;
    bool setValid_ = false, followed_ = false;
    int awake_ = 0, hold_ = 0, wait_ = 0;
    bool doubled_ = true, effect_ = false;
    float rate_ = 96000.0f, bodyA_ = 0.0f, lowCutA_ = 0.0f, distA_[2] = {}, screamLow_ = 0.0f, sallenLate_ = 0.0f;
};
} // namespace synthyboy::filters
