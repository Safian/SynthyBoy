// SynthyBoy - engine: a stereo voice filter: the eight classic models and the types of core/filters-extra.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>
#include "../dsp/util.h"
#include "../dsp/simd.h"
#include "classic_filters.h"
#include "synthyboy/filters/loop_filter.h"
#include "synthyboy/filters/space_filter.h"
#include "synthyboy/filters/stage_filter.h"

namespace synthyboy
{
namespace synth
{
struct FilterSettings
{
    int model = 3, style = 0;
    float cutoffHz = 12000.0f, resonance = 0.2f, blend = 0.0f, mix = 1.0f, var = 0.5f;
    float driveKnob = 0.0f;                // 0 .. 1, the knob (the types of filters::StageFilter)
    bool clean = false;
    bool noSmoothing = false;             // quality.no_smoothing: the classic wavetable synth models' cutoff / resonance smoothing is skipped
    bool fast = false;                    // tier low: cheaper tanh in the classic models
    bool scalarOnly = false;              // measurements (setSavingsOff): the two sides of a classic wavetable synth model run one after the other also where a pair kernel exists
    float cutoffHzR = -1.0f, level = 1.0f, driveDb = 0.0f, combOffset = 42.0f, formantX = 0.5f, formantY = 0.5f, formantRes = 0.85f, formantSpread = 0.0f, formantTranspose = 0.0f;
};

class FilterUnit
{
public:
    void prepare (double sampleRate, bool allocClassicComb = true, bool allocModels = true, bool allocDelays = true, bool doubleRate = true)
    {
        doubleRate_ = doubleRate;
        lineOf = nullptr;
        models.reset();
        if (allocModels)
            models = makeModels (sampleRate, doubleRate);
        delays = allocDelays ? makeDelays() : std::vector<float>();
        cl[0].prepare (sampleRate, allocClassicComb);
        cl[1].prepare (sampleRate, allocClassicComb);
    }

    /** The state of the filters at the double rate and of the branches that wait for them. Only the models from filters::kFirstExtraModel on need it, so a voice gets it with the first of them. */
    struct Models
    {
        filters::StageFilter stage;
        filters::LoopFilter loop;
        filters::SpaceFilter space;
        filters::RoundTrip trips[8];
    };
    static std::unique_ptr<Models> makeModels (double sampleRate, bool doubleRate = true)
    {
        auto m = std::make_unique<Models>();
        m->stage.prepare (sampleRate, doubleRate);
        m->loop.prepare (sampleRate, doubleRate);
        m->space.prepare (sampleRate, doubleRate);
        return m;
    }
    static bool modelUsesModels (int model) noexcept { return model >= filters::kFirstExtraModel; }
    bool hasModels() const noexcept { return models != nullptr; }
    void adoptModels (std::unique_ptr<Models>&& m) noexcept
    {
        if (!models)
            models = std::move (m);
    }

    static bool modelUsesClassicComb (int model) noexcept { return model == 6; }
    static bool modelStyleUsesDelays (int model, int style) noexcept
    {
        if (! modelUsesModels (model))
            return false;
        const int type = filters::extraFilterTypeOf (model, style);
        return filters::LoopFilter::needsDelay (type) || filters::SpaceFilter::needsDelay (type);
    }

    bool hasClassicComb() const noexcept { return cl[0].hasComb() && cl[1].hasComb(); }
    bool hasDelays() const noexcept { return ! delays.empty(); }
    /** The delay lines of both sides (LoopFilter and SpaceFilter share them). */
    static std::vector<float> makeDelays() { return std::vector<float> (filters::SpaceFilter::kMemoryFloats, 0.0f); }
    void adoptDelays (std::vector<float>&& d) noexcept
    {
        if (delays.empty())
            delays = std::move (d);
    }

    void ensureClassicComb()
    {
        cl[0].ensureComb();
        cl[1].ensureComb();
    }
    void adoptClassicComb (int ch, std::vector<float>&& buf) noexcept
    {
        if (ch >= 0 && ch < 2)
            cl[ch].adoptCombStorage (std::move (buf));
    }

    void reset() noexcept
    {
        cl[0].reset();
        cl[1].reset();
        if (models)
        {
            models->stage.reset();
            models->loop.reset();
            models->space.reset();
            for (auto& t : models->trips)
                t.reset();
        }
        snapControls();
    }

