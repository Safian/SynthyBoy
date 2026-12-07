// SynthyBoy - preset-level: measures the single-note peak of every preset on both device profiles with the code of the level test (preset_level.h) and, with --apply, sets the
// level fields so both peaks sit at the target: "master.volume" of the state (the level of the XL, profile "high,voices=16,control=economy") and the top-level "tierTrimDb" (added on the
// Key 61, profile "low", -6..+9 dB, shell-mpc/output_stage.h). A preset whose peaks are already inside the tolerance is left as it is; nothing else of a preset is written.
// Usage: synthyboy_preset_level --presets DIR --content-dir DIR [--target DB] [--tolerance DB] [--filter TEXT] [--apply]
// One JSON object per preset and line (path, name, category, volume, trim, xl, k61 as measured, volume_after, trim_after, xl_after, k61_after, status "ok" / "changed" / "unreachable");
// scripts/level-presets.py is the front end. Deterministic.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "../../shell-mpc/device_profile.h"
#include "../../shell-mpc/output_stage.h"
#include "preset_level.h"

using namespace synthyboy;
using namespace synthyboy::presetlevel;

namespace
{
constexpr double kSolveTolerance = 0.05;   // dB: where an applied level ends
constexpr int kMaxSteps = 8;
constexpr float kVolumeMin = -60.0f, kVolumeMax = 6.0f;   // the range of master.volume (core/src/param_table.cpp)
constexpr float kTrimMin = -6.0f, kTrimMax = 9.0f;

bool parseQuality (const char* text, Quality& q)
{
    synthyboy_mpc::Profile profile;
    std::string why;
    if (! synthyboy_mpc::parseProfile (text, profile, &why))
        return false;
    q = synthyboy_mpc::profileQuality (profile);
    q.realtime = false;
    return true;
}

float roundTo (double v, double step) { return static_cast<float> (std::round (v / step) * step); }

std::string jsonEscape (const std::string& s)
{
    std::string o;
    for (char c : s)
    {
        if (c == '"' || c == '\\')
            o += '\\';
        o += c;
    }
    return o;
}
} // namespace

int main (int argc, char** argv)
{
    std::string presetsDir, contentDir, filter;
    double target = kTargetNoteDb, tolerance = 0.3;
    bool apply = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&] () -> std::string { return i + 1 < argc ? std::string (argv[++i]) : std::string(); };
        if (a == "--presets") presetsDir = next();
        else if (a == "--content-dir") contentDir = next();
        else if (a == "--target") target = std::atof (next().c_str());
        else if (a == "--tolerance") tolerance = std::atof (next().c_str());
        else if (a == "--filter") filter = next();
        else if (a == "--apply") apply = true;
        else
        {
            std::fprintf (stderr, "preset-level: unknown argument %s\n", a.c_str());
            return 2;
        }
    }
    if (presetsDir.empty())
    {
        std::fprintf (stderr, "usage: synthyboy_preset_level --presets DIR --content-dir DIR [--target DB] [--tolerance DB] [--filter TEXT] [--apply]\n");
        return 2;
    }
    Quality qLow, qHigh;
    if (! parseQuality ("low", qLow) || ! parseQuality ("high,voices=16,control=economy", qHigh))
        return 2;
    std::unique_ptr<DirectoryContentStore> store;
    if (! contentDir.empty())
        store = std::make_unique<DirectoryContentStore> (contentDir);
    const int volumeIdx = findParamIndex (kParamMasterVolume);
    if (volumeIdx < 0)
        return 2;

    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::recursive_directory_iterator (presetsDir))
        if (e.is_regular_file() && e.path().extension() == ".sbpreset" && e.path().string().find (filter) != std::string::npos)
            files.push_back (e.path());
    std::sort (files.begin(), files.end());

    for (const auto& f : files)
    {
        std::ifstream in (f, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        const std::string text = ss.str();
        Preset p;
        PresetMeta meta;
        p.values = ParamValues::defaults();
        const LoadResult lr = loadPreset (text.data(), text.size(), meta, p.values, p.content);
        if (lr.status != LoadStatus::ok && lr.status != LoadStatus::newer_version)
        {
            std::fprintf (stderr, "preset-level: %s does not load\n", f.string().c_str());
            return 1;
        }
        p.name = meta.name;
        p.category = meta.category;
        synthyboy_mpc::tierTrimDbFromPreset (text.data(), text.size(), p.tierTrimDb);

        const float volume0 = p.values.plain[volumeIdx], trim0 = p.tierTrimDb;
        double xl = notePeakDb (p, qHigh, store.get(), 0.0f);
        double k61 = notePeakDb (p, qLow, store.get(), trim0);
        const double xlBefore = xl, k61Before = k61;
        const char* status = "ok";

        if (apply)
        {
            if (std::fabs (xl - target) > tolerance)
            {
                for (int step = 0; step < kMaxSteps && std::fabs (xl - target) > kSolveTolerance; ++step)
                {
                    const float v = std::clamp (roundTo (p.values.plain[volumeIdx] + (target - xl), 0.01), kVolumeMin, kVolumeMax);
                    if (v == p.values.plain[volumeIdx])
                        break;
                    p.values.plain[volumeIdx] = v;
                    xl = notePeakDb (p, qHigh, store.get(), 0.0f);
                }
                k61 = notePeakDb (p, qLow, store.get(), p.tierTrimDb);   // the volume moved: the Key 61 with the old trim
            }
            if (std::fabs (k61 - target) > tolerance)
            {
                const double k61Untrimmed = notePeakDb (p, qLow, store.get(), 0.0f);
                p.tierTrimDb = std::clamp (roundTo (target - k61Untrimmed, 0.1), kTrimMin, kTrimMax);
                k61 = notePeakDb (p, qLow, store.get(), p.tierTrimDb);
            }
            if (p.values.plain[volumeIdx] != volume0 || p.tierTrimDb != trim0)
            {
                const std::string out = synthyboy_mpc::presetTextWithTierTrimDb (savePreset (meta, p.values, p.content, true), p.tierTrimDb);
                std::ofstream o (f, std::ios::binary | std::ios::trunc);
                o.write (out.data(), static_cast<std::streamsize> (out.size()));
                if (! o)
                {
                    std::fprintf (stderr, "preset-level: %s: write failed\n", f.string().c_str());
                    return 1;
                }
                status = "changed";
            }
        }
        if (std::fabs (xl - target) > tolerance || std::fabs (k61 - target) > tolerance)
            status = "unreachable";
        std::printf ("{\"path\":\"%s\",\"name\":\"%s\",\"category\":\"%s\",\"volume\":%.3f,\"trim\":%.2f,\"xl\":%.2f,\"k61\":%.2f,\"volume_after\":%.3f,\"trim_after\":%.2f,\"xl_after\":%.2f,\"k61_after\":%.2f,\"status\":\"%s\"}\n",
                     jsonEscape (f.string()).c_str(), jsonEscape (p.name).c_str(), jsonEscape (p.category).c_str(), static_cast<double> (volume0), static_cast<double> (trim0), xlBefore, k61Before,
                     static_cast<double> (p.values.plain[volumeIdx]), static_cast<double> (p.tierTrimDb), xl, k61, status);
        std::fflush (stdout);
    }
    return 0;
}
