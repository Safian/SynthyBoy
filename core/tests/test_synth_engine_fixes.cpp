// SynthyBoy - engine tests: Direct out and the master volume, the Sub MONO switch, the keys the engine claims, and the voice source of a global (effect) modulation.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/modulation.h"
#include "synthyboy/mixer_routing.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;

std::unique_ptr<IEngine> make()
{
    auto e = createEngine();
    e->setParam (kParamMasterPolyphony, 32.0f);
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    return e;
}

void set (IEngine& e, const char* key, float v)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}

float srcChoice (const char* key)
{
    for (size_t i = 0; i < modSourceCount(); ++i)
        if (std::string (modSourceTable()[i].key) == key)
            return static_cast<float> (i + 1);
    return 0.0f;
}

float dstChoice (const char* key)
{
    const ParamInfo* p = findParamByKey (key);
    return p != nullptr ? static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (findParamIndex (p->id)))) : 0.0f;
}

/** A pure sine patch: the first oscillator on a sine, no filter, a short attack and release. */
void sinePatch (IEngine& e)
{
    set (e, "osc1.wavetable", 0);
    set (e, "osc1.level", 100);
    set (e, "filter1.on", 0);
    set (e, "master.volume", 0);
    set (e, "env1.attack", 1);
    set (e, "env1.release", 5);
}

double rms (const std::vector<float>& x, double fromSec, double toSec)
{
    const size_t a = static_cast<size_t> (fromSec * kSr), b = std::min (x.size(), static_cast<size_t> (toSec * kSr));
    double acc = 0.0;
    for (size_t i = a; i < b; ++i)
        acc += static_cast<double> (x[i]) * x[i];
    return std::sqrt (acc / std::max<size_t> (b - a, 1));
}

/** Amplitude of the spectral line at hz (Goertzel over [fromSec, toSec), Hann window). */
double line (const std::vector<float>& x, double fromSec, double toSec, double hz)
{
    const size_t a = static_cast<size_t> (fromSec * kSr), b = std::min (x.size(), static_cast<size_t> (toSec * kSr));
    double re = 0.0, im = 0.0, wsum = 0.0;
    for (size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * static_cast<double> (i - a) / static_cast<double> (b - a));
        const double ph = 2.0 * 3.14159265358979323846 * hz * static_cast<double> (i) / kSr;
        re += w * x[i] * std::cos (ph);
        im -= w * x[i] * std::sin (ph);
        wsum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}

double db (double a, double b) { return 20.0 * std::log10 ((a + 1.0e-12) / (b + 1.0e-12)); }
} // namespace

// Direct out skips the racks, but the master volume still applies to it
TEST (direct_follows_master_volume)
{
    auto level = [] (float masterDb)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.destination", 4); // Direct out
        set (*e, "master.volume", masterDb);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.8 * kSr), 256);
        return rms (r.left, 0.5, 0.75);
    };
    const double l0 = level (0.0f), l12 = level (-12.0f), l30 = level (-30.0f);
    std::printf ("    direct out: master 0 dB rms %.4f, -12 dB %.4f (%.2f dB), -30 dB %.4f (%.2f dB)\n", l0, l12, db (l12, l0), l30, db (l30, l0));
    CHECK (l0 > 0.01);
    CHECK_NEAR (db (l12, l0), -12.0, 0.5);
    CHECK_NEAR (db (l30, l0), -30.0, 0.8);
    // direct.level still scales it on its own
    auto e = make();
    sinePatch (*e);
    set (*e, "osc1.destination", 4);
    set (*e, "direct.level", -6);
    const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.8 * kSr), 256);
    CHECK_NEAR (db (rms (r.left, 0.5, 0.75), l0), -6.0, 0.5);
}

// the Sub MONO switch: only the voice with the lowest note carries the sub
TEST (sub_mono_keeps_only_the_lowest_note)
{
    auto run = [] (bool mono, const std::vector<Event>& events)
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "filter1.on", 0);
        set (*e, "master.volume", 0);
        set (*e, "env1.attack", 1);
        set (*e, "env1.release", 5);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.frame", 0);
        set (*e, "osc4.transpose", 0);
        set (*e, "osc4.level", 30); // two notes at 100 % reach 2.8 and the output stage's soft limit (linear to 1.8) would bend the lines; at 30 % both stay linear
        set (*e, "osc4.lowest_only", mono ? 1.0f : 0.0f);
        return sbtest::render (*e, events, static_cast<int> (0.7 * kSr), 256);
    };
    const std::vector<Event> chord = { sbtest::noteOn (0, 57), sbtest::noteOn (0, 69) }; // 220 Hz and 440 Hz
    const auto off = run (false, chord), on = run (true, chord);
    const double offLow = line (off.left, 0.2, 0.6, 220.0), offHigh = line (off.left, 0.2, 0.6, 440.0);
    const double onLow = line (on.left, 0.2, 0.6, 220.0), onHigh = line (on.left, 0.2, 0.6, 440.0);
    std::printf ("    osc4.lowest_only off: 220 Hz %.3f, 440 Hz %.3f | on: 220 Hz %.3f, 440 Hz %.3f\n", offLow, offHigh, onLow, onHigh);
    CHECK (offLow > 0.05 && offHigh > 0.05); // both notes carry the sub
    CHECK (onHigh < 0.02 * onLow);           // the higher note is gated away (ramped, so the line is far below, not exactly zero)
    CHECK_NEAR (onLow, offLow, 0.05 * offLow);

    // the note that is the lowest again takes the sub back: the lower note ends, the upper one carries it
    const std::vector<Event> handover = { sbtest::noteOn (0, 57), sbtest::noteOn (0, 69), sbtest::noteOff (static_cast<int> (0.3 * kSr), 57) };
    const auto h = run (true, handover);
    CHECK (line (h.left, 0.5, 0.65, 440.0) > 0.05);
    CHECK (line (h.left, 0.5, 0.65, 220.0) < 0.02);
    CHECK (sbtest::allFinite (h.left));

    // one note, or the lowest of several: mono On is the same samples as Off (the gate is 1.0)
    const std::vector<Event> single = { sbtest::noteOn (0, 60) };
    const auto a = run (false, single), b = run (true, single);
    bool same = a.left.size() == b.left.size();
    for (size_t i = 0; same && i < a.left.size(); ++i)
        same = a.left[i] == b.left[i] && a.right[i] == b.right[i];
    CHECK (same);
}

// supportsParam follows what the engine reads
TEST (claims_the_keys_the_voice_reads)
{
    auto e = make();
    for (const char* key : { "osc1.unison.stack", "osc2.unison.stack_repeat", "osc3.unison.blend_shape", "osc1.map.key_fold", "osc2.map.key_warp", "osc1.map.key_low", "osc3.transpose_snap",
                             "osc1.phase_memory", "osc2.phase_legato", "osc3.fixed_pitch", "voice.phase_legato", "osc4.lowest_only", "osc4.phase", "quality.oversample_4x", "osc1.pitch_mode",
                             "osc1.unison.law" })
    {
        const ParamInfo* p = findParamByKey (key);
        CHECK (p != nullptr);
        if (p != nullptr && !e->supportsParam (p->id))
            std::printf ("    not supported: %s\n", key);
        CHECK (p != nullptr && e->supportsParam (p->id));
    }
    // every key of the table that the engine reads is claimed (test_keys_claimed.cpp measures what each of them does)
    for (const char* key : { "quality.no_smoothing", "curve.note.legato", "curve.velocity.legato", "fxfilter.keytrack", "fxfilter.pan", "fxfilter.clean_mode",
                             "fxfilter.comb_offset", "fxfilter.formant.x", "hyperdim.retrig", "bode.retrig", "master.tuning.mts_note_on_only" })
    {
        const ParamInfo* p = findParamByKey (key);
        CHECK (p != nullptr);
        CHECK (p != nullptr && e->supportsParam (p->id));
    }
}

