// SynthyBoy - engine tests: a preset sounds the same every time it is loaded (IEngine::beginPreset: the counters, the effect state and LFO phases and the master gain are those of a fresh engine), and a
// preset change while notes sound has no jump (the old output is faded out over kPresetFadeSeconds, then the state is swapped at a block start).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_runner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "synth_engine.h"
#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/engine.h"
#include "synthyboy/params.h"
#include "synthyboy/preset.h"

#define CHECK_MSG(cond, msg) sbtest::check (static_cast<bool> (cond), msg, __FILE__, __LINE__)

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;
constexpr int kBlock = 128;

struct Preset
{
    std::string name, category, stem;
    ParamValues values;
    StateContent content;
};

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> all = []
    {
        std::vector<Preset> out;
        for (const PresetEntry& e : scanPresetDirectory (std::string (SYNTHYBOY_TEST_SOURCE_DIR) + "/content/presets"))
        {
            std::ifstream in (e.path, std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            const std::string text = ss.str();
            Preset p;
            PresetMeta meta;
            p.values = ParamValues::defaults();
            const LoadResult r = loadPreset (text.data(), text.size(), meta, p.values, p.content);
            if (r.status != LoadStatus::ok && r.status != LoadStatus::newer_version)
                continue;
            p.name = meta.name;
            p.stem = std::filesystem::path (e.path).stem().string();
            p.category = meta.category;
            out.push_back (std::move (p));
        }
        std::sort (out.begin(), out.end(), [] (const Preset& a, const Preset& b) { return a.category != b.category ? a.category < b.category : a.name < b.name; });
        return out;
    }();
    return all;
}

const Preset* byName (const char* name)
{
    for (const Preset& p : presets())
        if (p.stem == name)
            return &p;
    return nullptr;
}

const IContentStore* store()
{
    static const DirectoryContentStore s (SYNTHYBOY_TEST_CONTENT_STORE);
    return &s;
}

std::unique_ptr<IEngine> makeEngine()
{
    auto e = createEngine();
    Quality q = qualityForTier (Tier::low);   // the Key 61 profile
    q.realtime = false;
    e->prepare (kSr, kBlock, q);
    e->setContentStore (store());
    return e;
}

/** What a shell does for a preset: the values, the content, then beginPreset. */
void applyPreset (IEngine& e, const Preset& p)
{
    e.setPresetParams (p.values);
    e.setContent (p.content);
    e.readyContent();
    e.beginPreset();
}

Event noteEvent (Event::Type type, int key, float velocity, int frame = 0)
{
    Event ev;
    ev.frame = frame;
    ev.type = type;
    ev.key = static_cast<int16_t> (key);
    ev.value = type == Event::NoteOn ? velocity : 0.0f;
    ev.noteId = type == Event::NoteOn ? key : -1;
    return ev;
}

struct Audio
{
    std::vector<float> l, r;
    void append (const float* a, const float* b, int n) { l.insert (l.end(), a, a + n); r.insert (r.end(), b, b + n); }
};

/** Renders `frames` (a multiple of kBlock) with the events (absolute frames, sorted) into `out`. */
void run (IEngine& e, const std::vector<Event>& events, int frames, Audio& out)
{
    std::vector<float> l (kBlock), r (kBlock);
    size_t ei = 0;
    for (int b = 0; b < frames / kBlock; ++b)
    {
        std::vector<Event> local;
        while (ei < events.size() && events[ei].frame < (b + 1) * kBlock)
        {
            Event ev = events[ei++];
            ev.frame -= b * kBlock;
            local.push_back (ev);
        }
        e.process (local.empty() ? nullptr : local.data(), static_cast<int> (local.size()), l.data(), r.data(), kBlock);
        out.append (l.data(), r.data(), kBlock);
    }
}

/** Silent blocks until the engine has swapped the state of the last beginPreset, then `settle` more: every render below starts at the same distance from the swap. Returns false if no swap came. */
bool settleAfterSwap (IEngine& e, uint32_t swapsBefore, int settle = 4)
{
    std::vector<float> l (kBlock), r (kBlock);
    for (int b = 0; b < 200; ++b)
    {
        e.process (nullptr, 0, l.data(), r.data(), kBlock);
        if (e.presetSwaps() != swapsBefore)
        {
            for (int s = 0; s < settle; ++s)
                e.process (nullptr, 0, l.data(), r.data(), kBlock);
            return true;
        }
    }
    return false;
}

