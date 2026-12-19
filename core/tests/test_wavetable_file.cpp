// SynthyBoy - tests of the WAV wavetable parser (core/include/synthyboy/wavetable_file.h): the frame conventions, the `clm ` chunk, the bit depths, a single cycle of any length, the
// refusals and odd chunks, and that the engine reads a table file with the same rules. Synthetic files only (written here byte by byte).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "sha256.h"
#include "synthyboy/content_pack.h"
#include "synthyboy/content_store.h"
#include "synthyboy/flac_decode.h"
#include "synthyboy/preset.h"
#include "synthyboy/sampleosc/wav_reader.h"
#include "synthyboy/state.h"
#include "synthyboy/user_content.h"
#include "synthyboy/wavetable_file.h"
#include "test_runner.h"

using namespace synthyboy;

namespace
{
constexpr double kPi = 3.14159265358979323846;

void put16 (std::vector<uint8_t>& b, uint32_t v) { b.push_back (static_cast<uint8_t> (v & 255)); b.push_back (static_cast<uint8_t> ((v >> 8) & 255)); }
void put32 (std::vector<uint8_t>& b, uint32_t v) { put16 (b, v & 0xFFFF); put16 (b, v >> 16); }
void putTag (std::vector<uint8_t>& b, const char* t) { b.insert (b.end(), t, t + 4); }

void updateRiffSize (std::vector<uint8_t>& bytes)
{
    const auto size = static_cast<uint32_t> (bytes.size() - 8);
    for (size_t i = 0; i < 4; ++i)
        bytes[4 + i] = static_cast<uint8_t> (size >> (8 * i));
}

struct Spec
{
    int tag = 1, channels = 1, rate = 44100, bits = 16;
    std::string clm;                 // the text of a `clm ` chunk ("" = none)
    std::string junk;                // an unknown chunk before the data ("" = none), written with an odd size when the text is odd
    bool clmAfterData = false;
    bool dataSizeTooBig = false;     // the data chunk claims more bytes than the file has
};

/** A WAV file of `n` frames of `value (i)` (the same value in every channel). */
template <class F>
std::vector<uint8_t> makeWav (size_t n, const Spec& s, F value)
{
    std::vector<uint8_t> d;
    const size_t bytesPer = static_cast<size_t> (s.bits / 8);
    for (size_t i = 0; i < n; ++i)
        for (int c = 0; c < s.channels; ++c)
        {
            const double v = value (i);
            if (s.tag == 3)
            {
                const float f = static_cast<float> (v);
                uint32_t u;
                std::memcpy (&u, &f, 4);
                put32 (d, u);
            }
            else if (s.bits == 16) put16 (d, static_cast<uint16_t> (static_cast<int16_t> (std::lround (v * 32767.0))));
            else if (s.bits == 24)
            {
                const int32_t q = static_cast<int32_t> (std::lround (v * 8388607.0));
                d.push_back (static_cast<uint8_t> (q & 255)); d.push_back (static_cast<uint8_t> ((q >> 8) & 255)); d.push_back (static_cast<uint8_t> ((q >> 16) & 255));
            }
            else if (s.bits == 32) put32 (d, static_cast<uint32_t> (static_cast<int32_t> (std::lround (v * 2147483647.0))));
            else for (size_t k = 0; k < bytesPer; ++k) d.push_back (128);
        }
    std::vector<uint8_t> b;
    putTag (b, "RIFF");
    put32 (b, 0);
    putTag (b, "WAVE");
    putTag (b, "fmt ");
    put32 (b, 16);
    put16 (b, static_cast<uint32_t> (s.tag));
    put16 (b, static_cast<uint32_t> (s.channels));
    put32 (b, static_cast<uint32_t> (s.rate));
    put32 (b, static_cast<uint32_t> (s.rate * s.channels * static_cast<int> (bytesPer)));
    put16 (b, static_cast<uint32_t> (s.channels * static_cast<int> (bytesPer)));
    put16 (b, static_cast<uint32_t> (s.bits));
    auto chunk = [&b] (const char* id, const std::string& text)
    {
        putTag (b, id);
        put32 (b, static_cast<uint32_t> (text.size()));
        b.insert (b.end(), text.begin(), text.end());
        if (text.size() & 1u)
            b.push_back (0);
    };
    if (! s.clm.empty() && ! s.clmAfterData)
        chunk ("clm ", s.clm);
    if (! s.junk.empty())
        chunk ("LIST", s.junk);
    putTag (b, "data");
    put32 (b, static_cast<uint32_t> (d.size()) + (s.dataSizeTooBig ? 1000u : 0u));
    b.insert (b.end(), d.begin(), d.end());
    if (! s.clm.empty() && s.clmAfterData)
        chunk ("clm ", s.clm);
    updateRiffSize (b);
    return b;
}

/** Frame f is a sine of f + 1 cycles over the frame of `frameSize` samples. */
std::vector<uint8_t> framesWav (int frames, int frameSize, const Spec& s)
{
    return makeWav (static_cast<size_t> (frames) * static_cast<size_t> (frameSize), s, [=] (size_t i)
    {
        const size_t f = i / static_cast<size_t> (frameSize), k = i % static_cast<size_t> (frameSize);
        return 0.5 * std::sin (2.0 * kPi * static_cast<double> (f + 1) * static_cast<double> (k) / frameSize);
    });
}

/** Minimal RFC 9639 16-bit FLAC encoder for tests (VERBATIM / CONSTANT / FIXED1 / LPC1, mono or stereo). */
struct FlacBitWriter
{
    std::vector<uint8_t> buf;
    uint64_t acc = 0;
    int nbits = 0;