    // Collapse the ramps without clearing filter memory or installing the same coefficients twice.
    void snapControls() noexcept
    {
        if (models)
        {
            models->stage.snap();
            models->loop.snap();
            models->space.snap();
        }
        prevP = curP;
        prevPR = curPR;
        sameStartLR = sameEndLR;
        steadyL = steadyR = true; // (a set compared with itself)
        prevMix = curMix;
        prevClean = curClean;
    }

    void set (const FilterSettings& s) noexcept
    {
        prevP = curP;
        prevPR = curPR;
        curP.model = s.model;
        curP.style = s.style;
        curP.cutoffHz = s.cutoffHz;
        curP.res = s.resonance;
        curP.driveDb = s.driveDb;
        curP.blendRaw = s.blend * 2.0f;
        curP.combOffset = s.combOffset;
        curP.fx = s.formantX;
        curP.fy = s.formantY;
        curP.fres = s.formantRes;
        curP.fspread = s.formantSpread;
        curP.ftranspose = s.formantTranspose;
        curP.fast = s.fast;
        curPR = curP;
        if (s.cutoffHzR > 0.0f)
            curPR.cutoffHz = s.cutoffHzR;
        // what process () asks of the parameter sets, decided once here (the comparison is 13 fields; it was made 6 to 8 times per voice, filter and control tick)
        sameStartLR = sameEndLR; // the previous set's two channels: prevP = the old curP, prevPR = the old curPR
        sameEndLR = ClassicFilter::sameParams (curP, curPR);
        steadyL = ClassicFilter::sameParams (prevP, curP);
        steadyR = sameEndLR && sameStartLR ? steadyL : ClassicFilter::sameParams (prevPR, curPR); // (equal sets on both sides: the same answer for both channels)
        classic = s.model < filters::kFirstExtraModel;
        scalarOnly = s.scalarOnly;
        cl[0].scalarLoops = cl[1].scalarLoops = s.scalarOnly;
        prevMix = curMix;
        curMix = clamp01 (s.mix);
        prevClean = curClean;
        const bool fullClean = s.clean && s.model != 5 && s.model != 6; // no clean mode for classic Formant and Comb
        curClean = fullClean ? 1.0f : 0.0f;
        const bool wasStaged = staged;
        staged = false;
        const bool wasLooped = looped;
        const bool wasSpaced = spaced;
        looped = spaced = false;
        if (classic || !models)   // (without them the filter is silent until its resources arrive)
            return;
        const int stageType = filters::extraFilterTypeOf (s.model, s.style);
        staged = filters::StageFilter::covers (stageType);
        looped = filters::LoopFilter::covers (stageType);
        spaced = filters::SpaceFilter::covers (stageType);
        filters::StageFilterParams sp;
        sp.cutoffHz[0] = s.cutoffHz;
        sp.cutoffHz[1] = s.cutoffHzR > 0.0f ? s.cutoffHzR : s.cutoffHz;
        sp.resonance = s.resonance;
        sp.var = s.var;
        sp.drive = s.driveKnob;
        sp.clean = s.clean;
        sp.mix = s.mix;
        sp.x = s.formantX;
        sp.y = s.formantY;
        const int ramp = s.noSmoothing ? 0 : kControlPeriod;
        if (staged)
        {
            if (! wasStaged)   // back from another kind of filter: nothing of the old signal is left
                models->stage.reset();
            models->stage.set (stageType, sp, ramp);
            return;
        }
        float* memory = delays.empty() ? nullptr : delays.data();
        if (memory != lineOf || looped != wasLooped || spaced != wasSpaced)   // the two share the memory
        {
            models->loop.attach (memory, delays.size());
            models->loop.reset();
            models->space.attach (memory, delays.size());
            models->space.reset();
            lineOf = memory;
        }
        if (looped)
            models->loop.set (stageType, filters::extraFilterVariantOf (s.model, s.style), sp, ramp);
        else
            models->space.set (stageType, sp, ramp);
    }

    /** This filter runs at the double rate and so delays its signal by the round trip of the half-band pair. A branch that sums with its output (its own dry branch, `slot` 0; the output of
        the filter beside it in the parallel routing, `slot` 1; the sends of the sources, 2 .. 7) goes through the same round trip, in place. False: nothing is to be matched. */
    bool hasLatency() const noexcept { return models != nullptr && doubleRate_ && (staged || looped || spaced); }
    /** Only while hasLatency (). */
    void matchLatency (const float* inL, const float* inR, float* outL, float* outR, int n, int slot) noexcept { models->trips[slot & 7].process (inL, inR, outL, outR, n); }

