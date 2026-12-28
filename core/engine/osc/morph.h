// SynthyBoy - engine: spectral morph of a wavetable frame (original code).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <vector>
#include "wavetable_bank.h"

namespace synthyboy
{
namespace synth
{
/** Spectral morph types in the order of oscN.morph.type. */
enum MorphType : int
{
    kMorphNone = 0, kMorphVocode, kMorphFormantScale, kMorphHarmonicStretch, kMorphInharmonicStretch, kMorphSmear, kMorphRandomAmplitudes,
    kMorphLowPass, kMorphHighPass, kMorphPhaseDisperse, kMorphShepard, kMorphTimeSkew
};

/** Work arrays of one morph rebuild (kept by the oscillator: no allocation while playing). */
struct alignas(64) MorphScratch
{
    float re[Wavetable::kCycle], im[Wavetable::kCycle];
    float c[Wavetable::kHarmonics + 2], s[Wavetable::kHarmonics + 2];
};

/** Pre-initializes static FFT twiddle / log2 / random tables off the audio thread (called by MorphCache::prepare ()). */
void warmMorphTables() noexcept;

/** Builds one band limited cycle (2048 samples, with the guard samples: out[-1] .. out[2050] are written) of the table at the frame position `framePos`
    (0 .. frames - 1; the two neighbouring frames are mixed when `interpolate`), changed by the spectral morph `type` with the amount `m` (0 .. 1), keeping
    only the harmonics up to `maxHarmonic` (the band limit of the voice). `phaseInc` = the phase increment of the voice (cycles per sample) and `hostRate`
    are used by Vocode. `scalarTransform`: the inverse transform runs its scalar loops also where the NEON form exists (the same bits; measurements, --scalar-warp). `fast` (tier low): the transform of the real signal runs as one complex transform of half the size (rounding differs by about 1e-7 relative). Real time safe. `referenceBuild`: the build as it was before the work on the known zero bins (tests only: the same bits, slower). */
void buildMorphCycle (const Wavetable& wt, float framePos, bool interpolate, int type, float m, int maxHarmonic, float phaseInc, double hostRate, float* out,
                      MorphScratch& scratch, bool fast = false, bool scalarTransform = false, bool referenceBuild = false) noexcept;
/** The marker of `MorphCache::Key::type` for a cycle made by buildBandCycle (). */
constexpr int kBandCycleType = -1;
constexpr int kClassicOctaveCycleType = -2;

/** Builds one band limited cycle (the layout of buildMorphCycle: out[-1] .. out[kCycle + 2]) of the table at `framePos` with exactly the harmonics 1 .. `maxHarmonic` kept at their stored level
    (no taper, no mip level: the level 0 cycles of the two neighbouring keys are mixed by the key weight, transformed, cut at `maxHarmonic` and transformed back; DC is kept). The cycle an
    imported plain wavetable reads (`OscTick::exactBand`). Real time safe: the work arrays are the scratch. */
void buildBandCycle (const Wavetable& wt, float framePos, int maxHarmonic, float* out, MorphScratch& scratch) noexcept;
class MorphCache;
/** The same cut at `top` harmonics (a power of two up to kHarmonics), sampled at its own size: 2 * top samples into `out`. The highest harmonic is at the Nyquist frequency of these samples and keeps
    its cosine alone. `cache` keeps the spectrum of the frame for the other notes of a chord (may be null). */
void buildOctaveTable (const Wavetable& wt, float framePos, int top, float* out, MorphScratch& scratch, MorphCache* cache) noexcept;
/** The cycle (the layout of buildMorphCycle) that an octave table of `top` harmonics holds. */
void expandOctaveTable (const float* table, int top, float* out, MorphScratch& scratch) noexcept;
/** The last cycles that buildMorphCycle () made, by their arguments: a chord that is played again (or the same note on several voices) asks for the same cycles again, and a
    copy gives the same samples as a new build. One per engine (allocated in prepare ()); the audio thread only. */
class MorphCache
{
public:
    static constexpr int kEntries = 16;
    static constexpr int kStride = Wavetable::kCycle + 16; // out[-1] .. out[kCycle + 2], or an octave table with its guard samples
    struct Key
    {
        const Wavetable* wt = nullptr;
        float framePos = 0.0f, m = 0.0f, phaseInc = 0.0f;
        int type = 0, maxHarmonic = 0;
        double hostRate = 0.0;
        bool fast = false;
    };
    void prepare() { warmMorphTables(); data.assign (static_cast<size_t> (kEntries) * kStride, 0.0f); spectrum.assign (static_cast<size_t> (kSpectra) * 2 * kSpectrum, 0.0f); clear(); }
    void clear() noexcept
    {
        for (auto& e : keys)
            e.valid = false;
        next = 0;
        for (auto& o : spectrumOf)
            o = nullptr;
    }
    /** Copies the first `count` floats of the cycle (from out[-1] on) if it is cached. */
    bool fetch (const Key& k, float* outMinus1, int count = Wavetable::kCycle + 4) const noexcept
    {
        for (int i = 0; i < kEntries; ++i)
            if (keys[i].valid && same (keys[i].key, k))
            {
                std::copy_n (data.data() + static_cast<size_t> (i) * kStride, count, outMinus1);
                return true;
            }
        return false;
    }
    void store (const Key& k, const float* outMinus1, int count = Wavetable::kCycle + 4) noexcept
    {
        if (data.empty())
            return;
        std::copy_n (outMinus1, count, data.data() + static_cast<size_t> (next) * kStride);
        keys[next].key = k;
        keys[next].valid = true;
        next = (next + 1) % kEntries;
    }
    /** The cosines (0 .. kHarmonics) and behind them the sines of a frame that buildOctaveTable () reads: the last frame of each oscillator of a chord is kept. Null before prepare (). `fresh`: they
        are there already, else the caller fills them. */
    float* spectrumFor (const Wavetable& wt, float framePos, bool& fresh) noexcept
    {
        fresh = false;
        if (spectrum.empty())
            return nullptr;
        int at = 0;
        while (at < kSpectra && !(spectrumOf[at] == &wt && spectrumPos[at] == framePos))
            ++at;
        fresh = at < kSpectra;
        if (! fresh)
        {
            at = nextSpectrum;
            nextSpectrum = (nextSpectrum + 1) % kSpectra;
            spectrumOf[at] = &wt;
            spectrumPos[at] = framePos;
        }
        return spectrum.data() + static_cast<size_t> (at) * 2 * kSpectrum;
    }
    static constexpr int kSpectra = 4;
    static constexpr int kSpectrum = Wavetable::kHarmonics + 1;

private:
    static bool same (const Key& a, const Key& b) noexcept
    {
        return a.wt == b.wt && a.framePos == b.framePos && a.m == b.m && a.phaseInc == b.phaseInc && a.type == b.type && a.maxHarmonic == b.maxHarmonic && a.hostRate == b.hostRate
            && a.fast == b.fast;
    }
    struct Slot { Key key; bool valid = false; };
    std::vector<float> data, spectrum;
    const Wavetable* spectrumOf[kSpectra] = {};
    float spectrumPos[kSpectra] = {};
    int nextSpectrum = 0;
    Slot keys[kEntries];
    int next = 0;
};
} // namespace synth
} // namespace synthyboy