    void writeBits (uint64_t val, int count)
    {
        if (count <= 0) return;
        acc = (acc << count) | (val & ((1ull << count) - 1ull));
        nbits += count;
        while (nbits >= 8)
        {
            nbits -= 8;
            buf.push_back (static_cast<uint8_t> ((acc >> nbits) & 0xFFu));
            acc &= (1ull << nbits) - 1ull;
        }
    }
    void writeSbits (int64_t val, int count)
    {
        if (count > 0) writeBits (static_cast<uint64_t> (val) & ((1ull << count) - 1ull), count);
    }
    void writeUnary (uint32_t q)
    {
        for (uint32_t i = 0; i < q; ++i) writeBits (0, 1);
        writeBits (1, 1);
    }
    void align()
    {
        if (nbits > 0)
        {
            buf.push_back (static_cast<uint8_t> ((acc << (8 - nbits)) & 0xFFu));
            acc = 0;
            nbits = 0;
        }
    }
};

uint8_t flacCrc8 (const uint8_t* p, size_t n)
{
    uint8_t c = 0;
    for (size_t i = 0; i < n; ++i)
    {
        c ^= p[i];
        for (int b = 0; b < 8; ++b)
            c = static_cast<uint8_t> ((c & 0x80u) ? ((c << 1) ^ 0x07u) : (c << 1));
    }
    return c;
}

uint16_t flacCrc16 (const uint8_t* p, size_t n)
{
    uint16_t c = 0;
    for (size_t i = 0; i < n; ++i)
    {
        c ^= static_cast<uint16_t> (p[i]) << 8;
        for (int b = 0; b < 8; ++b)
            c = static_cast<uint16_t> ((c & 0x8000u) ? ((c << 1) ^ 0x8005u) : (c << 1));
    }
    return c;
}

std::vector<uint8_t> makeFlac16 (const std::vector<int16_t>& samples, int channels, int sampleRate, int blockSize, int mode = 2)
{
    // mode: 0 = VERBATIM, 1 = FIXED1, 2 = auto (CONSTANT / FIXED1 / LPC1)
    const size_t totalFrames = samples.size() / static_cast<size_t> (channels);
    std::vector<uint8_t> out = { 'f', 'L', 'a', 'C', 0x80, 0x00, 0x00, 34 };
    const auto be16 = [&] (uint16_t v) { out.push_back (static_cast<uint8_t> (v >> 8)); out.push_back (static_cast<uint8_t> (v)); };
    const auto be24 = [&] (uint32_t v) { out.push_back (static_cast<uint8_t> (v >> 16)); out.push_back (static_cast<uint8_t> (v >> 8)); out.push_back (static_cast<uint8_t> (v)); };
    be16 (static_cast<uint16_t> (blockSize));
    be16 (static_cast<uint16_t> (blockSize));
    be24 (0);
    be24 (0);
    const uint64_t packed = (static_cast<uint64_t> (sampleRate & 0xFFFFF) << 44)
                          | (static_cast<uint64_t> ((channels - 1) & 7) << 41)
                          | (15ull << 36)
                          | (static_cast<uint64_t> (totalFrames) & 0xFFFFFFFFFull);
    for (int s = 56; s >= 0; s -= 8)
        out.push_back (static_cast<uint8_t> ((packed >> s) & 0xFFu));
    for (int i = 0; i < 16; ++i)
        out.push_back (0); // MD5 optional (0) in synthetic test fixtures

    size_t frameIdx = 0;
    for (size_t off = 0; off < totalFrames; off += static_cast<size_t> (blockSize), ++frameIdx)
    {
        const int bs = static_cast<int> (std::min<size_t> (static_cast<size_t> (blockSize), totalFrames - off));
        FlacBitWriter bw;
        bw.writeBits (0x3FFE, 14);
        bw.writeBits (0, 1);
        bw.writeBits (0, 1);
        int bsCode = bs == 2048 ? 11 : (bs == 1024 ? 10 : (bs == 512 ? 9 : (bs == 256 ? 8 : 7)));
        bw.writeBits (static_cast<uint64_t> (bsCode), 4);
        bw.writeBits (sampleRate == 44100 ? 9 : 13, 4);
        bw.writeBits (static_cast<uint64_t> (channels - 1), 4);
        bw.writeBits (4, 3); // 16-bit
        bw.writeBits (0, 1);
        // UTF-8 frameIdx
        if (frameIdx < 0x80) bw.writeBits (frameIdx, 8);
        else { bw.writeBits (0xC0 | (frameIdx >> 6), 8); bw.writeBits (0x80 | (frameIdx & 0x3F), 8); }
        if (bsCode == 7) bw.writeBits (static_cast<uint64_t> (bs - 1), 16);
        if (sampleRate != 44100) bw.writeBits (static_cast<uint64_t> (sampleRate), 16);
        bw.align();
        const uint8_t c8 = flacCrc8 (bw.buf.data(), bw.buf.size());
        bw.buf.push_back (c8);

        for (int c = 0; c < channels; ++c)
        {
            std::vector<int64_t> ch (static_cast<size_t> (bs));
            bool allSame = true;
            for (int i = 0; i < bs; ++i)
            {
                ch[static_cast<size_t> (i)] = samples[(off + static_cast<size_t> (i)) * static_cast<size_t> (channels) + static_cast<size_t> (c)];
                if (ch[static_cast<size_t> (i)] != ch[0]) allSame = false;
            }
            bw.writeBits (0, 1);
            if (mode == 2 && allSame)
            {
                bw.writeBits (0, 6); // CONSTANT
                bw.writeBits (0, 1);
                bw.writeSbits (ch[0], 16);
            }
            else if (mode == 0 || bs < 4)
            {
                bw.writeBits (1, 6); // VERBATIM
                bw.writeBits (0, 1);
                for (int i = 0; i < bs; ++i) bw.writeSbits (ch[static_cast<size_t> (i)], 16);
            }
            else if (mode == 3)
            {
                // LPC order 1: coef[0] = 1, shift = 0 (sum >> 0 == out[i-1])
                bw.writeBits (32, 6); // order 1 -> 31 + 1
                bw.writeBits (0, 1);
                bw.writeSbits (ch[0], 16);
                bw.writeBits (11, 4); // 12-bit coef precision
                bw.writeSbits (0, 5); // shift = 0
                bw.writeSbits (1, 12);
                bw.writeBits (1, 2); // method 1 (5-bit param)
                bw.writeBits (0, 4); // 1 partition
                bw.writeBits (31, 5); // escape
                bw.writeBits (18, 5); // 18-bit raw residual
                for (int i = 1; i < bs; ++i)
                    bw.writeSbits (ch[static_cast<size_t> (i)] - ch[static_cast<size_t> (i - 1)], 18);
            }
            else
            {
                // FIXED order 1 with Rice escape
                bw.writeBits (9, 6);
                bw.writeBits (0, 1);
                bw.writeSbits (ch[0], 16);
                bw.writeBits (0, 2); // method 0
                bw.writeBits (0, 4); // 1 partition
                bw.writeBits (15, 4); // escape
                bw.writeBits (17, 5); // 17-bit raw residual
                for (int i = 1; i < bs; ++i)
                    bw.writeSbits (ch[static_cast<size_t> (i)] - ch[static_cast<size_t> (i - 1)], 17);
            }
        }
        bw.align();
        const uint16_t c16 = flacCrc16 (bw.buf.data(), bw.buf.size());
        bw.buf.push_back (static_cast<uint8_t> (c16 >> 8));
        bw.buf.push_back (static_cast<uint8_t> (c16 & 0xFFu));
        out.insert (out.end(), bw.buf.begin(), bw.buf.end());
    }
    return out;
}

std::vector<int16_t> sineSamples16 (int frames, int frameSize)
{
    std::vector<int16_t> out (static_cast<size_t> (frames) * static_cast<size_t> (frameSize));
    for (size_t i = 0; i < out.size(); ++i)
    {
        const size_t f = i / static_cast<size_t> (frameSize), k = i % static_cast<size_t> (frameSize);
        const double v = 0.5 * std::sin (2.0 * kPi * static_cast<double> (f + 1) * static_cast<double> (k) / frameSize);
        out[i] = static_cast<int16_t> (std::lround (v * 32767.0));
    }
    return out;
}
} // namespace

