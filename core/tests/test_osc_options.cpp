// SynthyBoy - engine tests: the oscillator options the pages of the type "OSCILLATOR OPTIONS" write: fixed pitch, transpose snap, key fold, key warp, phase memory, phase legato.
// Each has a test of what it does, and the default of each renders the bits of the option set to a value that changes nothing (two renders of the same run).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/state.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;
constexpr int kBlock = 256;

struct Out
{
    std::vector<float> l, r;
};

struct Note
{
    int at, off, key;   // sample of the note on, of the note off (-1: never), key
};

static float sRigVoiceCountAlpha = synthyboy::kVoiceCountAlphaDefault;

struct Rig
{
    std::unique_ptr<IEngine> e;
    Rig()
    {
        e = createEngine();
        synthyboy::setVoiceCountAlpha (*e, sRigVoiceCountAlpha);
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, kBlock, qualityForTier (Tier::high));
        set ("filter1.on", 0.0f);
        set ("master.volume", 0.0f);
        set ("env1.attack", 0.0f);
        set ("env1.sustain", 100.0f);
        set ("env1.release", 10.0f);
        set ("osc1.random_phase", 0.0f);
        set ("osc1.level", 80.0f);
        set ("osc1.wavetable", 0.0f);   // Sine
        set ("osc1.unison.voices", 1.0f);
    }
    void set (const char* key, float v)
    {
        const ParamInfo* p = findParamByKey (key);
        CHECK (p != nullptr);
        if (p != nullptr)
            e->setParam (p->id, v);
    }
    /** Renders `total` samples (a multiple of the block) with the notes; the events sit at the start of the block they fall in. */
    Out render (const std::vector<Note>& notes, int total)
    {
        Out o;
        o.l.assign (static_cast<size_t> (total), 0.0f);
        o.r.assign (static_cast<size_t> (total), 0.0f);
        for (int pos = 0; pos < total; pos += kBlock)
        {
            Event ev[8];
            int ne = 0;
            for (const Note& n : notes)
            {
                if (n.at >= pos && n.at < pos + kBlock && ne < 8)
                    ev[ne++] = sbtest::noteOn (n.at - pos, n.key, 1.0f);
                if (n.off >= pos && n.off < pos + kBlock && ne < 8)
                    ev[ne++] = sbtest::noteOff (n.off - pos, n.key);
            }
            e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, kBlock);
        }
        return o;
    }
};

/** The frequency of a (nearly) sine signal from its rising zero crossings in [a, b). */
double frequencyOf (const std::vector<float>& x, size_t a, size_t b)
{
    double first = -1.0, last = -1.0;
    int n = 0;
    for (size_t i = a + 1; i < b; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = static_cast<double> (i - 1) + static_cast<double> (-x[i - 1]) / static_cast<double> (x[i] - x[i - 1]);
            if (first < 0.0)
                first = t;
            last = t;
            ++n;
        }
    return n >= 3 ? (n - 1) * kSr / (last - first) : 0.0;
}
double hzOfKey (double key) { return 440.0 * std::pow (2.0, (key - 69.0) / 12.0); }
double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b; ++i)
        s += static_cast<double> (x[i]) * x[i];
    return std::sqrt (s / static_cast<double> (b - a));
}

using Settings = std::vector<std::pair<const char*, float>>;

/** One scenario of the default test: the rig with `base`, then `extra`, rendering `notes`. */
Out renderWith (const Settings& base, const Settings& extra, const std::vector<Note>& notes, int total)
{
    Rig r;
    for (const auto& kv : base)
        r.set (kv.first, kv.second);
    for (const auto& kv : extra)
        r.set (kv.first, kv.second);
    return r.render (notes, total);
}

bool sameBits (const Out& a, const Out& b)
{
    return a.l.size() == b.l.size() && a.r.size() == b.r.size() && std::memcmp (a.l.data(), b.l.data(), a.l.size() * 4) == 0
           && std::memcmp (a.r.data(), b.r.data(), a.r.size() * 4) == 0;
}
} // namespace

/** The defaults of the options are the plain oscillator: each option at its default renders the very bits of the same option set to a value that by its own definition changes nothing in
    the scenario (osc_options.h, voice.cpp): Transpose Snap off = snapping into all twelve pitch classes (an integer transpose is in the scale already); any Fixed Pitch for an oscillator with pitch
    tracking; Key Fold and Key Warp off = on with the full key range (no key is outside it). Both renders are made in
    the same run, so the comparison holds on every platform and compiler. A tracked oscillator plays the key's equal tempered pitch (within 1 %, the zero crossing estimate's resolution). */
