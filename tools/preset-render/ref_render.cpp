// SynthyBoy - ref-compare: renders imported presets (.sbpreset) offline with the note script of the reference renderer.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Host-only renderer for the preset parity suite. The manifest contains
// ID, preset path, note list, duration in seconds and output WAV path (TSV).
// A sixth field optionally contains plain parameter overrides for diagnostics.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "synthyboy/content_state.h"
#include "synthyboy/engine.h"
#include "synthyboy/measure_switch.h"
#include "synthyboy/params.h"
#include "synthyboy/preset.h"
#include "synthyboy/quality.h"
#include "synthyboy/user_content.h"
#include "render_output.h"

using namespace synthyboy;

namespace
{
constexpr int kBlock = 512;
constexpr int kRunnerWarmup = 4096;   // frames the reference runner renders before its capture starts

struct Note
{
    int note = 60, velocity = 100;
    double start = 0.0, hold = 2.5;
};

std::vector<std::string> split (const std::string& s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    std::istringstream in (s);
    while (std::getline (in, cur, sep)) out.push_back (cur);
    return out;
}

bool parseNotes (const std::string& spec, std::vector<Note>& out)
{
    for (const auto& item : split (spec, ','))
    {
        const auto f = split (item, ':');
        if (f.size() != 4) return false;
        try
        {
            Note n { std::stoi (f[0]), std::stoi (f[1]), std::stod (f[2]), std::stod (f[3]) };
            if (n.note < 0 || n.note > 127 || n.velocity < 1 || n.velocity > 127
                || ! std::isfinite (n.start) || ! std::isfinite (n.hold) || n.start < 0.0 || n.hold <= 0.0)
                return false;
            out.push_back (n);
        }
        catch (const std::exception&)
        {
            return false;
        }
    }
    return ! out.empty();
}

std::string readFile (const std::filesystem::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}

} // namespace

