// SynthyBoy - core/serum-import: FLAC and WAV decoders for the content a Serum 2 preset references (tables, samples, impulses, noise).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// FLAC after the format specification (RFC 9639): STREAMINFO, constant / verbatim / fixed / LPC subframes, Rice residuals, the three stereo
// decorrelation modes, wasted bits. CRCs are not verified. Output is float, interleaved, scaled to +-1.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "serum_internal.h"
#include "synthyboy/flac_decode.h"

namespace synthyboy::serumimport
{
bool decodeFlac (const uint8_t* d, size_t size, size_t maxFrames, DecodedAudio& out) noexcept
{
    out = DecodedAudio {};
    FlacInfo info;
    if (! decodeFlacFloat (d, size, maxFrames, info, out.data))
        return false;
    out.sampleRate = info.sampleRate;
    out.channels = info.channels;
    return true;
}

bool decodeWavFloat (const uint8_t* d, size_t size, size_t maxFrames, DecodedAudio& out) noexcept
{
    try
    {
        out = DecodedAudio {};
        if (d == nullptr || size < 12 || std::memcmp (d, "RIFF", 4) != 0 || std::memcmp (d + 8, "WAVE", 4) != 0) return false;
        size_t pos = 12;
        int tag = 0, channels = 0, bits = 0;
        uint32_t rateU = 0;
        const uint8_t* data = nullptr;
        size_t dataLen = 0;
        while (pos <= size && size - pos >= 8)
        {
            const uint32_t len32 = static_cast<uint32_t> (d[pos + 4]) | (static_cast<uint32_t> (d[pos + 5]) << 8) | (static_cast<uint32_t> (d[pos + 6]) << 16) | (static_cast<uint32_t> (d[pos + 7]) << 24);
            const size_t rem = size - (pos + 8);
            const uint8_t* c = d + pos + 8;
            const size_t avail = std::min<size_t> (len32, rem);
            if (std::memcmp (d + pos, "fmt ", 4) == 0 && avail >= 16)
            {
                tag = c[0] | (c[1] << 8);
                channels = c[2] | (c[3] << 8);
                rateU = static_cast<uint32_t> (c[4]) | (static_cast<uint32_t> (c[5]) << 8) | (static_cast<uint32_t> (c[6]) << 16) | (static_cast<uint32_t> (c[7]) << 24);
                bits = c[14] | (c[15] << 8);
                if (tag == 0xFFFE && avail >= 26) tag = c[24] | (c[25] << 8);
            }
            else if (std::memcmp (d + pos, "data", 4) == 0)
            {
                data = c;
                dataLen = avail;
                break;
            }
            // Overflow-safe chunk advance (prevents unsigned underflow & 32-bit wraparound OOB reads on malformed chunks).
            if (len32 >= rem) break;
            pos += 8u + static_cast<size_t> (len32);
            if ((len32 & 1u) != 0u && pos < size) ++pos;
        }
        if (! data || channels <= 0 || channels > 8 || rateU == 0 || rateU > 1000000u) return false;
        const int bytes = bits / 8;
        if (! ((tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (tag == 3 && (bits == 32 || bits == 64)))) return false;
        const size_t frames = dataLen / (static_cast<size_t> (bytes) * static_cast<size_t> (channels));
        if (frames == 0 || frames > maxFrames) return false;
        out.sampleRate = static_cast<int> (rateU);
        out.channels = channels;
        out.data.resize (frames * static_cast<size_t> (channels));
        for (size_t i = 0; i < out.data.size(); ++i)
        {
            const uint8_t* s = data + i * static_cast<size_t> (bytes);
            float v = 0.0f;
            if (tag == 3 && bits == 32) { std::memcpy (&v, s, 4); }
            else if (tag == 3) { double dv; std::memcpy (&dv, s, 8); v = static_cast<float> (dv); }
            else if (bits == 8) v = (static_cast<int> (s[0]) - 128) * (1.0f / 128.0f);
            else if (bits == 16) v = static_cast<float> (static_cast<int16_t> (static_cast<uint16_t> (s[0]) | (static_cast<uint16_t> (s[1]) << 8))) * (1.0f / 32768.0f);
            else if (bits == 24)
            {
                uint32_t u = static_cast<uint32_t> (s[0]) | (static_cast<uint32_t> (s[1]) << 8) | (static_cast<uint32_t> (s[2]) << 16);
                if ((u & 0x800000u) != 0u) u |= 0xFF000000u;
                v = static_cast<float> (static_cast<int32_t> (u)) * (1.0f / 8388608.0f);
            }
            else
            {
                const uint32_t u = static_cast<uint32_t> (s[0]) | (static_cast<uint32_t> (s[1]) << 8) | (static_cast<uint32_t> (s[2]) << 16) | (static_cast<uint32_t> (s[3]) << 24);
                v = static_cast<float> (static_cast<int32_t> (u)) * (1.0f / 2147483648.0f);
            }
            out.data[i] = std::isfinite (v) ? v : 0.0f;
        }
        return true;
    }
    catch (...)
    {
        return false;
    }
}

// AIFF / AIFF-C with PCM samples (big endian; AIFC 'NONE', or 'sowt' = little endian): the Serum factory folders hold some .aif files (GROUPA1, WP-04)
bool decodeAiff (const uint8_t* d, size_t size, size_t maxFrames, DecodedAudio& out) noexcept
{
    try
    {
        out = DecodedAudio {};
        if (d == nullptr || size < 12 || std::memcmp (d, "FORM", 4) != 0 || (std::memcmp (d + 8, "AIFF", 4) != 0 && std::memcmp (d + 8, "AIFC", 4) != 0)) return false;
        const bool aifc = std::memcmp (d + 8, "AIFC", 4) == 0;
        const auto be32 = [&] (size_t at) { return (static_cast<uint32_t> (d[at]) << 24) | (static_cast<uint32_t> (d[at + 1]) << 16) | (static_cast<uint32_t> (d[at + 2]) << 8) | static_cast<uint32_t> (d[at + 3]); };
        size_t pos = 12;
        int channels = 0, bits = 0;
        size_t frames = 0;
        double rate = 0.0;
        bool littleEndian = false, isFloat = false;
        const uint8_t* data = nullptr;
        size_t dataLen = 0;
        while (pos <= size && size - pos >= 8)
        {
            const uint32_t len32 = be32 (pos + 4);
            const size_t rem = size - (pos + 8);
            const uint8_t* c = d + pos + 8;
            const size_t avail = std::min<size_t> (len32, rem);
            if (std::memcmp (d + pos, "COMM", 4) == 0 && avail >= 18)
            {
                channels = (c[0] << 8) | c[1];
                frames = be32 (pos + 8 + 2);
                bits = (c[6] << 8) | c[7];
                // the sample rate is an 80 bit extended float: sign / 15 bit exponent, 64 bit mantissa
                const int exponent = ((c[8] & 0x7F) << 8) | c[9];
                if ((c[8] & 0x80) != 0 || exponent == 0x7FFF) return false;
                uint64_t mantissa = 0;
                for (int k = 0; k < 8; ++k) mantissa = (mantissa << 8) | c[10 + k];
                rate = std::ldexp (static_cast<double> (mantissa), exponent - 16383 - 63);
                if (aifc)
                {
                    if (avail < 22) return false;
                    if (std::memcmp (c + 18, "sowt", 4) == 0) littleEndian = true;
                    else if (std::memcmp (c + 18, "fl32", 4) == 0 || std::memcmp (c + 18, "FL32", 4) == 0) isFloat = true;   // 32 bit float (Serum's own files)
                    else if (std::memcmp (c + 18, "NONE", 4) != 0 && std::memcmp (c + 18, "twos", 4) != 0) return false;
                }
            }
            else if (std::memcmp (d + pos, "SSND", 4) == 0 && avail >= 8)
            {
                const uint32_t offset = be32 (pos + 8);
                if (offset > avail - 8) return false;
                data = c + 8 + offset;
                dataLen = avail - 8 - offset;
            }
            if (len32 >= rem) break;
            pos += 8u + static_cast<size_t> (len32);
            if ((len32 & 1u) != 0u && pos < size) ++pos;
        }
        if (! data || channels <= 0 || channels > 8 || rate < 1.0 || rate > 1.0e6) return false;
        if (bits != 8 && bits != 16 && bits != 24 && bits != 32) return false;
        if (isFloat && bits != 32) return false;
        const size_t bytes = static_cast<size_t> (bits / 8);
        frames = std::min (frames, dataLen / (bytes * static_cast<size_t> (channels)));
        if (frames == 0 || frames > maxFrames) return false;
        out.sampleRate = static_cast<int> (std::lround (rate));
        out.channels = channels;
        out.data.resize (frames * static_cast<size_t> (channels));
        for (size_t i = 0; i < out.data.size(); ++i)
        {
            const uint8_t* s = data + i * bytes;
            uint32_t raw = 0;
            for (size_t k = 0; k < bytes; ++k)
                raw = (raw << 8) | s[littleEndian ? bytes - 1 - k : k];
            if (isFloat)
            {
                float f;
                std::memcpy (&f, &raw, 4);
                out.data[i] = std::isfinite (f) ? f : 0.0f;
                continue;
            }
            const int32_t v = static_cast<int32_t> (raw << (32 - bits)) >> (32 - bits);   // sign extended
            out.data[i] = static_cast<float> (v) / static_cast<float> (1ull << (bits - 1));
        }
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool decodeAudio (const uint8_t* data, size_t size, size_t maxFrames, DecodedAudio& out) noexcept
{
    if (data == nullptr || size == 0) { out = DecodedAudio {}; return false; }
    if (size >= 4 && std::memcmp (data, "FORM", 4) == 0) return decodeAiff (data, size, maxFrames, out);
    if (size >= 4 && std::memcmp (data, "fLaC", 4) == 0) return decodeFlac (data, size, maxFrames, out);
    return decodeWavFloat (data, size, maxFrames, out);
}
} // namespace synthyboy::serumimport