constexpr int kProbeKey = 57;
constexpr float kProbeVelocity = 100.0f / 127.0f;
constexpr int kProbeFrames = 48000 + 24000;   // 1 s held, 0.5 s release

/** The reference note: the render of kProbeKey after the swap of the last apply. */
Audio probeNote (IEngine& e)
{
    Audio a;
    run (e, { noteEvent (Event::NoteOn, kProbeKey, kProbeVelocity), noteEvent (Event::NoteOff, kProbeKey, 0.0f, 48000) }, kProbeFrames, a);
    return a;
}

/** Plays `count` short notes (the last one still held when this returns), so the counters and the free running state of the engine have moved. */
void playNotes (IEngine& e, int count)
{
    Audio sink;
    std::vector<Event> ev;
    for (int i = 0; i < count; ++i)
    {
        const int key = 36 + (i * 7) % 48;
        ev.push_back (noteEvent (Event::NoteOn, key, 0.4f + 0.012f * static_cast<float> (i % 40), i * 1920));
        if (i + 1 < count)
            ev.push_back (noteEvent (Event::NoteOff, key, 0.0f, i * 1920 + 1280));
    }
    run (e, ev, ((count * 1920 + 1920) / kBlock + 1) * kBlock, sink);
}

bool identical (const Audio& a, const Audio& b)
{
    return a.l.size() == b.l.size() && a.l == b.l && a.r == b.r;
}

double rms (const Audio& a, size_t from, size_t to)
{
    double s = 0.0;
    for (size_t i = from; i < to; ++i)
        s += static_cast<double> (a.l[i]) * a.l[i] + static_cast<double> (a.r[i]) * a.r[i];
    return std::sqrt (s / (2.0 * static_cast<double> (to - from)));
}
} // namespace

// ---- Part A -----------------------------------------------------------------------------------------------------------------------------------------------------------------------

TEST (preset_sounds_the_same_fresh_after_one_note_and_after_fifty_notes_and_another_preset)
{
    // eight sounds of different kinds and one of every category
    std::vector<const Preset*> chosen;
    for (const char* n : { "sunday_slippers", "rubber_hammer", "haunted_carousel", "pinball_rain", "lonely_lighthouse", "blanket_fort", "glass_monastery", "night_bus" })
    {
        const Preset* p = byName (n);
        CHECK (p != nullptr);
        if (p != nullptr)
            chosen.push_back (p);
    }
    std::set<std::string> seen;
    for (const Preset& p : presets())
        if (seen.insert (p.category).second)
            chosen.push_back (&p);
    CHECK (presets().size() >= 8);
    const Preset& other = *byName ("pinball_rain");
    const Preset& third = *byName ("blanket_fort");
    int differing = 0;
    for (const Preset* p : chosen)
    {
        auto fresh = makeEngine();
        applyPreset (*fresh, *p);
        CHECK (settleAfterSwap (*fresh, 0));
        const Audio a = probeNote (*fresh);

        auto one = makeEngine();
        applyPreset (*one, *p);
        CHECK (settleAfterSwap (*one, 0));
        Audio sink;
        run (*one, { noteEvent (Event::NoteOn, 64, 0.8f), noteEvent (Event::NoteOff, 64, 0.0f, 14400) }, 28800, sink);
        const uint32_t oneBefore = one->presetSwaps();
        applyPreset (*one, *p);
        CHECK (settleAfterSwap (*one, oneBefore));
        const Audio b = probeNote (*one);
        auto fifty = makeEngine();
        applyPreset (*fifty, p == &third ? other : third);
        CHECK (settleAfterSwap (*fifty, 0));
        playNotes (*fifty, 50);
        const uint32_t before = fifty->presetSwaps();
        applyPreset (*fifty, *p);
        CHECK (settleAfterSwap (*fifty, before));
        const Audio c = probeNote (*fifty);

        const bool ok = identical (a, b) && identical (a, c);
        if (! ok)
        {
            ++differing;
            std::printf ("    %s / %s: fresh vs one note %s, fresh vs fifty notes %s\n", p->category.c_str(), p->name.c_str(), identical (a, b) ? "same" : "DIFFERENT", identical (a, c) ? "same" : "DIFFERENT");
        }
    }
    CHECK_MSG (differing == 0, "every preset renders bit-identical fresh, after one note and after fifty notes plus another preset");
}

