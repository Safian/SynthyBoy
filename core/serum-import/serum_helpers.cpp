// SynthyBoy - Narrow helper utilities for the Serum 2 preset importer (JSON header parser, text sanitisation, WAV16 writer, built-in table matching).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "serum_helpers.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cmath>

#include "synthyboy/params.h"
#include "synthyboy/wavetable_file.h"
#include <cstring>

namespace serumhelpers
{

std::string cleanText (const std::string& in, size_t maxBytes, bool newlineToSpace, bool* cut)
{
    std::string out;
    out.reserve (std::min (in.size(), maxBytes) + 4);
    const auto* s = reinterpret_cast<const unsigned char*> (in.data());
    const size_t n = in.size();
    bool shortened = false;
    for (size_t i = 0; i < n;)
    {
        uint32_t cp;
        size_t len;
        const unsigned char c = s[i];
        if (c < 0x80)
        {
            cp = c;
            len = 1;
        }
        else
        {
            const int extra = (c >= 0xC2 && c <= 0xDF) ? 1 : ((c & 0xF0) == 0xE0 ? 2 : ((c >= 0xF0 && c <= 0xF4) ? 3 : -1));
            bool ok = extra > 0 && i + static_cast<size_t> (extra) < n;
            cp = extra == 1 ? (c & 0x1Fu) : (extra == 2 ? (c & 0x0Fu) : (c & 0x07u));
            if (ok)
                for (int k = 1; k <= extra; ++k)
                {
                    const unsigned char cc = s[i + static_cast<size_t> (k)];
                    if ((cc & 0xC0) != 0x80)
                    {
                        ok = false;
                        break;
                    }
                    cp = (cp << 6) | (cc & 0x3Fu);
                }
            if (ok && ((extra == 2 && (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF))) || (extra == 3 && (cp < 0x10000 || cp > 0x10FFFF))))
                ok = false; // overlong, surrogate, out of range
            if (ok)
                len = static_cast<size_t> (extra) + 1;
            else
            {
                cp = 0xFFFD;
                len = 1;
            }
        }
        i += len;
        if (cp < 0x20 || cp == 0x7F)
        {
            if (! newlineToSpace || (cp != '\n' && cp != '\r' && cp != '\t'))
                continue; // control characters are removed
            cp = ' ';
        }
        char enc[4];
        size_t el;
        if (cp < 0x80) { enc[0] = static_cast<char> (cp); el = 1; }
        else if (cp < 0x800) { enc[0] = static_cast<char> (0xC0 | (cp >> 6)); enc[1] = static_cast<char> (0x80 | (cp & 0x3F)); el = 2; }
        else if (cp < 0x10000) { enc[0] = static_cast<char> (0xE0 | (cp >> 12)); enc[1] = static_cast<char> (0x80 | ((cp >> 6) & 0x3F)); enc[2] = static_cast<char> (0x80 | (cp & 0x3F)); el = 3; }
        else { enc[0] = static_cast<char> (0xF0 | (cp >> 18)); enc[1] = static_cast<char> (0x80 | ((cp >> 12) & 0x3F)); enc[2] = static_cast<char> (0x80 | ((cp >> 6) & 0x3F)); enc[3] = static_cast<char> (0x80 | (cp & 0x3F)); el = 4; }
        if (out.size() + el > maxBytes)
        {
            shortened = true;
            break;
        }
        out.append (enc, el);
    }
    if (cut != nullptr)
        *cut = shortened;
    return out;
}