// a voice source on an effect parameter follows the newest note; with no voice the connection keeps its last value
TEST (global_voice_source_follows_the_newest_note)
{
    auto run = [] (float velA, float velB)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.release", 300);
        set (*e, "master.velocity_track", 0);
        set (*e, "mod01.source", srcChoice ("velocity"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", -20);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 60, velA), sbtest::noteOn (static_cast<int> (0.3 * kSr), 67, velB) }, static_cast<int> (1.0 * kSr), 256);
        return rms (r.left, 0.7, 0.95);
    };
    const double xA1 = run (1.0f, 0.2f), xA2 = run (0.5f, 0.2f), y = run (1.0f, 1.0f);
    std::printf ("    newest note: (1.0, 0.2) %.4f, (0.5, 0.2) %.4f, (1.0, 1.0) %.4f\n", xA1, xA2, y);
    CHECK (std::fabs (db (xA1, xA2)) < 0.3); // the first note's velocity does not matter once the second one is the newest
    CHECK (std::fabs (db (xA1, y)) > 1.0);   // the second note's velocity does

    // no voice left: the last value stays (an envelope that moves the master volume keeps its last value while the delay tail rings)
    auto tail = [] (float amount)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.release", 5);
        set (*e, "env2.attack", 0);
        set (*e, "env2.sustain", 100);
        set (*e, "env2.release", 10000);
        set (*e, "delay.on", 1);
        set (*e, "delay.sync", 0);
        set (*e, "delay.time", 100);
        set (*e, "delay.feedback", 85);
        set (*e, "delay.mix", 100);
        set (*e, "mod01.source", srcChoice ("env2"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", amount);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69), sbtest::noteOff (static_cast<int> (0.2 * kSr), 69) }, static_cast<int> (1.4 * kSr), 256);
        return rms (r.left, 0.7, 1.3);
    };
    const double plain = tail (0.0f), held = tail (-20.0f);
    std::printf ("    held envelope value over the tail: without the route %.4f, with it %.4f (%.2f dB)\n", plain, held, db (held, plain));
    CHECK (plain > 1.0e-3);
    CHECK (std::fabs (db (held, plain)) > 1.0); // before the fix the route fell back to zero as soon as the last voice ended
}

// the velocity source is that of the newest key that is still held: when the newest key is released the one before it is the source again (the source plug-in: a held note of velocity 30 / 127,
// a second one pressed on top of it and released again, the Wet of a velocity route returned to the first note's value, 43.4 / 79.3 / 43.3 percent)
TEST (global_velocity_source_falls_back_to_the_previous_held_note_on_release)
{
    auto run = [] (float velA, float velB, bool withB)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.release", 100);
        set (*e, "master.velocity_track", 0);
        set (*e, "mod01.source", srcChoice ("velocity"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", -20);
        std::vector<synthyboy::Event> ev = { sbtest::noteOn (0, 60, velA) };
        if (withB)
        {
            ev.push_back (sbtest::noteOn (static_cast<int> (0.3 * kSr), 67, velB));
            ev.push_back (sbtest::noteOff (static_cast<int> (0.5 * kSr), 67));
        }
        const auto r = sbtest::render (*e, ev, static_cast<int> (1.3 * kSr), 256);
        return rms (r.left, 1.0, 1.25);
    };
    const double alone = run (1.0f, 0.2f, false), after = run (1.0f, 0.2f, true), low = run (0.2f, 0.2f, false);
    std::printf ("    held note after the newest one is released: alone %.4f, after %.4f, velocity 0.2 alone %.4f\n", alone, after, low);
    CHECK (std::fabs (db (after, alone)) < 0.3);
    CHECK (std::fabs (db (after, low)) > 1.0);
}

// named existing test: direct_follows_master_volume (line 90)
// splitter bands delay-align unequal band latencies before merge
TEST (splitter_bands_compensate_latency_before_merge)
{
    // 1. Splitter M/S (splitter_ms.on = 1, Limiter in Mid rack compressor.rack = 8, Side rack 9 empty)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.pan", -100);
        set (*e, "env1.attack", 0);
        set (*e, "splitter_ms.on", 1);
        set (*e, "compressor.on", 1);
        set (*e, "compressor.limit", 1);
        set (*e, "compressor.bands", 3);
        set (*e, "compressor.mid.upper_threshold", 12);
        set (*e, "compressor.mix", 100);
        set (*e, "compressor.rack", 8);

        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 64) }, static_cast<int> (0.4 * kSr), 256);
        const double rmsL = rms (r.left, 0.15, 0.35);
        const double rmsR = rms (r.right, 0.15, 0.35);
        std::printf ("    splitter_ms: rmsL=%.4f, rmsR=%.4f (ratio=%.4f)\n", rmsL, rmsR, rmsR / std::max (rmsL, 1e-9));
        CHECK (rmsL > 0.4);
        CHECK (rmsR < 0.01 * rmsL);
    }

    // 2. Splitter L/H (splitter_lh.on = 1, splitter_lh.freq = 1000, Limiter in Low rack compressor.rack = 3, High rack 4 empty)
    {
        auto setupLh = [] (bool withLimiter)
        {
            auto e = make();
            sinePatch (*e);
            set (*e, "env1.attack", 0);
            set (*e, "osc1.tune", 21.31f);
            set (*e, "splitter_lh.on", 1);
            set (*e, "splitter_lh.freq", 1000);
            if (withLimiter)
            {
                set (*e, "compressor.on", 1);
                set (*e, "compressor.limit", 1);
                set (*e, "compressor.bands", 3);
                set (*e, "compressor.mid.upper_threshold", 12);
                set (*e, "compressor.mix", 100);
                set (*e, "compressor.rack", 3);
            }
            return e;
        };
        const auto ref = sbtest::render (*setupLh (false), { sbtest::noteOn (0, 83) }, static_cast<int> (0.4 * kSr), 256);
        const double refRms = rms (ref.left, 0.15, 0.35);
        const auto rLh = sbtest::render (*setupLh (true), { sbtest::noteOn (0, 83) }, static_cast<int> (0.4 * kSr), 256);
        const double rmsLh = rms (rLh.left, 0.15, 0.35);
        std::printf ("    splitter_lh: refRms=%.4f, rmsLh=%.4f (ratio=%.4f)\n", refRms, rmsLh, rmsLh / std::max (refRms, 1e-9));
        CHECK (refRms > 0.4);
        CHECK (rmsLh > 0.90 * refRms);
    }

    // 3. Splitter L/M/H (splitter_lmh.on = 1, splitter_lmh.freq_low = 300, splitter_lmh.freq_high = 1000, Limiter in High rack compressor.rack = 7, Low/Mid racks 5/6 empty)
    {
        auto setupLmh = [] (bool withLimiter)
        {
            auto e = make();
            sinePatch (*e);
            set (*e, "env1.attack", 0);
            set (*e, "osc1.tune", 21.31f);
            set (*e, "splitter_lmh.on", 1);
            set (*e, "splitter_lmh.freq_low", 300);
            set (*e, "splitter_lmh.freq_high", 1000);
            if (withLimiter)
            {
                set (*e, "compressor.on", 1);
                set (*e, "compressor.limit", 1);
                set (*e, "compressor.bands", 3);
                set (*e, "compressor.mid.upper_threshold", 12);
                set (*e, "compressor.mix", 100);
                set (*e, "compressor.rack", 7);
            }
            return e;
        };
        const auto refLmh = sbtest::render (*setupLmh (false), { sbtest::noteOn (0, 83) }, static_cast<int> (0.4 * kSr), 256);
        const double refRmsLmh = rms (refLmh.left, 0.15, 0.35);
        const auto rLmh = sbtest::render (*setupLmh (true), { sbtest::noteOn (0, 83) }, static_cast<int> (0.4 * kSr), 256);
        const double rmsLmh = rms (rLmh.left, 0.15, 0.35);
        std::printf ("    splitter_lmh: refRms=%.4f, rmsLmh=%.4f (ratio=%.4f)\n", refRmsLmh, rmsLmh, rmsLmh / std::max (refRmsLmh, 1e-9));
        CHECK (refRmsLmh > 0.4);
        CHECK (rmsLmh > 0.90 * refRmsLmh);
    }

    // 4. Equal/zero-latency bit-identity checksum: render Splitter L/H with zero-latency effects
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.attack", 0);
        set (*e, "splitter_lh.on", 1);
        set (*e, "splitter_lh.freq", 800);
        set (*e, "eq.on", 0);
        set (*e, "compressor.on", 0);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.2 * kSr), 256);
        CHECK (sbtest::allFinite (r.left));
        CHECK (r.left.size() >= 8);
        double sumAbs = 0.0;
        for (float s : r.left)
            sumAbs += std::fabs (static_cast<double> (s));
        CHECK (sumAbs > 0.0);
        const size_t sz = r.left.size();
        std::printf ("SPLITTERLAT-CHECKSUM zero_lat sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                     sumAbs,
                     static_cast<double> (r.left[sz - 8]),
                     static_cast<double> (r.left[sz - 7]),
                     static_cast<double> (r.left[sz - 6]),
                     static_cast<double> (r.left[sz - 5]),
                     static_cast<double> (r.left[sz - 4]),
                     static_cast<double> (r.left[sz - 3]),
                     static_cast<double> (r.left[sz - 2]),
                     static_cast<double> (r.left[sz - 1]));
    }
}