TEST (wavetable_file_the_convention_is_n_frames_of_2048_and_the_samples_are_those_of_the_reader)
{
    const auto wav = framesWav (5, 2048, Spec {});
    const WavetableParse p = parseWavetableWav (wav.data(), wav.size());
    CHECK (p.ok);
    CHECK_EQ (p.data.frames, 5);
    CHECK_EQ (p.data.sourceFrames, 5);
    CHECK_EQ (p.data.sourceFrameSamples, 2048);
    CHECK (! p.data.resampled && ! p.data.singleCycle && ! p.data.truncated && ! p.data.clmChunk);
    CHECK_EQ (p.data.samples.size(), static_cast<size_t> (5 * 2048));
    // 16 bit PCM is value / 32768: the engine's sample values (a preset that names such a file renders as before)
    const int16_t q = static_cast<int16_t> (std::lround (0.5 * std::sin (2.0 * kPi * 3.0 * 100.0 / 2048.0) * 32767.0));
    CHECK_EQ (p.data.samples[static_cast<size_t> (2 * 2048 + 100)], static_cast<float> (q) / 32768.0f);
}

TEST (wavetable_file_reads_16_24_32_bit_pcm_and_32_bit_float)
{
    for (int variant = 0; variant < 4; ++variant)
    {
        Spec s;
        s.bits = variant == 0 ? 16 : (variant == 1 ? 24 : 32);
        s.tag = variant == 3 ? 3 : 1;
        const auto wav = framesWav (2, 2048, s);
        const WavetableParse p = parseWavetableWav (wav.data(), wav.size());
        CHECK (p.ok);
        CHECK_EQ (p.data.bits, s.bits);
        CHECK_EQ (p.data.floating, s.tag == 3);
        CHECK_EQ (p.data.frames, 2);
        CHECK (std::fabs (p.data.samples[512] - 0.5f) < 0.001f);   // frame 0 is a sine: the quarter of the cycle is its peak
    }
}

