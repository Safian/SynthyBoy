// SynthyBoy - engine: wavetable oscillator with unison and warps (original code).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include "../dsp/util.h"
#include "../dsp/simd.h"
#include "../dsp/section_timing.h"
#include "classic_wt_output.h"
#include "classic_unison_law.h"
#include "unison_voices.h"
#include "morph.h"
#include "warp.h"
#include "wavetable_bank.h"
#include "synthyboy/measure_switch.h"

namespace synthyboy
{
namespace synth
{
/** The effective (modulated) values of an oscillator at the end of a control period. */
struct OscTick
{
    // The fields are ordered so that the struct has no padding bytes (pointers, then the 4 byte fields, then the bools and explicit padding): a byte compare of two ticks then
    // compares exactly their fields (WtOsc::update ()).
    const Wavetable* wt = nullptr;
    const float* remap = nullptr;         // the drawn remap curve of the oscillator for the warps Remap 1 .. 4 (257 points) or null (identity)
    float semis = 69.0f;                  // pitch in MIDI semitones (fractional) without the unison offsets
    float frame = 0.0f, frameSpread = 0.0f; // 0 .. 1, -1 .. 1
    float level = 0.0f, pan = 0.0f, panRight = 0.0f; // amplitude (linear), -1 .. 1 (left lane, right lane of the pan)
    int voices = 1;
    float detuneSemis = 0.0f;             // offset of the outermost voice (range * detune)
    float curve = 0.0f;                   // detune curve (power scale parameter)
    int mode = 0;                         // unison mode
    int stack = 0, stackRepeat = 0;       // stack style
    float spread = 1.0f, blend = 1.0f;    // 0 .. 1
    int warp[2] = { 0, 0 };
    int warpSrc[2] = { -1, -1 };          // index in the cross list of the modulator of each slot (set by update ())
    float warpAmount[2] = { 0, 0 }, warpPhase[2] = { 0, 0 }, warpSpread[2] = { 0, 0 };
    float startPhase = 0.0f;              // only used when a note starts
    int morphType = 0;                    // oscN.morph.type
    float morphAmount = 0.0f, morphSpread = 0.0f; // 0 .. 1, -1 .. 1
    bool sub = false;                     // the sub oscillator: one voice, its six frames read as they are, at its own level
    bool active = false;
    bool jump = false;                    // quality.no_smoothing: the period's values apply at once (no ramp from the previous period)
    bool oversample = false;              // run 2x oversampled even without a warp (ultra quality)
    bool modulator = false;               // another oscillator reads this one as its warp modulator: its samples in front of the output filter are needed
    bool smooth = false;                  // oscN.smooth_interp: blend the neighbouring frames (off: the frame steps, with a short cross-fade)
    bool shareMorph = false;              // tier low only: all unison voices share one morph cycle (no morph spread across them)
    bool lowMorph = false;                // economy group Morph (tier low): the spectral morph is rebuilt every 512 samples, from a transform of half the size
    bool fastMath = false;                // economy group Math (tier low): the warps use the cheaper forms of dsp/fastmath.h
    bool scalarWarp = false;              // measurements (setSavingsOff, kSavingVectorWarp): the oversampled samples one by one also where the four lane form exists
    bool blendLevels = false;             // tier high: an unwarped, unmorphed table read cross-fades the two adjacent band limit levels (Wavetable::levelBlend) instead of switching
    bool exactBand = false;               // a table without a spectral morph (tier high): the cycle read is built to the exact harmonic count of the pitch (buildBandCycle), not taken from a mip level
    bool padding[4] = {};                 // explicit: 12 bools + 4 = 16 bytes, so that the size is the sum of the fields on 32 and 64 bit
};
static_assert (sizeof (OscTick) == 2 * sizeof (void*) + 28 * 4 + 16, "OscTick must not have padding bytes (WtOsc::update compares ticks as bytes): 28 fields of 4 bytes, 16 bools");

/** True if every field of the two ticks is equal (floats compared as values: a NaN is never equal, which only costs the shortcut). */
inline bool sameOscTick (const OscTick& a, const OscTick& b) noexcept
{
    return a.wt == b.wt && a.semis == b.semis && a.frame == b.frame && a.frameSpread == b.frameSpread && a.level == b.level && a.pan == b.pan && a.panRight == b.panRight
        && a.voices == b.voices && a.detuneSemis == b.detuneSemis && a.curve == b.curve && a.mode == b.mode && a.stack == b.stack && a.stackRepeat == b.stackRepeat
        && a.spread == b.spread && a.blend == b.blend && a.sub == b.sub && a.warp[0] == b.warp[0] && a.warp[1] == b.warp[1]
        && a.warpSrc[0] == b.warpSrc[0] && a.warpSrc[1] == b.warpSrc[1] && a.warpAmount[0] == b.warpAmount[0] && a.warpAmount[1] == b.warpAmount[1]
        && a.warpPhase[0] == b.warpPhase[0] && a.warpPhase[1] == b.warpPhase[1] && a.warpSpread[0] == b.warpSpread[0] && a.warpSpread[1] == b.warpSpread[1]
        && a.startPhase == b.startPhase && a.active == b.active && a.remap == b.remap && a.morphType == b.morphType && a.morphAmount == b.morphAmount
        && a.morphSpread == b.morphSpread && a.oversample == b.oversample && a.smooth == b.smooth && a.lowMorph == b.lowMorph && a.fastMath == b.fastMath && a.scalarWarp == b.scalarWarp && a.shareMorph == b.shareMorph
        && a.blendLevels == b.blendLevels && a.exactBand == b.exactBand;
}

/** Hermite interpolation of the four samples x[-1], x[0], x[1], x[2] at x[0] + f. */
inline float hermite (const float* x, float f) noexcept
{
    const float c1 = 0.5f * (x[1] - x[-1]);
    const float c2 = x[-1] - 2.5f * x[0] + 2.0f * x[1] - 0.5f * x[2];
    const float c3 = 0.5f * (x[2] - x[-1]) + 1.5f * (x[0] - x[1]);
    return ((c3 * f + c2) * f + c1) * f + x[0];
}
inline float hermite (const float* x, float f, float /*scale*/) noexcept { return hermite (x, f); }

/** Hermite interpolation of four int16 samples x[-1], x[0], x[1], x[2] at x[0] + f, converting to float and multiplying by `scale` once. */
inline float hermite (const int16_t* x, float f, float scale) noexcept
{
    const float xm1 = static_cast<float> (x[-1]);
    const float x0  = static_cast<float> (x[0]);
    const float x1  = static_cast<float> (x[1]);
    const float x2  = static_cast<float> (x[2]);
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return (((c3 * f + c2) * f + c1) * f + x0) * scale;
}

/** Kaiser windowed sinc low pass of N taps, `cutoff` in cycles per sample of the oversampled signal, normalised to unity gain at DC. */
template <int N>
struct DecimatorTaps
{
    float c[N];
    DecimatorTaps (double cutoff, double beta)
    {
        auto bessel0 = [] (double x)
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };
        double total = 0.0;
        double tmp[N];
        for (int i = 0; i < N; ++i)
        {
            const double x = i - 0.5 * (N - 1);
            const double sinc = std::fabs (x) < 1.0e-9 ? 2.0 * cutoff : std::sin (2.0 * 3.14159265358979323846 * cutoff * x) / (3.14159265358979323846 * x);
            const double r = 2.0 * i / (N - 1) - 1.0;
            tmp[i] = sinc * bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (beta);
            total += tmp[i];
        }
        for (int i = 0; i < N; ++i)
            c[i] = static_cast<float> (tmp[i] / total);
    }
};

struct WtOscLaneTest; // core/tests/test_warp_lanes.cpp
struct WtOscOptTest;  // core/tests/test_wt_osc_opt.cpp
struct WtOscStorageTest; // core/tests/test_wavetable_storage.cpp

/** The octave tables a lane reads: the old and the new one of a cross-fade, or one (b null). The read is the one of the plain carrier (classicwt::readOctaveRun). */
struct OctaveRead
{
    static constexpr float kLineGain = 1.0f / kOscModulatorGain; // the frame as it is drawn is that much lower than its octave tables

    const float* a = nullptr;
    const float* b = nullptr;
    unsigned topA = 0, topB = 0; // harmonics; 0 = a whole cycle with one guard sample in front
    bool line = false;           // Pulse: whole cycles are read along straight lines

    bool on() const noexcept { return line || (topA | topB) != 0; }
    void run (const float* table, unsigned top, const uint32_t* turn, int count, float* out) const noexcept
    {
        if (top != 0)
            classicwt::readOctaveRun (table, 2 * top, turn, count, out);
        else
            for (int i = 0; i < count; ++i)
            {
                const float* const x = table + 1 + (turn[i] >> 21);
                const float f = static_cast<float> (turn[i] & 0x1fffffu) * (1.0f / 2097152.0f);
                out[i] = line ? (x[0] + (x[1] - x[0]) * f) * kLineGain : hermite (x, f);
            }
    }
    /** The sample at the phase q (0 .. 1), w the weight of the new table. */
    float at (float q, float w) const noexcept
    {
        const uint32_t turn = static_cast<uint32_t> (std::min (q, 0.99999994f) * 4294967296.0f);
        float y = 0.0f, z = 0.0f;
        run (a, topA, &turn, 1, &y);
        if (b == nullptr)
            return y;
        run (b, topB, &turn, 1, &z);
        return y + (z - y) * w;
    }
#if SB_NEON
    void at4 (float* dst, float32x4_t q, const float* w) const noexcept
    {
        uint32_t turn[4];
        vst1q_u32 (turn, vcvtq_u32_f32 (vmulq_n_f32 (vminq_f32 (q, vdupq_n_f32 (0.99999994f)), 4294967296.0f)));
        run (a, topA, turn, 4, dst);
        if (b == nullptr)
            return;
        float z[4];
        run (b, topB, turn, 4, z);
        const float32x4_t y = vld1q_f32 (dst);
        vst1q_f32 (dst, neon::madd (y, vsubq_f32 (vld1q_f32 (z), y), vld1q_f32 (w)));
    }
#endif
    /** The first sample of the frame: what Pulse holds. */
    float held (float w) const noexcept
    {
        const float y = a[1] * kLineGain;
        return b == nullptr ? y : y + (b[1] * kLineGain - y) * w;
    }
};

class WtOsc
{
    friend struct WtOscLaneTest;
    friend struct WtOscOptTest; // core/tests/test_wt_osc_opt.cpp
    friend struct WtOscStorageTest; // core/tests/test_wavetable_storage.cpp

public:
    static constexpr int kMaxVoices = 16;
    /** Tests only: run the code as it was before the optimisations (the same output, slower). */
    void setReference (bool on) noexcept { reference_ = on; }
    /** Tests only: the length of the crossfade of a table switch in samples, a multiple of kControlPeriod (default kTableSwitchFadeSamples); 0 = the tables switch at the period boundary without a crossfade. */
    void setTableFadeSamples (int samples) noexcept { tableFadeSamples_ = std::max (0, samples / kControlPeriod) * kControlPeriod; }
    /** Fast path (kSavingOscSimple): off = single-voice, unwarped, unmorphed, static-frame oscillators take the general renderPlain path. */
    void setSimpleFast (bool on) noexcept { simpleFast_ = on; }
    /** The sub oscillator plays at the host rate: with this it goes through the filter that the wavetables have (classicwt::hostRateOutput). */
    void setSubFilter (bool on) noexcept { subFilter = on; }
    bool isMorphActive() const noexcept { return morphActive; }
    void clearMorphInactive() noexcept { morphAge = 0; }
    static constexpr int kOversample = 2;
    /** A modulator signal at the host rate (the first n samples of m) to the double rate form of render (): straight lines between the samples, and on past the last one to `following`, the
        sample after them (null: not known, the last line goes on). */
    static void spreadModulator (float* m, int n, const float* following = nullptr) noexcept
    {
        const float last = m[n - 1], next = following != nullptr ? *following : (n > 1 ? 2.0f * last - m[n - 2] : last);
        m[2 * n] = next;
        m[2 * n - 1] = 0.5f * (last + next);
        m[2 * n - 2] = last;
        for (int k = n - 2; k >= 0; --k)
        {
            m[2 * k + 1] = 0.5f * (m[k] + m[2 * k + 2]);
            m[2 * k] = m[k];
        }
    }
    static bool isProduct (int warp) noexcept { return warp == kWarpAmA || warp == kWarpAmB || warp == kWarpRmA || warp == kWarpRmB; }
    static bool plainOrProduct (int warp) noexcept { return warp == kWarpNone || isProduct (warp); }
    /** The delay of the output stage in samples, to the nearest one: the oversampled form has 2 in front of the half band pair and 1.67 in it, the plain form 3.96 (the taps' delay at low frequencies). */
    static constexpr int kExactDelay = 4;

    /** Start phases of a note with RAND: the first draw of a note is the same for all oscillators, the other unison voices have their own. The range is the square of the knob (`randomPhase`). */
    /** The Random unison mode draws the detune of every voice again for each note. */
    void drawDetune (uint32_t seed) noexcept
    {
        unison::randomDraws (seed, detuneDraw, kMaxVoices);
        if (offMode == 4) offOk = false;
    }

    void startRandomPhase (float startPhase, float randomPhase, Rng& voiceRng, uint32_t noteSerial, int oscillator, int unison) noexcept
    {
        const int count = std::clamp (unison, 1, kMaxVoices);
        const int odd = count & 1;
        const int pairs = count / 2;
        float randomOfLane[kMaxVoices] = {};
        Rng common, lanes;
        common.seed (noteSerial);
        lanes.seed (noteSerial * 31u + static_cast<uint32_t> (oscillator + 1));
        for (int rank = 0; rank < count; ++rank)
        {
            const float draw = rank == 0 ? common.uni() : lanes.uni();
            // Rendering stores the centre pairs first.
            if (odd && rank == pairs)
            {
                randomOfLane[0] = draw;
                continue;
            }
            const bool flat = rank < pairs;
            const int pair = flat ? pairs - rank - 1 : rank - pairs - odd;
            const bool leftFlat = unison::leftIsFlat (pair + odd, count);
            randomOfLane[2 * pair + odd + (flat != leftFlat ? 1 : 0)] = draw;
        }
        start (startPhase, randomPhase * randomPhase, voiceRng, randomOfLane);
    }

    void start (float startPhase, float randomPhase, Rng& rng, const float* phaseDraws = nullptr) noexcept
    {
        flushPending(); // the updates of the silent periods before the note come first, as they did
        if (randomPhase == 0.0f && phaseDraws == nullptr)
        {
            const double p = startPhase;
            std::fill_n (phase, kMaxVoices, static_cast<uint32_t> ((p - std::floor (p)) * 4294967296.0));
            for (int i = 0; i < kMaxVoices; ++i)
                rng.next(); // the next oscillator must see the same stream
        }
        else
            for (int i = 0; i < kMaxVoices; ++i)
            {
                const float voiceDraw = rng.uni(); // keep the draw order of unrelated voice sources
                const double p = phaseDraws != nullptr ? startPhase + static_cast<double> (randomPhase) * phaseDraws[i]
                                                       : startPhase + randomPhase * voiceDraw;
                phase[i] = static_cast<uint32_t> ((p - std::floor (p)) * 4294967296.0);
            }
        havePrev = false;
        haveLast = false;
        phaseModAppliedInc = 0.0f;
        wtFadeOld = nullptr;
        for (auto& m : mipLevel)
            m = -1;
        morphAge = kMorphRebuild;
        for (auto& k : morphKeyOk)
            k = false;
        for (auto& k : morphLastKeyOk)
            k = false;
        for (auto& f : frameIdx)
            f = -1;
        for (auto& fs : filterState)
            for (auto& x : fs)
                x = 0.0f;
        for (auto& s : syncWrap)
            s = 0.0f;
        if (! goesOn_)
        {
            resetClassicOutput();
            clearDecimatorHistory();
            subOutput = {};
        }
    }

    /** A mono voice that a new note takes over: the next start () keeps what the output filters hold, or the output would drop to zero for their length. */
    void goOn (bool on) noexcept { goesOn_ = on; }

    /** The phase increment of voice n in cycles per sample. Cache the reference pitch with the sample rate. */
    float voiceInc (int n, float semis, double nyq, double sampleRate) noexcept
    {
        const bool keep = n < kMaxVoices;
        const double rateKey = sampleRate / classicwt::kReferenceA4;
        if (!reference_ && keep && haveFreq[n] && freqSemis[n] == semis && incRate[n] == rateKey)
            return freqInc[n];
        const double f = classicwt::kReferenceA4 * std::exp2 ((static_cast<double> (semis) - 69.0) / 12.0);
        const float inc = static_cast<float> (classicwt::cyclesPerSample (std::min (f, nyq), sampleRate));
        if (keep)
        {
            freqSemis[n] = semis;
            freqInc[n] = inc;
            incRate[n] = rateKey;
            haveFreq[n] = true;
        }
        return inc;
    }