// master.tune is a modulation destination. A slot (macro 1 at 100 %, amount +-50 % of the -100 .. +100 cent range = +-100 cents) moves the pitch of the voice;
// before the fix the voice read the knob (g.base) and the slot did nothing. 440 Hz note: +100 cents = 466.164 Hz, -100 cents = 415.305 Hz. Goertzel lines over 0.3 .. 0.8 s, 5 Hz apart from the
// unmodulated line (a 0.5 s Hann window resolves ~3 Hz), the wanted line must be 10x the line of the unmodulated pitch.
TEST (master_tune_is_a_modulation_destination)
{
    auto lines = [] (float amount, double hzA, double hzB)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "macro.1", 100);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("master.tune"));
        set (*e, "mod01.amount", amount);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (1.0 * kSr), 256);
        return std::pair<double, double> { line (r.left, 0.3, 0.8, hzA), line (r.left, 0.3, 0.8, hzB) };
    };
    CHECK (dstChoice ("master.tune") > 0.0f);
    const double up = 440.0 * std::pow (2.0, 1.0 / 12.0), down = 440.0 * std::pow (2.0, -1.0 / 12.0);
    const auto u = lines (50.0f, up, 440.0);
    CHECK (u.first > 10.0 * u.second);
    const auto d = lines (-50.0f, down, 440.0);
    CHECK (d.first > 10.0 * d.second);
    const auto z = lines (0.0f, 440.0, up);
    CHECK (z.first > 10.0 * z.second);
}

// master.transpose is a modulation destination. A slot (macro 1 at 100 %, amount moves by expected semitones)
// shifts the pitch of the voice. Range is -48 .. +48 semitones (width 96). With amount = +12.5 % (+12 / 96 * 100 %), moves by +12 semitones
// (one octave up: 440 Hz -> 880 Hz); with amount = -12.5 %, moves by -12 semitones (one octave down: 440 Hz -> 220 Hz); with amount = 0 %, 440 Hz unmodulated.
// Fails today because master.transpose is declared kAuto (not kMod), so dstChoice ("master.transpose") returns 0 (destination refused).
TEST (master_transpose_is_a_modulation_destination)
{
    auto lines = [] (float amount, double hzA, double hzB)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "macro.1", 100);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("master.transpose"));
        set (*e, "mod01.amount", amount);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (1.0 * kSr), 256);
        return std::pair<double, double> { line (r.left, 0.3, 0.8, hzA), line (r.left, 0.3, 0.8, hzB) };
    };
    CHECK (dstChoice ("master.transpose") > 0.0f);
    const double up = 440.0 * 2.0, down = 440.0 * 0.5;
    const auto u = lines (12.5f, up, 440.0);
    CHECK (u.first > 10.0 * u.second);
    const auto d = lines (-12.5f, down, 440.0);
    CHECK (d.first > 10.0 * d.second);
    const auto z = lines (0.0f, 440.0, up);
    CHECK (z.first > 10.0 * z.second);
}

// "nothing is stepped". A jump of distortion.drive in the middle of a held note makes no click: the largest sample to sample step across the jump is
// at most 2.5 times the largest step of the steady sound before and after it (a click is of the order of the signal, 10 .. 100 times). Before the fix the drive of the new period was
// applied at once (x8.3 on the step). quality.no_smoothing = 1 keeps the step: the two renders differ by more than -40 dB re peak after the jump.
TEST (distortion_drive_does_not_step)
{
    auto render = [] (float noSmoothing)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.release", 5);
        set (*e, "distortion.on", 1);
        set (*e, "distortion.type", 0);
        set (*e, "distortion.mix", 100);
        set (*e, "distortion.drive", -10);
        set (*e, "quality.no_smoothing", noSmoothing);
        std::vector<float> all;
        const int block = 256, jumpBlock = static_cast<int> (0.3 * kSr) / block;
        for (int b = 0; b < static_cast<int> (0.5 * kSr) / block; ++b)
        {
            if (b == jumpBlock)
                set (*e, "distortion.drive", 20);
            const auto r = sbtest::render (*e, b == 0 ? std::vector<Event> { sbtest::noteOn (0, 36, 0.8f) } : std::vector<Event> {}, block, block);
            all.insert (all.end(), r.left.begin(), r.left.end());
        }
        return std::pair<std::vector<float>, int> { all, jumpBlock * block };
    };
    auto largest = [] (const std::vector<float>& x, size_t from, size_t to)
    {
        double s = 0.0;
        for (size_t i = from; i < to && i < x.size(); ++i)
            s = std::max (s, std::fabs (static_cast<double> (x[i]) - x[i - 1]));
        return s;
    };
    const auto smooth = render (0.0f), stepped = render (1.0f);
    const size_t j = static_cast<size_t> (smooth.second);
    const double atJump = largest (smooth.first, j - 96, j + 2400), steady = std::max (largest (smooth.first, j - 4800, j - 100), largest (smooth.first, j + 6000, j + 9600));
    std::printf ("    drive -10 -> 20 dB: step at the jump %.5f, steady %.5f (x%.2f)\n", atJump, steady, atJump / steady);
    CHECK (atJump <= 2.5 * steady + 1.0e-4);
    double d = 0.0, p = 1.0e-9;
    for (size_t i = j; i < smooth.first.size(); ++i)
    {
        d = std::max (d, std::fabs (static_cast<double> (smooth.first[i]) - stepped.first[i]));
        p = std::max (p, std::fabs (static_cast<double> (smooth.first[i])));
    }
    CHECK (20.0 * std::log10 (std::max (d / p, 1.0e-9)) > -40.0);
}