TEST (first_note_after_a_load_has_the_level_of_the_same_note_after_silence)
{
    const Preset* p = byName ("rubber_hammer");
    CHECK (p != nullptr);
    if (p == nullptr)
        return;
    auto e = makeEngine();
    applyPreset (*e, *p);
    Audio a;
    const int blockEnd = 2 * kBlock;   // the first block starts the swap, the note follows at once
    run (*e, { noteEvent (Event::NoteOn, 36, 64.0f / 127.0f, blockEnd), noteEvent (Event::NoteOff, 36, 0.0f, blockEnd + 24000) }, blockEnd + 48000, a);
    Audio gap;
    run (*e, {}, 48000, gap);   // 1 s of silence
    Audio b;
    run (*e, { noteEvent (Event::NoteOn, 36, 64.0f / 127.0f), noteEvent (Event::NoteOff, 36, 0.0f, 24000) }, 48000, b);
    const double first = rms (a, static_cast<size_t> (blockEnd), static_cast<size_t> (blockEnd) + 19200);
    const double later = rms (b, 0, 19200);
    const double diffDb = 20.0 * std::log10 (std::max (first, 1.0e-12) / std::max (later, 1.0e-12));
    std::printf ("    Rubber Hammer, v64, first 400 ms: first note %.3f dB, later note %.3f dB, difference %.4f dB\n", 20.0 * std::log10 (first), 20.0 * std::log10 (later), diffDb);
    CHECK_MSG (first > 1.0e-4 && std::fabs (diffDb) < 0.1, "the first note after a load is as loud as the same note played later (0.1 dB)");
}

// ---- Part B -----------------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace
{
double maxStep (const std::vector<float>& x, size_t from, size_t to)
{
    double m = 0.0;
    for (size_t i = std::max<size_t> (from, 1); i < to; ++i)
        m = std::max (m, static_cast<double> (std::fabs (x[i] - x[i - 1])));
    return m;
}

double peakOf (const std::vector<float>& x, size_t from, size_t to)
{
    double m = 0.0;
    for (size_t i = from; i < to; ++i)
        m = std::max (m, static_cast<double> (std::fabs (x[i])));
    return m;
}

const std::vector<Event>& heldChord()
{
    static const std::vector<Event> chord = { noteEvent (Event::NoteOn, 48, 1.0f), noteEvent (Event::NoteOn, 55, 1.0f), noteEvent (Event::NoteOn, 60, 1.0f), noteEvent (Event::NoteOn, 64, 1.0f) };
    return chord;
}
} // namespace

constexpr double kRampTolerance = 3.0e-5;   // -90 dB under the peak of the sound: the rounding of the ramp, at any preset level

