// SynthyBoy - Narrow helper utilities for the Serum 2 preset importer (JSON header parser, text sanitisation, WAV16 writer, built-in table matching).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace serumhelpers
{

std::string cleanText (const std::string& s, size_t maxLen, bool singleLine, bool* cut = nullptr);

std::vector<uint8_t> createWav16 (const int16_t* left, const int16_t* right, size_t frames, uint32_t sampleRate, uint16_t channels);

int matchBuiltinSingleCycle (const float* frames, int numFrames);

namespace json
{
enum class Status { ok, error };
enum class Type { null, boolean, number, string, array, object };

struct StrSlice
{
    uint32_t offset = 0;
    uint32_t length = 0;
};

struct Node
{
    Type type = Type::null;
    StrSlice key;
    StrSlice str;
    double number = 0.0;
    bool boolean = false;
    int first = -1;
    int next = -1;
};

struct Doc
{
    std::vector<Node> nodes;
    std::string textBuf;

    const Node& root() const { return nodes[0]; }
    std::string text (const StrSlice& s) const
    {
        if (s.offset + s.length > textBuf.size()) return {};
        return textBuf.substr (s.offset, s.length);
    }
    int find (int objIdx, const char* key) const;
};

Status parse (const char* data, size_t size, int maxDepth, size_t maxBytes, Doc& out);
} // namespace json

} // namespace serumhelpers