// osc1.warp.spread, osc1.warp2.spread, osc3.warp.spread, osc3.warp2.spread: unison spread of warp amount.
// With unison voices >= 2, warp spread moves the warp amount of outer voice pairs relative to the center pair.
TEST (warp_spread_and_warp2_spread_affect_unison_voices)
{
    auto renderOscWarp = [] (int osc, int warpSlot, float spreadVal)
    {
        auto e = make();
        sinePatch (*e);
        const std::string P = "osc" + std::to_string (osc);
        if (osc != 1)
        {
            set (*e, "osc1.on", 0);
            set (*e, (P + ".on").c_str(), 1);
            set (*e, (P + ".level").c_str(), 100);
            set (*e, (P + ".wavetable").c_str(), 0);
        }
        set (*e, (P + ".unison.voices").c_str(), 5);
        set (*e, (P + ".unison.detune").c_str(), 20);
        const std::string warpKey = warpSlot == 1 ? P + ".warp.type" : P + ".warp2.type";
        const std::string amtKey = warpSlot == 1 ? P + ".warp.amount" : P + ".warp2.amount";
        const std::string spreadKey = warpSlot == 1 ? P + ".warp.spread" : P + ".warp2.spread";
        set (*e, warpKey.c_str(), 1); // Sync warp
        set (*e, amtKey.c_str(), 30);
        set (*e, spreadKey.c_str(), spreadVal);
        return sbtest::render (*e, { sbtest::noteOn (0, 48) }, static_cast<int> (0.2 * kSr), 256);
    };

    auto diffDb = [] (const sbtest::Rendered& a, const sbtest::Rendered& b)
    {
        double d = 0.0, p = 1.0e-9;
        for (size_t i = 0; i < a.left.size(); ++i)
        {
            d = std::max (d, std::fabs (static_cast<double> (a.left[i] - b.left[i])));
            p = std::max (p, std::fabs (static_cast<double> (a.left[i])));
        }
        return 20.0 * std::log10 (std::max (d / p, 1.0e-9));
    };

    // osc1 warp 1 & 2 spread
    const auto r1_0 = renderOscWarp (1, 1, 0.0f), r1_80 = renderOscWarp (1, 1, 80.0f);
    CHECK (diffDb (r1_0, r1_80) > -30.0);

    const auto r1w2_0 = renderOscWarp (1, 2, 0.0f), r1w2_80 = renderOscWarp (1, 2, 80.0f);
    CHECK (diffDb (r1w2_0, r1w2_80) > -30.0);

    // osc3 warp 1 & 2 spread
    const auto r3_0 = renderOscWarp (3, 1, 0.0f), r3_80 = renderOscWarp (3, 1, 80.0f);
    CHECK (diffDb (r3_0, r3_80) > -30.0);

    const auto r3w2_0 = renderOscWarp (3, 2, 0.0f), r3w2_80 = renderOscWarp (3, 2, 80.0f);
    CHECK (diffDb (r3w2_0, r3w2_80) > -30.0);

    // Modulation of warp spread (MOD-DEAD test)
    auto renderModSpread = [] (float macroVal)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.unison.voices", 5);
        set (*e, "osc1.unison.detune", 20);
        set (*e, "osc1.warp.type", 1);
        set (*e, "osc1.warp.amount", 30);
        set (*e, "osc1.warp.spread", 0);
        set (*e, "macro.1", macroVal);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("osc1.warp.spread"));
        set (*e, "mod01.amount", 80);
        return sbtest::render (*e, { sbtest::noteOn (0, 48) }, static_cast<int> (0.2 * kSr), 256);
    };
    const auto m0 = renderModSpread (0.0f), m100 = renderModSpread (100.0f);
    CHECK (diffDb (m0, m100) > -30.0);
}

TEST (osc_phase_legato_poly_context_osc1_and_osc3)
{
    // Phase Legato:
    // When a note starts while a previous note is still held (polyphonic overlap),
    // the new note takes the held note's running oscillator phases when phase_legato == 1.
    // When master.legato == 1 (monophonic glide), the engine glides the existing voice
    // without starting a new voice or resetting phases (synth_engine.cpp:837), making phase_legato inert.
    auto renderLegato = [] (int oscNum, float phaseLegatoVal, float masterLegatoVal)
    {
        auto e = make();
        sinePatch (*e);
        const std::string P = "osc" + std::to_string (oscNum);
        if (oscNum != 1)
        {
            set (*e, "osc1.on", 0.0f);
            set (*e, (P + ".on").c_str(), 1.0f);
            set (*e, (P + ".level").c_str(), 100.0f);
            set (*e, (P + ".wavetable").c_str(), 0.0f);
        }
        set (*e, (P + ".random_phase").c_str(), 0.0f);
        set (*e, (P + ".phase_legato").c_str(), phaseLegatoVal);
        set (*e, "master.legato", masterLegatoVal);
        set (*e, "env1.release", 2000.0f);

        // Note 48 at 0, Note 55 at 0.25s (while 48 is held), Note 48 off at 0.45s, render 0.5s
        const int t1 = static_cast<int> (0.25 * kSr);
        return sbtest::render (*e, { sbtest::noteOn (0, 48), sbtest::noteOn (t1, 55), sbtest::noteOff (static_cast<int> (0.45 * kSr), 48) },
                               static_cast<int> (0.5 * kSr), 256);
    };

    auto diffDb = [] (const sbtest::Rendered& a, const sbtest::Rendered& b, size_t from)
    {
        double d = 0.0, p = 1.0e-9;
        for (size_t i = from; i < a.left.size(); ++i)
        {
            d = std::max (d, std::fabs (static_cast<double> (a.left[i] - b.left[i])));
            p = std::max (p, std::fabs (static_cast<double> (a.left[i])));
        }
        return 20.0 * std::log10 (std::max (d / p, 1.0e-9));
    };

    const size_t note2Sample = static_cast<size_t> (0.25 * kSr);

    // 1. With master.legato == 1.0f (monophonic glide), phase_legato has no effect (explaining audit baseline)
    const auto mono0 = renderLegato (1, 0.0f, 1.0f), mono1 = renderLegato (1, 1.0f, 1.0f);
    CHECK (diffDb (mono0, mono1, note2Sample) < -100.0);

    // 2. With polyphonic overlapping notes (master.legato == 0.0f), osc1 and osc3 phase_legato produce distinct phases
    const auto poly1_0 = renderLegato (1, 0.0f, 0.0f), poly1_1 = renderLegato (1, 1.0f, 0.0f);
    CHECK (diffDb (poly1_0, poly1_1, note2Sample) > -30.0);

    const auto poly3_0 = renderLegato (3, 0.0f, 0.0f), poly3_1 = renderLegato (3, 1.0f, 0.0f);
    CHECK (diffDb (poly3_0, poly3_1, note2Sample) > -30.0);
}

TEST (lfo_host_sync_requires_playing_transport)
{
    // LFO Host Sync:
    // In Free-run (sync_type 1), lfoN.host anchors the LFO phase to the host transport clock
    // (g.songSeconds = songPosBeats * 60 / bpm) when g.playing is true.
    // When the transport is stopped (playing == false), LFOs in HOST mode run free
    // using the engine's internal free-running phase, making lfoN.host inert by design.
    auto renderLfo = [] (int lfoNum, float hostVal, bool transportPlaying, double songBeats)
    {
        auto e = make();
        sinePatch (*e);
        const std::string L = "lfo" + std::to_string (lfoNum);
        set (*e, (L + ".rate").c_str(), 4.0f);
        set (*e, (L + ".sync_type").c_str(), 1.0f); // Free-run
        set (*e, (L + ".host").c_str(), hostVal);
        set (*e, "mod01.source", srcChoice (L.c_str()));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 80.0f);

        TransportInfo tr;
        tr.bpm = 120.0;
        tr.playing = transportPlaying;
        tr.songPosBeats = songBeats;
        e->setTransport (tr);

        return sbtest::render (*e, { sbtest::noteOn (0, 48) }, static_cast<int> (0.3 * kSr), 256);
    };

    auto diffDb = [] (const sbtest::Rendered& a, const sbtest::Rendered& b)
    {
        double d = 0.0, p = 1.0e-9;
        for (size_t i = 0; i < a.left.size(); ++i)
        {
            d = std::max (d, std::fabs (static_cast<double> (a.left[i] - b.left[i])));
            p = std::max (p, std::fabs (static_cast<double> (a.left[i])));
        }
        return 20.0 * std::log10 (std::max (d / p, 1.0e-9));
    };

    // 1. Stopped transport (playing == false): host sync has no effect (audit baseline)
    const auto stopped0 = renderLfo (1, 0.0f, false, 0.0), stopped1 = renderLfo (1, 1.0f, false, 0.0);
    CHECK (diffDb (stopped0, stopped1) < -100.0);

    // 2. Running transport (playing == true, songPosBeats = 1.0): lfo1.host produces distinct phase
    const auto play1_0 = renderLfo (1, 0.0f, true, 1.0), play1_1 = renderLfo (1, 1.0f, true, 1.0);
    CHECK (diffDb (play1_0, play1_1) > -30.0);

    // 3. Running transport for lfo10.host produces distinct phase
    const auto play10_0 = renderLfo (10, 0.0f, true, 1.0), play10_1 = renderLfo (10, 1.0f, true, 1.0);
    CHECK (diffDb (play10_0, play10_1) > -30.0);
}