TEST (preset_change_while_a_chord_is_held_has_no_jump_and_the_old_preset_sounds_until_the_swap)
{
    const int fade = static_cast<int> (std::lround (kSr * synth::kPresetFadeSeconds));
    const std::pair<const char*, const char*> pairs[] = { { "sunday_slippers", "rubber_hammer" }, { "glass_monastery", "blanket_fort" }, { "lonely_lighthouse", "haunted_carousel" } };
    for (const auto& pr : pairs)
    {
        const Preset* a = byName (pr.first);
        const Preset* b = byName (pr.second);
        CHECK (a != nullptr && b != nullptr);
        if (a == nullptr || b == nullptr)
            continue;
        const int before = 12000 / kBlock * kBlock, after = 12288;   // the chord sounds 0.25 s, the switch is called, 0.256 s follow

        // the same chord on the old preset without a switch: what the old preset sounds like
        auto reference = makeEngine();
        applyPreset (*reference, *a);
        Audio ref;
        std::vector<Event> ev = heldChord();
        run (*reference, ev, before + after, ref);

        auto e = makeEngine();
        applyPreset (*e, *a);
        Audio out;
        run (*e, ev, before, out);
        const uint32_t swaps = e->presetSwaps();
        applyPreset (*e, *b);
        size_t swapAt = 0;   // the first sample of the block in which the swap happened
        {
            std::vector<float> l (kBlock), r (kBlock);
            for (int blk = 0; blk < after / kBlock; ++blk)
            {
                e->process (nullptr, 0, l.data(), r.data(), kBlock);
                if (swapAt == 0 && e->presetSwaps() != swaps)
                    swapAt = out.l.size();
                out.append (l.data(), r.data(), kBlock);
            }
        }
        CHECK (swapAt != 0);
        const size_t start = static_cast<size_t> (before);

        // (3) the old preset sounds until the swap block: the samples before it equal the reference up to the fade, which scales them
        const size_t fadeEnd = start + static_cast<size_t> (fade);
        bool oldUntilFade = true;
        double rampError = 0.0;   // the largest distance from the ideal ramp, against the peak of the old sound (the ramp is a running float sum)
        const double level = std::max (peakOf (ref.l, start, fadeEnd), peakOf (ref.r, start, fadeEnd));
        for (size_t i = start; i < fadeEnd; ++i)
        {
            const double g = static_cast<double> (fadeEnd - i) / fade;   // the ramp: gain at sample i
            rampError = std::max ({ rampError, std::fabs (out.l[i] - g * ref.l[i]) / level, std::fabs (out.r[i] - g * ref.r[i]) / level });
        }
        std::printf ("    %s: distance from the ramp %.2e of the peak %.3f\n", pr.first, rampError, level);
        oldUntilFade = rampError <= kRampTolerance;
        for (size_t i = 0; i < start; ++i)
            oldUntilFade = oldUntilFade && out.l[i] == ref.l[i] && out.r[i] == ref.r[i];
        CHECK_MSG (oldUntilFade, "the old preset sounds unchanged until the fade, which only scales it");
        CHECK_MSG (swapAt >= fadeEnd - static_cast<size_t> (kBlock) && swapAt <= fadeEnd + 2 * kBlock, "the swap comes at the first block start after the ramp");
        double tail = 0.0;
        for (size_t i = fadeEnd; i < out.l.size(); ++i)
            tail = std::max ({ tail, static_cast<double> (std::fabs (out.l[i])), static_cast<double> (std::fabs (out.r[i])) });
        CHECK_MSG (tail == 0.0, "after the ramp the held keys of the old preset make no sound in the new one");

        // (1) no sample step above the largest step of the old sound plus what the ramp adds (peak / ramp length)
        for (int ch = 0; ch < 2; ++ch)
        {
            const std::vector<float>& x = ch == 0 ? out.l : out.r;
            const std::vector<float>& y = ch == 0 ? ref.l : ref.r;
            const double bound = maxStep (y, 1, start + static_cast<size_t> (fade) + 2) + peakOf (y, start, fadeEnd) / fade + 1.0e-6;
            const double got = maxStep (x, 1, x.size());
            std::printf ("    %s -> %s, channel %d: largest step %.5f, bound %.5f (ramp %d samples)\n", pr.first, pr.second, ch, got, bound, fade);
            CHECK_MSG (got <= bound, "no sample-to-sample jump above the bound from the ramp length and the level");
        }
    }
}

TEST (preset_fade_fences_deferred_notes_after_a_restart_or_lost_release)
{
    for (bool overflow : { false, true })
    {
        auto engine = makeEngine();
        Preset preset {};
        preset.values = ParamValues::defaults();
        applyPreset (*engine, preset);
        Audio lead;
        run (*engine, { noteEvent (Event::NoteOn, 48, 1.0f) }, 8 * kBlock, lead);
        CHECK_MSG (peakOf (lead.l, 0, lead.l.size()) > 1.0e-3, "the old preset needs a fade");
        const auto swaps = engine->presetSwaps();
        applyPreset (*engine, preset);
        std::vector<Event> prior { noteEvent (Event::NoteOn, 60, 1.0f) };
        if (overflow)
        {
            Event wheel;
            wheel.type = Event::ModWheel;
            prior.resize (synthyboy::synth::kPresetDeferredEvents, wheel);
        }
        Audio changing;
        run (*engine, prior, kBlock, changing);
        CHECK_EQ (engine->presetSwaps(), swaps);
        auto boundary = noteEvent (Event::NoteOff, 60, 0.0f);
        if (! overflow)
        {
            boundary.type = Event::AllNotesOff;
            boundary.channel = -1;
            boundary.value = 1.0f;
        }
        run (*engine, { boundary, noteEvent (Event::NoteOn, 72, 1.0f) }, kBlock, changing);
        CHECK (settleAfterSwap (*engine, swaps));
        VoiceStats stats;
        engine->voiceStats (stats);
        CHECK_EQ (stats.heldKeys, 1);
        CHECK_EQ (stats.lowestHeld, 72);
        CHECK_EQ (stats.highestHeld, 72);
    }
}

