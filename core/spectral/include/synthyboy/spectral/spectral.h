// SynthyBoy - core/spectral: the spectral oscillator DSP (classic wavetable synth manual p.104 - 122).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// STFT resynthesis of a sample (frames of 4096, hop 1024). A `SpectralVoice` cuts every frame from the sample at the exact place of its play head, which moves at the scan speed, analyses it,
// changes the spectrum (spectral filter, low / high band, spectral warps, pitch shift), keeps the phases of the partials coherent (phase vocoder with optional phase locking and transient
// handling) and overlap-adds the inverse transform. Real time safe: no allocation, no locks after construction. Standalone: no dependency on the engine.
#pragma once

#include <algorithm>

#include <cstdint>
#include <vector>

#include "synthyboy/sampleosc/sample_types.h"

namespace synthyboy
{
namespace spectral
{
using sampleosc::LoopMode;
using sampleosc::SampleView;

constexpr int kFftSize = 4096;
constexpr int kHop = 1024;
constexpr int kBins = kFftSize / 2 + 1;
/** The frames that Transients makes before the first one of a note (they read the samples before the play head, silence before the file). */
constexpr int kPreFrames = kFftSize / kHop - 1;
constexpr int kMaxCurvePoints = 64;
/** The points of a hop at which a voice may make its next frame (SpectralVoice::noteOn): voices started together take different ones, so that their frames fall into different blocks. */
constexpr int kStartSteps = 8;
constexpr int kStartStep = kHop / kStartSteps;   // 128 samples: one block of the engine
constexpr int kLateSteps = 4;                    // a voice started `late` leaves out at most the first three steps of its first frame: the window is below 1 % there

/** The spectral warp modes (the warp list entries from kFirstSpectralWarp on). Index 0 is the entry kFirstSpectralWarp of the lists. */
enum class Warp : int
{
    comb, addHarmonics, addSubharmonics, detune, shepardNarrow, shepardFilter, peakOctaveDown, peakOctaveUp, peakHarmonicDown, peakHarmonicUp, gate,
    pitchShift, phaseTwist, spread, spectralShift, smear, mirror, maskFirst, maskSecond, maskNoise, vocodeFirst, vocodeSecond, vocodeNoise
};
constexpr int kNumSpectralWarps = 23;
inline bool isExternalWarp (int w) noexcept { return w >= static_cast<int> (Warp::maskFirst); }
/** For an external warp (mask / vocode): 0 first other oscillator, 1 second other oscillator, 2 noise. */
inline int externalSource (int w) noexcept { return (w - static_cast<int> (Warp::maskFirst)) % 3; }

/** FFT of kFftSize points (in place, split real / imaginary arrays); the tables are built once. */
class Fft
{
public:
    static const Fft& instance() noexcept;
    void forward (float* re, float* im) const noexcept;
    /** Inverse, scaled by 1 / kFftSize. */
    void inverse (float* re, float* im) const noexcept;

private:
    Fft();
    void run (float* re, float* im, bool inverse) const noexcept;
    float cosTable_[kFftSize / 2], sinTable_[kFftSize / 2];
    uint16_t bitReverse_[kFftSize];
};

struct Scratch;

/** The sample a voice reads, with the frames cut from it. It holds pointers: the samples of the view given to build () must outlive it. */
class Analysis
{
public:
    /** Takes `sample`, which is read at its own rate. Returns false for an invalid one. */
    bool build (const SampleView& sample) noexcept;
    bool valid() const noexcept { return fileFrames_ > 0; }
    int numFrames() const noexcept { return valid() ? static_cast<int> (fileFrames_ / kHop) + 1 : 0; }
    int channels() const noexcept { return channels_; }
    /** The rate of the file. The frames are cut from the file as it is, so a file of another rate than the host is shifted even at its own pitch. */
    double fileRate() const noexcept { return fileRate_; }
    /** Unique per build() (0: never built): the identity of the content for the start cache, a pointer is reused after a reload. A copy keeps the id with the content. */
    uint64_t id() const noexcept { return id_; }
    int64_t fileFrames() const noexcept { return fileFrames_; }
    /** The frame that begins at sample `at` of channel `ch`: magnitude, phase and frequency (radians per file sample, from the phases kHop samples before) of the bins. `last` (kBins phases of
        the frame that begins at `lastAt`) saves the second transform when it lies kHop samples before, and holds this frame afterwards; nullptr: none.
        `reversed`: the sample played backwards: the same samples in reverse order, and "before" is later in the file. */
    void read (int ch, int64_t at, float* mag, float* phase, float* freq, Scratch& scratch, float* last = nullptr, int64_t* lastAt = nullptr, bool reversed = false) const noexcept;
    /** Where the energy of the frame that begins at `at` lies: its centre in samples behind the middle of the window (all channels together). 0 for a steady sound. */
    double energyCentre (int64_t at, bool reversed = false) const noexcept;

private:
    void cut (int ch, int64_t at, float* out, bool reversed) const noexcept;
    const float* data_[2] = { nullptr, nullptr };
    int channels_ = 0;
    int64_t fileFrames_ = 0;
    double fileRate_ = 44100.0;
    uint64_t id_ = 0;
};

/** The work arrays of one frame: they are not state, so the voices of an oscillator share one (the oscillator owns it; about 82 KB, with the start ledger of the engine). */
struct Scratch
{
    float re[kFftSize], im[kFftSize];
    float mag[kBins], freq[kBins], theta[kBins];
    float om[kBins], of[kBins], oth[kBins];
    float tm[kBins], tf[kBins];
    // the block kernels of a frame (SpectralVoice::renderChannelFast): the angles (with a phase twist), the half length transform's output
    float angle[kBins];
    float zr[kFftSize / 2], zi[kFftSize / 2];
    // the gains of the band limit (shapeFrame): they depend on the settings only, so they are kept until the settings change
    float bandGain[kBins];
    float combGain[kBins];
    float combA = -1.0f, combV = -1.0f;
    float bandLo = -1.0f, bandHi = -1.0f;
    double bandBinHz = -1.0;
    bool bandSmooth = false;
    // the voices of this engine start `late` (SpectralVoice::noteOn): a chord spreads its first frames over four blocks
    bool late = false;
};

/** The per block settings of a voice. */
struct SpectralParams
{
    Scratch* scratch = nullptr;               // required
    double hostRate = 48000.0;
    float regionLo = 0.0f, regionHi = 1.0f;   // fractions of the file
    LoopMode loopMode = LoopMode::none;
    float loopLo = 0.0f, loopHi = 1.0f;
    bool manual = false;
    float position = 0.0f;                    // 0 .. 1 of the region (manual)
    float scanSpeed = 1.0f;                   // seconds of the file per second, negative reverses, 0 freezes
    float pitchRatio = 1.0f;                  // of the note (and the unison detune)
    float freqLoHz = 20.0f, freqHiHz = 20000.0f;
    bool bandSmooth = true;                   // fourth order edges (Butterworth) instead of a brick wall
    bool bandPostWarp = false;                // the band is applied after the warps
    bool phaseLock = false;
    bool transients = false;
    const float* filterGain = nullptr;        // kBins linear gains of the spectral filter (already mixed wet / dry), null = flat
    float freqShiftHz = 0.0f;
    int warpType[2] = { -1, -1 };             // index into Warp, < 0: none
    float warpAmount[2] = { 0.0f, 0.0f };     // 0 .. 1
    float warpVar[2] = { 0.5f, 0.5f };        // 0 .. 1 (the VAR fader)
    const float* external[3] = { nullptr, nullptr, nullptr }; // kBins magnitudes of the first / second other oscillator and the noise, for the mask and vocode warps
    float gain = 1.0f;
};

/** Builds the kBins gains of the spectral filter: `points` (x = position on the log frequency axis 0 .. 1 between 20 Hz and 20 kHz, y = 0 .. 1 with 0.5 = unity, (2 y)^3 is the
    gain) shifted along the axis by `shift` (-1 .. 1 = +- half the axis), mixed wet / dry. `binHz` = Hz of one bin. No points: flat. */
void buildFilterGains (float* gains, const float* x, const float* y, int numPoints, float shift, float mix, double binHz) noexcept;

/** Computes the output bin magnitudes of one frame without running a voice (for display).
    `frame`: frame index in the analysis (0 .. an.numFrames() - 1).
    `om`: output array of kBins floats.
    `scratch`: scratch workspace. */
void computeMagnitudeSpectrum (const Analysis& an, const SpectralParams& p, double frame, float* om, Scratch& scratch) noexcept;

class SpectralVoice
{
public:
    SpectralVoice() = default;
    void prepare (double hostSampleRate) noexcept;
    /** Stops the voice. Only the flags: the buffers (phases, smear, ring, finished hop) are not cleared, a note start (noteOn) clears or writes everything it reads. */
    void reset() noexcept;
    /** Tests only: the synthesis phases of channel `ch` (kBins values) of the last frame. */
    const float* synthPhaseForTest (int ch) const noexcept { return channel_[ch].synthPhase; }
    /** Starts the voice on `analysis` (null: silent). `startFraction` moves the play head by that share of the region (unison start / span). The first frame begins with the note, so the
        sound fades in with its window (about 30 ms), the next ones follow every kHop samples. `step` (0 .. kStartSteps - 1): the voice makes every later frame that many kStartStep before it is
        needed; the sound does not depend on it, only the block that carries the work (and the moment at which the frame reads the settings). `late`: the first frame too is made up to
        kLateSteps - 1 steps after the note start, its first samples are left out (with Transients the sound is delayed instead). */
    void noteOn (const Analysis* analysis, const SpectralParams& p, float startFraction, int step = 0, bool late = false) noexcept;
    void releaseLoop() noexcept { released_ = true; }
    /** Measurements only (the bench's --scalar-content): synthesise the frames with the reference code (the full length transform of the mirrored spectrum, std::sin / std::cos / std::fmod per
        bin, one product per sample of the overlap add) instead of the block kernels of kernels.h. The two agree to rounding (a few 1e-7 of the largest sample, tests/test_spectral.cpp). */
    void setReferenceKernels (bool on) noexcept { reference_ = on; }
    /** Renders numFrames samples into left / right (overwritten). */
    void process (const SpectralParams& p, float* left, float* right, int numFrames) noexcept;