std::vector<uint8_t> createWav16 (const int16_t* left, const int16_t* right, size_t frames, uint32_t sampleRate, uint16_t channels)
{
    if (channels == 0) channels = 1;
    if (channels > 2) channels = 2;
    const uint32_t dataBytes = static_cast<uint32_t> (frames * channels * sizeof (int16_t));
    const uint32_t riffSize = 36u + dataBytes;
    const uint32_t byteRate = sampleRate * channels * 2u;
    const uint16_t blockAlign = static_cast<uint16_t> (channels * 2u);

    std::vector<uint8_t> out (44u + dataBytes);
    auto u16 = [&] (size_t off, uint16_t v)
    {
        out[off + 0] = static_cast<uint8_t> (v & 0xffu);
        out[off + 1] = static_cast<uint8_t> ((v >> 8) & 0xffu);
    };
    auto u32 = [&] (size_t off, uint32_t v)
    {
        out[off + 0] = static_cast<uint8_t> (v & 0xffu);
        out[off + 1] = static_cast<uint8_t> ((v >> 8) & 0xffu);
        out[off + 2] = static_cast<uint8_t> ((v >> 16) & 0xffu);
        out[off + 3] = static_cast<uint8_t> ((v >> 24) & 0xffu);
    };

    std::memcpy (out.data() + 0, "RIFF", 4);
    u32 (4, riffSize);
    std::memcpy (out.data() + 8, "WAVE", 4);
    std::memcpy (out.data() + 12, "fmt ", 4);
    u32 (16, 16u);
    u16 (20, 1u);
    u16 (22, channels);
    u32 (24, sampleRate);
    u32 (28, byteRate);
    u16 (32, blockAlign);
    u16 (34, 16u);
    std::memcpy (out.data() + 36, "data", 4);
    u32 (40, dataBytes);

    uint8_t* dst = out.data() + 44;
    for (size_t i = 0; i < frames; ++i)
    {
        const int16_t l = left ? left[i] : 0;
        dst[0] = static_cast<uint8_t> (l & 0xff);
        dst[1] = static_cast<uint8_t> ((l >> 8) & 0xff);
        dst += 2;
        if (channels == 2)
        {
            const int16_t r = right ? right[i] : l;
            dst[0] = static_cast<uint8_t> (r & 0xff);
            dst[1] = static_cast<uint8_t> ((r >> 8) & 0xff);
            dst += 2;
        }
    }
    return out;
}

int matchBuiltinSingleCycle (const float* frame, int numFrames)
{
    if (frame == nullptr || numFrames != 1) return -1;
    // Keep an authored waveform unless it is the engine's unit-amplitude, zero-phase sine.
    constexpr double kTau = 6.283185307179586;
    for (int i = 0; i < synthyboy::kWavetableFrameSamples; ++i)
    {
        const double sine = std::sin (kTau * i / synthyboy::kWavetableFrameSamples);
        if (! std::isfinite (frame[i]) || std::abs (frame[i] - sine) > 1.0 / 32767.0) return -1;
    }
    return synthyboy::kWavetableSine;
}

namespace json
{

int Doc::find (int objIdx, const char* key) const
{
    if (objIdx < 0 || static_cast<size_t> (objIdx) >= nodes.size() || ! key) return -1;
    const Node& obj = nodes[static_cast<size_t> (objIdx)];
    if (obj.type != Type::object) return -1;
    const size_t keyLen = std::strlen (key);
    for (int c = obj.first; c >= 0; c = nodes[static_cast<size_t> (c)].next)
    {
        const Node& child = nodes[static_cast<size_t> (c)];
        if (child.key.length == keyLen && child.key.offset + keyLen <= textBuf.size()
            && std::memcmp (textBuf.data() + child.key.offset, key, keyLen) == 0)
            return c;
    }
    return -1;
}

namespace
{
struct Parser
{
    const char* p = nullptr;
    const char* end = nullptr;
    int maxDepth = 6;
    Doc* doc = nullptr;

    void skipWs()
    {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    }

    bool parseString (StrSlice& out)
    {
        if (p >= end || *p != '"') return false;
        ++p;
        const uint32_t start = static_cast<uint32_t> (doc->textBuf.size());
        while (p < end)
        {
            const char c = *p++;
            if (c == '"')
            {
                out.offset = start;
                out.length = static_cast<uint32_t> (doc->textBuf.size() - start);
                return true;
            }
            if (c == '\\')
            {
                if (p >= end) return false;
                const char e = *p++;
                switch (e)
                {
                    case '"': doc->textBuf.push_back ('"'); break;
                    case '\\': doc->textBuf.push_back ('\\'); break;
                    case '/': doc->textBuf.push_back ('/'); break;
                    case 'b': doc->textBuf.push_back ('\b'); break;
                    case 'f': doc->textBuf.push_back ('\f'); break;
                    case 'n': doc->textBuf.push_back ('\n'); break;
                    case 'r': doc->textBuf.push_back ('\r'); break;
                    case 't': doc->textBuf.push_back ('\t'); break;
                    case 'u':
                        if (end - p < 4) return false;
                        p += 4;
                        doc->textBuf.push_back ('?');
                        break;
                    default: return false;
                }
            }
            else
            {
                doc->textBuf.push_back (c);
            }
        }
        return false;
    }

