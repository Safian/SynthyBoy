// SynthyBoy - shared relative path validation for content state, stores, user content and catalogues.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string>

#include "synthyboy/content_state.h"

namespace synthyboy
{
/** Plain content string: at most `maxBytes` bytes and no ASCII control characters (including NUL). */
inline bool isPlainContentString (const std::string& s, size_t maxBytes = kMaxContentStringBytes) noexcept
{
    if (s.size() > maxBytes)
        return false;
    for (const char c : s)
        if (static_cast<unsigned char> (c) < 0x20)
            return false;
    return true;
}

/** Relative content path: plain string within `kMaxContentStringBytes`, no leading `/`, no `\`, no `:`, no `..` segment.
    Empty strings are accepted only when `allowEmpty` is true. Allocation-free and noexcept. */
inline bool isSafeRelativePath (const std::string& s, bool allowEmpty = false) noexcept
{
    if (! isPlainContentString (s, kMaxContentStringBytes))
        return false;
    if (s.empty())
        return allowEmpty;
    if (s[0] == '/' || s.find ('\\') != std::string::npos || s.find (':') != std::string::npos)
        return false;
    size_t pos = 0;
    while (pos <= s.size())
    {
        const size_t next = s.find ('/', pos);
        const size_t len = (next == std::string::npos) ? (s.size() - pos) : (next - pos);
        if (len == 2 && s[pos] == '.' && s[pos + 1] == '.')
            return false;
        if (next == std::string::npos)
            break;
        pos = next + 1;
    }
    return true;
}
} // namespace synthyboy
