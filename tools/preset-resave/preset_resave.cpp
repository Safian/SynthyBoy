// SynthyBoy - preset-resave: rewrites every .sbpreset below a directory through the core's own writer (loadPreset, then savePreset), so a change of the
// state text format reaches the committed presets without a hand edit (the shell's top-level "tierTrimDb" is carried over); --measure prints the bytes and the parse time of the presets instead.
// Usage: synthyboy_preset_resave <dir> [<dir> ...]            rewrite the files that change; one summary line
//        synthyboy_preset_resave --measure [--reps N] <dir>...  bytes (total, mean) and loadPreset time per preset, nothing written
// After a rewrite: python3 scripts/build-preset-index.py and python3 tools/contentpack/contentpack.py manifest --dir content/presets.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "synthyboy/preset.h"
#include "../../shell-mpc/output_stage.h"

namespace fs = std::filesystem;
using namespace synthyboy;

namespace
{
std::string readFile (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
}

std::vector<fs::path> presetsBelow (const std::vector<std::string>& dirs)
{
    std::vector<fs::path> files;
    for (const auto& d : dirs)
        for (const auto& e : fs::recursive_directory_iterator (d))
            if (e.is_regular_file() && e.path().extension() == ".sbpreset")
                files.push_back (e.path());
    std::sort (files.begin(), files.end());
    return files;
}
} // namespace

int main (int argc, char** argv)
{
    bool measure = false;
    int reps = 20;
    std::vector<std::string> dirs;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp (argv[i], "--measure") == 0)
            measure = true;
        else if (std::strcmp (argv[i], "--reps") == 0 && i + 1 < argc)
            reps = std::max (1, std::atoi (argv[++i]));
        else if (std::strcmp (argv[i], "--help") == 0 || std::strcmp (argv[i], "-h") == 0)
        {
            std::printf ("usage: synthyboy_preset_resave [--measure [--reps N]] <dir> [<dir> ...]\n");
            return 0;
        }
        else
            dirs.emplace_back (argv[i]);
    }
    if (dirs.empty())
    {
        std::fprintf (stderr, "usage: synthyboy_preset_resave [--measure [--reps N]] <dir> [<dir> ...]\n");
        return 2;
    }

    const auto files = presetsBelow (dirs);
    size_t total = 0, changed = 0;
    double parseSeconds = 0.0;
    for (const auto& path : files)
    {
        const std::string text = readFile (path);
        total += text.size();

        PresetMeta meta;
        ParamValues values = ParamValues::defaults();
        StateContent content;
        const LoadResult r = loadPreset (text.data(), text.size(), meta, values, content);
        if (r.status != LoadStatus::ok)
        {
            std::fprintf (stderr, "%s: does not load\n", path.string().c_str());
            return 1;
        }

        if (measure)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int k = 0; k < reps; ++k)
            {
                PresetMeta m;
                ParamValues v = ParamValues::defaults();
                StateContent c;
                loadPreset (text.data(), text.size(), m, v, c);
            }
            parseSeconds += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / reps;
            continue;
        }

        // the shell reads the top-level "tierTrimDb" (shell-mpc/output_stage.h); the core writer does not know it, so it is carried over
        float trimDb = 0.0f;
        synthyboy_mpc::tierTrimDbFromPreset (text.data(), text.size(), trimDb);
        const std::string out = synthyboy_mpc::presetTextWithTierTrimDb (savePreset (meta, values, content, true), trimDb);
        if (out != text)
        {
            std::ofstream f (path, std::ios::binary | std::ios::trunc);
            f.write (out.data(), static_cast<std::streamsize> (out.size()));
            if (! f)
            {
                std::fprintf (stderr, "%s: write failed\n", path.string().c_str());
                return 1;
            }
            ++changed;
        }
    }

    if (measure)
        std::printf ("%zu presets, %zu bytes total, %.0f bytes mean, parse %.1f us mean per preset (%d reps)\n", files.size(), total,
                     files.empty() ? 0.0 : static_cast<double> (total) / static_cast<double> (files.size()),
                     files.empty() ? 0.0 : parseSeconds / static_cast<double> (files.size()) * 1.0e6, reps);
    else
        std::printf ("%zu presets, %zu rewritten\n", files.size(), changed);
    return 0;
}