    /** The filter effect: filters::SpaceFilter::setAwake. */
    void setAwake (int samples) noexcept
    {
        if (models)
            models->space.setAwake (samples);
    }
    /** The drawing of the PZ SVF (null = none: the input as it is); before set (). */
    void draw (const filters::PoleZeroGraphs* graphs) noexcept
    {
        if (models)
            models->space.draw (graphs);
    }

    /** Filters a stereo block. Some of the collection's types can run away at extreme settings (resonance and drive at the maximum on loud input): a
        runaway (not finite, or beyond 1000) resets the filter and plays silence for that block. The classic models clip at +-16. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, int t0 = 0) noexcept
    {
        processImpl (inL, inR, outL, outR, n, t0, nullptr, nullptr);
    }

    /** Filters a stereo block with instantaneous per-sample cutoff frequencies (Hz) for audio-rate cutoff modulation. */
    void processWithCutoffs (const float* inL, const float* inR, float* outL, float* outR, const float* cutL, const float* cutR, int n, int t0 = 0) noexcept
    {
        processImpl (inL, inR, outL, outR, n, t0, cutL, cutR);
    }

private:
    void processImpl (const float* inL, const float* inR, float* outL, float* outR, int n, int t0, const float* cutL, const float* cutR) noexcept
    {
        if (staged || looped || spaced)
        {
            if (staged)
                models->stage.process (inL, inR, outL, outR, n, cutL, cutR);
            else if (looped)
                models->loop.process (inL, inR, outL, outR, n, cutL, cutR);
            else
                models->space.process (inL, inR, outL, outR, n, cutL, cutR);
            if (! simd::allAbsBelow (outL, outR, n, 1000.0f))   // a runaway (not finite included): silence and a cleared loop
            {
                models->stage.reset();
                models->loop.reset();
                models->space.reset();
                std::fill (outL, outL + n, 0.0f);
                std::fill (outR, outR + n, 0.0f);
            }
            return;
        }
        if (classic)
        {
            // clean mode: the model sees its input at -24 dB and the +24 dB follow it (the drive saturates less), ramped across the block
            const float invP = 1.0f / static_cast<float> (kControlPeriod);
            float tmpL[kControlPeriod], tmpR[kControlPeriod];
            const bool cleaning = curClean > 0.0f || prevClean > 0.0f;
            const bool steadyClean = (prevClean == curClean);
            const float* srcL = inL;
            const float* srcR = inR;
            if (cleaning)
            {
                if (steadyClean)
                {
                    const float g = cleanIn.get (-24.0f * curClean);
                    for (int k = 0; k < n; ++k)
                    {
                        tmpL[k] = inL[k] * g;
                        tmpR[k] = inR[k] * g;
                    }
                }
                else
                {
                    for (int k = 0; k < n; ++k)
                    {
                        const float c = lerp (prevClean, curClean, static_cast<float> (t0 + k + 1) * invP);
                        const float g = cleanIn.get (-24.0f * c);
                        tmpL[k] = inL[k] * g;
                        tmpR[k] = inR[k] * g;
                    }
                }
                srcL = tmpL;
                srcR = tmpR;
            }
            if (cutL != nullptr && cutR != nullptr)
            {
                // a cutoff of its own for every sample; what else moves goes in the steps of 8 samples of ClassicFilter::PieceRamp
                const auto at = [] (const ClassicParams& from, const ClassicParams& to, float cutoff, int pos) noexcept
                {
                    const float t = static_cast<float> ((pos / 8) * 8 + 8) / static_cast<float> (kControlPeriod);
                    ClassicParams p = to;
                    p.cutoffHz = cutoff;
                    p.res = lerp (from.res, to.res, t);
                    p.driveDb = lerp (from.driveDb, to.driveDb, t);
                    p.blendRaw = lerp (from.blendRaw, to.blendRaw, t);
                    return p;
                };
                for (int k = 0; k < n; ++k)
                {
                    cl[0].block (srcL + k, outL + k, 1, at (prevP, curP, cutL[k], t0 + k));
                    cl[1].block (srcR + k, outR + k, 1, at (prevPR, curPR, cutR[k], t0 + k));
                }
            }
            else if (!(steadyL && steadyR && prevP.cutoffHz >= 1.0f && prevPR.cutoffHz >= 1.0f && ClassicFilter::processPairSteady (cl[0], cl[1], srcL, outL, srcR, outR, n, curP, curPR)))
            {
                const bool sameLR = sameStartLR && sameEndLR;
                if (sameLR && ClassicFilter::processRampPair (cl[0], cl[1], srcL, outL, srcR, outR, n, prevP, curP, t0))
                {
                    // done: the two channels ran in one loop with one setup
                }
#if SB_NEON
                else if (!sameLR && !scalarOnly && curP.model == 7 && curPR.model == 7 && !steadyL && !steadyR)
                {
                    ClassicFilter::phaserRampPair<false> (cl[0], cl[1], srcL, outL, srcR, outR, n, prevP, curP, prevPR, curPR, t0);
                }
#endif
                else if (sameLR && !scalarOnly)
                {
                    // both channels with the same parameters: one setup per piece for the two (scalarOnly keeps the separate passes below, for the measurements and the tests)
                    ClassicFilter::processTwin (cl[0], cl[1], srcL, outL, srcR, outR, n, prevP, curP, t0, steadyL);
                }
                else
                {
                cl[0].process (srcL, outL, n, prevP, curP, t0);
                // both channels with the same parameters (the pan of the filter is 0): the right one finds the setup the left one just computed (tier low ramps)
                if (sameLR)
                    cl[1].adoptRamp (cl[0]);
                cl[1].process (srcR, outR, n, prevPR, curPR, t0);
                }
            }
            if (!cleaning && prevMix == 1.0f && curMix == 1.0f)
            {
                // no clean gain, no dry mix: the output is only limited (x * 1 = x; lerp (1, 1, t) = 1 so the mix branch is not taken)
                simd::clampTo (outL, -16.0f, 16.0f, n);
                simd::clampTo (outR, -16.0f, 16.0f, n);
                return;
            }
            const float steadyC = (cleaning && steadyClean) ? cleanOut.get (24.0f * curClean) : 1.0f;
            const bool steadyMix = (prevMix == curMix);
            for (int k = 0; k < n; ++k)
            {
                const float t = static_cast<float> (t0 + k + 1) * invP;
                const float c = cleaning ? (steadyClean ? steadyC : cleanOut.get (24.0f * lerp (prevClean, curClean, t))) : 1.0f;
                const float m = steadyMix ? curMix : lerp (prevMix, curMix, t);
                outL[k] = std::clamp (outL[k] * c, -16.0f, 16.0f);
                outR[k] = std::clamp (outR[k] * c, -16.0f, 16.0f);
                if (m < 1.0f)
                {
                    outL[k] = inL[k] + (outL[k] - inL[k]) * m;
                    outR[k] = inR[k] + (outR[k] - inR[k]) * m;
                }
            }
            return;
        }
        std::fill (outL, outL + n, 0.0f);   // no resources yet
        std::fill (outR, outR + n, 0.0f);
    }

