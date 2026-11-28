// SynthyBoy - core: shared RFC 9639 FLAC decoder.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Decodes FLAC after RFC 9639: STREAMINFO, constant / verbatim / fixed / LPC subframes, Rice residuals,
// the three stereo decorrelation modes, wasted bits. CRCs are skipped (frames are decoded directly).
#include "synthyboy/flac_decode.h"

#include <cmath>
#include <cstring>

namespace synthyboy
{
namespace
{
struct Bits
{
    const uint8_t* p;
    size_t n;
    size_t pos = 0; // bit position
    bool bad = false;
    Bits (const uint8_t* d, size_t size) noexcept : p (d), n (size) {}
    uint32_t bit() noexcept
    {
        if ((pos >> 3) >= n) { bad = true; return 0; }
        const uint32_t v = (p[pos >> 3] >> (7 - (pos & 7))) & 1u;
        ++pos;
        return v;
    }
    uint64_t bits (int count) noexcept
    {
        uint64_t v = 0;
        for (int i = 0; i < count; ++i) v = (v << 1) | bit();
        return v;
    }
    int64_t sbits (int count) noexcept
    {
        if (count == 0) return 0;
        const uint64_t v = bits (count);
        const uint64_t sign = 1ull << (count - 1);
        return static_cast<int64_t> (v ^ sign) - static_cast<int64_t> (sign);
    }
    void align() noexcept { pos = (pos + 7) & ~size_t { 7 }; }
    uint32_t unary() noexcept // zeros before the first one
    {
        uint32_t q = 0;
        while (! bad && bit() == 0) { if (++q > (1u << 24)) { bad = true; break; } }
        return q;
    }
};

bool readResidual (Bits& br, int blockSize, int order, std::vector<int64_t>& res)
{
    const int method = static_cast<int> (br.bits (2));
    if (method > 1) return false;
    const int partOrder = static_cast<int> (br.bits (4));
    const int partitions = 1 << partOrder;
    if ((blockSize >> partOrder) < order || (blockSize & (partitions - 1)) != 0) return false;
    res.assign (static_cast<size_t> (blockSize - order), 0);
    size_t at = 0;
    for (int part = 0; part < partitions; ++part)
    {
        const int param = static_cast<int> (br.bits (method == 0 ? 4 : 5));
        const int escape = method == 0 ? 15 : 31;
        const int count = (blockSize >> partOrder) - (part == 0 ? order : 0);
        if (count < 0) return false;
        if (param == escape)
        {
            const int raw = static_cast<int> (br.bits (5));
            for (int i = 0; i < count; ++i) res[at++] = br.sbits (raw);
        }
        else
            for (int i = 0; i < count; ++i)
            {
                const uint64_t q = br.unary();
                const uint64_t v = (q << param) | br.bits (param);
                res[at++] = static_cast<int64_t> (v >> 1) ^ -static_cast<int64_t> (v & 1);
            }
        if (br.bad) return false;
    }
    return true;
}

bool readSubframe (Bits& br, int blockSize, int bps, std::vector<int64_t>& out)
{
    if (br.bit() != 0) return false;
    const int type = static_cast<int> (br.bits (6));
    int wasted = 0;
    if (br.bit()) { wasted = 1; while (br.bit() == 0 && ! br.bad) ++wasted; if (wasted > 32) return false; }
    const int sb = bps - wasted;
    if (sb <= 0 || sb > 33) return false;
    out.assign (static_cast<size_t> (blockSize), 0);
    if (type == 0)
    {
        const int64_t v = br.sbits (sb);
        for (auto& x : out) x = v;
    }
    else if (type == 1)
        for (auto& x : out) x = br.sbits (sb);
    else if (type >= 8 && type <= 12)
    {
        const int order = type - 8;
        if (order > blockSize) return false;
        for (int i = 0; i < order; ++i) out[static_cast<size_t> (i)] = br.sbits (sb);
        std::vector<int64_t> res;
        if (! readResidual (br, blockSize, order, res)) return false;
        for (int i = order; i < blockSize; ++i)
        {
            int64_t pred = 0;
            const size_t s = static_cast<size_t> (i);
            switch (order)
            {
                case 0: pred = 0; break;
                case 1: pred = out[s - 1]; break;
                case 2: pred = 2 * out[s - 1] - out[s - 2]; break;
                case 3: pred = 3 * out[s - 1] - 3 * out[s - 2] + out[s - 3]; break;
                default: pred = 4 * out[s - 1] - 6 * out[s - 2] + 4 * out[s - 3] - out[s - 4]; break;
            }
            out[s] = pred + res[static_cast<size_t> (i - order)];
        }
    }
    else if (type >= 32)
    {
        const int order = type - 31;
        if (order > blockSize) return false;
        for (int i = 0; i < order; ++i) out[static_cast<size_t> (i)] = br.sbits (sb);
        const int precision = static_cast<int> (br.bits (4)) + 1;
        if (precision == 16) return false;
        const int shift = static_cast<int> (br.sbits (5));
        if (shift < 0) return false;
        int64_t coef[32];
        for (int i = 0; i < order; ++i) coef[i] = br.sbits (precision);
        std::vector<int64_t> res;
        if (! readResidual (br, blockSize, order, res)) return false;
        for (int i = order; i < blockSize; ++i)
        {
            int64_t sum = 0;
            for (int j = 0; j < order; ++j) sum += coef[j] * out[static_cast<size_t> (i - 1 - j)];
            out[static_cast<size_t> (i)] = (sum >> shift) + res[static_cast<size_t> (i - order)];
        }
    }
    else
        return false;
    if (wasted)
        for (auto& x : out) x = static_cast<int64_t> (static_cast<uint64_t> (x) << wasted);
    return ! br.bad;
}
} // namespace

bool decodeFlacPcm (const uint8_t* d, size_t size, size_t maxFrames, FlacInfo& info, std::vector<int64_t>& interleaved) noexcept
{
    try
    {
        info = FlacInfo {};
        interleaved.clear();
        if (d == nullptr || size < 42 || std::memcmp (d, "fLaC", 4) != 0) return false;
        size_t pos = 4;
        int infoRate = 0, infoCh = 0, infoBps = 0;
        uint64_t infoTotalSamples = 0;
        bool last = false;
        while (! last)
        {
            if (size - pos < 4) return false;
            last = (d[pos] & 0x80) != 0;
            const int type = d[pos] & 0x7F;
            const size_t len = (static_cast<size_t> (d[pos + 1]) << 16) | (static_cast<size_t> (d[pos + 2]) << 8) | d[pos + 3];
            pos += 4;
            if (size - pos < len) return false;
            if (type == 0 && len >= 18)
            {
                const uint8_t* s = d + pos;
                infoRate = (s[10] << 12) | (s[11] << 4) | (s[12] >> 4);
                infoCh = ((s[12] >> 1) & 7) + 1;
                infoBps = (((s[12] & 1) << 4) | (s[13] >> 4)) + 1;
                infoTotalSamples = (static_cast<uint64_t> (s[13] & 0x0F) << 32)
                                 | (static_cast<uint64_t> (s[14]) << 24)
                                 | (static_cast<uint64_t> (s[15]) << 16)
                                 | (static_cast<uint64_t> (s[16]) << 8)
                                 | static_cast<uint64_t> (s[17]);
            }
            pos += len;
        }
        if (infoRate <= 0 || infoCh <= 0 || infoCh > 8 || infoBps < 4 || infoBps > 32) return false;
        if (infoTotalSamples > 0 && infoTotalSamples > maxFrames) return false;
        info.sampleRate = infoRate;
        info.channels = infoCh;
        info.bitsPerSample = infoBps;
        if (infoTotalSamples > 0)
            interleaved.reserve (static_cast<size_t> (infoTotalSamples) * static_cast<size_t> (infoCh));
        std::vector<std::vector<int64_t>> ch (static_cast<size_t> (infoCh));
        size_t frames = 0;
        while (pos < size)
        {
            if (size - pos < 7) return false;
            Bits br (d + pos, size - pos);
            if (br.bits (14) != 0x3FFE) return false;
            br.bit();
            br.bit();
            const int bsCode = static_cast<int> (br.bits (4)), rateCode = static_cast<int> (br.bits (4));
            const int chCode = static_cast<int> (br.bits (4)), sizeCode = static_cast<int> (br.bits (3));
            br.bit();
            if (rateCode == 15) return false;
            const uint32_t first = static_cast<uint32_t> (br.bits (8));
            const int extra = first < 0x80 ? 0 : first < 0xC0 ? -1 : first < 0xE0 ? 1 : first < 0xF0 ? 2 : first < 0xF8 ? 3 : first < 0xFC ? 4 : first < 0xFE ? 5 : 6;
            if (extra < 0) return false;
            for (int i = 0; i < extra; ++i) br.bits (8);
            int blockSize = bsCode == 1 ? 192 : (bsCode >= 2 && bsCode <= 5) ? 576 << (bsCode - 2) : (bsCode >= 8) ? 256 << (bsCode - 8) : 0;
            if (bsCode == 6) blockSize = static_cast<int> (br.bits (8)) + 1;
            else if (bsCode == 7) blockSize = static_cast<int> (br.bits (16)) + 1;
            if (rateCode == 12) br.bits (8);
            else if (rateCode == 13 || rateCode == 14) br.bits (16);
            br.bits (8); // CRC-8
            if (blockSize <= 0 || br.bad) return false;
            int bps = infoBps;
            switch (sizeCode) { case 1: bps = 8; break; case 2: bps = 12; break; case 4: bps = 16; break; case 5: bps = 20; break; case 6: bps = 24; break; case 7: bps = 32; break; default: break; }
            const int nch = chCode < 8 ? chCode + 1 : 2;
            if (chCode > 10 || nch != infoCh) return false;
            if (frames + static_cast<size_t> (blockSize) > maxFrames) return false;
            for (int c = 0; c < nch; ++c)
            {
                int sb = bps;
                if ((chCode == 8 && c == 1) || (chCode == 9 && c == 0) || (chCode == 10 && c == 1)) sb = bps + 1;
                if (! readSubframe (br, blockSize, sb, ch[static_cast<size_t> (c)])) return false;
            }
            br.align();
            br.bits (16); // CRC-16
            if (br.bad) return false;
            if (chCode == 8) for (int i = 0; i < blockSize; ++i) ch[1][static_cast<size_t> (i)] = ch[0][static_cast<size_t> (i)] - ch[1][static_cast<size_t> (i)];
            else if (chCode == 9) for (int i = 0; i < blockSize; ++i) ch[0][static_cast<size_t> (i)] += ch[1][static_cast<size_t> (i)];
            else if (chCode == 10)
                for (int i = 0; i < blockSize; ++i)
                {
                    const size_t s = static_cast<size_t> (i);
                    int64_t mid = ch[0][s], side = ch[1][s];
                    mid = static_cast<int64_t> (static_cast<uint64_t> (mid) << 1) | (side & 1);
                    ch[0][s] = (mid + side) >> 1;
                    ch[1][s] = (mid - side) >> 1;
                }
            const size_t base = interleaved.size();
            interleaved.resize (base + static_cast<size_t> (blockSize) * static_cast<size_t> (nch));
            for (int i = 0; i < blockSize; ++i)
                for (int c = 0; c < nch; ++c)
                    interleaved[base + static_cast<size_t> (i) * static_cast<size_t> (nch) + static_cast<size_t> (c)] =
                        ch[static_cast<size_t> (c)][static_cast<size_t> (i)];
            frames += static_cast<size_t> (blockSize);
            pos += br.pos >> 3;
        }
        if (frames == 0 || (infoTotalSamples > 0 && frames != infoTotalSamples))
        {
            interleaved.clear();
            return false;
        }
        return true;
    }
    catch (...)
    {
        info = FlacInfo {};
        interleaved.clear();
        return false;
    }
}

bool decodeFlacFloat (const uint8_t* data, size_t size, size_t maxFrames, FlacInfo& info, std::vector<float>& interleaved) noexcept
{
    try
    {
        interleaved.clear();
        std::vector<int64_t> pcm;
        if (! decodeFlacPcm (data, size, maxFrames, info, pcm))
            return false;
        const double scale = 1.0 / std::ldexp (1.0, info.bitsPerSample - 1);
        interleaved.resize (pcm.size());
        for (size_t i = 0; i < pcm.size(); ++i)
            interleaved[i] = static_cast<float> (static_cast<double> (pcm[i]) * scale);
        return true;
    }
    catch (...)
    {
        info = FlacInfo {};
        interleaved.clear();
        return false;
    }
}

bool flacToCanonicalWav (const uint8_t* data, size_t size, size_t maxFrames, std::vector<uint8_t>& wavOut) noexcept
{
    try
    {
        wavOut.clear();
        FlacInfo info;
        std::vector<int64_t> pcm;
        if (! decodeFlacPcm (data, size, maxFrames, info, pcm))
            return false;
        if (info.channels != 1 || info.bitsPerSample != 16 || info.sampleRate <= 0 || pcm.empty())
            return false;
        const size_t dataBytes = pcm.size() * 2u;
        if (dataBytes > 0xFFFFFF00u - 44u)
            return false;
        const uint32_t dataSize = static_cast<uint32_t> (dataBytes);
        const uint32_t riffSize = 36u + dataSize;
        const uint32_t sr = static_cast<uint32_t> (info.sampleRate);
        const uint32_t byteRate = sr * 2u;

        wavOut.resize (44u + dataBytes);
        uint8_t* w = wavOut.data();
        auto put16 = [] (uint8_t* dst, uint16_t v) noexcept { dst[0] = static_cast<uint8_t> (v); dst[1] = static_cast<uint8_t> (v >> 8); };
        auto put32 = [] (uint8_t* dst, uint32_t v) noexcept
        {
            dst[0] = static_cast<uint8_t> (v);
            dst[1] = static_cast<uint8_t> (v >> 8);
            dst[2] = static_cast<uint8_t> (v >> 16);
            dst[3] = static_cast<uint8_t> (v >> 24);
        };
        std::memcpy (w, "RIFF", 4);
        put32 (w + 4, riffSize);
        std::memcpy (w + 8, "WAVEfmt ", 8);
        put32 (w + 16, 16u);
        put16 (w + 20, 1u);   // PCM
        put16 (w + 22, 1u);   // mono
        put32 (w + 24, sr);
        put32 (w + 28, byteRate);
        put16 (w + 32, 2u);   // block align
        put16 (w + 34, 16u);  // bits per sample
        std::memcpy (w + 36, "data", 4);
        put32 (w + 40, dataSize);
        uint8_t* dst = w + 44;
        for (size_t i = 0; i < pcm.size(); ++i)
        {
            const uint16_t u = static_cast<uint16_t> (static_cast<int16_t> (pcm[i]));
            dst[i * 2] = static_cast<uint8_t> (u);
            dst[i * 2 + 1] = static_cast<uint8_t> (u >> 8);
        }
        return true;
    }
    catch (...)
    {
        wavOut.clear();
        return false;
    }
}
} // namespace synthyboy
