// SynthyBoy - engine: the table positions of the keys the engine reads, resolved once (original code).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>

#include "synthyboy/modulation.h"
#include "synthyboy/params.h"

namespace synthyboy
{
namespace synth
{
struct OscIdx
{
    int on, level, pan, transpose, tune, wavetable, frame, frameSpread, phase, randomPhase, destination, env, pitchCoarse, pitchTrack, bendTrack;
    int uniVoices, uniDetune, uniCurve, uniSpread, uniBlend, uniMode, uniRange, uniStack, uniStackRepeat;
    int warpType, warpAmount, warpPhase, warpSpread, warp2Type, warp2Amount, warp2Phase, warp2Spread;
    int keyLow, keyHigh, velLow, velHigh, type;
    int fixedPitch, transposeSnap, phaseMemory, keyFold, keyWarp;     // the options of the oscillator options page
    int octaveMod, semitoneMod;                                                                // the destination that moves the transpose by whole octaves / semitones (steppedMove ())
    int pitchMode;                                                                // the pitch mode choice of the oscillator (1: Ratio)
    int filterBlend, bus1Send, bus2Send;
    int lowestOnly;
};

struct NoiseIdx
{
    int on, level, pan, destination, env, sample, stereo, keytrack, pitch, fine;
    int filterBlend, bus1Send, bus2Send;
    int type, phase, randomPhase, loopMode;
    int keyLow, keyHigh;
};

struct FilterIdx
{
    int on, model, style, cutoff, resonance, drive, blend, mix, keytrack, var, pan, level, env1, destination, combOffset, formantX, formantY, formantRes, formantSpread, formantTranspose, cleanMode, bus1Send, bus2Send;
};

struct EnvIdx
{
    int delay, attack, hold, decay, sustain, release, attackCurve, decayCurve, releaseCurve;
    int units, retrig, delayBeats, attackBeats, holdBeats, decayBeats, releaseBeats;
    int start, end;
};

struct LfoIdx
{
    int shape, rate, sync, division, syncType, phase, fadeIn, delay, smooth, smoothTime, stereo, keyTranspose, keyTune, mono, direction, host, swing;
};

/** The choice values of rlfoN.voices. */
enum RlfoVoices : int { kRlfoPerVoice = 0, kRlfoStereo, kRlfoMono };

struct RlfoIdx
{
    int style, rate, sync, division, syncType, voices, keyTranspose, keyTune, fadeIn, smooth;
};

struct MasterIdx
{
    int volume, polyphony, bendRange, velocityTrack, transpose, tune, legato, portTime, portSlope, portAlways, portScaled, bendDownRange,
        stereoSpread, sameNote, stealPriority, voiceOverride,
        scaleKey, scaleType, scaleMode, tuningA4, tuningScale, mpeOn, mpeBendRange, mpeXyz, mpeYModwheel, mpeBendToX, mpeYBipolar, stereoRouting,
        curveVelLegato, curveNoteLegato, phaseLegato;
};

/** The per voice panel. */
struct VoiceCtlIdx
{
    int on, length;
    int step[8][6];  // pan, detune, cutoff, env, mod1, mod2
    int randPan, randCutoff, randEnv, randDetune, scaleEnv, scaleLfo, scaleLfoMode;
    int osc[5];      // A, B, C, D, noise
    bool enabled (const float* base) const noexcept { return base[on] >= 0.5f; }
    float lfoFactor (const float* base) const noexcept { return lfoFactor (base, base[scaleLfo]); }
    /** The factor on the LFO rates for a scaling of `percent` (modulated or not). */
    float lfoFactor (const float* base, float percent) const noexcept
    {
        if (! enabled (base)) return 1.0f;
        if (base[scaleLfoMode] < 0.5f) return 100.0f / std::max (percent, 1.0f);
        // Snap: the 19 equal steps of the knob (10 .. 1000 % on a logarithmic scale) are whole ratios
        constexpr float ratios[19] = { 1.0f / 8, 1.0f / 7, 1.0f / 6, 1.0f / 5, 1.0f / 4, 1.0f / 3, 1.0f / 2, 2.0f / 3, 3.0f / 4, 1, 4.0f / 3, 3.0f / 2, 2, 3, 4, 5, 6, 7, 8 };
        return 1.0f / ratios[std::clamp (static_cast<int> (9.0f * std::log10 (std::max (percent, 1.0f) * 0.1f) + 0.5f), 0, 18)];
    }
};

/** Positions in paramTable() of every key the engine reads (-1 when a key does not exist). Built once, immutable. */
struct ParamIndex
{
    OscIdx osc[4];
    NoiseIdx noise;
    FilterIdx filter[2];
    EnvIdx env[6];
    LfoIdx lfo[10];
    RlfoIdx rlfo[10];
    int retrig[31];   // in the order of RetrigTarget, consecutive in the table
    int macro[kNumMacros];
    int filterRouting;
    MasterIdx master;
    int bus1Level, bus2Level, directLevel, bus1Dest, bus2Dest, mainBypass;
    VoiceCtlIdx vctl;
    ModSlotParams slot[kNumModSlots];
    int count = 0; // paramCount ()
};

const ParamIndex& paramIndex() noexcept;
} // namespace synth
} // namespace synthyboy