TEST (first_note_after_a_switch_is_bit_identical_to_the_preset_loaded_fresh)
{
    const Preset* a = byName ("sunday_slippers");
    const Preset* b = byName ("glass_monastery");
    CHECK (a != nullptr && b != nullptr);
    if (a == nullptr || b == nullptr)
        return;
    auto fresh = makeEngine();
    applyPreset (*fresh, *b);
    CHECK (settleAfterSwap (*fresh, 0));
    const Audio want = probeNote (*fresh);

    auto e = makeEngine();
    applyPreset (*e, *a);
    Audio sink;
    run (*e, heldChord(), 24000, sink);
    const uint32_t swaps = e->presetSwaps();
    applyPreset (*e, *b);
    CHECK (settleAfterSwap (*e, swaps));
    const Audio got = probeNote (*e);
    CHECK_MSG (identical (want, got), "the first note after the switch equals the same note on the preset loaded fresh");

    // the note that is pressed during the swap window is not lost: it plays in the new preset (a few ms later)
    auto d = makeEngine();
    applyPreset (*d, *a);
    Audio sink2;
    run (*d, heldChord(), 24000, sink2);
    applyPreset (*d, *b);
    Audio during;
    run (*d, { noteEvent (Event::NoteOn, kProbeKey, kProbeVelocity, 0) }, 24000, during);
    CHECK_MSG (peakOf (during.l, 4000, 24000) > 1.0e-3, "a note pressed while the change is under way sounds in the new preset");
    CHECK (static_cast<synth::SynthEngine&> (*d).presetEventsDropped() == 0);
}

TEST (preset_change_with_nothing_sounding_swaps_at_the_next_block)
{
    auto e = makeEngine();
    const Preset& p = *byName ("sunday_slippers");
    applyPreset (*e, p);
    std::vector<float> l (kBlock), r (kBlock);
    e->process (nullptr, 0, l.data(), r.data(), kBlock);
    CHECK (e->presetSwaps() == 1);
    applyPreset (*e, p);
    e->process (nullptr, 0, l.data(), r.data(), kBlock);
    CHECK_MSG (e->presetSwaps() == 2, "silence needs no ramp: the swap is at the start of the next block");
}

TEST (every_effect_restarts_as_on_a_fresh_engine)
{
    // each effect alone, on the default patch: loaded again after a note, it renders bit-identical to the first load (the effect module's reset restores everything a new module has)
    int failures = 0;
    for (const char* fx : { "chorus", "compressor", "delay", "distortion", "eq", "filter", "flanger", "phaser", "reverb", "hyperdim", "utility", "bode", "convolve" })
    {
        const std::string key = std::string (fx) + ".on";
        const ParamInfo* on = findParamByKey (key.c_str());
        if (on == nullptr)
        {
            std::printf ("    no key %s\n", key.c_str());
            continue;
        }
        Preset p;
        p.values = ParamValues::defaults();
        p.values.plain[on - paramTable()] = 1.0f;
        auto fresh = makeEngine();
        applyPreset (*fresh, p);
        CHECK (settleAfterSwap (*fresh, 0));
        const Audio a = probeNote (*fresh);
        auto again = makeEngine();
        applyPreset (*again, p);
        CHECK (settleAfterSwap (*again, 0));
        Audio sink;
        run (*again, { noteEvent (Event::NoteOn, 64, 0.8f), noteEvent (Event::NoteOff, 64, 0.0f, 14400) }, 28800, sink);
        const uint32_t before = again->presetSwaps();
        applyPreset (*again, p);
        CHECK (settleAfterSwap (*again, before));
        const Audio b = probeNote (*again);
        if (! identical (a, b))
        {
            ++failures;
            std::printf ("    effect %s does not restart bit-identical\n", fx);
        }
    }
    CHECK_MSG (failures == 0, "every effect restarts as on a fresh engine");
}

