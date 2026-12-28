// SynthyBoy - the names of the oscillators in shown text: the parameter table counts them ("Osc 1 Level", "FM from Osc 2"), the tabs and the lists letter them ("Osc A").
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "synthyboy/compressor_law.h"
#include "synthyboy/params.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace synthyboy_mpc { namespace ui {

/** Where the digit of "Osc N" (N = 1 .. 4, a whole word) stands in `text`; nullptr: nowhere. */
inline const char* oscDigit (const char* text) noexcept
{
    for (const char* at = text; at != nullptr && (at = std::strstr (at, "Osc ")) != nullptr; at += 4)
        if ((at == text || at[-1] == ' ') && at[4] >= '1' && at[4] <= '4' && (at[5] == '\0' || at[5] == ' '))
            return at + 4;
    return nullptr;
}

/** A name or a choice of the parameter table as the screen writes it: "Osc 1 Tune" is "Osc A Tune". Every other text is returned as it is. The lettered copies are made once, at the first call. */
inline const char* shownOscName (const char* engineName) noexcept
{
    using Entry = std::pair<const char*, std::string>;
    static const std::vector<Entry> names = []
    {
        std::vector<Entry> all;
        const auto add = [&all] (const char* text)
        {
            if (const char* digit = oscDigit (text))
            {
                all.emplace_back (text, text);
                all.back().second[static_cast<size_t> (digit - text)] = static_cast<char> ('A' + (*digit - '1'));
            }
        };
        for (size_t i = 0; i < synthyboy::kParamCount; ++i)
        {
            const auto& info = synthyboy::paramTable()[i];
            add (info.name);
            for (int c = 0; info.choices != nullptr && c < info.numChoices; ++c)
                add (info.choices[c]);
        }
        std::sort (all.begin(), all.end(), [] (const Entry& a, const Entry& b) { return a.first < b.first; });
        all.erase (std::unique (all.begin(), all.end(), [] (const Entry& a, const Entry& b) { return a.first == b.first; }), all.end());
        all.shrink_to_fit();
        return all;
    }();
    if (oscDigit (engineName) == nullptr)
        return engineName;
    const auto at = std::lower_bound (names.begin(), names.end(), engineName, [] (const Entry& a, const char* key) { return a.first < key; });
    return at != names.end() && at->first == engineName ? at->second.c_str() : engineName;
}

/** The top of the compressor's RATIO is a limiter. */
inline bool isLimitRatio (const char* key, float plain) noexcept
{
    return plain >= synthyboy::kCompressorLimitRatio * 0.9999f && std::strcmp (key, "compressor.ratio") == 0;
}

/** The engine's text of a value; a choice that names an oscillator ("FM from Osc 2") is lettered like every shown name. */
inline size_t shownValueText (const synthyboy::ParamInfo& info, float plain, char* out, size_t cap) noexcept
{
    if (isLimitRatio (info.key, plain))
        return static_cast<size_t> (std::snprintf (out, cap, "Limit"));
    const size_t length = synthyboy::valueToText (info, plain, out, cap);
    if (const char* digit = out != nullptr && cap > 0 ? oscDigit (out) : nullptr)
        out[digit - out] = static_cast<char> ('A' + (*digit - '1'));
    return length;
}

/** Whether the value is a key of the keyboard: it is shown as a note name ("C3"), not as a number. */
inline bool isKeyNumber (const char* key) noexcept
{
    const auto endsWith = [length = std::strlen (key), key] (const char* tail) { const size_t n = std::strlen (tail); return length >= n && std::strcmp (key + length - n, tail) == 0; };
    return endsWith (".key_low") || endsWith (".key_high") || endsWith (".fold_key") || endsWith (".sample.root") || endsWith (".sample.slice_root");
}

}} // namespace synthyboy_mpc::ui