TEST (wavetable_file_the_clm_chunk_gives_the_frame_size_and_other_sizes_are_resampled)
{
    Spec s;
    s.clm = "<!>1024 10000000 wavetable (created by test)";
    const auto wav = framesWav (6, 1024, s);
    const WavetableParse p = parseWavetableWav (wav.data(), wav.size());
    CHECK (p.ok);
    CHECK (p.data.clmChunk && p.data.resampled);
    CHECK_EQ (p.data.sourceFrameSamples, 1024);
    CHECK_EQ (p.data.frames, 6);
    CHECK_EQ (p.data.samples.size(), static_cast<size_t> (6 * 2048));
    CHECK (std::fabs (p.data.samples[512] - 0.5f) < 0.01f);   // frame 0: one sine cycle, its quarter still at the peak after the resampling

    // the same bytes without the chunk are 3 frames of 2048 (the convention): the chunk decides
    Spec none;
    const auto plain = framesWav (6, 1024, none);
    const WavetableParse q = parseWavetableWav (plain.data(), plain.size());
    CHECK (q.ok);
    CHECK_EQ (q.data.frames, 3);

    // a clm chunk of 2048 changes nothing but is reported; the chunk may stand after the data too
    Spec after;
    after.clm = "<!>2048 00000000 wavetable";
    after.clmAfterData = true;
    const auto w2 = framesWav (3, 2048, after);
    const WavetableParse r = parseWavetableWav (w2.data(), w2.size());
    CHECK (r.ok && r.data.clmChunk && ! r.data.resampled);
    CHECK_EQ (r.data.frames, 3);
}

TEST (wavetable_file_a_single_cycle_of_any_length_is_one_resampled_frame)
{
    for (int n : { 16, 600, 1024, 2047, 2049, 4095 })
    {
        const auto wav = makeWav (static_cast<size_t> (n), Spec {}, [n] (size_t i) { return 0.5 * std::sin (2.0 * kPi * static_cast<double> (i) / n); });
        const WavetableParse p = parseWavetableWav (wav.data(), wav.size());
        CHECK (p.ok);
        CHECK (p.data.singleCycle);
        CHECK_EQ (p.data.frames, 1);
        CHECK_EQ (p.data.sourceFrameSamples, n);
        CHECK_EQ (p.data.samples.size(), static_cast<size_t> (2048));
        if (n >= 64)
            CHECK (std::fabs (p.data.samples[512] - 0.5f) < 0.02f);   // a quarter of the cycle, whatever the length was
    }
    // exactly 2048 is one frame by the convention, not a resampled cycle
    const auto exact = framesWav (1, 2048, Spec {});
    const WavetableParse e = parseWavetableWav (exact.data(), exact.size());
    CHECK (e.ok && e.data.frames == 1 && ! e.data.resampled);
}

TEST (wavetable_file_257_frames_kept_and_more_than_257_truncated)
{
    const auto wav257 = framesWav (257, 2048, Spec {});
    const WavetableParse p257 = parseWavetableWav (wav257.data(), wav257.size());
    CHECK (p257.ok);
    CHECK_EQ (p257.data.frames, 257);
    CHECK_EQ (p257.data.sourceFrames, 257);
    CHECK (! p257.data.truncated);
    CHECK_EQ (p257.data.samples.size(), static_cast<size_t> (257 * 2048));

    const auto wav258 = framesWav (258, 2048, Spec {});
    const WavetableParse p258 = parseWavetableWav (wav258.data(), wav258.size());
    CHECK (p258.ok);
    CHECK_EQ (p258.data.frames, 257);
    CHECK_EQ (p258.data.sourceFrames, 258);
    CHECK (p258.data.truncated);

    const auto wav300 = framesWav (300, 2048, Spec {});
    const WavetableParse p300 = parseWavetableWav (wav300.data(), wav300.size());
    CHECK (p300.ok);
    CHECK_EQ (p300.data.frames, 257);
    CHECK_EQ (p300.data.sourceFrames, 300);
    CHECK (p300.data.truncated);
}

TEST (wavetable_file_a_stereo_file_gives_its_left_channel)
{
    Spec s;
    s.channels = 2;
    const auto wav = framesWav (2, 2048, s);
    const WavetableParse p = parseWavetableWav (wav.data(), wav.size());
    CHECK (p.ok && p.data.leftOfStereo);
    CHECK_EQ (p.data.frames, 2);
}

