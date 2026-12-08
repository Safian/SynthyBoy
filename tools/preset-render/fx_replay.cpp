// SynthyBoy - replay a recorded stereo input through one imported rack module.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fx/fx_module.h"
#include "synthyboy/user_content.h"
#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/preset.h"
#include "wav_reader.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <thread>
#include <utility>
#include <vector>

using namespace synthyboy;

int main (int argc, char** argv)
{
    if (argc < 5)
    {
        std::fprintf (stderr, "usage: synthyboy_fx_replay PRESET SLOT_0_TO_16 INPUT.wav OUTPUT.wav [--bpm BPM] [--content-dir DIR] [--script module.key=FILE ...] [module.key=plain_value ...]\n");
        return 2;
    }
    const std::string slotText = argv[2];
    int slot = 0;
    const auto parsed = std::from_chars (slotText.data(), slotText.data() + slotText.size(), slot);
    if (parsed.ec != std::errc() || parsed.ptr != slotText.data() + slotText.size() || slot < 0 || slot > kNumFxInstances)
        return 2;

    std::ifstream input (argv[1], std::ios::binary);
    const std::string text ((std::istreambuf_iterator<char> (input)), {});
    PresetMeta meta;
    auto values = ParamValues::defaults();
    StateContent content;
    if (loadPreset (text.data(), text.size(), meta, values, content).status != LoadStatus::ok) return 1;
    int type = 0;
    if (slot == 0)
    {
        const int convOn = findParamIndex (hashKey ("convolve.on"));
        if (convOn < 0 || values.plain[convOn] < 0.5f)
        {
            std::fprintf (stderr, "convolve instance zero is not enabled\n");
            return 2;
        }
        type = kFxTypeConvolve;
    }
    else
    {
        const auto& keys = fxInstanceKeys (slot - 1);
        type = static_cast<int> (values.plain[keys.type]);
        if (type <= 0 || type >= kNumFxInstanceTypes || values.plain[keys.on] < 0.5f)
        {
            std::fprintf (stderr, "select an enabled effect slot\n");
            return 2;
        }
        const auto& desc = fxTypeDescriptor (type);
        for (int j = 0; j < desc.count; ++j)
            values.plain[desc.source[j]] = fxInstancePlain (type, j, values.plain[keys.p[j]]);
    }
    const auto& desc = fxTypeDescriptor (type);

    // --script KEY=FILE: the plain value of a module key over time, one "seconds value" pair per line (linear between the lines, held outside), applied once per control period
    struct Script { int key; std::vector<std::pair<double, double>> points; };
    std::vector<Script> scripts;
    synth::FxFrame frame;
    std::string contentDir = (std::filesystem::path (argv[1]).parent_path() / "content").string();
    for (int i = 5; i < argc; ++i)
    {
        const std::string field = argv[i];
        const bool tempo = field == "--bpm";
        const bool cdir = field == "--content-dir";
        const bool scr = field == "--script";
        const size_t eq = field.find ('=');
        if (cdir)
        {
            if (++i == argc) return 2;
            contentDir = argv[i];
            continue;
        }
        if (scr)
        {
            if (++i == argc) return 2;
            const std::string spec = argv[i];
            const size_t at = spec.find ('=');
            if (at == std::string::npos) return 2;
            const auto* param = findParamByKey (spec.substr (0, at).c_str());
            if (!param) return 2;
            const int key = findParamIndex (param->id);
            if (std::find (desc.source, desc.source + desc.count, key) == desc.source + desc.count) return 2;
            std::ifstream file (spec.substr (at + 1));
            Script s { key, {} };
            double t = 0.0, v = 0.0;
            while (file >> t >> v) s.points.emplace_back (t, constrainValue (*param, static_cast<float> (v)));
            if (s.points.empty()) return 2;
            scripts.push_back (std::move (s));
            continue;
        }
        if ((tempo && ++i == argc) || (!tempo && eq == std::string::npos)) return 2;
        const char* number = tempo ? argv[i] : field.c_str() + eq + 1;
        char* end = nullptr;
        const double value = std::strtod (number, &end);
        if (end == number || *end != '\0' || !std::isfinite (value)) return 2;
        if (tempo)
        {
            if (value <= 0 || value > 1000) return 2;
            frame.bpm = value;
        }
        else
        {
            const auto* param = findParamByKey (field.substr (0, eq).c_str());
            if (!param || value < param->min || value > param->max) return 2;
            const int key = findParamIndex (param->id);
            if (std::find (desc.source, desc.source + desc.count, key) == desc.source + desc.count) return 2;
            values.plain[key] = constrainValue (*param, static_cast<float> (value));
        }
    }

    fx::WavAudio audio;
    if (!fx::readWavFile (argv[3], audio) || audio.channels != 2 || audio.totalFrames == 0
        || audio.sampleRate < 8000 || audio.sampleRate > 192000 || std::filesystem::exists (argv[4])) return 1;
    std::unique_ptr<IEngine> helperEngine;
    std::shared_ptr<const synth::ContentSet> preparedContent;
    if (type == kFxTypeConvolve)
    {
        const auto cpath = std::filesystem::path (contentDir);
        const auto userDir = cpath.filename() == "content" ? cpath.parent_path() : cpath;
        UserContentStore store (userDir.string());
        store.addPackRoot (cpath.string());
        helperEngine = createEngine();
        preparedContent = helperEngine->prepareStateContent (content, values.plain, kMaxParams, &store);
        frame.content = preparedContent.get();
    }
    auto effect = synth::makeFxModule (type - 1);
    if (!effect) return 1;
    frame.sampleRate = audio.sampleRate;
    frame.noSmoothing = true;
    effect->prepare (audio.sampleRate);
    effect->reset();
    effect->update (frame, values.plain, nullptr);
    if (type == kFxTypeConvolve)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (50));
        effect->update (frame, values.plain, nullptr);
    }
    // Source stems are captured after Master. Return to the internal rack level before nonlinear DSP.
    const float master = std::pow (10.0f, values.plain[findParamIndex (hashKey ("master.volume"))] * 0.05f);
    constexpr int period = synth::kControlPeriod;
    float l[period], r[period];
    for (int pos = 0; pos < audio.totalFrames; pos += period)
    {
        const int n = std::min (period, audio.totalFrames - pos);
        for (int i = 0; i < n; ++i) { l[i] = audio.samples[2 * (pos + i)] / master; r[i] = audio.samples[2 * (pos + i) + 1] / master; }
        if (!scripts.empty())
        {
            const double now = static_cast<double> (pos) / audio.sampleRate;
            for (const auto& s : scripts)
            {
                const auto& p = s.points;
                double v = p.front().second;
                if (now >= p.back().first) v = p.back().second;
                else if (now > p.front().first)
                    for (size_t k = 1; k < p.size(); ++k)
                        if (now <= p[k].first) { const double u = (now - p[k - 1].first) / std::max (1e-9, p[k].first - p[k - 1].first); v = p[k - 1].second + u * (p[k].second - p[k - 1].second); break; }
                values.plain[s.key] = static_cast<float> (v);
            }
            effect->update (frame, values.plain, nullptr);
        }
        effect->process (l, r, n, 0, period);
        // The source plugin hard-clips rendered output samples at +-4.0 (+12.04 dBFS) after Master (measured on FXConv and FXEQ probes, m-344).
        for (int i = 0; i < n; ++i)
        {
            audio.samples[2 * (pos + i)] = std::clamp (l[i] * master, -4.0f, 4.0f);
            audio.samples[2 * (pos + i) + 1] = std::clamp (r[i] * master, -4.0f, 4.0f);
        }
    }
    std::vector<uint8_t> bytes;
    if (!fx::writeWav (bytes, audio.samples.data(), audio.totalFrames, 2, audio.sampleRate, 32, true)) return 1;
    std::ofstream out (argv[4], std::ios::binary);
    out.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
    out.close();
    return out ? 0 : 1;
}
