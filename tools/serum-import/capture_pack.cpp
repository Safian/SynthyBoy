// SynthyBoy - store a workstation reference capture as a native multisample preset.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/multisample/multisample.h"
#include "synthyboy/preset.h"
#include "synthyboy/user_content.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace synthyboy;

int main (int argc, char** argv)
try
{
    if (argc != 5)
    {
        std::cerr << "usage: synthyboy_capture_pack INPUT.sfz NEW_USER_DIR NAME FRAMES_PER_CAPTURE\n";
        return 2;
    }
    const fs::path sfzPath (argv[1]), output (argv[2]);
    size_t parsed = 0;
    const std::string frameCount = argv[4];
    const int64_t expectedFrames = std::stoll (frameCount, &parsed);
    if (parsed != frameCount.size() || expectedFrames <= 0 || fs::exists (output))
        throw std::runtime_error ("expected positive frame count and a new output directory");
    std::ifstream input (sfzPath, std::ios::binary);
    const std::string sfz {std::istreambuf_iterator<char> (input), {}};
    const auto instrument = multisample::parseSfz (sfz);
    if (instrument.regions.empty() || instrument.regions.size() > 4096)
        throw std::runtime_error ("invalid region count");
    std::set<std::string> paths;
    double tailMs = 0.0;
    for (const auto& region : instrument.regions)
    {
        if (region.sample.empty() || fs::path (region.sample).filename() != region.sample || fs::path (region.sample).extension() != ".wav")
            throw std::runtime_error ("expected a WAV filename in the capture directory");
        if (region.offset >= expectedFrames || region.end >= expectedFrames || (region.end >= 0 && region.end < region.offset))
            throw std::runtime_error ("region lies outside the capture WAV: " + region.sample);
        paths.insert (region.sample);
        if (region.releaseTrigger)
        {
            // At the bottom of a zone, pitch transposition stretches the recorded release.
            const double slowest = std::exp2 ((region.center - region.lokey) / 12.0);
            tailMs = std::max (tailMs, (expectedFrames - region.offset) * slowest / 48.0);
        }
    }
    if (expectedFrames > multisample::kMaxInstrumentFrames / static_cast<int64_t> (paths.size()))
        throw std::runtime_error ("capture exceeds the engine's decoded instrument budget");

    std::vector<std::pair<std::string, std::vector<uint8_t>>> samples;
    for (const auto& file : paths)
    {
        const auto path = sfzPath.parent_path() / file;
        const auto size = fs::file_size (path);
        if (size == 0 || size > kMaxContentFileBytes)
            throw std::runtime_error ("invalid capture WAV size: " + file);
        auto& bytes = samples.emplace_back (file, std::vector<uint8_t> (size)).second;
        std::ifstream data (path, std::ios::binary);
        SampleFacts facts;
        if (!data.read (reinterpret_cast<char*> (bytes.data()), size)
            || !probeSampleWav (bytes, file, facts) || facts.channels != 2 || facts.sampleRate != 48000 || facts.frames != expectedFrames)
            throw std::runtime_error ("expected a complete 48 kHz stereo WAV: " + file);
    }

    UserContentStore store (output.string());
    ContentFileRef ref;
    if (!store.addInstrument ("capture.sfz", sfz, samples, ref))
        throw std::runtime_error ("could not store the captured samples");
    StateContent content;
    attachInstrument (content, 1, ref, static_cast<int> (instrument.regions.size()));
    auto values = ParamValues::defaults();
    const auto set = [&] (const char* key, float value) { values.plain[findParamIndex (hashKey (key))] = value; };
    set ("osc1.type", kOscTypeMultisample);
    set ("osc1.level", 100.0f);
    set ("osc1.destination", 4.0f); // Direct Out: the source already includes the filter and FX chain.
    set ("osc1.env1", 0.0f);
    set ("env1.attack", 0.0f);
    set ("env1.release", static_cast<float> (std::min (10000.0, std::ceil (tailMs))));
    set ("master.velocity_track", 0.0f);
    set ("master.volume", 3.0103f); // Undo the sample player's equal-power centre pan (-3.01 dB/channel).
    PresetMeta meta;
    meta.name = argv[3];
    meta.category = "Multisample";
    meta.license = "Source preset and sample terms apply";
    meta.description = "Workstation stereo reference capture, with key and velocity layers and release triggers.";
    const std::string preset = savePreset (meta, values, content, true);
    std::ofstream out (output / "capture.sbpreset", std::ios::binary);
    out.write (preset.data(), static_cast<std::streamsize> (preset.size()));
    out.close();
    if (!out)
        throw std::runtime_error ("could not write capture.sbpreset");
    return 0;
}
catch (const std::exception& e)
{
    std::cerr << e.what() << '\n';
    return 1;
}