    /** Computes the per voice frequencies, levels and pans of the period that ends now (call once per control period). The layout follows
        voices come in left / right pairs (an odd count has a single centre voice), the pair i is detuned by
        P (t, curve) of the outermost range, sharp and flat alternate, amplitudes by the blend law with power normalisation, then the stereo spread. */
    void update (const OscTick& t, double sampleRate, Rng& rng) noexcept
    {
        oscTouched = true;
        flushPending();
        // a running table crossfade goes on by one control period, also when the tick is the one of the period before
        if (wtFadeOld != nullptr && (wtFadePos += kControlPeriod) >= tableFadeSamples_)
            wtFadeOld = nullptr;
        const Wavetable* const prevWt = tick.wt;
        const bool prevSub = tick.sub;
        if (!havePrev || t.jump || !bandOnly (tick))
            bandLevel = t.level;
        prevBandPanL = bandPanL;
        prevBandPanR = bandPanR;
        const bool prevAudible = havePrev && lastT.active && lastT.level > 0.0f;
        // A new note takes its ramp endpoints from the freshly computed lanes.
        // On a steady tick only the first repeat has to close the preceding ramp.
        if (havePrev && !lanesSettled)
        {
            prevCount = curCount;
            for (int i = 0; i < kMaxVoices; ++i)
            {
                prevInc[i] = curInc[i] - phaseModAppliedInc;
                prevGainL[i] = curGainL[i];
                prevGainR[i] = curGainR[i];
                prevFrameOf[i] = curFrameOf[i];
            }
            for (int s = 0; s < 2; ++s)
            {
                std::copy_n (curWarpA[s], kMaxVoices, prevWarpA[s]);
                prevWarpTop[s] = curWarpTop[s];
            }
        }
        prevFrame = curFrame;
        // the same inputs as the previous period (the usual case of a held note): the voices below would be computed again to the same values
        // (equal bytes are the common case and cost one compare; ticks that differ in bytes only by the sign of a zero still take the field by field compare, as before)
        if (phaseModAppliedInc == 0.0f
            && haveLast && lastRate == sampleRate && ((!reference_ && std::memcmp (&t, &lastT, sizeof (OscTick)) == 0) || sameOscTick (t, lastT)))
        {
            lanesSettled = true;
            silentPitchValid = true;
            return;
        }
        // The middle lane has no unison offset beyond the stack. When pitch is the
        // only input that changed, its gains, frame and warp amounts remain valid.
        constexpr auto afterPitch = offsetof (OscTick, frame);
        if (havePrev && haveLast && !reference_ && (!t.jump || lanesSettled) && t.active && t.level > 0.0f && t.wt != nullptr
            && t.voices == 1 && curCount == 1 && lastRate == sampleRate && phaseModAppliedInc == 0.0f
            && t.wt == lastT.wt && t.remap == lastT.remap
            && std::memcmp (reinterpret_cast<const unsigned char*> (&t) + afterPitch,
                            reinterpret_cast<const unsigned char*> (&lastT) + afterPitch, sizeof (OscTick) - afterPitch) == 0)
        {
            const float stack = unison::stackSemis (t.stack, 0, t.stackRepeat);
            const float inc = voiceInc (0, t.semis + stack, 0.5 * sampleRate, sampleRate);
            std::fill_n (curInc, kMaxVoices, inc);
            lastT.semis = tick.semis = t.semis;
            if (t.jump)
                std::fill_n (prevInc, kMaxVoices, inc);
            lanesSettled = t.jump;
            silentPitchValid = true;
            return;
        }
        lanesSettled = false;
        float pmInc = 0.0f;
        double pmDeltaTurns = 0.0;
        if (! t.sub && haveLast && !sameBits (t.startPhase, lastT.startPhase))
        {
            pmDeltaTurns = static_cast<double> (t.startPhase) - static_cast<double> (lastT.startPhase);
            pmInc = static_cast<float> (pmDeltaTurns * (1.0 / static_cast<double> (kControlPeriod)));
        }
        lastT = t;
        lastRate = sampleRate;
        haveLast = true;
        silentPitchValid = true;
        tick = t;
        if (t.jump || !t.active || !(t.level > 0.0f) || t.wt == nullptr)
            wtFadeOld = nullptr;
        else if (tableFadeSamples_ > 0 && prevAudible && prevWt != nullptr && prevWt != t.wt)
        {
            // A table switch: the old table stays where each lane read it (prevFrameOf is the position at the end of the period before; a stepped table: the frame it was on) and is
            // crossfaded into the new one over tableFadeSamples_. (A switch that comes while a crossfade runs starts a new one from the table that was coming in: SynthEngine hands the
            // voices no second switch before the first one is over, see tableSwitchHold.)
            wtFadeOld = prevWt;
            wtFadePos = 0;
            const int oldFrames = prevWt->numFrames();
            for (int i = 0; i < kMaxVoices; ++i)
            {
                float pos = 0.0f;
                if (oldFrames >= 2)
                {
                    if (t.smooth)
                        pos = smoothFrame (prevFrameOf[i], oldFrames, prevSub);
                    else
                    {
                        const int fallbackOld = steppedFrame (prevFrameOf[i], oldFrames, prevSub);
                        pos = static_cast<float> (std::clamp (frameIdx[i] < 0 ? fallbackOld : frameIdx[i], 0, oldFrames - 1));
                    }
                }
                wtFadeOldPos[i] = pos;
            }
        }
        bool newWarp[2];
        for (int s = 0; s < 2; ++s)
        {
            tick.warpSrc[s] = warpCrossSource (t.warp[s]);
            tick.warp[s] = warpFamily (t.warp[s]);
            newWarp[s] = tick.warp[s] != prevWarpType[s];
            prevWarpType[s] = tick.warp[s];
            curWarpTop[s] = std::clamp (t.warpAmount[s] + 0.5f * std::fabs (t.warpSpread[s]), 0.0f, 1.0f);
        }
        const int U = std::clamp (t.voices, 1, kMaxVoices);
        const bool odd = (U & 1) != 0;
        const int pairs = (U + 1) / 2;
        const double nyq = 0.5 * sampleRate;
        float ac = 1.0f, ad = 0.0f; // amplitudes of the centre pair and of the others
        // stereo spread: own channel a, other channel b (the sub: equal power)
        const float w = clamp01 (t.spread);
        float sa, sb;
        if (t.sub)
        {
            sa = std::sin (kPif * 0.5f * (0.5f + 0.5f * w));
            sb = std::sin (kPif * 0.5f * (1.5f + 0.5f * w));
        }
        else
        {
            // the unison law: a measured gain per voice count, centre and outer gains on the blend axis, the own / other channel gains of the spread
            using namespace classicunison;
            const float b = clamp01 (t.blend);
            const float own = interp (kOwn, kSpreadAt, 7, w), other = interp (kOther, kSpreadAt, 7, w), total = own + other;
            const float g = kG[U];
            sa = own / total;
            sb = other / total;
            if (U == 1)
            {
                ac = 1.0f;
                ad = 0.0f;
            }
            else
            {
                ac = g * (U == 2 ? 1.0f : interp (kCentre, kBlendAt, 11, b)) * (odd ? 1.0f : total);
                ad = g * interp (kOuter, kBlendAt, 11, b) * total;
            }
        }
        // oscillator pan, 0 dB at the centre; the left lane takes the pan of the left channel, the right lane that of the right one
        const float panL = classicunison::panLeft (t.pan), panR = classicunison::panRight (t.panRight);
        const int bump = odd ? 0 : 1;
        const float divisor = static_cast<float> (std::max (1, U - 1));
        // the detune offset of each pair depends on the voice count, the mode, the curve and the range only (not on pitch, frame, level or pan)
        const bool offHit = !reference_ && offOk && offU == U && offMode == t.mode && offSub == t.sub && sameBits (offCurve, t.curve) && sameBits (offRange, t.detuneSemis);
        if (!offHit)
        {
            offU = static_cast<uint8_t> (U);
            offMode = static_cast<uint8_t> (t.mode);
            offSub = t.sub;
            offCurve = t.curve;
            offRange = t.detuneSemis;
            offOk = !reference_;
        }
        int n = 0;
        auto addVoice = [&] (float semisOffTotal, float amp, float gainL, float gainR, int rank) noexcept
        {
            curInc[n] = voiceInc (n, t.semis + semisOffTotal, nyq, sampleRate);
            if (U == 1 && bandOnly (t))
            {
                bandPanL = amp * gainL * panL;
                bandPanR = amp * gainR * panR;
                if (!havePrev || t.jump)
                {
                    prevBandPanL = bandPanL;
                    prevBandPanR = bandPanR;
                }
            }
            curGainL[n] = amp * gainL * panL * t.level;
            curGainR[n] = amp * gainR * panR * t.level;
            if (rank == 0)
                modulatorLane = n;
            curFrameOf[n] = std::clamp (t.frame + t.frameSpread * unison::frameShare (rank), 0.0f, 1.0f);
            for (int s = 0; s < 2; ++s)
                curWarpA[s][n] = std::clamp (t.warpAmount[s] + t.warpSpread[s] * unison::warpShare (rank), 0.0f, 1.0f);
            ++n;
        };
        for (int i = 0; i < pairs; ++i)
        {
            const float amp = i == 0 ? ac : ad;
            if (odd && i == 0)
            {
                addVoice (unison::stackSemis (t.stack, 0, t.stackRepeat), amp, sa + sb, sa + sb, U / 2);
                continue;
            }
            float tt = (static_cast<float> (2 * i + bump)) / divisor;
            tt = std::clamp (tt, 0.0f, 1.0f);
            if (!offHit)
                for (int side = 0; side < 2; ++side)
                    offValue[2 * i + side] = powerShape (unison::modeShape (tt, t.mode, detuneDraw[2 * i + side]), t.curve) * t.detuneSemis;
            const bool leftFlat = unison::leftIsFlat (i, U);
            const float leftSemis = leftFlat ? -offValue[2 * i] : offValue[2 * i], rightSemis = leftFlat ? offValue[2 * i + 1] : -offValue[2 * i + 1];
            const float stackL = unison::stackSemis (t.stack, unison::stackStep (i, U, leftFlat), t.stackRepeat);
            const float stackR = unison::stackSemis (t.stack, unison::stackStep (i, U, ! leftFlat), t.stackRepeat);
            addVoice (stackL + leftSemis, amp, sa, sb, unison::pitchRank (i, U, leftFlat));   // the left channel voice
            addVoice (stackR + rightSemis, amp, sb, sa, unison::pitchRank (i, U, ! leftFlat));    // the right channel voice
        }
        curCount = n;
        prevModulatorGain = curModulatorGain;
        curModulatorGain = 0.5f * (panL + panR) * t.level;
        if (!havePrev || t.jump)
            prevModulatorGain = curModulatorGain;
        for (int i = n; i < kMaxVoices; ++i)
        {
            curGainL[i] = curGainR[i] = 0.0f;
            curInc[i] = curInc[0];
            curFrameOf[i] = curFrameOf[0];
            curWarpA[0][i] = curWarpA[0][0];
            curWarpA[1][i] = curWarpA[1][0];
        }
        phaseModAppliedInc = 0.0f;
        if (pmInc != 0.0f)
        {
            bool incSafe = true;
            for (int i = 0; i < curCount && incSafe; ++i)
                if (curInc[i] + pmInc < 0.0f)
                    incSafe = false;
            if (incSafe && havePrev && !t.jump)
                for (int i = 0; i < prevCount && incSafe; ++i)
                    if (prevInc[i] + pmInc < 0.0f)
                        incSafe = false;
            if (incSafe)
            {
                for (int i = 0; i < kMaxVoices; ++i)
                    curInc[i] += pmInc;
                if (havePrev && !t.jump)
                    for (int i = 0; i < prevCount; ++i)
                        prevInc[i] += pmInc;
                phaseModAppliedInc = pmInc;
            }
            else
            {
                const double w = pmDeltaTurns - std::floor (pmDeltaTurns);
                const uint32_t shift = static_cast<uint32_t> (w * 4294967296.0);
                for (int i = 0; i < curCount; ++i)
                    phase[i] += shift;
            }
        }
        curFrame = t.frame;
        if (t.jump)
            prevFrame = curFrame;
        if (!havePrev || t.jump)
        {
            for (int i = 0; i < kMaxVoices; ++i)
            {
                prevInc[i] = curInc[i];
                prevGainL[i] = curGainL[i];
                prevGainR[i] = curGainR[i];
                prevFrameOf[i] = curFrameOf[i];
            }
            newWarp[0] = newWarp[1] = true;
            prevCount = curCount;
            lanesSettled = phaseModAppliedInc == 0.0f;
            havePrev = true;
        }
        for (int s = 0; s < 2; ++s)
            if (newWarp[s]) // another warp starts at its own amount
            {
                std::copy_n (curWarpA[s], kMaxVoices, prevWarpA[s]);
                prevWarpTop[s] = curWarpTop[s];
            }
        (void) rng;
    }

    /** The update of a silent period, put off. The caller (Voice::tick) calls this before update () / updateMorph () for an oscillator whose level of the period is 0 (or that is
        off); true = it was put off and the caller must not call them, false = the caller does as before.
        What a silent period does in the old code: render () returns at once for a level <= 0 (zeros, no phase, no morph age, no cross memory), so the output is exactly zero; the
        only things that change are what update () and updateMorph () compute from the tick, and there the last tick wins: the prev arrays of the next period are the cur arrays of
        the last silent tick, and cur is a function of the tick alone (the caches are keyed on their inputs), so replaying the LAST silent tick (update () and, for the oscillators
        that call it, updateMorph ()) before the next live update gives the very state the whole run of silent periods would have. The one side effect that a silent period has
        and that a later one does not overwrite is morphAge = 0 of an inactive morph, which is done here at once. A period that would build a morph cycle (a new note, or an age that
        reached the rebuild period) is not put off, so every build happens when it did and with its own tick. `withMorph`: the caller calls updateMorph () after update (). */
    bool deferSilent (const OscTick& t, double sampleRate, bool withMorph, bool firstOfNote) noexcept
    {
        if (reference_ || !(t.level <= 0.0f))
            return false;
        if (! t.sub && t.active && t.wt != nullptr)
            return false; // The classic oscillator needs the current increments to track phase through zero level.
        if (withMorph)
        {
            if (firstOfNote)
                return false;
            if (t.wt != nullptr && !morphBuf.empty() && ((t.morphType != kMorphNone && t.wt->spectrumReady()) || bandOnly (t)))
            {
                if (!morphActive || morphAge >= (t.lowMorph ? kMorphRebuildLow : kMorphRebuild))
                    return false;
            }
            else
            {
                morphActive = false; // updateMorph () of an inactive morph
                morphAge = 0;
            }
        }
        pendingTick = t;
        pendingRate = sampleRate;
        pendingMorph = withMorph;
        pending = true;
        silentPitchValid = false;
        wtFadeOld = nullptr;
        return true;
    }

    /** Keeps unison count and frequency increments current when an active oscillator's voice output is muted. */
    bool deferSilentVoice (const OscTick& t, double sampleRate, bool withMorph) noexcept
    {
        if (reference_ || !t.active || t.wt == nullptr || t.level <= 0.0f)
            return false;
        if (! t.sub && (phaseModAppliedInc != 0.0f || (haveLast && !sameBits (t.startPhase, lastT.startPhase))))
            return false;
        lanesSettled = false; // a silent pitch update writes the increment lanes separately
        const bool refOk = pending || haveLast;
        const OscTick& refT = pending ? pendingTick : lastT;
        const double refR = pending ? pendingRate : lastRate;
        const bool pitchHit = silentPitchValid && refOk && refR == sampleRate
            && refT.voices == t.voices && sameBits (refT.semis, t.semis)
            && refT.stack == t.stack && refT.stackRepeat == t.stackRepeat
            && refT.mode == t.mode && sameBits (refT.curve, t.curve)
            && sameBits (refT.detuneSemis, t.detuneSemis);
        if (pitchHit)
        {
            prevCount = curCount;
            for (int i = 0; i < curCount; ++i)
                prevInc[i] = curInc[i];
        }
        else
        {
            const int oldCount = curCount;
            float oldInc[kMaxVoices];
            for (int i = 0; i < oldCount; ++i)
                oldInc[i] = curInc[i];
            const int U = std::clamp (t.voices, 1, kMaxVoices);
            const double nyq = 0.5 * sampleRate;
            const int firstPair = U & 1;
            const int pairs = (U + 1) / 2;
            const int bump = 1 - firstPair;
            const float divisor = static_cast<float> (std::max (1, U - 1));
            const bool offHit = offOk && offU == U && offMode == t.mode && offSub == t.sub && sameBits (offCurve, t.curve) && sameBits (offRange, t.detuneSemis);
            if (!offHit)
            {
                offU = static_cast<uint8_t> (U);
                offMode = static_cast<uint8_t> (t.mode);
                offSub = t.sub;
                offCurve = t.curve;
                offRange = t.detuneSemis;
                offOk = true;
            }
            auto writeInc = [&] (int lane, float semisOffTotal) noexcept
            {
                curInc[lane] = voiceInc (lane, t.semis + semisOffTotal, nyq, sampleRate);
            };
            if (firstPair != 0)
                writeInc (0, unison::stackSemis (t.stack, 0, t.stackRepeat));
            for (int i = firstPair; i < pairs; ++i)
            {
                float tt = (static_cast<float> (2 * i + bump)) / divisor;
                tt = std::clamp (tt, 0.0f, 1.0f);
                if (!offHit)
                    for (int side = 0; side < 2; ++side)
                        offValue[2 * i + side] = powerShape (unison::modeShape (tt, t.mode, detuneDraw[2 * i + side]), t.curve) * t.detuneSemis;
                const bool leftFlat = unison::leftIsFlat (i, U);
                const float leftSemis = leftFlat ? -offValue[2 * i] : offValue[2 * i], rightSemis = leftFlat ? offValue[2 * i + 1] : -offValue[2 * i + 1];
                // Pair indices end at (U - 1) / 2, so the last right lane is U - 1.
                const int leftLane = 2 * i - firstPair;
                writeInc (leftLane, unison::stackSemis (t.stack, unison::stackStep (i, U, leftFlat), t.stackRepeat) + leftSemis);
                writeInc (leftLane + 1, unison::stackSemis (t.stack, unison::stackStep (i, U, ! leftFlat), t.stackRepeat) + rightSemis);
            }
            curCount = U;
            for (int i = U; i < kMaxVoices; ++i)
                curInc[i] = curInc[0];
            if (!havePrev || t.jump)
            {
                prevCount = curCount;
                for (int i = 0; i < kMaxVoices; ++i)
                    prevInc[i] = curInc[i];
            }
            else
            {
                prevCount = oldCount;
                for (int i = 0; i < oldCount; ++i)
                    prevInc[i] = oldInc[i];
            }
            silentPitchValid = true;
        }
        pendingTick = t;
        pendingRate = sampleRate;
        pendingMorph = withMorph;
        pending = true;
        wtFadeOld = nullptr;
        return true;
    }

    /** Advances oscillator phases across `[t0, t0 + n)` when the voice output is muted without computing waveshapes/morph/filters. */
    void advanceSilentPhases (int t0, int n, int framesInTick = kControlPeriod) noexcept
    {
        if (n <= 0)
            return;
        const OscTick& eff = pending ? pendingTick : tick;
        if (!eff.active || eff.wt == nullptr || (eff.level <= 0.0f && eff.sub))
            return;
        if (morphActive && t0 + n >= framesInTick)
            morphAge += framesInTick;
        const int count = std::max (curCount, prevCount);
        const float invP = framesInTick == kControlPeriod ? 1.0f / kControlPeriod : 1.0f / static_cast<float> (framesInTick);
        for (int v = 0; v < count; ++v)
        {
            if (prevInc[v] == curInc[v])
            {
                const double adv = static_cast<double> (curInc[v]) * 4294967296.0 * n;
                const uint32_t wraps = static_cast<uint32_t> (adv * (1.0 / 4294967296.0));
                phase[v] += static_cast<uint32_t> (adv - static_cast<double> (wraps) * 4294967296.0);
            }
            else
            {
                uint32_t ph = phase[v];
                for (int k = 0; k < n; ++k)
                    ph += static_cast<uint32_t> (lerp (prevInc[v], curInc[v], static_cast<float> (t0 + k + 1) * invP) * 4294967296.0f);
                phase[v] = ph;
            }
        }
    }

    /** Clears filter and decimator history so waking from a skipped silent voice cannot emit stale state. */
    void resetDspState() noexcept
    {
        for (auto& fs : filterState)
            for (auto& x : fs)
                x = 0.0f;
        for (auto& s : syncWrap)
            s = 0.0f;
        resetClassicOutput();
        clearDecimatorHistory();
        subOutput = {};
    }

    /** Back to the state of a new oscillator (the morph buffers stay allocated). */
    void clearState() noexcept
    {
        if (!oscTouched)
            return;
        // The cycles stay as they are: the first updateMorph () of the note builds or fetches its own (resetMorph), and render () reads that one alone (morphHeld).
        // In place: the same state as `*this = WtOsc()`, without building a 9 KB temporary and copying it over the object.
        auto mb = std::move (morphBuf);
        auto* const msPtr = morphScratchPtr;
        auto ms = std::move (ownedMorphScratch);
        auto hist = std::move (history);
        const int hv = historyVoices;
        const bool dirty = historyDirty || classicPlainDirty;
        this->~WtOsc();
        ::new (static_cast<void*> (this)) WtOsc();
        morphBuf = std::move (mb);
        morphScratchPtr = msPtr;
        ownedMorphScratch = std::move (ms);
        history = std::move (hist);
        historyVoices = hv;
        if (dirty)
            std::fill (history.begin(), history.end(), 0.0f);
    }

    /** Prepares the buffers of the spectral morph (allocates; call from prepare ()). */
    void prepareMorph (MorphScratch* sharedScratch = nullptr, int maxUnison = kMaxVoices, bool allocMorphBuf = true)
    {
        if (allocMorphBuf && morphBuf.empty())
            morphBuf = makeMorphBuf();

        if (sharedScratch != nullptr)
        {
            morphScratchPtr = sharedScratch;
            ownedMorphScratch.reset();
        }
        else if (morphScratchPtr == nullptr)
        {
            ownedMorphScratch = std::make_unique<MorphScratch>();
            morphScratchPtr = ownedMorphScratch.get();
        }

        historyVoices = std::clamp (maxUnison, 1, kMaxVoices);
        const size_t targetHistorySize = static_cast<size_t> (2 * classicwt::kPlainHistory);
        if (history.size() != targetHistorySize)
        {
            history.assign (targetHistorySize, 0.0f);
            historyDirty = false;
            classicPlainDirty = false;
        }
    }

    static std::vector<float> makeMorphBuf()
    {
        return std::vector<float> (static_cast<size_t> (kMorphGroups) * 2 * kMorphStride, 0.0f);
    }

    void ensureMorphBuf()
    {
        if (morphBuf.empty())
            morphBuf = makeMorphBuf();
    }

    void adoptMorphBuf (std::vector<float>&& buf) noexcept
    {
        if (morphBuf.empty() && !buf.empty())
            morphBuf = std::move (buf);
    }

    bool hasMorphBuf() const noexcept { return !morphBuf.empty(); }

    /** The heap memory owned by this oscillator for morphing and oversampling. */
    size_t morphOwnedBytes() const noexcept
    {
        return (morphBuf.size() + history.size()) * sizeof (float) + (ownedMorphScratch ? sizeof (MorphScratch) : 0);
    }

    /** The stagger of the morph rebuilds: `n` = morphStaggerSeed (note serial, oscillator index) (Voice::tick, at the note start). The voices of a
        chord start in the same control period; without a stagger all of them rebuild their morph cycle in the same period (one block in four at tier low carried every build). The build of
        the first period of a note is unchanged; after it the morph age starts at `morphStaggerSlot (n, P) * kControlPeriod` instead of 0 (P = the rebuild period in control periods: 16 at
        tier low, 6 otherwise), so the voice's next build comes that many periods earlier and from then on every P periods as before. 0 (the default) is the old schedule. */
    void setMorphStagger (uint32_t n) noexcept { morphStagger = n; }
    /** The stagger seed of oscillator `osc` (0 .. 3) of the note with serial `serial` (the engine's note counter: the notes of a chord have consecutive serials): serial + 4 osc. The notes of a
        chord give consecutive seeds on each oscillator; a chord of 8 notes with one morph oscillator, or of 4 notes with two (oscillators 1 and 2: seeds s .. s + 7), gives 8 consecutive seeds. */
    static uint32_t morphStaggerSeed (uint32_t serial, int osc) noexcept { return serial + 4u * static_cast<uint32_t> (osc); }
    /** The slot (0 .. P - 1) of seed `n`: one of the 8 evenly spaced places k P / 8 (rounded down; with P = 6 two pairs of seeds share a period), in the order k = 0, 2, 4, 6, 1, 3, 5, 7 of n mod 8 (n mod 4 picks the quarter of the
        rebuild period, n / 4 mod 2 half a quarter later). Any 8 consecutive seeds take all 8 slots, so the 8 voices of a chord rebuild in every second period at tier low (P = 16: the same number of builds in every block of 2, 4 or 8 periods (64, 128, 256 samples), wherever the chord starts inside a block. 4 consecutive seeds that begin at a
        multiple of 4 take the four quarters; other runs are spread less evenly (4 notes from another seed: at most 2 builds in a block of 4 periods against 4 without the stagger). No
        mapping can be flat for every run length and every start (a block of 4 periods holds the same count at every alignment only if the slots are whole residue classes mod 4), so it
        is made exact for the chord of 8. */
    static int morphStaggerSlot (uint32_t n, int P) noexcept
    {
        static constexpr int kOrder[8] = { 0, 2, 4, 6, 1, 3, 5, 7 };
        return kOrder[n & 7u] * P / 8;
    }

    /** The tick reads its table as exact band limited cycles (OscTick::exactBand) through the morph machinery, with no spectral morph. */
    static bool bandOnly (const OscTick& t) noexcept { return t.exactBand && t.morphType == kMorphNone; }

    /** The lanes of an exact band cycle in groups of near pitches (a group spans less than 1.1 in frequency, the last one takes the rest): each group reads the cycle with the harmonics that
        its highest lane allows, so a unison stack keeps the upper harmonics of its low voices. Sets laneGroup and the highest increment of every group, returns the number of groups. */
    int groupLanesByPitch (float* top) noexcept
    {
        const int count = std::max (1, curCount);
        int order[kMaxVoices];
        for (int v = 0; v < count; ++v)
        {
            int i = v;
            for (; i > 0 && curInc[order[i - 1]] > curInc[v]; --i)
                order[i] = order[i - 1];
            order[i] = v;
        }
        int g = 0;
        float base = curInc[order[0]];
        for (int i = 0; i < count; ++i)
        {
            const float inc = curInc[order[i]];
            if (inc > 1.1f * base && g + 1 < kMorphGroups)
            {
                ++g;
                base = inc;
            }
            laneGroup[order[i]] = static_cast<uint8_t> (g);
            top[g] = inc;
        }
        std::fill (laneGroup + count, laneGroup + kMaxVoices, static_cast<uint8_t> (g)); // lanes that come before the next build read the narrowest cycle
        return g + 1;
    }