TEST (wavetable_file_refusals_say_why)
{
    // empty, not a WAV, a sample (long and not a multiple of 2048), too short, 8 bit, ADPCM, three channels, a file above the limit, a clm chunk with a silly size
    CHECK (! parseWavetableWav (nullptr, 0).ok);
    const std::vector<uint8_t> text { 'h', 'e', 'l', 'l', 'o', ' ', 'w', 'a', 'v', 'e', 't', 'a', 'b', 'l', 'e', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!', '!' };
    const WavetableParse notWav = parseWavetableWav (text.data(), text.size());
    CHECK (! notWav.ok && notWav.reason == "not a WAV file");

    const auto sample = makeWav (44100, Spec {}, [] (size_t i) { return 0.3 * std::sin (0.05 * static_cast<double> (i)); });
    const WavetableParse longFile = parseWavetableWav (sample.data(), sample.size());
    CHECK (! longFile.ok && longFile.reason.find ("not a multiple of 2048") != std::string::npos);

    const auto tiny = makeWav (8, Spec {}, [] (size_t) { return 0.1; });
    CHECK (! parseWavetableWav (tiny.data(), tiny.size()).ok);

    Spec eight;
    eight.bits = 8;
    const auto w8 = makeWav (2048, eight, [] (size_t) { return 0.0; });
    const WavetableParse r8 = parseWavetableWav (w8.data(), w8.size());
    CHECK (! r8.ok && r8.reason.find ("8 bit") != std::string::npos);

    Spec adpcm;
    adpcm.tag = 2;
    const auto wa = makeWav (2048, adpcm, [] (size_t) { return 0.0; });
    CHECK (! parseWavetableWav (wa.data(), wa.size()).ok);

    Spec three;
    three.channels = 3;
    const auto w3 = makeWav (2048, three, [] (size_t) { return 0.0; });
    const WavetableParse r3 = parseWavetableWav (w3.data(), w3.size());
    CHECK (! r3.ok && r3.reason.find ("3 channels") != std::string::npos);

    std::vector<uint8_t> huge (kMaxWavetableFileBytes + 1, 0);
    const WavetableParse rh = parseWavetableWav (huge.data(), huge.size());
    CHECK (! rh.ok && rh.reason.find ("too large") != std::string::npos);

    Spec silly;
    silly.clm = "<!>9999 1 x";
    const auto ws = framesWav (2, 2048, silly);
    const WavetableParse rs = parseWavetableWav (ws.data(), ws.size());
    CHECK (! rs.ok && rs.reason.find ("clm chunk") != std::string::npos);

    CHECK_EQ (wavetableRefusalText ("x"), std::string ("not a wavetable file: x"));
}

TEST (wavetable_and_sample_readers_agree_on_the_first_data_chunk)
{
    Spec s;
    s.clm = "<!>1024";
    s.clmAfterData = true;
    auto wav = framesWav (2, 1024, s);
    putTag (wav, "data");
    put32 (wav, 3072 * 2);
    wav.resize (wav.size() + 3072 * 2, 0);
    updateRiffSize (wav);

    sampleosc::WavInfo scanned, decoded;
    std::vector<float> left, right;
    CHECK (sampleosc::readWavInfo (wav.data(), wav.size(), scanned));
    CHECK (sampleosc::readWav (wav.data(), wav.size(), left, right, decoded));
    CHECK_EQ (scanned.numFrames, 2048);
    CHECK_EQ (scanned.numFrames, decoded.numFrames);
    CHECK_EQ (left.size(), static_cast<size_t> (scanned.numFrames));
    CHECK (std::any_of (left.begin(), left.end(), [] (float x) { return x != 0.0f; }));

    SampleFacts facts;
    CHECK (probeSampleWav (wav, "cycles.wav", facts));
    CHECK_EQ (facts.frames, scanned.numFrames);
    const auto table = parseWavetableWav (wav.data(), wav.size());
    CHECK (table.ok && table.data.clmChunk);
    CHECK_EQ (table.data.sourceFrameSamples, 1024);
    CHECK_EQ (table.data.sourceFrames, 2);
}

TEST (wavetable_file_requires_an_extensible_pcm_guid_and_checks_every_clm_size)
{
    auto wav = framesWav (2, 2048, Spec {});
    const uint8_t extension[] = {
        22, 0, 16, 0, 4, 0, 0, 0,
        1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71
    };
    wav[16] = 40;
    wav[20] = 0xfe;
    wav[21] = 0xff;
    wav.insert (wav.begin() + 36, std::begin (extension), std::end (extension));
    updateRiffSize (wav);
    const auto good = parseWavetableWav (wav.data(), wav.size());
    CHECK (good.ok && good.data.frames == 2);
    wav[36 + sizeof (extension) - 1] = 0;
    CHECK (! parseWavetableWav (wav.data(), wav.size()).ok);

    Spec bad;
    bad.clm = "<!>9999";
    wav = framesWav (2, 2048, bad);
    const std::string valid = "<!>2048";
    putTag (wav, "clm ");
    put32 (wav, static_cast<uint32_t> (valid.size()));
    wav.insert (wav.end(), valid.begin(), valid.end());
    wav.push_back (0);
    updateRiffSize (wav);
    const auto result = parseWavetableWav (wav.data(), wav.size());
    CHECK (! result.ok && result.reason.find ("9999") != std::string::npos);
}

TEST (wavetable_file_odd_chunks_do_not_crash_and_do_not_stop_the_read)
{
    // an unknown chunk of an odd size before the data (the pad byte), a clm chunk without "<!>", a data chunk that claims more than the file has, truncations at every length
    Spec s;
    s.junk = "abc";
    s.clm = "nothing we know";
    const auto wav = framesWav (2, 2048, s);
    const WavetableParse p = parseWavetableWav (wav.data(), wav.size());
    CHECK (p.ok);
    CHECK_EQ (p.data.frames, 2);
    CHECK (! p.data.clmChunk);

    Spec big;
    big.dataSizeTooBig = true;
    const auto lie = framesWav (2, 2048, big);
    CHECK (! parseWavetableWav (lie.data(), lie.size()).ok);   // damaged: refused, not read past the end

    for (size_t cut = 0; cut < wav.size(); cut += 97)
        (void) parseWavetableWav (wav.data(), cut);            // every prefix: no crash (the run under AddressSanitizer is the check)
    std::vector<uint8_t> noise (4096);
    for (size_t i = 0; i < noise.size(); ++i)
        noise[i] = static_cast<uint8_t> ((i * 131u + 7u) & 255u);
    std::memcpy (noise.data(), "RIFF", 4);
    std::memcpy (noise.data() + 8, "WAVE", 4);
    (void) parseWavetableWav (noise.data(), noise.size());
}

TEST (wavetable_file_the_engine_reads_a_table_file_with_the_same_rules_and_refuses_what_the_parser_refuses)
{
    // the store hands out a bounded read: a file above the limit is "too large", not read to its end
    MemoryContentStore store;
    std::vector<uint8_t> huge (kMaxWavetableFileBytes + 10, 1);
    store.add ("p", "huge.wav", huge);
    std::vector<uint8_t> bytes;
    bool tooLarge = false;
    ContentFileRef ref;
    ref.pack = "p";
    ref.file = "huge.wav";
    CHECK (! store.readFileBounded (ref, bytes, kMaxWavetableFileBytes, &tooLarge));
    CHECK (tooLarge);
    store.add ("p", "ok.wav", framesWav (2, 2048, Spec {}));
    ref.file = "ok.wav";
    CHECK (store.readFileBounded (ref, bytes, kMaxWavetableFileBytes, &tooLarge));
    CHECK (! tooLarge);
    CHECK (parseWavetableWav (bytes.data(), bytes.size()).ok);
}

TEST (wavetable_file_flac_matches_wav_and_handles_257_frames_and_refusals)
{
    // 5 frames: FLAC (VERBATIM, FIXED, LPC) must decode identically to WAV
    const auto wav = framesWav (5, 2048, Spec {});
    const WavetableParse pw = parseWavetableWav (wav.data(), wav.size());
    CHECK (pw.ok);

    const auto pcm = sineSamples16 (5, 2048);
    for (int mode : { 0, 1, 3 })
    {
        const auto flac = makeFlac16 (pcm, 1, 44100, 2048, mode);
        const WavetableParse pf = parseWavetableWav (flac.data(), flac.size());
        CHECK (pf.ok);
        CHECK_EQ (pf.data.frames, 5);
        CHECK_EQ (pf.data.bits, 16);
        CHECK (! pf.data.floating && ! pf.data.clmChunk && ! pf.data.leftOfStereo);
        CHECK (pf.data.samples == pw.data.samples);
    }

    // CONSTANT block (all zeros)
    const std::vector<int16_t> zeros (2048, 0);
    const auto flacConst = makeFlac16 (zeros, 1, 44100, 2048, 2);
    const WavetableParse pConst = parseWavetableWav (flacConst.data(), flacConst.size());
    CHECK (pConst.ok && pConst.data.frames == 1);
    for (float v : pConst.data.samples) CHECK_EQ (v, 0.0f);

    // 257 frames kept whole, 258 frames truncated to 257
    const auto flac257 = makeFlac16 (sineSamples16 (257, 2048), 1, 44100, 2048, 1);
    const WavetableParse p257 = parseWavetableWav (flac257.data(), flac257.size());
    CHECK (p257.ok && p257.data.frames == 257 && p257.data.sourceFrames == 257 && ! p257.data.truncated);

    const auto flac258 = makeFlac16 (sineSamples16 (258, 2048), 1, 44100, 2048, 1);
    const WavetableParse p258 = parseWavetableWav (flac258.data(), flac258.size());
    CHECK (p258.ok && p258.data.frames == 257 && p258.data.sourceFrames == 258 && p258.data.truncated);

    // Single cycle and stereo FLAC
    const auto flacSingle = makeFlac16 (sineSamples16 (1, 1024), 1, 44100, 1024, 1);
    const WavetableParse pSingle = parseWavetableWav (flacSingle.data(), flacSingle.size());
    CHECK (pSingle.ok && pSingle.data.singleCycle && pSingle.data.frames == 1 && pSingle.data.sourceFrameSamples == 1024);

    std::vector<int16_t> stereoPcm (2 * 2048 * 2);
    for (size_t i = 0; i < 2 * 2048; ++i)
    {
        stereoPcm[i * 2] = pcm[i];
        stereoPcm[i * 2 + 1] = static_cast<int16_t> (-pcm[i]);
    }
    const auto flacStereo = makeFlac16 (stereoPcm, 2, 44100, 2048, 1);
    const WavetableParse pStereo = parseWavetableWav (flacStereo.data(), flacStereo.size());
    CHECK (pStereo.ok && pStereo.data.leftOfStereo && pStereo.data.frames == 2);
    for (size_t i = 0; i < 2 * 2048; ++i) CHECK_EQ (pStereo.data.samples[i], pw.data.samples[i]);

    // Refusals: 3 channels, truncated FLAC, sample-length FLAC
    const auto flac3ch = makeFlac16 (std::vector<int16_t> (3 * 2048, 0), 3, 44100, 2048, 0);
    const WavetableParse r3 = parseWavetableWav (flac3ch.data(), flac3ch.size());
    CHECK (! r3.ok && r3.reason.find ("3 channels") != std::string::npos);

    std::vector<uint8_t> cutFlac (flacConst.begin(), flacConst.begin() + 45);
    CHECK (! parseWavetableWav (cutFlac.data(), cutFlac.size()).ok);

    const auto flacSample = makeFlac16 (std::vector<int16_t> (44100, 100), 1, 44100, 1024, 1);
    const WavetableParse rSample = parseWavetableWav (flacSample.data(), flacSample.size());
    CHECK (! rSample.ok && rSample.reason.find ("not a multiple of 2048") != std::string::npos);
}

TEST (wavetable_file_content_store_rebuilds_canonical_wav_from_flac)
{
    const auto wav = framesWav (4, 2048, Spec {});
    const auto flac = makeFlac16 (sineSamples16 (4, 2048), 1, 44100, 2048, 1);
    const std::string wavSha = Sha256::hashBufferHex (wav.data(), wav.size());

    // Canonical WAV rebuilt directly from FLAC must match committed WAV layout byte-for-byte
    std::vector<uint8_t> rebuilt;
    CHECK (flacToCanonicalWav (flac.data(), flac.size(), 65536, rebuilt));
    CHECK (rebuilt == wav);

    // MemoryContentStore: requesting .wav when only .flac exists
    MemoryContentStore mem;
    mem.add ("pack", "Analog/test.flac", flac);
    ContentFileRef ref;
    ref.pack = "pack";
    ref.file = "Analog/test.wav";
    ref.sha256 = wavSha;
    std::vector<uint8_t> out;
    CHECK (mem.readFile (ref, out));
    CHECK (out == wav);

    ContentFileRef badRef = ref;
    badRef.sha256 = std::string (64, '0');
    CHECK (! mem.readFile (badRef, out));

    // DirectoryContentStore: requesting .wav when only .flac exists on disk
    namespace fs = std::filesystem;
    const fs::path dir = sbtest::uniqueTempPath ("sb_test_flac_store");
    std::error_code ec;
    fs::remove_all (dir, ec);
    fs::create_directories (dir / "pack" / "Analog", ec);
    {
        std::ofstream f ((dir / "pack" / "Analog" / "test.flac").string(), std::ios::binary);
        f.write (reinterpret_cast<const char*> (flac.data()), static_cast<std::streamsize> (flac.size()));
    }
    DirectoryContentStore dstore (dir.string());
    out.clear();
    CHECK (dstore.readFile (ref, out));
    CHECK (out == wav);
    CHECK (! dstore.readFile (badRef, out));
    fs::remove_all (dir, ec);
}

TEST (wavetable_file_factory_pack_preset_refs_and_decode_timing)
{
    namespace fs = std::filesystem;
    const fs::path srcDir (SYNTHYBOY_TEST_SOURCE_DIR);
    const fs::path packDir = srcDir / "content" / "factory-wavetables";
    const fs::path manifestPath = packDir / "contentpack.json";
    std::ifstream mf (manifestPath.string(), std::ios::binary);
    CHECK (mf.good());
    const std::string mtext ((std::istreambuf_iterator<char> (mf)), std::istreambuf_iterator<char>());
    ContentPackInfo info;
    CHECK (parseContentPackManifest (mtext.data(), mtext.size(), info));
    // the manifest lists exactly the FLAC files of the pack directory (the count comes from the content: the pack is not a fixed number of files)
    size_t flacFilesOnDisk = 0;
    for (const auto& it : fs::recursive_directory_iterator (packDir))
        if (it.is_regular_file() && it.path().extension() == ".flac")
            ++flacFilesOnDisk;
    CHECK (flacFilesOnDisk > 0);
    CHECK_EQ (info.files.size(), flacFilesOnDisk);

    DirectoryContentStore store (SYNTHYBOY_TEST_CONTENT_STORE);
    double total256Us = 0.0, min256Us = 1e12, max256Us = 0.0;
    int count256 = 0;

    for (const auto& entry : info.files)
    {
        ContentFileRef flacRef;
        flacRef.pack = info.id;
        flacRef.file = entry.path;
        flacRef.sha256 = entry.sha256;

        std::vector<uint8_t> flacBytes;
        CHECK (store.readFileBounded (flacRef, flacBytes, kMaxWavetableFileBytes, nullptr));

        const auto t0 = std::chrono::steady_clock::now();
        const WavetableParse pf = parseWavetableWav (flacBytes.data(), flacBytes.size());
        const auto t1 = std::chrono::steady_clock::now();
        CHECK (pf.ok);
        // the pack is 256 frames since 6e51c8481 (the 56 recipes and the 14 new sweeps), the 16 legacy tables keep their own size; the limit is the engine's kMaxWavetableFileFrames
        CHECK (pf.data.frames >= 1 && pf.data.frames <= kMaxWavetableFileFrames);
        CHECK_EQ (pf.data.samples.size(), static_cast<size_t> (pf.data.frames) * 2048u);

        if (pf.data.frames == 256)
        {
            const double us = std::chrono::duration<double, std::micro> (t1 - t0).count();
            total256Us += us;
            min256Us = std::min (min256Us, us);
            max256Us = std::max (max256Us, us);
            ++count256;
        }

        // Requesting legacy .wav path via DirectoryContentStore rebuilds canonical WAV and matches FLAC decode bit-for-bit
        if (entry.path.size() > 5 && entry.path.compare (entry.path.size() - 5, 5, ".flac") == 0)
        {
            ContentFileRef wavRef;
            wavRef.pack = info.id;
            wavRef.file = entry.path.substr (0, entry.path.size() - 5) + ".wav";
            std::vector<uint8_t> wavBytes;
            CHECK (store.readFileBounded (wavRef, wavBytes, kMaxWavetableFileBytes, nullptr));
            const WavetableParse pw = parseWavetableWav (wavBytes.data(), wavBytes.size());
            CHECK (pw.ok);
            CHECK (pw.data.samples == pf.data.samples);
        }
    }
    CHECK (count256 > 0);

    // The FLAC decode time of the real 256-frame factory tables on this host (printed, not bounded: a bound needs a device measurement)
    std::printf ("  Mac FLAC decode time (256f, %d tables): avg %.1f us (%.2f ms), min %.1f us, max %.1f us\n",
                 count256, total256Us / count256, (total256Us / count256) / 1000.0, min256Us, max256Us);

    // Every wavetable reference in content/presets/*/*.sbpreset (.wav + WAV SHA-256) must resolve and match!
    int presetWtRefs = 0;
    for (const auto& it : fs::recursive_directory_iterator (srcDir / "content" / "presets"))
    {
        if (! it.is_regular_file() || it.path().extension() != ".sbpreset")
            continue;
        std::ifstream pf (it.path().string(), std::ios::binary);
        const std::string ptext ((std::istreambuf_iterator<char> (pf)), std::istreambuf_iterator<char>());
        PresetMeta meta;
        ParamValues vals = ParamValues::defaults();
        StateContent content;
        const LoadResult lr = loadPreset (ptext.data(), ptext.size(), meta, vals, content);
        CHECK (lr.status == LoadStatus::ok && lr.content == ContentStatus::ok);
        for (const auto& w : content.wavetables)
        {
            ++presetWtRefs;
            std::vector<uint8_t> resolved;
            CHECK (store.readFileBounded (w.ref, resolved, kMaxWavetableFileBytes, nullptr));
            const WavetableParse parsed = parseWavetableWav (resolved.data(), resolved.size());
            CHECK (parsed.ok);
            CHECK_EQ (parsed.data.frames, w.frames);
        }
    }
    CHECK (presetWtRefs >= 32);
    std::printf ("  Resolved %d preset wavetable refs (.wav + SHA-256) via FLAC -> canonical WAV\n", presetWtRefs);
}

TEST (flac_decoders_take_mutated_streams)
{
    // Byte-level mutations of valid streams (the frame headers and the residual take the hits): a decoder either refuses the stream or returns
    // whole frames within the frame limit; nothing reads or writes outside its buffers (this is what the sanitizer run checks).
    const size_t maxFrames = 16384;
    std::vector<std::vector<uint8_t>> seeds;
    for (int mode : { 0, 1, 2 })
        seeds.push_back (makeFlac16 (sineSamples16 (2, 2048), 1, 44100, 2048, mode));
    std::vector<int16_t> stereo (2 * 4096);
    for (size_t i = 0; i < stereo.size(); ++i)
        stereo[i] = static_cast<int16_t> ((i * 37u) % 2001u) - 1000;
    seeds.push_back (makeFlac16 (stereo, 2, 44100, 2048, 1));

    uint64_t s = 0xf1ac0001ull;
    auto next = [&s]() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return static_cast<uint32_t> (s >> 16); };
    int decoded = 0;
    for (int n = 0; n < 600; ++n)
    {
        std::vector<uint8_t> b = seeds[next() % seeds.size()];
        const int edits = n == 0 ? 0 : 1 + static_cast<int> (next() % 3);
        for (int e = 0; e < edits && ! b.empty(); ++e)
        {
            const size_t pos = next() % b.size();
            switch (next() % 3)
            {
                case 0: b[pos] = static_cast<uint8_t> (next()); break;
                case 1: b[pos] = static_cast<uint8_t> (b[pos] ^ (1u << (next() % 8))); break;
                default: b.resize (pos); break;
            }
        }
        FlacInfo info;
        std::vector<float> pcm;
        if (decodeFlacFloat (b.data(), b.size(), maxFrames, info, pcm))
        {
            ++decoded;
            CHECK (info.channels >= 1 && ! pcm.empty() && pcm.size() % static_cast<size_t> (info.channels) == 0);
            CHECK (pcm.size() / static_cast<size_t> (info.channels) <= maxFrames);
        }
        else
            CHECK (pcm.empty());
        std::vector<uint8_t> wav;
        if (flacToCanonicalWav (b.data(), b.size(), maxFrames, wav))
            CHECK (wav.size() > 44 && (wav.size() - 44) / 2 <= maxFrames);
        else
            CHECK (wav.empty());
    }
    CHECK (decoded > 20);
}