TEST (osc_options_defaults_keep_the_render_bit_identical)
{
    const Settings saw = { { "osc1.wavetable", 1.0f }, { "osc1.unison.voices", 3.0f }, { "osc1.random_phase", 100.0f } };
    const Settings two = { { "osc2.on", 1.0f }, { "osc2.level", 70.0f }, { "osc2.pitch_coarse", 7.0f }, { "osc2.wavetable", 1.0f }, { "osc1.transpose", 5.0f },
                           { "osc1.warp.type", 1.0f }, { "osc1.warp.amount", 60.0f } };
    const Settings legato = { { "master.legato", 1.0f }, { "osc1.wavetable", 1.0f } };
    const std::vector<Note> twoNotes = { { 0, 20000, 57 }, { 4096, 24000, 64 } }, legatoNotes = { { 0, 30000, 60 }, { 7168, 30000, 67 } };
    struct Case
    {
        const char* what;
        const Settings* base;
        Settings inert;
        const std::vector<Note>* notes;
    };
    const Case cases[] = {
        { "transpose snap: all 12 pitch classes, saw", &saw, { { "osc1.transpose_snap", 4095.0f } }, &twoNotes },
        { "transpose snap: all 12 pitch classes, two oscillators (transpose 5)", &two, { { "osc1.transpose_snap", 4095.0f }, { "osc2.transpose_snap", 4095.0f } }, &twoNotes },
        { "transpose snap: all 12 pitch classes, poly legato", &legato, { { "osc1.transpose_snap", 4095.0f } }, &legatoNotes },
        { "fixed pitch 30, tracked", &saw, { { "osc1.fixed_pitch", 30.0f } }, &twoNotes },
        { "key fold and key warp on, full key range", &two, { { "osc1.map.key_fold", 1.0f }, { "osc1.map.key_warp", 1.0f }, { "osc2.map.key_fold", 1.0f }, { "osc2.map.key_warp", 1.0f } }, &twoNotes },
    };
    for (const Case& c : cases)
    {
        const Out plain = renderWith (*c.base, {}, *c.notes, 32768), inert = renderWith (*c.base, c.inert, *c.notes, 32768);
        const bool same = sameBits (plain, inert);
        if (!same)
            std::printf ("    differs: %s\n", c.what);
        CHECK (rms (plain.l, 4096, 16384) > 1.0e-3);
        CHECK (same);
    }
    // the plain tracked sine plays the key
    const Out sine = renderWith ({}, {}, { { 0, -1, 57 } }, 16384);
    CHECK (std::fabs (frequencyOf (sine.l, 4096, 16384) / hzOfKey (57) - 1.0) < 0.01);
}

namespace
{
int choiceIndex (const char* key, const char* label)
{
    const ParamInfo* p = findParamByKey (key);
    if (p == nullptr || p->choices == nullptr)
        return -1;
    for (int i = 0; i < p->numChoices; ++i)
        if (std::strcmp (p->choices[i], label) == 0)
            return i;
    return -1;
}
double maxDiff (const Out& a, const Out& b, size_t from, size_t to)
{
    double m = 0.0;
    for (size_t i = from; i < to; ++i)
        m = std::max ({ m, std::fabs (static_cast<double> (a.l[i] - b.l[i])), std::fabs (static_cast<double> (a.r[i] - b.r[i])) });
    return m;
}
}

TEST (osc_fixed_pitch_is_the_note_of_an_oscillator_without_pitch_tracking)
{
    auto hz = [] (const char* fixed, int key) {
        Rig r;
        r.set ("osc1.pitch_track", 0.0f);
        if (fixed != nullptr)
            r.set ("osc1.fixed_pitch", static_cast<float> (std::atof (fixed)));
        const Out o = r.render ({ { 0, -1, key } }, 49152);
        return frequencyOf (o.l, 4096, 49152);
    };
    CHECK (std::fabs (hz (nullptr, 40) / hzOfKey (0) - 1.0) < 0.01);   // no fixed note (the default): MIDI note 0, whatever the key
    CHECK (std::fabs (hz ("72", 40) / hzOfKey (72) - 1.0) < 0.01);
    CHECK (std::fabs (hz ("72", 90) / hzOfKey (72) - 1.0) < 0.01);       // and the key changes nothing
    CHECK (std::fabs (hz ("48", 40) / hzOfKey (48) - 1.0) < 0.01);
    // with the pitch tracking on the fixed pitch is not used
    Rig r;
    r.set ("osc1.fixed_pitch", 72.0f);
    CHECK (std::fabs (frequencyOf (r.render ({ { 0, -1, 55 } }, 16384).l, 4096, 16384) / hzOfKey (55) - 1.0) < 0.01);
}