    /** Called once per control period (after update ()): rebuilds the morphed cycles every kMorphRebuild samples (kMorphRebuildLow at tier low), staggered per voice (setMorphStagger ()).
        When `tick.wt->spectrumReady ()` is false (spectrum still building on the background thread), morphActive stays false and render () plays the plain wavetable until ready. */
    void updateMorph (double sampleRate, bool firstOfNote, MorphCache* cache = nullptr) noexcept
    {
        const bool wasMorphActive = morphActive;
        morphActive = tick.wt != nullptr && !morphBuf.empty() && ((tick.morphType != kMorphNone && tick.wt->spectrumReady()) || bandOnly (tick));
        if (!morphActive)
        {
            morphAge = 0;
            return;
        }
        const bool resetMorph = firstOfNote || !wasMorphActive;
        const bool octaveTable = octaveTables();
        if (!resetMorph && octaveTop[0][morphNewSlot[0]] != 0 && !octaveTable)
            // the lanes at the host rate that take over read whole cycles
            for (int g = 0; g < morphGroups; ++g)
            {
                uint16_t& top = octaveTop[g][morphNewSlot[g]];
                if (top != 0)
                    expandOctaveTable (octavePacked (g, morphNewSlot[g]) + classicwt::kOctaveLead, top, morphNew (g), *morphScratchPtr);
                top = 0;
                morphHeld[g] = true;
                morphLastKeyOk[g] = false;
            }
        const int rebuildEvery = tick.lowMorph ? kMorphRebuildLow : kMorphRebuild;
        if (resetMorph)
            morphAge = rebuildEvery; // build now, no cross-fade from stale data
        else if (!tick.lowMorph && (!sameBits (builtFrame, tick.frame) || !sameBits (builtAmount, tick.morphAmount)) && std::all_of (morphHeld, morphHeld + morphGroups, [] (bool h) { return h; }))
            morphAge = rebuildEvery; // the cycles stood still: a change starts its cross-fade at once
        if (morphAge >= rebuildEvery)
        {
            const Wavetable& wt = *tick.wt;
            const int pairs = (curCount + 1) / 2;
            float groupTop[kMorphGroups] = {}; // exact band cycles: the highest increment of each pitch group
            const int groups = bandOnly (tick) ? groupLanesByPitch (groupTop) : (tick.lowMorph && tick.shareMorph ? 1 : std::min (kSpreadGroups, std::max (1, pairs)));
            const int groupsBefore = morphGroups;
            morphGroups = groups;
            const bool warped = usesWarpDecimator();
            // Build to the carrier's sample rate. The output decimator also receives
            // the partials in its transition band just above host Nyquist.
            const float nyq = static_cast<float> (warped ? sampleRate
                                                          : (singleBandCarrier() ? sampleRate : 0.5 * sampleRate));
            float fmax = 1.0f, incMax = 0.0f;
            for (int v = 0; v < curCount; ++v)
            {
                fmax = std::max (fmax, curInc[v] * static_cast<float> (sampleRate));
                incMax = std::max (incMax, curInc[v]);
            }
            const int bandLimit = static_cast<int> (nyq / fmax);
            int K = std::min (Wavetable::kHarmonics - 1, bandLimit);
            for (int g = 0; g < groups; ++g)
            {
                const float spreadShift = groups > 1 && !bandOnly (tick) ? tick.morphSpread * 2.0f * static_cast<float> (g) / static_cast<float> (groups - 1) : 0.0f;
                const float framePos = tick.smooth && wt.numFrames() > 0
                    ? smoothFrame (tick.frame, wt.numFrames(), tick.sub)
                    : (bandOnly (tick) && wt.numFrames() > 0 ? static_cast<float> (steppedFrame (tick.frame, wt.numFrames(), tick.sub))
                                                              : tick.frame * static_cast<float> (std::max (wt.numFrames() - 1, 0)));
                MorphCache::Key key;
                key.wt = &wt;
                key.framePos = framePos;
                key.m = clamp01 (tick.morphAmount + spreadShift);
                key.phaseInc = tick.morphType == kMorphVocode ? incMax : 0.0f; // only Vocode reads the phase increment (buildMorphCycle): the other types share their cycles across pitches of the same band limit
                key.type = octaveTable ? kClassicOctaveCycleType : (bandOnly (tick) ? kBandCycleType : tick.morphType);
                int groupK = K;
                if (bandOnly (tick))
                {
                    // Sync reads the table that many times faster; the other warps keep the limit of the pitch, and Pulse has none
                    float rate = 1.0f;
                    for (int slot = 0; slot < 2; ++slot)
                        if (tick.warp[slot] == kWarpSync)
                            rate *= warpBandwidthFactor (kWarpSync, tick.warpAmount[slot]);
                    const int limit = pulseWarp() ? Wavetable::kHarmonics : static_cast<int> (nyq / std::max (1.0f, rate * groupTop[g] * static_cast<float> (sampleRate)));
                    groupK = std::min (Wavetable::kHarmonics - 1, limit);
                    if (octaveTable)
                        for (groupK = 1; groupK < Wavetable::kHarmonics && 2 * groupK <= limit;)
                            groupK *= 2;
                }
                key.maxHarmonic = groupK;
                key.hostRate = sampleRate;
                key.fast = tick.lowMorph;
                // A held morph (this group's last cycle was built from the very same arguments, and nothing has written its buffer since): buildMorphCycle () is a function of its arguments
                // alone, so the rebuild would give the cycle that is already in the new buffer, and the old buffer (the previous new one) would hold the same samples. Then the cross-fade
                // is lerp (y, y, w) = y + (y - y) * w = y exactly, so nothing is rebuilt and render () reads the one cycle (morphHeld).
                if (!reference_ && !resetMorph && morphLastKeyOk[g] && sameMorphKey (morphLastKey[g], key))
                {
                    morphHeld[g] = true;
                    continue;
                }
                if (!resetMorph)
                {
                    if (reference_ && !octaveTable)
                        std::copy (morphNew (g) - 1, morphNew (g) - 1 + kMorphStride, morphOld (g) - 1); // the previous "new" buffer becomes the old one
                    else
                        morphNewSlot[g] ^= 1; // the same without the copy: the two buffers swap roles, and the new one is written in full below
                }
                float* a = morphOld (g);
                float* b = morphNew (g);
                octaveTop[g][morphNewSlot[g]] = octaveTable ? static_cast<uint16_t> (groupK) : 0;
                if (resetMorph || g >= groupsBefore)
                    octaveTop[g][morphNewSlot[g] ^ 1] = octaveTop[g][morphNewSlot[g]];
                if (g > 0 && spreadShift == 0.0f && ! bandOnly (tick))
                {
                    // no morph spread: every group asks for the same cycle, so the first one is copied (the same samples, built once)
                    const float* first = morphNew (0);
                    std::copy (first - 1, first - 1 + kMorphStride, b - 1);
                }
                else
                {
                    // a morph that moves (this build asks for another frame or amount than the last one of this oscillator) never asks for the same cycle again: only a cycle of a
                    // held morph is stored for the other voices of a chord (the cache only saves time: a hit has the samples of a build)
                    const bool moving = morphKeyOk[g] && (!sameBits (morphKeyFrame[g], framePos) || !sameBits (morphKeyM[g], key.m));
                    morphKeyOk[g] = true;
                    morphKeyFrame[g] = framePos;
                    morphKeyM[g] = key.m;
                    float* const cycle = b - 1;
                    const int length = octaveTable ? 2 * groupK + classicwt::kOctaveGuard : kCycleStride;
                    if (cache == nullptr || !cache->fetch (key, cycle, length))
                    {
                        SB_SECTION (sections::oscMorphBuild);
                        if (morphScratchPtr != nullptr)
                        {
                            if (octaveTable)
                            {
                                buildOctaveTable (wt, framePos, groupK, cycle + classicwt::kOctaveLead, *morphScratchPtr, cache);
                                classicwt::wrapOctaveTable (cycle, 2 * groupK);
                            }
                            else if (bandOnly (tick))
                                buildBandCycle (wt, framePos, groupK, b, *morphScratchPtr);
                            else
                                buildMorphCycle (wt, framePos, true, tick.morphType, key.m, K, incMax, sampleRate, b, *morphScratchPtr, tick.lowMorph, tick.scalarWarp, reference_);
                        }
                        if (cache != nullptr && (reference_ || !moving))
                            cache->store (key, cycle, length);
                    }
                }
                if (reference_)
                {
                    if (resetMorph || g >= groupsBefore)
                        std::copy (b - 1, b - 1 + kMorphStride, a - 1);
                }
                else
                {
                    morphLastKey[g] = key;
                    morphLastKeyOk[g] = true;
                    morphHeld[g] = resetMorph || g >= groupsBefore; // a new note: after the first build the old and the new cycle are the same, so the old one is not written and the new one is read alone
                }
            }
            // after the build of the first period the old and the new cycle are the same (the weight of the cross-fade does not matter): the age starts at the voice's slot, so its next build
            // comes that many periods earlier, and the builds of a chord's voices fall in different periods
            builtFrame = tick.frame;
            builtAmount = tick.morphAmount;
            morphAge = resetMorph ? morphStaggerSlot (morphStagger, rebuildEvery / kControlPeriod) * kControlPeriod : 0;
        }
    }

    /** Returns true when the supplied amplitude was applied inside the two-phase output stage.
        In that case optional rawL/rawR carry the ungated host-frame carrier for source meters.
        Optional mono is the signal another oscillator reads as its warp modulator: its lowest unison voice as loud as an oscillator without unison, in front of the output filter, so it has no delay, at twice the rate:
        mono[2 k] belongs to the host sample k and mono[2 k + 1] to the middle of the way to the next one; mono[2 n] is the first sample after the call. `cross` are such signals. */
    bool render (int t0, int n, float* L, float* R, const float* const* cross, double sampleRate,
                 const float* classicAmp = nullptr, float* rawL = nullptr, float* rawR = nullptr, int framesInTick = kControlPeriod, const float* levels = nullptr, float* mono = nullptr) noexcept
    {
        if (mono != nullptr)
            std::fill_n (mono, 2 * n + 1, 0.0f);
        rawMono = nullptr;
        const bool fadingLevel = tick.level == 0.0f && tick.active && morphActive && singleBandCarrier()
            && (levels != nullptr || bandLevel > 0.0f || hasClassicAmpTail());
        const bool classic = !pending && (! tick.sub || singleBandCarrier()) && tick.wt != nullptr && (tick.level > 0.0f || fadingLevel);
        const uint8_t classicRate = (classic || (tick.sub && !pending && tick.wt != nullptr && tick.level > 0.0f)) && usesWarpDecimator() ? kOversample : 0;
        const bool plainClassic = classic && classicRate == 0 && !history.empty();
        const bool halfband = plainClassic && morphActive && singleBandCarrier();
        const uint8_t outputRate = halfband ? 1 : classicRate;
        if (!plainClassic || outputRate != classicHistoryRate)
            resetClassicOutput();
        if (outputRate != classicHistoryRate || (plainClassic && !classicPlainDirty))
        {
            // Different decimators keep different input windows in the same storage.
            clearDecimatorHistory();
            classicHistoryRate = outputRate;
        }
        if (halfband)
        {
            // one signal in front of the pan (L, and `mid` half a sample later): both sides are it times their pan, so one half band serves both
            float mid[kControlPeriod] = {};
            renderSignal (t0, n, L, R, cross, sampleRate, mid, framesInTick, levels);
            for (int s = 0; s < 2; ++s)
                if (const int cs = tick.warpSrc[s]; isProduct (tick.warp[s]))
                {
                    const float* const m = cs >= 0 && cross != nullptr ? cross[cs] : nullptr;
                    for (int k = 0; k < n; ++k)
                    {
                        const float a = lerp (prevWarpA[s][0], curWarpA[s][0], static_cast<float> (t0 + k + 1) / static_cast<float> (framesInTick));
                        L[k] *= amRmSample (tick.warp[s], s, 1.0f, a, m != nullptr ? m[2 * k] : 0.0f);
                        mid[k] *= amRmSample (tick.warp[s], s, 1.0f, a, m != nullptr ? m[2 * k + 1] : 0.0f);
                    }
                }
            float panL[kControlPeriod], panR[kControlPeriod];
            const float invP = 1.0f / static_cast<float> (framesInTick);
            for (int k = 0; k < n; ++k)
            {
                const float t = static_cast<float> (t0 + k + 1) * invP;
                panL[k] = lerp (prevBandPanL, bandPanL, t);
                panR[k] = lerp (prevBandPanR, bandPanR, t);
            }
            if (mono != nullptr)
            {
                for (int k = 0; k < n; ++k)
                {
                    const float g = 0.5f * (panL[k] + panR[k]);
                    mono[2 * k] = g * L[k];
                    mono[2 * k + 1] = g * mid[k];
                }
                mono[2 * n] = isProduct (tick.warp[0]) || isProduct (tick.warp[1]) ? 2.0f * mono[2 * n - 1] - mono[2 * n - 2] : plainNext;
            }
            if (rawL != nullptr && rawR != nullptr)
                for (int k = 0; k < n; ++k)
                {
                    rawL[k] = L[k] * panL[k];
                    rawR[k] = L[k] * panR[k];
                }
            static_assert (classicwt::kHalfbandState <= classicwt::kPlainHistory, "plain output stages share history");
            classicwt::halfbandRun (L, mid, classicAmp, n, history.data());
            for (int k = 0; k < n; ++k)
            {
                R[k] = L[k] * panR[k];
                L[k] *= panL[k];
            }
            classicPlainDirty = true;
            return classicAmp != nullptr;
        }
        bandLevel = tick.level;
        const bool decimated = usesWarpDecimator();
        rawMono = decimated ? mono : nullptr;
        wantNext = mono != nullptr && !decimated;
        haveNext = false;
        haveModulator = false;
        modulatorOut = mono;
        renderSignal (t0, n, L, R, cross, sampleRate, nullptr, framesInTick);
        modulatorOut = nullptr;
        rawMono = nullptr;
        wantNext = false;
        if (mono != nullptr && !decimated && !haveModulator)
        {
            for (int k = 0; k < n; ++k)
                mono[k] = 0.5f * (L[k] + R[k]);
            spreadModulator (mono, n, haveNext ? &plainNext : nullptr);
        }
        if (plainClassic)
        {
            const auto& plainTaps = bandOnly (tick) && morphActive ? classicwt::kWavetableTapsBand : classicwt::kWavetableTaps1;
            classicwt::filterPlain (L, n, history.data(), plainTaps);
            classicwt::filterPlain (R, n, history.data() + classicwt::kPlainHistory, plainTaps);
            classicPlainDirty = true;
        }
        if (tick.sub && subFilter && classicRate == 0)   // the same delay as the wavetables; the warp decimator has it already
            classicwt::hostRateOutput (L, R, n, false, subOutput);
        return false;
    }

    bool hasClassicAmpTail() const noexcept
    {
        if (classicHistoryRate != 1 || !classicPlainDirty)
            return false;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < classicwt::kHalfbandState; ++i)
                if (std::fabs (history[ch * classicwt::kPlainHistory + i]) > 1.0e-8f)
                    return true;
        return false;
    }

private:
    // The measured oscillator level closes 5% of the remaining gap on each
    // of the two carrier reads, before the polyphase output filter.
    float nextBandLevel (float target) noexcept
    {
        const float next = bandLevel + 0.05f * (target - bandLevel);
        bandLevel = next == bandLevel || (target == 0.0f && next < 1e-20f) ? target : next;
        return bandLevel;
    }

    bool singleBandCarrier() const noexcept
    {
        return bandOnly (tick) && curCount == 1 && prevCount == 1 && !history.empty() && plainOrProduct (tick.warp[0]) && plainOrProduct (tick.warp[1]);
    }

    /** The exact cycles are octave tables wherever two samples per host sample are read; the lanes of a plain stack at the host rate read whole cycles. */
    bool octaveTables() const noexcept { return bandOnly (tick) && (singleBandCarrier() || (usesWarpDecimator() && !pulseWarp())); }

    bool pulseWarp() const noexcept { return tick.warp[0] == kWarpPulse || tick.warp[1] == kWarpPulse; }

    bool usesWarpDecimator() const noexcept
    {
        // amplitude and ring modulation of the plain carrier multiply its two samples per host sample
        if (singleBandCarrier())
            return tick.oversample;
        return tick.oversample || tick.modulator || warpNeedsOversampling (tick.warp[0]) || warpNeedsOversampling (tick.warp[1]);
    }

    classicwt::HostRateOutput subOutput;
    bool subFilter = false;

    void clearDecimatorHistory() noexcept
    {
        if (historyDirty)
        {
            warpOut.clear();
            historyDirty = false;
        }
    }

    void resetClassicOutput() noexcept
    {
        if (classicPlainDirty)
        {
            std::fill_n (history.data(), 2 * classicwt::kPlainHistory, 0.0f);
            classicPlainDirty = false;
        }
    }

