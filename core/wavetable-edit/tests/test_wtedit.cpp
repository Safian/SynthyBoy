// SynthyBoy - wavetable-edit: Comprehensive unit tests.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/wavetable_edit.h"
#include "test_runner.h"

#include <cmath>
#include <cstring>
#include <vector>

using namespace synthyboy::wtedit;

//==============================================================================
TEST(fft_round_trip)
{
    std::array<float, kWaveformSize> input {};
    std::array<float, kWaveformSize> real {};
    std::array<float, kWaveformSize> imag {};

    // Synthesize a complex test signal with multiple sines and saw components
    for (size_t i = 0; i < kWaveformSize; ++i)
    {
        const double t = static_cast<double>(i) / static_cast<double>(kWaveformSize);
        input[i] = static_cast<float>(0.5 * std::sin(2.0 * 3.1415926535 * t * 3.0) +
                                      0.3 * std::cos(2.0 * 3.1415926535 * t * 7.0) +
                                      0.2 * (1.0 - 2.0 * t));
        real[i] = input[i];
        imag[i] = 0.0f;
    }

    // Forward FFT followed by Inverse FFT
    Radix2Fft::forward(real.data(), imag.data(), kWaveformSize);
    Radix2Fft::inverse(real.data(), imag.data(), kWaveformSize);

    float maxErr = 0.0f;
    for (size_t i = 0; i < kWaveformSize; ++i)
    {
        const float err = std::fabs(real[i] - input[i]);
        if (err > maxErr)
            maxErr = err;
        CHECK(std::fabs(imag[i]) < 1e-5f);
    }
    CHECK(maxErr < 1e-5f);

    // Test realToPolar -> polarToReal round trip
    std::array<float, kNumFftBins + 1> mags {};
    std::array<float, kNumFftBins + 1> phases {};
    std::array<float, kWaveformSize> reconstructed {};

    Radix2Fft::realToPolar(input.data(), mags.data(), phases.data(), kWaveformSize);
    Radix2Fft::polarToReal(mags.data(), phases.data(), reconstructed.data(), kWaveformSize);

    float maxPolarErr = 0.0f;
    for (size_t i = 0; i < kWaveformSize; ++i)
    {
        const float err = std::fabs(reconstructed[i] - input[i]);
        if (err > maxPolarErr)
            maxPolarErr = err;
    }
    CHECK(maxPolarErr < 1e-5f);
}

//==============================================================================
TEST(wavetable_model_invariants)
{
    Wavetable wt("TestWT");
    CHECK_EQ(wt.name(), "TestWT");
    CHECK_EQ(wt.numFrames(), 1u);
    CHECK_EQ(wt.getFrame(0).data.size(), kWaveformSize);

    // Metadata
    wt.setAuthor("Test Author");
    wt.setComment("Unit test wavetable");
    wt.setSampleRate(48000.0);
    CHECK_EQ(wt.author(), "Test Author");
    CHECK_EQ(wt.comment(), "Unit test wavetable");
    CHECK_NEAR(wt.sampleRate(), 48000.0, 1e-3);

    // Duplicate frame
    CHECK(wt.duplicateFrame(0));
    CHECK_EQ(wt.numFrames(), 2u);

    // Insert frame
    Frame customFrame;
    customFrame[0] = 0.75f;
    CHECK(wt.insertFrame(1, customFrame));
    CHECK_EQ(wt.numFrames(), 3u);
    CHECK_NEAR(wt.getFrame(1)[0], 0.75f, 1e-6);

    // Move frame
    CHECK(wt.moveFrame(1, 0));
    CHECK_NEAR(wt.getFrame(0)[0], 0.75f, 1e-6);

    // Remove frame
    CHECK(wt.removeFrame(0));
    CHECK_EQ(wt.numFrames(), 2u);

    // Cannot remove below 1 frame
    CHECK(wt.removeFrame(0));
    CHECK_EQ(wt.numFrames(), 1u);
    CHECK(!wt.removeFrame(0)); // Should fail, preserving 1 frame
    CHECK_EQ(wt.numFrames(), 1u);

    // Fill up to max capacity
    while (wt.numFrames() < kMaxFrames)
        wt.duplicateFrame(0);
    CHECK_EQ(wt.numFrames(), kMaxFrames);
    CHECK(!wt.duplicateFrame(0)); // Cannot exceed 256 frames
    CHECK(!wt.insertFrame(0, customFrame));
}

namespace
{
/** The samples of the "data" chunk of a 32-bit float WAV written by exportWav (nullptr when there is no such chunk). */
const float* dataChunkOf(const std::vector<uint8_t>& wav, uint32_t& bytes)
{
    for (size_t i = 12; i + 8 <= wav.size();)
    {
        uint32_t size = 0;
        std::memcpy(&size, wav.data() + i + 4, 4);
        if (std::memcmp(wav.data() + i, "data", 4) == 0)
        {
            bytes = size;
            return reinterpret_cast<const float*>(wav.data() + i + 8);
        }
        i += 8 + size + (size & 1u);
    }
    return nullptr;
}
} // namespace

TEST(wav_export_writes_the_frames_the_clm_chunk_and_the_single_cycle)
{
    Wavetable original("ExportTest");
    original.clear();
    for (size_t f = 0; f < 3; ++f)
    {
        Frame frame;
        for (size_t i = 0; i < kWaveformSize; ++i)
            frame[i] = static_cast<float>(0.8 * std::sin(2.0 * 3.1415926535 * (f + 1) * static_cast<double>(i) / static_cast<double>(kWaveformSize)));
        original.insertFrame(f, frame);
    }
    CHECK_EQ(original.numFrames(), 4u); // 1 cleared + 3 inserted

    ExportOptions opt32;
    opt32.format = ExportFormat::Wav32BitFloat;
    opt32.writeSerumClmChunk = true;
    std::vector<uint8_t> wav32;
    CHECK(exportWav(original, opt32, wav32));
    bool foundClm = false;
    for (size_t i = 0; i + 4 < wav32.size(); ++i)
        foundClm = foundClm || std::memcmp(wav32.data() + i, "clm ", 4) == 0;
    CHECK(foundClm);
    uint32_t bytes = 0;
    const float* samples = dataChunkOf(wav32, bytes);
    CHECK(samples != nullptr);
    CHECK_EQ(bytes, static_cast<uint32_t>(4 * kWaveformSize * sizeof(float)));
    if (samples != nullptr)
        for (size_t f = 0; f < 4; ++f)
            for (size_t i = 0; i < kWaveformSize; ++i)
                CHECK_NEAR(samples[f * kWaveformSize + i], original.getFrame(f)[i], 1e-6);

    ExportOptions opt16;
    opt16.format = ExportFormat::Wav16Bit;
    std::vector<uint8_t> wav16;
    CHECK(exportWav(original, opt16, wav16));
    CHECK(wav16.size() < wav32.size());

    ExportOptions optSingle;
    optSingle.format = ExportFormat::SingleCycle;
    optSingle.singleFrameIndex = 1;
    std::vector<uint8_t> single;
    CHECK(exportWav(original, optSingle, single));
    samples = dataChunkOf(single, bytes);
    CHECK(samples != nullptr);
    CHECK_EQ(bytes, static_cast<uint32_t>(kWaveformSize * sizeof(float)));
    if (samples != nullptr)
        for (size_t i = 0; i < kWaveformSize; ++i)
            CHECK_NEAR(samples[i], original.getFrame(1)[i], 1e-5);
}
