// SynthyBoy - core: quality tiers (platform scaling), see docs/ARCHITECTURE.md 3.6.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

namespace synthyboy
{
/** Hard upper bound of the voice pool; Quality::maxVoices is capped to it by Engine::prepare. */
constexpr int kMaxVoices = 32;
/** Hard upper bound of the unison voices of an oscillator. */
constexpr int kMaxUnisonVoices = 16;

enum class Tier
{
    low,    // MPC Key 61 (ARMv7)
    medium, // between the Key 61 and the XL
    high    // MPC XL (AArch64)
};

enum class Interpolation : uint8_t
{
    linear,  // cross-fade between neighbouring wavetable frames
    spectral // interpolate the spectra of neighbouring frames (smoother morphing, dearer)
};

/** The effects that a tier may switch off (bit k = effect slot k of the FX chain: Chorus, Compressor, Delay, Distortion, EQ,
    FX Filter, Flanger, Phaser, Reverb). A disabled effect is bypassed; its parameters keep their values. */
enum FxMask : uint32_t
{
    kFxChorus     = 1u << 0,
    kFxCompressor = 1u << 1,
    kFxDelay      = 1u << 2,
    kFxDistortion = 1u << 3,
    kFxEq         = 1u << 4,
    kFxFilter     = 1u << 5,
    kFxFlanger    = 1u << 6,
    kFxPhaser     = 1u << 7,
    kFxReverb     = 1u << 8,
    // the classic wavetable synth modules: effect slots 9 .. 15
    kFxHyperDim   = 1u << 9,
    kFxUtility    = 1u << 10,
    kFxBode       = 1u << 11,
    kFxConvolve   = 1u << 12,
    kFxSplitterLh = 1u << 13,
    kFxSplitterLmh = 1u << 14,
    kFxSplitterMs = 1u << 15,
    kFxAll        = (1u << 16) - 1u
};

/** The effects a tier may run, with the "force enable" of the reverb (Q27): the user trades polyphony for the reverb, so a tier that masks
    the reverb out does not remove it while `reverb.force_enable` is on. */
constexpr uint32_t effectiveFxMask (uint32_t tierMask, bool reverbForceEnable) noexcept
{
    return reverbForceEnable ? (tierMask | kFxReverb) : tierMask;
}

/** The cheaper forms of the engine's DSP, one bit per group (Quality::economy). A tier with oversampling 1 (low) runs all of them, the other tiers none;
    a device profile (profileQuality below) may switch the groups one by one. What each group changes in the sound, with its error bounds, is listed in
    docs/MPC.md "Sound differences at tier low". The groups never touch a stored parameter value. */
enum EconomyFlags : uint32_t
{
    kEconomyMorph   = 1u << 0, // the spectral morph cycle is rebuilt every 512 samples (not 256) from a transform of half the size
    kEconomyMath    = 1u << 1, // table / rational / polynomial forms of tanh, sin, cos, exp, pow, log2; interpolated filter setups, held filter / chorus / phaser coefficients, the cheaper noise draw
    kEconomyControl = 1u << 2, // unread modulators stepped every fourth control period, events on the 32 sample grid, a stolen voice faded by a short ramp, an effect rack on silence and an effect with mix 0 not processed
    kEconomyAll     = (1u << 3) - 1u
};

/**
 * Per-instance quality settings (never a global). A tier only CAPS what a preset asks for (voices, unison voices,
 * oversampling) or bypasses heavy effects; it never changes the stored parameter values, so a preset has the same shape
 * on every device and is just cheaper on the small ones. The numbers of a tier are targets, not measured claims
 * (docs/PERFORMANCE.md).
 */
struct Quality
{
    int maxVoices = 8;                                      // polyphony cap, 1 .. kMaxVoices
    int maxUnison = kMaxUnisonVoices;                       // cap of oscN.unison.voices, 1 .. kMaxUnisonVoices
    int oversampling = 2;                                   // 1 or 2
    Interpolation interpolation = Interpolation::linear;    // wavetable frame interpolation
    uint32_t fxMask = kFxAll;                               // effects that may be active
    /** false (default): offline / deterministic. Work that an engine does on a helper thread (the Convolve rebuild) is
        handed over at a fixed block boundary: the audio thread waits for it, so the output never depends on thread timing and an offline
        bounce equals itself. true: live playback, the audio thread never waits (the new convolver is taken over when it is ready). */
    bool realtime = false;
    /** The economy groups of the engine (EconomyFlags). Negative (default): by the tier, all groups when `oversampling` is 1 and none otherwise, which is what the
        three tiers always did. 0 .. kEconomyAll: exactly these groups, whatever the oversampling says. */
    int economy = -1;
    /** false (default): prepare () builds every built-in wavetable before it returns (what every shell did). true (needs `realtime`; the MPC shell sets it): prepare () builds only the one cycle tables and the
        tables the current parameters name; the others are built by a low priority thread, and a caller that applies a state calls IEngine::readyContent (). */
    bool lazyTables = false;
    /** true (default): an effect that is switched ON in the preset but bypassed by `fxMask` leaves its loudness behind as a gain at its place in the chain (the engine,
        core/engine/fx/fx_makeup.h): the sound keeps the level of the full quality, the character of the effect is still missing. Does nothing
        while no effect that is on is bypassed (the signal path is then the one of every earlier version). false: the bypassed effect leaves nothing (the levels of before the makeup). */
    bool fxMakeup = true;
    /** The voices of the Spectral oscillator that start together make their first frames in four different blocks (core/spectral SpectralVoice::noteOn, `late`): the first samples of a
        frame, where its window is below 1 %, are left out. Negative (default): by the tier, on when `oversampling` is 1 (low). 0 off, 1 on. It needs the control economy (see spectralStartOf). */
    int spectralStart = -1;
    /** The FX cost budget (core/engine/fx/fx_budget.h, docs/dsp-knowledge/fx-budget.md): the most the effect instances that run may cost together, in percent of the time of a 128 frame block at 44.1 kHz on the
        Key 61 (the calibration of the cost table). 0 (default): unlimited, every effect the mask lets run runs, the sound is the one of every earlier version. > 0: the instances are admitted in the chain order
        (rack Main, Bus 1, Bus 2, then the order inside the rack) while the running sum of their costs stays within the budget; the rest are bypassed like an effect the mask switches off (the 10 ms crossfade,
        the loudness left as a gain). The parameters keep their values; the engine tells which instances are over budget (IEngine::fxBudgetStatus). */
    int fxBudgetPct = 0;
    /** The most grains of the Granular oscillators that sound together, over all notes and oscillators of the instance (0: no limit beside oscN.gran.max_grains). The clouds share it evenly; a cloud
        whose share is too small for its density and length starts its grains further apart, so the sound gets thinner and no gap is heard (docs/dsp-knowledge/granular.md). */
    int maxGrains = 0;
    /** Prepare-time opt-in for hardware with a process-fixed voice cap and overflow policy. The host prepares again before
        changing that profile. By default the full pool is available to setQuality() while playing. */
    bool fixedVoiceProfile = false;
};

/** The FX budget of tier low, percent of a block (Quality::fxBudgetPct). Measured on the MPC Key 61 (tier low, Acid Saw Reso, 8 notes, block 2.902 ms, 3 runs):
    the base without effects takes 21.0 % of the block (median) and 44.5 % at p99; a stack of effects adds about 1.2 to 1.25 times its summed median cost at p99 (16 multiband Limit compressors: summed 154.7 %, p99 +186.3 %;
    the 16 dearest distinct configs: 82.4 % summed, p99 +99.0 %; two of the dearest of each type: 82.1 %, +102.7 %). With 35 % the stack adds at most 35 x 1.25 = 43.8 % at p99: 44.5 + 43.8 = 88.3 %, under the 90 % the
    block may take (a block over 100 % is a dropout; the 90 % leave room for the note starts, the display and a slower clock). 40 % would give 94.5 % and is not enough. The median is 21.0 + 35 = 56 %. */
constexpr int kFxBudgetLowPct = 35;

/** The grain limits of the tiers: at low a quarter of a block for grains beside the 35 % of the effects (measured on the Key 61, docs/dsp-knowledge/granular.md). */
constexpr int kMaxGrainsLow = 256;

/** The economy groups a quality runs with (see Quality::economy). */
constexpr uint32_t economyOf (const Quality& q) noexcept
{
    return q.economy < 0 ? (q.oversampling <= 1 ? static_cast<uint32_t> (kEconomyAll) : 0u) : (static_cast<uint32_t> (q.economy) & static_cast<uint32_t> (kEconomyAll));
}

/** Whether the Spectral start stagger runs with this quality: the setting, and the control economy (its event grid makes the stagger independent of the host block size). */
constexpr bool spectralStartOf (const Quality& q) noexcept
{
    return (q.spectralStart < 0 ? q.oversampling <= 1 : q.spectralStart != 0) && (economyOf (q) & static_cast<uint32_t> (kEconomyControl)) != 0u;
}

constexpr Quality qualityForTier (Tier tier) noexcept
{
    switch (tier)
    {
        // low: all 16 FX are enabled under the 35% FX CPU budget (reverb.force_enable bypasses the budget)
        case Tier::low:
        {
            Quality q { 8, 4, 1, Interpolation::linear, kFxAll };
            q.fxBudgetPct = kFxBudgetLowPct;
            q.maxGrains = kMaxGrainsLow;
            return q;
        }
        case Tier::medium: return Quality { 16, 8, 2, Interpolation::linear, kFxAll };
        case Tier::high:   return Quality { kMaxVoices, kMaxUnisonVoices, 2, Interpolation::spectral, kFxAll };
    }
    return Quality {};
}
} // namespace synthyboy
