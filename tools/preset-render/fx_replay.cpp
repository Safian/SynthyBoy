// SynthyBoy - replay a recorded stereo input through one imported rack module.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fx/fx_module.h"
#include "matrix/mod_matrix.h"
#include "synthyboy/user_content.h"
#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/preset.h"
#include "synthyboy/quality.h"
#include "synthyboy/readout.h"
#include "wav_reader.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <thread>
#include <utility>
#include <vector>

using namespace synthyboy;

namespace
{
struct RouteNote { int note, velocity; double start, hold; };

/** --routes NOTES DURATION: the engine plays the preset on the note script (the notes of the capture, "note:velocity:start:length,...") with the display readout subscribed to
    the parameters of the replayed slot, and the modulated value of every parameter that a route moves is returned as a script (seconds, module plain value), one entry per control
    period: the LFO, envelope, velocity, macro and mod wheel sources are evaluated by the engine itself. `keyOf[j]` is the table index of the slot's parameter j (the key the
    routes of the importer name), `plainOf` converts the instance value to the module value. Returns the number of scripted parameters, -1 on a failure. */
int traceRoutes (const float* base, const StateContent& content, const std::vector<RouteNote>& notes, double seconds, double sr, Tier tier, const std::vector<int>& keyOf,
                 const std::vector<int>& moduleKey, int type, bool instanceSlot, std::vector<std::pair<int, std::vector<std::pair<double, double>>>>& out)
{
    constexpr int kBlock = synth::kControlPeriod;
    constexpr int kRunnerWarmup = 4096;   // frames the reference runner has rendered before its capture starts
    auto engine = createEngine();
    if (!engine || keyOf.empty() || static_cast<int> (keyOf.size()) > LiveValues::kMaxTargets) return -1;
    engine->prepare (sr, kBlock, qualityForTier (tier));
    for (size_t i = 0; i < paramCount(); ++i) engine->setParam (paramTable()[i].id, base[i]);
    engine->setContent (content);
    engine->reset();
    std::vector<float> l (kBlock), r (kBlock);
    for (int i = 0; i < kRunnerWarmup; i += kBlock)
        engine->process (nullptr, 0, l.data(), r.data(), kBlock);
    engine->setReadoutTargets (keyOf.data(), static_cast<int> (keyOf.size()));
    TransportInfo transport;
    transport.bpm = 120.0;
    engine->setTransport (transport);
    const int total = static_cast<int> (std::llround (seconds * sr));
    std::vector<std::vector<std::pair<double, double>>> trace (keyOf.size());
    std::vector<char> moved (keyOf.size(), 0);
    auto sampleOf = [sr] (double sec) { return static_cast<int> (std::llround (sec * sr)); };
    LiveValues live;
    for (int pos = 0; pos < total; pos += kBlock)
    {
        std::vector<Event> ev;
        for (size_t k = 0; k < notes.size(); ++k)
        {
            const int on = sampleOf (notes[k].start), off = sampleOf (notes[k].start + notes[k].hold);
            if (on >= pos && on < pos + kBlock)
            {
                Event e;
                e.frame = on - pos; e.type = Event::NoteOn; e.channel = 0; e.key = static_cast<int16_t> (notes[k].note);
                e.value = static_cast<float> (notes[k].velocity) / 127.0f; e.noteId = static_cast<int> (k) + 1;
                ev.push_back (e);
            }
            if (off >= pos && off < pos + kBlock)
            {
                Event e;
                e.frame = off - pos; e.type = Event::NoteOff; e.channel = 0; e.key = static_cast<int16_t> (notes[k].note); e.value = 0.0f; e.noteId = static_cast<int> (k) + 1;
                ev.push_back (e);
            }
        }
        std::stable_sort (ev.begin(), ev.end(), [] (const Event& a, const Event& b) { return a.frame < b.frame; });
        engine->process (ev.empty() ? nullptr : ev.data(), static_cast<int> (ev.size()), l.data(), r.data(), kBlock);
        if (!engine->copyReadout (live) || live.numTargets != static_cast<int> (keyOf.size())) continue;
        // the value read after the block applies to the next one: the replay applies a script value before the block that starts at its time
        const double t = static_cast<double> (pos + kBlock) / sr;
        for (size_t j = 0; j < keyOf.size(); ++j)
        {
            const double inst = live.target[j];
            if (std::fabs (inst - base[static_cast<size_t> (keyOf[j])]) > 1e-6) moved[j] = 1;
            trace[j].emplace_back (t, inst);
        }
    }
    out.clear();
    for (size_t j = 0; j < keyOf.size(); ++j)
    {
        if (!moved[j] || moduleKey[j] < 0) continue;
        auto points = std::move (trace[j]);
        // the rack of the engine moves the cutoff of an FX filter with the classic depth on in semitones of the 135 note span (FxChain::update): the readout gives the instance value
        // of the generic law, its difference to the stored value is the route depth
        const int cutoffKey = findParamIndex (hashKey ("fxfilter.cutoff"));
        const int classicKey = findParamIndex (hashKey ("filter.classic_cutoff_depth"));
        const bool semitoneCutoff = instanceSlot && type == kFxTypeFilter && moduleKey[j] == cutoffKey && classicKey >= 0 && base[classicKey] >= 0.5f;
        const float baseInstance = base[static_cast<size_t> (keyOf[j])];
        // the Level knob of an imported unit: the engine adds the routed depth to the source knob (classicLevelDb), the readout gives the instance value of the generic law
        bool unitClassic = false;
        if (instanceSlot && type >= 1 && type <= synth::kNumFxModules)
        {
            const int markerKey = findParamIndex (hashKey (synth::kClassicMarkers[type - 1].key));
            for (size_t j2 = 0; j2 < keyOf.size(); ++j2)
                if (markerKey >= 0 && moduleKey[j2] == markerKey)
                    unitClassic = fxInstancePlain (type, static_cast<int> (j2), base[static_cast<size_t> (keyOf[j2])]) >= synth::kClassicMarkers[type - 1].atLeast;
        }
        const float reverbType = base[static_cast<size_t> (findParamIndex (hashKey ("reverb.type")))];
        const bool classicLevel = unitClassic && moduleKey[j] == findParamIndex (hashKey ((std::string (fxTypeDescriptor (type).prefix) + ".level").c_str()));
        // the cutoff-type destinations of an imported unit move in octaves (classicRouteOctaves)
        const float routeOctaves = unitClassic ? synth::classicRouteOctaves (paramTable()[static_cast<size_t> (moduleKey[j])].key) : 0.0f;
        if (unitClassic && type == kFxTypeReverb && (std::lround (reverbType) == 2 || std::lround (reverbType) == 3) && moduleKey[j] == findParamIndex (hashKey ("reverb.pre_high_cut")))
        {
            // the High Cut route of an imported Hall moves the damping shelf (classicReverbHallShelf), the pre cut stays
            const int shelfKey = findParamIndex (hashKey ("reverb.high_shelf_gain"));
            std::vector<std::pair<double, double>> shelfPoints = points;
            for (auto& p : shelfPoints)
                p.second = synth::classicReverbHallShelf (base[static_cast<size_t> (shelfKey)], static_cast<float> (p.second - baseInstance));
            out.emplace_back (shelfKey, std::move (shelfPoints));
            for (auto& p : points) p.second = baseInstance;
        }
        for (auto& p : points)
        {
            if (classicLevel)
            {
                p.second = synth::classicLevelDb (fxInstancePlain (type, static_cast<int> (j), baseInstance), static_cast<float> (p.second - baseInstance));
                continue;
            }
            if (unitClassic && type == kFxTypeReverb && moduleKey[j] == findParamIndex (hashKey ("reverb.pre_low_cut")))
            {
                const float hz = fxInstancePlain (type, static_cast<int> (j), baseInstance);
                p.second = synth::classicReverbLowCut (reverbType, hz, static_cast<float> (p.second - baseInstance));
                continue;
            }
            if (routeOctaves > 0.0f)
            {
                const auto& info = paramTable()[static_cast<size_t> (moduleKey[j])];
                const float hz = fxInstancePlain (type, static_cast<int> (j), baseInstance);
                p.second = std::clamp (hz * std::exp2 (routeOctaves * static_cast<float> (p.second - baseInstance)), info.min, info.max);
                continue;
            }
            if (semitoneCutoff)
            {
                const auto& info = paramTable()[static_cast<size_t> (cutoffKey)];
                const float hz = fxInstancePlain (type, static_cast<int> (j), baseInstance);
                p.second = std::clamp (hz * std::exp2 (synth::kClassicFilterCutoffSpan * static_cast<float> (p.second - baseInstance) / 12.0f), info.min, info.max);
            }
            else
                p.second = instanceSlot ? fxInstancePlain (type, static_cast<int> (j), static_cast<float> (p.second)) : p.second;
        }
        out.emplace_back (moduleKey[j], std::move (points));
    }
    return static_cast<int> (out.size());
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 5)
    {
        std::fprintf (stderr, "usage: synthyboy_fx_replay PRESET SLOT_0_TO_16 INPUT.wav OUTPUT.wav [--tier low|medium|high] [--compensate-latency] [--bpm BPM] [--content-dir DIR] [--script module.key=FILE ...] [--routes NOTES DURATION [--routes-dump PREFIX]] [--show] [module.key=plain_value ...]\n"
                             "  --routes: the modulation routes onto the parameters of the slot (the preset's mod slots, macros, LFOs, envelopes, velocity) are evaluated by the engine on the note script\n"
                             "  NOTES (note:velocity:start:length,...) over DURATION seconds and replayed; a parameter given as module.key=value or --script is not overridden by a route\n");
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
    std::string routeNotes, routeDump;
    bool showValues = false, compensateLatency = false, explicitTier = false;
    Tier tier = Tier::high;
    std::vector<int> fixedKeys;   // keys given by --script or as a value: a route does not override them
    double routeSeconds = 0.0;
    for (int i = 5; i < argc; ++i)
    {
        const std::string field = argv[i];
        const bool tempo = field == "--bpm";
        const bool cdir = field == "--content-dir";
        const bool scr = field == "--script";
        if (field == "--tier")
        {
            if (++i == argc) return 2;
            const std::string name = argv[i];
            if (name != "high" && name != "medium" && name != "low") return 2;
            tier = name == "low" ? Tier::low : name == "medium" ? Tier::medium : Tier::high;
            explicitTier = true;
            continue;
        }
        if (field == "--compensate-latency") { compensateLatency = true; continue; }
        if (field == "--routes")
        {
            if (i + 2 >= argc) return 2;
            routeNotes = argv[++i];
            routeSeconds = std::strtod (argv[++i], nullptr);
            if (!(routeSeconds > 0.0 && routeSeconds < 3600.0)) return 2;
            continue;
        }
        if (field == "--show")
        {
            showValues = true;
            continue;
        }
        if (field == "--routes-dump")
        {
            if (++i == argc) return 2;
            routeDump = argv[i];
            continue;
        }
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
            fixedKeys.push_back (s.key);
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
            fixedKeys.push_back (key);
        }
    }
    if (showValues)
        for (int j = 0; j < desc.count; ++j)
            std::fprintf (stderr, "param %s %g\n", paramTable()[static_cast<size_t> (desc.source[j])].key, static_cast<double> (values.plain[static_cast<size_t> (desc.source[j])]));
    fx::WavAudio audio;
    if (!fx::readWavFile (argv[3], audio) || audio.channels != 2 || audio.totalFrames == 0
        || audio.sampleRate < 8000 || audio.sampleRate > 192000 || std::filesystem::exists (argv[4])) return 1;
    if (!routeNotes.empty())
    {
        std::vector<RouteNote> notes;
        std::istringstream list (routeNotes);
        std::string item;
        while (std::getline (list, item, ','))
        {
            RouteNote n {};
            if (std::sscanf (item.c_str(), "%d:%d:%lf:%lf", &n.note, &n.velocity, &n.start, &n.hold) != 4) return 2;
            notes.push_back (n);
        }
        if (notes.empty()) return 2;
        std::vector<int> keyOf, moduleKey;
        for (int j = 0; j < desc.count; ++j)
        {
            keyOf.push_back (slot == 0 ? desc.source[j] : fxInstanceKeys (slot - 1).p[j]);
            moduleKey.push_back (desc.source[j]);
        }
        std::vector<std::pair<int, std::vector<std::pair<double, double>>>> traced;
        const int count = traceRoutes (values.plain, content, notes, routeSeconds, audio.sampleRate, tier, keyOf, moduleKey, type, slot != 0, traced);
        if (count < 0) return 1;
        for (auto& t : traced)
        {
            if (std::find (fixedKeys.begin(), fixedKeys.end(), t.first) != fixedKeys.end()) continue;
            for (auto& p : t.second)
                p.second = constrainValue (paramTable()[static_cast<size_t> (t.first)], static_cast<float> (p.second));
            {
                double lo = t.second.front().second, hi = lo;
                for (const auto& p : t.second) { lo = std::min (lo, p.second); hi = std::max (hi, p.second); }
                std::fprintf (stderr, "route %s: static %g, routed %g .. %g\n", paramTable()[static_cast<size_t> (t.first)].key, static_cast<double> (values.plain[static_cast<size_t> (t.first)]), lo, hi);
            }
            if (!routeDump.empty())
            {
                std::ofstream dump (routeDump + "." + paramTable()[static_cast<size_t> (t.first)].key + ".txt");
                for (const auto& p : t.second) dump << p.first << ' ' << p.second << '\n';
            }
            scripts.push_back ({ t.first, std::move (t.second) });
        }
        std::fprintf (stderr, "routes: %zu parameters of the slot are modulated\n", traced.size());
    }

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
    if (explicitTier)
    {
        const auto economy = economyOf (qualityForTier (tier));
        frame.distOs2 = (economy & kEconomyWarp) == 0;
        frame.lowCost = (economy & kEconomyMath) != 0;
    }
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
    const int latency = compensateLatency && effect->latencyReported() ? effect->latency() : 0;
    const int frames = audio.totalFrames + latency;
    audio.samples.resize (static_cast<size_t> (frames) * 2);
    for (int pos = 0; pos < frames; pos += period)
    {
        const int n = std::min (period, frames - pos);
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
    if (!fx::writeWav (bytes, audio.samples.data() + 2 * latency, audio.totalFrames, 2, audio.sampleRate, 32, true)) return 1;
    std::ofstream out (argv[4], std::ios::binary);
    out.write (reinterpret_cast<const char*> (bytes.data()), static_cast<std::streamsize> (bytes.size()));
    out.close();
    return out ? 0 : 1;
}