    void renderSignal (int t0, int n, float* L, float* R, const float* const* cross, double sampleRate, float* mid, int framesInTick, const float* levels = nullptr) noexcept
    {
        oscTouched = true;
        if (pending || tick.wt == nullptr || (tick.level <= 0.0f && mid == nullptr)) // pending: the last tick (not yet applied) is silent
        {
            const OscTick& eff = pending ? pendingTick : tick;
            if (! eff.sub && eff.level <= 0.0f)
                advanceSilentPhases (t0, n, framesInTick);
            std::fill (L, L + n, 0.0f);
            std::fill (R, R + n, 0.0f);
            return;
        }
        const Wavetable& wt = *tick.wt;
        const int frames = wt.numFrames();
        if (frames <= 0 || wt.numKeys() <= 0)
        {
            std::fill (L, L + n, 0.0f);
            std::fill (R, R + n, 0.0f);
            return;
        }
        const bool morphing = morphActive;
        // A table-switch crossfade uses a common mip for both tables.
        const bool plainTable = !tick.oversample && tick.warp[0] == 0 && tick.warp[1] == 0 && !morphing && wtFadeOld == nullptr;
        const bool classicPlain = ! tick.sub && plainTable;
        const float invP = framesInTick == kControlPeriod ? 1.0f / kControlPeriod : 1.0f / static_cast<float> (framesInTick);
        if (!reference_ && simpleFast_ && curCount == 1 && prevCount == 1 && plainTable)
        {
            if (curGainL[0] == 0.0f && curGainR[0] == 0.0f && prevGainL[0] == 0.0f && prevGainR[0] == 0.0f)
            {
                std::fill (L, L + n, 0.0f);
                std::fill (R, R + n, 0.0f);
                const double adv = static_cast<double> (curInc[0]) * 4294967296.0 * n;
                const uint32_t wraps = static_cast<uint32_t> (adv * (1.0 / 4294967296.0));
                phase[0] += static_cast<uint32_t> (adv - static_cast<double> (wraps) * 4294967296.0);
                SB_SECTION (sections::oscTable);
                return;
            }
            const float nyq = static_cast<float> (0.5 * sampleRate);
            const float fmax = std::max (curInc[0], prevInc[0]) * static_cast<float> (sampleRate);
            const float ratio = nyq / std::max (fmax, 1.0f);
            int N;
            const int level = playbackLevel (0, ratio, classicPlain, N);
            const int16_t* simpleCycle = nullptr;
            if (frames < 2)
            {
                simpleCycle = wt.cycle (0, level);
            }
            else if (!tick.smooth)
            {
                const int fnew = steppedFrame (curFrameOf[0], frames, tick.sub);
                const int fold = std::clamp (frameIdx[0] < 0 ? fnew : frameIdx[0], 0, frames - 1);
                const StepPlan plan = planStepCrossfade (wt, fold, fnew, static_cast<float> (t0) * invP, static_cast<float> (t0 + n) * invP);
                if (plan.numReads == 1)
                {
                    simpleCycle = wt.cycle (plan.key[0], level);
                    if (t0 + n >= framesInTick)
                        frameIdx[0] = fnew;
                }
            }
            else
            {
                const float fpos = smoothFrame (curFrameOf[0], frames, tick.sub);
                const float pfpos = smoothFrame (prevFrameOf[0], frames, tick.sub);
                if (std::fabs (fpos - pfpos) < 1.0f)
                {
                    const Wavetable::KeyPair curK = wt.locate (fpos);
                    const Wavetable::KeyPair prevK = wt.locate (pfpos);
                    if (wt.numKeys() <= 1 || (curK.w == 0.0f && prevK.a == curK.a && prevK.w == 0.0f))
                        simpleCycle = wt.cycle (curK.a, level);
                }
            }
            if (simpleCycle != nullptr)
            {
                SB_SECTION (sections::oscTable);
                float mw0 = 1.0f, mw1 = 1.0f;
                float nextL[2] = {}, nextR[2] = {};   // the sample behind this call, for the modulator signal
                if (tick.blendLevels && mipBlend (0, level, ratio, classicPlain, t0 + n >= framesInTick, mw0, mw1))
                {
                    // the two levels of the blend: this one written, the coarser one added (the sums of the general path: 0 + fine + coarse)
                    const int Nc = Wavetable::size (level + 1);
                    uint32_t phc = phase[0];
                    renderSimple (L, R, t0, n, phase[0], simpleCycle, static_cast<float> (N), N, prevGainL[0] * mw0, curGainL[0] * mw1, prevGainR[0] * mw0, curGainR[0] * mw1,
                                  prevInc[0], curInc[0], invP, wt.scale());
                    renderPlain (L, R, t0, n, phc, simpleCycle + Wavetable::levelStep (level), static_cast<const int16_t*> (nullptr), 0.0f, 0.0f, static_cast<float> (Nc), Nc,
                                 prevGainL[0] * (1.0f - mw0), curGainL[0] * (1.0f - mw1), prevGainR[0] * (1.0f - mw0), curGainR[0] * (1.0f - mw1), prevInc[0], curInc[0], invP,
                                 0.0f, true, wt.scale());
                    if (wantNext)
                    {
                        uint32_t ph = phase[0];
                        renderSimple (nextL, nextR, t0 + n, 1, ph, simpleCycle, static_cast<float> (N), N, prevGainL[0] * mw0, curGainL[0] * mw1, prevGainR[0] * mw0, curGainR[0] * mw1,
                                      prevInc[0], curInc[0], invP, wt.scale());
                        renderSimple (nextL + 1, nextR + 1, t0 + n, 1, phc, simpleCycle + Wavetable::levelStep (level), static_cast<float> (Nc), Nc, prevGainL[0] * (1.0f - mw0),
                                      curGainL[0] * (1.0f - mw1), prevGainR[0] * (1.0f - mw0), curGainR[0] * (1.0f - mw1), prevInc[0], curInc[0], invP, wt.scale());
                    }
                }
                else
                {
                    renderSimple (L, R, t0, n, phase[0], simpleCycle, static_cast<float> (N), N, prevGainL[0], curGainL[0], prevGainR[0], curGainR[0],
                                  prevInc[0], curInc[0], invP, wt.scale());
                    if (wantNext)
                    {
                        uint32_t ph = phase[0];
                        renderSimple (nextL, nextR, t0 + n, 1, ph, simpleCycle, static_cast<float> (N), N, prevGainL[0], curGainL[0], prevGainR[0], curGainR[0],
                                      prevInc[0], curInc[0], invP, wt.scale());
                    }
                }
                if (wantNext)
                {
                    plainNext = 0.5f * (nextL[0] + nextL[1] + nextR[0] + nextR[1]);
                    haveNext = true;
                }
                return;
            }
        }
        std::fill (L, L + n, 0.0f);
        std::fill (R, R + n, 0.0f);
        const double nyq = 0.5 * sampleRate;
        // a warp can create content far above the pitch: the oscillator then runs at twice the rate, with a band limited decimation
        const bool warped = usesWarpDecimator();
        // the decimator history is sized for the tier's unison count: the oversampled path never goes past it
        const int count = warped ? std::min (std::max (curCount, prevCount), historyVoices) : std::max (curCount, prevCount);
        const int cs0 = tick.warpSrc[0], cs1 = tick.warpSrc[1];
        SB_SECTION (warped ? sections::oscWarp : (morphing ? sections::oscMorph : sections::oscTable));
        const int morphPairs = std::max (1, (curCount + 1) / 2);
        // (k + 1) / n of the weight of the second cycle: for a power of two n (the 32 sample chunks) the quotient is exactly (k + 1) * (1 / n) (both are exact scalings by 2^-m of an
        // integer below 2^24), so the divide is made once; for any other n the division stays
        const bool nPow2 = !reference_ && n > 0 && (n & (n - 1)) == 0;
        const float invN = 1.0f / static_cast<float> (n);
        auto stepFrac = [&] (int i) noexcept { return nPow2 ? static_cast<float> (i) * invN : static_cast<float> (i) / static_cast<float> (n); };
        // the same for every lane of this call
        float bw = 1.0f;
        for (int w = 0; w < 2; ++w)
            bw = std::max (bw, warpBandwidthFactor (tick.warp[w], std::max (prevWarpTop[w], curWarpTop[w])));
        constexpr int os = kOversample; // the rate of the generated signal
        const double rateI = sampleRate * (warped ? os : 1);
        // The lanes of the oversampled path are summed with their gains (linear ramps over the period) and go through one output filter per channel.
        using Output = classicwt::OversampledOutput;
        constexpr int kSumMax = Output::kTail + kOversample * kControlPeriod;
        float sumL[kSumMax], sumR[kSumMax];
        if (warped)
        {
            std::fill_n (sumL + Output::kTail, n * os, 0.0f);
            std::fill_n (sumR + Output::kTail, n * os, 0.0f);
        }
        for (int v = 0; v < count; ++v)
        {
            // The warp amounts run linearly over the period, one step per host sample (setWarpAt () below); amounts that stand still are set once.
            const float a0Start = prevWarpA[0][v], a0End = curWarpA[0][v], a1Start = prevWarpA[1][v], a1End = curWarpA[1][v];
            const bool warpMoves = (tick.warp[0] != 0 && !sameBits (a0Start, a0End)) || (tick.warp[1] != 0 && !sameBits (a1Start, a1End));
            if (mid == nullptr && curGainL[v] == 0.0f && curGainR[v] == 0.0f && prevGainL[v] == 0.0f && prevGainR[v] == 0.0f)
            {
                // silent voice: advance the phase only
                {
                    // the phase advance of n samples at the final increment, modulo 2^32, without a 64 bit conversion (a library call on ARM): the double product is exact
                    const double adv = static_cast<double> (curInc[v]) * 4294967296.0 * n;
                    const uint32_t wraps = static_cast<uint32_t> (adv * (1.0 / 4294967296.0));
                    phase[v] += static_cast<uint32_t> (adv - static_cast<double> (wraps) * 4294967296.0);
                }
                continue;
            }
            const float fmax = std::max (curInc[v], prevInc[v]) * static_cast<float> (sampleRate) * bw;
            // band limit: the coarsest level that keeps the highest harmonic below Nyquist (of the rate the oscillator runs at); levelFor () and size () are functions of this one
            // number, so the lane keeps the last answer for it
            const float ratio = static_cast<float> (warped ? sampleRate : nyq) / std::max (fmax, 1.0f);
            int N = Wavetable::size (0);
            const int level = pulseWarp() ? 0 : playbackLevel (v, ratio, classicPlain, N);
            // two cycles (float* for morphing, int16_t* for plain wavetable) or 3/4 cycles for cross-segment step/jump crossfades
            const float* cA = nullptr;
            const float* cB = nullptr;
            OctaveRead octave;
            const int16_t* cA16 = nullptr;
            const int16_t* cB16 = nullptr;
            MultiCycles multi;
            const float wtScale = wt.scale();
            float wB0 = 0.0f, wB1 = 0.0f;
            const float tEnd = static_cast<float> (t0 + n) * invP, tStart = static_cast<float> (t0) * invP;
            if (morphing)
            {
                const int g = std::min (morphGroups - 1, bandOnly (tick) ? static_cast<int> (laneGroup[v]) : (v / 2) * morphGroups / morphPairs);
                if (!reference_ && morphHeld[g])
                {
                    cA = morphNew (g); // held: the old cycle is the new one, the cross-fade of two equal cycles is that cycle (see updateMorph ())
                    cB = nullptr;
                    octave = { cA - 1, nullptr, octaveTop[g][morphNewSlot[g]], 0, bandOnly (tick) && pulseWarp() };
                }
                else
                {
                    cA = morphOld (g);
                    cB = morphNew (g);
                    octave = { cA - 1, cB - 1, octaveTop[g][morphNewSlot[g] ^ 1], octaveTop[g][morphNewSlot[g]], bandOnly (tick) && pulseWarp() };
                    const float len = static_cast<float> (tick.lowMorph ? kMorphRebuildLow : kMorphRebuild); // the whole rebuild period (updateMorph ())
                    wB0 = std::min (1.0f, (static_cast<float> (morphAge) + tStart * kControlPeriod) / len);
                    wB1 = std::min (1.0f, (static_cast<float> (morphAge) + tEnd * kControlPeriod) / len);
                }
                N = Wavetable::kCycle;
            }
            else
            {
                auto applyStepPlan = [&] (int fold, int fnew) noexcept
                {
                    const StepPlan plan = planStepCrossfade (wt, fold, fnew, tStart, tEnd);
                    if (plan.numReads == 1)
                    {
                        cA16 = wt.cycle (plan.key[0], level);
                        cB16 = nullptr;
                        wB0 = wB1 = 0.0f;
                    }
                    else if (plan.numReads == 2)
                    {
                        cA16 = wt.cycle (plan.key[0], level);
                        cB16 = wt.cycle (plan.key[1], level);
                        wB0 = plan.wOld;
                        wB1 = plan.wNew;
                    }
                    else
                    {
                        if (plan.numReads == 3) ++step3Reads_;
                        else if (plan.numReads == 4) ++step4Reads_;
                        multi.mode = plan.mode;
                        for (int idxK = 0; idxK < plan.numReads; ++idxK)
                            multi.c[idxK] = wt.cycle (plan.key[idxK], level);
                        multi.wOld = plan.wOld;
                        multi.wNew = plan.wNew;
                        multi.scale = wtScale;
                        multi.scaleOld = wtScale;
                        multi.scaleNew = wtScale;
                        wB0 = tStart;
                        wB1 = tEnd;
                    }
                };
                if (wtFadeOld != nullptr && wtFadeOld->numFrames() > 0 && wtFadeOld->numKeys() > 0)
                {
                    // Table switch crossfade over tableFadeSamples_ (this period is the part wtFadePos .. wtFadePos + kControlPeriod of it): the old table's cycle(s), at the frame the lane
                    // had at the switch, into the new table's cycle(s) at the same phase. The new table is read at the frame of this period's end.
                    const Wavetable& wtOld = *wtFadeOld;
                    const int oldFrames = wtOld.numFrames();
                    const float oldPos = oldFrames >= 2 ? std::clamp (wtFadeOldPos[v], 0.0f, static_cast<float> (oldFrames - 1)) : 0.0f;
                    const float fadeScale = 1.0f / static_cast<float> (tableFadeSamples_);
                    const float fadeW0 = static_cast<float> (wtFadePos + t0) * fadeScale, fadeW1 = static_cast<float> (wtFadePos + t0 + n) * fadeScale;
                    float newPos = 0.0f;
                    int fnewStep = 0;
                    if (frames >= 2)
                    {
                        if (tick.smooth)
                            newPos = smoothFrame (curFrameOf[v], frames, tick.sub);
                        else
                        {
                            fnewStep = steppedFrame (curFrameOf[v], frames, tick.sub);
                            newPos = static_cast<float> (fnewStep);
                        }
                    }
                    const Wavetable::KeyPair kOld = wtOld.locate (oldPos);
                    const Wavetable::KeyPair kNew = wt.locate (newPos);
                    const float w0 = wtOld.numKeys() > 1 ? kOld.w : 0.0f;
                    const float w1 = wt.numKeys() > 1 ? kNew.w : 0.0f;
                    const bool oldExact = (w0 == 0.0f || w0 == 1.0f);
                    const bool newExact = (w1 == 0.0f || w1 == 1.0f);
                    const float scaleOld = wtOld.scale();
                    const float scaleNew = wtScale;
                    if (oldExact && newExact)
                    {
                        const int k0 = w0 == 1.0f ? kOld.a + 1 : kOld.a;
                        const int k1 = w1 == 1.0f ? kNew.a + 1 : kNew.a;
                        if (scaleOld == scaleNew)
                        {
                            cA16 = wtOld.cycle (k0, level);
                            cB16 = wt.cycle (k1, level);
                        }
                        else
                        {
                            multi.mode = StepPlan::kPairScale;
                            multi.c[0] = wtOld.cycle (k0, level);
                            multi.c[1] = wt.cycle (k1, level);
                            multi.scaleOld = scaleOld;
                            multi.scaleNew = scaleNew;
                            multi.scale = scaleNew;
                        }
                    }
                    else if (oldExact)
                    {
                        const int k0 = w0 == 1.0f ? kOld.a + 1 : kOld.a;
                        multi.mode = StepPlan::kTriSingleOld;
                        multi.c[0] = wtOld.cycle (k0, level);
                        multi.c[1] = wt.cycle (kNew.a, level);
                        multi.c[2] = wt.cycle (kNew.a + 1, level);
                        multi.wNew = w1;
                        multi.scaleOld = scaleOld;
                        multi.scaleNew = scaleNew;
                        multi.scale = scaleNew;
                    }
                    else if (newExact)
                    {
                        const int k1 = w1 == 1.0f ? kNew.a + 1 : kNew.a;
                        multi.mode = StepPlan::kTriSingleNew;
                        multi.c[0] = wtOld.cycle (kOld.a, level);
                        multi.c[1] = wtOld.cycle (kOld.a + 1, level);
                        multi.c[2] = wt.cycle (k1, level);
                        multi.wOld = w0;
                        multi.scaleOld = scaleOld;
                        multi.scaleNew = scaleNew;
                        multi.scale = scaleNew;
                    }
                    else
                    {
                        multi.mode = StepPlan::kQuad;
                        multi.c[0] = wtOld.cycle (kOld.a, level);
                        multi.c[1] = wtOld.cycle (kOld.a + 1, level);
                        multi.c[2] = wt.cycle (kNew.a, level);
                        multi.c[3] = wt.cycle (kNew.a + 1, level);
                        multi.wOld = w0;
                        multi.wNew = w1;
                        multi.scaleOld = scaleOld;
                        multi.scaleNew = scaleNew;
                        multi.scale = scaleNew;
                    }
                    wB0 = fadeW0;   // every form above: the weight of the new table over this chunk
                    wB1 = fadeW1;
                    if (!tick.smooth && frames >= 2 && t0 + n >= framesInTick)
                        frameIdx[v] = fnewStep;
                }
                else if (frames < 2)
                {
                    cA16 = wt.cycle (0, level);
                    cB16 = nullptr;
                    wB0 = wB1 = 0.0f;
                }
                else if (tick.smooth)
                {
                    const float fpos = smoothFrame (curFrameOf[v], frames, tick.sub);
                    const float pfpos = smoothFrame (prevFrameOf[v], frames, tick.sub);
                    if (std::fabs (fpos - pfpos) >= 1.0f)
                    {
                        const int fold = std::clamp (static_cast<int> (std::round (pfpos)), 0, frames - 1);
                        const int fnew = std::clamp (static_cast<int> (std::round (fpos)), 0, frames - 1);
                        applyStepPlan (fold, fnew);
                    }
                    else
                    {
                        const Wavetable::KeyPair curK = wt.locate (fpos);
                        const Wavetable::KeyPair prevK = wt.locate (pfpos);
                        const float ff1 = curK.w;
                        const float ff0 = prevK.a == curK.a ? prevK.w : (prevK.a < curK.a ? 0.0f : 1.0f);
                        wB0 = lerp (ff0, ff1, tStart);
                        wB1 = lerp (ff0, ff1, tEnd);
                        cA16 = wt.cycle (curK.a, level);
                        cB16 = (wt.numKeys() > 1 && (wB0 > 1.0e-4f || wB1 > 1.0e-4f)) ? wt.cycle (curK.a + 1, level) : nullptr;
                    }
                }
                else
                {
                    // Cross-fade frame changes over the control period.
                    const int fnew = steppedFrame (curFrameOf[v], frames, tick.sub);
                    const int fold = std::clamp (frameIdx[v] < 0 ? fnew : frameIdx[v], 0, frames - 1);
                    applyStepPlan (fold, fnew);
                    if (t0 + n >= framesInTick)
                        frameIdx[v] = fnew;
                }
            }
            const bool hasBlend = morphing ? (cB != nullptr) : (cB16 != nullptr || multi.c[0] != nullptr);
            const float fscale = static_cast<float> (N);
            // Tier high, the plain table read (not oversampled, no spectral morph): the level and the next coarser one are cross-faded (mipBlend ()). The coarser cycles are the
            // same keys one level on (Wavetable::levelStep), read at their own size. The oversampled path needs none of it: its level changes happen above the output band
            // (band limit: the host rate) and the decimator removes them; a morph cycle is built to the harmonic count of the pitch, not from the levels.
            float mw0 = 1.0f, mw1 = 1.0f;
            const bool mip = tick.blendLevels && !warped && !morphing && mipBlend (v, level, ratio, classicPlain, t0 + n >= framesInTick, mw0, mw1);
            const int Nc = mip ? Wavetable::size (level + 1) : N;
            const float fscaleC = static_cast<float> (Nc);
            const int16_t* cA16c = nullptr;
            const int16_t* cB16c = nullptr;
            MultiCycles multiC;
            std::ptrdiff_t levelRewind = 0; // cycle (key, level) - cycle (key, 0)
            for (int l = 0; l < level; ++l)
                levelRewind += Wavetable::levelStep (l);
            float mipWk = 1.0f; // the weight of the finer level at the sample being made (the sampleAt () loop sets it)
            if (mip)
            {
                const std::ptrdiff_t step = Wavetable::levelStep (level);
                cA16c = cA16 != nullptr ? cA16 + step : nullptr;
                cB16c = cB16 != nullptr ? cB16 + step : nullptr;
                multiC = multi;
                for (auto& c : multiC.c)
                    if (c != nullptr)
                        c += step;
            }
            const float pgL = prevGainL[v] * mw0, cgL = curGainL[v] * mw1, pgR = prevGainR[v] * mw0, cgR = curGainR[v] * mw1; // the gains of the finer level (mip only)
            const float pgLc = prevGainL[v] * (1.0f - mw0), cgLc = curGainL[v] * (1.0f - mw1), pgRc = prevGainR[v] * (1.0f - mw0), cgRc = curGainR[v] * (1.0f - mw1);
            // The samples of the lane, compiled once for held and once for moving amounts, so that a held warp pays nothing for the ramp.
            auto renderLane = [&] (auto moves) __attribute__ ((always_inline)) // no noexcept: GCC refuses it behind the attribute
            {
            constexpr bool kMoves = decltype (moves)::value;
            float a0 = a0End, a1 = a1End;
            const bool filt0 = tick.warp[0] == kWarpFilterLpf || tick.warp[0] == kWarpFilterHpf;
            const bool filt1 = tick.warp[1] == kWarpFilterLpf || tick.warp[1] == kWarpFilterHpf;
            float* fz = filterState[v];
            float sw = syncWrap[v];
            uint32_t prevPh = phase[v];
            auto updateSyncWrap = [&] (uint32_t curPh) noexcept
            {
                if (curPh < prevPh)
                    sw = static_cast<float> (curPh >> 8) * (1.0f / 16777216.0f);
                prevPh = curPh;
            };
            auto poleOf = [&] (float amount) noexcept
            {
                const float g = warpFilterGain (amount, sampleRate, rateI);
                return g / (1.0f + g);
            };
            // the poles of the filter warps run between the poles of the two amounts (a pole costs a tangent and a power)
            const float gain0End = filt0 ? poleOf (a0End) : 0.0f, gain1End = filt1 ? poleOf (a1End) : 0.0f;
            const float gain0Start = filt0 && kMoves ? poleOf (a0Start) : gain0End, gain1Start = filt1 && kMoves ? poleOf (a1Start) : gain1End;
            float gain0 = gain0End, gain1 = gain1End;
            auto amountsAt = [&] (int k) noexcept // the amounts at the end of host sample k of the call (k = -1: at its start)
            {
                const float t = static_cast<float> (t0 + k + 1) * invP;
                a0 = lerp (a0Start, a0End, t);
                a1 = lerp (a1Start, a1End, t);
                if (filt0)
                    gain0 = lerp (gain0Start, gain0End, t);
                if (filt1)
                    gain1 = lerp (gain1Start, gain1End, t);
            };
            auto filterStage = [&] (int slot, int type, float y) noexcept
            {
                float& z = fz[slot * 2];
                const float d = (y - z) * (slot == 0 ? gain0 : gain1);
                const float low = z + d;
                z = low + d;
                return type == kWarpFilterLpf ? low : y - low;
            };
            const float pdOffset0 = pdModulatorOffset (tick.warp[0], cs0), pdOffset1 = pdModulatorOffset (tick.warp[1], cs1);
            // the modulator (its double rate stream) at the oversampled sample j of host sample k
            // (the last one a call knows is the first after it, 2 n)
            auto modulatorAt = [n] (const float* m, int k, int j) noexcept { return m[std::min (2 * k + j, 2 * n)]; };
            // one sample of the oscillator at the (32 bit) phase `ph`; k selects the sample of the cross signals, wB is the weight of the second cycle
            auto sampleAt = [&] (uint32_t ph, int k, int j, float wB) noexcept
            {
                const float p = static_cast<float> (ph >> 8) * (1.0f / 16777216.0f);
                float window = 1.0f, w2 = 1.0f, pp = p;
                // the other oscillator is interpolated between its samples
                const float m0 = cs0 >= 0 && cross != nullptr && cross[cs0] != nullptr ? modulatorAt (cross[cs0], k, j) + pdOffset0 : 0.0f;
                const float m1 = cs1 >= 0 && cross != nullptr && cross[cs1] != nullptr ? modulatorAt (cross[cs1], k, j) + pdOffset1 : 0.0f;
                // the phase goes through slot 2 first and then through slot 1: slot 1 warps the wave, slot 2 warps what slot 1 made
                // (external PD always acts after the other slot's phase warp, regardless of which slot it sits in)
                const bool pd1 = tick.warp[1] == kWarpPdA || tick.warp[1] == kWarpPdB;
                auto syncWarp = [&] (float p, float a) noexcept
                {
                    const float rate = 1.0f + syncRatioMinus1 (a);
                    const float corr = p >= sw ? sw * (rate - 1.0f) : 0.0f;
                    return frac (p * rate - corr);
                };
                if (!pd1)
                {
                    if (tick.warp[1] == kWarpPdSelf)
                        pp = frac (pp + 0.60f * a1 * a1 * fz[2]);
                    else if (tick.warp[1] != 0)
                        pp = tick.warp[1] == kWarpSync
                            ? syncWarp (pp, a1)
                            : warpPhase (tick.warp[1], pp, a1, tick.warpPhase[1], m1, w2, tick.remap, tick.fastMath);
                }
                if (tick.warp[0] == kWarpPdSelf)
                    pp = frac (pp + 0.60f * a0 * a0 * fz[0]);
                else if (tick.warp[0] != 0)
                    pp = tick.warp[0] == kWarpSync
                        ? syncWarp (pp, a0)
                        : warpPhase (tick.warp[0], pp, a0, tick.warpPhase[0], m0, window, tick.remap, tick.fastMath);
                if (pd1)
                    pp = warpPhase (tick.warp[1], pp, a1, tick.warpPhase[1], m1, w2, tick.remap, tick.fastMath);
                window *= w2;
                // Pulse: the part of the cycle after the step holds the first sample of the table frame at full bandwidth (level 0), whatever the band limit of the pitch
                const bool holdRaw = pulseWarp() && pp >= 1.0f && (!morphing || octave.on());
                auto readTable = [&] (int idx, float fr, float wB) noexcept -> float
                {
                    if (multi.c[0] != nullptr)
                        return evalMulti (multi, idx, fr, wB);
                    if (morphing)
                    {
                        float r = hermite (cA + idx, fr);
                        if (cB != nullptr)
                            r = lerp (r, hermite (cB + idx, fr), wB);
                        return r;
                    }
                    float r = hermite (cA16 + idx, fr, wtScale);
                    if (cB16 != nullptr)
                        r = lerp (r, hermite (cB16 + idx, fr, wtScale), wB);
                    return r;
                };
                // sample 0 of the unfiltered (level 0) cycle: the cycles of the chosen level less the offset of the levels before it
                auto readHeld = [&] (float wB) noexcept -> float
                {
                    if (octave.on())
                        return octave.held (wB);
                    if (multi.c[0] != nullptr)
                    {
                        MultiCycles m0 = multi;
                        for (auto& c : m0.c)
                            if (c != nullptr)
                                c -= levelRewind;
                        return evalMulti (m0, 0, 0.0f, wB);
                    }
                    float r = static_cast<float> ((cA16 - levelRewind)[0]) * wtScale;
                    if (cB16 != nullptr)
                        r = lerp (r, static_cast<float> ((cB16 - levelRewind)[0]) * wtScale, wB);
                    return r;
                };
                auto read = [&] (float q) noexcept
                {
                    q -= ffloor (q);
                    if (octave.on())
                        return octave.at (q, wB);
                    const float pos = q * fscale;
                    const int idx = std::clamp (static_cast<int> (pos), 0, N);
                    const float fr = pos - static_cast<float> (idx);
                    if (mip)
                    {
                        // the same phase in the coarser level's cycle(s), then the cross-fade of the two levels
                        const float posC = q * fscaleC;
                        const int idxC = std::clamp (static_cast<int> (posC), 0, Nc);
                        const float frC = posC - static_cast<float> (idxC);
                        float rc;
                        if (multiC.c[0] != nullptr)
                            rc = evalMulti (multiC, idxC, frC, wB);
                        else
                        {
                            rc = hermite (cA16c + idxC, frC, wtScale);
                            if (cB16c != nullptr)
                                rc = lerp (rc, hermite (cB16c + idxC, frC, wtScale), wB);
                        }
                        return lerp (rc, readTable (idx, fr, wB), mipWk);
                    }
                    return readTable (idx, fr, wB);
                };
                float y = holdRaw ? readHeld (wB) : read (pp);
                if (tick.warp[0] == kWarpPdSelf)
                    fz[0] = y;
                if (tick.warp[1] == kWarpPdSelf)
                    fz[2] = y;
                // Odd/Even: the table read at the phase and half a cycle later, mixed as even / odd harmonics
                for (int sl = 0; sl < 2; ++sl)
                    if (tick.warp[sl] == kWarpOddEven)
                    {
                        const float am = sl == 0 ? a0 : a1;
                        const float y2 = read (pp + 0.5f);
                        const float ev = 0.5f * (y + y2), od = 0.5f * (y - y2);
                        y = 2.0f * (am * ev + (1.0f - am) * od);
                        break;
                    }
                y *= window;
                if (filt0)
                    y = filterStage (0, tick.warp[0], y);
                else if (tick.warp[0] != 0)
                    y = (tick.warp[0] == kWarpAmA || tick.warp[0] == kWarpAmB || tick.warp[0] == kWarpRmA || tick.warp[0] == kWarpRmB)
                            ? amRmSample (tick.warp[0], 0, y, a0, m0)
                            : warpSample (tick.warp[0], y, a0);
                if (filt1)
                    y = filterStage (1, tick.warp[1], y);
                else if (tick.warp[1] != 0)
                    y = (tick.warp[1] == kWarpAmA || tick.warp[1] == kWarpAmB || tick.warp[1] == kWarpRmA || tick.warp[1] == kWarpRmB)
                            ? amRmSample (tick.warp[1], 1, y, a1, m1)
                            : warpSample (tick.warp[1], y, a1);
                return y;
            };
            uint32_t ph = phase[v];
            if (mid != nullptr)
            {
                // Extend the Q32 phase with 24 fractional bits in otherwise idle filter-history slots.
                // Keep both carrier reads on one clock, including across splits at a MIDI event.
                float* clock = history.data() + classicwt::kHalfbandState;
                static_assert (classicwt::kHalfbandState + 4 <= classicwt::kPlainHistory, "clock fits the plain history");
                uint64_t pos = (static_cast<uint64_t> (ph) << 24) | static_cast<uint32_t> (clock[0]);
                const bool steady = curInc[v] == prevInc[v] && curInc[v] == freqInc[v];
                if (steady && (clock[1] != freqSemis[v] || clock[2] != static_cast<float> (sampleRate)))
                {
                    const double f = classicwt::kReferenceA4 * std::exp2 ((static_cast<double> (freqSemis[v]) - 69.0) / 12.0);
                    const double exact = classicwt::cyclesPerSample (std::min (sampleRate * 0.5, f), sampleRate);
                    clock[1] = freqSemis[v];
                    clock[2] = static_cast<float> (sampleRate);
                    clock[3] = static_cast<float> ((exact - curInc[v]) * 4294967296.0);
                }
                constexpr double q56 = 72057594037927936.0;
                const uint64_t steadyStep = steady ? static_cast<uint64_t> (static_cast<double> (curInc[v]) * q56 + static_cast<double> (clock[3]) * 16777216.0) : 0;
                // the two carrier samples of every host sample, and the one after the last
                uint32_t turns[2 * kControlPeriod + 1];
                float carrier[2 * kControlPeriod + 1], other[2 * kControlPeriod + 1];
                for (int k = 0; k < n; ++k)
                {
                    const uint64_t step = steady ? steadyStep : static_cast<uint64_t> (lerp (prevInc[v], curInc[v], static_cast<float> (t0 + k + 1) * invP) * q56);
                    turns[2 * k] = static_cast<uint32_t> (pos >> 24);
                    turns[2 * k + 1] = static_cast<uint32_t> ((pos + (step >> 1)) >> 24);
                    pos += step;
                }
                turns[2 * n] = static_cast<uint32_t> (pos >> 24);
                const auto readAll = [&] (const float* cycle, unsigned top, float* to) noexcept
                {
                    if (top != 0)
                        classicwt::readOctaveRun (cycle - 1, 2 * top, turns, 2 * n + 1, to);
                    else // the cycle of the lanes that were there before the single carrier
                        for (int k = 0; k <= 2 * n; ++k)
                        {
                            const float tablePos = static_cast<float> (static_cast<double> (turns[k]) * (fscale / 4294967296.0));
                            const int idx = static_cast<int> (tablePos);
                            to[k] = hermite (cycle + idx, tablePos - static_cast<float> (idx));
                        }
                };
                readAll (cA, octave.topA, carrier);
                if (cB != nullptr)
                {
                    readAll (cB, octave.topB, other);
                    for (int k = 0; k <= 2 * n; ++k)
                        carrier[k] = lerp (carrier[k], other[k], lerp (wB0, wB1, stepFrac (std::min (n, k / 2 + 1))));
                }
                if (levels == nullptr && bandLevel == tick.level)
                    for (int k = 0; k < n; ++k)
                    {
                        L[k] = carrier[2 * k] * bandLevel;
                        mid[k] = carrier[2 * k + 1] * bandLevel;
                    }
                else
                    for (int k = 0; k < n; ++k)
                    {
                        const float target = levels ? levels[k] : tick.level;
                        L[k] = carrier[2 * k] * nextBandLevel (target);
                        mid[k] = carrier[2 * k + 1] * nextBandLevel (target);
                    }
                plainNext = carrier[2 * n] * bandLevel * 0.5f * (bandPanL + bandPanR);
                ph = static_cast<uint32_t> (pos >> 24);
                clock[0] = static_cast<float> (pos & 0xffffffu);
            }
            else if (!warped && tick.warp[0] == 0 && tick.warp[1] == 0)
            {
                // the plain table read (no warp, no cross signal, no filter stage): the general sampleAt () below with its branches removed. p < 1, so the wrap of the
                // phase (q -= floor (q)) and the window factor 1 change nothing; the weight of the second cycle is only needed where there is one.
                if (morphing)
                {
                    if (wantNext && curCount == 1 && prevCount == 1)
                    {
                        readModulator (modulatorOut, t0, n, ph, cA, cB, wB0, wB1, 0.5f * (prevGainL[v] + prevGainR[v]), 0.5f * (curGainL[v] + curGainR[v]), prevInc[v], curInc[v], invP);
                        haveModulator = true;
                    }
                    if (reference_)
                        renderPlainReference (L, R, t0, n, ph, cA, cB, wB0, wB1, fscale, N, prevGainL[v], curGainL[v], prevGainR[v], curGainR[v], prevInc[v], curInc[v], invP, 1.0f);
                    else
                        renderPlain (L, R, t0, n, ph, cA, cB, wB0, wB1, fscale, N, prevGainL[v], curGainL[v], prevGainR[v], curGainR[v], prevInc[v], curInc[v], invP, nPow2 ? invN : 0.0f, true, 1.0f);
                }
                else if (mip)
                {
                    // the two levels one after the other, each with its share of the gain ramp (the shares add up to the gain): first the finer one, then the coarser one from
                    // the same phase
                    uint32_t phc = ph;
                    if (multi.c[0] != nullptr)
                    {
                        renderPlainMulti (L, R, t0, n, ph, multi, wB0, wB1, fscale, N, pgL, cgL, pgR, cgR, prevInc[v], curInc[v], invP, reference_ ? 0.0f : (nPow2 ? invN : 0.0f));
                        renderPlainMulti (L, R, t0, n, phc, multiC, wB0, wB1, fscaleC, Nc, pgLc, cgLc, pgRc, cgRc, prevInc[v], curInc[v], invP, reference_ ? 0.0f : (nPow2 ? invN : 0.0f));
                    }
                    else if (reference_)
                    {
                        renderPlainReference (L, R, t0, n, ph, cA16, cB16, wB0, wB1, fscale, N, pgL, cgL, pgR, cgR, prevInc[v], curInc[v], invP, wtScale);
                        renderPlainReference (L, R, t0, n, phc, cA16c, cB16c, wB0, wB1, fscaleC, Nc, pgLc, cgLc, pgRc, cgRc, prevInc[v], curInc[v], invP, wtScale);
                    }
                    else
                    {
                        renderPlain (L, R, t0, n, ph, cA16, cB16, wB0, wB1, fscale, N, pgL, cgL, pgR, cgR, prevInc[v], curInc[v], invP, nPow2 ? invN : 0.0f, true, wtScale);
                        renderPlain (L, R, t0, n, phc, cA16c, cB16c, wB0, wB1, fscaleC, Nc, pgLc, cgLc, pgRc, cgRc, prevInc[v], curInc[v], invP, nPow2 ? invN : 0.0f, true, wtScale);
                    }
                }
                else if (multi.c[0] != nullptr)
                {
                    renderPlainMulti (L, R, t0, n, ph, multi, wB0, wB1, fscale, N, prevGainL[v], curGainL[v], prevGainR[v], curGainR[v], prevInc[v], curInc[v], invP, reference_ ? 0.0f : (nPow2 ? invN : 0.0f));
                }
                else if (reference_)
                {
                    renderPlainReference (L, R, t0, n, ph, cA16, cB16, wB0, wB1, fscale, N, prevGainL[v], curGainL[v], prevGainR[v], curGainR[v], prevInc[v], curInc[v], invP, wtScale);
                }
                else
                {
                    renderPlain (L, R, t0, n, ph, cA16, cB16, wB0, wB1, fscale, N, prevGainL[v], curGainL[v], prevGainR[v], curGainR[v], prevInc[v], curInc[v], invP, nPow2 ? invN : 0.0f, true, wtScale);
                }
            }
            else if (!warped)
            {
                for (int k = 0; k < n; ++k)
                {
                    const float t = static_cast<float> (t0 + k + 1) * invP;
                    if (mip)
                        mipWk = lerp (mw0, mw1, t);
                    if constexpr (kMoves)
                        amountsAt (k);
                    const float y = sampleAt (ph, k, 0, lerp (wB0, wB1, stepFrac (k + 1)));
                    L[k] += y * lerp (prevGainL[v], curGainL[v], t);
                    R[k] += y * lerp (prevGainR[v], curGainR[v], t);
                    ph += static_cast<uint32_t> (lerp (prevInc[v], curInc[v], t) * 4294967296.0f);
                }
            }
            else
            {
                if (history.empty() || v >= historyVoices)
                    return;
                float buf[kOversample * kControlPeriod];
                // Sync and Sync Var alone (no second warp, no filter stage, no cross signal): the phase map is two operations, so the sample is read in place instead of through
                // the general sampleAt () (which calls warpPhase (), the table read and warpSample () as functions, each with a switch); the same arithmetic as that path
                const bool syncOnly = (tick.warp[0] == kWarpSync || tick.warp[0] == kWarpSyncVar) && tick.warp[1] == 0;
                auto syncMulOf = [&] { return tick.warp[0] == kWarpSync ? 1.0f + syncRatioMinus1 (a0) : 1.0f + a0 * 11.0f; };
                float syncMul = syncMulOf();
                const float syncAdd = tick.warp[0] == kWarpSyncVar ? tick.warpPhase[0] : 0.0f;
                const bool syncVar = tick.warp[0] == kWarpSyncVar;
                auto readWarpSample = [&] (int idx, float fr, float wBk) noexcept -> float
                {
                    if (multi.c[0] != nullptr)
                        return evalMulti (multi, idx, fr, wBk);
                    if (morphing)
                    {
                        float r = hermite (cA + idx, fr);
                        if (cB != nullptr)
                            r = lerp (r, hermite (cB + idx, fr), wBk);
                        return r;
                    }
                    float r = hermite (cA16 + idx, fr, wtScale);
                    if (cB16 != nullptr)
                        r = lerp (r, hermite (cB16 + idx, fr, wtScale), wBk);
                    return r;
                };
                auto syncSample = [&] (uint32_t phx, float wBk) noexcept
                {
                    const float p = static_cast<float> (phx >> 8) * (1.0f / 16777216.0f);
                    const float corr = !syncVar && p >= sw ? sw * (syncMul - 1.0f) : 0.0f;
                    const float x = syncVar ? p * syncMul + syncAdd : p * syncMul - corr;
                    float q = x - ffloor (x); // warpPhase (): frac
                    q -= ffloor (q);          // the read of the table wraps once more
                    if (octave.on())
                        return octave.at (q, wBk);
                    const float pos = q * fscale;
                    const int idx = std::clamp (static_cast<int> (pos), 0, N);
                    const float fr = pos - static_cast<float> (idx);
                    return readWarpSample (idx, fr, wBk);
                };
                // the frequency modulations move the step of the phase; the read itself is the plain one
                const bool fm0 = warpIsFm (tick.warp[0]) && cs0 >= 0 && cross != nullptr && cross[cs0] != nullptr, fm1 = warpIsFm (tick.warp[1]) && cs1 >= 0 && cross != nullptr && cross[cs1] != nullptr;
                const bool fmLinear = (fm0 && (tick.warp[0] == kWarpFmLinA || tick.warp[0] == kWarpFmLinB)) || (fm1 && (tick.warp[1] == kWarpFmLinA || tick.warp[1] == kWarpFmLinB));
                if constexpr (kMoves)
                    amountsAt (-1);
                float fmDepth0 = fm0 ? fmDepth (a0) : 0.0f, fmDepth1 = fm1 ? fmDepth (a1) : 0.0f;
                auto fmAt = [&] (int i) noexcept // Hz at the sample i of the double rate stream
                {
                    return (fm0 ? fmHz (tick.warp[0], fmDepth0, cross[cs0][i]) : 0.0f) + (fm1 ? fmHz (tick.warp[1], fmDepth1, cross[cs1][i]) : 0.0f);
                };
                float fm3[3] = { 0.0f, 0.0f, fm0 || fm1 ? fmAt (0) : 0.0f }; // at the start, the middle and the end of the host sample in work
                const double fmPhase = 4294967296.0 / rateI;
                auto fmStep = [&] (uint32_t inc, int j) noexcept -> uint32_t
                {
                    double d = static_cast<double> (inc) + fmPhase * static_cast<double> (modulatorAt (fm3, 0, j));
                    if (fmLinear)
                        d = std::max (d, kFmLinearFloor * static_cast<double> (inc));
                    return static_cast<uint32_t> (std::llround (d));
                };
                // PD alone (no second warp, no filter stage): the phase is p + (m + offset) * depth, wrapped; no window, and there is no sample stage
                const bool pdOnly = !reference_ && tick.warp[1] == 0 && (tick.warp[0] == kWarpPdA || tick.warp[0] == kWarpPdB);
                float pd0 = pdDepth (a0);
                // everything the oversampled samples of host sample k take from the amounts
                auto setWarpAt = [&] ([[maybe_unused]] int k) noexcept
                {
                    if constexpr (kMoves)
                    {
                        amountsAt (k);
                        if (syncOnly)
                            syncMul = syncMulOf();
                        if (fm0)
                            fmDepth0 = fmDepth (a0);
                        if (fm1)
                            fmDepth1 = fmDepth (a1);
                        if (pdOnly)
                            pd0 = pdDepth (a0);
                    }
                };
                const float* pdCross = cs0 >= 0 && cross != nullptr ? cross[cs0] : nullptr;
                auto pdSample = [&] (uint32_t phx, int k, int j, float wBk) noexcept
                {
                    const float p = static_cast<float> (phx >> 8) * (1.0f / 16777216.0f);
                    const float m = pdCross != nullptr ? modulatorAt (pdCross, k, j) + pdOffset0 : 0.0f;
                    const float x = p + m * pd0;
                    float q = x - ffloor (x); // warpPhase (): frac
                    q -= ffloor (q);          // the read of the table wraps once more
                    if (octave.on())
                        return octave.at (q, wBk);
                    const float pos = q * fscale;
                    const int idx = std::clamp (static_cast<int> (pos), 0, N);
                    const float fr = pos - static_cast<float> (idx);
                    return readWarpSample (idx, fr, wBk);
                };
#if SB_NEON
                // Two warps that only move the phase (Sync, Formant, Bend: the warp presets), or that are sample domain warps (Quantize, the Dist family: their phase map is the identity and
                // the sample stage follows the table read), no filter stage: the oversampled samples are made four at a time (warpedGroup4: the operations of sampleAt () lane by
                // lane, the same values; a sample domain warp then runs over the four samples one by one, as sampleAt () does). The phases and
                // the weights of the second cycle are laid out first, by the integer steps of the scalar loop. PD alone has its own lane form (pdGroup4) with the modulator terms
                // t = (m + offset) * depth made one by one first. Not in the reference mode (the code before these forms).
                const bool sd0 = !reference_ && warpIsSampleDomain (tick.warp[0]), sd1 = !reference_ && warpIsSampleDomain (tick.warp[1]);
                const bool lanes = !tick.scalarWarp && !filt0 && !filt1 && (lanePhaseWarp (tick.warp[0]) || sd0 || fm0) && (lanePhaseWarp (tick.warp[1]) || sd1 || fm1)
                                   && std::fabs (tick.warpPhase[0]) < 1000.0f && std::fabs (tick.warpPhase[1]) < 1000.0f;
                const bool pdLanes = pdOnly && !tick.scalarWarp;
#else
                const bool lanes = false, pdLanes = false;
#endif
#if SB_NEON
                // With no warp or crossfade the two reads per frame differ by exactly
                // one integer half-step. Interleave them directly into the FIR input.
                if (lanes && !reference_ && os == 2 && tick.warp[0] == 0 && tick.warp[1] == 0
                    && !morphing && !hasBlend && (n & 3) == 0)
                    renderPlain2x (buf, ph, cA16, fscale, wtScale, t0, n, invP, prevInc[v], curInc[v]);
                else
#endif
                if (lanes || pdLanes)
                {
#if SB_NEON
                    uint32_t phs[kOversample * kControlPeriod + 4];
                    float wbs[kOversample * kControlPeriod + 4];
                    float tpd[kOversample * kControlPeriod + 4];
                    float sws[kOversample * kControlPeriod + 4];
                    float rate0[kOversample * kControlPeriod + 4], rate1[kOversample * kControlPeriod + 4]; // moving amounts: lanePhaseRate () of every sample
                    int total = 0;
                    for (int k = 0; k < n; ++k)
                    {
                        const float t = static_cast<float> (t0 + k + 1) * invP;
                        const uint32_t incO = static_cast<uint32_t> (lerp (prevInc[v], curInc[v], t) * (4294967296.0f / static_cast<float> (os)));
                        const float wBk = hasBlend ? lerp (wB0, wB1, stepFrac (k + 1)) : 0.0f;
                        setWarpAt (k);
                        const float rate0k = kMoves ? lanePhaseRate (tick.warp[0], a0) : 0.0f, rate1k = kMoves ? lanePhaseRate (tick.warp[1], a1) : 0.0f;
                        if (fm0 || fm1)
                            fm3[0] = fm3[2], fm3[1] = fmAt (2 * k + 1), fm3[2] = fmAt (2 * k + 2);
                        for (int j = 0; j < os; ++j)
                        {
                            phs[total] = ph;
                            wbs[total] = wBk;
                            sws[total] = sw;
                            if constexpr (kMoves)
                            {
                                rate0[total] = rate0k;
                                rate1[total] = rate1k;
                            }
                            if (pdLanes)
                            {
                                const float m = pdCross != nullptr ? modulatorAt (pdCross, k, j) + pdOffset0 : 0.0f;
                                tpd[total] = m * pd0;
                            }
                            ++total;
                            ph += fm0 || fm1 ? fmStep (incO, j) : incO;
                            updateSyncWrap (ph);
                        }
                    }
                    // the sample stage of the sample domain slots (the same calls as the end of sampleAt (), in the slot order)
                    auto sampleStage = [&] (float y) noexcept
                    {
                        if (sd0)
                            y = warpSample (tick.warp[0], y, a0);
                        if (sd1)
                            y = warpSample (tick.warp[1], y, a1);
                        return y;
                    };
                    const float32x4_t held0 = vdupq_n_f32 (lanePhaseRate (tick.warp[0], a0End)), held1 = vdupq_n_f32 (lanePhaseRate (tick.warp[1], a1End));
                    // Tube as the only sample domain warp has a four lane form; the others go one by one
                    const bool tube0 = tick.warp[0] == kWarpDistTube && !sd1, tube1 = tick.warp[1] == kWarpDistTube && !sd0;
                    int s4 = 0;
                    for (; s4 + 4 <= total; s4 += 4)
                    {
                        float* const dst = buf + s4;
                        if (pdLanes)
                        {
                            if (multi.c[0] != nullptr)
                                pdGroup4Multi (dst, phs + s4, tpd + s4, wbs + s4, multi, fscale, N);
                            else if (morphing)
                                pdGroup4 (dst, phs + s4, tpd + s4, wbs + s4, cA, cB, fscale, N, 1.0f, octave);
                            else
                                pdGroup4 (dst, phs + s4, tpd + s4, wbs + s4, cA16, cB16, fscale, N, wtScale);
                        }
                        else
                        {
                            const float32x4_t r0 = kMoves ? vld1q_f32 (rate0 + s4) : held0, r1 = kMoves ? vld1q_f32 (rate1 + s4) : held1;
                            const float32x4_t sw4 = vld1q_f32 (sws + s4);
                            if (multi.c[0] != nullptr)
                                warpedGroup4Multi (dst, phs + s4, wbs + s4, multi, fscale, N, r0, r1, sw4);
                            else if (morphing)
                                warpedGroup4 (dst, phs + s4, wbs + s4, cA, cB, fscale, N, r0, r1, 1.0f, octave, sw4);
                            else
                                warpedGroup4 (dst, phs + s4, wbs + s4, cA16, cB16, fscale, N, r0, r1, wtScale, {}, sw4);
                            if (tube0)
                                tubeGroup4 (dst, r0);
                            else if (tube1)
                                tubeGroup4 (dst, r1);
                            else if (sd0 || sd1)
                                for (int i = 0; i < 4; ++i)
                                {
                                    if (kMoves && i % os == 0)
                                        amountsAt ((s4 + i) / os);
                                    dst[i] = sampleStage (dst[i]);
                                }
                        }
                    }
                    const float swEnd = sw;
                    for (; s4 < total; ++s4) // an odd count: the last two samples one by one
                    {
                        setWarpAt (s4 / os);
                        sw = sws[s4];
                        buf[s4] = pdLanes ? pdSample (phs[s4], s4 / os, s4 % os, wbs[s4])
                                                   : sampleAt (phs[s4], s4 / os, s4 % os, wbs[s4]);
                    }
                    sw = swEnd;
#endif
                }
                else
                {
                    for (int k = 0; k < n; ++k)
                    {
                        const float t = static_cast<float> (t0 + k + 1) * invP;
                        const uint32_t incO = static_cast<uint32_t> (lerp (prevInc[v], curInc[v], t) * (4294967296.0f / static_cast<float> (os)));
                        const float wBk = hasBlend ? lerp (wB0, wB1, stepFrac (k + 1)) : 0.0f; // only a second cycle has a weight
                        setWarpAt (k);
                        if (fm0 || fm1)
                            fm3[0] = fm3[2], fm3[1] = fmAt (2 * k + 1), fm3[2] = fmAt (2 * k + 2);
                        for (int j = 0; j < os; ++j)
                        {
                            buf[k * os + j] = syncOnly ? syncSample (ph, wBk)
                                                                : (pdOnly ? pdSample (ph, k, j, wBk)
                                                                          : sampleAt (ph, k, j, wBk));
                            ph += fm0 || fm1 ? fmStep (incO, j) : incO;
                            updateSyncWrap (ph);
                        }
                    }
                }
                if (rawMono != nullptr && v == modulatorLane)
                    for (int k = 0; k < n; ++k)
                    {
                        const float t = static_cast<float> (t0 + k + 1) * invP;
                        const float g = lerp (prevModulatorGain, curModulatorGain, t);
                        rawMono[2 * k] = buf[k * os] * g;
                        rawMono[2 * k + 1] = buf[k * os + 1] * g;
                        if (k == n - 1)
                        {
                            // the first sample after the call, which a reader needs too: made here and made again by the next call
                            const float held[4] = { fz[0], fz[1], fz[2], fz[3] };
                            setWarpAt (k);
                            rawMono[2 * n] = sampleAt (ph, n, 0, hasBlend ? wB1 : 0.0f) * g;
                            std::copy_n (held, 4, fz);
                        }
                    }
                float* const toL = sumL + Output::kTail;
                float* const toR = sumR + Output::kTail;
                const int total = n * os;
                const float gL = prevGainL[v], gR = prevGainR[v], dL = curGainL[v] - gL, dR = curGainR[v] - gR;
                if (dL == 0.0f && dR == 0.0f)
                    for (int i = 0; i < total; ++i)
                    {
                        toL[i] += buf[i] * gL;
                        toR[i] += buf[i] * gR;
                    }
                else
                {
                    const float step = invP / static_cast<float> (os), start = static_cast<float> (t0) * invP;
                    for (int i = 0; i < total; ++i)
                    {
                        const float t = start + static_cast<float> (i + 1) * step;
                        toL[i] += buf[i] * (gL + dL * t);
                        toR[i] += buf[i] * (gR + dR * t);
                    }
                }
            }
            phase[v] = ph;
            syncWrap[v] = sw;
            };
            if (warpMoves)
                renderLane (std::true_type{});
            else
                renderLane (std::false_type{});
        }
        if (warped)
        {
            const bool early = tick.warp[0] == kWarpSync || tick.warp[1] == kWarpSync; // Sync alone sounds half a sample early
            warpOut.run (0, sumL, n, early, L);
            warpOut.run (1, sumR, n, early, R);
            historyDirty = true;
        }
        // the morph age advances at the end of the period
        if (morphActive && t0 + n >= framesInTick)
            morphAge += framesInTick;
    }

public:
    static float smoothFrame (float position, int frames, bool sub) noexcept
    {
        // The knob holds the source position divided by 256. Its frame law
        // maps the one-based 1..256 range to 0..frames (clamped to 0..frames-1),
        // whereas the sub maps 0..1 to 0..frames-1.
        const float index = ! sub
            ? (position * 256.0f - 1.0f) * (static_cast<float> (frames) / 255.0f)
            : position * static_cast<float> (frames - 1);
        return std::clamp (index, 0.0f, static_cast<float> (frames - 1));
    }