int main (int argc, char** argv)
{
    if (const char* off = std::getenv ("SYNTHYBOY_MEASURE_OFF")) // A/B of an engine saving: the bits of synthyboy::measure::Off to switch off (measure_switch.h), e.g. 128 = the exact band read of imported tables
        synthyboy::measure::setOff (static_cast<uint32_t> (std::strtoul (off, nullptr, 0)));
    std::string manifest, contentDir, tierName = "high";
    int sr = 48000;
    double bpm = 120.0;
    bool playing = false;
    bool compensateLatency = false;
    int fxBudgetOverride = -1;   // --fx-budget PCT: the FX budget of the tier replaced (0 = unlimited), a measurement option; the table of the tier is not changed
    std::vector<uint32_t> forcedSerials;   // --force-start-draw SERIAL=VALUE[,..]: the rank 0 start draw (Q0.16 turns) of the notes with these serials, a measurement option (scripts/serum-draw-scan.py)
    std::vector<uint16_t> forcedDraws;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--manifest") manifest = next();
        else if (a == "--user-dir" || a == "--content-dir") contentDir = next();
        else if (a == "--tier") tierName = next();
        else if (a == "--sr") sr = std::atoi (next().c_str());
        else if (a == "--bpm") bpm = std::atof (next().c_str());
        else if (a == "--playing") playing = true;
        else if (a == "--compensate-latency") compensateLatency = true;
        else if (a == "--fx-budget") fxBudgetOverride = std::atoi (next().c_str());
        else if (a == "--force-start-draw")
            for (const auto& kv : split (next(), ','))
            {
                const auto p = split (kv, '=');
                if (p.size() != 2) { std::fprintf (stderr, "bad --force-start-draw %s\n", kv.c_str()); return 2; }
                forcedSerials.push_back (static_cast<uint32_t> (std::atoi (p[0].c_str())));
                forcedDraws.push_back (static_cast<uint16_t> (std::atoi (p[1].c_str())));
            }
        else manifest.clear();
    }
    if (manifest.empty() || sr < 8000 || sr > 192000 || ! std::isfinite (bpm) || bpm <= 0.0 || (tierName != "low" && tierName != "medium" && tierName != "high"))
    {
        std::fprintf (stderr, "usage: synthyboy_ref_render --manifest FILE [--user-dir DIR] [--tier low|medium|high] [--sr 48000] [--bpm 120] [--playing] [--fx-budget PCT] [--compensate-latency] [--force-start-draw SERIAL=VALUE[,..]]\n");
        return 2;
    }
    const Tier tier = tierName == "low" ? Tier::low : tierName == "medium" ? Tier::medium : Tier::high;
    Quality q = qualityForTier (tier);
    if (fxBudgetOverride >= 0) q.fxBudgetPct = fxBudgetOverride;
    // measurement: SYNTHYBOY_REF_QUALITY="economy=0,max_unison=8,oversampling=2,max_voices=16" replaces single fields of the tier (which setting of a tier changes a level)
    if (const char* env = std::getenv ("SYNTHYBOY_REF_QUALITY"))
        for (const auto& kv : split (env, ','))
        {
            const auto p = split (kv, '=');
            if (p.size() != 2) continue;
            const int v = std::atoi (p[1].c_str());
            if (p[0] == "economy") q.economy = v;
            else if (p[0] == "max_unison") q.maxUnison = v;
            else if (p[0] == "oversampling") q.oversampling = v;
            else if (p[0] == "max_voices") q.maxVoices = v;
            else if (p[0] == "spectral_start") q.spectralStart = v;
            else if (p[0] == "spectral_start_cache") q.spectralStartCache = v;
        }
    std::unique_ptr<UserContentStore> store;   // the tables, samples and instruments the importer stored below <DIR>/content
    if (! contentDir.empty() && std::filesystem::is_directory (contentDir)) store = std::make_unique<UserContentStore> (contentDir);

    int failures = 0;
    std::ifstream in (manifest);
    if (! in)
    {
        std::fprintf (stderr, "cannot read manifest %s\n", manifest.c_str());
        return 2;
    }
    std::string line;
    while (std::getline (in, line))
    {
        if (line.empty() || line[0] == '#') continue;
        const auto f = split (line, '\t');
        if (f.size() != 5 && f.size() != 6) { std::printf ("FAIL ? bad manifest line\n"); ++failures; continue; }
        const std::string& id = f[0];
        PresetMeta meta;
        ParamValues values = ParamValues::defaults();
        StateContent content;
        const std::string text = readFile (f[1]);
        if (text.empty() || loadPreset (text.data(), text.size(), meta, values, content).status != LoadStatus::ok) { std::printf ("FAIL %s preset does not load\n", id.c_str()); ++failures; continue; }
        if (f.size() == 6)
        {
            bool bad = false;
            for (const auto& ov : split (f[5], ';'))
            {
                const size_t eq = ov.find ('=');
                if (eq == std::string::npos || eq == 0) { bad = true; break; }
                char mode = '=';
                std::string key = ov.substr (0, eq);
                if (key.size() > 1 && (key.back() == '+' || key.back() == '*')) { mode = key.back(); key.pop_back(); }
                const ParamInfo* info = findParamByKey (key.c_str());
                const int idx = info != nullptr ? findParamIndex (info->id) : -1;
                if (idx < 0) { bad = true; break; }
                const float v = static_cast<float> (std::atof (ov.c_str() + eq + 1));
                float& cur = values.plain[static_cast<size_t> (idx)];
                cur = mode == '+' ? cur + v : mode == '*' ? cur * v : v;
                cur = std::min (std::max (cur, info->min), info->max);
            }
            if (bad) { std::printf ("FAIL %s bad override\n", id.c_str()); ++failures; continue; }
        }
        std::vector<Note> notes;
        if (! parseNotes (f[2], notes)) { std::printf ("FAIL %s bad note spec\n", id.c_str()); ++failures; continue; }
        auto engine = createEngine();
        if (engine == nullptr) { std::printf ("FAIL %s engine not built in\n", id.c_str()); ++failures; continue; }
        engine->prepare (static_cast<double> (sr), kBlock, q);
        engine->setContentStore (store.get());
        for (size_t i = 0; i < paramCount(); ++i) engine->setParam (paramTable()[i].id, values.plain[i]);
        engine->setContent (content);
        engine->setForcedStartDrawsForTest (forcedSerials.data(), forcedDraws.data(), static_cast<int> (forcedSerials.size()));
        engine->reset();   // the loaded values are the targets: the smoothers start there (the render of the first note must not hear a parameter ramp from the defaults)

        char* end = nullptr;
        const double seconds = std::strtod (f[3].c_str(), &end);
        if (end == f[3].c_str() || *end != '\0' || ! std::isfinite (seconds) || seconds <= 0.0 || seconds > 600.0
            || std::any_of (notes.begin(), notes.end(), [seconds] (const Note& n) { return n.start + n.hold > seconds; }))
        {
            std::printf ("FAIL %s invalid duration\n", id.c_str());
            ++failures;
            continue;
        }
        const int total = static_cast<int> (std::llround (seconds * sr));
        std::vector<float> L (static_cast<size_t> (total)), R (static_cast<size_t> (total));
        std::vector<float> l (kBlock), r (kBlock);
        // The reference runner has rendered 4096 frames before the first captured one: the free-run LFO clocks are that far ahead (m-419).
        engine->process (nullptr, 0, l.data(), r.data(), 32);   // one control period applies the loaded values to the clocks
        engine->advanceFreeRunLfos (kRunnerWarmup - 32);
        auto sampleOf = [sr] (double sec) { return static_cast<int> (std::llround (sec * sr)); };
        double peak = 0.0;
        bool finite = true;
        int noteId = 1;
        std::vector<int> ids (notes.size());
        for (auto& id2 : ids) id2 = noteId++;
        const int latency = compensateLatency ? engine->latencySamples() : 0;
        for (int base = 0; base < total + latency; base += kBlock)
        {
            std::vector<Event> ev;
            for (size_t k = 0; k < notes.size(); ++k)
            {
                const int on = sampleOf (notes[k].start), off = sampleOf (notes[k].start + notes[k].hold);
                if (on >= base && on < base + kBlock)
                {
                    Event e;
                    e.frame = on - base; e.type = Event::NoteOn; e.channel = 0; e.key = static_cast<int16_t> (notes[k].note);
                    e.value = static_cast<float> (notes[k].velocity) / 127.0f; e.noteId = ids[k];
                    ev.push_back (e);
                }
                if (off >= base && off < base + kBlock)
                {
                    Event e;
                    e.frame = off - base; e.type = Event::NoteOff; e.channel = 0; e.key = static_cast<int16_t> (notes[k].note); e.value = 0.0f; e.noteId = ids[k];
                    ev.push_back (e);
                }
            }
            std::stable_sort (ev.begin(), ev.end(), [] (const Event& a, const Event& b) { return a.frame < b.frame; });
            TransportInfo transport;
            transport.bpm = bpm;
            transport.playing = playing;
            transport.songPosBeats = playing ? (static_cast<double> (base) / static_cast<double> (sr)) * (bpm / 60.0) : 0.0;
            engine->setTransport (transport);
            engine->process (ev.empty() ? nullptr : ev.data(), static_cast<int> (ev.size()), l.data(), r.data(), kBlock);
            for (int i = 0; i < kBlock && base + i < total + latency; ++i)
            {
                if (base + i < latency) continue;
                float a = l[static_cast<size_t> (i)], c = r[static_cast<size_t> (i)];
                if (! std::isfinite (a) || ! std::isfinite (c)) { finite = false; a = c = 0.0f; }
                L[static_cast<size_t> (base + i - latency)] = a;
                R[static_cast<size_t> (base + i - latency)] = c;
                peak = std::max ({ peak, static_cast<double> (std::fabs (a)), static_cast<double> (std::fabs (c)) });
            }
        }
        const std::filesystem::path output = f[4];
        if (! presetrender::writeRenderFiles (output.has_parent_path() ? output.parent_path() : ".", output.stem().string(), L, R, sr, { true, false }, finite)) { std::printf ("FAIL %s cannot write %s\n", id.c_str(), f[4].c_str()); ++failures; continue; }
        if (! finite) { std::printf ("FAIL %s non-finite samples\n", id.c_str()); ++failures; continue; }
        std::printf ("ok %s %.4f latency=%d compensated=%d\n", id.c_str(), peak, engine->latencySamples(), latency);
        std::fflush (stdout);
    }
    return failures ? 1 : 0;
}
