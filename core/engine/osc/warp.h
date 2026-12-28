// SynthyBoy - engine: oscillator warp modes (phase and sample domain; original definitions).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "../dsp/fastmath.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "../dsp/util.h"
#include "synthyboy/params.h"
#include "warp_transfer.h"

namespace synthyboy
{
namespace synth
{
/** The warp entries (oscN.warp.type / warp2.type) the engine implements. Entries not listed here leave the oscillator unwarped. */
enum WarpType : int
{
    kWarpNone = 0, kWarpSync, kWarpFormant, kWarpQuantize, kWarpSqueeze, kWarpPulse,
    kWarpRmA, kWarpRmB,
    kWarpSyncVar = 8, kWarpBendPlus, kWarpBendMinus, kWarpBendBoth, kWarpAsymPlus, kWarpAsymMinus, kWarpAsymBoth, kWarpFlip, kWarpMirror,
    kWarpRemap1 = 17, kWarpRemap2, kWarpRemap3, kWarpRemap4, kWarpOddEven = 21, kWarpFilterLpf = 22, kWarpFilterHpf = 23,
    kWarpDistTube = 24, kWarpDistSoftClip, kWarpDistHardClip, kWarpDistDiode1, kWarpDistDiode2, kWarpDistLinearFold, kWarpDistSineFold,
    kWarpDistZeroSquare, kWarpDistAsym, kWarpDistRectify, kWarpDistSineShaper, kWarpDistStomp, kWarpDistTape, kWarpDistSoftSat,
    kWarpFmTzA = 38, kWarpFmTzB, kWarpFmExpA, kWarpFmExpB, kWarpFmLinA, kWarpFmLinB, kWarpPdA, kWarpPdB, kWarpPdSelf, kWarpAmA, kWarpAmB
};

/** The first and the last entry of the cross list: FM Thru-Zero / Exp / Linear, PD, AM and RM, each from the Noise, the third other oscillator Z, Filter 1 and Filter 2. */
inline constexpr int kFirstCrossWarp = 49, kLastCrossWarp = 72;
/** The entries of the Spectral type: the last one, and the first of its Mask and Vocode entries (each from the two other oscillators and the Noise). */
inline constexpr int kLastSpectralWarp = kNumWarpTypes - 1, kFirstSpectralCrossWarp = kNumWarpTypes - 6;

/** The Sync ratio minus one: Sync reads the amount a (0 .. 1) as a ratio of 1 + 15 a^3 (hard sync of the carrier, measured on a sine table at amounts 0.14 .. 0.85: 1.04 / 1.11 / 1.40 / 2.83 / 4.24 / 6.13 / 10.2). */
inline float syncRatioMinus1 (float a) noexcept
{
    return 15.0f * a * a * a;
}

/** The entries of the cross list behave as the entries of the same family with another modulator: group = (type - first) / 4, source = (type - first) % 4. */
inline int warpFamily (int type) noexcept
{
    if (type >= kFirstCrossWarp && type <= kLastCrossWarp)
    {
        static const int kFamily[6] = { kWarpFmTzA, kWarpFmExpA, kWarpFmLinA, kWarpPdA, kWarpAmA, kWarpRmA };
        return kFamily[(type - kFirstCrossWarp) / 4];
    }
    return type;
}

/** The modulator of a warp in the cross list: 0 = first other oscillator, 1 = second, 2 = Noise, 3 = third other oscillator Z, 4 = Filter 1, 5 = Filter 2; -1 = none. */
inline int warpCrossSource (int type) noexcept
{
    if (type >= kFirstCrossWarp && type <= kLastCrossWarp)
        return 2 + (type - kFirstCrossWarp) % 4;
    switch (type)
    {
        case kWarpRmA: case kWarpFmTzA: case kWarpFmExpA: case kWarpFmLinA: case kWarpPdA: case kWarpAmA: return 0;
        case kWarpRmB: case kWarpFmTzB: case kWarpFmExpB: case kWarpFmLinB: case kWarpPdB: case kWarpAmB: return 1;
        default: return -1;
    }
}

/** The oscillator (0 .. 3) that a warp of oscillator `o` reads; -1 when it reads none. */
inline int warpSourceOscillator (int o, int type) noexcept
{
    switch (warpCrossSource (type))
    {
        case 0:  return o == 0 ? 1 : 0;
        case 1:  return o < 2 ? 2 : 1;
        case 3:  return o == 3 ? 2 : 3;
        default: return -1;
    }
}

/** The amount of a warp follows its knob and its modulation through one pole at 15.5 Hz (smoothWarpAmount ()). */
inline constexpr float kWarpSmoothSeconds = 0.01027f;

/** The source the Mask and Vocode warps of the Spectral type read, as above: 0, 1 = the other oscillators, 2 = Noise; -1 for every other warp. They read its host rate signal. */
inline int spectralCrossSource (int type) noexcept { return type >= kFirstSpectralCrossWarp && type <= kLastSpectralWarp ? (type - kFirstSpectralCrossWarp) % 3 : -1; }

/** The gain of the noise generators as the modulator of a warp. The amount of such a warp counts twice: the noise it reads is weaker by the depth it already has. That is the same as the square of
    the amount (noiseWarpAmount ()), except for RM, whose dry part follows the amount itself: there the noise is multiplied by it. */
inline constexpr float kNoiseModulatorGain = 0.4213f;
inline constexpr int kWarpRmNoise = kFirstCrossWarp + 5 * 4; // RM from the Noise
inline float noiseWarpAmount (int type, float a) noexcept
{
    return (warpCrossSource (type) == 2 && type != kWarpRmNoise) || spectralCrossSource (type) == 2 ? a * a : a;
}

/** The weights of the oscillators 1 .. 3 and of oscillator 4 as the modulator of a warp. A deep PD hears a tenth of a percent. */
inline constexpr float kOscModulatorGain = 1.00316f, kOsc4ModulatorGain = 0.6779f;

/** PD: the phase (cycles) a modulator of 1 adds. The oscillators 1 .. 3 and only they are read as m + 1: their phase never goes back behind the start. */
inline float pdDepth (float a) noexcept
{
    const float a2 = a * a;
    return 8.0f * a2 * a2;
}

inline float pdModulatorOffset (int type, int source) noexcept
{
    return (type == kWarpPdA || type == kWarpPdB) && (source == 0 || source == 1) ? 1.0f : 0.0f;
}

inline bool warpIsFm (int type) noexcept
{
    return type == kWarpFmTzA || type == kWarpFmTzB || type == kWarpFmExpA || type == kWarpFmExpB || type == kWarpFmLinA || type == kWarpFmLinB;
}

/** One step of that pole (`coef`: the part of the way that a control period makes) from the amount `now` to `target`. FM and PD smooth their depth, the fourth power of the amount (the eighth with
    the Noise, whose amount counts twice); Sync follows at once; every other warp smooths the amount itself. */
inline float smoothWarpAmount (int type, float now, float target, float coef) noexcept
{
    const int family = warpFamily (type);
    if (family == kWarpSync || std::fabs (target - now) < 1.0e-6f)
        return target;
    if (!warpIsFm (family) && family != kWarpPdA && family != kWarpPdB)
        return now + (target - now) * coef;
    const bool noise = warpCrossSource (type) == 2;
    const auto depth = [noise] (float a) noexcept { a *= a; a *= a; return noise ? a * a : a; };
    float d = depth (now);
    d += (depth (target) - d) * coef;
    d = std::sqrt (std::sqrt (d));
    return noise ? std::sqrt (d) : d;
}

/** The frequency modulations move the frequency by up to 88 kHz times a^4, the same Hz for every note. Through zero and Linear add d = 88200 a^4 m (a sixteenth of kFmSampleFrames), Exp adds 88200 (e^(a^4 m) - 1),
    which is the same for a small depth and climbs above it. Linear stops at a small part of the note's own frequency, the others go through zero. */
inline constexpr float kFmHz = 88200.0f;
inline constexpr double kFmLinearFloor = 0.08;
/** The same modulations of a sample add file frames per second, whatever the key and the rate of the file (m-1272). Linear takes the positive half of the
    modulator alone; in a multisample it takes three quarters of the whole modulator and stops the head where it would run backwards. */
inline constexpr float kFmSampleFrames = 1411200.0f;
/** The phase distortion from another source moves the read head of a sample by up to this many file frames times a^4 (m-1272). */
inline constexpr double kPdSampleFrames = 2052.0;

inline float fmDepth (float a) noexcept
{
    const float a2 = a * a;
    return a2 * a2;
}

inline float fmHz (int type, float depth, float m) noexcept
{
    const float x = depth * m;
    return kFmHz * (type == kWarpFmExpA || type == kWarpFmExpB ? std::expm1 (x) : x);
}

/** The factor c of the Bend map: 1 leaves the phase alone, below 1 the ends of the cycle are slow and the middle fast (Bend +), above 1 the reverse (Bend -). Bend +/- is Bend + of
    the amount 1 - 2 a below the middle of the knob and Bend - of 2 a - 1 above it. */
inline float bendFactor (int type, float a) noexcept
{
    if (type == kWarpBendBoth)
        a = 2.0f * a - 1.0f;
    else if (type == kWarpBendPlus)
        a = -a;
    return (1.0f + 0.8f * a) / (1.0f - 0.8f * a);
}

/** The knee of the two straight lines of Asym and Mirror: the phase that reads the middle of the cycle. */
inline float asymKnee (int type, float a) noexcept
{
    if (type == kWarpMirror)
        return 0.05f + 0.9f * a;
    if (type == kWarpAsymBoth)
        a = 1.0f - 2.0f * a;
    else if (type == kWarpAsymMinus)
        a = -a;
    return 0.5f - 0.4f * a;
}

inline float kneePhase (float p, float knee) noexcept
{
    return p < knee ? 0.5f * p / knee : 1.0f - 0.5f * (1.0f - p) / (1.0f - knee);
}

/** The steps of a cycle that Quantize reads; near 0 there are more of them than the table has samples. */
inline float quantizeSteps (float a) noexcept
{
    const float r = 1.0f - a;
    return 2.0f + 1022.0f * r * r * r * r * r;
}

/** The part of the cycle, from .. to, in which Flip turns the sign of the wave: it opens from the start of the cycle and closes from there. */
inline void flipWindow (float a, float& from, float& to) noexcept
{
    from = std::max (0.0f, 2.0f * a - 1.0f);
    to = std::min (1.0f, 2.0f * a);
}

/** The Bend phase map: in each half of the cycle, mirrored about the middle, y / (1 - y) = c x / (1 - x), x and y the position in the half. 1 / c is the inverse map. */
inline float bendPhase (float p, float c) noexcept
{
    const float h = std::min (p, 1.0f - p);
    const float y = c * h / (1.0f + (c - 1.0f) * 2.0f * h);
    return p < 0.5f ? y : 1.0f - y;
}

/** How many times the base frequency the warp can create (it lowers the wavetable level so the result does not alias). The Bend, Asym and Mirror maps are steep only in a short part of
    the cycle: they keep the level, a lower one takes audible harmonics away. */
inline float warpBandwidthFactor (int type, float a) noexcept
{
    switch (type)
    {
        case kWarpSync: return 1.0f + syncRatioMinus1 (a);
        case kWarpSyncVar: return 1.0f + a * 11.0f;
        case kWarpFormant: return 1.0f + a * 7.0f;
        case kWarpPulse: return 1.0f / (1.0f - 0.9f * a);
        case kWarpSqueeze: return 1.0f / (1.0f - 0.7f * a);
        case kWarpPdSelf: return 1.0f + 3.0f * a;
        case kWarpRemap1: case kWarpRemap2: case kWarpRemap3: case kWarpRemap4: return static_cast<float> (type - kWarpRemap1 + 1);
        default: return 1.0f;
    }
}

/** The gain g of the one pole of the Filter LPF / HPF warps (y = z + (x - z) g / (1 + g), the trapezoidal form) at `rate`: the corner goes from 1 / 1024 of the host rate `sr` to 929 times
    that, the same for every note. The corner is prewarped at twice the host rate. */
inline float warpFilterGain (float a, double sr, double rate) noexcept
{
    const float g = std::tan (0.5f * kPif * (1.0f / 1024.0f) * std::exp2 (9.8594f * std::clamp (a, 0.0f, 1.0f)));
    return g * static_cast<float> (2.0 * sr / rate);
}

inline float frac (float x) noexcept
{
    return x - ffloor (x);
}

/** Every warp runs oversampled: the ones that create content for the aliases, Odd/Even and the filters because the plain read stops at the last octave table below the Nyquist
    frequency. */
inline bool warpNeedsOversampling (int type) noexcept
{
    return type != kWarpNone;
}

/** The drawn remap curve (257 points, 0 .. 1 to 0 .. 1) at u; null = the identity. */
inline float remapCurveAt (const float* curve, float u) noexcept
{
    if (curve == nullptr)
        return u;
    const float x = std::clamp (u, 0.0f, 1.0f) * 256.0f;
    const int i = std::min (static_cast<int> (x), 255);
    return lerp (curve[i], curve[i + 1], x - static_cast<float> (i));
}

/** Remap 1 .. 4: the cycle read `parts` times, the drawn curve mixed into each part by the amount; with more than one part the last one is turned round (point symmetric). */
inline float remapParts (const float* curve, float p, float a, int parts) noexcept
{
    const float h = p * static_cast<float> (parts);
    const int part = std::min (static_cast<int> (h), parts - 1);
    const bool turned = parts > 1 && part == parts - 1;
    const float u = turned ? static_cast<float> (parts) - h : h - static_cast<float> (part);
    const float v = u + a * (remapCurveAt (curve, u) - u);
    return turned ? 1.0f - v : v;
}

/** Phase domain stage. p = cycle phase 0 .. 1, a = amount 0 .. 1, ph = the phase knob 0 .. 1, m = signal of the other oscillator (-1 .. 1).
    Returns the phase to read the table at (0 .. 1) and sets `window` to a factor applied to the sample. */
inline float warpPhase (int type, float p, float a, float ph, float m, float& window, const float* remap = nullptr, bool fast = false) noexcept
{
    // sine, cosine of a phase in cycles and tanh: the library functions, or at tier low (fast) the cheaper forms of dsp/fastmath.h
    auto cs = [fast] (float cycles) noexcept { return fast ? fastmath::sinCycles (cycles + 0.25f) : std::cos (kTwoPif * cycles); };
    window = 1.0f;
    switch (type)
    {
        case kWarpRemap1: return remapParts (remap, p, a, 1);
        case kWarpRemap2: return remapParts (remap, p, a, 2);
        case kWarpRemap3: return remapParts (remap, p, a, 3);
        case kWarpRemap4: return remapParts (remap, p, a, 4);
        case kWarpSync:
            return frac (p * (1.0f + syncRatioMinus1 (a)));
        case kWarpSyncVar:
            return frac (p * (1.0f + a * 11.0f) + ph);
        case kWarpFormant:
        {
            window = 0.5f - 0.5f * cs (p); // raised cosine over the cycle keeps the seam closed
            return frac (p * (1.0f + a * 7.0f) + ph - 0.5f);
        }
        case kWarpBendPlus: case kWarpBendMinus: case kWarpBendBoth: return bendPhase (p, bendFactor (type, a));
        case kWarpAsymPlus: case kWarpAsymMinus: case kWarpAsymBoth:
            return kneePhase (p, asymKnee (type, a));
        case kWarpMirror:
            return kneePhase (2.0f * std::min (p, 1.0f - p), asymKnee (type, a));
        case kWarpQuantize:
        {
            const float steps = quantizeSteps (a);
            return ffloor (p * steps + 0.5f) / steps;
        }
        case kWarpFlip:
        {
            float from, to;
            flipWindow (a, from, to);
            window = p >= from && p < to ? -1.0f : 1.0f;
            return p;
        }
        case kWarpSqueeze:
        {
            const float u = std::clamp ((p - 0.5f) * 2.0f / (1.0f - 0.7f * a), -1.0f, 1.0f); // the ends are flat, with a smooth (zero slope) arrival
            const float u2 = u * u;
            return 0.5f + 0.5f * u * (35.0f - u2 * (35.0f - u2 * (21.0f - 5.0f * u2))) * (1.0f / 16.0f); // three derivatives are zero at the ends
        }
        case kWarpPulse:
            return std::min (p / std::max (1.0f - a, 1.0e-3f), 1.0f);
        case kWarpPdA: case kWarpPdB:
            return frac (p + m * pdDepth (a));
        default:
            return p;
    }
}

/** Amplitude and ring modulation, m the modulator of the slot: y (1 + d) and y (1 - a + d) with d = 2 a m in slot 1 and 3 a m in slot 2. */
inline float amRmSample (int warp, int slot, float y, float a, float m) noexcept
{
    const float mod = (slot == 0 ? 2.0f : 3.0f) * a * m;
    if (warp == kWarpAmA || warp == kWarpAmB)
        return y * (1.0f + mod);
    if (warp == kWarpRmA || warp == kWarpRmB)
        return y * ((1.0f - a) + mod);
    return y;
}

/** Sample domain stage (after the table read): the curves of warp_transfer.h. The ring and amplitude modulation is amRmSample (). */
inline float warpSample (int type, float y, float a) noexcept
{
    switch (type)
    {
        case kWarpDistTube:       return tubeTransfer (y, a);
        case kWarpDistSoftClip:   return softClipTransfer (y, a);
        case kWarpDistHardClip:   return hardClipTransfer (y, a);
        case kWarpDistDiode1:     return diode1Transfer (y, a);
        case kWarpDistDiode2:     return diode2Transfer (y, a);
        case kWarpDistLinearFold: return linearFoldTransfer (y, a);
        case kWarpDistSineFold:   return sineFoldTransfer (y, a);
        case kWarpDistZeroSquare: return zeroSquareTransfer (y, a);
        case kWarpDistAsym:       return asymTransfer (y, a);
        case kWarpDistRectify:    return rectifyTransfer (y, a);
        case kWarpDistSineShaper: return sineTransfer (y, a);
        case kWarpDistStomp:      return kneeTransfer (y, a, 7.0f, 0.8f, false);
        case kWarpDistTape:       return kneeTransfer (y, a, 3.0f, 2.0f / 3.0f, true);
        case kWarpDistSoftSat:    return softSatTransfer (y, a);
        default:                  return y;
    }
}

/** True for the warps that are memoryless functions of the table sample (the Dist warps). */
inline bool warpIsSampleDomain (int type) noexcept
{
    return type >= kWarpDistTube && type <= kWarpDistSoftSat;
}

/** True for the warps a grain can carry: a function of the sample alone, without the phase of a table (the Dist warps; Quantize steps the phase). */
inline bool isPointwiseWarp (int type) noexcept
{
    return warpIsSampleDomain (type);
}

/** What an oscillator type (kOscType*) reads of a warp slot with the list entry `type`: the types that play a file (LibOsc::renderType) have no phase to bend, so the entries that only move the phase do nothing there. */
struct WarpReads { bool amount, var; };
inline WarpReads warpReads (int oscType, int type) noexcept
{
    if (type == kWarpNone)
        return { false, false };
    if (oscType == kOscTypeWavetable)
        return { type < kFirstSpectralWarp, type == kWarpSyncVar || type == kWarpFormant };
    if (type >= kFirstSpectralWarp)
        return { oscType == kOscTypeSpectral, oscType == kOscTypeSpectral };
    const int family = warpFamily (type);
    switch (family)
    {
        case kWarpFmTzA: case kWarpFmTzB: case kWarpFmExpA: case kWarpFmExpB: case kWarpFmLinA: case kWarpFmLinB:
            return { oscType == kOscTypeSample || oscType == kOscTypeMultisample || oscType == kOscTypeGranular, false };
        case kWarpPdA: case kWarpPdB:
            return { oscType == kOscTypeSample || oscType == kOscTypeMultisample || oscType == kOscTypeGranular, false };
        case kWarpPdSelf:
            return { oscType == kOscTypeSample || oscType == kOscTypeMultisample, false };
        case kWarpRmA: case kWarpRmB: case kWarpAmA: case kWarpAmB: case kWarpFilterLpf: case kWarpFilterHpf:
            return { true, false };
        default:
            return { family >= kWarpDistTube && family <= kWarpDistSoftSat, false };
    }
}

} // namespace synth
} // namespace synthyboy