    bool isActive() const noexcept { return active_; }
    double playhead() const noexcept { return head_; }   // fraction of the file
    /** True if process (p, .., numFrames) will make a frame, and so read the warps' inputs (SpectralParams::external). */
    bool frameDueWithin (int numFrames) const noexcept
    {
        if (! active_ || numFrames <= 0)
            return false;
        const int next = made_ ? 2 * kHop - lead_ - outPos_ : std::max (0, kHop - lead_ - outPos_);
        return wait_ + next < numFrames;
    }

private:
    // Transients: a new sound that has only reached the end of the window waits (hold) until it lies near the middle, then it enters at once
    enum class Entry : uint8_t { none, hold, enter };
    void makeFrame (const SpectralParams& p) noexcept;
    bool takeHop() noexcept;
    void advanceHead (const SpectralParams& p) noexcept;
    Entry nextEntry (const SpectralParams& p, double frame) const noexcept;
    /** Transients: the output magnitudes of a frame while a new sound waits, and when it enters. */
    void applyEntry (const SpectralParams& p, int ch, float* om) noexcept;
    /** One frame into the overlap buffer; its first `past` samples are over. */
    void renderChannel (const SpectralParams& p, int ch, double frame, int past) noexcept;
    void renderChannelFast (const SpectralParams& p, int ch, double frame, int past) noexcept;