    static int steppedFrame (float position, int frames, bool sub) noexcept
    {
        // The stepped table divides the same continuous index into one equal interval
        // per available frame. A knob place exactly on a boundary still plays the frame before it (m-1274); the sub takes the frame after.
        const float index = ! sub
            ? (position * 256.0f - 1.001f) * (static_cast<float> (frames) / 255.0f)
            : smoothFrame (position, frames, sub) + 1.0e-3f;
        return std::clamp (static_cast<int> (index), 0, frames - 1);
    }

    struct StepPlan
    {
        enum Mode : int { kSingle = 0, kPair, kPairScale, kTriSharedMid, kTriSingleOld, kTriSingleNew, kQuad };
        Mode mode = kSingle;
        int key[4] = {};
        float wOld = 0.0f, wNew = 0.0f;
        int numReads = 1;
    };
    struct MultiCycles
    {
        StepPlan::Mode mode = StepPlan::kSingle;
        const int16_t* c[4] = {};
        float wOld = 0.0f, wNew = 0.0f, scale = 0.0f, scaleOld = 0.0f, scaleNew = 0.0f;
    };
    /** Exact key-space crossfade plan between two virtual integer frames `fold` and `fnew` over [tStart, tEnd]. */
    static StepPlan planStepCrossfade (const Wavetable& wt, int fold, int fnew, float tStart, float tEnd) noexcept
    {
        StepPlan p;
        const Wavetable::KeyPair kOld = wt.locate (static_cast<float> (fold));
        const Wavetable::KeyPair kNew = wt.locate (static_cast<float> (fnew));
        const int a0 = kOld.a, a1 = kNew.a;
        const float w0 = wt.numKeys() > 1 ? kOld.w : 0.0f;
        const float w1 = wt.numKeys() > 1 ? kNew.w : 0.0f;
        if (fold == fnew || wt.numKeys() < 2)
        {
            if (w0 == 0.0f)      { p.mode = StepPlan::kSingle; p.key[0] = a0;     p.numReads = 1; }
            else if (w0 == 1.0f) { p.mode = StepPlan::kSingle; p.key[0] = a0 + 1; p.numReads = 1; }
            else                 { p.mode = StepPlan::kPair;   p.key[0] = a0; p.key[1] = a0 + 1; p.wOld = w0; p.wNew = w0; p.numReads = 2; }
            return p;
        }
        if (a0 == a1)
        {
            p.mode = StepPlan::kPair;
            p.key[0] = a0; p.key[1] = a0 + 1;
            p.wOld = lerp (w0, w1, tStart);
            p.wNew = lerp (w0, w1, tEnd);
            p.numReads = 2;
            return p;
        }
        const bool oldExact = (w0 == 0.0f || w0 == 1.0f);
        const bool newExact = (w1 == 0.0f || w1 == 1.0f);
        if (oldExact && newExact)
        {
            const int k0 = w0 == 1.0f ? a0 + 1 : a0;
            const int k1 = w1 == 1.0f ? a1 + 1 : a1;
            if (k0 == k1) { p.mode = StepPlan::kSingle; p.key[0] = k0; p.numReads = 1; }
            else          { p.mode = StepPlan::kPair;   p.key[0] = k0; p.key[1] = k1; p.wOld = tStart; p.wNew = tEnd; p.numReads = 2; }
            return p;
        }
        if (oldExact)
        {
            const int k0 = w0 == 1.0f ? a0 + 1 : a0;
            if (k0 == a1)
            {
                p.mode = StepPlan::kPair; p.key[0] = a1; p.key[1] = a1 + 1;
                p.wOld = tStart * w1; p.wNew = tEnd * w1; p.numReads = 2;
            }
            else if (k0 == a1 + 1)
            {
                p.mode = StepPlan::kPair; p.key[0] = a1; p.key[1] = a1 + 1;
                p.wOld = lerp (1.0f, w1, tStart); p.wNew = lerp (1.0f, w1, tEnd); p.numReads = 2;
            }
            else
            {
                p.mode = StepPlan::kTriSingleOld; p.key[0] = k0; p.key[1] = a1; p.key[2] = a1 + 1;
                p.wNew = w1; p.numReads = 3;
            }
            return p;
        }
        if (newExact)
        {
            const int k1 = w1 == 1.0f ? a1 + 1 : a1;
            if (k1 == a0)
            {
                p.mode = StepPlan::kPair; p.key[0] = a0; p.key[1] = a0 + 1;
                p.wOld = lerp (w0, 0.0f, tStart); p.wNew = lerp (w0, 0.0f, tEnd); p.numReads = 2;
            }
            else if (k1 == a0 + 1)
            {
                p.mode = StepPlan::kPair; p.key[0] = a0; p.key[1] = a0 + 1;
                p.wOld = lerp (w0, 1.0f, tStart); p.wNew = lerp (w0, 1.0f, tEnd); p.numReads = 2;
            }
            else
            {
                p.mode = StepPlan::kTriSingleNew; p.key[0] = a0; p.key[1] = a0 + 1; p.key[2] = k1;
                p.wOld = w0; p.numReads = 3;
            }
            return p;
        }
        if (a1 == a0 + 1)
        {
            p.mode = StepPlan::kTriSharedMid;
            p.key[0] = a0; p.key[1] = a0 + 1; p.key[2] = a1 + 1;
            p.wOld = w0; p.wNew = w1; p.numReads = 3;
            return p;
        }
        if (a0 == a1 + 1)
        {
            p.mode = StepPlan::kTriSharedMid;
            p.key[0] = a0 + 1; p.key[1] = a0; p.key[2] = a1;
            p.wOld = 1.0f - w0; p.wNew = 1.0f - w1; p.numReads = 3;
            return p;
        }
        p.mode = StepPlan::kQuad;
        p.key[0] = a0; p.key[1] = a0 + 1; p.key[2] = a1; p.key[3] = a1 + 1;
        p.wOld = w0; p.wNew = w1; p.numReads = 4;
        return p;
    }