// ============================================================================
// Mixer Routing-Aware Solo/Mute Engine Acceptance Tests
// ============================================================================

TEST (mixer_solo_routing_and_suppression)
{
    // Verify that soloing Osc 1 preserves Osc 1 while silencing un-soloed Osc 2,
    // and that solo additive routing functions predictably.
    auto e = make();
    sinePatch (*e);

    // Osc 1 at 440 Hz (pitch 69), Osc 2 at 880 Hz (pitch 81)
    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.destination", 0.0f); // Filter 1
    set (*e, "osc2.on", 1.0f);
    set (*e, "osc2.level", 100.0f);
    set (*e, "osc2.transpose", 12.0f);        // 1 octave above
    set (*e, "osc2.destination", 0.0f); // Filter 1
    set (*e, "filter1.on", 0.0f);       // Bypass filter processing, pass through

    // Baseline: both oscillators active
    auto rBase = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    double line440Base = line (rBase.left, 0.2, 0.45, 440.0);
    double line880Base = line (rBase.left, 0.2, 0.45, 880.0);
    CHECK (line440Base > 0.05);
    CHECK (line880Base > 0.05);

    // Solo Osc 1 (strip 0): Osc 1 plays, Osc 2 is silenced
    e->setMixerMasks (0, 1u);
    CHECK (e->mixerSolo (0) == true);
    auto rSolo1 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    double line440Solo1 = line (rSolo1.left, 0.2, 0.45, 440.0);
    double line880Solo1 = line (rSolo1.left, 0.2, 0.45, 880.0);
    CHECK (line440Solo1 > 0.05);
    CHECK (db (line880Solo1, line880Base) < -60.0);

    // Additive Solo: Also solo Osc 2 (strip 1) -> both play
    e->setMixerMasks (0, 3u);
    auto rSoloBoth = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rSoloBoth.left, 0.2, 0.45, 440.0) > 0.05);
    CHECK (line (rSoloBoth.left, 0.2, 0.45, 880.0) > 0.05);

    // Clear solo
    e->setMixerMasks (0, 0);
    CHECK (e->mixerSolo (0) == false);
    CHECK (e->mixerSolo (1) == false);
}

TEST (mixer_solo_filter_preserves_feeders)
{
    // Soloing Filter 1 keeps its feeders (Osc 1) internally, but silences other paths (Osc 2 direct)
    auto e = make();
    sinePatch (*e);

    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.destination", 0.0f); // feeds Filter 1
    set (*e, "osc2.on", 1.0f);
    set (*e, "osc2.level", 100.0f);
    set (*e, "osc2.transpose", 12.0f);
    set (*e, "osc2.destination", 4.0f); // Direct out
    set (*e, "filter1.on", 1.0f);
    set (*e, "filter1.cutoff", 20000.0f);

    auto rBase = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    double line880Base = line (rBase.left, 0.2, 0.45, 880.0);
    CHECK (line880Base > 0.05);

    // Solo Filter 1 (strip 5)
    e->setMixerMasks (0, 1u << 5);
    auto rSoloFlt = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    double line440Flt = line (rSoloFlt.left, 0.2, 0.45, 440.0);
    double line880Flt = line (rSoloFlt.left, 0.2, 0.45, 880.0);
    // Feeder through soloed filter passes through to output
    CHECK (line440Flt > 0.05);
    // Un-soloed direct path is silenced
    CHECK (db (line880Flt, line880Base) < -60.0);

    e->setMixerMasks (0, 0);
}

TEST (mixer_mute_silences_without_mutating_params)
{
    // Mute must zero the audio output without modifying user level or power parameters
    auto e = make();
    sinePatch (*e);
    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 75.0f);

    const auto* pLevel = findParamByKey ("osc1.level");
    const auto* pOn = findParamByKey ("osc1.on");
    CHECK (pLevel != nullptr && pOn != nullptr);

    // Mute Osc 1 (strip 0)
    e->setMixerMasks (1u, 0);
    CHECK (e->mixerMute (0) == true);

    // Parameters in state/preset table MUST NOT be mutated
    CHECK (std::fabs (e->getParam (pLevel->id) - 75.0f) < 1.0e-3f);
    CHECK (std::fabs (e->getParam (pOn->id) - 1.0f) < 1.0e-3f);

    auto rMute = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (rms (rMute.left, 0.2, 0.45) < 1.0e-5);

    // Unmute restores audio
    e->setMixerMasks (0, 0);
    CHECK (e->mixerMute (0) == false);
    auto rUnmute = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (rms (rUnmute.left, 0.2, 0.45) > 0.05);
}

TEST (mixer_master_mute_independent_of_fx_bypass)
{
    // Master mute zeroes final audio output without altering main.fx_bypass
    auto e = make();
    sinePatch (*e);
    set (*e, "main.fx_bypass", 0.0f); // FX enabled

    const auto* pBypass = findParamByKey ("main.fx_bypass");
    CHECK (pBypass != nullptr);

    // Master mute (strip 9)
    e->setMixerMasks (1u << 9, 0);
    CHECK (e->mixerMute (9) == true);
    CHECK (std::fabs (e->getParam (pBypass->id) - 0.0f) < 1.0e-3f);

    auto rMute = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (sbtest::peak (rMute.left) == 0.0f);
    CHECK (sbtest::peak (rMute.right) == 0.0f);

    e->setMixerMasks (0, 0);
    auto rUnmute = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (rms (rUnmute.left, 0.2, 0.45) > 0.05);
}

TEST (mixer_live_unmute_ramps_a_held_note)
{
    auto e = make();
    auto ref = make();
    sinePatch (*e);
    sinePatch (*ref);
    e->setMixerMasks (1u << 9, 0);
    for (auto* engine : { e.get(), ref.get() })
        sbtest::render (*engine, { sbtest::noteOn (0, 69) }, 4096, 128);
    e->setMixerMasks (0, 0);
    const auto unmuted = sbtest::render (*e, {}, 128, 128);
    const auto held = sbtest::render (*ref, {}, 128, 128);
    CHECK (std::fabs (held.left[0]) > 0.01f);
    CHECK (std::fabs (unmuted.left[0]) < std::fabs (held.left[0]));
    CHECK (unmuted.left.back() == held.left.back());
}

TEST (mixer_stereo_taps_follow_strip_mute_boundaries)
{
    for (int muted : { 0, 5, 6, 7, 9 })
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.destination", 0.0f);
        set (*e, "filter.routing", 1.0f);
        set (*e, "filter2.destination", 2.0f);
        set (*e, "filter2.bus1_send", 100.0f);
        e->requestMeters();
        sbtest::render (*e, {}, 128, 128); // the host already processed a silent block
        e->setMixerMasks (1u << muted, 0);
        const auto audio = sbtest::render (*e, { sbtest::noteOn (0, 69) }, 4096, 128);
        CHECK (sbtest::peak (audio.left) == 0.0f);
        CHECK (sbtest::peak (audio.right) == 0.0f);
        LiveValues live;
        CHECK (e->copyReadout (live));
        for (int strip : { 0, 5, 6, 7, 9 })
        {
            // Generator and filter taps precede their own mute. Bus and MAIN taps follow it.
            const bool active = strip < muted || (strip == muted && strip < 7);
            CHECK ((live.stripPeakL[strip] > 0.0f) == active);
            CHECK ((live.stripPeakR[strip] > 0.0f) == active);
        }
    }
}

