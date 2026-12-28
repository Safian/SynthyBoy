// SynthyBoy - core: shared RFC 9639 FLAC decoder (used by wavetable_file and user_content).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace synthyboy
{
struct FlacInfo
{
    int sampleRate = 0;
    int channels = 0;
    int bitsPerSample = 0;
};

/** Decodes FLAC bytes (RFC 9639: STREAMINFO, constant / verbatim / fixed / LPC subframes, Rice residuals,
    stereo decorrelation, wasted bits) into interleaved float samples scaled to +-1.
    `maxFrames` bounds total sample frames per channel. Never throws. */
bool decodeFlacFloat (const uint8_t* data, size_t size, size_t maxFrames, FlacInfo& info, std::vector<float>& interleaved) noexcept;
} // namespace synthyboy
