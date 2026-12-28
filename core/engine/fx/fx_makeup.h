// SynthyBoy - engine: the loudness models of the effects that a quality tier bypasses.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

namespace synthyboy
{
namespace synth
{
namespace makeup
{
/** The program the models are calibrated for: sustained music, whose spectrum falls with f^-1.5 (power per Hz) from 30 Hz to 12 kHz (a pad or a bass note: most of the energy below
    1 kHz). A band is a sixth of an octave; the weight of band b in a mean over the program is `bandWeight (b)` = f^-1.5 x bandwidth. */
constexpr int kBands = 54;
float bandFreq (int band) noexcept;   // centre, Hz
float bandWeight (int band) noexcept; // sums to 1 over the bands

/** The equal power crossfade (dry cos, wet sin, a quarter turn over the knob) of a wet path with the mean power W against the dry path,
    wet and dry uncorrelated (a reverb, an echo cloud): cos^2 + sin^2 W. `mix` 0 .. 1. */
float equalPowerMix (float mix, float wetPower) noexcept;

/** The wet path of an effect that acts like a linear filter on the program, seen per band: the mean power gain |H|^2 and the mean of the complex gain H over the band (the mean of
    H is what dry and wet add up to when they are correlated: a short impulse response, a delay line). Convolve fills it from its impulse (on the helper thread), everything else is
    a model of its own. */
struct BandSpectrum
{
    float power[kBands] = {};
    float re[kBands] = {}, im[kBands] = {};
    bool valid = false;
};

/** The spectrum of an impulse response (the left and right channel, `frames` each, the sample rate of the effect chain). The bands are the means over the bins of an FFT at least 64 k
    long; the program weight is the one above. Not real time (an FFT of the length of the impulse). */
bool irBandSpectrum (const float* irL, const float* irR, int frames, double sampleRate, BandSpectrum& out);

/** What the models know about the program at the place of the bypassed effect: the K-weighted shares of the energy in five bands (corners 120, 480, 1900, 7600 Hz) of the mid signal, and
    how wide the signal is (0 mono, 1 independent channels), taken from the input of the module over the last 100 ms by a ProgramMeter. `valid` false: no signal seen yet, the models
    use the standard program (power per Hz falling with f^-1.5, channels sharing 70 % of their power). */
constexpr int kMeterBands = 5;
struct ProgramDesc
{
    float share[kMeterBands] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    float wide = 0.3f;
    /** How sustained the program is: its energy over the last second against the loudest 100 ms of the last few seconds (1 a held note or a pad, near 0 a pluck or a hit); the reverb
        reaches its steady state power only for a sustained program. 0.4 for the standard program. */
    float steady = 0.4f;
    bool valid = false;
};
/** The standard program as a descriptor. */
ProgramDesc standardProgram() noexcept;

/** Gains of a wet or whole path per meter band, power, for a mono and for a wide input. */
struct BandGains
{
    float mono[kMeterBands], wide[kMeterBands];
};
/** The power gain of a path with `g` on the program `d`. */
float applyBands (const ProgramDesc& d, const BandGains& g) noexcept;

/** The control rate meter of the program at the place of a bypassed effect (the one control rate follower of the makeup): per sample it takes the mid signal through four one pole splits
    and sums the squares of the five bands and of the side (about 30 operations); once per control period `endPeriod` folds the sums into energies smoothed with a time constant of 100 ms
    (an effect that sees silence keeps what it knew). Audio thread only. */
class ProgramMeter
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void accumulate (const float* l, const float* r, int n) noexcept;
    void endPeriod (int periodSamples) noexcept;
    ProgramDesc desc() const noexcept;

private:
    double sr = 44100.0;
    float coef[4] = {};
    float lp[4] = {};
    double sum[kMeterBands] = {}, sumSide = 0.0;
    long count = 0;
    double energy[kMeterBands] = {}, energySide = 0.0;
    double slow = 0.0, fast = 0.0, peak = 0.0; // the energy over about a second, and the held loudest 100 ms (decaying over 4 s)
    bool seen = false;
    // the smoothing constants of endPeriod, made again only when the period length or the sample rate changes (prepare)
    int constPeriod = -1;
    double kSlowC = 0.0, kHoldC = 0.0, kFastC = 0.0;
};

/** The loudness factors of the models: the share of the steady state power of the wet path that the loudest 100 ms of a played note carries (a reverb tail builds up and falls, a
    swelling pad is ahead of its reverb), measured against the engine's own loudness figure. */
constexpr float kReverbLoudnessPluck = 0.4f;    // the share of the steady state wet power in the loudest 100 ms of a program with steadiness 0 (measured on the factory presets: 0.4 whatever the steadiness of their gestures) ...
constexpr float kReverbLoudnessHeld = 1.35f;    // ... and 1.35 (a held program at its steady state, against the reverb itself; steady 4 below)
constexpr float kReverbSteadyPower = 4.0f;      // the steepness: the gestures of 24 factory presets have a steadiness of 0.12 to 0.66 (median 0.47), one of 0.95 (a held saw chord): only a really held sound goes towards 1
constexpr float kFlangerLoudness = 1.0f;

/** The knobs of the reverb (positions 0 .. 1) that move the power of its wet path. */
struct ReverbIn
{
    int type = 1;
    float size = 0.35f, decay = 0.35f, lowCut = 0.0f, highCut = 0.35f, width = 0.2f, scaleA = 0.7f;
};
/** The power of the reverb at mix 100 on the standard program, in dB, from the loop gains: an all-pass chain keeps the power, a loop of gain g around it makes 1 / (1 - g^2); the cuts take
    their loss on the program at every pass. The `reverbLoudness` factor of the time smear of the loudest 100 ms is not in it. */
float reverbWetDb (const ReverbIn& in) noexcept;
/** Program power of the reverb (its own Mix law, wet and dry uncorrelated, the wet power scaled by kReverbLoudness). */
float reverbPower (float mixPct, float wetDb, const ProgramDesc& d) noexcept;

/** Flanger: equal power crossfade, wet power by feedback (percent) and centre frequency (Hz). */
BandGains flangerBandGains (float feedbackPct, float centreHz) noexcept;
float flangerPower (float mixPct, const BandGains& wet, const ProgramDesc& d) noexcept;
/** Hyper / Dimension: the power of the whole module by unison choice (0 .. 7), hyper mix and dim mix (percent). */
BandGains hyperBandGains (int unison, float hyperMixPct, float dimMixPct) noexcept;
float hyperPower (const BandGains& whole, const ProgramDesc& d) noexcept;
/** Bode: linear crossfade; the power by mix and feed (percent) and the shift in Hz (|shift x range|); `monoInput` sums the input to mono first. */
float bodeGain (float mixPct, float feedPct, float shiftHz) noexcept;
float bodePower (float gain, bool monoInput, const ProgramDesc& d) noexcept;

/** The tone and pre delay of Convolve on the wet path: the band pass of `tone` (-1 .. 1), and `delaySeconds` of pre delay. */
struct WetShaping
{
    float tone = 0.0f;           // -1 .. 1
    float delaySeconds = 0.0f;
};

/** Program power of dry x cos(a) + wet x sin(a) with the wet path `spec` shaped by `shaping`, dry and wet added with their phases (a coherent sum per band), against the dry x alone.
    `mix` 0 .. 1 is the knob of the equal power law. */
void convolveBandPowers (const BandSpectrum& spec, const WetShaping& shaping, float mix, double sampleRate, float (&out)[kBands], float (&coherent)[kBands]) noexcept;
/** (`coherent` of convolveBandPowers is the amplitude with which the signal itself reaches the output per band, cos a + sin a Re H: what a copy of the signal on another path adds up with.)
    The weights of the program weighted means of the band powers: the weight of a band is the share of its meter band of `d`, spread by the standard program (the standard program when `d` is not valid).
    They depend on the shares of `d` only, so the module keeps them and `updateWeights` rebuilds them only when the shares (or `valid`) change; the power and the coherent mean of a period share one set. */
struct BandWeights
{
    bool built = false;
    bool valid = false;
    float share[kMeterBands] = {};
    float w[kBands] = {};
};
void updateWeights (BandWeights& weights, const ProgramDesc& d) noexcept;
float convolvePower (const float (&bandPower)[kBands], const BandWeights& weights) noexcept;
float convolveCoherent (const float (&coherent)[kBands], const BandWeights& weights) noexcept;

} // namespace makeup
} // namespace synth
} // namespace synthyboy