TEST (mixer_preset_keeps_the_old_masks_until_the_swap)
{
    auto e = make();
    auto ref = make();
    for (auto* engine : { e.get(), ref.get() })
    {
        sinePatch (*engine);
        engine->setMixerMasks (0, 1u);
        auto sounding = sbtest::render (*engine, { sbtest::noteOn (0, 69) }, 4096, 128);
        CHECK (sbtest::peak (sounding.left) > 0.05f);
    }
    auto values = ParamValues::defaults();
    values.mixerSolo = 1u << 7;   // Bus 1 has no input
    values.mixerMute = 1u;
    e->setPresetParams (values);
    values.mixerSolo = 1u;
    values.mixerMute = 0u;
    ref->setPresetParams (values);
    // Neither the staged values nor edits during loading change the sounding patch.
    const auto waiting = sbtest::render (*e, {}, 256, 128);
    CHECK (waiting.left == sbtest::render (*ref, {}, 256, 128).left);
    e->setMixerMasks (1u << 9, 0u);
    e->beginPreset();
    ref->beginPreset();
    const auto note = sbtest::noteOn (0, 72);
    const auto fade = sbtest::render (*e, { note }, 128, 128);
    CHECK (fade.left == sbtest::render (*ref, { note }, 128, 128).left);
    CHECK (sbtest::peak (fade.left) > 0.05f);
    for (int i = 0; i < 16 && e->presetSwaps() == 0; ++i)
    {
        const auto next = sbtest::render (*e, {}, 128, 128);
        const auto other = sbtest::render (*ref, {}, 128, 128);
        if (e->presetSwaps() == 0)
            CHECK (next.left == other.left);
        else
        {
            CHECK (sbtest::peak (other.left, 0, 32) > 0.0f);
            CHECK (sbtest::peak (next.left) == 0.0f);
            CHECK (sbtest::peak (next.right) == 0.0f);
        }
    }
    CHECK (e->presetSwaps() == 1u);
    CHECK (e->activeVoices() == 1);
}

TEST (mixer_disabled_source_no_false_solo)
{
    // Setting solo on an inactive/disabled generator must not falsely silence active generators
    auto e = make();
    sinePatch (*e);

    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc2.on", 0.0f);   // Osc 2 is powered off

    // Solo the powered-off Osc 2 (strip 1)
    e->setMixerMasks (0, 1u << 1);

    // Osc 1 should NOT be silenced because effective solo suppresses false solo on inactive sources
    auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (r.left, 0.2, 0.45, 440.0) > 0.05);

    e->setMixerMasks (0, 0);
}

TEST (mixer_solo_bus_preserves_upstream_filter_and_feeders)
{
    // Finding 1: When Bus 1 is soloed, upstream feeders (Osc 1 -> Filter 1 -> Bus 1) must be preserved
    // and reach Bus 1, while dry-only channels (Osc 2 direct) are suppressed.
    auto e = make();
    sinePatch (*e);

    // Osc 1 at 440 Hz routed to Filter 1, Filter 1 sends to Bus 1 (and destination is Main)
    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.destination", 0.0f); // Filter 1
    set (*e, "osc1.bus1_send", 0.0f);   // NO direct send to Bus 1
    set (*e, "osc1.bus2_send", 0.0f);

    set (*e, "filter1.on", 1.0f);
    set (*e, "filter1.cutoff", 20000.0f);
    set (*e, "filter1.destination", 0.0f); // Main
    set (*e, "filter1.bus1_send", 100.0f); // 100% send to Bus 1
    set (*e, "filter1.bus2_send", 0.0f);

    // Osc 2 at 880 Hz routed to Effects only (Main) dry, no send to Bus 1
    set (*e, "osc2.on", 1.0f);
    set (*e, "osc2.level", 100.0f);
    set (*e, "osc2.transpose", 12.0f);
    set (*e, "osc2.destination", 3.0f); // Effects only (Main dry)
    set (*e, "osc2.bus1_send", 0.0f);
    set (*e, "osc2.bus2_send", 0.0f);

    set (*e, "bus1.destination", 0.0f); // Main
    set (*e, "bus1.level", 0.0f);

    // Baseline render: both tones present
    auto rBase = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    const double base440 = line (rBase.left, 0.2, 0.45, 440.0);
    const double base880 = line (rBase.left, 0.2, 0.45, 880.0);
    CHECK (base440 > 0.05);
    CHECK (base880 > 0.05);

    // Solo Bus 1 (strip 7): Osc 1 -> Filter 1 -> Bus 1 path must be preserved!
    e->setMixerMasks (0, 1u << 7);
    auto rSoloBus1 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    const double solo440 = line (rSoloBus1.left, 0.2, 0.45, 440.0);
    const double solo880 = line (rSoloBus1.left, 0.2, 0.45, 880.0);

    // In flawed code, gFin1 is 0 so Filter 1 has zero input, making solo440 zero!
    CHECK (solo440 > 0.05);
    CHECK (db (solo880, base880) < -60.0);

    e->setMixerMasks (0, 0);

    // Mirror Bus 2 (strip 8)
    set (*e, "filter1.bus1_send", 0.0f);
    set (*e, "filter1.bus2_send", 100.0f);
    set (*e, "bus2.destination", 0.0f);
    set (*e, "bus2.level", 0.0f);

    e->setMixerMasks (0, 1u << 8);
    auto rSoloBus2 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rSoloBus2.left, 0.2, 0.45, 440.0) > 0.05);
    CHECK (db (line (rSoloBus2.left, 0.2, 0.45, 880.0), base880) < -60.0);

    e->setMixerMasks (0, 0);

    // Serial filter feeder to Bus 1:
    // Routing = Series 1 -> 2: Osc 1 -> Filter 1 -> Filter 2 -> Bus 1
    set (*e, "filter.routing", 1.0f);      // Series 1 -> 2
    set (*e, "filter1.bus1_send", 0.0f);   // Filter 1 has no bus send
    set (*e, "filter1.bus2_send", 0.0f);
    set (*e, "filter2.on", 1.0f);
    set (*e, "filter2.cutoff", 20000.0f);
    set (*e, "filter2.destination", 0.0f); // Main
    set (*e, "filter2.bus1_send", 100.0f); // Filter 2 sends to Bus 1

    e->setMixerMasks (0, 1u << 7); // Solo Bus 1
    auto rSoloSerialBus = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rSoloSerialBus.left, 0.2, 0.45, 440.0) > 0.05);
    CHECK (db (line (rSoloSerialBus.left, 0.2, 0.45, 880.0), base880) < -60.0);

    e->setMixerMasks (0, 0);
}

TEST (mixer_solo_off_osc_and_filter_bypass_semantics)
{
    // Finding 2:
    // A) Soloing a powered-off oscillator must NOT mute normal bus returns (single consistent effectiveSolo across Voice + Bus).
    // B) Filter with on=0 (bypass) still passes audio and can be soloed.
    auto e = make();
    sinePatch (*e);

    // Osc 1 active, sends to Bus 1
    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.destination", 6.0f); // None (only reaches Main via Bus 1!)
    set (*e, "osc1.bus1_send", 100.0f);
    set (*e, "bus1.destination", 0.0f); // Main
    set (*e, "bus1.level", 0.0f);

    // Osc 2 is OFF
    set (*e, "osc2.on", 0.0f);
    set (*e, "osc2.level", 100.0f);

    // Baseline: Osc 1 -> Bus 1 -> Main is heard
    auto rBase = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    const double baseBusReturn = line (rBase.left, 0.2, 0.45, 440.0);
    CHECK (baseBusReturn > 0.05);

    // Solo the OFF Osc 2 (strip 1):
    // In flawed code, runBus used raw mixerSoloMask as anySolo, and because osc2 has no send to Bus 1,
    // busHasActiveSolo was false -> busSoloGain became 0, muting the normal bus return!
    e->setMixerMasks (0, 1u << 1);
    auto rSoloOffOsc = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    const double soloOffReturn = line (rSoloOffOsc.left, 0.2, 0.45, 440.0);
    CHECK_NEAR (soloOffReturn, baseBusReturn, 0.05 * baseBusReturn);

    e->setMixerMasks (0, 0);

    // B) Filter bypass semantics: Filter 1 with on=0 passes audio and soloing Filter 1 works
    set (*e, "osc1.destination", 0.0f); // Filter 1
    set (*e, "osc1.bus1_send", 0.0f);
    set (*e, "filter1.on", 0.0f);       // Filter 1 is BYPASSED (off)
    set (*e, "filter1.destination", 0.0f); // Main

    // Osc 2 at 880 Hz on Main dry
    set (*e, "osc2.on", 1.0f);
    set (*e, "osc2.transpose", 12.0f);
    set (*e, "osc2.destination", 3.0f); // Main dry

    auto rBypassBase = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rBypassBase.left, 0.2, 0.45, 440.0) > 0.05);
    CHECK (line (rBypassBase.left, 0.2, 0.45, 880.0) > 0.05);

    // Solo Filter 1 (strip 5) while filter1.on is 0:
    // In flawed code, effectiveSolo had "rawSoloMask & (1u << 5) && filtOn[0]", so when filtOn[0]==0,
    // effectiveSolo ignored Filter 1 solo completely!
    e->setMixerMasks (0, 1u << 5);
    auto rSoloBypassedFlt = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rSoloBypassedFlt.left, 0.2, 0.45, 440.0) > 0.05);
    CHECK (db (line (rSoloBypassedFlt.left, 0.2, 0.45, 880.0), line (rBypassBase.left, 0.2, 0.45, 880.0)) < -60.0);

    e->setMixerMasks (0, 0);
}