    int parseValue (int depth, StrSlice key = {})
    {
        if (depth > maxDepth) return -1;
        skipWs();
        if (p >= end) return -1;
        const int idx = static_cast<int> (doc->nodes.size());
        doc->nodes.emplace_back();
        doc->nodes[static_cast<size_t> (idx)].key = key;

        const char c = *p;
        if (c == '{')
        {
            doc->nodes[static_cast<size_t> (idx)].type = Type::object;
            ++p;
            skipWs();
            if (p < end && *p == '}') { ++p; return idx; }
            int prev = -1;
            while (p < end)
            {
                skipWs();
                StrSlice k;
                if (! parseString (k)) return -1;
                skipWs();
                if (p >= end || *p != ':') return -1;
                ++p;
                const int child = parseValue (depth + 1, k);
                if (child < 0) return -1;
                if (prev < 0) doc->nodes[static_cast<size_t> (idx)].first = child;
                else doc->nodes[static_cast<size_t> (prev)].next = child;
                prev = child;
                skipWs();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == '}') { ++p; return idx; }
                return -1;
            }
            return -1;
        }
        if (c == '[')
        {
            doc->nodes[static_cast<size_t> (idx)].type = Type::array;
            ++p;
            skipWs();
            if (p < end && *p == ']') { ++p; return idx; }
            int prev = -1;
            while (p < end)
            {
                const int child = parseValue (depth + 1);
                if (child < 0) return -1;
                if (prev < 0) doc->nodes[static_cast<size_t> (idx)].first = child;
                else doc->nodes[static_cast<size_t> (prev)].next = child;
                prev = child;
                skipWs();
                if (p < end && *p == ',') { ++p; continue; }
                if (p < end && *p == ']') { ++p; return idx; }
                return -1;
            }
            return -1;
        }
        if (c == '"')
        {
            doc->nodes[static_cast<size_t> (idx)].type = Type::string;
            if (! parseString (doc->nodes[static_cast<size_t> (idx)].str)) return -1;
            return idx;
        }
        if (c == 't' && end - p >= 4 && std::memcmp (p, "true", 4) == 0)
        {
            doc->nodes[static_cast<size_t> (idx)].type = Type::boolean;
            doc->nodes[static_cast<size_t> (idx)].boolean = true;
            p += 4;
            return idx;
        }
        if (c == 'f' && end - p >= 5 && std::memcmp (p, "false", 5) == 0)
        {
            doc->nodes[static_cast<size_t> (idx)].type = Type::boolean;
            doc->nodes[static_cast<size_t> (idx)].boolean = false;
            p += 5;
            return idx;
        }
        if (c == 'n' && end - p >= 4 && std::memcmp (p, "null", 4) == 0)
        {
            doc->nodes[static_cast<size_t> (idx)].type = Type::null;
            p += 4;
            return idx;
        }
        if (c == '-' || (c >= '0' && c <= '9'))
        {
            char* numEnd = nullptr;
            const std::string tmp (p, static_cast<size_t> (std::min<ptrdiff_t> (end - p, 64)));
            const double val = std::strtod (tmp.c_str(), &numEnd);
            if (numEnd == tmp.c_str()) return -1;
            p += (numEnd - tmp.c_str());
            doc->nodes[static_cast<size_t> (idx)].type = Type::number;
            doc->nodes[static_cast<size_t> (idx)].number = val;
            return idx;
        }
        return -1;
    }
};
} // namespace

Status parse (const char* data, size_t size, int maxDepth, size_t maxBytes, Doc& out)
{
    out = Doc {};
    if (! data || size == 0 || size > maxBytes) return Status::error;
    Parser parser;
    parser.p = data;
    parser.end = data + size;
    parser.maxDepth = maxDepth;
    parser.doc = &out;
    if (parser.parseValue (0) < 0)
    {
        out = Doc {};
        return Status::error;
    }
    return Status::ok;
}

} // namespace json

} // namespace serumhelpers