TEST (osc_transpose_snap_moves_the_transpose_into_the_scale)
{
    auto hz = [] (int mask, int transpose, int key) {
        Rig r;
        r.set ("osc1.transpose_snap", static_cast<float> (mask));
        r.set ("osc1.transpose", static_cast<float> (transpose));
        const Out o = r.render ({ { 0, -1, key } }, 16384);
        return frequencyOf (o.l, 4096, 16384);
    };
    const int scale = 1 | (1 << 7);   // the notes 0 and 7 of the octave
    CHECK (std::fabs (hz (0, 5, 60) / hzOfKey (65) - 1.0) < 0.01);        // no snap: as it is
    CHECK (std::fabs (hz (scale, 5, 60) / hzOfKey (67) - 1.0) < 0.01);    // 5 is nearer to 7 than to 0
    CHECK (std::fabs (hz (scale, 2, 60) / hzOfKey (60) - 1.0) < 0.01);    // 2 is nearer to 0
    CHECK (std::fabs (hz (scale, 10, 60) / hzOfKey (67 + 0) - 1.0) > 0.005 && std::fabs (hz (scale, 10, 60) / hzOfKey (72) - 1.0) < 0.01);   // 10: the octave (12) is nearer than 7
    CHECK (std::fabs (hz (scale, -5, 60) / hzOfKey (55) - 1.0) < 0.01);   // -5 is the 7 of the octave below
    // global: the played note itself is snapped to the scale: key 61 + transpose 0 -> 60 (the scale has C and G)
    const int globalScale = scale | (1 << 12);
    CHECK (std::fabs (hz (globalScale, 0, 61) / hzOfKey (60) - 1.0) < 0.01);
    CHECK (std::fabs (hz (globalScale, 0, 66) / hzOfKey (67) - 1.0) < 0.01);
    CHECK (std::fabs (hz (scale, 0, 61) / hzOfKey (61) - 1.0) < 0.01);    // local: the transpose is 0 and the key stays
}

TEST (osc_key_fold_plays_the_notes_outside_the_range_inside_it)
{
    auto render = [] (int lo, int hi, bool fold, int key) {
        Rig r;
        r.set ("osc1.map.key_low", static_cast<float> (lo));
        r.set ("osc1.map.key_high", static_cast<float> (hi));
        r.set ("osc1.map.key_fold", fold ? 1.0f : 0.0f);
        return r.render ({ { 0, -1, key } }, 20480);
    };
    CHECK (rms (render (36, 47, false, 60).l, 4096, 20480) < 1.0e-6);     // outside the range and no fold: silent
    const Out folded = render (36, 47, true, 60);
    CHECK (rms (folded.l, 4096, 20480) > 0.1);
    CHECK (std::fabs (frequencyOf (folded.l, 4096, 20480) / hzOfKey (36) - 1.0) < 0.01);   // 60 folds down two octaves to 36
    CHECK (std::fabs (frequencyOf (render (36, 47, true, 20).l, 4096, 20480) / hzOfKey (32 + 12) - 1.0) < 0.02);   // 20 folds up to 44
    CHECK (maxDiff (render (36, 47, true, 40), render (36, 47, false, 40), 0, 20480) == 0.0);   // a note inside the range is not touched
    CHECK (rms (render (36, 41, true, 60).l, 4096, 20480) < 1.0e-6);       // a range narrower than an octave cannot take it: no fold
}