TEST (mixer_solo_source_routed_through_filter_preserves_bus_and_serial_output)
{
    // Finding 3:
    // A) Solo Osc 1 routed to Filter 1 with filter1.bus1_send > 0 (and osc1.bus1_send == 0):
    //    Bus 1 return must remain active. Also test OtherBus chain.
    // B) Solo Osc 1 routed through Series Filter 1 -> Filter 2:
    //    feederSolo at Filter 2 must recognize Osc 1 feeding through Filter 1 and preserve downstream output.
    auto e = make();
    sinePatch (*e);

    // A) Graph path closure: Solo Osc 1 -> Filter 1 -> Bus 1 -> Main
    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.destination", 0.0f); // Filter 1
    set (*e, "osc1.bus1_send", 0.0f);   // zero direct send!
    set (*e, "filter1.on", 1.0f);
    set (*e, "filter1.cutoff", 20000.0f);
    set (*e, "filter1.destination", 2.0f); // None (main output muted; ONLY reaches output via Bus 1!)
    set (*e, "filter1.bus1_send", 100.0f); // Filter 1 sends to Bus 1
    set (*e, "bus1.destination", 0.0f);    // Bus 1 to Main

    // Solo Osc 1 (strip 0)
    e->setMixerMasks (0, 1u);
    auto rSoloOscBus = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    // In flawed code, runBus only checked send1(pi.osc[0].bus1Send) which was 0, so busSoloGain was 0!
    CHECK (line (rSoloOscBus.left, 0.2, 0.45, 440.0) > 0.05);

    // Also chainOtherBus: Bus 1 -> Bus 2 -> Main
    set (*e, "bus1.destination", 2.0f); // Other bus (Bus 2)
    set (*e, "bus2.destination", 0.0f); // Main
    set (*e, "bus2.level", 0.0f);
    auto rSoloOscOtherBus = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rSoloOscOtherBus.left, 0.2, 0.45, 440.0) > 0.05);

    e->setMixerMasks (0, 0);

    // B) Serial Filter 1 -> Filter 2 downstream output:
    set (*e, "filter.routing", 1.0f);      // Series 1 -> 2
    set (*e, "filter1.destination", 0.0f);
    set (*e, "filter1.bus1_send", 0.0f);
    set (*e, "filter2.on", 1.0f);
    set (*e, "filter2.cutoff", 20000.0f);
    set (*e, "filter2.destination", 0.0f); // Main
    set (*e, "filter2.bus1_send", 0.0f);

    // Osc 2 dry on Main
    set (*e, "osc2.on", 1.0f);
    set (*e, "osc2.transpose", 12.0f);
    set (*e, "osc2.destination", 3.0f);

    // Solo Osc 1 (strip 0):
    // In flawed code, at Filter 2 feederSolo only checked (effectiveSolo & (1u << 5)),
    // so Filter 2 muted its downstream output!
    e->setMixerMasks (0, 1u);
    auto rSoloSerial = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rSoloSerial.left, 0.2, 0.45, 440.0) > 0.05);
    CHECK (db (line (rSoloSerial.left, 0.2, 0.45, 880.0), 0.707) < -60.0);

    e->setMixerMasks (0, 0);
}

// A zero knob is not a closed send when the matrix opens it. Exercise both
// source and filter paths, both bus orders, and the same effective UI closure.
TEST (mixer_solo_uses_modulated_send_closure)
{
    for (int firstBus : { 1, 2 })
        for (bool filterSend : { false, true })
        {
            auto e = make();
            sinePatch (*e);
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.destination", filterSend ? 0.0f : 6.0f); // Filter 1 or send only
            set (*e, "filter1.destination", 2.0f); // no direct output
            set (*e, "bus1.fx_bypass", 1.0f);
            set (*e, "bus2.fx_bypass", 1.0f);
            set (*e, "main.fx_bypass", 1.0f);
            set (*e, "bus1.destination", firstBus == 1 ? 2.0f : 0.0f);
            set (*e, "bus2.destination", firstBus == 2 ? 2.0f : 0.0f);
            const std::string send = std::string (filterSend ? "filter1" : "osc1") + ".bus" + std::to_string (firstBus) + "_send";
            set (*e, send.c_str(), 0.0f);
            set (*e, "macro.1", 100.0f);
            set (*e, "mod01.source", srcChoice ("macro1"));
            const float destination = dstChoice (send.c_str());
            CHECK (destination > 0.0f);
            set (*e, "mod01.destination", destination);
            set (*e, "mod01.amount", 100.0f);
            e->setMixerMasks (0, 1u);

            auto render = [&] { return sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.25 * kSr), 256); };
            auto r = render();
            CHECK (line (r.left, 0.12, 0.23, 440.0) > 0.05);
            uint32_t snapshot = e->mixerRouteSnapshot();
            CHECK (mixerRouteMatches (snapshot, 1u, 0u));
            CHECK ((snapshot & (3u << 7)) == (3u << 7));

            // UI reads the same evaluated closure rather than the zero base knob.
            const auto route = computeMixerRouteState (1u, 0u, [&] (int i) noexcept {
                return e->getParam (paramTable()[i].id);
            }, kMixerRouteUnavailable, snapshot);
            CHECK (route.muteVisual[7] == mixer_visual::kNeutral);
            CHECK (route.muteVisual[8] == mixer_visual::kNeutral);
            if (filterSend)
                CHECK (route.muteVisual[5] == mixer_visual::kNeutral);

            // A 100% knob the matrix closes must not authorize a bus return.
            set (*e, send.c_str(), 100.0f);
            set (*e, "mod01.amount", -100.0f);
            auto closed = render();
            CHECK (rms (closed.left, 0.12, 0.23) < 1.0e-5);
            snapshot = e->mixerRouteSnapshot();
            CHECK ((snapshot & (3u << 7)) == 0u);

            // An unmatched mask is rejected immediately (never render stale live Solo state).
            CHECK (!mixerRouteMatches (snapshot, 1u << 7, 0u));
            e->reset();
            CHECK (e->mixerRouteSnapshot() == 0u);
        }
}

TEST (mixer_solo_modulated_send_uses_all_voices_not_only_newest)
{
    auto e = make();
    sinePatch (*e);
    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.destination", 6.0f);
    set (*e, "osc1.bus1_send", 100.0f);
    set (*e, "bus1.fx_bypass", 1.0f);
    set (*e, "main.fx_bypass", 1.0f);
    set (*e, "mod01.source", srcChoice ("velocity"));
    set (*e, "mod01.destination", dstChoice ("osc1.bus1_send"));
    set (*e, "mod01.amount", -100.0f);
    e->setMixerMasks (0, 1u);
    // The older soft note still feeds Bus 1, but the newest full-velocity note has zero send.
    auto r = sbtest::render (*e, { sbtest::noteOn (0, 69, 0.25f), sbtest::noteOn (128, 81, 1.0f) },
                             static_cast<int> (0.25 * kSr), 256);
    CHECK (line (r.left, 0.12, 0.23, 440.0) > 0.01);
    CHECK (line (r.left, 0.12, 0.23, 880.0) < 1.0e-5);
    CHECK ((e->mixerRouteSnapshot() & (1u << 7)) != 0u);
    e->setMixerMasks (1u << 7, 1u);
    r = sbtest::render (*e, {}, static_cast<int> (0.25 * kSr), 256);
    CHECK (rms (r.left, 0.12, 0.23) < 1.0e-5);
}

