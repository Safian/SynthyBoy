// SynthyBoy - benchmark: the time parseWavetableWav () takes for a 32 bit float file of FRAMES saw cycles of 2048, 1024, 4096 and 8192 samples (2048 is copied, the others
// are resampled by their harmonics). One line per length: "IMPORT <samples> x <frames>: median <ms> ms, min <ms>, max <ms>".
// Usage: synthyboy_import_bench [FRAMES] [REPEATS]      (default 257 5)
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "synthyboy/wavetable_file.h"

namespace
{
std::string sawFile (int cycle, int frames)
{
    std::string f;
    const auto u32 = [&f] (uint32_t v) { for (int i = 0; i < 4; ++i) f.push_back (static_cast<char> (v >> (8 * i))); };
    const auto u16 = [&f] (uint32_t v) { for (int i = 0; i < 2; ++i) f.push_back (static_cast<char> (v >> (8 * i))); };
    char clm[49];
    std::snprintf (clm, sizeof clm, "<!>%-4d 00000000 wavetable                      ", cycle);
    const uint32_t bytes = static_cast<uint32_t> (cycle) * static_cast<uint32_t> (frames) * 4u;
    f += "RIFF"; u32 (4 + 24 + 56 + 8 + bytes); f += "WAVE";
    f += "fmt "; u32 (16); u16 (3); u16 (1); u32 (44100); u32 (44100 * 4); u16 (4); u16 (32);
    f += "clm "; u32 (48); f.append (clm, 48);
    f += "data"; u32 (bytes);
    for (int k = 0; k < frames; ++k)
        for (int i = 0; i < cycle; ++i)
        {
            const float v = 1.0f - 2.0f * static_cast<float> (i) / static_cast<float> (cycle);
            uint32_t bits;
            std::memcpy (&bits, &v, 4);
            u32 (bits);
        }
    return f;
}
} // namespace

int main (int argc, char** argv)
{
    const int frames = argc > 1 ? std::atoi (argv[1]) : 257, repeats = argc > 2 ? std::atoi (argv[2]) : 5;
    if (frames < 1 || frames > 257 || repeats < 1)
    {
        std::fprintf (stderr, "usage: synthyboy_import_bench [FRAMES 1 .. 257] [REPEATS]\n");
        return 1;
    }
    for (const int cycle : { 2048, 1024, 4096, 8192 })
    {
        const std::string file = sawFile (cycle, frames);
        std::vector<double> ms;
        for (int r = 0; r < repeats; ++r)
        {
            const auto t0 = std::chrono::steady_clock::now();
            const auto parsed = synthyboy::parseWavetableWav (file.data(), file.size());
            ms.push_back (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
            if (! parsed.ok || parsed.data.frames != frames || parsed.data.sourceFrameSamples != cycle)
            {
                std::printf ("IMPORT %d: %s, %d frames of %d\n", cycle, parsed.reason.c_str(), parsed.data.frames, parsed.data.sourceFrameSamples);
                return 1;
            }
        }
        std::sort (ms.begin(), ms.end());
        std::printf ("IMPORT %d x %d: median %.1f ms, min %.1f, max %.1f\n", cycle, frames, ms[ms.size() / 2], ms.front(), ms.back());
    }
    return 0;
}