TEST (osc_key_warp_keeps_an_oscillator_out_of_its_range_running_as_a_warp_source)
{
    const int fm = choiceIndex ("osc1.warp.type", "FM Linear from Osc 2");
    const int none = choiceIndex ("osc2.destination", "None");
    CHECK (fm > 0 && none >= 0);
    auto render = [&] (int osc2High, bool keyWarp, bool osc2Silent) {
        Rig r;
        r.set ("osc1.warp.type", static_cast<float> (fm));
        r.set ("osc1.warp.amount", 80.0f);
        r.set ("osc2.on", 1.0f);
        r.set ("osc2.level", 90.0f);
        r.set ("osc2.wavetable", 0.0f);
        r.set ("osc2.pitch_coarse", 7.0f);
        r.set ("osc2.map.key_high", static_cast<float> (osc2High));
        r.set ("osc2.map.key_warp", keyWarp ? 1.0f : 0.0f);
        if (osc2Silent)
            r.set ("osc2.destination", static_cast<float> (none));
        return r.render ({ { 0, -1, 60 } }, 12288);
    };
    const Out plain = render (50, false, false);          // osc 2 out of range, nothing warps
    const Out reference = render (127, false, true);      // osc 2 in range but routed nowhere: osc 1 warped by a signal nobody hears
    const Out warp = render (50, true, false);            // osc 2 out of range with Key Warp
    CHECK (maxDiff (warp, reference, 2048, 12288) < 1.0e-5);
    CHECK (maxDiff (warp, plain, 2048, 12288) > 0.05);
    CHECK (rms (plain.l, 2048, 12288) > 0.1);
}

TEST (osc_phase_memory_contiguous_continues_with_the_phase_of_the_previous_note)
{
    // The test subtracts a single-note render from a two-note render:
    // set voice-count alpha to 0.0f so the first voice is not attenuated in the two-note render.
    struct ScopedAlpha {
        ScopedAlpha() { sRigVoiceCountAlpha = 0.0f; }
        ~ScopedAlpha() { sRigVoiceCountAlpha = synthyboy::kVoiceCountAlphaDefault; }
    } scopedAlpha;
    const int t2 = 256 * 22;
    auto pair = [&] (int memory) {
        Rig r;
        r.set ("osc1.phase_memory", static_cast<float> (memory));
        r.set ("osc1.phase", 0.0f);
        r.set ("osc1.random_phase", 0.0f);
        return r.render ({ { 0, -1, 60 }, { t2, -1, 72 } }, 8192);
    };
    auto firstAlone = [&] {
        Rig r;
        r.set ("osc1.random_phase", 0.0f);
        return r.render ({ { 0, -1, 60 } }, 8192);
    };
    auto minus = [] (Out a, const Out& b) { for (size_t i = 0; i < a.l.size(); ++i) { a.l[i] -= b.l[i]; a.r[i] -= b.r[i]; } return a; };
    const Out one = firstAlone();
    auto corr = [&] (const Out& a, const Out& b) {
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (size_t i = static_cast<size_t> (t2) + 100; i < static_cast<size_t> (t2) + 2000; ++i) { ab += static_cast<double> (a.l[i]) * b.l[i]; aa += static_cast<double> (a.l[i]) * a.l[i]; bb += static_cast<double> (b.l[i]) * b.l[i]; }
        return ab / std::sqrt (aa * bb);
    };
    // the first note is at 261.6 Hz and has PHASE 0: its phase when the second note starts
    const double expect = std::fmod (hzOfKey (60) / kSr * t2, 1.0) * 360.0;
    CHECK (expect > 40.0 && expect < 320.0);
    const Out contiguous = minus (pair (1), one);
    // a second note with PHASE = `deg` from All Voices needs the first note at the same PHASE: it is built so that both notes start at the PHASE `deg` and then the first note's own shift (deg) is
    // removed, so the continuation is compared at the point where the first note is at expect: PHASE of the first note = 0, PHASE of the second = expect
    auto allVoicesAt = [&] (double deg) {
        Rig r;
        r.set ("osc1.phase_memory", 0.0f);
        r.set ("osc1.random_phase", 0.0f);
        // two oscillators would be simpler; here the second note's PHASE is the oscillator's PHASE, so the first note is rendered with the same one and taken out with its own render
        r.set ("osc1.phase", static_cast<float> (deg));
        const Out both = r.render ({ { 0, -1, 60 }, { t2, -1, 72 } }, 8192);
        Rig r2;
        r2.set ("osc1.random_phase", 0.0f);
        r2.set ("osc1.phase", static_cast<float> (deg));
        return minus (both, r2.render ({ { 0, -1, 60 } }, 8192));
    };
    const double cBest = corr (contiguous, allVoicesAt (expect)), cLow = corr (contiguous, allVoicesAt (expect - 40.0)), cHigh = corr (contiguous, allVoicesAt (expect + 40.0)), cZero = corr (contiguous, allVoicesAt (0.0));
    CHECK (cBest > 0.97 && cBest > cLow + 0.05 && cBest > cHigh + 0.05 && cBest > cZero + 0.05);
    // All Voices (the default) starts the second note at PHASE 0
    CHECK (corr (minus (pair (0), one), allVoicesAt (0.0)) > 0.99);
}