    static float evalMulti (const MultiCycles& mc, int idx, float fr, float wTk) noexcept
    {
        const float h0 = hermite (mc.c[0] + idx, fr, mc.scaleOld);
        if (mc.mode == StepPlan::kPairScale)
        {
            const float h1 = hermite (mc.c[1] + idx, fr, mc.scaleNew);
            return lerp (h0, h1, wTk);
        }
        const float h1 = hermite (mc.c[1] + idx, fr, mc.mode == StepPlan::kTriSingleOld ? mc.scaleNew : mc.scaleOld);
        const float h2 = hermite (mc.c[2] + idx, fr, mc.scaleNew);
        float oldVal, newVal;
        if (mc.mode == StepPlan::kTriSharedMid)
        {
            oldVal = lerp (h0, h1, mc.wOld);
            newVal = lerp (h1, h2, mc.wNew);
        }
        else if (mc.mode == StepPlan::kTriSingleOld)
        {
            oldVal = h0;
            newVal = lerp (h1, h2, mc.wNew);
        }
        else if (mc.mode == StepPlan::kTriSingleNew)
        {
            oldVal = lerp (h0, h1, mc.wOld);
            newVal = h2;
        }
        else
        {
            const float h3 = hermite (mc.c[3] + idx, fr, mc.scaleNew);
            oldVal = lerp (h0, h1, mc.wOld);
            newVal = lerp (h2, h3, mc.wNew);
        }
        return lerp (oldVal, newVal, wTk);
    }

#if SB_NEON
    /** hermite () of four positions at once: base[lane] + idx[lane] is x[0] of the lane. The operations of the scalar function, lane by lane. */
    static float32x4_t hermite4 (const float* const base[4], int32x4_t idx, float32x4_t fr) noexcept
    {
        // rows: [x[-1], x[0], x[1], x[2]] of each lane's position, transposed into x[-1], x[0], x[1], x[2] vectors
        int32_t ii[4];
        vst1q_s32 (ii, idx);
        const float32x4_t r0 = vld1q_f32 (base[0] + ii[0] - 1), r1 = vld1q_f32 (base[1] + ii[1] - 1), r2 = vld1q_f32 (base[2] + ii[2] - 1), r3 = vld1q_f32 (base[3] + ii[3] - 1);
        const float32x4x2_t t01 = vtrnq_f32 (r0, r1), t23 = vtrnq_f32 (r2, r3);
        const float32x4_t xm1 = vcombine_f32 (vget_low_f32 (t01.val[0]), vget_low_f32 (t23.val[0]));
        const float32x4_t x0 = vcombine_f32 (vget_low_f32 (t01.val[1]), vget_low_f32 (t23.val[1]));
        const float32x4_t x1 = vcombine_f32 (vget_high_f32 (t01.val[0]), vget_high_f32 (t23.val[0]));
        const float32x4_t x2 = vcombine_f32 (vget_high_f32 (t01.val[1]), vget_high_f32 (t23.val[1]));
        const float32x4_t half = vdupq_n_f32 (0.5f);
        const float32x4_t c1 = vmulq_f32 (half, vsubq_f32 (x1, xm1));
        float32x4_t c2 = neon::msub (xm1, vdupq_n_f32 (2.5f), x0);
        c2 = vaddq_f32 (c2, vaddq_f32 (x1, x1)); // 2 x1: the sum is exactly the product
        c2 = neon::msub (c2, half, x2);
        const float32x4_t c3 = neon::madd (vmulq_f32 (half, vsubq_f32 (x2, xm1)), vdupq_n_f32 (1.5f), vsubq_f32 (x0, x1));
        return neon::madd (x0, neon::madd (c1, neon::madd (c2, c3, fr), fr), fr);
    }
    static float32x4_t hermite4 (const float* const base[4], int32x4_t idx, float32x4_t fr, float32x4_t /*vscale*/) noexcept
    {
        return hermite4 (base, idx, fr);
    }
    /** hermite () of four int16 positions at once, converting to float and multiplying by vscale once at the end (matches scalar hermite (int16_t*, ...)). */
    static float32x4_t hermite4 (const int16_t* const base[4], int32x4_t idx, float32x4_t fr, float32x4_t vscale) noexcept
    {
        int32_t ii[4];
        vst1q_s32 (ii, idx);
        return hermite4At (base, ii, fr, vscale);
    }
    static float32x4_t hermite4At (const int16_t* const base[4], const int32_t ii[4], float32x4_t fr, float32x4_t vscale) noexcept
    {
        // Transpose the four neighbourhoods before widening. Each column fits in a single D register.
        const auto a = vtrn_s16 (vld1_s16 (base[0] + ii[0] - 1), vld1_s16 (base[1] + ii[1] - 1));
        const auto b = vtrn_s16 (vld1_s16 (base[2] + ii[2] - 1), vld1_s16 (base[3] + ii[3] - 1));
        const auto even = vtrn_s32 (vreinterpret_s32_s16 (a.val[0]), vreinterpret_s32_s16 (b.val[0]));
        const auto odd = vtrn_s32 (vreinterpret_s32_s16 (a.val[1]), vreinterpret_s32_s16 (b.val[1]));
        // Twice each coefficient is an integer of magnitude below 2^20. Widen
        // the differences first and convert with a one-bit scale, exactly.
        const auto xm1 = vreinterpret_s16_s32 (even.val[0]), x0i = vreinterpret_s16_s32 (odd.val[0]);
        const auto x1 = vreinterpret_s16_s32 (even.val[1]), x2 = vreinterpret_s16_s32 (odd.val[1]);
        const auto d = vsubl_s16 (x1, x0i), b1 = vsubl_s16 (x1, xm1);
        const auto b3 = vmlsq_n_s32 (vsubl_s16 (x2, xm1), d, 3);
        const auto b2 = vsubq_s32 (vshlq_n_s32 (d, 1), vaddq_s32 (b1, b3));
        const auto x0 = vcvtq_f32_s32 (vmovl_s16 (x0i)), c1 = vcvtq_n_f32_s32 (b1, 1);
        const auto c2 = vcvtq_n_f32_s32 (b2, 1), c3 = vcvtq_n_f32_s32 (b3, 1);
        const float32x4_t res = neon::madd (x0, neon::madd (c1, neon::madd (c2, c3, fr), fr), fr);
        return vmulq_f32 (res, vscale);
    }
    static float32x4_t evalMulti4 (const MultiCycles& mc, int32x4_t idx, float32x4_t fr, float32x4_t wTk, float32x4_t vscaleOld, float32x4_t vscaleNew) noexcept
    {
        const int16_t* const b0[4] = { mc.c[0], mc.c[0], mc.c[0], mc.c[0] };
        const int16_t* const b1[4] = { mc.c[1], mc.c[1], mc.c[1], mc.c[1] };
        const float32x4_t h0 = hermite4 (b0, idx, fr, vscaleOld);
        if (mc.mode == StepPlan::kPairScale)
        {
            const float32x4_t h1 = hermite4 (b1, idx, fr, vscaleNew);
            return simd::lerp4 (h0, h1, wTk);
        }
        const int16_t* const b2[4] = { mc.c[2], mc.c[2], mc.c[2], mc.c[2] };
        const float32x4_t h1 = hermite4 (b1, idx, fr, mc.mode == StepPlan::kTriSingleOld ? vscaleNew : vscaleOld);
        const float32x4_t h2 = hermite4 (b2, idx, fr, vscaleNew);
        float32x4_t oldVal, newVal;
        if (mc.mode == StepPlan::kTriSharedMid)
        {
            oldVal = simd::lerp4 (h0, h1, vdupq_n_f32 (mc.wOld));
            newVal = simd::lerp4 (h1, h2, vdupq_n_f32 (mc.wNew));
        }
        else if (mc.mode == StepPlan::kTriSingleOld)
        {
            oldVal = h0;
            newVal = simd::lerp4 (h1, h2, vdupq_n_f32 (mc.wNew));
        }
        else if (mc.mode == StepPlan::kTriSingleNew)
        {
            oldVal = simd::lerp4 (h0, h1, vdupq_n_f32 (mc.wOld));
            newVal = h2;
        }
        else
        {
            const int16_t* const b3[4] = { mc.c[3], mc.c[3], mc.c[3], mc.c[3] };
            const float32x4_t h3 = hermite4 (b3, idx, fr, vscaleNew);
            oldVal = simd::lerp4 (h0, h1, vdupq_n_f32 (mc.wOld));
            newVal = simd::lerp4 (h2, h3, vdupq_n_f32 (mc.wNew));
        }
        return simd::lerp4 (oldVal, newVal, wTk);
    }

    /** ffloor () of dsp/util.h for |x| < 4194304 (the caller sees to that, it is the domain of this function): the truncation, minus one where it went up. The test "went up" is the
        integer form of x < float (truncation) (neoncmp::belowTruncation: the IEEE compare for all 2^32 bit patterns, one NEON sequence on both architectures; a float compare
        is scalar code per lane on 32 bit ARM). Domain, besides |x| < 2^22: x is not -0 (ffloor (-0) is -0, this gives +0: a phase is never -0, it is a multiple of 2^-24 or a sum / product with one) and not subnormal: for a negative subnormal x the integer form is true (IEEE), the flush-to-zero float compare was false. */
    static float32x4_t ffloor4 (float32x4_t x) noexcept
    {
        const int32x4_t i = vcvtq_s32_f32 (x);
        const uint32x4_t less = neoncmp::belowTruncation (x, i);
        return vcvtq_f32_s32 (vaddq_s32 (i, vreinterpretq_s32_u32 (less))); // a true lane is all ones: -1
    }
    /** fastmath::sinCycles () of four phases: the same truncation, wrap, table position and interpolation. Domain (kept by the callers, which pass phases of the oscillator in cycles):
        |c| < 2^23 (sinCycles () returns 0 or the NaN beyond) and c not subnormal (see the wrap compare below). */
    static float32x4_t sinCycles4 (float32x4_t c) noexcept
    {
        float32x4_t w = vsubq_f32 (c, vcvtq_f32_s32 (vcvtq_s32_f32 (c)));
        // w < 0 as the integer compare (neoncmp::ltZero: the IEEE compare for all 2^32 bit patterns). w is the phase itself or a multiple of its ulp, so it is subnormal only for a
        // subnormal phase c, which the callers never pass (their phases are multiples of 2^-24 or results of arithmetic on them): the IEEE and the flush-to-zero compare agree then.
        w = vbslq_f32 (neoncmp::ltZero (w), vaddq_f32 (w, vdupq_n_f32 (1.0f)), w);
        const float32x4_t pos = vmulq_f32 (w, vdupq_n_f32 (1024.0f));
        const int32x4_t i = vminq_s32 (vcvtq_s32_f32 (pos), vdupq_n_s32 (1023));
        const float32x4_t fr = vsubq_f32 (pos, vcvtq_f32_s32 (i));
        int32_t ii[4];
        vst1q_s32 (ii, i);
        const float lo[4] = { fastmath::kSine.v[ii[0]], fastmath::kSine.v[ii[1]], fastmath::kSine.v[ii[2]], fastmath::kSine.v[ii[3]] };
        const float hi[4] = { fastmath::kSine.v[ii[0] + 1], fastmath::kSine.v[ii[1] + 1], fastmath::kSine.v[ii[2] + 1], fastmath::kSine.v[ii[3] + 1] };
        const float32x4_t a = vld1q_f32 (lo);
        return neon::madd (a, vsubq_f32 (vld1q_f32 (hi), a), fr);
    }
    /** The warps that only move the phase (and, Formant, set a window), for which warpPhase4 () has the four lane form. */
    static bool lanePhaseWarp (int type) noexcept
    {
        return type == kWarpNone || type == kWarpSync || type == kWarpSyncVar || type == kWarpFormant || type == kWarpBendBoth || type == kWarpBendPlus
            || type == kWarpBendMinus;
    }
    static float32x4_t div4 (float32x4_t a, float32x4_t b) noexcept
    {
   #if defined(__aarch64__)
        return vdivq_f32 (a, b);
   #else
        float32x4_t r = vrecpeq_f32 (b);
        r = vmulq_f32 (r, vrecpsq_f32 (b, r));
        r = vmulq_f32 (r, vrecpsq_f32 (b, r));
        return vmulq_f32 (a, r);
   #endif
    }
    /** What a warp takes from the amount in the lane form: the factor of the phase (Sync, Sync Var, Formant) or of the Bend map, the drive of Tube (tubeGroup4 ()). */
    static float lanePhaseRate (int type, float a) noexcept
    {
        switch (type)
        {
            case kWarpSync: return 1.0f + syncRatioMinus1 (a);
            case kWarpSyncVar: return 1.0f + a * 11.0f;
            case kWarpFormant: return 1.0f + a * 7.0f;
            case kWarpBendPlus: case kWarpBendMinus: case kWarpBendBoth: return bendFactor (type, a);
            case kWarpDistTube: return tubeDrive (a);
            default: return 0.0f;
        }
    }
    /** tubeTransfer (), four samples in place, each with its own tubeDrive (): the same expression (div4 (): exact on AArch64). */
    static void tubeGroup4 (float* y, float32x4_t drive) noexcept
    {
        const float32x4_t one = vdupq_n_f32 (1.0f), x = vld1q_f32 (y);
        vst1q_f32 (y, div4 (x, neon::msub (one, drive, vsubq_f32 (one, vabsq_f32 (x)))));
    }
    /** warpPhase () of warp.h, four phases at once, each with its own lanePhaseRate (), for the types of lanePhaseWarp (): the same expressions in the same order. `fast`: the table sine of the Math
        economy group (sinCycles4); otherwise the library sine and cosine, called for each lane as the scalar function calls them. */
    static float32x4_t warpPhase4 (int type, float32x4_t p, float32x4_t rate, float ph, float32x4_t& window, bool fast) noexcept
    {
        const float32x4_t half = vdupq_n_f32 (0.5f);
        window = vdupq_n_f32 (1.0f);
        auto frac4 = [] (float32x4_t x) noexcept { return vsubq_f32 (x, ffloor4 (x)); };

        auto cs4 = [fast] (float32x4_t c) noexcept
        {
            if (fast)
                return sinCycles4 (vaddq_f32 (c, vdupq_n_f32 (0.25f)));
            float t[4];
            vst1q_f32 (t, c);
            for (float& v : t)
                v = std::cos (kTwoPif * v);
            return vld1q_f32 (t);
        };
        switch (type)
        {
            case kWarpSync: return frac4 (vmulq_f32 (p, rate));
            case kWarpBendPlus: case kWarpBendMinus: case kWarpBendBoth:
            {
                const float32x4_t one = vdupq_n_f32 (1.0f), h = vminq_f32 (p, vsubq_f32 (one, p));
                const float32x4_t y = div4 (vmulq_f32 (rate, h), neon::madd (one, vmulq_f32 (vsubq_f32 (rate, one), vdupq_n_f32 (2.0f)), h));
                return vbslq_f32 (vcltq_f32 (p, half), y, vsubq_f32 (one, y));
            }
            case kWarpSyncVar: return frac4 (neon::madd (vdupq_n_f32 (ph), p, rate));
            case kWarpFormant:
                window = neon::msub (half, half, cs4 (p));
                return frac4 (vsubq_f32 (neon::madd (vdupq_n_f32 (ph), p, rate), half));
            default: return p;
        }
    }
    /** The phase of four 32 bit phases, 0 .. 1 (the first operations of sampleAt ()). */
    static float32x4_t phaseOf4 (const uint32_t* phs) noexcept
    {
        return vmulq_f32 (vcvtq_f32_u32 (vshrq_n_u32 (vld1q_u32 (phs), 8)), vdupq_n_f32 (1.0f / 16777216.0f));
    }
    /** The phase stage of warpedGroup4 (): the phases p through the two warps (a slot that is not a phase warp of lanePhaseWarp () leaves them as warpPhase () does: the sample domain
        warps and the modulation ones return p), and the window. */
    void phaseStage4 (float32x4_t p, float32x4_t rate0, float32x4_t rate1, float32x4_t& pp, float32x4_t& window, float32x4_t sw = vdupq_n_f32 (0.0f)) const noexcept
    {
        window = vdupq_n_f32 (1.0f);
        float32x4_t w2 = window;
        pp = p;
        auto sync4 = [&] (float32x4_t x, float32x4_t rate) noexcept
        {
            const float32x4_t one = vdupq_n_f32 (1.0f);
            const float32x4_t corr = vbslq_f32 (vcgeq_f32 (x, sw), vmulq_f32 (sw, vsubq_f32 (rate, one)), vdupq_n_f32 (0.0f));
            const float32x4_t y = vsubq_f32 (vmulq_f32 (x, rate), corr);
            return vsubq_f32 (y, ffloor4 (y));
        };
        if (tick.warp[1] != 0)
            pp = tick.warp[1] == kWarpSync ? sync4 (pp, rate1) : warpPhase4 (tick.warp[1], pp, rate1, tick.warpPhase[1], w2, tick.fastMath);
        if (tick.warp[0] != 0)
            pp = tick.warp[0] == kWarpSync ? sync4 (pp, rate0) : warpPhase4 (tick.warp[0], pp, rate0, tick.warpPhase[0], window, tick.fastMath);
        window = vmulq_f32 (window, w2);
    }
    /** The table read of four samples at the warped phases pp (the wrap, the Hermite read of the first cycle and the second one with the weights wbs, the window): the rest of
        sampleAt () for no cross signal and no filter stage. */
    template <typename SampleT>
    static void readGroup4 (float* dst, float32x4_t pp, float32x4_t window, const float* wbs, const SampleT* cA, const SampleT* cB, float fscale, int N, float scale = 1.0f, const OctaveRead& octave = {}) noexcept
    {
        const float32x4_t q = vsubq_f32 (pp, ffloor4 (pp));
        if (octave.on())
        {
            octave.at4 (dst, q, wbs);
            vst1q_f32 (dst, vmulq_f32 (vld1q_f32 (dst), window));
            return;
        }
        const float32x4_t pos = vmulq_f32 (q, vdupq_n_f32 (fscale));
        const int32x4_t idx = vminq_s32 (vmaxq_s32 (vcvtq_s32_f32 (pos), vdupq_n_s32 (0)), vdupq_n_s32 (N));
        const float32x4_t fr = vsubq_f32 (pos, vcvtq_f32_s32 (idx));
        const float32x4_t vsc = vdupq_n_f32 (scale);
        const SampleT* const baseA[4] = { cA, cA, cA, cA };
        float32x4_t r = hermite4 (baseA, idx, fr, vsc);
        if (cB != nullptr)
        {
            const SampleT* const baseB[4] = { cB, cB, cB, cB };
            r = neon::madd (r, vsubq_f32 (hermite4 (baseB, idx, fr, vsc), r), vld1q_f32 (wbs));
        }
        vst1q_f32 (dst, vmulq_f32 (r, window));
    }
    static void readGroup4Multi (float* dst, float32x4_t pp, float32x4_t window, const float* wbs, const MultiCycles& mc, float fscale, int N) noexcept
    {
        const float32x4_t q = vsubq_f32 (pp, ffloor4 (pp));
        const float32x4_t pos = vmulq_f32 (q, vdupq_n_f32 (fscale));
        const int32x4_t idx = vminq_s32 (vmaxq_s32 (vcvtq_s32_f32 (pos), vdupq_n_s32 (0)), vdupq_n_s32 (N));
        const float32x4_t fr = vsubq_f32 (pos, vcvtq_f32_s32 (idx));
        const float32x4_t r = evalMulti4 (mc, idx, fr, vld1q_f32 (wbs), vdupq_n_f32 (mc.scaleOld), vdupq_n_f32 (mc.scaleNew));
        vst1q_f32 (dst, vmulq_f32 (r, window));
    }
    /** Four samples of the oversampled path at the phases phs[0 .. 3] (sampleAt () of render () for two phase warps, no cross signal, no filter stage): the phase
        through the two warps, the wrap, the table read (and the second cycle with the weights wbs), the window. */
    template <typename SampleT>
    void warpedGroup4 (float* dst, const uint32_t* phs, const float* wbs, const SampleT* cA, const SampleT* cB, float fscale, int N, float32x4_t rate0, float32x4_t rate1, float scale = 1.0f, const OctaveRead& octave = {}, float32x4_t sw = vdupq_n_f32 (0.0f)) const noexcept
    {
        float32x4_t pp, window;
        phaseStage4 (phaseOf4 (phs), rate0, rate1, pp, window, sw);
        readGroup4 (dst, pp, window, wbs, cA, cB, fscale, N, scale, octave);
    }
    void warpedGroup4Multi (float* dst, const uint32_t* phs, const float* wbs, const MultiCycles& mc, float fscale, int N, float32x4_t rate0, float32x4_t rate1, float32x4_t sw = vdupq_n_f32 (0.0f)) const noexcept
    {
        float32x4_t pp, window;
        phaseStage4 (phaseOf4 (phs), rate0, rate1, pp, window, sw);
        readGroup4Multi (dst, pp, window, wbs, mc, fscale, N);
    }
    /** Four samples of PD alone (pdSample () of render ()): the phase p + t with t = (m + offset) * depth made by the caller for each sample (it holds the
        interpolated modulator), wrapped (warpPhase ()), then the table read; no window, and the sample stage of these warps does nothing. */
    template <typename SampleT>
    static void pdGroup4 (float* dst, const uint32_t* phs, const float* tpd, const float* wbs, const SampleT* cA, const SampleT* cB, float fscale, int N, float scale = 1.0f, const OctaveRead& octave = {}) noexcept
    {
        const float32x4_t x = vaddq_f32 (phaseOf4 (phs), vld1q_f32 (tpd));
        readGroup4 (dst, vsubq_f32 (x, ffloor4 (x)), vdupq_n_f32 (1.0f), wbs, cA, cB, fscale, N, scale, octave);
    }
    static void pdGroup4Multi (float* dst, const uint32_t* phs, const float* tpd, const float* wbs, const MultiCycles& mc, float fscale, int N) noexcept
    {
        const float32x4_t x = vaddq_f32 (phaseOf4 (phs), vld1q_f32 (tpd));
        readGroup4Multi (dst, vsubq_f32 (x, ffloor4 (x)), vdupq_n_f32 (1.0f), wbs, mc, fscale, N);
    }
#endif