// ---- the stage and request counters -----------------------------------------------------------------------------------------------------------------------------------------------

namespace
{
/** RMS of the held part of the probe note with the master volume set to `db` as a plain parameter change. */
double probeLevelAt (IEngine& e, float db)
{
    e.setParam (kParamMasterVolume, db);
    std::vector<float> l (kBlock), r (kBlock);
    for (int s = 0; s < 200; ++s)   // 0.5 s: the volume follows its parameter with a time constant of 5000 samples
        e.process (nullptr, 0, l.data(), r.data(), kBlock);
    const Audio a = probeNote (e);
    return rms (a, 4800, 43200);
}

/** True if a parameter set after the load reaches the audio: the probe note is clearly quieter at -30 dB than at 0 dB. */
bool parametersReachTheAudio (IEngine& e)
{
    const double loud = probeLevelAt (e, 0.0f);
    const double quiet = probeLevelAt (e, -30.0f);
    return loud > 1.0e-4 && quiet < loud * 0.1;
}
} // namespace

// setPresetParams () and beginPreset () are counted separately. A load that stages twice before its request, or a load that staged and never
// requested (it failed between the two calls), must not leave the audio thread holding the old parameter snapshot for good.
TEST (a_stage_without_its_own_request_does_not_freeze_the_parameters)
{
    const Preset& p = *byName ("sunday_slippers");
    std::vector<float> l (kBlock), r (kBlock);

    // two stages, one request
    {
        auto e = makeEngine();
        e->process (nullptr, 0, l.data(), r.data(), kBlock);
        const uint32_t swaps = e->presetSwaps();
        e->setPresetParams (p.values);
        e->setPresetParams (p.values);
        e->setContent (p.content);
        e->readyContent();
        e->beginPreset();
        CHECK (settleAfterSwap (*e, swaps));
        CHECK_EQ (e->presetSwaps(), swaps + 1u);
        CHECK_MSG (parametersReachTheAudio (*e), "two stages and one request: a later parameter change is heard");
    }

    // a stage whose request never came, then a complete load
    {
        auto e = makeEngine();
        e->process (nullptr, 0, l.data(), r.data(), kBlock);
        const uint32_t swaps = e->presetSwaps();
        e->setPresetParams (p.values);
        for (int b = 0; b < 4; ++b)
            e->process (nullptr, 0, l.data(), r.data(), kBlock);
        CHECK_EQ (e->presetSwaps(), swaps);   // a stage alone swaps nothing
        applyPreset (*e, p);
        CHECK (settleAfterSwap (*e, swaps));
        CHECK_EQ (e->presetSwaps(), swaps + 1u);
        CHECK_MSG (parametersReachTheAudio (*e), "a stage without a request, then a complete load: a later parameter change is heard");
    }

}

TEST (preset_swap_forgets_the_captured_per_voice_phases)
{
    // Phase Memory Per Voice captures the start phase of its first note; the capture belongs to the preset: after a swap the first note starts like on a fresh engine
    auto preset = [] (float phase) {
        Preset p;
        p.values = ParamValues::defaults();
        auto set = [&p] (const char* key, float v) { p.values.plain[findParamByKey (key) - paramTable()] = v; };
        set ("osc1.phase_memory", 2.0f);
        set ("osc1.random_phase", 0.0f);
        set ("osc1.phase", phase);
        return p;
    };
    const Preset first = preset (90.0f), second = preset (270.0f);
    auto fresh = makeEngine();
    applyPreset (*fresh, second);
    CHECK (settleAfterSwap (*fresh, 0));
    const Audio expected = probeNote (*fresh);
    auto swapped = makeEngine();
    applyPreset (*swapped, first);
    CHECK (settleAfterSwap (*swapped, 0));
    (void) probeNote (*swapped);   // captures the phase of the first preset
    const uint32_t before = swapped->presetSwaps();
    applyPreset (*swapped, second);
    CHECK (settleAfterSwap (*swapped, before));
    CHECK_MSG (identical (expected, probeNote (*swapped)), "the first note after the swap starts with the phase of the new preset");
}