TEST (osc_phase_memory_per_voice_starts_every_note_with_phase_and_random)
{
    auto starts = [] (int memory, float random) {
        Rig r;
        r.set ("osc1.phase_memory", static_cast<float> (memory));
        r.set ("osc1.random_phase", random);
        const int gap = 256 * 32;
        const Out o = r.render ({ { 0, 2048, 60 }, { gap, gap + 2048, 60 }, { 2 * gap, 2 * gap + 2048, 60 } }, 3 * gap);
        return std::vector<Out> { Out { std::vector<float> (o.l.begin(), o.l.begin() + 400), {} }, Out { std::vector<float> (o.l.begin() + gap, o.l.begin() + gap + 400), {} },
                                  Out { std::vector<float> (o.l.begin() + 2 * gap, o.l.begin() + 2 * gap + 400), {} } };
    };
    // the very first note of an engine fades in a little; the phase is compared as the correlation of the segments (1 = the same phase)
    auto corr = [] (const Out& a, const Out& b) {
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (size_t i = 100; i < a.l.size(); ++i) { ab += static_cast<double> (a.l[i]) * b.l[i]; aa += static_cast<double> (a.l[i]) * a.l[i]; bb += static_cast<double> (b.l[i]) * b.l[i]; }
        return ab / std::sqrt (aa * bb);
    };
    for (int memory : { 0, 2 })   // All Voices and Per Voice
    {
        const auto plain = starts (memory, 0.0f);
        CHECK (corr (plain[0], plain[1]) > 0.98 && corr (plain[1], plain[2]) > 0.9999);
        const auto random = starts (memory, 100.0f);
        CHECK (corr (random[0], random[1]) < 0.9 && corr (random[1], random[2]) < 0.9);   // the random start phases differ from note to note
    }
}

TEST (master_phase_legato_makes_a_note_continue_the_phase_of_the_previous_note_while_its_key_is_held)
{
    const int t2 = 256 * 22;
    // the switch, previous key held or released
    auto pair = [&] (bool phaseLegato, bool firstReleased) {
        Rig r;
        r.set ("master.phase_legato", phaseLegato ? 1.0f : 0.0f);
        r.set ("osc1.random_phase", 0.0f);
        r.set ("env1.release", 2000.0f);   // the released first note still sounds (a voice that is active but whose key is up)
        return r.render ({ { 0, firstReleased ? t2 - 256 : -1, 60 }, { t2, -1, 72 } }, 8192);
    };
    const Out off = pair (false, false);
    const Out on = pair (true, false);
    CHECK (maxDiff (off, on, 0, static_cast<size_t> (t2)) == 0.0);                    // the first note is the same
    CHECK (maxDiff (off, on, static_cast<size_t> (t2), 8192) > 0.1);                  // the second one starts at another phase
    // the key of the first note is up: nothing to continue
    CHECK (maxDiff (pair (false, true), pair (true, true), 0, 8192) == 0.0);
    // the continued phase is the one the first note has reached: the sine of each voice, fitted after the onset and taken back to the note on, has the same phase there
    Rig single;
    single.set ("osc1.random_phase", 0.0f);
    const Out first = single.render ({ { 0, -1, 60 } }, 8192);
    auto phaseAtNoteOn = [&] (const Out& x, const Out* minus, double hz) {
        double s = 0.0, c = 0.0;
        for (size_t n = static_cast<size_t> (t2) + 500; n < 8192; ++n)
        {
            const double v = static_cast<double> (x.l[n]) - (minus != nullptr ? static_cast<double> (minus->l[n]) : 0.0);
            const double a = 2.0 * 3.14159265358979323846 * hz * (static_cast<double> (n) - t2) / kSr;
            s += v * std::sin (a);
            c += v * std::cos (a);
        }
        return std::atan2 (c, s) * 180.0 / 3.14159265358979323846;
    };
    const double reached = phaseAtNoteOn (first, nullptr, hzOfKey (60));
    CHECK (std::fabs (std::remainder (phaseAtNoteOn (on, &first, hzOfKey (72)) - reached, 360.0)) < 20.0);
    CHECK (std::fabs (std::remainder (phaseAtNoteOn (off, &first, hzOfKey (72)) - reached, 360.0)) > 40.0);   // without it the second note starts at PHASE
}