    /** The plain table read of one voice over a chunk (no warp): `n` samples from `ph`, added to L / R. The NEON version does four samples at a time with the operations
        of the scalar loop (the phases come from an integer prefix sum of the increments, kept in registers, the four table reads are four loads transposed into lanes).
        A steady voice (the increment and both gains of the previous and the current period are bit equal and finite: lerp (a, a, t) = a + 0 * t = a + 0) takes the steady
        form: the four phases are vph + {0, inc, 2 inc, 3 inc}, the gains are constants, and the ramp t and the increment ramp are not computed (bit identical: the same
        integer phase progression modulo 2^32 and the same gains). `allowSteady` false: the general form always (tests). */
    template <typename SampleT>
    static void renderPlain (float* L, float* R, int t0, int n, uint32_t& ph, const SampleT* cA, const SampleT* cB, float wB0, float wB1, float fscale, int N, float pg, float cgl,
                             float pgr, float cgr, float pinc, float cinc, float invP, float invN, bool allowSteady = true, float scale = 1.0f) noexcept
    {
        // invN: 1 / n when n is a power of two (then (k + 1) / n = (k + 1) * invN exactly), else 0 and the weights are divided
        int k = 0;
#if SB_NEON
        const bool steady = allowSteady && sameBits (pinc, cinc) && sameBits (pg, cgl) && sameBits (pgr, cgr) && std::isfinite (pinc) && std::isfinite (pg) && std::isfinite (pgr);
        if (steady)
            k = renderPlainLanes<true> (L, R, t0, n, ph, cA, cB, wB0, wB1, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, invN, scale);
        else
            k = renderPlainLanes<false> (L, R, t0, n, ph, cA, cB, wB0, wB1, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, invN, scale);
#else
        (void) allowSteady;
#endif
        for (; k < n; ++k)
        {
            const float t = static_cast<float> (t0 + k + 1) * invP;
            const float p = static_cast<float> (ph >> 8) * (1.0f / 16777216.0f);
            const float pos = p * fscale;
            const int idx = std::clamp (static_cast<int> (pos), 0, N);
            const float fr = pos - static_cast<float> (idx);
            float y = hermite (cA + idx, fr, scale);
            if (cB != nullptr)
                y = lerp (y, hermite (cB + idx, fr, scale), lerp (wB0, wB1, invN > 0.0f ? static_cast<float> (k + 1) * invN : static_cast<float> (k + 1) / static_cast<float> (n)));
            L[k] += y * lerp (pg, cgl, t);
            R[k] += y * lerp (pgr, cgr, t);
            ph += static_cast<uint32_t> (lerp (pinc, cinc, t) * 4294967296.0f); // x * 2^32 is exact in float: the same integer as the double product
        }
    }
    /** The modulator signal of one plain voice, read from its cycle at twice the rate: out[2 k] at the host sample k, out[2 k + 1] half a sample later, out[2 n] the first sample after the call. */
    static void readModulator (float* out, int t0, int n, uint32_t ph, const float* cA, const float* cB, float wB0, float wB1, float gain0, float gain1, float pinc, float cinc, float invP) noexcept
    {
        for (int k = 0; k <= n; ++k)
        {
            const float t = std::min (1.0f, static_cast<float> (t0 + k + 1) * invP), w = lerp (wB0, wB1, static_cast<float> (k + 1) / static_cast<float> (n)), g = lerp (gain0, gain1, t);
            const uint32_t inc = static_cast<uint32_t> (lerp (pinc, cinc, t) * 4294967296.0f);
            for (int half = 0; half < (k < n ? 2 : 1); ++half)
            {
                const float pos = static_cast<float> ((ph + (half != 0 ? inc >> 1 : 0u)) >> 8) * (static_cast<float> (Wavetable::kCycle) / 16777216.0f);
                const int idx = std::clamp (static_cast<int> (pos), 0, static_cast<int> (Wavetable::kCycle));
                const float fr = pos - static_cast<float> (idx);
                float y = hermite (cA + idx, fr, 1.0f);
                if (cB != nullptr)
                    y = lerp (y, hermite (cB + idx, fr, 1.0f), w);
                out[2 * k + half] = y * g;
            }
            ph += inc;
        }
    }
    static void renderPlainMulti (float* L, float* R, int t0, int n, uint32_t& ph, const MultiCycles& mc, float wB0, float wB1, float fscale, int N, float pg, float cgl,
                                  float pgr, float cgr, float pinc, float cinc, float invP, float invN) noexcept
    {
        int k = 0;
#if SB_NEON
        const float32x4_t vwb0 = vdupq_n_f32 (wB0), vdwb = vdupq_n_f32 (wB1 - wB0), vinvN = vdupq_n_f32 (invN);
        const int32_t kfirst[4] = { 1, 2, 3, 4 };
        int32x4_t vk = vld1q_s32 (kfirst);
        const float32x4_t vinv = vdupq_n_f32 (1.0f / 16777216.0f), vscale = vdupq_n_f32 (fscale), vtwo32 = vdupq_n_f32 (4294967296.0f), vinvP = vdupq_n_f32 (invP);
        const float32x4_t vmcScaleOld = vdupq_n_f32 (mc.scaleOld), vmcScaleNew = vdupq_n_f32 (mc.scaleNew);
        const float32x4_t vpinc = vdupq_n_f32 (pinc), vdinc = vsubq_f32 (vdupq_n_f32 (cinc), vpinc);
        const float32x4_t vpg = vdupq_n_f32 (pg), vdgl = vsubq_f32 (vdupq_n_f32 (cgl), vpg), vpgr = vdupq_n_f32 (pgr), vdgr = vsubq_f32 (vdupq_n_f32 (cgr), vpgr);
        const int32x4_t vzero = vdupq_n_s32 (0), vN = vdupq_n_s32 (N), vfour = vdupq_n_s32 (4);
        const uint32x4_t uzero = vdupq_n_u32 (0);
        const int32_t first[4] = { t0 + 1, t0 + 2, t0 + 3, t0 + 4 };
        int32x4_t vidx = vld1q_s32 (first);
        uint32x4_t vph = vdupq_n_u32 (ph);
        const bool powerOfTwoN = invN > 0.0f;
        for (; k + 4 <= n; k += 4)
        {
            const float32x4_t t = vmulq_f32 (vcvtq_f32_s32 (vidx), vinvP);
            vidx = vaddq_s32 (vidx, vfour);
            const uint32x4_t inc = vcvtq_u32_f32 (vmulq_f32 (neon::madd (vpinc, vdinc, t), vtwo32));
            const uint32x4_t s1 = vaddq_u32 (inc, vextq_u32 (uzero, inc, 3));
            const uint32x4_t s2 = vaddq_u32 (s1, vextq_u32 (uzero, s1, 2));
            const uint32x4_t phs = vaddq_u32 (vph, vextq_u32 (uzero, s2, 3));
            vph = vaddq_u32 (vph, vdupq_lane_u32 (vget_high_u32 (s2), 1));
            const float32x4_t p = vmulq_f32 (vcvtq_f32_u32 (vshrq_n_u32 (phs, 8)), vinv);
            const float32x4_t pos = vmulq_f32 (p, vscale);
            const int32x4_t idx = vminq_s32 (vmaxq_s32 (vcvtq_s32_f32 (pos), vzero), vN);
            const float32x4_t fr = vsubq_f32 (pos, vcvtq_f32_s32 (idx));
            float32x4_t wkv;
            if (powerOfTwoN)
                wkv = neon::madd (vwb0, vdwb, vmulq_f32 (vcvtq_f32_s32 (vk), vinvN));
            else
            {
                float wk[4];
                for (int j = 0; j < 4; ++j)
                    wk[j] = lerp (wB0, wB1, static_cast<float> (k + j + 1) / static_cast<float> (n));
                wkv = vld1q_f32 (wk);
            }
            vk = vaddq_s32 (vk, vfour);
            const float32x4_t y = evalMulti4 (mc, idx, fr, wkv, vmcScaleOld, vmcScaleNew);
            const float32x4_t gl = neon::madd (vpg, vdgl, t);
            const float32x4_t gr = neon::madd (vpgr, vdgr, t);
            vst1q_f32 (L + k, neon::madd (vld1q_f32 (L + k), y, gl));
            vst1q_f32 (R + k, neon::madd (vld1q_f32 (R + k), y, gr));
        }
        ph = vgetq_lane_u32 (vph, 0);
#endif
        for (; k < n; ++k)
        {
            const float t = static_cast<float> (t0 + k + 1) * invP;
            const float p = static_cast<float> (ph >> 8) * (1.0f / 16777216.0f);
            const float pos = p * fscale;
            const int idx = std::clamp (static_cast<int> (pos), 0, N);
            const float fr = pos - static_cast<float> (idx);
            const float wk = lerp (wB0, wB1, invN > 0.0f ? static_cast<float> (k + 1) * invN : static_cast<float> (k + 1) / static_cast<float> (n));
            const float y = evalMulti (mc, idx, fr, wk);
            L[k] += y * lerp (pg, cgl, t);
            R[k] += y * lerp (pgr, cgr, t);
            ph += static_cast<uint32_t> (lerp (pinc, cinc, t) * 4294967296.0f);
        }
    }
#if SB_NEON
    static void renderPlain2x (float* dst, uint32_t& phase, const int16_t* cycle, float fscale, float scale,
                               int t0, int n, float invP, float from, float to) noexcept
    {
        const int16_t* const bases[4] = { cycle, cycle, cycle, cycle };
        auto read = [&] (uint32x4_t phs) noexcept
        {
            // The unsigned top 24 bits give a phase in [0,1). No warp can move it outside the cycle.
            const auto p = vmulq_n_f32 (vcvtq_f32_u32 (vshrq_n_u32 (phs, 8)), 1.0f / 16777216.0f);
            const auto pos = vmulq_n_f32 (p, fscale);
            const auto idx = vcvtq_s32_f32 (pos);
            return hermite4 (bases, idx, vsubq_f32 (pos, vcvtq_f32_s32 (idx)), vdupq_n_f32 (scale));
        };
        const auto size = static_cast<uint32_t> (fscale);
        if (from == to && size >= 2 && size <= (1u << 24) && (size & (size - 1)) == 0)
        {
            const uint32_t step = static_cast<uint32_t> (from * 2147483648.0f);
            const uint32_t start[4] = { phase, phase + step, phase + 2u * step, phase + 3u * step };
            auto phs = vld1q_u32 (start);
            const auto stride = vdupq_n_u32 (4u * step);
            // Compute addresses on the integer core without waiting for NEON. For a power-of-two cycle
            // the index is the high bits. Removing the low byte gives exactly the same 24-bit phase
            // as read(), and scaling the remaining fraction by a power of two is exact.
            const int shift = 32 - __builtin_ctz (size);
            const auto mask = vdupq_n_u32 ((1u << shift) - 256u);
            for (int k = 0; k < n * 2; k += 4)
            {
                const int32_t idx[4] = { int (phase >> shift), int ((phase + step) >> shift),
                                         int ((phase + 2u * step) >> shift), int ((phase + 3u * step) >> shift) };
                const auto fr = vmulq_n_f32 (vcvtq_f32_u32 (vandq_u32 (phs, mask)), fscale * (1.0f / 4294967296.0f));
                vst1q_f32 (dst + k, hermite4At (bases, idx, fr, vdupq_n_f32 (scale)));
                phs = vaddq_u32 (phs, stride);
                phase += 4u * step;
            }
            return;
        }
        const auto zero = vdupq_n_u32 (0);
        auto base = vdupq_n_u32 (phase);
        for (int k = 0; k < n; k += 4)
        {
            const auto t = simd::ramp4 (t0, k, invP);
            const auto inc = vcvtq_u32_f32 (vmulq_n_f32 (simd::lerp4 (vdupq_n_f32 (from), vdupq_n_f32 (to), t), 2147483648.0f));
            // Truncate before doubling, as each frame advances by two identical integer steps.
            const auto step = vshlq_n_u32 (inc, 1);
            const auto pair = vaddq_u32 (step, vextq_u32 (zero, step, 3));
            const auto sum = vaddq_u32 (pair, vextq_u32 (zero, pair, 2));
            const auto even = vaddq_u32 (base, vextq_u32 (zero, sum, 3));
            base = vaddq_u32 (base, vdupq_lane_u32 (vget_high_u32 (sum), 1));
            const float32x4x2_t samples = { { read (even), read (vaddq_u32 (even, inc)) } };
            vst2q_f32 (dst + 2 * k, samples);
        }
        phase = vgetq_lane_u32 (base, 0);
    }

