// SynthyBoy - core tests: the number of factory presets, counted from the content (the one source: no test carries a literal count).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <filesystem>

namespace sbtest
{
/** The .sbpreset files below `presetsDir` (content/presets): the factory presets. */
inline size_t factoryPresetCount (const std::filesystem::path& presetsDir)
{
    size_t n = 0;
    std::error_code ec;
    for (const auto& e : std::filesystem::recursive_directory_iterator (presetsDir, ec))
        if (e.is_regular_file() && e.path().extension() == ".sbpreset")
            ++n;
    return n;
}

/** Every regular file of the pack directory except its manifest: what contentpack.json lists (the presets and the committed index.json). */
inline size_t factoryPackFileCount (const std::filesystem::path& presetsDir)
{
    size_t n = 0;
    std::error_code ec;
    for (const auto& e : std::filesystem::recursive_directory_iterator (presetsDir, ec))
        if (e.is_regular_file() && e.path().filename() != "contentpack.json")
            ++n;
    return n;
}
} // namespace sbtest