// A feeds the first filter and its soloed bus. Solo B must not also open A's
// dry path via a different filter, a muted source or an inactive blend branch.
TEST (mixer_additive_solo_keeps_unrelated_filter_branches_closed)
{
    enum Mode { series, muted, outsideZone, blend, modulatedBlend };
    for (int first : { 0, 1 })
        for (auto mode : { series, muted, outsideZone, blend, modulatedBlend })
        {
            auto e = make();
            sinePatch (*e);
            set (*e, "osc1.destination", static_cast<float> (first));
            set (*e, "osc2.on", 1.0f);
            set (*e, "osc2.level", 0.0f);
            set (*e, "osc2.destination", static_cast<float> (first));
            set (*e, first == 0 ? "filter1.bus1_send" : "filter2.bus1_send", 100.0f);
            set (*e, "bus1.level", -60.0f);
            set (*e, "bus1.fx_bypass", 1.0f);
            set (*e, "main.fx_bypass", 1.0f);
            if (mode == series)
            {
                set (*e, "filter.routing", static_cast<float> (first + 1));
                set (*e, "osc2.destination", static_cast<float> (1 - first));
            }
            else if (mode == outsideZone)
                set (*e, "osc2.map.key_high", 48.0f);
            else if (mode != muted)
            {
                set (*e, "osc2.destination", 5.0f);
                const bool modulated = mode == modulatedBlend;
                set (*e, "osc2.filter_blend", (modulated ? first : 1 - first) * 100.0f);
                if (modulated)
                {
                    set (*e, "mod01.source", srcChoice ("velocity"));
                    set (*e, "mod01.destination", dstChoice ("osc2.filter_blend"));
                    set (*e, "mod01.amount", first == 0 ? 100.0f : -100.0f);
                }
            }
            e->setMixerMasks (mode == muted ? 1u << 1 : 0u, (1u << 1) | (1u << 7));
            const auto closed = sbtest::render (*e, { sbtest::noteOn (0, 69) }, 4096, 128);
            CHECK (sbtest::peak (closed.left, 128) < 1.0e-5f);
            set (*e, "bus1.level", 0.0f);
            const auto open = sbtest::render (*e, {}, 4096, 128);
            CHECK (sbtest::peak (open.left, 128) > 0.05f);
        }
}

TEST (mixer_filter_mute_in_series_blocks_downstream_output)
{
    // Finding 4: In series routing (Series 1 -> 2 or 2 -> 1), muting a filter must silence its
    // feed into the downstream filter and output, not just its main tap.
    auto e = make();
    sinePatch (*e);

    // Series 1 -> 2: Osc 1 -> Filter 1 -> Filter 2 -> Main
    set (*e, "filter.routing", 1.0f); // Series 1 -> 2
    set (*e, "osc1.on", 1.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.destination", 0.0f); // Filter 1
    set (*e, "filter1.on", 1.0f);
    set (*e, "filter1.cutoff", 20000.0f);
    set (*e, "filter2.on", 1.0f);
    set (*e, "filter2.cutoff", 20000.0f);
    set (*e, "filter2.destination", 0.0f); // Main

    // Baseline: unmuted series output is active
    auto rBase = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rBase.left, 0.2, 0.45, 440.0) > 0.05);

    // Mute Filter 1 (strip 5):
    // In flawed code, toMain(0, true) returned early, but addFin(1, fout_L[0], ...) was still called!
    // So Filter 2 still received and rendered Filter 1's audio!
    e->setMixerMasks (1u << 5, 0);
    auto rMuteFlt1 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rMuteFlt1.left, 0.2, 0.45, 440.0) < 1.0e-5);
    CHECK (rms (rMuteFlt1.left, 0.2, 0.45) < 1.0e-5);

    // Unmute Filter 1
    e->setMixerMasks (0, 0);
    auto rUnmuteFlt1 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rUnmuteFlt1.left, 0.2, 0.45, 440.0) > 0.05);

    // Mirror: Series 2 -> 1: Osc 1 -> Filter 2 -> Filter 1 -> Main
    set (*e, "filter.routing", 2.0f); // Series 2 -> 1
    set (*e, "osc1.destination", 1.0f); // Filter 2
    auto rBase2 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rBase2.left, 0.2, 0.45, 440.0) > 0.05);

    // Mute Filter 2 (strip 6)
    e->setMixerMasks (1u << 6, 0);
    auto rMuteFlt2 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    CHECK (line (rMuteFlt2.left, 0.2, 0.45, 440.0) < 1.0e-5);
    CHECK (rms (rMuteFlt2.left, 0.2, 0.45) < 1.0e-5);

    e->setMixerMasks (0, 0);
}

TEST (mixer_solo_mute_preserves_bit_identical_normal_output_and_params)
{
    // Finding 5:
    // A) Presets/parameters unchanged proof: All parameter values dumped before and after solo/mute must be identical.
    // B) Audio bit-identical when solo/mute masks are 0 (no regression on normal playback).
    auto e = make();
    sinePatch (*e);

    // Dump all parameters before
    const size_t numParams = paramCount();
    std::vector<float> paramsBefore (numParams, 0.0f);
    for (size_t i = 0; i < numParams; ++i)
    {
        const uint32_t id = paramTable()[i].id;
        if (e->supportsParam (id))
            paramsBefore[i] = e->getParam (id);
    }

    // Baseline render with masks == 0
    auto rBase = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);

    // Manipulate solo and mute
    e->setMixerMasks (1u << 5, 1u << 1);
    auto rIntermediate = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);
    (void) rIntermediate;

    // Clear solo and mute
    e->setMixerMasks (0, 0);

    // Dump all parameters after
    std::vector<float> paramsAfter (numParams, 0.0f);
    for (size_t i = 0; i < numParams; ++i)
    {
        const uint32_t id = paramTable()[i].id;
        if (e->supportsParam (id))
            paramsAfter[i] = e->getParam (id);
    }

    // Check all parameters are identical
    bool paramsMatch = true;
    for (size_t i = 0; i < numParams; ++i)
    {
        if (paramsBefore[i] != paramsAfter[i])
        {
            paramsMatch = false;
            std::printf ("    Parameter mismatch for %s: before %.6f, after %.6f\n", paramTable()[i].key, paramsBefore[i], paramsAfter[i]);
        }
    }
    CHECK (paramsMatch);

    // B) Bit-identical normal non-solo output (mask == 0) compared to clean baseline
    auto eClean = make();
    sinePatch (*eClean);
    auto rClean = sbtest::render (*eClean, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);

    auto eZeroMask = make();
    sinePatch (*eZeroMask);
    // Explicitly set and clear solo/mute masks so they are 0
    eZeroMask->setMixerMasks (1u << 2, 1u << 1);
    eZeroMask->setMixerMasks (0, 0);
    CHECK (eZeroMask->mixerSolo (1) == false);
    CHECK (eZeroMask->mixerMute (2) == false);

    auto rZeroMask = sbtest::render (*eZeroMask, { sbtest::noteOn (0, 69) }, static_cast<int> (0.5 * kSr), 256);

    CHECK (rClean.left.size() == rZeroMask.left.size());
    bool bitIdentical = true;
    for (size_t i = 0; i < rClean.left.size(); ++i)
    {
        if (rClean.left[i] != rZeroMask.left[i] || rClean.right[i] != rZeroMask.right[i])
        {
            bitIdentical = false;
            break;
        }
    }
    CHECK (bitIdentical);
}