    /** The four sample groups of renderPlain (): returns the number of samples done (a multiple of 4), `ph` is advanced past them. Steady: see renderPlain (). */
    template <bool Steady, typename SampleT>
    static int renderPlainLanes (float* L, float* R, int t0, int n, uint32_t& ph, const SampleT* cA, const SampleT* cB, float wB0, float wB1, float fscale, int N, float pg, float cgl,
                                 float pgr, float cgr, float pinc, float cinc, float invP, float invN, float scale = 1.0f) noexcept
    {
        int k = 0;
        const float32x4_t vwb0 = vdupq_n_f32 (wB0), vdwb = vdupq_n_f32 (wB1 - wB0), vinvN = vdupq_n_f32 (invN);
        const int32_t kfirst[4] = { 1, 2, 3, 4 };
        int32x4_t vk = vld1q_s32 (kfirst); // k + j + 1
        const float32x4_t vinv = vdupq_n_f32 (1.0f / 16777216.0f), vscale = vdupq_n_f32 (fscale), vtwo32 = vdupq_n_f32 (4294967296.0f), vinvP = vdupq_n_f32 (invP);
        const float32x4_t vsc = vdupq_n_f32 (scale);
        // lerp4 (a, b, t) = a + (b - a) * t with the difference formed once
        const float32x4_t vpinc = vdupq_n_f32 (pinc), vdinc = vsubq_f32 (vdupq_n_f32 (cinc), vpinc);
        const float32x4_t vpg = vdupq_n_f32 (pg), vdgl = vsubq_f32 (vdupq_n_f32 (cgl), vpg), vpgr = vdupq_n_f32 (pgr), vdgr = vsubq_f32 (vdupq_n_f32 (cgr), vpgr);
        const int32x4_t vzero = vdupq_n_s32 (0), vN = vdupq_n_s32 (N), vfour = vdupq_n_s32 (4);
        const uint32x4_t uzero = vdupq_n_u32 (0);
        const int32_t first[4] = { t0 + 1, t0 + 2, t0 + 3, t0 + 4 };
        int32x4_t vidx = vld1q_s32 (first); // t0 + k + 1 + lane (simd::ramp4 (t0, k, invP) = this times invP)
        uint32x4_t vph = vdupq_n_u32 (ph);
        // steady: the increment (vinc + vdinc * t with vdinc = 0 and t >= 0 is vinc + 0, the same vector operations here), its multiples for the four lanes and the gains
        const float32x4_t vzf = vdupq_n_f32 (0.0f);
        const uint32x4_t incS = vcvtq_u32_f32 (vmulq_f32 (vaddq_f32 (vpinc, vzf), vtwo32));
        const uint32_t incScalar = vgetq_lane_u32 (incS, 0);
        const uint32_t stepArr[4] = { 0u, incScalar, 2u * incScalar, 3u * incScalar };
        const uint32x4_t step4 = vld1q_u32 (stepArr);
        const uint32x4_t adv4 = vshlq_n_u32 (incS, 2);
        const float32x4_t gSl = vaddq_f32 (vpg, vzf), gSr = vaddq_f32 (vpgr, vzf);
        const bool powerOfTwoN = invN > 0.0f; // the scalar compare once, not in the lane loop
        for (; k + 4 <= n; k += 4)
        {
            uint32x4_t phs;
            float32x4_t t = vzf;
            if (Steady)
            {
                phs = vaddq_u32 (vph, step4);
                vph = vaddq_u32 (vph, adv4);
            }
            else
            {
                t = vmulq_f32 (vcvtq_f32_s32 (vidx), vinvP);
                vidx = vaddq_s32 (vidx, vfour);
                // the increments of the four samples, the phase before each of them (an exclusive prefix sum modulo 2^32) and the phase after the last
                const uint32x4_t inc = vcvtq_u32_f32 (vmulq_f32 (neon::madd (vpinc, vdinc, t), vtwo32));
                const uint32x4_t s1 = vaddq_u32 (inc, vextq_u32 (uzero, inc, 3));
                const uint32x4_t s2 = vaddq_u32 (s1, vextq_u32 (uzero, s1, 2));
                phs = vaddq_u32 (vph, vextq_u32 (uzero, s2, 3));
                vph = vaddq_u32 (vph, vdupq_lane_u32 (vget_high_u32 (s2), 1));
            }
            const float32x4_t p = vmulq_f32 (vcvtq_f32_u32 (vshrq_n_u32 (phs, 8)), vinv);
            const float32x4_t pos = vmulq_f32 (p, vscale);
            const int32x4_t idx = vminq_s32 (vmaxq_s32 (vcvtq_s32_f32 (pos), vzero), vN);
            const float32x4_t fr = vsubq_f32 (pos, vcvtq_f32_s32 (idx));
            const SampleT* const bA[4] = { cA, cA, cA, cA };
            float32x4_t y = hermite4 (bA, idx, fr, vsc);
            if (cB != nullptr)
            {
                const SampleT* const bB[4] = { cB, cB, cB, cB };
                const float32x4_t yB = hermite4 (bB, idx, fr, vsc);
                float32x4_t wkv;
                if (powerOfTwoN)
                    wkv = neon::madd (vwb0, vdwb, vmulq_f32 (vcvtq_f32_s32 (vk), vinvN)); // lerp (wB0, wB1, (k + j + 1) / n)
                else
                {
                    float wk[4];
                    for (int j = 0; j < 4; ++j)
                        wk[j] = lerp (wB0, wB1, static_cast<float> (k + j + 1) / static_cast<float> (n));
                    wkv = vld1q_f32 (wk);
                }
                y = simd::lerp4 (y, yB, wkv);
            }
            vk = vaddq_s32 (vk, vfour);
            const float32x4_t gl = Steady ? gSl : neon::madd (vpg, vdgl, t);
            const float32x4_t gr = Steady ? gSr : neon::madd (vpgr, vdgr, t);
            vst1q_f32 (L + k, neon::madd (vld1q_f32 (L + k), y, gl));
            vst1q_f32 (R + k, neon::madd (vld1q_f32 (R + k), y, gr));
        }
        ph = vgetq_lane_u32 (vph, 0);
        return k;
    }
    /** Fast path (single-voice, unwarped, unmorphed, static-frame): overwrites L and R directly, skips second cycle blend, and when MonoGain computes L=R once. */
    template <bool Steady, bool MonoGain, typename SampleT>
    static int renderSimpleLanes (float* L, float* R, int t0, int n, uint32_t& ph, const SampleT* cA, float fscale, int N, float pg, float cgl,
                                  float pgr, float cgr, float pinc, float cinc, float invP, float scale = 1.0f) noexcept
    {
        int k = 0;
        const float32x4_t vinv = vdupq_n_f32 (1.0f / 16777216.0f), vscale = vdupq_n_f32 (fscale), vtwo32 = vdupq_n_f32 (4294967296.0f), vinvP = vdupq_n_f32 (invP);
        const float32x4_t vsc = vdupq_n_f32 (scale);
        const float32x4_t vpinc = vdupq_n_f32 (pinc), vdinc = vsubq_f32 (vdupq_n_f32 (cinc), vpinc);
        const float32x4_t vpg = vdupq_n_f32 (pg), vdgl = vsubq_f32 (vdupq_n_f32 (cgl), vpg);
        const float32x4_t vpgr = vdupq_n_f32 (pgr), vdgr = vsubq_f32 (vdupq_n_f32 (cgr), vpgr);
        const int32x4_t vzero = vdupq_n_s32 (0), vN = vdupq_n_s32 (N), vfour = vdupq_n_s32 (4);
        const uint32x4_t uzero = vdupq_n_u32 (0);
        const int32_t first[4] = { t0 + 1, t0 + 2, t0 + 3, t0 + 4 };
        int32x4_t vidx = vld1q_s32 (first);
        uint32x4_t vph = vdupq_n_u32 (ph);
        const float32x4_t vzf = vdupq_n_f32 (0.0f);
        const uint32x4_t incS = vcvtq_u32_f32 (vmulq_f32 (vaddq_f32 (vpinc, vzf), vtwo32));
        const uint32_t incScalar = vgetq_lane_u32 (incS, 0);
        const uint32_t stepArr[4] = { 0u, incScalar, 2u * incScalar, 3u * incScalar };
        const uint32x4_t step4 = vld1q_u32 (stepArr);
        const uint32x4_t adv4 = vshlq_n_u32 (incS, 2);
        const float32x4_t gSl = vaddq_f32 (vpg, vzf), gSr = vaddq_f32 (vpgr, vzf);
        const SampleT* const bA[4] = { cA, cA, cA, cA };
        for (; k + 4 <= n; k += 4)
        {
            uint32x4_t phs;
            float32x4_t t = vzf;
            if (Steady)
            {
                phs = vaddq_u32 (vph, step4);
                vph = vaddq_u32 (vph, adv4);
            }
            else
            {
                t = vmulq_f32 (vcvtq_f32_s32 (vidx), vinvP);
                vidx = vaddq_s32 (vidx, vfour);
                const uint32x4_t inc = vcvtq_u32_f32 (vmulq_f32 (neon::madd (vpinc, vdinc, t), vtwo32));
                const uint32x4_t s1 = vaddq_u32 (inc, vextq_u32 (uzero, inc, 3));
                const uint32x4_t s2 = vaddq_u32 (s1, vextq_u32 (uzero, s1, 2));
                phs = vaddq_u32 (vph, vextq_u32 (uzero, s2, 3));
                vph = vaddq_u32 (vph, vdupq_lane_u32 (vget_high_u32 (s2), 1));
            }
            const float32x4_t p = vmulq_f32 (vcvtq_f32_u32 (vshrq_n_u32 (phs, 8)), vinv);
            const float32x4_t pos = vmulq_f32 (p, vscale);
            const int32x4_t idx = vminq_s32 (vmaxq_s32 (vcvtq_s32_f32 (pos), vzero), vN);
            const float32x4_t fr = vsubq_f32 (pos, vcvtq_f32_s32 (idx));
            const float32x4_t y = hermite4 (bA, idx, fr, vsc);
            const float32x4_t gl = Steady ? gSl : neon::madd (vpg, vdgl, t);
            if (MonoGain)
            {
                const float32x4_t s = vmulq_f32 (y, gl);
                vst1q_f32 (L + k, s);
                vst1q_f32 (R + k, s);
            }
            else
            {
                const float32x4_t gr = Steady ? gSr : neon::madd (vpgr, vdgr, t);
                vst1q_f32 (L + k, vmulq_f32 (y, gl));
                vst1q_f32 (R + k, vmulq_f32 (y, gr));
            }
        }
        ph = vgetq_lane_u32 (vph, 0);
        return k;
    }
#endif
    template <typename SampleT>
    static void renderSimple (float* L, float* R, int t0, int n, uint32_t& ph, const SampleT* cA, float fscale, int N, float pg, float cgl,
                              float pgr, float cgr, float pinc, float cinc, float invP, float scale = 1.0f) noexcept
    {
        const bool monoGain = sameBits (pg, pgr) && sameBits (cgl, cgr);
        int k = 0;
#if SB_NEON
        const bool steady = sameBits (pinc, cinc) && sameBits (pg, cgl) && sameBits (pgr, cgr) && std::isfinite (pinc) && std::isfinite (pg) && std::isfinite (pgr);
        if (steady && monoGain)
            k = renderSimpleLanes<true, true> (L, R, t0, n, ph, cA, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, scale);
        else if (steady)
            k = renderSimpleLanes<true, false> (L, R, t0, n, ph, cA, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, scale);
        else if (monoGain)
            k = renderSimpleLanes<false, true> (L, R, t0, n, ph, cA, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, scale);
        else
            k = renderSimpleLanes<false, false> (L, R, t0, n, ph, cA, fscale, N, pg, cgl, pgr, cgr, pinc, cinc, invP, scale);
#endif
        for (; k < n; ++k)
        {
            const float t = static_cast<float> (t0 + k + 1) * invP;
            const float p = static_cast<float> (ph >> 8) * (1.0f / 16777216.0f);
            const float pos = p * fscale;
            const int idx = std::clamp (static_cast<int> (pos), 0, N);
            const float fr = pos - static_cast<float> (idx);
            const float y = hermite (cA + idx, fr, scale);
            const float l = y * lerp (pg, cgl, t);
            L[k] = l;
            R[k] = monoGain ? l : y * lerp (pgr, cgr, t);
            ph += static_cast<uint32_t> (lerp (pinc, cinc, t) * 4294967296.0f);
        }
    }

    /** The plain table read as it was before the optimisations (kept for the tests): one voice over a chunk (no warp): `n` samples from `ph`, added to L / R. The NEON version does four samples at a time with the operations
        of the scalar loop (the phases come from an integer prefix sum of the increments, the four table reads are four loads transposed into lanes). */
    template <typename SampleT>
    static void renderPlainReference (float* L, float* R, int t0, int n, uint32_t& ph, const SampleT* cA, const SampleT* cB, float wB0, float wB1, float fscale, int N, float pg, float cgl,
                             float pgr, float cgr, float pinc, float cinc, float invP, float scale = 1.0f) noexcept
    {
        int k = 0;
#if SB_NEON
        const float32x4_t vinv = vdupq_n_f32 (1.0f / 16777216.0f), vscale = vdupq_n_f32 (fscale), vtwo32 = vdupq_n_f32 (4294967296.0f);
        const float32x4_t vsc = vdupq_n_f32 (scale);
        const float32x4_t vpinc = vdupq_n_f32 (pinc), vcinc = vdupq_n_f32 (cinc);
        const float32x4_t vpg = vdupq_n_f32 (pg), vcgl = vdupq_n_f32 (cgl), vpgr = vdupq_n_f32 (pgr), vcgr = vdupq_n_f32 (cgr);
        const int32x4_t vzero = vdupq_n_s32 (0), vN = vdupq_n_s32 (N);
        for (; k + 4 <= n; k += 4)
        {
            const float32x4_t t = simd::ramp4 (t0, k, invP);
            // the increments of the four samples and the phase before each of them
            uint32_t inc[4], phs[4];
            vst1q_u32 (inc, vcvtq_u32_f32 (vmulq_f32 (simd::lerp4 (vpinc, vcinc, t), vtwo32)));
            uint32_t acc = ph;
            for (int j = 0; j < 4; ++j)
            {
                phs[j] = acc;
                acc += inc[j];
            }
            ph = acc;
            const float32x4_t p = vmulq_f32 (vcvtq_f32_u32 (vshrq_n_u32 (vld1q_u32 (phs), 8)), vinv);
            const float32x4_t pos = vmulq_f32 (p, vscale);
            const int32x4_t idx = vminq_s32 (vmaxq_s32 (vcvtq_s32_f32 (pos), vzero), vN);
            const float32x4_t fr = vsubq_f32 (pos, vcvtq_f32_s32 (idx));
            const SampleT* const bA[4] = { cA, cA, cA, cA };
            float32x4_t y = hermite4 (bA, idx, fr, vsc);
            if (cB != nullptr)
            {
                const SampleT* const bB[4] = { cB, cB, cB, cB };
                const float32x4_t yB = hermite4 (bB, idx, fr, vsc);
                float wk[4];
                for (int j = 0; j < 4; ++j)
                    wk[j] = lerp (wB0, wB1, static_cast<float> (k + j + 1) / static_cast<float> (n));
                y = simd::lerp4 (y, yB, vld1q_f32 (wk));
            }
            vst1q_f32 (L + k, neon::madd (vld1q_f32 (L + k), y, simd::lerp4 (vpg, vcgl, t)));
            vst1q_f32 (R + k, neon::madd (vld1q_f32 (R + k), y, simd::lerp4 (vpgr, vcgr, t)));
        }
#endif
        for (; k < n; ++k)
        {
            const float t = static_cast<float> (t0 + k + 1) * invP;
            const float p = static_cast<float> (ph >> 8) * (1.0f / 16777216.0f);
            const float pos = p * fscale;
            const int idx = std::clamp (static_cast<int> (pos), 0, N);
            const float fr = pos - static_cast<float> (idx);
            float y = hermite (cA + idx, fr, scale);
            if (cB != nullptr)
                y = lerp (y, hermite (cB + idx, fr, scale), lerp (wB0, wB1, static_cast<float> (k + 1) / static_cast<float> (n)));
            L[k] += y * lerp (pg, cgl, t);
            R[k] += y * lerp (pgr, cgr, t);
            ph += static_cast<uint32_t> (lerp (pinc, cinc, t) * 4294967296.0f); // x * 2^32 is exact in float: the same integer as the double product
        }
    }

    /** The 32 bit phases of all the voices (the phase memory and the phase legato carry them from one note to the next). */
    void getPhases (uint32_t* out) const noexcept { for (int i = 0; i < kMaxVoices; ++i) out[i] = phase[i]; }
    void setPhases (const uint32_t* in) noexcept { for (int i = 0; i < kMaxVoices; ++i) phase[i] = in[i]; }
    float laneInc (int lane) const noexcept { return lane >= 0 && lane < kMaxVoices ? curInc[lane] : 0.0f; }

    static constexpr int kMorphRebuild = 192, kMorphRebuildLow = 512; // the reference takes 192 samples from one position of the table to the next

private:
    static constexpr int kMorphGroups = 4, kSpreadGroups = 2;
    static constexpr int kCycleStride = Wavetable::kCycle + 4;                                                         // a whole cycle with its guard samples
    static constexpr int kMorphStride = Wavetable::kCycle + classicwt::kOctaveGuard;                                  // or an octave table with its own
    OscTick tick;
    std::vector<float> morphBuf;                 // [group][two buffers][kMorphStride]: the old and the new cycle of a group, by morphNewSlot (the roles swap at a rebuild)
    int morphNewSlot[kMorphGroups] = { 1, 1, 1, 1 };
    uint8_t laneGroup[kMaxVoices] = {}; // the cycle of every lane of an exact band oscillator (groupLanesByPitch ())
    bool morphKeyOk[kMorphGroups] = { false, false };
    int modulatorLane = 0;                               // the lowest unison voice: the one a warp of another oscillator hears, as loud as an oscillator without unison
    float prevModulatorGain = 0.0f, curModulatorGain = 0.0f;
    uint16_t octaveTop[kMorphGroups][2] = {};    // the harmonics of the octave table in each of these buffers (buildOctaveTable ()), 0 = a whole cycle of Wavetable::kCycle samples
    MorphCache::Key morphLastKey[kMorphGroups] = {};  // the arguments the new cycle of each group was built from (valid: morphLastKeyOk), for the held morph skip of updateMorph ()
    bool morphLastKeyOk[kMorphGroups] = { false, false };
    bool morphHeld[kMorphGroups] = { false, false };  // the old and the new cycle of the group are the same samples: the old buffer is stale and render () reads the new one alone
    static bool sameMorphKey (const MorphCache::Key& a, const MorphCache::Key& b) noexcept
    {
        return a.wt == b.wt && sameBits (a.framePos, b.framePos) && sameBits (a.m, b.m) && sameBits (a.phaseInc, b.phaseInc) && a.type == b.type && a.maxHarmonic == b.maxHarmonic && a.hostRate == b.hostRate && a.fast == b.fast;
    }
    float morphKeyFrame[kMorphGroups] = {}, morphKeyM[kMorphGroups] = {};
    // behind the cycles: the octave tables of the single carrier, by the slots of group 0 (updateMorph () builds either the cycle of a slot or its octave table)
    float* octavePacked (int g, int slot) noexcept { return morphBuf.data() + (static_cast<size_t> (g) * 2 + static_cast<size_t> (slot)) * kMorphStride; }
    float* morphOld (int g) noexcept { return morphBuf.data() + (static_cast<size_t> (g) * 2 + static_cast<size_t> (morphNewSlot[g] ^ 1)) * kMorphStride + 1; }
    float* morphNew (int g) noexcept { return morphBuf.data() + (static_cast<size_t> (g) * 2 + static_cast<size_t> (morphNewSlot[g])) * kMorphStride + 1; }
    MorphScratch* morphScratchPtr = nullptr;
    std::unique_ptr<MorphScratch> ownedMorphScratch;
    int historyVoices = 0;
    int tableFadeSamples_ = kTableSwitchFadeSamples; // setTableFadeSamples (): the length of the crossfade old -> new table of a table switch
    float bandLevel = 0.0f; // persistent level of the two-phase imported carrier
    const Wavetable* wtFadeOld = nullptr;        // the previous table while the crossfade of a table switch runs
    int wtFadePos = 0;                           // samples of that crossfade done at the start of the current control period
    float wtFadeOldPos[kMaxVoices] = {};         // the frame position each lane had on wtFadeOld at the switch (it stays there for the crossfade)
    float builtFrame = 0.0f, builtAmount = 0.0f; // what the last build was made for
    int morphAge = 0, morphGroups = 1;
    uint64_t step3Reads_ = 0, step4Reads_ = 0;
    uint32_t morphStagger = 0;                   // setMorphStagger ()
    bool morphActive = false, lanesSettled = false;
    int frameIdx[kMaxVoices] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    float filterState[kMaxVoices][4] = {};
    float syncWrap[kMaxVoices] = {};
    uint32_t phase[kMaxVoices] = {};
    std::vector<float> history;                  // the output filter and the clock of the plain carrier (allocated in prepareMorph ())
    classicwt::OversampledOutput warpOut;        // the output filter of the oversampled carrier
    float prevBandPanL = 1.0f, prevBandPanR = 1.0f, bandPanL = 1.0f, bandPanR = 1.0f;
    bool historyDirty = false, classicPlainDirty = false;
    uint8_t classicHistoryRate = 0;
    bool simpleFast_ = true;                     // Fast path (setSimpleFast)
    float prevInc[kMaxVoices] = {}, curInc[kMaxVoices] = {}, prevGainL[kMaxVoices] = {}, curGainL[kMaxVoices] = {}, prevGainR[kMaxVoices] = {},
          curGainR[kMaxVoices] = {}, prevFrameOf[kMaxVoices] = {}, curFrameOf[kMaxVoices] = {};
    float prevWarpA[2][kMaxVoices] = {}, curWarpA[2][kMaxVoices] = {}; // the warp amounts at the start and at the end of the period
    float prevWarpTop[2] = {}, curWarpTop[2] = {};                     // the largest amount of a lane (warpBandwidthFactor ())
    int prevWarpType[2] = {};
    float prevFrame = 0.0f, curFrame = 0.0f;
    float plainNext = 0.0f;   // the modulator signal of the plain carrier right behind the last call
    float* modulatorOut = nullptr;             // where the plain read of an exact cycle writes the modulator signal of this call
    bool haveModulator = false;                // it did
    bool wantNext = false, haveNext = false;   // render () asks the simple table read for plainNext, and got it
    float* rawMono = nullptr; // where render () collects the modulator signal of the oversampled lanes
    int curCount = 1, prevCount = 1;
    bool havePrev = false, goesOn_ = false;
    // a silent tick that update () has not yet applied (see deferSilent ())
    bool pending = false, pendingMorph = false, silentPitchValid = false;
    double pendingRate = 0.0;
    OscTick pendingTick;
    void flushPending() noexcept
    {
        if (!pending)
            return;
        pending = false;
        const OscTick t = pendingTick;
        Rng unused;
        update (t, pendingRate, unused);
        if (pendingMorph)
            updateMorph (pendingRate, false, nullptr);
    }
    // the results of the sines and of the detune curve of the last full update (keyed on their inputs: the same values as computing them again); see update ()
    bool reference_ = false;
    static bool sameBits (float a, float b) noexcept { uint32_t x, y; std::memcpy (&x, &a, 4); std::memcpy (&y, &b, 4); return x == y; }
    bool offOk = false;
    uint8_t offU = 0, offMode = 0;
    bool offSub = false;
    float offCurve = 0.0f, offRange = 0.0f, offValue[kMaxVoices] = {};
    float detuneDraw[kMaxVoices] = {}; // the Random mode: one number per voice, drawn when a note starts
    float freqInc[kMaxVoices] = {};
    // The mip level blend of tier high (OscTick::blendLevels): the level each lane read at the end of its last period (-1: none yet) and the weight of that level there.
    int mipLevel[kMaxVoices] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    float mipW[kMaxVoices] = {};
    /** The weights of `level` (the rest is level + 1) at the start (w0) and at the end (w1) of the period of lane v; true when the coarser level is read at all. The end weight
        is Wavetable::levelBlend () of the period's ratio; the start weight is where the last period ended: its end weight in the same level, 0 when it read a coarser level
        (that one is this period's level + 1) and 1 when it read a finer one (its level + 1 is this period's level), so the weights are continuous across a level change up to
        what the last period still held of its second level (bounded by the change of the ratio in one period). `lastChunk`: the call ends the period, the state moves on. */
    bool mipBlend (int v, int level, float ratio, bool classicPlain, bool lastChunk, float& w0, float& w1) noexcept
    {
        w1 = classicPlain ? tick.wt->classicLevelBlend (level, ratio) : Wavetable::levelBlend (level, ratio);
        w0 = mipLevel[v] < 0 ? w1 : (mipLevel[v] == level ? mipW[v] : (mipLevel[v] > level ? 0.0f : 1.0f));
        if (lastChunk)
        {
            mipLevel[v] = level;
            mipW[v] = w1;
        }
        return (w0 < 1.0f || w1 < 1.0f) && level + 1 < Wavetable::kNumLevels;
    }
    int playbackLevel (int lane, float ratio, bool classicPlain, int& size) noexcept
    {
        if (reference_ || !laneRatioOk[lane] || !sameBits (laneRatio[lane], ratio))
        {
            laneRatio[lane] = ratio;
            laneLevel[lane] = Wavetable::levelFor (ratio);
            laneSize[lane] = Wavetable::size (laneLevel[lane]);
            laneRatioOk[lane] = true;
        }
        // Only the nominal level depends on pitch alone. Two tables at the same pitch can need different levels.
        const int nominal = laneLevel[lane];
        const int level = classicPlain ? tick.wt->classicLevel (nominal, ratio) : nominal;
        size = level == nominal ? laneSize[lane] : Wavetable::size (level);
        return level;
    }
    float laneRatio[kMaxVoices] = {};      // the argument of Wavetable::levelFor () of each lane at its last render and the answers
    int laneLevel[kMaxVoices] = {}, laneSize[kMaxVoices] = {};
    bool laneRatioOk[kMaxVoices] = {};
    double incRate[kMaxVoices] = {};
    float freqSemis[kMaxVoices] = {};   // the pitch of every voice at its last full update (): with incRate and freqInc the increment of a held pitch (voiceInc ())
    bool oscTouched = false;    // false while untouched since clearState(); lets note-on skip 9 KB reconstruction for off oscillators
    bool haveFreq[kMaxVoices] = {};
    bool haveLast = false;      // lastT / lastRate describe the inputs of the last full update ()
    float phaseModAppliedInc = 0.0f;
    OscTick lastT;
    double lastRate = 0.0;
};
} // namespace synth
} // namespace synthyboy
