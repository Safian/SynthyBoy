// SynthyBoy - workstation Vital preset adapter for the parity runner.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "vital_import.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

#include "synthyboy/user_content.h"

namespace fs = std::filesystem;
using namespace synthyboy;

namespace
{
int fail (const std::string& message)
{
    std::cerr << message << '\n';
    return 1;
}

bool writeText (const fs::path& path, const std::string& text)
{
    std::ofstream file (path, std::ios::binary);
    file.write (text.data(), static_cast<std::streamsize> (text.size()));
    file.close();
    return file.good();
}
} // namespace

int main (int argc, char** argv)
{
    const char* usage = "usage: synthyboy_vital_import --in FILE --out DIR --content-dir DIR [--report]";
    fs::path input, output, content;
    bool report = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string_view flag = argv[i];
        if (flag == "--help") { std::cout << usage << '\n'; return 0; }
        if (flag == "--report") { report = true; continue; }
        if (i + 1 == argc || (flag != "--in" && flag != "--out" && flag != "--content-dir"))
            return fail (usage);
        if (flag == "--in") input = argv[++i];
        else if (flag == "--out") output = argv[++i];
        else content = argv[++i];
    }
    if (input.empty() || output.empty() || content.empty() || content.filename() != "content")
        return fail (usage);

    vitalpreset::ImportOptions options;
    options.caps.customWavetables = true;
    options.caps.customLfoShapes = true;
    options.caps.sampleOsc = true;
    options.caps.noiseSample = true;
    const std::string name = input.stem().string();
    options.fallbackName = name.c_str();

    std::ifstream source (input, std::ios::binary | std::ios::ate);
    const auto length = source.tellg();
    if (length <= 0 || static_cast<uintmax_t> (length) > options.limits.maxFileBytes)
        return fail ("cannot read input or input exceeds size limit");
    std::vector<char> bytes (static_cast<size_t> (length));
    source.seekg (0);
    if (! source.read (bytes.data(), static_cast<std::streamsize> (bytes.size())))
        return fail ("cannot read input");

    const auto result = vitalpreset::importVitalPreset (bytes.data(), bytes.size(), options);
    if (result.status != vitalpreset::ImportStatus::ok)
        return fail (result.error.empty() ? "preset did not import" : result.error);

    UserContentStore store (fs::absolute (content).parent_path().string());
    vitalpreset::ContentRefs refs;
    for (const auto& table : result.wavetables)
    {
        ContentFileRef ref;
        if (! store.addFile (ContentKind::wavetable, table.name, table.wavBytes, ref))
            return fail ("cannot store imported wavetable");
        refs.wavetables.push_back ({table.osc, ref.pack, ref.file});
    }
    for (const auto& sample : result.samples)
    {
        ContentFileRef ref;
        if (! store.addFile (ContentKind::sample, sample.name, sample.wavBytes, ref))
            return fail ("cannot store imported sample");
        refs.samples.push_back ({sample.osc, ref.pack, ref.file});
    }

    std::error_code error;
    fs::create_directories (output, error);
    const auto preset = vitalpreset::serializeImportedPreset (result, result.meta, refs);
    if (error || preset.empty())
        return fail ("cannot prepare preset output");
    if (report && ! writeText (output / (name + ".report.json"), result.report.toJson()))
        return fail ("cannot write import report");
    if (! writeText (output / (name + ".sbpreset"), preset))
        return fail ("cannot write native preset");
    return 0;
}