    const Analysis* analysis_ = nullptr;
    double hostRate_ = 48000.0;
    bool reference_ = false;
    bool active_ = false, released_ = false, headDone_ = false;
    double head_ = 0.0;
    int headDirection_ = 1;
    bool backwards_ = false;     // the last frame was read backwards
    int outPos_ = kHop;          // next unread sample of the finished hop
    int ola_ = 0;                // write position of the overlap buffer (start of the hop to write)
    bool made_ = false;          // the frame that starts with the next hop is in the overlap buffer
    int lead_ = 0;               // a frame is made this many samples before the hop it starts with
    int wait_ = 0, firstSkip_ = 0;   // the samples until the first frame is made, and the ones of it that are left out
    bool firstFrame_ = false;
    Entry entry_ = Entry::none;
    bool entryArmed_ = true;     // the sound was steady since the last entry
    int endAt_ = -1;             // the sample of the last hop where the play head runs out
    bool phaseInit_[2] = { false, false };

    // state per channel (the phases of the output partials, the overlap-add buffer, the smear memory)
    struct Channel
    {
        float synthPhase[kBins] = {};
        float smear[kBins] = {};
        float lastPhase[kBins] = {};   // the analysis phases of the last frame, which began at lastAt
        int64_t lastAt = INT64_MIN;
        float before[kBins] = {};      // Transients: the output magnitudes before a new sound
        float ring[kFftSize] = {};
        float finished[kHop] = {};
    } channel_[2];

};
} // namespace spectral
} // namespace synthyboy
