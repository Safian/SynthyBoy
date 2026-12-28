// SynthyBoy - engine: the decoded content of a state (user wavetables, samples with their analysis, multisample instruments, drawn curves).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/filters/pole_zero.h"
#include "synthyboy/multisample/multisample.h"
#include "synthyboy/sampleosc/sample_data.h"
#include "synthyboy/spectral/spectral.h"
#include "wavetable_bank.h"

namespace synthyboy
{
namespace synth
{
/** Everything the audio thread reads of the content section, decoded off the audio thread (IEngine::setContent / setContentStore) and handed over as one
    immutable object: the voices keep raw pointers into it, the engine frees it only when no block uses it any more. */
struct ContentSet
{
    /** index 0 .. 3 = oscillator 1 .. 4, 4 = the noise source */
    struct Sample
    {
        bool valid = false;
        sampleosc::SampleData data;
        sampleosc::SampleView view;
        spectral::Analysis analysis;
        std::vector<float> manualSlices;                      // content.samples[].slices
        std::vector<sampleosc::SampleData::Onset> onsets;     // for the Auto slice mode
        static constexpr int kMaxSlices = 128;
        /** The slice starts (fractions of the file) of sample.slice_mode `mode` (0 Off, 1 Auto, 2 Manual) with the threshold 0 .. 1; their number, at most kMaxSlices. */
        int slices (int mode, float threshold, float* out) const noexcept
        {
            int n = 0;
            if (mode == 1)
            {
                out[n++] = 0.0f;
                const float need = 1.0f - (threshold < 0.0f ? 0.0f : threshold > 1.0f ? 1.0f : threshold);
                for (const auto& on : onsets)
                    if (on.strength >= need && on.position > 0.0f && n < kMaxSlices)
                        out[n++] = on.position;
            }
            else if (mode == 2)
                for (const float place : manualSlices)
                    if (n < kMaxSlices)
                        out[n++] = place;
            return n;
        }
    };
    /** The samples of the oscillators and of the noise: shared with the set before when the file did not change. A place without a sample reads an empty one. */
    struct SampleSlots
    {
        std::shared_ptr<const Sample> owned[5];
        const Sample& operator[] (size_t i) const noexcept
        {
            static const Sample none;
            return owned[i] ? *owned[i] : none;
        }
        constexpr size_t size() const noexcept { return 5; }
    };
    SampleSlots sample;
    ContentFileRef sampleRef[5];
    std::shared_ptr<const Wavetable> userTable[4];
    std::shared_ptr<const multisample::Instrument> instrument[4];
    ContentFileRef instrumentRef[4];
    std::vector<float> remap[4][4];                           // 257 points or empty (identity)
    std::vector<float> specFilterX[4], specFilterY[4];        // the drawn spectral filter mask (empty = flat)
    std::vector<float> shaper[2];                            // the X-Shaper curves A and B: 513 points each, empty = a straight line
    filters::PoleZeroGraphs filterGraphs[3];                  // the drawings of the PZ SVF: 0 = filter1, 1 = filter2, 2 = fxfilter (serial 0 = none)
    /** An impulse response of Convolve: interleaved stereo float frames. Shared so a rebuild running on the helper thread keeps it alive. */
    struct Impulse
    {
        std::vector<float> data;
        int frames = 0;
        double rate = 48000.0;
        uint64_t serial = 0;   // of this decoding: a freed impulse and a new one can have the same address
    };
    std::shared_ptr<const Impulse> impulse[kMaxContentImpulses];   // content.impulses[i]
    ContentFileRef impulseRef[kMaxContentImpulses];
    /** The impulse a value of convolve.ir asks for (0 = None, n = Preset IR n): null when none is chosen or the file is not there. */
    static int impulseSlot (float choice) noexcept
    {
        const int n = static_cast<int> (choice + 0.5f);
        return n >= 1 && n <= kMaxContentImpulses ? n - 1 : -1;
    }
    const std::shared_ptr<const Impulse>* impulseOf (float choice) const noexcept
    {
        const int slot = impulseSlot (choice);
        return slot >= 0 && impulse[slot] != nullptr ? &impulse[slot] : nullptr;
    }
    /** Rough memory use in bytes: per-set content (samples, impulses) plus each newly created user Wavetable counted once
        (tables reused from WavetableRegistry or shared across oscillators in the same ContentSet are not double-counted;
        see WavetableRegistry::totalMemoryBytes () for live process-wide shared wavetable RAM). */
    size_t bytes = 0;

    ContentSet() = default;
    ContentSet (const ContentSet&) = delete;
    ContentSet& operator= (const ContentSet&) = delete;

    /** Decodes `content` with `store` (null store: only what needs no file). `spectralMask` bits 0..3 gate spectral::Analysis::build for osc 1..4. Not real time.
        Samples, instruments and impulses whose file (ContentFileRef with a checksum) is also in `previous`, at the same place, are shared with it and not decoded again. */
    static std::unique_ptr<ContentSet> build (const StateContent& content, const IContentStore* store, unsigned spectralMask = 0xFu, const ContentSet* previous = nullptr);
};

/** A drawn curve (points with power) sampled at 257 positions. */
std::vector<float> sampleCurve257 (const std::vector<ContentPoint>& points);
/** The same at 513 positions (the X-Shaper curves). */
std::vector<float> sampleCurve513 (const std::vector<ContentPoint>& points);
} // namespace synth
} // namespace synthyboy