    bool doubleRate_ = true;
    std::vector<float> delays;
    ClassicFilter cl[2];
    std::unique_ptr<Models> models;
    float* lineOf = nullptr;   // the delay memory the loop and the space filter were given
    ClassicParams prevP, curP, prevPR, curPR;
    /** dbToGain of the clean mode's gains, remembered for the last argument: the clean setting is 0 or 1, so the argument is the same for every sample of a block that has no switch in it
        (lerp (x, x, t) is x exactly) and the pow runs once for the block instead of once per sample. The same value for the same argument: the output does not change. */
    struct GainMemo
    {
        float arg = std::numeric_limits<float>::quiet_NaN(), gain = 1.0f; // (a NaN is equal to nothing: the first call computes)
        float get (float db) noexcept
        {
            if (!(db == arg))
            {
                arg = db;
                gain = dbToGain (db);
            }
            return gain;
        }
    };
    GainMemo cleanIn, cleanOut;
    bool classic = false, scalarOnly = false, staged = false, looped = false, spaced = false;
    bool sameStartLR = true, sameEndLR = true, steadyL = true, steadyR = true; // sameParams of (prevP, prevPR), (curP, curPR), (prevP, curP), (prevPR, curPR): set () decides them once
    float prevMix = 1.0f, curMix = 1.0f, prevClean = 0.0f, curClean = 0.0f;
};
} // namespace synth
} // namespace synthyboy
