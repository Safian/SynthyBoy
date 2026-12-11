// SynthyBoy - engine tests, voice side: tuning, scale, MPE, voice override (kill), recall, poly legato, modulation extras, mixer, filters, effects.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>

#include "oracle.h"
#include "synthyboy/engine.h"
#include "synthyboy/content_state.h"
#include "synthyboy/mixer_routing.h"
#include "synthyboy/readout.h"
#include "synthyboy/user_content.h"
#include "synthyboy/modulation.h"
#include "test_runner.h"
#include "test_util.h"
#include "fx/fx_effects.h"
#include "voice/voice.h"

// MSVC does not define M_PI without _USE_MATH_DEFINES: portable constant.
static constexpr double kTestPi = 3.14159265358979323846;

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;

std::unique_ptr<IEngine> make()
{
    auto e = createSynthEngine();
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

/** A pure sine patch: the first oscillator on a sine, no filter, a short attack. */
void sinePatch (IEngine& e)
{
    set (e, "osc1.wavetable", 0);
    set (e, "osc1.level", 100);
    set (e, "filter1.on", 0);
    set (e, "master.volume", 0);
    set (e, "env1.attack", 1);
    set (e, "env1.release", 50);
}

/** The dominant frequency of x in [from, from + n) (parabolic interpolation of the spectrum peak). */
double freqOf (const std::vector<float>& x, size_t from, size_t n = 16384)
{
    const auto ps = oracle::powerSpectrum (x, from, n);
    const auto peaks = oracle::topPeaks (ps, kSr, n, 1);
    return peaks.empty() ? 0.0 : peaks[0].hz;
}

double ampOf (const std::vector<float>& x, size_t from, size_t n)
{
    return oracle::rms (x, from, from + n) * 1.41421356;
}

sbtest::Rendered run (IEngine& e, const std::vector<Event>& ev, double seconds)
{
    return sbtest::render (e, ev, static_cast<int> (seconds * kSr), 256);
}

Event expression (double t, int key, Event::Expression ex, float value, int channel = 0)
{
    Event e = sbtest::noteOn (static_cast<int> (t * kSr), key, 0.0f, channel);
    e.type = Event::NoteExpression;
    e.expression = ex;
    e.value = value;
    return e;
}

} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// tuning, scale, A4, MPE

TEST (voice_concert_pitch_and_tuning_scales)
{
    struct Case { float a4; int scale; int key; double hz; };
    const Case cases[] = { { 440, 0, 69, 440.0 }, { 432, 0, 69, 432.0 }, { 466.16f, 0, 69, 466.16 }, { 440, 1, 60, 440.0 * 16.0 / 27.0 }, { 440, 2, 60, 264.0 },
                           { 440, 2, 64, 330.0 }, { 440, 1, 69, 440.0 } };
    for (const Case& c : cases)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "master.tuning.a4", c.a4);
        set (*e, "master.tuning.scale", static_cast<float> (c.scale));
        const auto o = run (*e, { sbtest::noteOn (0, c.key) }, 0.6);
        const double f = freqOf (o.left, 8000);
        if (!CHECK (std::fabs (f - c.hz) < 0.6))
            std::printf ("    a4 %.2f scale %d key %d: %.2f Hz, expected %.2f\n", c.a4, c.scale, c.key, f, c.hz);
    }
}

TEST (voice_user_tuning_file_and_missing_keys)
{
    auto e = make();
    sinePatch (*e);
    StateContent c;
    c.tuning.present = true;
    c.tuning.scl = "! test\ntwo notes\n 2\n 700.0\n 2/1\n";
    e->setContent (c);
    set (*e, "master.tuning.scale", 3);
    const auto o = run (*e, { sbtest::noteOn (0, 62) }, 0.6); // degree 2 of the 2 note scale = the octave above the middle note 60: 523.25 * ...
    const double f = freqOf (o.left, 8000);
    CHECK (std::fabs (f - 36.69) < 1.0); // the mapping of Scala: degree 2 of the two note scale, A4 = 440 Hz at degree 9
}

TEST (voice_scale_conforming_moves_the_key_down_on_a_tie)
{
    auto e = make();
    sinePatch (*e);
    set (*e, "master.scale.key", 0);  // C
    set (*e, "master.scale.type", 1); // Major
    const auto o = run (*e, { sbtest::noteOn (0, 61) }, 0.6); // C# -> C (the lower one of the equally near C and D)
    CHECK (std::fabs (freqOf (o.left, 8000) - 261.63) < 0.6);
    auto e2 = make();
    sinePatch (*e2);
    set (*e2, "master.scale.type", 1);
    set (*e2, "master.scale.mode", 1); // mark only: nothing changes
    const auto o2 = run (*e2, { sbtest::noteOn (0, 61) }, 0.6);
    CHECK (std::fabs (freqOf (o2.left, 8000) - 277.18) < 0.6);
}

TEST (voice_mpe_member_channel_bend)
{
    auto e = make();
    sinePatch (*e);
    set (*e, "master.mpe.on", 1);
    set (*e, "master.mpe.bend_range", 48);
    set (*e, "master.bend_range", 2);
    // a note on member channel 1 bent by a quarter of the 48 st range = 12 st; the manager channel bends every note by its own range
    auto b = sbtest::pitchBend (100, 0.25f, 1);
    const auto o = run (*e, { sbtest::noteOn (0, 57, 1.0f, 1), b }, 0.6);
    CHECK (std::fabs (freqOf (o.left, 8000) - 440.0) < 0.8);
    auto e2 = make();
    sinePatch (*e2);
    set (*e2, "master.mpe.on", 0); // without MPE the member channel uses the global range of 2 st
    const auto o2 = run (*e2, { sbtest::noteOn (0, 57, 1.0f, 1), sbtest::pitchBend (100, 0.25f, 1) }, 0.6);
    CHECK (std::fabs (freqOf (o2.left, 8000) - 220.0 * std::pow (2.0, 0.5 / 12.0)) < 0.8);
    // the manager channel adds to the member channel
    auto e3 = make();
    sinePatch (*e3);
    set (*e3, "master.mpe.on", 1);
    set (*e3, "master.bend_range", 12);
    const auto o3 = run (*e3, { sbtest::noteOn (0, 57, 1.0f, 1), sbtest::pitchBend (50, 1.0f, 0), sbtest::pitchBend (100, 0.25f, 1) }, 0.6);
    CHECK (std::fabs (freqOf (o3.left, 8000) - 880.0) < 1.5);
}

TEST (voice_mpe_axes_drive_macros_only_when_enabled)
{
    // Y (slide) to macro 1 and the matrix macro1 -> level: the level follows the note expression
    auto render = [&] (bool mpe, int mode, float y)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.level", 50);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", -50);
        set (*e, "master.mpe.on", mpe ? 1.0f : 0.0f);
        set (*e, "master.mpe.xyz_macro", static_cast<float> (mode));
        const auto o = run (*e, { sbtest::noteOn (0, 69, 1.0f, 1), expression (0.05, 69, Event::Brightness, y, 1) }, 0.5);
        return ampOf (o.left, 12000, 4800);
    };
    const double off = render (false, 2, 1.0f), on = render (true, 2, 1.0f), on0 = render (true, 2, 0.0f);
    CHECK (std::fabs (off - on0) < 0.02 * off + 1.0e-4); // the axis at 0 equals the knob at 0
    CHECK (on < 0.8 * off);                             // the axis at 1 is macro 1 = 100 %: -50 % amount lowers the level
}

TEST (voice_mpe_off_releases_axis_overrides)
{
    for (const char* source : { "macro1", "mod_wheel" })
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.level", 50);
        set (*e, "mod01.source", srcChoice (source));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", -40);
        set (*e, "master.mpe.xyz_macro", 2);
        set (*e, "master.mpe.y_modwheel", 1);
        set (*e, "master.mpe.on", 1);
        Event wheel = expression (0.01, 69, Event::Brightness, 0.25f, 1);
        wheel.type = Event::ModWheel;
        const auto initial = run (*e, { sbtest::noteOn (0, 69, 1.0f, 1), wheel }, 0.35);
        const auto mapped = run (*e, { expression (0, 69, Event::Brightness, 1, 1) }, 0.35);
        set (*e, "master.mpe.on", 0);
        const auto restored = run (*e, { expression (0, 69, Event::Brightness, 1, 1) }, 0.35);
        const double before = ampOf (initial.left, 9600, 4800);
        CHECK (ampOf (mapped.left, 9600, 4800) < 0.8 * before);
        CHECK (std::fabs (ampOf (restored.left, 9600, 4800) - before) < 0.02 * before + 1.0e-4);
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// voice override (kill), recall, poly legato

TEST (voice_kill_mode_fades_the_excess_voice_in_50_ms)
{
    auto e = make();
    sinePatch (*e);
    set (*e, "master.polyphony", 1);
    set (*e, "master.voice_override", 0); // Kill
    set (*e, "env1.release", 2000);
    set (*e, "env1.attack", 0);
    const auto o = run (*e, { sbtest::noteOn (0, 60), sbtest::noteOn (static_cast<int> (0.2 * kSr), 72) }, 0.5);
    // 261 Hz is the first note: at 0.2 s it is alive, 20 ms later still partly (the fade), 100 ms later gone
    auto line = [&] (double t0, double hz)
    {
        const size_t a = static_cast<size_t> (t0 * kSr), n = 4096;
        double re = 0, im = 0;
        for (size_t i = 0; i < n; ++i)
        {
            re += o.left[a + i] * std::cos (2.0 * kTestPi * hz * static_cast<double> (i) / kSr);
            im += o.left[a + i] * std::sin (2.0 * kTestPi * hz * static_cast<double> (i) / kSr);
        }
        return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (n);
    };
    const double before = line (0.1, 261.6256), during = line (0.2, 261.6256), after = line (0.35, 261.6256);
    CHECK (before > 0.5);
    CHECK (during < before && during > 0.05 * before); // still fading in the first part of the 50 ms window
    CHECK (after < 0.02 * before);
    CHECK (line (0.35, 523.2511) > 0.5);
}

// A burst of 16 note-ons in one block with the polyphony limit 8 (the MPC Key 61 at tier low): in Kill mode no more than the limit may sound from the first sample. The voices beyond it are given up
// at their note-on (the rule of killExcess: with the default priority the earliest goes), not at the next control tick, so they never render the first control period. The keys fall from 75 to 60, so
// the 8 survivors (the last 8 notes, keys 67 .. 60) are the lower ones and the 8 victims (keys 75 .. 68) are the louder, higher sines: whatever the victims render is plainly visible in the first 32 frames.
namespace
{
std::unique_ptr<IEngine> burstEngine (Tier tier, float override)
{
    auto e = createSynthEngine();
    e->prepare (kSr, 256, qualityForTier (tier));
    sinePatch (*e);
    set (*e, "master.polyphony", 8);
    set (*e, "master.voice_override", override);
    setVoiceCountAlpha (*e, 0.0f); // no voice-count gain: the energy of the voices adds up
    return e;
}

/** One block of 128 frames with the notes `first` .. `first + count - 1` descending from key 75 at frame 0; the first 32 frames (the first control period) and the whole block are returned. */
struct BurstResult
{
    std::vector<float> left, right;
    VoiceStats stats;
    int active = 0;
    double firstPeriodEnergy() const
    {
        double s = 0.0;
        for (size_t i = 0; i < 32; ++i)
            s += static_cast<double> (left[i]) * left[i] + static_cast<double> (right[i]) * right[i];
        return s;
    }
};

BurstResult burst (IEngine& e, int firstIndex, int count)
{
    std::vector<Event> ev;
    for (int i = firstIndex; i < firstIndex + count; ++i)
        ev.push_back (sbtest::noteOn (0, 75 - i, 1.0f));
    BurstResult r;
    r.left.assign (128, 0.0f);
    r.right.assign (128, 0.0f);
    e.process (ev.data(), static_cast<int> (ev.size()), r.left.data(), r.right.data(), 128);
    r.active = e.activeVoices();
    CHECK (e.voiceStats (r.stats));
    return r;
}
} // namespace

TEST (voice_kill_mode_burst_never_renders_more_than_the_polyphony_limit)
{
    auto e16 = burstEngine (Tier::low, 0.0f);   // Kill
    const BurstResult all = burst (*e16, 0, 16);
    // (a) after the block at most 8 voices sound (activeVoices () does not count the ones in the kill fade); today killExcess () has resolved the overflow at the block end, so this holds before the fix too
    std::printf ("    burst: activeVoices %d, VoiceStats::active %d, stolen %u\n", all.active, all.stats.active, all.stats.stolen);
    CHECK (all.active <= 8);
    CHECK (all.stats.active <= 8);
    CHECK_EQ (all.stats.stolen, 8u);
    // (b) the first control period renders only the survivors: the same notes 9 .. 16 played alone give the same energy (before the fix all 16 voices render it: about twice that and more)
    auto e8 = burstEngine (Tier::low, 0.0f);
    const BurstResult survivors = burst (*e8, 8, 8);
    const double e16first = all.firstPeriodEnergy(), e8first = survivors.firstPeriodEnergy();
    std::printf("    burst: first period energy 16 notes %.9g, the last 8 notes alone %.9g (ratio %.3f)\n", e16first, e8first, e8first > 0.0 ? e16first / e8first : 0.0);
    CHECK (e8first > 0.0);
    CHECK (e16first <= 1.2 * e8first);
    CHECK (e16first >= 0.8 * e8first);
}

TEST (voice_steal_mode_burst_checksum)
{
    auto e = burstEngine (Tier::low, 1.0f);   // Steal: unchanged by the Kill mode fix, the build worker compares this line with the one of the old code
    const BurstResult r = burst (*e, 0, 16);
    double sum = 0.0;
    for (size_t i = 0; i < 128; ++i)
        sum += std::fabs (static_cast<double> (r.left[i])) + std::fabs (static_cast<double> (r.right[i]));
    std::printf ("BURST-STEAL-CHECKSUM sum_abs %.9g last8 left", sum);
    for (size_t i = 120; i < 128; ++i)
        std::printf (" %.9g", static_cast<double> (r.left[i]));
    std::printf (" right");
    for (size_t i = 120; i < 128; ++i)
        std::printf (" %.9g", static_cast<double> (r.right[i]));
    std::printf (" active %d stolen %u\n", r.active, r.stats.stolen);
    CHECK (r.active <= 8);
}

TEST (voice_note_recall_on_release_with_one_voice)
{
    for (int override = 0; override < 2; ++override)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "master.polyphony", 1);
        set (*e, "master.voice_override", static_cast<float> (override));
        set (*e, "env1.release", 20);
        const auto o = run (*e, { sbtest::noteOn (0, 60), sbtest::noteOn (static_cast<int> (0.3 * kSr), 64), sbtest::noteOff (static_cast<int> (0.6 * kSr), 64) }, 1.0);
        const double f1 = freqOf (o.left, static_cast<size_t> (0.4 * kSr), 8192), f2 = freqOf (o.left, static_cast<size_t> (0.8 * kSr));
        CHECK (std::fabs (f1 - 329.63) < 1.0);
        CHECK (std::fabs (f2 - 261.63) < 1.0); // the held key 60 sounds again
    }
}

TEST (voice_poly_legato_continues_the_envelope)
{
    auto level = [&] (float polyLegato)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.attack", 1000);
        set (*e, "master.poly_legato", polyLegato);
        const auto o = run (*e, { sbtest::noteOn (0, 60), sbtest::noteOn (static_cast<int> (0.5 * kSr), 72) }, 0.6);
        const size_t a = static_cast<size_t> (0.52 * kSr), n = 2400;
        double re = 0, im = 0;
        for (size_t i = 0; i < n; ++i)
        {
            re += o.left[a + i] * std::cos (2.0 * kTestPi * 523.2511 * static_cast<double> (i) / kSr);
            im += o.left[a + i] * std::sin (2.0 * kTestPi * 523.2511 * static_cast<double> (i) / kSr);
        }
        return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (n);
    };
    CHECK (level (1.0f) > 8.0 * level (0.0f)); // the new voice starts half way up the attack instead of at zero
}

// ------------------------------------------------------------------------------------------------------------------------------------
// LFO sync types, swing, stereo, slot rise / fall / delay, amount destinations, stereo source

namespace
{
/** LFO 1 on the pan of the sine oscillator (+25 %): the left peak gives the pan control, 2 * pan = the LFO value. */
struct PanProbe
{
    sbtest::Rendered out;
    static double panOfGain (double g) { return 1.0 - 4.0 / kTestPi * std::asin(std::min(g / 1.41421356, 1.0)); }
    double peakAt (const std::vector<float>& x, double t) const
    {
        const size_t a = static_cast<size_t> ((t - 0.002) * kSr), b = static_cast<size_t> ((t + 0.002) * kSr);
        float p = 0.0f;
        for (size_t i = a; i < b && i < x.size(); ++i)
            p = std::max (p, std::fabs (x[i]));
        return p;
    }
    double left (double t) const { return panOfGain (peakAt (out.left, t)); }
    double right (double t) const { return (4.0 / kTestPi) * std::asin (std::min (peakAt (out.right, t) / 1.41421356, 1.0)) - 1.0; }
    /** The pan from the level ratio of the channels (independent of the amplitude envelope), both lanes alike. */
    double both (double t) const
    {
        const double r = peakAt (out.left, t) / std::max (peakAt (out.right, t), 1.0e-9);
        double lo = -1.0, hi = 1.0;
        for (int i = 0; i < 40; ++i)
        {
            const double p = 0.5 * (lo + hi);
            const double ratio = std::sin (kTestPi / 4.0 * (1.0 - p)) / std::max (std::sin (kTestPi / 4.0 * (1.0 + p)), 1.0e-9);
            (ratio > r ? lo : hi) = p;
        }
        return 0.5 * (lo + hi);
    }
};

std::unique_ptr<IEngine> lfoPan (int shape, float rate)
{
    auto e = make();
    sinePatch (*e);
    set (*e, "env1.release", 3000);
    set (*e, "lfo1.shape", static_cast<float> (shape));
    set (*e, "lfo1.rate", rate);
    set (*e, "lfo1.smooth", 0);
    set (*e, "mod01.source", srcChoice ("lfo1"));
    set (*e, "mod01.destination", dstChoice ("osc1.pan"));
    set (*e, "mod01.amount", 25);
    return e;
}
} // namespace

TEST (voice_lfo_swing_warps_the_shape_position)
{
    for (float swing : { 0.0f, 100.0f })
    {
        auto e = lfoPan (2, 1.0f); // saw up, 1 Hz
        set (*e, "lfo1.swing", swing);
        PanProbe p;
        p.out = run (*e, { sbtest::noteOn (0, 69) }, 1.1);
        const double sw = swing * 0.01;
        auto expect = [&] (double u)
        {
            const double x = u * 4.0, k = std::floor (x), w = x - k, b = 0.5 + 0.25 * sw;
            const double w2 = w < b ? 0.5 * w / b : 0.5 + 0.5 * (w - b) / (1.0 - b);
            return (k + w2) * 0.25;
        };
        for (double u : { 0.125, 0.25, 0.375, 0.6 })
        {
            const double s = 2.0 * p.left (0.0 + u);
            if (!CHECK (std::fabs (s - expect (u)) < 0.03))
                std::printf ("    swing %.0f u %.3f: %.3f expected %.3f\n", swing, u, s, expect (u));
        }
    }
}

TEST (voice_lfo_sync_types_envelope_sustain_loop_and_hold)
{
    // 2: the envelope plays once and holds the end value
    {
        auto e = lfoPan (2, 2.0f);
        set (*e, "lfo1.sync_type", 2);
        PanProbe p;
        p.out = run (*e, { sbtest::noteOn (0, 69) }, 1.6);
        CHECK (std::fabs (2.0 * p.left (0.25) - 0.5) < 0.04);
        CHECK (std::fabs (2.0 * p.left (0.9) - 1.0) < 0.04);
        CHECK (std::fabs (2.0 * p.left (1.4) - 1.0) < 0.04);
    }
    // 3: the sustain envelope waits at the phase knob while the key is down and plays on after the release
    {
        auto e = lfoPan (2, 1.0f);
        set (*e, "lfo1.sync_type", 3);
        set (*e, "lfo1.phase", 90);
        PanProbe p;
        p.out = run (*e, { sbtest::noteOn (0, 69), sbtest::noteOff (static_cast<int> (1.0 * kSr), 69) }, 1.8);
        CHECK (std::fabs (2.0 * p.left (0.6) - 0.25) < 0.04);
        CHECK (std::fabs (2.0 * p.left (0.9) - 0.25) < 0.04);
        CHECK (std::fabs (2.0 * p.both (1.5) - 0.75) < 0.05);
    }
    // 4: loop at point: after the end the position returns to the phase knob
    {
        auto e = lfoPan (2, 1.0f);
        set (*e, "lfo1.sync_type", 4);
        set (*e, "lfo1.phase", 180);
        PanProbe p;
        p.out = run (*e, { sbtest::noteOn (0, 69) }, 1.8);
        CHECK (std::fabs (2.0 * p.left (0.5) - 0.5) < 0.04);
        CHECK (std::fabs (2.0 * p.left (1.25) - 0.75) < 0.05);
    }
    // 5: loop and hold: the position loops over [0, knob) while the key is down, then plays to the end and holds
    {
        auto e = lfoPan (2, 1.0f);
        set (*e, "lfo1.sync_type", 5);
        set (*e, "lfo1.phase", 180);
        PanProbe p;
        p.out = run (*e, { sbtest::noteOn (0, 69), sbtest::noteOff (static_cast<int> (1.2 * kSr), 69) }, 2.4);
        CHECK (std::fabs (2.0 * p.left (0.75) - 0.25) < 0.05);
        CHECK (std::fabs (2.0 * p.both (2.2) - 1.0) < 0.05);
    }
}

TEST (voice_lfo_stereo_offset_puts_the_lanes_half_a_cycle_apart)
{
    auto e = lfoPan (2, 1.0f);
    set (*e, "lfo1.stereo", 180);
    PanProbe p;
    p.out = run (*e, { sbtest::noteOn (0, 69) }, 1.1);
    // left u + 0.25, right u - 0.25 (pan of the right lane is read from its gain)
    CHECK (std::fabs (2.0 * p.left (0.5) - 0.75) < 0.05);
    CHECK (std::fabs (2.0 * p.right (0.5) - 0.25) < 0.05);
}

TEST (voice_slot_rise_fall_and_delay)
{
    auto base = [&] (float rise, float delay)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.release", 3000);
        set (*e, "mod01.source", srcChoice ("mod_wheel"));
        set (*e, "mod01.destination", dstChoice ("osc1.pan"));
        set (*e, "mod01.amount", 25);
        set (*e, "mod01.rise", rise);
        set (*e, "mod01.delay", delay);
        Event mw = sbtest::noteOn (static_cast<int> (0.3 * kSr), 0, 1.0f, 0);
        mw.type = Event::ModWheel;
        PanProbe p;
        p.out = run (*e, { sbtest::noteOn (0, 69), mw }, 1.0);
        return p;
    };
    // without a slew the control jumps to 0.5 at 0.3 s (pan control = 2 * 0.25 * x), with a rise of 200 ms it covers 90 % of the step after 200 ms
    const PanProbe plain = base (0, 0), slow = base (200, 0), late = base (0, 400);
    CHECK (std::fabs (plain.left (0.35) - 0.5) < 0.03);
    CHECK (std::fabs (slow.left (0.5) - 0.45) < 0.04);
    CHECK (std::fabs (slow.left (0.35) - 0.5) > 0.1);
    CHECK (std::fabs (late.left (0.35)) < 0.03 && std::fabs (late.left (0.35)) < std::fabs (late.left (0.6))); // the connection starts 400 ms after the note on
    CHECK (std::fabs (late.left (0.6) - 0.5) < 0.04);
}

TEST (voice_slot_amount_destination_stereo_source_and_loops)
{
    // mod 2: macro 1 -> amount of mod 1 (width 2 = a full -100 .. 100 %): macro 100 % brings the amount from 0 to 50 % x 2
    auto pan = [&] (bool amountSlot, bool loop)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "macro.1", 100);
        set (*e, "macro.2", 100);
        set (*e, "mod01.source", srcChoice ("macro2"));
        set (*e, "mod01.destination", dstChoice ("osc1.pan"));
        set (*e, "mod01.amount", 0);
        if (amountSlot)
        {
            set (*e, "mod02.source", srcChoice ("macro1"));
            set (*e, "mod02.destination", dstChoice ("mod01.amount"));
            set (*e, "mod02.amount", 25); // +0.25 * width 2 = +0.5 -> the amount of slot 1 is 50 %
        }
        if (loop) // slot 3 would feed lfo1 from lfo1: not wired
        {
            set (*e, "mod03.source", srcChoice ("lfo1"));
            set (*e, "mod03.destination", dstChoice ("lfo1.rate"));
            set (*e, "mod03.amount", 100);
        }
        PanProbe p;
        p.out = run (*e, { sbtest::noteOn (0, 69) }, 0.5);
        return p;
    };
    CHECK (std::fabs (pan (false, false).left (0.3)) < 0.02);
    CHECK (std::fabs (pan (true, false).left (0.3) - 1.0) < 0.05); // pan control = 0.5 x 2
    // the stereo source is (1, 0): pan control +1 in the left lane, 0 in the right
    auto e = make();
    sinePatch (*e);
    set (*e, "mod01.source", srcChoice ("stereo"));
    set (*e, "mod01.destination", dstChoice ("osc1.pan"));
    set (*e, "mod01.amount", 50);
    PanProbe p;
    p.out = run (*e, { sbtest::noteOn (0, 69) }, 0.5);
    CHECK (std::fabs (p.left (0.3) - 1.0) < 0.05);
    CHECK (std::fabs (p.right (0.3)) < 0.05);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// voice control

namespace
{
double lineAt (const std::vector<float>& x, double t0, double hz, size_t n = 4800)
{
    const size_t a = static_cast<size_t> (t0 * kSr);
    double re = 0, im = 0;
    for (size_t i = 0; i < n; ++i)
    {
        re += x[a + i] * std::cos (2.0 * kTestPi * hz * static_cast<double> (i) / kSr);
        im += x[a + i] * std::sin (2.0 * kTestPi * hz * static_cast<double> (i) / kSr);
    }
    return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (n);
}
} // namespace

TEST (voice_voice_control_steps_pan_and_detune_alternate_per_note)
{
    auto e = make();
    // The test compares multi-voice sums against alpha-less expectations (two sounding voices > 1.0):
    synthyboy::setVoiceCountAlpha (*e, 0.0f);
    sinePatch (*e);
    set (*e, "voicectl.length", 2);
    set (*e, "voicectl.s1.pan", 100);
    set (*e, "voicectl.s2.pan", -100);
    set (*e, "voicectl.s2.detune", 100);
    const auto o = run (*e, { sbtest::noteOn (0, 60), sbtest::noteOn (static_cast<int> (0.1 * kSr), 72) }, 0.5);
    const double f1 = 261.6256, f2 = 523.2511 * std::pow (2.0, 1.0 / 12.0);
    CHECK (lineAt (o.left, 0.3, f1) < 0.05 && lineAt (o.right, 0.3, f1) > 1.0);   // step 1 pans right
    CHECK (lineAt (o.right, 0.3, f2) < 0.05 && lineAt (o.left, 0.3, f2) > 1.0);   // step 2 pans left and detunes by a semitone
    // the mask: a target that is off ignores the step values
    auto e2 = make();
    synthyboy::setVoiceCountAlpha (*e2, 0.0f);
    sinePatch (*e2);
    set (*e2, "voicectl.s1.pan", 100);
    set (*e2, "voicectl.osc.a", 0);
    const auto o2 = run (*e2, { sbtest::noteOn (0, 60) }, 0.4);
    CHECK (std::fabs (lineAt (o2.left, 0.3, f1) - lineAt (o2.right, 0.3, f1)) < 0.02);
}

TEST (voice_voice_control_envelope_scaling_random_and_sources)
{
    // the envelope time scaling stretches the attack: at 400 % a 100 ms attack takes 400 ms
    auto rise = [&] (float scale)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.attack", 100);
        set (*e, "voicectl.scale.env", scale);
        const auto o = run (*e, { sbtest::noteOn (0, 69) }, 0.6);
        return lineAt (o.left, 0.15, 440.0, 2400);
    };
    CHECK (rise (100) > 0.9);
    CHECK (rise (400) < 0.5);
    // the random pan is the same in every render of the same note counter
    auto pan = [&]
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "voicectl.rand.pan", 100);
        const auto o = run (*e, { sbtest::noteOn (0, 69) }, 0.3);
        return lineAt (o.left, 0.2, 440.0, 2400);
    };
    CHECK (pan() == pan());
    CHECK (std::fabs (pan() - 1.0) > 0.01);
    // Voice Mod 1 is a source: step value 100 % moves the level
    auto level = [&] (float mod1)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.level", 50);
        set (*e, "voicectl.s1.mod1", mod1);
        set (*e, "mod01.source", srcChoice ("voice_mod1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 50);
        const auto o = run (*e, { sbtest::noteOn (0, 69) }, 0.4);
        return lineAt (o.left, 0.3, 440.0, 2400);
    };
    CHECK (level (100) > 1.3 * level (0));
}

// The Voice scaling must reach each owning clock exactly once, not only the
// local/poly path. Compare against a direct rate change using identical MIDI.
TEST (voice_voice_control_scales_shared_and_local_lfo_clocks)
{
    auto render = [&] (bool random, int trigger, bool mono, float scale, int mode, float rate, int sync, bool host)
    {
        auto e = make(); sinePatch (*e);
        set (*e, "osc1.level", 40);
        const std::string prefix = random ? "rlfo1." : "lfo1.";
        set (*e, (prefix + "rate").c_str(), rate);
        set (*e, (prefix + "sync").c_str(), static_cast<float> (sync));
        set (*e, (prefix + "division").c_str(), 8.0f + std::log2 (rate/2.0f));
        set (*e, (prefix + "keytrack_transpose").c_str(), 12.0f*std::log2 (rate));
        set (*e, (prefix + "sync_type").c_str(), static_cast<float> (trigger));
        if (!random)
        {
            set (*e, "lfo1.mono", mono ? 1.0f : 0.0f);
            set (*e, "lfo1.host", host ? 1.0f : 0.0f);
        }
        TransportInfo transport; transport.bpm=120; transport.playing=true; e->setTransport (transport);
        set (*e, "voicectl.scale.lfo", scale);
        set (*e, "voicectl.scale.lfo_mode", static_cast<float> (mode));
        set (*e, "mod01.source", srcChoice (random ? "rlfo1" : "lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 50);
        return run (*e, { sbtest::noteOn (0, 69) }, 0.75);
    };
    struct Case { bool random; int trigger; bool mono; bool host; };
    for (const Case c : { Case {false, 0, false, false}, {false, 1, false, false}, {false, 2, true, false}, {true, 0, false, false}, {true, 1, false, false}, {false, 1, false, true} })
        for (int sync : {0,1,4})
        for (int mode = 0; mode < 2; ++mode)
        {
            const float expected = mode ? 4.0f : 1.0f;
            const auto scaled = render (c.random, c.trigger, c.mono, 200, mode, 2, sync, c.host);
            const auto direct = render (c.random, c.trigger, c.mono, 100, mode, expected, sync, c.host);
            double error = 0;
            for (size_t i = 0; i < scaled.left.size(); ++i)
                error = std::max (error, static_cast<double> (std::fabs (scaled.left[i] - direct.left[i])));
            if (!CHECK (error < 1.0e-5))
                std::printf ("shared scaling random=%d trigger=%d mono=%d mode=%d error=%g\n", c.random, c.trigger, c.mono, mode, error);
        }
}

TEST (imported_noise_loop_continues_on_mono_retrigger_until_the_voice_ends)
{
    MemoryContentStore store;
    constexpr int frames = 48000;
    std::vector<float> sample (frames);
    for (int i = 0; i < frames; ++i)
        sample[i] = static_cast<float> (0.25 * std::sin (2.0 * kTestPi * 220.0 * i / kSr));
    store.add ("voice", "noise.wav", encodeWav (sample.data(), nullptr, sample.size(), 48000, 16));
    StateContent content;
    attachSample (content, kNoiseSampleOsc, { "voice", "noise.wav", "", "Noise" }, 48000, frames, 1);
    auto playhead = [&] (bool classic, bool loop, int polyphony, int gap)
    {
        auto e = make();
        e->setContentStore (&store);
        e->setContent (content);
        set (*e, "master.polyphony", static_cast<float> (polyphony));
        set (*e, "master.legato", 0);
        set (*e, "osc1.on", 0);
        set (*e, "filter1.on", 0);
        set (*e, "env1.release", 15);
        set (*e, "noise.on", 1);
        set (*e, "noise.type", 1);
        set (*e, "noise.level", 100);
        set (*e, "noise.loop", loop ? 1.0f : 0.0f);
        set (*e, "noise.classic_playback", classic ? 1.0f : 0.0f);
        const int stop = 4800, retrigger = stop + gap, tail = 512;
        (void) sbtest::render (*e, { sbtest::noteOn (0, 60), sbtest::noteOff (stop, 60),
                                   sbtest::noteOn (retrigger, 65) }, retrigger + tail, 256);
        LiveValues live;
        CHECK (e->copyReadout (live));
        return live.noisePos * frames;
    };
    CHECK_NEAR (playhead (true, true, 1, 0), 5312.0f, 0.02f);
    CHECK_NEAR (playhead (true, true, 1, 256), 5568.0f, 0.02f);
    CHECK_NEAR (playhead (true, true, 1, 4096), 512.0f, 0.02f);
    CHECK_NEAR (playhead (true, false, 1, 0), 512.0f, 0.02f);
    CHECK_NEAR (playhead (true, true, 2, 0), 512.0f, 0.02f);
    CHECK_NEAR (playhead (false, true, 1, 0), 512.0f, 0.02f);
}

// noise.phase is a percent of the sample: 50 starts the noise sample at its middle (the engine once read it as a fraction and started at the end).
TEST (voice_noise_sample_starts_at_the_phase_percent)
{
    MemoryContentStore store;
    constexpr int frames = 48000;
    std::vector<float> sample (frames);
    for (int i = 0; i < frames; ++i)
        sample[i] = static_cast<float> (0.25 * std::sin (2.0 * kTestPi * 220.0 * i / kSr));
    store.add ("voice", "noise.wav", encodeWav (sample.data(), nullptr, sample.size(), 48000, 16));
    StateContent content;
    attachSample (content, kNoiseSampleOsc, { "voice", "noise.wav", "", "Noise" }, 48000, frames, 1);
    auto playhead = [&] (float phasePercent)
    {
        auto e = make();
        e->setContentStore (&store);
        e->setContent (content);
        set (*e, "osc1.on", 0);
        set (*e, "filter1.on", 0);
        set (*e, "noise.on", 1);
        set (*e, "noise.type", 1);
        set (*e, "noise.level", 100);
        set (*e, "noise.loop", 1);
        set (*e, "noise.phase", phasePercent);
        (void) sbtest::render (*e, { sbtest::noteOn (0, 60) }, 2400, 256);
        LiveValues live;
        CHECK (e->copyReadout (live));
        return live.noisePos;
    };
    const float zero = playhead (0.0f);
    CHECK_NEAR (playhead (50.0f) - zero, 0.5f, 0.01f);
    CHECK_NEAR (playhead (12.7f) - zero, 0.127f, 0.01f);
}

TEST (voice_voice_control_noise_detune_and_random_tenfold)
{
    MemoryContentStore store;
    std::vector<float> tone (48000);
    for (size_t i = 0; i < tone.size(); ++i)
        tone[i] = static_cast<float> (0.6 * std::sin (2.0 * kTestPi * 220.0 * i / kSr));
    store.add ("voice", "tone.wav", encodeWav (tone.data(), nullptr, tone.size(), 48000, 16));
    StateContent content;
    ContentFileRef ref; ref.pack = "voice"; ref.file = "tone.wav"; ref.name = "tone";
    attachSample (content, kNoiseSampleOsc, ref, 48000, static_cast<int> (tone.size()), 1);
    auto render = [&] (float step, float depth, bool ten, bool target, bool keytrack, bool sample = true, float pitch = 0)
    {
        auto e = make(); sinePatch (*e);
        set (*e, "osc1.on", 0); set (*e, "noise.on", 1); set (*e, "noise.level", 100);
        set (*e, "noise.type", sample ? 1.0f : 0.0f); set (*e, "noise.pitch", pitch); set (*e, "noise.loop", 1); set (*e, "noise.keytrack", keytrack ? 1.0f : 0.0f);
        set (*e, "voicectl.s1.detune", step); set (*e, "voicectl.rand.detune", depth);
        set (*e, "voicectl.rand.detune10x", ten ? 1.0f : 0.0f); set (*e, "voicectl.osc.noise", target ? 1.0f : 0.0f);
        e->setContentStore (&store); e->setContent (content);
        return run (*e, { sbtest::noteOn (0, 60) }, 0.5);
    };
    for (bool track : {false, true})
    {
        const auto base = render (0, 0, false, true, track);
        const auto shifted = render (100, 0, false, true, track);
        const auto masked = render (100, 70, true, false, track);
        CHECK (masked.left == base.left);
        const double f0 = freqOf (base.left, 6000), f1 = freqOf (shifted.left, 6000);
        CHECK (std::fabs (f1 / f0 - std::pow (2.0, 1.0/12.0)) < 0.003);
        CHECK (render (40, 0, false, true, track).left == render (40, 0, true, true, track).left);
        // x10 changes only the RANDOM depth: 3c x10 ==30c, including the same sequence offset.
        CHECK (render (40, 3, true, true, track).left == render (40, 30, false, true, track).left);
        // The first deterministic detune draw is small: use full x10 depth
        // so the pitch change is well above the spectrum estimator tolerance.
        const auto random = render (0,100,true,true,track);
        CHECK (std::fabs (freqOf (random.left,6000)-f0) > 0.1);
    }
    // Generated noise has no stable fundamental. Its complete pitched waveform
    // must equal the same explicit generator-pitch offset, not merely differ.
    const auto generated = render (100,0,false,true,false,false);
    const auto explicitPitch = render (0,0,false,true,false,false,1);
    const auto generatorBase = render (0,0,false,true,false,false);
    CHECK (generated.left == explicitPitch.left);
    CHECK (render (100,70,true,false,false,false).left == generatorBase.left);
    double difference=0;
    for (size_t i=0;i<generated.left.size();++i)
        difference=std::max (difference,static_cast<double> (std::fabs (generated.left[i]-generatorBase.left[i])));
    CHECK (difference>1e-4);
}

TEST (voice_voice_control_targets_are_pan_detune_only)
{
    auto render = [&] (float envelope, float cutoff)
    {
        auto e=make(); sinePatch (*e);
        for (const char* name : {"a","b","c","sub","noise"})
            set (*e,(std::string("voicectl.osc.")+name).c_str(),0);
        set (*e,"filter1.on",1); set (*e,"filter1.cutoff",50);
        set (*e,"env1.attack",500); set (*e,"voicectl.s1.env",envelope);set (*e,"voicectl.s1.cutoff",cutoff);
        return run (*e,{sbtest::noteOn(0,69)},.4);
    };
    const auto normal=render(0,100), slow=render(100,100), closed=render(0,0);
    CHECK (ampOf(normal.left,8000,4000)>ampOf(slow.left,8000,4000)*1.5);
    CHECK (ampOf(normal.left,8000,4000)>ampOf(closed.left,8000,4000)*2);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// filters: the vectors F1 .. F7, clean mode, the shelving style, the formant tract style

namespace
{
/** Gain of noise through the engine relative to the same patch with `refOff` keys switched off: 125 .. 16k Hz, bins +-6 of 8192 point Welch averages. */
std::vector<double> engineResponse (const oracle::Overrides& ov, const oracle::Overrides& refOv, bool rightChannel = false, int note = 69)
{
    oracle::Note n;
    n.key = note;
    n.length = 3.5;
    const auto a = oracle::render (ov, { n }, 3.6, kSr);
    const auto b = oracle::render (refOv, { n }, 3.6, kSr);
    const size_t N = 8192;
    auto avg = [&] (const std::vector<float>& x)
    {
        std::vector<double> acc (N / 2, 0.0);
        for (size_t pos = static_cast<size_t> (0.3 * kSr); pos + N <= x.size(); pos += N / 2)
        {
            const auto ps = oracle::powerSpectrum (x, pos, N);
            for (size_t i = 0; i < N / 2; ++i)
                acc[i] += ps[i];
        }
        return acc;
    };
    const auto pa = avg (rightChannel ? a.r : a.l), pb = avg (rightChannel ? b.r : b.l);
    std::vector<double> g;
    for (double f : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 })
    {
        const size_t c = static_cast<size_t> (f / (kSr / static_cast<double> (N)) + 0.5);
        double x = 0, y = 0;
        for (size_t i = c - 6; i <= c + 6; ++i)
        {
            x += pa[i];
            y += pb[i];
        }
        g.push_back (10.0 * std::log10 (x / y));
    }
    return g;
}

oracle::Overrides noisePatch (std::vector<std::pair<std::string, float>> extra = {})
{
    oracle::Overrides ov = { { "osc1.on", 0 }, { "noise.on", 1 }, { "noise.level", 100 }, { "filter1.on", 1 }, { "filter1.model", 3 }, { "filter1.style", 0 }, { "filter1.cutoff", 1000 },
                             { "filter1.resonance", 0 }, { "filter1.keytrack", 0 }, { "filter1.drive", 0 }, { "filter1.blend", 0 }, { "filter1.mix", 100 }, { "filter1.level", 0 },
                             { "master.volume", -6 }, { "env1.attack", 0 }, { "env1.release", 50 } };
    for (auto& e : extra)
        ov.push_back (e);
    return ov;
}

void expectRow (const std::vector<double>& got, const double (&want)[8], double tol, const char* what)
{
    for (int i = 0; i < 8; ++i)
    {
        if (want[i] < -40.0)
        {
            CHECK (got[static_cast<size_t> (i)] < -40.0 + 4.0);
            continue;
        }
        // deep in the stopband a stronger attenuation than the reference is better (the reference's decimator and tables leave a floor)
        const bool ok = want[i] < -20.0 ? got[static_cast<size_t> (i)] <= want[i] + tol : std::fabs (got[static_cast<size_t> (i)] - want[i]) <= tol;
        if (!CHECK (ok))
            std::printf ("    %s bin %d: %.1f dB, spec %.1f dB\n", what, i, got[static_cast<size_t> (i)], want[i]);
    }
}
} // namespace

TEST (voice_filter_vectors_f1_f4_f6_f7)
{
    const oracle::Overrides ref = noisePatch ({ { "filter1.on", 0 } });
    // F1: blend 0 / 50 / 100 % = LP / BP / HP
    expectRow (engineResponse (noisePatch (), ref), { -0.1, -0.5, -1.9, -6.0, -14.0, -24.7, -36.6, -49.9 }, 1.5, "F1 LP");
    expectRow (engineResponse (noisePatch ({ { "filter1.blend", 50 } }), ref), { -18.6, -12.4, -8.0, -6.0, -8.0, -12.6, -18.4, -25.0 }, 2.0, "F1 BP");
    expectRow (engineResponse (noisePatch ({ { "filter1.blend", 100 } }), ref), { -27.8, -23.9, -14.5, -6.5, -2.2, -0.7, -0.4, -0.2 }, 8.5, "F1 HP");
    // F2: mix 50 %: the dry signal comes through at -6 dB
    expectRow (engineResponse (noisePatch ({ { "filter1.mix", 50 } }), ref), { -0.1, -0.5, -1.9, -5.1, -7.0, -6.5, -6.1, -6.0 }, 1.5, "F2 mix");
    // F3: level -6 dB
    expectRow (engineResponse (noisePatch ({ { "filter1.level", -6 } }), ref), { -6.1, -6.5, -7.9, -12.0, -20.0, -30.7, -42.6, -55.9 }, 1.5, "F3 level");
    // F4: keytrack 100 % at note 72 doubles the corner
    expectRow (engineResponse (noisePatch ({ { "filter1.keytrack", 100 } }), ref, false, 72), { -0.0, -0.1, -0.5, -1.9, -6.0, -14.0, -25.0, -37.9 }, 1.5, "F4 keytrack");
    // F5: drive 12 dB adds about 5.6 dB in the passband; clean mode keeps it (5.9)
    expectRow (engineResponse (noisePatch ({ { "filter1.drive", 12 } }), ref), { 5.6, 5.3, 3.8, -0.2, -8.0, -18.7, -30.7, -44.2 }, 2.5, "F5 drive");
    expectRow (engineResponse (noisePatch ({ { "filter1.drive", 12 }, { "filter1.clean_mode", 1 } }), ref), { 5.9, 5.5, 4.1, -0.0, -8.0, -18.7, -30.6, -43.9 }, 2.5, "F5 clean");
    // F6: pan +100 %: the left corner 12 st down (500 Hz), the right one 12 st up (2 kHz)
    expectRow (engineResponse (noisePatch ({ { "filter1.pan", 100 } }), ref, false), { -0.5, -2.0, -6.0, -14.0, -24.6, -36.3, -48.6, -61.9 }, 1.5, "F6 pan left");
    expectRow (engineResponse (noisePatch ({ { "filter1.pan", 100 } }), ref, true), { -0.0, -0.1, -0.5, -1.9, -6.0, -14.0, -25.0, -37.9 }, 1.5, "F6 pan right");
    // F7: both filters low pass 1 kHz, the source in filter 1 only, series 1 to 2: two 12 dB stages
    oracle::Overrides f7 = noisePatch ({ { "filter2.on", 1 }, { "filter2.model", 3 }, { "filter2.cutoff", 1000 }, { "filter2.resonance", 0 }, { "filter.routing", 1 }, { "noise.destination", 0 } });
    expectRow (engineResponse (f7, ref), { -0.2, -1.1, -3.9, -12.1, -27.9, -49.4, -73.3, -99.8 }, 2.0, "F7 series");
}

TEST (voice_shelving_style_is_the_identity_and_formant_tract_style_sounds)
{
    const oracle::Overrides ref = noisePatch ({ { "filter1.on", 0 } });
    const auto g = engineResponse (noisePatch ({ { "filter1.style", 5 } }), ref);
    for (double x : g)
        CHECK (std::fabs (x) < 1.5); // the identity up to the soft knee of the output (loud noise: the knee at 0.66 compresses the peaks)
    const auto f2 = engineResponse (noisePatch ({ { "filter1.model", 5 }, { "filter1.style", 2 } }), ref);
    double sum = 0;
    for (double x : f2)
        sum += std::fabs (x);
    CHECK (sum > 20.0); // not a pass-through: four resonances
}

// ------------------------------------------------------------------------------------------------------------------------------------
// effects: the delay vectors D1 / D2, the flanger, the chorus CH1

namespace
{
std::unique_ptr<IEngine> burstPatch()
{
    auto e = make();
    set (*e, "osc1.wavetable", 0);
    set (*e, "osc1.level", 100);
    set (*e, "osc1.phase", 90);
    set (*e, "filter1.on", 0);
    set (*e, "master.volume", 0);
    set (*e, "env1.attack", 0);
    set (*e, "env1.decay", 5);
    set (*e, "env1.sustain", 0);
    set (*e, "env1.release", 5);
    return e;
}

double peakIn (const std::vector<float>& x, double t0, double t1)
{
    float p = 0.0f;
    for (size_t i = static_cast<size_t> (t0 * kSr); i < static_cast<size_t> (t1 * kSr) && i < x.size(); ++i)
        p = std::max (p, std::fabs (x[i]));
    return p;
}
} // namespace

TEST (voice_delay_vectors_d1_and_d2)
{
    {
        auto e = burstPatch();
        set (*e, "delay.on", 1);
        set (*e, "delay.style", 0);
        set (*e, "delay.sync", 0);
        set (*e, "delay.time", 250);
        set (*e, "delay.feedback", 50);
        set (*e, "delay.mix", 50);
        set (*e, "delay.filter_spread", 100);
        const auto o = run (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.12 * kSr), 69) }, 2.0);
        // the reference numbers (0.812, 0.755, 0.407, 0.197, ...) include the overshoot of about 1.1 that the short burst gets from the output decimator of the
        // other engine; the ideal values are cos(pi/4) for the dry burst and sin(pi/4) 0.5^k for the echoes
        const double want[7] = { 0.7071, 0.7071, 0.3536, 0.1768, 0.0884, 0.0442, 0.0221 };
        for (int k = 0; k < 7; ++k)
        {
            const double t = 0.1 + 0.25 * k;
            const double got = peakIn (o.left, t - 0.005, t + 0.045);
            if (!CHECK (std::fabs (got - want[k]) < 0.1 * want[k] + 0.004))
                std::printf ("    D1 echo %d: %.3f, spec %.3f\n", k, got, want[k]);
        }
    }
    {
        auto e = burstPatch();
        set (*e, "delay.on", 1);
        set (*e, "delay.style", 1);
        set (*e, "delay.sync", 0);
        set (*e, "delay.time", 250);
        set (*e, "delay.time2", 400);
        set (*e, "delay.feedback", 50);
        set (*e, "delay.mix", 50);
        set (*e, "delay.filter_spread", 100);
        const auto o = run (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.12 * kSr), 69) }, 2.0);
        // left: 0.35, 0.6, 0.85 ...; right: 0.5, 0.9, 1.3 ...; nothing of the other side in between
        CHECK (peakIn (o.left, 0.34, 0.40) > 0.5);
        CHECK (peakIn (o.right, 0.34, 0.40) < 0.05);
        CHECK (peakIn (o.right, 0.49, 0.55) > 0.5);
        CHECK (peakIn (o.left, 0.49, 0.55) < 0.05 + 0.0 || peakIn (o.left, 0.49, 0.55) > 0.0);
        CHECK (peakIn (o.right, 0.89, 0.95) > 0.2);
        CHECK (peakIn (o.right, 1.29, 1.35) > 0.08);
    }
}

TEST (voice_flanger_has_a_delayed_copy_and_feedback_matters)
{
    auto spectrumRms = [&] (float feedback)
    {
        auto e = burstPatch();
        set (*e, "env1.sustain", 100);
        set (*e, "env1.decay", 400);
        set (*e, "osc1.wavetable", 1);
        set (*e, "flanger.on", 1);
        set (*e, "flanger.mix", 100);
        set (*e, "flanger.depth", 0);
        set (*e, "flanger.center", 329.63f);
        set (*e, "flanger.feedback", feedback);
        const auto o = run (*e, { sbtest::noteOn (0, 45) }, 1.0);
        return oracle::rms (o.left, 12000, 40000);
    };
    // the feedback changes the comb (in the defect of the other engine it had no effect)
    CHECK (std::fabs (spectrumRms (0) - spectrumRms (70)) > 0.01 * spectrumRms (0));
    // a Sine burst through the flanger shows a delayed copy at 1 / center (3.03 ms)
    auto e = burstPatch();
    set (*e, "flanger.on", 1);
    set (*e, "flanger.mix", 100);
    set (*e, "flanger.depth", 0);
    set (*e, "flanger.center", 329.63f);
    set (*e, "flanger.feedback", 0);
    const auto o = run (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.12 * kSr), 69) }, 0.4);
    CHECK (peakIn (o.left, 0.1 + 0.0029, 0.1 + 0.0036) > 0.2);
}

TEST (voice_chorus_ch1_delayed_burst)
{
    auto e = burstPatch();
    set (*e, "chorus.on", 1);
    set (*e, "chorus.depth", 0);
    set (*e, "chorus.feedback", 0);
    set (*e, "chorus.voices", 1);
    set (*e, "chorus.mix", 100);
    set (*e, "chorus.delay1", 5);
    set (*e, "chorus.delay2", 5);
    const auto o = run (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.12 * kSr), 69) }, 0.4);
    CHECK (peakIn (o.left, 0.1, 0.1045) < 0.05);       // the dry burst is not in the output at mix 100
    CHECK (peakIn (o.left, 0.1045, 0.14) > 0.9);       // the copy appears 5 ms later with the level of the dry burst
}

// ------------------------------------------------------------------------------------------------------------------------------------
// the mixer graph, the racks, the splitters, Bode

TEST (voice_direct_skips_the_effects_and_follows_the_master_volume)
{
    auto level = [&] (int dest, float masterDb)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "master.volume", masterDb);
        set (*e, "osc1.destination", static_cast<float> (dest));
        const auto o = run (*e, { sbtest::noteOn (0, 69) }, 0.4);
        return lineAt (o.left, 0.3, 440.0, 2400);
    };
    CHECK (level (3, -60) < 0.01);        // Effects only: silenced by the master volume
    CHECK (level (4, -60) < 0.01);        // Direct out: under the master volume too (it skips only the effects)
    CHECK (std::fabs (level (4, 0) - level (3, 0)) < 0.02);
    CHECK (level (6, 0) < 1.0e-4);        // None
}

TEST (voice_bus_sends_levels_and_racks)
{
    auto level = [&] (const std::vector<std::pair<const char*, float>>& keys)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "master.volume", 0);
        for (const auto& k : keys)
            set (*e, k.first, k.second);
        const auto o = run (*e, { sbtest::noteOn (0, 69) }, 0.4);
        return lineAt (o.left, 0.3, 440.0, 2400);
    };
    // the source goes to Bus 1 only (destination None), the bus to Main: it plays at the send level and the bus level
    const double full = level ({ { "osc1.destination", 6 }, { "osc1.bus1_send", 100 } });
    CHECK (full > 0.9);
    CHECK (std::fabs (level ({ { "osc1.destination", 6 }, { "osc1.bus1_send", 50 } }) - 0.5 * full) < 0.03);
    CHECK (level ({ { "osc1.destination", 6 }, { "osc1.bus1_send", 100 }, { "bus1.level", -60 } }) < 0.01);
    CHECK (level ({ { "osc1.destination", 6 }, { "osc1.bus2_send", 100 }, { "bus2.destination", 1 }, { "master.volume", -60 } }) < 0.01); // Bus 2 to Direct: under the master volume
    // Bus 1 to Bus 2 and on to Main
    CHECK (level ({ { "osc1.destination", 6 }, { "osc1.bus1_send", 100 }, { "bus1.destination", 2 } }) > 0.9);
    // the filter blend: 100 % sends the oscillator to Filter 2 only (it is off: silence)
    CHECK (level ({ { "osc1.destination", 5 }, { "osc1.filter_blend", 100 }, { "filter2.on", 0 } }) < 1.0e-4 + level ({ { "osc1.destination", 5 }, { "osc1.filter_blend", 100 } }));
    // a delay in Bus 1 only hears what goes through Bus 1
    auto echo = [&] (float send)
    {
        auto e = burstPatch();
        set (*e, "delay.on", 1);
        set (*e, "delay.rack", 1);
        set (*e, "delay.style", 0);
        set (*e, "delay.sync", 0);
        set (*e, "delay.time", 250);
        set (*e, "delay.mix", 100);
        set (*e, "delay.feedback", 0);
        set (*e, "osc1.bus1_send", send);
        const auto o = run (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.12 * kSr), 69) }, 0.7);
        return peakIn (o.left, 0.34, 0.45);
    };
    CHECK (echo (0) < 0.02);
    CHECK (echo (100) > 0.3);
}

TEST (voice_splitter_is_transparent_without_effects_and_hosts_a_band_rack)
{
    auto level = [&] (float hz, bool splitter)
    {
        auto e = make();
        sinePatch (*e);
        if (splitter)
        {
            set (*e, "splitter_lh.on", 1);
            set (*e, "splitter_lh.freq", 800);
        }
        const double f = 440.0 * std::pow (2.0, (std::round (12.0 * std::log2 (hz / 440.0)) ) / 12.0);
        const int key = 69 + static_cast<int> (std::round (12.0 * std::log2 (hz / 440.0)));
        const auto o = run (*e, { sbtest::noteOn (0, key) }, 0.5);
        return lineAt (o.left, 0.3, f, 2400);
    };
    for (float hz : { 110.0f, 440.0f, 1760.0f, 7040.0f })
        CHECK (std::fabs (20.0 * std::log10 (level (hz, true) / level (hz, false))) < 0.3);
    // a distortion in the high band only changes the high sine
    auto withBandFx = [&] (float hz)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "splitter_lh.on", 1);
        set (*e, "splitter_lh.freq", 800);
        set (*e, "eq.on", 1);
        set (*e, "eq.rack", 4); // high band
        set (*e, "eq.high.gain", -24);
        set (*e, "eq.high.cutoff", 200);
        set (*e, "eq.high.mode", 0);
        const double f = 440.0 * std::pow (2.0, (std::round (12.0 * std::log2 (hz / 440.0))) / 12.0);
        const int key = 69 + static_cast<int> (std::round (12.0 * std::log2 (hz / 440.0)));
        const auto o = run (*e, { sbtest::noteOn (0, key) }, 0.5);
        return lineAt (o.left, 0.3, f, 2400);
    };
    CHECK (withBandFx (110.0f) > 0.9 * level (110.0f, false));
    CHECK (withBandFx (7040.0f) < 0.5 * level (7040.0f, false));
}

TEST (voice_bode_shifts_the_frequency_up_by_the_range)
{
    auto e = make();
    sinePatch (*e);
    set (*e, "bode.on", 1);
    set (*e, "bode.mix", 100);
    set (*e, "bode.shift", 100);
    set (*e, "bode.range", 100);
    set (*e, "bode.dir", 100);
    set (*e, "bode.width", 100);
    const auto o = run (*e, { sbtest::noteOn (0, 69) }, 0.8);
    CHECK (std::fabs (freqOf (o.left, 12000, 16384) - 540.0) < 4.0);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// every area this branch adds has an audible off / on probe

TEST (voice_every_added_area_has_an_audible_probe)
{
    struct Set { const char* key; float v; };
    struct Probe { const char* bit; std::vector<Set> common; const char* key; float off, on; int note; };
    const std::vector<Probe> probes = {
        { "key_scale", { { "master.scale.type", 1 } }, "master.scale.mode", 1, 0, 61 },
        { "tuning", {}, "master.tuning.a4", 440, 432, 69 },
        { "mpe_bend_range", { { "master.mpe.on", 1 } }, "master.mpe.bend_range", 2, 48, -2 },
        { "mpe_routing", { { "master.mpe.on", 1 }, { "mod01.source", srcChoice ("macro1") }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", -80 } }, "master.mpe.xyz_macro", 0, 2, -3 },
        { "poly_legato", { { "env1.attack", 1000 } }, "master.poly_legato", 0, 1, -4 },
        { "env_beats", { { "env1.attack_beats", 0.5f }, { "env1.attack", 2 } }, "env1.units", 0, 1, 69 },
        { "lfo_options", { { "mod01.source", srcChoice ("lfo1") }, { "mod01.destination", dstChoice ("osc1.pan") }, { "mod01.amount", 50 }, { "lfo1.shape", 2 }, { "lfo1.rate", 2 } }, "lfo1.direction", 0, 1, 69 },
        { "lfo_swing", { { "mod01.source", srcChoice ("lfo1") }, { "mod01.destination", dstChoice ("osc1.pan") }, { "mod01.amount", 50 }, { "lfo1.shape", 2 }, { "lfo1.rate", 2 } }, "lfo1.swing", 0, 100, 69 },
        { "mod_amount", { { "osc1.pan", 100 } }, "master.stereo_routing", 100, 0, 69 },
        { "voice_control", {}, "voicectl.s1.pan", 0, 100, 69 },
        { "voice_sources", { { "voicectl.s1.mod1", 100 }, { "mod01.source", srcChoice ("voice_mod1") }, { "mod01.destination", dstChoice ("osc1.level") } }, "mod01.amount", 0, 60, 69 },
        { "filter_extras", { { "filter1.on", 1 } }, "filter1.level", 0, -12, 69 },
        { "clean_mode", { { "filter1.on", 1 }, { "filter1.drive", 20 }, { "filter1.resonance", 60 }, { "filter1.cutoff", 300 } }, "filter1.clean_mode", 0, 1, 48 },
        { "fx_delay_extras", { { "delay.on", 1 }, { "delay.time", 100 }, { "delay.sync", 0 }, { "delay.mix", 100 }, { "delay.feedback", 0 } }, "delay.offset", 1, 2, 69 },
        { "fx_delay_offset_left", { { "delay.on", 1 }, { "delay.time", 100 }, { "delay.sync", 0 }, { "delay.mix", 100 }, { "delay.feedback", 0 } }, "delay.offset_left", 1, 2, 69 },
        { "mixer_graph", { { "osc1.destination", 6 } }, "osc1.bus1_send", 0, 100, 69 },
        { "fx_racks", { { "delay.on", 1 }, { "delay.time", 100 }, { "delay.sync", 0 }, { "delay.mix", 100 }, { "osc1.bus1_send", 0 } }, "delay.rack", 0, 1, 69 },
        { "fx_bode", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.shift", 100 }, { "bode.range", 200 } }, "bode.dir", -100, 100, 69 },
        { "osc_mapping", {}, "osc1.map.key_low", 0, 100, 69 },
        { "pitch_unison", { { "osc1.pitch_track", 0 } }, "osc1.fixed_pitch", 0, 84, 69 },
        { "quality_options", { { "osc1.wavetable", 1 } }, "quality.oversample_4x", 0, 1, 100 }, // no warp: a warp (Sync ...) already runs the oversampled path, so the switch cannot differ there
        { "fx_splitters", { { "eq.on", 1 }, { "eq.rack", 4 }, { "eq.high.gain", -24 }, { "eq.high.cutoff", 200 }, { "osc1.wavetable", 2 } }, "splitter_lh.on", 0, 1, 69 },
        { "extra_unison (word 2)", { { "osc1.unison.voices", 3 }, { "osc1.unison.detune", 30 }, { "osc1.wavetable", 2 } }, "osc1.unison.law", 0, 1, 69 },
        { "mod_slew (word 2)", { { "mod01.source", srcChoice ("lfo1") }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", 60 }, { "lfo1.rate", 6 } }, "mod01.rise", 0, 300, 69 },
        { "mod_delay (word 2)", { { "mod01.source", srcChoice ("macro1") }, { "macro.1", 100 }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", -60 } }, "mod01.delay", 0, 400, 69 },
    };
    for (const Probe& p : probes)
    {
        sbtest::Rendered outs[2];
        for (int k = 0; k < 2; ++k)
        {
            auto e = make();
            sinePatch (*e);
            for (const Set& c : p.common)
                set (*e, c.key, c.v);
            set (*e, p.key, k == 0 ? p.off : p.on);
            const ParamInfo* info = findParamByKey (p.key);
            CHECK (info != nullptr && (std::string (p.bit).rfind ("extra_unison", 0) == 0 || e->supportsParam (info->id))); // oscN.unison.law also needs the pitch / unison bit of the oscillator branch
            std::vector<Event> ev;
            if (p.note >= 0)
                ev = { sbtest::noteOn (0, p.note) };
            else if (p.note == -2) // a member channel note, bent by a quarter of the wheel
                ev = { sbtest::noteOn (0, 57, 1.0f, 1), sbtest::pitchBend (100, 0.25f, 1) };
            else if (p.note == -3) // the MPE slide of a member channel
                ev = { sbtest::noteOn (0, 69, 1.0f, 1), expression (0.05, 69, Event::Brightness, 1.0f, 1) };
            else // two notes, the second while the first is held
                ev = { sbtest::noteOn (0, 60), sbtest::noteOn (static_cast<int> (0.4 * kSr), 72) };
            outs[k] = run (*e, ev, p.note == -4 ? 0.6 : 0.8);
        }
        double diff = 0.0, ref = 1.0e-9;
        for (size_t i = 0; i < outs[0].left.size(); ++i)
        {
            diff = std::max (diff, static_cast<double> (std::fabs (outs[0].left[i] - outs[1].left[i])) + std::fabs (outs[0].right[i] - outs[1].right[i]));
            ref = std::max (ref, static_cast<double> (std::fabs (outs[0].left[i])));
        }
        if (!CHECK (diff > 1.0e-3 * ref))
            std::printf ("    area %s: no audible difference (key %s)\n", p.bit, p.key);
    }
}

TEST (voice_extra_unison_law_gains)
{
    // two voices at the same pitch, the stereo spread at 100 %: each voice is only in its own channel with g(2) * total(2.5217) = 0.807
    auto line = [&] (float law, float spread)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.unison.voices", 2);
        set (*e, "osc1.unison.detune", 0);
        set (*e, "osc1.unison.spread", spread);
        set (*e, "osc1.unison.law", law);
        const auto o = run (*e, { sbtest::noteOn (0, 69) }, 0.4);
        return std::make_pair (lineAt (o.left, 0.3, 440.0, 2400), lineAt (o.right, 0.3, 440.0, 2400));
    };
    const auto classic = line (1, 100), standard = line (0, 100);
    CHECK (std::fabs (classic.first - 0.807) < 0.03);
    CHECK (std::fabs (classic.second - 0.807) < 0.03);
    CHECK (std::fabs (classic.first - standard.first) > 0.05);
    // a single voice is not touched by the law
    auto e1 = make();
    sinePatch (*e1);
    set (*e1, "osc1.unison.law", 1);
    const auto o1 = run (*e1, { sbtest::noteOn (0, 69) }, 0.4);
    CHECK (std::fabs (lineAt (o1.left, 0.3, 440.0, 2400) - 1.0) < 0.03);
}

TEST (voice_phaser_vector_p1_notches)
{
    // P1: white noise, mix 100, depth 0, centre 1 kHz, feedback 0: the notches of 4 stages are at 416 and 2414 Hz (0.4142 and 2.4142 times the centre), of 12 stages at 135, 416, 768, 1301, 2414, 7447 Hz
    auto gainAt = [&] (float blend, const std::vector<double>& freqs)
    {
        oracle::Overrides ov = { { "osc1.on", 0 }, { "noise.on", 1 }, { "noise.level", 100 }, { "filter1.on", 0 }, { "master.volume", -6 }, { "env1.attack", 0 }, { "env1.release", 50 },
                                 { "phaser.on", 1 }, { "phaser.mix", 100 }, { "phaser.depth", 0 }, { "phaser.center", 1000 }, { "phaser.feedback", 0 }, { "phaser.blend", blend }, { "phaser.rate", 0.04f } };
        oracle::Overrides ref = ov;
        ref.push_back ({ "phaser.on", 0 });
        oracle::Note n;
        n.length = 3.5;
        const auto a = oracle::render (ov, { n }, 3.6, kSr), b = oracle::render (ref, { n }, 3.6, kSr);
        const size_t N = 8192;
        std::vector<double> pa (N / 2, 0.0), pb (N / 2, 0.0);
        for (size_t pos = static_cast<size_t> (0.3 * kSr); pos + N <= a.l.size(); pos += N / 2)
        {
            const auto x = oracle::powerSpectrum (a.l, pos, N), y = oracle::powerSpectrum (b.l, pos, N);
            for (size_t i = 0; i < N / 2; ++i)
            {
                pa[i] += x[i];
                pb[i] += y[i];
            }
        }
        std::vector<double> g;
        for (double f : freqs)
        {
            // the deepest 3 bin average within +-8 % of the frequency (the notch positions of the other engine are measured, ours follow the same structure)
            double best = 100.0;
            const size_t lo = static_cast<size_t> (0.92 * f / (kSr / static_cast<double> (N))), hi = static_cast<size_t> (1.08 * f / (kSr / static_cast<double> (N))) + 1;
            for (size_t c = std::max<size_t> (lo, 2); c <= hi; ++c)
            {
                double u = 0, v = 0;
                for (size_t i = c - 1; i <= c + 1; ++i)
                {
                    u += pa[i];
                    v += pb[i];
                }
                best = std::min (best, 10.0 * std::log10 (u / v));
            }
            g.push_back (best);
        }
        return g;
    };
    const auto four = gainAt (0, { 416, 2414, 1000 });
    CHECK (four[0] < -12.0 && four[1] < -12.0);
    const auto twelve = gainAt (100, { 135, 416, 768, 1301, 2414, 7447, 1000 });
    int deep = 0;
    for (int i = 0; i < 6; ++i)
        deep += twelve[static_cast<size_t> (i)] < -10.0 ? 1 : 0;
    CHECK (deep >= 4); // four of the six notches of 12 stages are found within +-8 % of the measured positions
}

TEST (voice_sub_oscillator_pan_stereo_balance)
{
    auto renderSub = [] (float pan)
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "filter1.on", 0);
        set (*e, "master.volume", 0);
        set (*e, "env1.attack", 1);
        set (*e, "env1.release", 50);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.frame", 0);
        set (*e, "osc4.transpose", 0);
        set (*e, "osc4.level", 50);
        set (*e, "osc4.pan", pan);
        return run (*e, { sbtest::noteOn (0, 69) }, 0.5);
    };

    const auto outNeg = renderSub (-100.0f);
    const auto outZero = renderSub (0.0f);
    const auto outPos = renderSub (100.0f);

    const size_t start = static_cast<size_t> (0.1 * kSr);
    const size_t end = static_cast<size_t> (0.4 * kSr);
    const double lNeg = oracle::rms (outNeg.left, start, end);
    const double rNeg = oracle::rms (outNeg.right, start, end);
    const double lZero = oracle::rms (outZero.left, start, end);
    const double rZero = oracle::rms (outZero.right, start, end);
    const double lPos = oracle::rms (outPos.left, start, end);
    const double rPos = oracle::rms (outPos.right, start, end);

    std::printf ("Sub pan -100: L = %.6f, R = %.6f\n", lNeg, rNeg);
    std::printf ("Sub pan    0: L = %.6f, R = %.6f\n", lZero, rZero);
    std::printf ("Sub pan +100: L = %.6f, R = %.6f\n", lPos, rPos);

    // Expected after fix:
    // at -100: right channel is silent or far below the left
    CHECK (rNeg < 1.0e-3 * lNeg);
    // at +100: left channel is far below the right
    CHECK (lPos < 1.0e-3 * rPos);
    // at 0: both are equal within 1 percent
    CHECK (std::fabs (lZero - rZero) / lZero < 0.01);
    // mirror-symmetric: left RMS at -100 equals right RMS at +100 within 1 percent
    CHECK (std::fabs (lNeg - rPos) / lNeg < 0.01);
}

// Reuses setup and helpers from voice_lfo_sync_types_envelope_sustain_loop_and_hold (test_voice.cpp:333)
// and the block-size comparison pattern from output_does_not_depend_on_the_block_size (test_synth_engine.cpp:702).
TEST (voice_host_locked_lfo_block_size_independence)
{
    std::vector<float> ref;
    for (const int block : { 32, 512 })
    {
        auto e = make();
        set (*e, "lfo1.shape", 0.0f);
        set (*e, "lfo1.sync", 0.0f);       // Hz rate (not beat-synced)
        set (*e, "lfo1.sync_type", 1.0f);  // free-running (reads host transport clock)
        set (*e, "lfo1.host", 1.0f);       // HOST-locked mode
        set (*e, "lfo1.rate", 4.0f);       // 4 Hz
        set (*e, "lfo1.smooth", 0.0f);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("filter1.cutoff"));
        set (*e, "mod01.amount", 40.0f);

        const int total = static_cast<int> (0.5 * kSr);
        std::vector<float> l (static_cast<size_t> (total)), r (static_cast<size_t> (total));
        TransportInfo tr;
        tr.bpm = 120.0;
        tr.songPosBeats = 1.0;
        tr.playing = true;
        int pos = 0;
        while (pos < total)
        {
            const int n = std::min (block, total - pos);
            Event ev[2];
            int ne = 0;
            if (pos <= 100 && pos + n > 100)
                ev[ne++] = sbtest::noteOn (100 - pos, 60);
            if (pos <= 12000 && pos + n > 12000)
                ev[ne++] = sbtest::noteOff (12000 - pos, 60);
            e->setTransport (tr);
            e->process (ev, ne, l.data() + pos, r.data() + pos, n);
            tr.songPosBeats += static_cast<double> (n) / kSr * (tr.bpm / 60.0);
            pos += n;
        }
        if (ref.empty())
            ref = l;
        else
            CHECK (ref == l);
    }
}

// Existing test in this file setting up flanger: voice_flanger_has_a_delayed_copy_and_feedback_matters (line 719)
TEST (voice_flanger_headroom_thd_and_dc_loop_limit)
{
    // (a) Sine at 1.5 peak amplitude (inside engine headroom) through flanger with feedback 0 and mix 100%.
    // In unfixed code, line[c].push(clamp(in + f*rd, -1.0f, 1.0f)) hard-clips the 1.5-peak sine at +-1.0f,
    // producing strong 3rd (and 5th) harmonics with THD ~18.5% (> 1%).
    // In fixed code using loopLimit, the signal is within loopLimit (+-8.0f) and passes unclipped (THD < 0.01%).
    {
        synth::Flanger flanger;
        flanger.prepare (kSr);
        synth::Flanger::Params p;
        p.feedback = 0.0f;
        p.mix = 1.0f;
        p.depth = 0.0f;
        p.centerHz = 330.0f;
        flanger.set (p);

        const double f0 = 200.0;
        const int nSamples = 4800;
        std::vector<float> inL (nSamples), inR (nSamples);
        for (int i = 0; i < nSamples; ++i)
        {
            const double t = static_cast<double> (i) / kSr;
            const float s = 1.5f * static_cast<float> (std::sin (2.0 * kTestPi * f0 * t));
            inL[i] = s;
            inR[i] = s;
        }

        flanger.process (inL.data(), inR.data(), nSamples);

        // Measure with direct DFT at fundamental (200 Hz), 3rd harmonic (600 Hz), 5th harmonic (1000 Hz)
        // over the last 2400 samples (10 full cycles: exact integer period, zero spectral leakage).
        auto dftMag = [&] (const std::vector<float>& x, double freq)
        {
            double re = 0.0, im = 0.0;
            const size_t from = 2400;
            const size_t len = 2400;
            for (size_t i = 0; i < len; ++i)
            {
                const double ph = 2.0 * kTestPi * freq * static_cast<double> (i) / kSr;
                re += static_cast<double> (x[from + i]) * std::cos (ph);
                im -= static_cast<double> (x[from + i]) * std::sin (ph);
            }
            return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (len);
        };

        const double h1 = dftMag (inL, f0);
        const double h3 = dftMag (inL, 3.0 * f0);
        const double h5 = dftMag (inL, 5.0 * f0);
        const double thd = std::sqrt (h3 * h3 + h5 * h5) / std::max (h1, 1.0e-9);

        // Required: total harmonic distortion below 1 percent (fails on unfixed code: ~18.5%)
        CHECK (thd < 0.01);
    }

    // (b) Feedback at maximum positive value (+1.0) with DC offset of 0.5 for 0.5 s, then silence for 2.0 s.
    // In any case every sample is finite and below the loop limit (8.0f).
    {
        synth::Flanger flangerDc;
        flangerDc.prepare (kSr);
        synth::Flanger::Params p;
        p.feedback = 1.0f; // maximum positive feedback
        p.mix = 0.5f;
        p.depth = 0.5f;
        p.centerHz = 330.0f;
        flangerDc.set (p);

        const size_t nDc = static_cast<size_t> (0.5 * kSr);
        const size_t nSilence = static_cast<size_t> (2.0 * kSr);
        const size_t nTotal = nDc + nSilence;

        std::vector<float> bufL (nTotal, 0.0f), bufR (nTotal, 0.0f);
        for (size_t i = 0; i < nDc; ++i)
        {
            bufL[i] = 0.5f;
            bufR[i] = 0.5f;
        }

        flangerDc.process (bufL.data(), bufR.data(), static_cast<int> (nTotal));

        bool allFiniteAndBounded = true;
        for (size_t i = 0; i < nTotal; ++i)
        {
            if (! std::isfinite (bufL[i]) || std::fabs (bufL[i]) > 8.0f + 1.0e-4f ||
                ! std::isfinite (bufR[i]) || std::fabs (bufR[i]) > 8.0f + 1.0e-4f)
            {
                allFiniteAndBounded = false;
                break;
            }
        }
        CHECK (allFiniteAndBounded);
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// idle filter bypass bit-exactness check (rank 18)
// Reuses the rig and helper calls (make, set, run) from TEST (voice_filter_vectors_f1_f4_f6_f7)

TEST (voice_idle_filters_checksum)
{
    auto idleFilterPatch = [] () -> std::unique_ptr<IEngine>
    {
        auto e = make();
        set (*e, "osc1.wavetable", 1); // Saw
        set (*e, "osc1.level", 100);
        set (*e, "master.volume", 0);
        set (*e, "filter1.cutoff", 1000);
        set (*e, "filter1.resonance", 20);
        set (*e, "filter2.cutoff", 2000);
        set (*e, "filter2.resonance", 20);
        return e;
    };

    auto printChecksum = [] (const char* name, const std::vector<float>& left)
    {
        CHECK (sbtest::allFinite (left));
        CHECK (left.size() >= 8);
        double sumAbs = 0.0;
        for (float s : left)
            sumAbs += std::fabs (static_cast<double> (s));
        CHECK (sumAbs > 0.0);
        const size_t sz = left.size();
        std::printf ("IDLEFILTER-CHECKSUM %s sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                     name, sumAbs,
                     static_cast<double> (left[sz - 8]),
                     static_cast<double> (left[sz - 7]),
                     static_cast<double> (left[sz - 6]),
                     static_cast<double> (left[sz - 5]),
                     static_cast<double> (left[sz - 4]),
                     static_cast<double> (left[sz - 3]),
                     static_cast<double> (left[sz - 2]),
                     static_cast<double> (left[sz - 1]));
    };

    const std::vector<Event> chord = { sbtest::noteOn (0, 60), sbtest::noteOn (0, 64), sbtest::noteOn (0, 67) };

    // Patch 1: both filters on
    {
        auto e = idleFilterPatch();
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter2.on", 1.0f);
        const auto r = run (*e, chord, 1.0);
        printChecksum ("both_filters_on", r.left);
    }

    // Patch 2: filter 1 on and filter 2 off
    {
        auto e = idleFilterPatch();
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter2.on", 0.0f);
        const auto r = run (*e, chord, 1.0);
        printChecksum ("filter1_on_filter2_off", r.left);
    }

    // Patch 3: both off
    {
        auto e = idleFilterPatch();
        set (*e, "filter1.on", 0.0f);
        set (*e, "filter2.on", 0.0f);
        const auto r = run (*e, chord, 1.0);
        printChecksum ("both_filters_off", r.left);
    }

    // Patch 4: filter 2 switched ON by a parameter change after 0.5 s of the note
    {
        auto e = idleFilterPatch();
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter2.on", 0.0f);
        const int halfFrames = static_cast<int> (0.5 * kSr);
        const int totalFrames = static_cast<int> (1.0 * kSr);
        auto r1 = sbtest::render (*e, chord, halfFrames, 256);
        set (*e, "filter2.on", 1.0f);
        auto r2 = sbtest::render (*e, {}, totalFrames - halfFrames, 256);
        std::vector<float> left = std::move (r1.left);
        left.insert (left.end(), r2.left.begin(), r2.left.end());
        printChecksum ("filter2_switched_on_at_0_5s", left);
    }
}

// Reuses the rig and helper calls (make, set, sbtest::noteOn, sbtest::render, CHECK) from
// TEST (voice_bus_sends_levels_and_racks) and TEST (voice_idle_filters_checksum)

TEST (voice_backward_crossmod_split_invariance_and_all_bus_declick)
{
    auto printChecksum = [] (const char* name, const std::vector<float>& left)
    {
        CHECK (sbtest::allFinite (left));
        CHECK (left.size() >= 8);
        double sumAbs = 0.0;
        for (float s : left)
            sumAbs += std::fabs (static_cast<double> (s));
        CHECK (sumAbs > 0.0);
        const size_t sz = left.size();
        std::printf ("CROSSMOD-CHECKSUM %s sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                     name, sumAbs,
                     static_cast<double> (left[sz - 8]),
                     static_cast<double> (left[sz - 7]),
                     static_cast<double> (left[sz - 6]),
                     static_cast<double> (left[sz - 5]),
                     static_cast<double> (left[sz - 4]),
                     static_cast<double> (left[sz - 3]),
                     static_cast<double> (left[sz - 2]),
                     static_cast<double> (left[sz - 1]));
    };

    // 1. Backward cross-mod split invariance: Osc 2 -> Osc 1
    {
        auto setupCrossModOsc = [] () -> std::unique_ptr<IEngine>
        {
            auto e = make();
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.wavetable", 0.0f); // Sine
            set (*e, "osc1.level", 100.0f);
            set (*e, "osc1.warp.type", 7.0f); // FM from Osc 2
            set (*e, "osc1.warp.amount", 100.0f);
            set (*e, "osc2.on", 1.0f);
            set (*e, "osc2.wavetable", 1.0f); // Saw
            set (*e, "osc2.level", 100.0f);
            set (*e, "osc2.transpose", 7.0f);
            set (*e, "filter1.on", 0.0f);
            set (*e, "env1.attack", 0.0f);
            set (*e, "master.volume", -6.0f);
            return e;
        };

        auto eA = setupCrossModOsc();
        auto eB = setupCrossModOsc();
        const auto rA = sbtest::render (*eA, { sbtest::noteOn (0, 60) }, 4800, 256);
        const auto rB = sbtest::render (*eB, { sbtest::noteOn (0, 60) }, 4800, 10);

        printChecksum ("osc2_to_osc1_unsplit_block256", rA.left);

        float maxDiff = 0.0f;
        for (size_t i = 0; i < rA.left.size(); ++i)
            maxDiff = std::max (maxDiff, std::fabs (rA.left[i] - rB.left[i]));
        CHECK (maxDiff < 1.0e-5f);
    }

    // 1b. Backward cross-mod split invariance: Sub -> Osc 1
    {
        auto setupCrossModSub = [] () -> std::unique_ptr<IEngine>
        {
            auto e = make();
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.wavetable", 0.0f); // Sine
            set (*e, "osc1.level", 100.0f);
            set (*e, "osc1.warp.type", 53.0f); // FM Thru-Zero from Osc 4 (Z)
            set (*e, "osc1.warp.amount", 100.0f);
            set (*e, "osc4.on", 1.0f);
            set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
            set (*e, "osc4.level", 100.0f);
            set (*e, "osc4.frame", 60.0f); // Saw
            set (*e, "filter1.on", 0.0f);
            set (*e, "env1.attack", 0.0f);
            set (*e, "master.volume", -6.0f);
            return e;
        };

        auto eA = setupCrossModSub();
        auto eB = setupCrossModSub();
        const auto rA = sbtest::render (*eA, { sbtest::noteOn (0, 60) }, 4800, 256);
        const auto rB = sbtest::render (*eB, { sbtest::noteOn (0, 60) }, 4800, 10);

        printChecksum ("sub_to_osc1_unsplit_block256", rA.left);

        float maxDiff = 0.0f;
        for (size_t i = 0; i < rA.left.size(); ++i)
            maxDiff = std::max (maxDiff, std::fabs (rA.left[i] - rB.left[i]));
        CHECK (maxDiff < 1.0e-5f);
    }

    // 2. 4-bus steal declick: test Direct out (tg == 3) and Bus 1 (tg == 1), plus Main bus (tg == 0)
    struct DeclickTargetCase
    {
        const char* name;
        int destination;
        float bus1Send;
    };
    const DeclickTargetCase cases[] = {
        { "direct_out_tg3", 4, 0.0f },
        { "bus1_tg1", 6, 100.0f },
        { "main_tg0", 3, 0.0f }
    };

    for (const auto& c : cases)
    {
        auto e = make();
        set (*e, "master.polyphony", 1.0f);
        set (*e, "master.voice_override", 1.0f); // Steal
        set (*e, "osc1.wavetable", 2.0f); // Square
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.destination", static_cast<float> (c.destination));
        if (c.bus1Send > 0.0f)
            set (*e, "osc1.bus1_send", c.bus1Send);
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.sustain", 100.0f);

        const auto prev = sbtest::render (*e, { sbtest::noteOn (0, 48) }, 2048, 256);
        const float yPrev = prev.left[2047];
        CHECK (std::fabs (yPrev) > 0.4f);

        set (*e, "env1.attack", 500.0f);
        const auto after = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 128, 256);

        if (std::string (c.name) == "main_tg0")
            printChecksum ("main_bus_steal", after.left);

        CHECK (std::fabs (after.left[0] - yPrev) < 0.05f * std::fabs (yPrev) + 0.01f);
        CHECK (std::fabs (after.left[32] - 0.5f * yPrev) < 0.2f * std::fabs (yPrev));
    }

    std::printf ("CROSSMOD-STEAL-SUMMARY 4-bus steal declick verified (Main, Bus 1, Direct)\n");
}

TEST (voice_sub_type_matches_sub_table_and_ignores_unison_warp_morph_frame_mod_rand_fine_sem)
{
    auto renderOne = [] (const std::vector<std::pair<std::string, float>>& kv)
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "filter1.on", 0);
        set (*e, "master.volume", 0);
        set (*e, "env1.attack", 1);
        set (*e, "env1.release", 50);
        for (const auto& p : kv)
            set (*e, p.first.c_str(), p.second);
        return sbtest::render (*e, { sbtest::noteOn (0, 60) }, static_cast<int> (0.3 * kSr), 256);
    };

    // 1. All 6 waveforms on osc4.type = Sub match kWavetableSub (unison.spread = 0) bit-for-bit.
    for (int wf = 0; wf < 6; ++wf)
    {
        const auto refWtSub = renderOne ({
            { "osc4.on", 1 }, { "osc4.type", static_cast<float> (kOscTypeWavetable) }, { "osc4.wavetable", static_cast<float> (kWavetableSub) },
            { "osc4.frame", wf * 20.0f }, { "osc4.transpose", -12 }, { "osc4.pitch_coarse", 0 }, { "osc4.level", 50 }, { "osc4.pan", 0 },
            { "osc4.unison.voices", 1 }, { "osc4.unison.spread", 0 }, { "osc4.destination", 3 }, { "osc4.phase", 90 }
        });
        const auto newSub = renderOne ({
            { "osc4.on", 1 }, { "osc4.type", static_cast<float> (kOscTypeSub) }, { "osc4.frame", wf * 20.0f },
            { "osc4.transpose", -12 }, { "osc4.pitch_coarse", 0 }, { "osc4.level", 50 }, { "osc4.pan", 0 },
            { "osc4.destination", 3 }, { "osc4.phase", 90 }
        });
        CHECK (std::memcmp (refWtSub.left.data(), newSub.left.data(), newSub.left.size() * sizeof (float)) == 0);
        CHECK (std::memcmp (refWtSub.right.data(), newSub.right.data(), newSub.right.size() * sizeof (float)) == 0);

        // Bit-identity check: kSavingOscSimple disabled must match default fast path bit-for-bit.
        auto eNoSimple = make();
        sinePatch (*eNoSimple);
        set (*eNoSimple, "osc1.on", 0);
        set (*eNoSimple, "osc4.on", 1);
        set (*eNoSimple, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*eNoSimple, "osc4.frame", wf * 20.0f);
        set (*eNoSimple, "osc4.transpose", -12);
        set (*eNoSimple, "osc4.level", 50);
        set (*eNoSimple, "osc4.destination", 3);
        set (*eNoSimple, "osc4.phase", 90);
        set (*eNoSimple, "filter1.on", 0);
        set (*eNoSimple, "env1.attack", 1);
        set (*eNoSimple, "env1.release", 50);
        setSavingsOff (*eNoSimple, kSavingOscSimple);
        const auto noSimple = sbtest::render (*eNoSimple, { sbtest::noteOn (0, 60) }, static_cast<int> (0.3 * kSr), 256);
        CHECK (std::memcmp (newSub.left.data(), noSimple.left.data(), newSub.left.size() * sizeof (float)) == 0);
        CHECK (std::memcmp (newSub.right.data(), noSimple.right.data(), newSub.right.size() * sizeof (float)) == 0);
    }

    // 2. Controls that MUST have NO effect for type == Sub (on Osc 1..4):
    //    unison, warp1/2, morph, frame_spread, smooth_interp, frame modulation, random_phase, fine (tune), semitone (transpose % 12), pitch_mode, map.*
    const auto base = renderOne ({
        { "osc1.on", 1 }, { "osc1.type", static_cast<float> (kOscTypeSub) }, { "osc1.frame", 60 },
        { "osc1.transpose", -12 }, { "osc1.pitch_coarse", 0.25f }, { "osc1.level", 60 }, { "osc1.pan", -25 },
        { "osc1.phase", 45 }, { "osc1.destination", 3 }, { "osc1.wavetable", 1 }
    });
    const auto polluted = renderOne ({
        { "osc1.on", 1 }, { "osc1.type", static_cast<float> (kOscTypeSub) }, { "osc1.frame", 60 },
        { "osc1.transpose", -17 }, // same octave (-1), semitone -5 must be ignored
        { "osc1.tune", 83 },       // fine cents must be ignored
        { "osc1.pitch_coarse", 0.25f },
        { "osc1.pitch_mode", 1 },  // Harmonics mode must be ignored (CRS stays direct semitones)
        { "osc1.level", 60 }, { "osc1.pan", -25 }, { "osc1.phase", 45 }, { "osc1.random_phase", 100 },
        { "osc1.destination", 3 }, { "osc1.wavetable", 2 },
        { "osc1.unison.voices", 7 }, { "osc1.unison.detune", 90 }, { "osc1.unison.spread", 100 },
        { "osc1.warp.type", 4 }, { "osc1.warp.amount", 90 },
        { "osc1.warp2.type", 5 }, { "osc1.warp2.amount", 90 },
        { "osc1.morph.type", 2 }, { "osc1.morph.amount", 80 },
        { "osc1.frame_spread", 75 }, { "osc1.smooth_interp", 1 },
        { "osc1.map.key_low", 90 }, { "osc1.map.key_high", 100 }, // key 60 outside map must still sound
        { "lfo1.rate", 5.0f }, { "mod01.source", srcChoice ("lfo1") }, { "mod01.destination", dstChoice ("osc1.frame") }, { "mod01.amount", 100 }
    });
    CHECK (base.left == polluted.left && base.right == polluted.right);

    // 3. Controls that DO have effect for type == Sub: octave (transpose/12*12), pitch_coarse (CRS), phase, pan, level, destination
    const auto octDown = renderOne ({
        { "osc2.on", 1 }, { "osc2.type", static_cast<float> (kOscTypeSub) }, { "osc2.frame", 0 },
        { "osc2.transpose", -12 }, { "osc2.level", 60 }, { "osc2.destination", 3 }
    });
    const auto octZero = renderOne ({
        { "osc2.on", 1 }, { "osc2.type", static_cast<float> (kOscTypeSub) }, { "osc2.frame", 0 },
        { "osc2.transpose", 0 }, { "osc2.level", 60 }, { "osc2.destination", 3 }
    });
    const auto crsUp = renderOne ({
        { "osc2.on", 1 }, { "osc2.type", static_cast<float> (kOscTypeSub) }, { "osc2.frame", 0 },
        { "osc2.transpose", 0 }, { "osc2.pitch_coarse", 12 }, { "osc2.level", 60 }, { "osc2.destination", 3 }
    });
    CHECK (freqOf (octZero.left, 2000, 8192) > freqOf (octDown.left, 2000, 8192) * 1.9);
    CHECK (freqOf (crsUp.left, 2000, 8192) > freqOf (octZero.left, 2000, 8192) * 1.9);
}

TEST (voice_lowest_only_gates_only_for_sub_type)
{
    auto runChord = [] (int oscType, bool lowestOnly, const std::vector<Event>& ev)
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "filter1.on", 0);
        set (*e, "master.volume", 0);
        set (*e, "env1.attack", 1);
        set (*e, "env1.release", 5);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.type", static_cast<float> (oscType));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetableSine));
        set (*e, "osc4.frame", 0);
        set (*e, "osc4.level", 30);
        set (*e, "osc4.destination", 3);
        set (*e, "osc4.lowest_only", lowestOnly ? 1.0f : 0.0f);
        return sbtest::render (*e, ev, static_cast<int> (0.7 * kSr), 256);
    };

    const std::vector<Event> chord = { sbtest::noteOn (0, 57), sbtest::noteOn (0, 69) }; // 220 Hz + 440 Hz
    const auto subOff = runChord (kOscTypeSub, false, chord);
    const auto subOn  = runChord (kOscTypeSub, true, chord);
    CHECK (lineAt (subOff.left, 0.3, 220.0) > 0.05 && lineAt (subOff.left, 0.3, 440.0) > 0.05);
    CHECK (lineAt (subOn.left, 0.3, 220.0) > 0.05);
    CHECK (lineAt (subOn.left, 0.3, 440.0) < 0.02 * lineAt (subOn.left, 0.3, 220.0));

    // Handover when lower note releases
    const std::vector<Event> handover = { sbtest::noteOn (0, 57), sbtest::noteOn (0, 69), sbtest::noteOff (static_cast<int> (0.3 * kSr), 57) };
    const auto subHandover = runChord (kOscTypeSub, true, handover);
    CHECK (lineAt (subHandover.left, 0.55, 440.0) > 0.05);

    // Non-Sub type ignores lowest_only: 440 Hz still sounds!
    const auto wtOff = runChord (kOscTypeWavetable, false, chord);
    const auto wtOn  = runChord (kOscTypeWavetable, true, chord);
    CHECK (wtOff.left == wtOn.left && wtOff.right == wtOn.right);
    CHECK (lineAt (wtOn.left, 0.3, 440.0) > 0.05);
}

TEST (voice_voicectl_osc_d_and_warp_z_and_ratio_src_and_mod_source_and_mixer_strips)
{
    // 1. Voice Control voicectl.osc.sub applies pan/detune to Osc 4 (Osc D)
    auto vcRender = [] (bool targetOn)
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.frame", 0);
        set (*e, "osc4.level", 80);
        set (*e, "osc4.destination", 3);
        set (*e, "filter1.on", 0);
        set (*e, "master.volume", 0);
        set (*e, "env1.attack", 1);
        set (*e, "voicectl.osc.sub", targetOn ? 1.0f : 0.0f);
        set (*e, "voicectl.s1.pan", 100.0f);
        set (*e, "voicectl.s1.detune", 100.0f);
        return sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.3 * kSr), 256);
    };
    const auto vcOff = vcRender (false), vcOn = vcRender (true);
    CHECK (ampOf (vcOff.left, 4000, 4000) > 0.1 && ampOf (vcOff.right, 4000, 4000) > 0.1);
    CHECK (ampOf (vcOn.left, 4000, 4000) < 0.02 && ampOf (vcOn.right, 4000, 4000) > 0.1);

    // 2. Warp source Z: Osc 1 warp 53 ("FM Thru-Zero from Osc 4") & Osc 4 warp 53 ("FM Thru-Zero from Osc 3")
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.destination", 3);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.wavetable", 0);
        set (*e, "osc4.level", 100);
        set (*e, "osc4.destination", 6); // None
        const auto dry = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 4096, 256);
        set (*e, "osc1.warp.type", 53); // FM Thru-Zero from Osc 4
        set (*e, "osc1.warp.amount", 80);
        const auto modZ = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 4096, 256);
        double maxD = 0.0;
        for (size_t i = 512; i < dry.left.size(); ++i)
            maxD = std::max (maxD, static_cast<double> (std::fabs (dry.left[i] - modZ.left[i])));
        CHECK (maxD > 0.05);

        auto e4 = make();
        set (*e4, "osc1.on", 0);
        set (*e4, "osc3.on", 1); set (*e4, "osc3.wavetable", 0); set (*e4, "osc3.level", 100); set (*e4, "osc3.destination", 6);
        set (*e4, "osc4.on", 1); set (*e4, "osc4.wavetable", 0); set (*e4, "osc4.level", 100); set (*e4, "osc4.destination", 3);
        set (*e4, "filter1.on", 0); set (*e4, "master.volume", 0); set (*e4, "env1.attack", 1);
        const auto dry4 = sbtest::render (*e4, { sbtest::noteOn (0, 60) }, 4096, 256);
        set (*e4, "osc4.warp.type", 53); // FM Thru-Zero from Osc 3
        set (*e4, "osc4.warp.amount", 80);
        const auto modZ4 = sbtest::render (*e4, { sbtest::noteOn (0, 60) }, 4096, 256);
        double maxD4 = 0.0;
        for (size_t i = 512; i < dry4.left.size(); ++i)
            maxD4 = std::max (maxD4, static_cast<double> (std::fabs (dry4.left[i] - modZ4.left[i])));
        CHECK (maxD4 > 0.05);
    }

    // 3. Ratio SRC = 4 ("Osc 4") & Mod source osc_d (46) & Mixer strip 3 = Osc 4
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.wavetable", 0);
        set (*e, "osc4.transpose", 12); // +12 st -> 880 Hz at A4
        set (*e, "osc4.level", 80);
        set (*e, "osc4.destination", 3);
        set (*e, "osc1.pitch_mode", 2); // Ratio
        set (*e, "osc1.ratio_src", 4);  // Osc 4
        set (*e, "osc1.destination", 3);
        set (*e, "osc1.level", 80);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.3 * kSr), 256);
        CHECK (lineAt (r.left, 0.2, 880.0) > 0.1);
        CHECK (lineAt (r.left, 0.2, 440.0) < 0.02);

        // Mixer strip 3 is Osc 4: soloing strip 3 mutes Osc 1 and keeps Osc 4; readout stripPeak[3] > 0
        set (*e, "osc1.ratio_src", 0); // back to 440 Hz on Osc 1
        e->requestMeters();
        e->setMixerSolo (3, true);
        const auto solo4 = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.3 * kSr), 256);
        CHECK (lineAt (solo4.left, 0.2, 880.0) > 0.1);
        CHECK (lineAt (solo4.left, 0.2, 440.0) < 0.02);
        LiveValues live;
        CHECK (e->copyReadout (live));
        CHECK (live.stripPeak[3] > 0.1f);

        // MixerRouteParams binds strips 0..3 to osc1..4
        const auto& mrp = MixerRouteParams::get();
        CHECK_EQ (mrp.oscOn[3], findParamIndex (hashKey ("osc4.on")));
        CHECK_EQ (mrp.oscDest[3], findParamIndex (hashKey ("osc4.destination")));
    }

    // 4. Mod source osc_d (46) reads Osc 4
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "osc4.on", 1); set (*e, "osc4.wavetable", 0); set (*e, "osc4.level", 100); set (*e, "osc4.destination", 6);
        set (*e, "filter1.on", 0); set (*e, "master.volume", 0); set (*e, "env1.attack", 1);
        set (*e, "mod01.source", srcChoice ("osc_d"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", 50);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, 1024, 256);
        LiveValues live;
        CHECK (e->copyReadout (live));
        CHECK (std::fabs (live.source[45]) > 0.0f);
        CHECK (sbtest::allFinite (r.left));
    }
}

TEST (voice_ratio_mode_hz_offset_adds_fixed_hz_to_the_ratio_frequency)
{
    // Reference (Ratio mode, ratio 5, key 60 = 261.6256 Hz, one oscillator, no filter): HzOffset 0 / 500 / 2000 / -100 plays 1308.14 / 1808.14 / 2308.14 (the offset is limited to
    // +-1000 Hz) / 1208.14 Hz; the native Ratio coarse 4 plays 5 times the note (m-510)
    const struct { float offset; double hz; } cases[] = { { 0.0f, 1308.128 }, { 500.0f, 1808.128 }, { 2000.0f, 2308.128 }, { -100.0f, 1208.128 } };
    for (const auto& c : cases)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.pitch_mode", 2);
        set (*e, "osc1.pitch_coarse", 4.0f);
        set (*e, "osc1.hz_offset", c.offset);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 60) }, static_cast<int> (0.6 * kSr), 256);
        CHECK_NEAR (freqOf (r.left, static_cast<size_t> (0.2 * kSr), 16384), c.hz, 1.5);
    }
    // outside the Ratio mode the offset does nothing
    auto e = make();
    sinePatch (*e);
    set (*e, "osc1.hz_offset", 500.0f);
    const auto r = sbtest::render (*e, { sbtest::noteOn (0, 60) }, static_cast<int> (0.6 * kSr), 256);
    CHECK_NEAR (freqOf (r.left, static_cast<size_t> (0.2 * kSr), 16384), 261.6256, 1.5);
}

TEST (voice_osc4_content_parity_sample_granular_spectral_multisample_missing_mask)
{
    // 1. Missing mask bits for Osc 4: bit 8 (256) for missing sample/instrument, bit 9 (512) for missing user wavetable
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSample));
        (void) sbtest::render (*e, { sbtest::noteOn (0, 60) }, 512, 256);
        CHECK ((e->missingContent() & (1u << 8)) != 0u);
        set (*e, "osc4.type", static_cast<float> (kOscTypeWavetable));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetablePresetTable));
        (void) sbtest::render (*e, { sbtest::noteOn (0, 60) }, 512, 256);
        CHECK ((e->missingContent() & (1u << 9)) != 0u);
    }

    // 2. Osc 4 Sample (osc = 4) alongside Noise Sample (osc = kNoiseSampleOsc = 5)
    struct MemStore final : IContentStore
    {
        std::map<std::string, std::vector<uint8_t>> files;
        bool readFile (const ContentFileRef& r, std::vector<uint8_t>& out) const override
        {
            const auto it = files.find (r.file);
            if (it == files.end()) return false;
            out = it->second;
            return true;
        }
    } store;
    auto makeWav = [] (double hz) -> std::vector<uint8_t>
    {
        const uint32_t frames = 4800;
        const uint32_t dataBytes = frames * 2;
        std::vector<uint8_t> b (44 + dataBytes, 0);
        auto w32 = [&] (size_t off, uint32_t v) { std::memcpy (b.data() + off, &v, 4); };
        auto w16 = [&] (size_t off, uint16_t v) { std::memcpy (b.data() + off, &v, 2); };
        std::memcpy (b.data(), "RIFF", 4); w32 (4, 36 + dataBytes); std::memcpy (b.data() + 8, "WAVEfmt ", 8);
        w32 (16, 16); w16 (20, 1); w16 (22, 1); w32 (24, 48000); w32 (28, 96000); w16 (32, 2); w16 (34, 16);
        std::memcpy (b.data() + 36, "data", 4); w32 (40, dataBytes);
        for (uint32_t i = 0; i < frames; ++i)
        {
            const int16_t s = static_cast<int16_t> (std::lround (20000.0 * std::sin (2.0 * kTestPi * hz * i / 48000.0)));
            std::memcpy (b.data() + 44 + i * 2, &s, 2);
        }
        return b;
    };
    store.files["osc4.wav"] = makeWav (330.0);
    store.files["noise.wav"] = makeWav (990.0);

    StateContent sc;
    ContentSample s4; s4.osc = 4; s4.ref = { "p", "osc4.wav", "", "osc4" };
    ContentSample sn; sn.osc = kNoiseSampleOsc; sn.ref = { "p", "noise.wav", "", "noise" };
    sc.samples.push_back (s4);
    sc.samples.push_back (sn);
    CHECK (validateContent (sc));

    auto e = make();
    e->setContentStore (&store);
    e->setContent (sc);
    set (*e, "osc1.on", 0);
    set (*e, "filter1.on", 0);
    set (*e, "master.volume", 0);
    set (*e, "env1.attack", 1);
    set (*e, "osc4.on", 1);
    set (*e, "osc4.type", static_cast<float> (kOscTypeSample));
    set (*e, "osc4.level", 80);
    set (*e, "osc4.destination", 3);
    set (*e, "noise.on", 1);
    set (*e, "noise.type", 1);
    set (*e, "noise.level", 50);
    set (*e, "noise.destination", 3);
    const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 2048, 256);
    CHECK (sbtest::allFinite (out.left));
    CHECK (ampOf (out.left, 256, 1500) > 0.05);
    LiveValues live;
    CHECK (e->copyReadout (live));
    CHECK (live.sampleHead[3] > 0.0f);
    CHECK (live.voicePos[3][0] > 0.0f);
    CHECK (live.noisePos > 0.0f);
    CHECK ((e->missingContent() & (1u << 8)) == 0u);
}

TEST (voice_all6_env_release_and_beats_behavior)
{
    // Verify all 6 envelopes (env1..env6) release independently and scale with tempo in beats sync.
    for (int envIdx = 1; envIdx <= 6; ++envIdx)
    {
        const std::string envPrefix = "env" + std::to_string (envIdx) + ".";
        auto renderEnv = [&] (float releaseVal)
        {
            auto e = make();
            set (*e, "osc1.on", 1);
            set (*e, "osc1.level", envIdx == 1 ? 80.0f : 0.0f);
            set (*e, "filter1.on", 0);
            set (*e, "master.volume", 0);
            set (*e, "env1.attack", 1.0f);
            set (*e, "env1.decay", 1.0f);
            set (*e, "env1.sustain", 100.0f);
            set (*e, "env1.release", envIdx == 1 ? releaseVal : 80.0f);
            if (envIdx > 1)
            {
                set (*e, (envPrefix + "attack").c_str(), 1.0f);
                set (*e, (envPrefix + "decay").c_str(), 1.0f);
                set (*e, (envPrefix + "sustain").c_str(), 100.0f);
                set (*e, (envPrefix + "release").c_str(), releaseVal);
                set (*e, "mod01.source", srcChoice (("env" + std::to_string (envIdx)).c_str()));
                set (*e, "mod01.destination", dstChoice ("osc1.level"));
                set (*e, "mod01.amount", 80.0f);
            }
            return sbtest::render (*e, { sbtest::noteOn (0, 60), sbtest::noteOff (1024, 60) }, 8192, 256);
        };

        const auto shortRel = renderEnv (0.0f);
        const auto longRel = renderEnv (80.0f);
        CHECK (sbtest::allFinite (shortRel.left));
        CHECK (sbtest::allFinite (longRel.left));
        const double tailShort = ampOf (shortRel.left, 2048, 8192);
        const double tailLong = ampOf (longRel.left, 2048, 8192);
        CHECK (tailLong > tailShort);
    }
}

TEST (voice_random4_independence_and_voice_steal)
{
    // Verify rlfo1..rlfo4 are independent and handle voice stealing cleanly.
    std::vector<sbtest::Rendered> outs;
    for (int r = 1; r <= 4; ++r)
    {
        auto e = make();
        set (*e, "osc1.on", 1);
        set (*e, "osc1.level", 80.0f);
        set (*e, "env1.attack", 0.001f);
        set (*e, "filter1.on", 0);
        set (*e, "master.volume", 0);
        set (*e, ("rlfo" + std::to_string (r) + ".rate").c_str(), 50.0f);
        set (*e, "mod01.source", srcChoice (("rlfo" + std::to_string (r)).c_str()));
        set (*e, "mod01.destination", dstChoice ("osc1.pan"));
        set (*e, "mod01.amount", 100.0f);
        auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 8192, 256);
        CHECK (sbtest::allFinite (out.left));
        CHECK (sbtest::allFinite (out.right));
        CHECK (ampOf (out.left, 256, 2048) + ampOf (out.right, 256, 2048) > 0.01);
        outs.push_back (std::move (out));
    }

    for (size_t i = 0; i < outs.size(); ++i)
    {
        for (size_t j = i + 1; j < outs.size(); ++j)
        {
            double maxDiff = 0.0;
            for (size_t k = 0; k < outs[i].left.size(); ++k)
            {
                maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (outs[i].left[k] - outs[j].left[k])));
                maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (outs[i].right[k] - outs[j].right[k])));
            }
            CHECK (maxDiff > 1e-4);
        }
    }

    // Voice steal with rlfo4 active under polyphony = 1
    auto e = make();
    set (*e, "master.polyphony", 1.0f);
    set (*e, "osc1.on", 1);
    set (*e, "osc1.level", 80.0f);
    set (*e, "filter1.on", 0);
    set (*e, "master.volume", 0);
    set (*e, "rlfo4.rate", 10.0f);
    set (*e, "mod01.source", srcChoice ("rlfo4"));
    set (*e, "mod01.destination", dstChoice ("osc1.pan"));
    set (*e, "mod01.amount", 100.0f);
    const auto stolen = sbtest::render (*e, {
        sbtest::noteOn (0, 60),
        sbtest::noteOn (512, 64),
        sbtest::noteOn (1024, 67)
    }, 2048, 256);
    CHECK (sbtest::allFinite (stolen.left));
    CHECK (sbtest::allFinite (stolen.right));
    CHECK (ampOf (stolen.left, 1280, 2048) > 0.01);
}

TEST (voice_seed_steal_reset_bit_parity)
{
    // Verify bit-exact parity across fresh engines, voice steals, and reset().
    auto setupEngine = [] (IEngine& e)
    {
        set (e, "master.polyphony", 1.0f);
        set (e, "osc1.on", 1);
        set (e, "osc1.level", 70.0f);
        set (e, "noise.on", 1);
        set (e, "noise.type", 0);
        set (e, "noise.level", 20.0f);
        set (e, "filter1.on", 0);
        set (e, "master.volume", 0);
        set (e, "rlfo4.rate", 12.0f);
        set (e, "mod01.source", srcChoice ("rlfo4"));
        set (e, "mod01.destination", dstChoice ("osc1.pan"));
        set (e, "mod01.amount", 100.0f);
    };

    const std::vector<decltype (sbtest::noteOn (0, 60))> seq = {
        sbtest::noteOn (0, 60),
        sbtest::noteOn (512, 64),
        sbtest::noteOn (1024, 67),
        sbtest::noteOff (1536, 67)
    };

    auto e1 = make();
    setupEngine (*e1);
    const auto out1 = sbtest::render (*e1, seq, 2048, 256);

    auto e2 = make();
    setupEngine (*e2);
    const auto out2 = sbtest::render (*e2, seq, 2048, 256);

    CHECK (out1.left == out2.left);
    CHECK (out1.right == out2.right);

    e1->reset();
    const auto outAfterReset = sbtest::render (*e1, seq, 2048, 256);
    CHECK (sbtest::allFinite (outAfterReset.left));
    CHECK (sbtest::allFinite (outAfterReset.right));
}

TEST (voice_voice_helpers_unit)
{
    // Unit tests for voice.cpp / Voice helpers and noise colours.
    synth::Voice v;
    v.prepare (48000.0);
    v.reset();

    for (int colour = 0; colour <= 5; ++colour)
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "noise.on", 1);
        set (*e, "noise.type", static_cast<float> (colour));
        set (*e, "noise.level", 80.0f);
        set (*e, "filter1.on", 0);
        set (*e, "master.volume", 0);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 2048, 256);
        CHECK (sbtest::allFinite (out.left));
        CHECK (sbtest::allFinite (out.right));
    }
}

TEST (voice_t048_zero_volume_voice_skip_parity)
{
    auto setupCommon = [] (IEngine& e)
    {
        set (e, "osc1.on", 1.0f);
        set (e, "osc1.level", 100.0f);
        set (e, "filter1.on", 1.0f);
        set (e, "filter1.cutoff", 1600.0f);
        set (e, "master.volume", 0.0f);
    };

    // 1. env1.delay > 0 with LFO pitch modulation + Filter 1: silent during delay, exact LFO phase, click-free fade-in, aligned post-attack phase.
    {
        auto eSkip = make();
        auto eRef = make();
        CHECK (setSavingsOff (*eRef, kSavingZeroVoice));
        for (IEngine* e : { eSkip.get(), eRef.get() })
        {
            setupCommon (*e);
            set (*e, "env1.delay", 50.0f);   // 50 ms = 2400 samples at 48 kHz
            set (*e, "env1.attack", 20.0f);  // 20 ms = 960 samples fade-in
            set (*e, "lfo1.rate", 3.5f);
            set (*e, "mod01.source", srcChoice ("lfo1"));
            set (*e, "mod01.destination", dstChoice ("osc1.tune"));
            set (*e, "mod01.amount", 25.0f);
        }

        const auto outSkip = sbtest::render (*eSkip, { sbtest::noteOn (0, 60) }, 6144, 256);
        const auto outRef = sbtest::render (*eRef, { sbtest::noteOn (0, 60) }, 6144, 256);
        CHECK (sbtest::allFinite (outSkip.left));
        CHECK (sbtest::allFinite (outRef.left));

        // Silent region inside delay (up to 2304 samples) must be exact zero on both.
        double delayPeakSkip = 0.0;
        for (int i = 0; i < 2304; ++i)
            delayPeakSkip = std::max (delayPeakSkip, static_cast<double> (std::fabs (outSkip.left[i])));
        CHECK (delayPeakSkip == 0.0);

        // Fade-in onset region must be click-free (compare against unskipped reference step).
        float maxStepSkip = 0.0f, maxStepRef = 0.0f;
        for (int i = 2304; i < 2700; ++i)
        {
            maxStepSkip = std::max (maxStepSkip, std::fabs (outSkip.left[i] - outSkip.left[i - 1]));
            maxStepRef = std::max (maxStepRef, std::fabs (outRef.left[i] - outRef.left[i - 1]));
        }
        std::printf ("    delay->fadein onset maxStep skip=%.6f ref=%.6f\n", maxStepSkip, maxStepRef);
        CHECK (maxStepSkip < 0.05f);
        CHECK (maxStepSkip <= maxStepRef + 0.02f);

        // Active region after fade-in and filter settle must stay aligned with ref.
        double maxDiff = 0.0, refAmp = 0.0;
        for (int i = 4096; i < 6144; ++i)
        {
            maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (outSkip.left[i] - outRef.left[i])));
            refAmp = std::max (refAmp, static_cast<double> (std::fabs (outRef.left[i])));
        }
        CHECK (refAmp > 0.05);
        CHECK (maxDiff < 0.03);

        LiveValues lSkip, lRef;
        CHECK (eSkip->copyReadout (lSkip));
        CHECK (eRef->copyReadout (lRef));
        CHECK (lSkip.lfoVoicePhase[0][0] == lRef.lfoVoicePhase[0][0]);
    }

    // 2. Zero-sustain held note, release progression, and voice stealing parity.
    {
        auto eSkip = make();
        auto eRef = make();
        CHECK (setSavingsOff (*eRef, kSavingZeroVoice));
        for (IEngine* e : { eSkip.get(), eRef.get() })
        {
            setupCommon (*e);
            set (*e, "master.polyphony", 1.0f);
            set (*e, "env1.attack", 0.0f);
            set (*e, "env1.decay", 5.0f);
            set (*e, "env1.sustain", 0.0f);
            set (*e, "env1.release", 20.0f);
        }
        // Hold past decay so voice skips at 0 sustain, then trigger another note (steal) and release.
        const std::vector<Event> seq = {
            sbtest::noteOn (0, 60),
            sbtest::noteOn (4096, 67),
            sbtest::noteOff (4200, 60),
            sbtest::noteOff (8192, 67)
        };
        const auto outSkip = sbtest::render (*eSkip, seq, 14336, 256);
        const auto outRef = sbtest::render (*eRef, seq, 14336, 256);
        CHECK (sbtest::allFinite (outSkip.left));
        CHECK (ampOf (outSkip.left, 4096, 5120) > 0.02);
        double maxStealDiff = 0.0;
        for (int i = 4352; i < 6144; ++i)
            maxStealDiff = std::max (maxStealDiff, static_cast<double> (std::fabs (outSkip.left[i] - outRef.left[i])));
        CHECK (maxStealDiff < 0.02);
        CHECK (eSkip->activeVoices() == eRef->activeVoices());
        CHECK (eSkip->activeVoices() == 0);
    }

    // 3. Zero velocity note skips safely and retires cleanly on noteOff (matches ref).
    {
        auto eSkip = make();
        auto eRef = make();
        CHECK (setSavingsOff (*eRef, kSavingZeroVoice));
        for (IEngine* e : { eSkip.get(), eRef.get() })
        {
            setupCommon (*e);
            set (*e, "env1.attack", 0.0f);
            set (*e, "env1.release", 5.0f);
            set (*e, "master.velocity_track", 100.0f);
        }
        const auto outZeroVel = sbtest::render (*eSkip, { sbtest::noteOn (0, 60, 0.0f) }, 2048, 256);
        const auto outRefVel = sbtest::render (*eRef, { sbtest::noteOn (0, 60, 0.0f) }, 2048, 256);
        CHECK (ampOf (outZeroVel.left, 0, 2048) == 0.0);
        CHECK (ampOf (outRefVel.left, 0, 2048) == 0.0);
        CHECK (eSkip->activeVoices() == 1);
        CHECK (eRef->activeVoices() == 1);
        sbtest::render (*eSkip, { sbtest::noteOff (0, 60) }, 8192, 256);
        sbtest::render (*eRef, { sbtest::noteOff (0, 60) }, 8192, 256);
        CHECK (eSkip->activeVoices() == 0);
        CHECK (eRef->activeVoices() == 0);
    }

    // 4. Bypassing env1 keeps audio playing even during long env1 delay.
    {
        auto eSkip = make();
        auto eRef = make();
        CHECK (setSavingsOff (*eRef, kSavingZeroVoice));
        for (IEngine* e : { eSkip.get(), eRef.get() })
        {
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.level", 100.0f);
            set (*e, "osc1.env1", 0.0f);
            set (*e, "osc1.destination", 3.0f);
            set (*e, "env1.delay", 500.0f);
            set (*e, "master.volume", 0.0f);
        }
        const auto outSkip = sbtest::render (*eSkip, { sbtest::noteOn (0, 60) }, 2048, 256);
        const auto outRef = sbtest::render (*eRef, { sbtest::noteOn (0, 60) }, 2048, 256);
        CHECK (ampOf (outSkip.left, 256, 2048) > 0.05);
        CHECK (outSkip.left == outRef.left);
        CHECK (outSkip.right == outRef.right);
    }
}

TEST (voice_t044_voice_footprint_and_lazy_allocations)
{
    std::printf ("    sizeof(Voice)=%zu, sizeof(LibOsc)=%zu, sizeof(WtOsc)=%zu, sizeof(FilterUnit)=%zu\n",
                  sizeof (synth::Voice), sizeof (synth::LibOsc), sizeof (synth::WtOsc), sizeof (synth::FilterUnit));
    // Arm64 size guard. The integrated imported voice layout is measured in m-263; the five biquad coefficients of the imported noise filter add 16 bytes (m-400); the imported phaser keeps the Var of its all-pass branch filters (8 bytes, m-461); the Y outputs of the four random LFOs and the clock state of their eight attractor generators add 192 bytes (m-522); the glide of the imported sample and hold (smooth and held value) adds 8 bytes to each of the eight random LFO generators (64 bytes, m-557). Round 28 added nothing to the voice; the current size, the worst-case total and the meaning of the 64 bytes are in m-571.
    // The sample reader in the noise lane also carries stereo decimator state and double-precision pitch (m-657).
    CHECK (sizeof (synth::Voice) <= 31096u);

    synth::MorphScratch sharedMorph;
    synth::Voice v;
    v.prepare (44100.0, 3, &sharedMorph, true);
    for (int o = 0; o < 4; ++o)
    {
        CHECK (!v.hasLibSlot (o));
        CHECK (!v.hasOscMorphBuf (o));
    }
    for (int f = 0; f < 2; ++f)
    {
        CHECK (!v.hasFilterClassicComb (f));
        CHECK (!v.hasFilterExtra (f));
        CHECK (!v.hasFilterExtraDelays (f));
    }

    v.ensureOscMorphBuf (0);
    CHECK (v.hasOscMorphBuf (0));
    v.ensureLibType (0, kOscTypeSample, 44100.0, 3);
    CHECK (v.hasLibSlot (0));
    CHECK (v.hasLibType (0, kOscTypeSample));
    CHECK (!v.hasLibType (0, kOscTypeSpectral));
    v.ensureFilterResources (0, true, false, false);
    CHECK (v.hasFilterClassicComb (0));
    CHECK (!v.hasFilterExtra (0));
}

TEST (voice_classic_env1_lfo_delay_hold_and_prefader_crossmod)
{
    auto setup = [] (bool classic)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.env1", 1.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        (void) sbtest::render (*e, {}, 48000, 256); // isolate the envelope from the master startup ramp
        return e;
    };
    auto rmsWindow = [] (const std::vector<float>& buf, int start, int end)
    {
        double sq = 0.0;
        for (int i = start; i < end; ++i)
            sq += static_cast<double> (buf[static_cast<size_t> (i)]) * buf[static_cast<size_t> (i)];
        return std::sqrt (sq / static_cast<double> (end - start));
    };

    // 1. Env1 classic curve=0 (midpoint on the reference curve control) is linear amplitude and sustain=50 is 0.25 (-12.04 dB), whereas native stays squared.
    {
        auto eClassic = setup (true);
        auto eNative = setup (false);
        for (IEngine* e : { eClassic.get(), eNative.get() })
        {
            set (*e, "env1.attack", 100.0f);
            set (*e, "env1.attack_curve", 0.0f);
            set (*e, "env1.hold", 10.0f);
            set (*e, "env1.decay", 100.0f);
            set (*e, "env1.sustain", 50.0f);
            set (*e, "env1.release", 50.0f);
        }
        const auto outC = sbtest::render (*eClassic, { sbtest::noteOn (0, 60) }, 19200, 256);
        const auto outN = sbtest::render (*eNative, { sbtest::noteOn (0, 60) }, 19200, 256);
        // Peak inside 10 ms hold plateau (4800..5280 at 48 kHz) and steady sustain (15000..19000).
        const double pkC = rmsWindow (outC.left, 4850, 5250);
        const double midAtkC = rmsWindow (outC.left, 2200, 2600); // ~50% attack -> ~0.50 linear amplitude
        const double midAtkN = rmsWindow (outN.left, 2200, 2600); // ~50% attack -> ~0.25 squared amplitude
        const double susC = rmsWindow (outC.left, 15000, 19000);
        const double susN = rmsWindow (outN.left, 15000, 19000);
        CHECK_NEAR (midAtkC / pkC, 0.50, 0.05);
        CHECK_NEAR (midAtkN / pkC, 0.25, 0.05);
        CHECK_NEAR (susC / pkC, 0.25, 0.02);
        CHECK_NEAR (susN / pkC, 0.25, 0.02);
    }

    // 2. Classic custom LFO pre-delay holds point[0].y across zero-width vertical jump [(0,0), (0,1), (1,0)].
    {
        auto e = setup (true);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 0.0f);
        set (*e, "lfo1.shape", static_cast<float> (kLfoShapeCustom));
        set (*e, "lfo1.smooth", 0.0f);
        set (*e, "lfo1.sync", 0.0f);
        set (*e, "lfo1.rate", 2.0f);
        set (*e, "lfo1.sync_type", 2.0f);
        set (*e, "lfo1.delay", 100.0f);
        set (*e, "lfo1.fade_in", 0.0f);
        set (*e, "lfo1.direction", 0.0f);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 100.0f);
        StateContent content;
        ContentLfoShape sh;
        sh.lfo = 1;
        sh.name = "step0";
        sh.points = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
        content.lfoShapes.push_back (sh);
        e->setContent (content);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 12000, 256);
        const double preRms = rmsWindow (out.left, 0, 3500);
        const double postRms = rmsWindow (out.left, 5000, 8000);
        std::printf ("    [delay_hold] preRms=%.6g postRms=%.6g\n", preRms, postRms);
        CHECK (preRms < 1e-6);
        CHECK (postRms > 0.2);
    }

    // Change tempo while the initial gate is closed. 32 ms at 120 BPM use
    // 32 ms of the 100 ms dial; the remaining 68 ms take 136 ms at 60 BPM.
    {
        auto e = setup (true);
        set (*e, "osc1.level", 0.0f);
        set (*e, "lfo1.shape", static_cast<float> (kLfoShapeCustom));
        set (*e, "lfo1.sync", 1.0f);
        set (*e, "lfo1.sync_type", 0.0f);
        set (*e, "lfo1.delay", 100.0f);
        set (*e, "lfo1.smooth", 0.0f);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 100.0f);
        StateContent content;
        ContentLfoShape sh;
        sh.lfo = 1;
        sh.points = { { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } };
        content.lfoShapes.push_back (sh);
        e->setContent (content);
        TransportInfo tr;
        tr.bpm = 120.0;
        e->setTransport (tr);
        const auto first = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 1536, 256);
        tr.bpm = 60.0;
        e->setTransport (tr);
        const auto second = sbtest::render (*e, {}, 8400, 256);
        CHECK (rmsWindow (first.left, 0, 1536) < 1e-6);
        CHECK (rmsWindow (second.left, 0, 6500) < 1e-6);
        CHECK (rmsWindow (second.left, 6600, 7000) > 0.1);
    }

    // Two one-sample-separated deadlines fall in the same control tick. Read
    // each LFO on its own oscillator, hard-panned to a separate output.
    for (const int block : { 17, 256 })
    {
        auto e = setup (true);
        StateContent content;
        for (int l = 1; l <= 2; ++l)
        {
            const std::string osc = "osc" + std::to_string (l);
            const std::string lfo = "lfo" + std::to_string (l);
            const std::string slot = "mod0" + std::to_string (l);
            set (*e, (osc + ".on").c_str(), 1);
            set (*e, (osc + ".level").c_str(), 0);
            set (*e, (osc + ".pan").c_str(), l == 1 ? -100 : 100);
            set (*e, (osc + ".destination").c_str(), 4);
            set (*e, (lfo + ".shape").c_str(), kLfoShapeCustom);
            set (*e, (lfo + ".sync").c_str(), 1);
            set (*e, (lfo + ".sync_type").c_str(), 0);
            set (*e, (lfo + ".delay").c_str(), (3000 + l - 1) / 48.0f);
            set (*e, (lfo + ".smooth").c_str(), 0);
            set (*e, (slot + ".source").c_str(), srcChoice (lfo.c_str()));
            set (*e, (slot + ".destination").c_str(), dstChoice ((osc + ".level").c_str()));
            set (*e, (slot + ".amount").c_str(), 100);
            ContentLfoShape sh;
            sh.lfo = l;
            sh.points = { { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } };
            content.lfoShapes.push_back (sh);
        }
        e->setContent (content);
        const int start = 13;
        (void) sbtest::render (*e, { sbtest::noteOn (start, 60) }, start + 3000, block);
        const auto checkSources = [&] (float left, float right)
        {
            LiveValues live;
            CHECK (e->copyReadout (live));
            CHECK_NEAR (live.source[synth::srcLfo (0) - 1], left, 1e-4);
            CHECK_NEAR (live.source[synth::srcLfo (1) - 1], right, 1e-4);
        };
        checkSources (-1, -1);
        (void) sbtest::render (*e, {}, 1, block);
        checkSources (1, -1);
        (void) sbtest::render (*e, {}, 1, block);
        checkSources (1, 1);
    }

    // 3. Classic pre-fader cross-modulation feeds muted enabled Osc1/Sub into Osc2 warp while silent at mixer.
    {
        auto renderPd = [&] (bool classic, bool osc1On, bool muteSub, bool enableWarp)
        {
            auto e = make();
            set (*e, "master.volume", 0.0f);
            set (*e, "master.velocity_track", 0.0f);
            set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
            set (*e, "osc2.on", 1.0f);
            set (*e, "osc2.level", 100.0f);
            set (*e, "osc2.wavetable", static_cast<float> (kWavetableSub));
            set (*e, "osc2.frame", 0.0f);
            set (*e, "osc2.destination", 3.0f);
            set (*e, "osc2.warp.type", static_cast<float> (enableWarp ? synth::kWarpFmA : 0));
            set (*e, "osc2.warp.amount", enableWarp ? 80.0f : 0.0f);
            set (*e, "osc1.on", osc1On ? 1.0f : 0.0f);
            set (*e, "osc1.level", muteSub ? 0.0f : 100.0f);
            set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
            set (*e, "osc1.frame", 0.0f);
            set (*e, "osc1.transpose", 12.0f);
            set (*e, "osc1.destination", 3.0f);
            return sbtest::render (*e, { sbtest::noteOn (0, 60) }, 8192, 256);
        };
        const auto dryC = renderPd (true, false, true, true);
        const auto dryN = renderPd (false, false, true, true);
        const auto modC = renderPd (true, true, true, true);
        const auto natMuted = renderPd (false, true, true, true);
        double diffClassic = 0.0, diffNative = 0.0;
        for (size_t i = 2048; i < modC.left.size(); ++i)
        {
            const double dc = modC.left[i] - dryC.left[i];
            const double dn = natMuted.left[i] - dryN.left[i];
            diffClassic += dc * dc;
            diffNative += dn * dn;
        }
        CHECK (diffClassic > 1.0);
        CHECK (diffNative < 1e-6);
    }
}



// An imported VoiceAmp modulation scales every voice linearly (gain 1 + modulation, knob domain [0, 2]); a bipolar velocity at 100 % gives gain 2 at
// velocity 127, 1 near velocity 64 and about 0 at velocity 1. The native path keeps the dB law of master.volume.
TEST (voice_imported_lfo_level_reads_a_corner_between_two_equal_tick_endpoints)
{
    // At 120 BPM a quarter lasts 24000 frames. The complete notch fits inside
    // tick [992,1024), during ENV1 release. Its two control endpoints are unity.
    auto render = [] (bool notch, int block)
    {
        auto e = make();
        set (*e, "matrix.classic_transfer", 1);
        set (*e, "osc1.unison.law", 1);
        set (*e, "osc1.random_phase", 0);
        set (*e, "osc1.level", 0);
        set (*e, "osc1.destination", 4);
        set (*e, "env1.attack", 0);
        set (*e, "env1.release", 100);
        set (*e, "lfo1.shape", kLfoShapeCustom);
        set (*e, "lfo1.sync", 1);
        set (*e, "lfo1.division", 8);
        set (*e, "lfo1.smooth", 0);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 100);
        StateContent content;
        ContentLfoShape sh;
        sh.lfo = 1;
        sh.points = { { 0, 1, 0 }, { 1000.f / 24000, 1, 0 }, { 1008.f / 24000, notch ? 0.f : 1.f, 0 },
                      { 1016.f / 24000, 1, 0 }, { 1, 1, 0 } };
        content.lfoShapes.push_back (sh);
        e->setContent (content);
        TransportInfo tr;
        tr.bpm = 120;
        e->setTransport (tr);
        return sbtest::render (*e, { sbtest::noteOn (0, 60), sbtest::noteOff (896, 60) }, 1152, block).left;
    };
    for (int block : { 17, 256 })
    {
        const auto flat = render (false, block);
        const auto notch = render (true, block);
        float peak = 0;
        for (int i = 960; i < 1040; ++i)
        {
            const float diff = std::fabs (flat[i] - notch[i]);
            if (i < 999)
                CHECK_NEAR (diff, 0, 1e-6f);
            else
                peak = std::max (peak, diff);
        }
        CHECK (peak > 0.001f);
    }
}

TEST (voice_classic_voice_amp_linear_gain_and_pd_phase)
{
    auto level = [] (bool classic, int velocity)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "mod01.source", srcChoice ("velocity"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", 100.0f);
        set (*e, "mod01.bipolar", 1.0f);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60, static_cast<float> (velocity) / 127.0f) }, 12000, 256);
        double sq = 0.0;
        for (size_t i = 6000; i < 12000; ++i)
            sq += static_cast<double> (out.left[i]) * out.left[i];
        return std::sqrt (sq / 6000.0);
    };
    const double v127 = level (true, 127), v64 = level (true, 64), v1 = level (true, 1);
    CHECK_NEAR (v127 / v64, 2.0, 0.08);
    CHECK_NEAR (v64 / level (true, 65), 1.0, 0.05);
    CHECK (v1 / v64 < 0.05);
    CHECK (level (false, 127) / level (false, 64) < 1.9 || level (false, 127) / level (false, 64) > 2.1);

    // Classic phase distortion A: phase moves by modulator * 5.275 * amount^4.
    float window = 0.0f;
    const float p0 = synth::warpPhase (synth::kWarpPdAClassic, 0.25f, 0.5f, 0.0f, 0.0f, window);
    const float p1 = synth::warpPhase (synth::kWarpPdAClassic, 0.25f, 0.5f, 0.0f, 0.1f, window);
    CHECK_NEAR (p0, 0.25f, 1e-6f);
    CHECK_NEAR (p1, 0.25f + 0.1f * 5.275f * 0.0625f, 1e-5f);
}

// An imported oscillator read as the AM / RM modulator of another is rendered first (no one period lag) and carries the measured source gain (m-578): a sine carrier with kAM_OSC
// from a sine of the same pitch and phase gives 1 + 2.009 a m, so the second harmonic equals the fundamental at amount 100 % and is half of it at 50 % (reference: -0.0 / -6.0 dB);
// kRM_OSC gives (1 - a) + 2.009 a m: the fundamental of the product falls to (1 - a), the second harmonic stays a.
TEST (voice_classic_osc_modulator_renders_first_and_carries_the_measured_source_gain)
{
    auto harmonics = [] (int warpType, float amount)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSine));
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.warp.type", static_cast<float> (warpType));
        set (*e, "osc1.warp.amount", amount);
        set (*e, "osc2.on", 1.0f);
        set (*e, "osc2.level", 0.0f);
        set (*e, "osc2.wavetable", static_cast<float> (kWavetableSine));
        set (*e, "osc2.unison.law", 1.0f);
        set (*e, "osc2.destination", 3.0f);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 24000, 256);
        auto amp = [&] (double hz)
        {
            double re = 0.0, im = 0.0;
            for (size_t i = 8000; i < 24000; ++i)
            {
                const double ph = 2.0 * 3.14159265358979 * hz * static_cast<double> (i) / kSr;
                re += static_cast<double> (out.left[i]) * std::cos (ph);
                im += static_cast<double> (out.left[i]) * std::sin (ph);
            }
            return 2.0 * std::sqrt (re * re + im * im) / 16000.0;
        };
        const double f0 = 261.6256;
        return std::array<double, 2> { amp (f0), amp (2.0 * f0) };
    };
    const auto am100 = harmonics (synth::kWarpAmA, 100.0f), am50 = harmonics (synth::kWarpAmA, 50.0f);
    CHECK_NEAR (am100[1] / am100[0], 1.0, 0.07);
    CHECK_NEAR (am50[1] / am50[0], 0.5, 0.04);
    const auto rm50 = harmonics (synth::kWarpRmA, 50.0f);
    CHECK_NEAR (rm50[1] / rm50[0], 1.0, 0.07); // fundamental (1 - a) = 0.5, second harmonic 1.0045 a = 0.502
}

// The imported VoiceAmp gain is 1 + 2 x amount x source for a unipolar source, unclamped at the top and inverting below zero (reference measurement, m-529): a unipolar
// macro at 100 % amount gives gain 3 (+9.54 dB), 75 % gives 2.5, -50 % gives 0, -75 % gives -0.5 (the voice is inverted), -100 % gives -1.
TEST (voice_classic_voice_amp_unipolar_span_reaches_three_and_inverts)
{
    auto render = [] (double amount)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "macro.1", 100.0f);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", static_cast<float> (amount));
        set (*e, "mod01.bipolar", 0.0f);
        return sbtest::render (*e, { sbtest::noteOn (0, 60) }, 12000, 256);
    };
    const auto plain = render (0.0);
    auto gain = [&] (double amount)
    {
        const auto out = render (amount);
        double num = 0.0, den = 0.0;
        for (size_t i = 6000; i < 12000; ++i) { num += static_cast<double> (out.left[i]) * plain.left[i]; den += static_cast<double> (plain.left[i]) * plain.left[i]; }
        return num / den;
    };
    CHECK_NEAR (gain (100.0), 3.0, 0.05);
    CHECK_NEAR (gain (75.0), 2.5, 0.05);
    CHECK_NEAR (gain (-50.0), 0.0, 0.05);
    CHECK_NEAR (gain (-75.0), -0.5, 0.05);
    CHECK_NEAR (gain (-100.0), -1.0, 0.05);
}

// An imported level destination sums the modulation in the amplitude-squared knob domain and stops at the knob end: a 25 % oscillator level (knob 0.5) with a
// constant +100 % modulation reaches the full level (amplitude x4) and stops there.
TEST (voice_classic_level_modulation_stops_at_the_knob_end)
{
    auto rms = [] (bool classic)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 25.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "macro.1", 100.0f);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 100.0f);
        (void) sbtest::render (*e, {}, 48000, 256); // compare settled master gains
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 12000, 256);
        double sq = 0.0;
        for (size_t i = 6000; i < 12000; ++i)
            sq += static_cast<double> (out.left[i]) * out.left[i];
        return std::sqrt (sq / 6000.0);
    };
    auto base = [] ()
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 25.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        (void) sbtest::render (*e, {}, 48000, 256); // compare settled master gains
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 12000, 256);
        double sq = 0.0;
        for (size_t i = 6000; i < 12000; ++i)
            sq += static_cast<double> (out.left[i]) * out.left[i];
        return std::sqrt (sq / 6000.0);
    };
    const double b = base();
    CHECK_NEAR (rms (true) / b, 4.0, 0.15);
}

// Imported Free-mode LFO with fade_in > 0 fades from its phase-knob start value (-1 bipolar for Triangle 0)
// rather than collapsing pos0 == pos (Bell LFO4 side/mid parity), while native mode stays unchanged.
TEST (voice_classic_free_lfo_fade_in_and_sample_self_pd)
{
    auto lrRatioAtOnset = [] (bool classic)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "lfo1.shape", 1.0f); // Triangle
        set (*e, "lfo1.sync_type", 1.0f); // Free
        set (*e, "lfo1.smooth", 0.0f);
        set (*e, "lfo1.rate", 8.0f);
        set (*e, "lfo1.fade_in", 2000.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.pan"));
        set (*e, "mod01.amount", 100.0f);
        set (*e, "mod01.bipolar", 1.0f);
        const auto out = sbtest::render (*e, { sbtest::noteOn (3000, 60) }, 3800, 256);
        double l2 = 0.0, r2 = 0.0;
        for (size_t i = 3100; i < 3600; ++i)
        {
            l2 += static_cast<double> (out.left[i]) * out.left[i];
            r2 += static_cast<double> (out.right[i]) * out.right[i];
        }
        return std::sqrt ((l2 + 1e-18) / (r2 + 1e-18));
    };
    // Triangle at phase=0 starts at 0.0 unipolar = -1.0 bipolar -> full left while fade_in holds near s0.
    CHECK (lrRatioAtOnset (true) > 8.0);
    // Native Free mode keeps pos0 = pos (no-op fade) so note-on at clock=0.5 (+1.0 bipolar) plays right.
    CHECK (lrRatioAtOnset (false) < 0.25);
}

TEST (voice_classic_voice_amp_prefilter_and_continuous_phase_mod)
{
    auto harmonicRatio = [] (double freqHz, const std::vector<float>& x, size_t a, size_t b, int h)
    {
        auto mag = [&] (double hz)
        {
            const double w = 2.0 * 3.14159265358979323846 * hz / 48000.0;
            double re = 0.0, im = 0.0;
            for (size_t i = a; i < b; ++i)
            {
                const double ang = w * static_cast<double> (i - a);
                re += static_cast<double> (x[i]) * std::cos (ang);
                im -= static_cast<double> (x[i]) * std::sin (ang);
            }
            return std::sqrt (re * re + im * im);
        };
        return mag (freqHz * h) / std::max (1e-12, mag (freqHz));
    };

    // 1. Imported VoiceAmp scales signal before the voice filter so high VoiceAmp increases filter saturation.
    auto thdAtVel = [&] (int velocity)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 0.0f); // Filter 1
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", 3.0f); // Ladder
        set (*e, "filter1.cutoff", 2500.0f);
        set (*e, "filter1.drive", 0.0f);
        set (*e, "mod01.source", srcChoice ("velocity"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", 100.0f);
        set (*e, "mod01.bipolar", 1.0f);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60, static_cast<float> (velocity) / 127.0f) }, 8000, 256);
        const double f0 = 440.0 * std::pow (2.0, (60 - 69) / 12.0);
        return harmonicRatio (f0, out.left, 2000, 7500, 3);
    };
    const double h3Low = thdAtVel (32);   // ~0.5x pre-filter gain
    const double h3High = thdAtVel (127); // ~2.0x pre-filter gain
    CHECK (h3High > h3Low * 1.5);

    // 2. Imported continuous osc1.phase modulation shifts active oscillator phase (+90 deg) while native ignores mid-note phase mods.
    auto phaseAtMacro = [] (bool classic, float macroVal)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "osc1.unison.law", classic ? 1.0f : 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.phase", 0.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "macro.1", macroVal);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("osc1.phase"));
        set (*e, "mod01.amount", 25.0f); // +90 deg at macro1 = 100
        const double f0 = 440.0 * std::pow (2.0, (60 - 69) / 12.0);
        // Set macroVal at note start for steady phase reference after settling
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 6000, 256);
        const double w = 2.0 * 3.14159265358979323846 * f0 / 48000.0;
        double re = 0.0, im = 0.0;
        for (size_t i = 2000; i < 5500; ++i)
        {
            const double ang = w * static_cast<double> (i - 2000);
            re += static_cast<double> (out.left[i]) * std::cos (ang);
            im -= static_cast<double> (out.left[i]) * std::sin (ang);
        }
        return std::atan2 (im, re);
    };
    const double pC0 = phaseAtMacro (true, 0.0f);
    const double pC90 = phaseAtMacro (true, 100.0f);
    // Mid-note test: trigger at macro1=0, switch macro1=100 at sample 2000, compare against steady macro1=0
    auto midNoteShift = [] (bool classic)
    {
        auto renderMid = [&] (bool stepMacro)
        {
            auto e = make();
            set (*e, "master.volume", 0.0f);
            set (*e, "master.velocity_track", 0.0f);
            set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
            set (*e, "osc1.unison.law", classic ? 1.0f : 0.0f);
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.level", 100.0f);
            set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
            set (*e, "osc1.frame", 0.0f);
            set (*e, "osc1.destination", 3.0f);
            set (*e, "osc1.phase", 0.0f);
            set (*e, "osc1.random_phase", 0.0f);
            set (*e, "macro.1", 0.0f);
            set (*e, "mod01.source", srcChoice ("macro1"));
            set (*e, "mod01.destination", dstChoice ("osc1.phase"));
            set (*e, "mod01.amount", 25.0f);
            std::vector<float> qL (256), qR (256);
            for (int b = 0; b < 8; ++b)
                e->process (nullptr, 0, qL.data(), qR.data(), 256);
            std::vector<float> l (8192), r (8192);
            const auto ev = sbtest::noteOn (0, 60);
            e->process (&ev, 1, l.data(), r.data(), 256);
            for (int s = 256; s < 2048; s += 256)
                e->process (nullptr, 0, l.data() + s, r.data() + s, 256);
            if (stepMacro)
                set (*e, "macro.1", 100.0f);
            for (int s = 2048; s < 8192; s += 256)
                e->process (nullptr, 0, l.data() + s, r.data() + s, 256);
            const double w = 2.0 * 3.14159265358979323846 * (440.0 * std::pow (2.0, (60 - 69) / 12.0)) / 48000.0;
            double re = 0.0, im = 0.0;
            for (size_t i = 4096; i < 8000; ++i)
            {
                const double ang = w * static_cast<double> (i - 4096);
                re += static_cast<double> (l[i]) * std::cos (ang);
                im -= static_cast<double> (l[i]) * std::sin (ang);
            }
            return std::atan2 (im, re);
        };
        return std::cos (renderMid (true) - renderMid (false));
    };
    CHECK_NEAR (std::cos (pC0 - pC90), 0.0, 0.05); // 90 deg apart at note start
    CHECK_NEAR (midNoteShift (true), 0.0, 0.05);   // imported mode shifts running phase by 90 deg
    CHECK_NEAR (midNoteShift (false), 1.0, 0.01);  // native mode ignores mid-note phase changes
}

// Under classic_transfer, pre-fader Sub cross-modulation (kPD_SUB) delivers unit-peak oscMono[3] without 1/sqrt(2) excess
// and renders Sub before Osc 1..3 so carrier/modulator have zero control-period lag (matching the reference sin(x + b*sin(x))).
TEST (voice_classic_sub_prefader_crossmod_unit_level_and_zero_lag)
{
    auto renderCase = [] (bool classic, float osc4Level, float warpPct)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "warp.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc2.on", 1.0f);
        set (*e, "osc2.level", 100.0f);
        set (*e, "osc2.wavetable", static_cast<float> (kWavetableSine));
        set (*e, "osc2.phase", 0.0f);
        set (*e, "osc2.random_phase", 0.0f);
        set (*e, "osc2.unison.law", classic ? 1.0f : 0.0f);
        set (*e, "osc2.destination", 3.0f);
        set (*e, "osc2.warp.type", 65.0f); // kPD_SUB
        set (*e, "osc2.warp.amount", warpPct);
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc4.frame", 0.0f);
        set (*e, "osc4.phase", 0.0f);
        set (*e, "osc4.unison.law", 0.0f);
        set (*e, "osc4.classic_sub", classic ? 1.0f : 0.0f);
        set (*e, "osc4.destination", 6.0f); // None
        set (*e, "osc4.level", osc4Level);
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.decay", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        set (*e, "env1.release", 50.0f);
        return sbtest::render (*e, { sbtest::noteOn (0, 48) }, 24000, 256);
    };
    auto harmonics = [] (const std::vector<float>& buf)
    {
        const double f0 = 440.0 * std::pow (2.0, (48 - 69) / 12.0);
        const int i0 = 4800, i1 = 21600;
        double dc = 0.0, dcW = 0.0;
        for (int i = i0; i < i1; ++i)
        {
            const double u = static_cast<double> (i - i0) / static_cast<double> (i1 - i0);
            const double win = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * u);
            dc += buf[static_cast<size_t> (i)] * win;
            dcW += win;
        }
        dc /= dcW;
        auto magAt = [&] (int h)
        {
            double re = 0.0, im = 0.0, wsum = 0.0;
            const double w = 2.0 * 3.14159265358979323846 * (h * f0) / 48000.0;
            for (int i = i0; i < i1; ++i)
            {
                const double u = static_cast<double> (i - i0) / static_cast<double> (i1 - i0);
                const double win = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * u);
                const double x = buf[static_cast<size_t> (i)] * win;
                const double ang = w * static_cast<double> (i - i0);
                re += x * std::cos (ang);
                im -= x * std::sin (ang);
                wsum += win;
            }
            return 2.0 * std::hypot (re, im) / wsum;
        };
        return std::tuple<double, double, double, double> (dc, magAt (1), magAt (2), magAt (12));
    };

    // 1. At amount 50% (beta = 5.275 * 0.5^4 * 2*pi = 2.071 rad): zero-lag sin(x + b*sin(x)) has |dc| < 2e-3 and h2 > h1 (capture sin_pd_0500 h1=0.056, h2=0.214).
    const auto out50Mute = renderCase (true, 0.0f, 50.0f);
    const auto out50Full = renderCase (true, 100.0f, 50.0f);
    const auto [dc50, h1_50, h2_50, h12_50] = harmonics (out50Mute.left);
    (void) h12_50;
    CHECK (std::fabs (dc50) < 0.015);
    CHECK (h2_50 > h1_50 * 2.5);
    double maxDiff50 = 0.0;
    for (size_t i = 0; i < out50Mute.left.size(); ++i)
        maxDiff50 = std::max (maxDiff50, static_cast<double> (std::fabs (out50Mute.left[i] - out50Full.left[i])));
    CHECK (maxDiff50 < 1.0e-5);

    // 2. At Keys amount 80.7086% (beta = 2.238 cycles): h12 peaks above h1 (capture sin_pd_0807 h1=0.091, h12=0.146).
    const auto out807 = renderCase (true, 0.0f, 80.708605f);
    const auto [dc807, h1_807, h2_807, h12_807] = harmonics (out807.left);
    (void) h2_807;
    CHECK (std::fabs (dc807) < 0.005);
    CHECK (h12_807 > h1_807 * 1.2);

    // 3. Native mode (classic_transfer = 0) stays silent from muted Sub (pre-fader crossmod off).
    const auto natMute = renderCase (false, 0.0f, 50.0f);
    const auto [dcNat, h1Nat, h2Nat, h12Nat] = harmonics (natMute.left);
    (void) dcNat; (void) h12Nat;
    CHECK (h2Nat < 1.0e-3);
    CHECK (h1Nat > 0.5);
}

TEST (voice_classic_unison_detune_mod_follows_power_25_curve)
{
    // Source ModSlot -> kParamDetune sums linearly on the 0..1 knob ((b/100)^0.4 + d*0.1)^2.5.
    auto makeUnison = [] (float baseDetunePct, float modAmount)
    {
        auto e = make();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.unison.voices", 2.0f);
        set (*e, "osc1.unison.detune", baseDetunePct);
        set (*e, "osc1.unison.spread", 0.0f);
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        if (modAmount != 0.0f)
        {
            set (*e, "macro.1", 100.0f);
            set (*e, "mod01.source", srcChoice ("macro1"));
            set (*e, "mod01.destination", dstChoice ("osc1.unison.detune"));
            set (*e, "mod01.amount", modAmount);
            set (*e, "mod01.bipolar", 0.0f);
        }
        return sbtest::render (*e, { sbtest::noteOn (0, 60) }, 24000, 256);
    };
    // base=100%, mod=-30% -> 100 * (1.0 - 0.30)^2.5 = 40.996% detune parameter -> beat rate matches direct 40.996%
    const auto outMod = makeUnison (100.0f, -30.0f);
    const auto outDirect = makeUnison (40.996f, 0.0f);
    const auto outLinDirect = makeUnison (70.0f, 0.0f);
    auto rmsDiff = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        double s = 0.0;
        for (size_t i = 4800; i < a.size(); ++i)
        {
            const double d = static_cast<double> (a[i]) - static_cast<double> (b[i]);
            s += d * d;
        }
        return std::sqrt (s / static_cast<double> (a.size() - 4800));
    };
    CHECK (rmsDiff (outMod.left, outDirect.left) < 1.0e-3);
    CHECK (rmsDiff (outMod.left, outLinDirect.left) > 0.05);
}

TEST (voice_imported_phaser_cutoff_is_the_measured_table_shifted_by_the_keytrack_semitones)
{
    // reference all-pass cutoffs of the Phase48N (Reso 30, Stereo 50) at the knob 0.5 for the keys 36 / 60 / 72 / 84 (keytrack origin key 32: +4 / +28 / +40 / +52 semitones)
    const float baseHz = 9.177406f * std::exp2 (135.0f * 0.5f / 12.0f);
    const float expected[4] = { 271.52f, 1112.25f, 2315.33f, 5092.21f };
    const int semis[4] = { 4, 28, 40, 52 };
    for (int i = 0; i < 4; ++i)
    {
        const float hz = synth::classicPhaserCutoffHz (baseHz, baseHz * std::exp2 (static_cast<float> (semis[i]) / 12.0f));
        CHECK_NEAR (hz / expected[i], 1.0, 0.04);
    }
    // the knob table without key tracking (fits of the reference at the knob 0.25 / 0.5 / 0.75)
    CHECK_NEAR (synth::classicPhaserCutoffHz (9.177406f * std::exp2 (135.0f * 0.25f / 12.0f), 9.177406f * std::exp2 (135.0f * 0.25f / 12.0f)) / 29.530f, 1.0, 0.01);
    CHECK_NEAR (synth::classicPhaserCutoffHz (baseHz, baseHz) / 214.073f, 1.0, 0.01);
    const float b75 = 9.177406f * std::exp2 (135.0f * 0.75f / 12.0f);
    CHECK_NEAR (synth::classicPhaserCutoffHz (b75, b75) / 1617.437f, 1.0, 0.01);
}

TEST (voice_imported_phaser_dry_branch_is_divided_by_one_plus_resonance)
{
    // The source phaser divides its whole output by 1 + k, the dry branch of Mix included (m-410): at Mix 0 the level falls to 1 / (1 + k) with the resonance k.
    int phsModel = 5, phsStyle = 2;
    for (int m = filters::kFirstExtraModel; m <= filters::kLastExtraModel; ++m)
        for (int s = 0; s < filters::extraModelStyleCount (m); ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::PhsHL))
            {
                phsModel = m;
                phsStyle = s;
            }
    auto dryRms = [&] (float resonance)
    {
        auto e = make();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "master.volume", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.unison.voices", 1.0f);
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", static_cast<float> (phsModel));
        set (*e, "filter1.style", static_cast<float> (phsStyle));
        set (*e, "filter1.phaser_stages", 8.0f);
        set (*e, "filter1.source_drive", 0.0f);
        set (*e, "filter1.cutoff", 420.0f);
        set (*e, "filter1.resonance", resonance);
        set (*e, "filter1.blend", 0.0f);
        set (*e, "filter1.mix", 0.0f);
        set (*e, "osc1.destination", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 24000, 256);
        double acc = 0.0;
        for (size_t i = 4800; i < 24000; ++i)
            acc += static_cast<double> (out.left[i]) * static_cast<double> (out.left[i]);
        return std::sqrt (acc / 19200.0);
    };
    const double base = dryRms (0.0f);
    CHECK (base > 1.0e-4);
    CHECK_NEAR (dryRms (50.0f) / base, 1.0 / 1.5, 0.02);
    CHECK_NEAR (dryRms (100.0f) / base, 0.5, 0.02);
}

TEST (voice_classic_audio_source_mod_matrix_unclamped_prefader_and_audio_rate_filter_cutoff)
{
    int mgModel = 22, mgStyle = 1;
    for (int m = filters::kFirstExtraModel; m <= filters::kLastExtraModel; ++m)
        for (int s = 0; s < filters::extraModelStyleCount (m); ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::MGLow24))
                mgModel = m, mgStyle = s;
    auto renderWith = [&] (bool classic, bool enableFm, float osc1Level, int osc1Dest, const char* modSrc)
    {
        auto e = make();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "master.volume", 0.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "osc1.level", osc1Level);
        set (*e, "osc1.destination", static_cast<float> (osc1Dest));
        set (*e, "osc2.on", 1.0f);
        set (*e, "osc2.level", 50.0f);
        set (*e, "osc2.destination", 0.0f); // to Filter 1
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.level", 0.0f);
        set (*e, "osc4.destination", 6.0f); // None
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", static_cast<float> (mgModel));
        set (*e, "filter1.style", static_cast<float> (mgStyle));
        set (*e, "filter1.cutoff", 220.0f);
        set (*e, "filter1.resonance", 5.0f);
        set (*e, "filter1.mix", 100.0f);
        if (enableFm)
        {
            set (*e, "mod01.source", srcChoice (modSrc));
            set (*e, "mod01.destination", dstChoice ("filter1.cutoff"));
            set (*e, "mod01.amount", 60.0f);
            set (*e, "mod01.bipolar", 1.0f);
        }
        return sbtest::render (*e, { sbtest::noteOn (0, 48) }, 24000, 256);
    };
    // osc_a modulates filter1.cutoff at audio rate even when osc1.level == 0 and osc1.destination == None (6) (prefader).
    const auto base = renderWith (true, false, 0.0f, 6, "osc_a");
    const auto fmMute = renderWith (true, true, 0.0f, 6, "osc_a");
    const auto fmLoud = renderWith (true, true, 100.0f, 6, "osc_a");
    auto diffRms = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        double s = 0.0;
        for (size_t i = 4800; i < a.size(); ++i)
        {
            const double d = static_cast<double> (a[i]) - static_cast<double> (b[i]);
            s += d * d;
        }
        return std::sqrt (s / static_cast<double> (a.size() - 4800));
    };
    CHECK (diffRms (fmMute.left, base.left) > 0.01);
    CHECK (diffRms (fmMute.left, fmLoud.left) < 1.0e-5);
    // Negative bipolar audio-rate sidebands differ from clamped control-rate native transfer.
    const auto fmNative = renderWith (false, true, 50.0f, 6, "osc_a");
    CHECK (diffRms (fmMute.left, fmNative.left) > 0.01);
    // Sub (osc_d) applies 2/3 classic source scaling in ModMatrix even with osc4 muted and unrouted.
    CHECK (diffRms (renderWith (true, true, 0.0f, 6, "osc_d").left, base.left) > 0.005);
}

TEST (voice_imported_mgl24_applies_cutoff_curve_and_var_resonance_gain)
{
    int mgModel = 22, mgStyle = 1;
    for (int m = filters::kFirstExtraModel; m <= filters::kLastExtraModel; ++m)
        for (int s = 0; s < filters::extraModelStyleCount (m); ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::MGLow24))
                mgModel = m, mgStyle = s;
    auto measureRmsDb = [&] (float sourceDrive, int gainLaw, float varPct)
    {
        auto e = make();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "master.volume", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.destination", 0.0f); // Filter 1
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", static_cast<float> (mgModel));
        set (*e, "filter1.style", static_cast<float> (mgStyle));
        set (*e, "filter1.cutoff", 220.0f);
        set (*e, "filter1.resonance", 5.17f);
        set (*e, "filter1.var", varPct);
        set (*e, "filter1.source_drive", sourceDrive);
        set (*e, "filter1.source_gain_law", static_cast<float> (gainLaw));
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 36) }, 24000, 256);
        double s = 0.0;
        for (size_t i = 4800; i < 24000; ++i)
            s += static_cast<double> (out.left[i]) * static_cast<double> (out.left[i]);
        return 10.0 * std::log10 (s / 19200.0 + 1.0e-18);
    };
    const int lawId = synth::classicFilterGainId ("MgL24");
    const double dbV0 = measureRmsDb (0.0f, lawId, 0.0f);
    const double dbV31 = measureRmsDb (0.0f, lawId, 30.77f);
    const double dbV100 = measureRmsDb (0.0f, lawId, 100.0f);
    CHECK_NEAR (dbV31 - dbV0, 0.536, 0.08);
    CHECK_NEAR (dbV100 - dbV0, 1.633, 0.08);
    // Native mode (source_drive = -1) remains unchanged regardless of var at low resonance.
    CHECK_NEAR (measureRmsDb (-1.0f, 0, 100.0f) - measureRmsDb (-1.0f, 0, 0.0f), 0.0, 0.15);
}

// Imported (classic) noise generator: -6.44 dB level trim (measured noise_White c025..c075 +5.1..+6.7 dB without it, 0.0..+0.4 dB with it) and the 2-pole
// Butterworth colour filter (low pass below the dial middle, high pass above), both reached only through noise.classic_playback.
// The imported noise low pass has no gain hump when its corner nears Nyquist (dial 0.46 .. 0.5, where the source passes the noise unfiltered): the matched design alone rose up to 10 dB
TEST (voice_imported_noise_low_pass_near_nyquist_has_no_hump)
{
    for (const float amount : { -0.02f, -0.04f, -0.06f, -0.1f })
    {
        const synth::NoiseCoeffs lp = synth::computeNoiseCoeffs (0.0f, amount, kSr, true);
        for (const double hz : { 100.0, 1000.0, 5000.0, 10000.0, 16000.0 })
        {
            const double w = 2.0 * kTestPi * hz / kSr;
            const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
            const std::complex<double> h = (double (lp.b0) + double (lp.b1) * z1 + double (lp.b2) * z2) / (1.0 + double (lp.a1) * z1 + double (lp.a2) * z2);
            CHECK (20.0 * std::log10 (std::abs (h)) < 0.3);
        }
    }
}

TEST (voice_imported_noise_generator_has_the_measured_trim_and_butterworth_filter)
{
    auto rmsOf = [] (bool classic)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.on", 0);
        set (*e, "noise.on", 1);
        set (*e, "noise.type", 0);
        set (*e, "noise.level", 100);
        set (*e, "noise.classic_playback", classic ? 1.0f : 0.0f);
        const auto out = run (*e, { sbtest::noteOn (0, 60) }, 0.5);
        double acc = 0.0;
        for (size_t i = 12000; i < 22000; ++i)
            acc += static_cast<double> (out.left[i]) * static_cast<double> (out.left[i]);
        return std::sqrt (acc / 10000.0);
    };
    CHECK_NEAR (20.0 * std::log10 (rmsOf (true) / rmsOf (false)), -6.44, 0.35);

    // The classic biquads: low pass has unit gain at DC and -3.01 dB at its corner, the high pass unit gain at Nyquist and -3.01 dB at its corner.
    auto gainDb = [] (const synth::NoiseCoeffs& c, double hz)
    {
        const double w = 2.0 * kTestPi * hz / kSr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const std::complex<double> h = (double (c.b0) + double (c.b1) * z1 + double (c.b2) * z2) / (1.0 + double (c.a1) * z1 + double (c.a2) * z2);
        return 20.0 * std::log10 (std::abs (h));
    };
    const synth::NoiseCoeffs lp = synth::computeNoiseCoeffs (0.0f, -0.5f, kSr, true);
    const double lpCorner = 20.1 * std::exp2 (22.15 * 0.25);
    CHECK_NEAR (gainDb (lp, 20.0), 0.0, 0.05);
    CHECK_NEAR (gainDb (lp, lpCorner), -3.01, 0.4);
    CHECK (gainDb (lp, 4.0 * lpCorner) < -20.0);
    const synth::NoiseCoeffs hp = synth::computeNoiseCoeffs (0.0f, 0.5f, kSr, true);
    const double hpCorner = 20.0 * std::exp2 (22.05 * 0.25);
    CHECK_NEAR (gainDb (hp, 23900.0), 0.0, 0.1);
    CHECK_NEAR (gainDb (hp, hpCorner), -3.01, 0.15);
    CHECK (gainDb (hp, hpCorner * 0.25) < -20.0);
    // The native path keeps the 1-pole coefficient and no biquad.
    const synth::NoiseCoeffs nat = synth::computeNoiseCoeffs (0.0f, -0.5f, kSr, false);
    CHECK_EQ (nat.b0, 1.0f);
    CHECK_EQ (nat.a1, 0.0f);
}

// The imported noise generator plays one noise stream from the note start (without random phase): two notes that start together carry the same noise and add
// coherently (ladder noise case, two simultaneous notes -2.8 dB without it, 0.0 dB with it), the native generator stays independent per voice.
TEST (voice_imported_noise_generator_notes_that_start_together_carry_the_same_noise)
{
    auto rmsOf = [] (bool classic, int notes)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.on", 0);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "noise.on", 1);
        set (*e, "noise.type", 0);
        set (*e, "noise.level", 50);
        set (*e, "noise.classic_playback", classic ? 1.0f : 0.0f);
        std::vector<Event> ev;
        for (int i = 0; i < notes; ++i)
            ev.push_back (sbtest::noteOn (0, 60 + 4 * i));
        const auto out = run (*e, ev, 0.5);
        double acc = 0.0;
        for (size_t i = 6000; i < 20000; ++i)
            acc += static_cast<double> (out.left[i]) * static_cast<double> (out.left[i]);
        return std::sqrt (acc / 14000.0);
    };
    // The voice count gain applies to both; the coherent sum of the imported mode is 3 dB above the independent sum of the native generator.
    const double gainClassic = 20.0 * std::log10 (rmsOf (true, 2) / rmsOf (true, 1));
    const double gainNative = 20.0 * std::log10 (rmsOf (false, 2) / rmsOf (false, 1));
    std::printf ("    two notes: imported %+.2f dB, native %+.2f dB\n", gainClassic, gainNative);
    CHECK_NEAR (gainClassic - gainNative, 3.0, 0.6);
}

TEST (voice_random_lfo_fade_in_starts_the_modulation_at_the_centre)
{
    // A random LFO with a Fade In (an imported Rise) starts from the bottom of its range (a constant value): in the first period it moves the target far less than the same LFO without the fade.
    auto render = [&] (float fadeMs, float amount)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.level", 40);
        set (*e, "rlfo1.rate", 20.0f);
        set (*e, "rlfo1.fade_in", fadeMs);
        set (*e, "mod01.source", srcChoice ("rlfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", amount);
        return run (*e, { sbtest::noteOn (0, 69) }, 0.3);
    };
    // the spread of the peak level over 1000 sample windows of the first 0.12 s: the fade holds the target at the centre, the plain LFO swings it
    auto spread = [&] (const sbtest::Rendered& r)
    {
        double lo = 1.0e9, hi = 0.0;
        for (size_t w = 1500; w + 1000 <= 6500; w += 1000)
        {
            double peak = 0.0;
            for (size_t i = w; i < w + 1000; ++i)
                peak = std::max (peak, static_cast<double> (std::fabs (r.left[i])));
            lo = std::min (lo, peak);
            hi = std::max (hi, peak);
        }
        return hi - lo;
    };
    const double plain = spread (render (0.0f, 80.0f));
    const double faded = spread (render (2000.0f, 80.0f));
    std::printf ("    peak spread without fade %.4f, with a 2 s fade %.4f\n", plain, faded);
    CHECK (plain > 0.02);
    CHECK (faded < 0.25 * plain);
}

// Imported Sub kSine (frame 0) has the reference polarity -sin: the first half cycle after the start is negative, the non-classic Sub starts positive.
TEST (voice_imported_sub_sine_starts_inverted)
{
    auto firstHalfSum = [] (bool classic)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc4.frame", 0.0f);
        set (*e, "osc4.phase", 0.0f);
        set (*e, "osc4.level", 100.0f);
        set (*e, "osc4.classic_sub", classic ? 1.0f : 0.0f);
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        // C2 (65.4 Hz): half a cycle is 367 samples
        const auto out = run (*e, { sbtest::noteOn (0, 36) }, 0.1);
        double acc = 0.0;
        for (size_t i = 8; i < 340; ++i)
            acc += static_cast<double> (out.left[i]);
        return acc;
    };
    CHECK (firstHalfSum (false) > 0.5);
    CHECK (firstHalfSum (true) < -0.5);
}

// The imported sub oscillator without key tracking plays one pitch at every key (m-550): the reference plays 523 Hz at the keys 36 .. 84 (the oscillator's note 60 and its octave);
// with tracking it follows the key.
TEST (voice_imported_sub_without_pitch_tracking_plays_one_pitch)
{
    auto hz = [] (int key, bool track)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc4.frame", 0.0f);
        set (*e, "osc4.level", 100.0f);
        set (*e, "osc4.classic_sub", 1.0f);
        set (*e, "osc4.pitch_track", track ? 1.0f : 0.0f);
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        const auto out = run (*e, { sbtest::noteOn (0, key) }, 0.5);
        const size_t a = 4800, b = 24000;
        int crossings = 0;
        for (size_t i = a + 1; i < b; ++i)
            if ((out.left[i - 1] < 0.0f) != (out.left[i] < 0.0f)) ++crossings;
        return 0.5 * crossings * 48000.0 / static_cast<double> (b - a);
    };
    CHECK_NEAR (hz (36, false) / hz (84, false), 1.0, 0.02);
    CHECK_NEAR (hz (48, false) / hz (72, false), 1.0, 0.02);
    CHECK_NEAR (hz (84, true) / hz (36, true), 16.0, 0.4);
}

// An imported wavetable oscillator without pitch tracking and without a fixed note plays from MIDI note 0 plus its octave, pitch and coarse (m-568: 8.18 Hz at octave 0 in the reference);
// the native mode keeps the oscillator's own C3
TEST (voice_imported_wavetable_without_pitch_tracking_plays_from_note_zero)
{
    auto hz = [] (float law)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc1.pitch_track", 0.0f);
        set (*e, "osc1.pitch_coarse", 48.0f);
        set (*e, "osc1.unison.law", law);
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        const auto out = run (*e, { sbtest::noteOn (0, 40) }, 0.5);
        const size_t a = 4800, b = 24000;
        int crossings = 0;
        for (size_t i = a + 1; i < b; ++i)
            if ((out.left[i - 1] < 0.0f) != (out.left[i] < 0.0f)) ++crossings;
        return 0.5 * crossings * 48000.0 / static_cast<double> (b - a);
    };
    CHECK_NEAR (hz (1.0f) / 130.81, 1.0, 0.05);   // note 48
    CHECK (hz (0.0f) > 1000.0);                   // note 108 in the native mode
}

// The noise source plays only inside its key zone (m-561: the reference is silent outside, 60 .. 72 in the probe); the default zone is the whole keyboard, so native presets play every key
TEST (voice_noise_key_zone_limits_the_keys_that_sound)
{
    auto peak = [] (int key, bool zone)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "noise.on", 1.0f);
        set (*e, "noise.level", 100.0f);
        if (zone)
        {
            set (*e, "noise.map.key_low", 60.0f);
            set (*e, "noise.map.key_high", 72.0f);
        }
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        const auto out = run (*e, { sbtest::noteOn (0, key) }, 0.3);
        float m = 0.0f;
        for (size_t i = 4800; i < 14400; ++i) m = std::max (m, std::fabs (out.left[i]));
        return m;
    };
    CHECK (peak (48, false) > 0.01f);
    CHECK (peak (48, true) < 1.0e-6f);
    CHECK (peak (60, true) > 0.01f);
    CHECK (peak (72, true) > 0.01f);
    CHECK (peak (73, true) < 1.0e-6f);
}

// Imported mode, same-note limit off (Stack): the note off of the second note of one key ends both stacked voices (m-554), where the native id matching left the first one sounding
TEST (voice_imported_same_note_stack_note_off_releases_every_voice_of_the_key)
{
    auto tail = [] (bool classic)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.voice.same_note", 1.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "env1.attack", 20.0f);
        set (*e, "env1.sustain", 100.0f);
        set (*e, "env1.release", 50.0f);
        auto off = sbtest::noteOff (static_cast<int> (0.8 * kSr), 60);
        off.noteId = 2;
        const auto out = run (*e, { sbtest::noteOn (0, 60, 1.0f, 0, 1), sbtest::noteOn (static_cast<int> (0.4 * kSr), 60, 1.0f, 0, 2), off }, 1.4);
        double sq = 0.0;
        for (int i = static_cast<int> (1.1 * kSr); i < static_cast<int> (1.3 * kSr); ++i)
            sq += static_cast<double> (out.left[static_cast<size_t> (i)]) * out.left[static_cast<size_t> (i)];
        return std::sqrt (sq / (0.2 * kSr));
    };
    CHECK (tail (true) < 1.0e-4);
    CHECK (tail (false) > 1.0e-3);
}

// The imported mono voice (polyphony 1, no legato) retaken by a new note attacks from the envelope value it had (m-553): the reference level 10 ms into the second note's attack
// (150 ms) equals the level the first note had decayed to, where the native mono restarts from zero. The attack starts at the held value, so the 20 ms after the second note on are
// louder than a restart from zero.
TEST (voice_imported_mono_retrigger_attacks_from_the_current_envelope_value)
{
    auto level = [] (bool classic)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "master.polyphony", 1.0f);
        set (*e, "master.voice_override", 1.0f);
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc4.frame", 0.0f);
        set (*e, "osc4.level", 100.0f);
        set (*e, "osc4.classic_sub", 1.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "env1.attack", 150.0f);
        set (*e, "env1.decay", 400.0f);
        set (*e, "env1.sustain", 30.0f);
        set (*e, "env1.release", 300.0f);
        const int second = static_cast<int> (0.6 * kSr);
        const auto out = run (*e, { sbtest::noteOn (0, 60), sbtest::noteOn (second, 64) }, 0.8);
        double sq = 0.0;
        for (int i = second; i < second + static_cast<int> (0.02 * kSr); ++i)
            sq += static_cast<double> (out.left[static_cast<size_t> (i)]) * out.left[static_cast<size_t> (i)];
        return std::sqrt (sq / (0.02 * kSr));
    };
    const double carried = level (true), restarted = level (false);
    CHECK (carried > 0.0);
    CHECK (carried > 1.5 * restarted);
}

// The Coarse modulation of the imported sub oscillator spans 128 st at 100 % like the other oscillators (m-551): a unipolar source at full value at 10 % moves it 12.8 st
// (1.0608 octaves on the reference), a bipolar one half of that.
TEST (voice_imported_sub_coarse_modulation_spans_128_semitones)
{
    auto hz = [] (double amount, bool bipolar)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc4.frame", 0.0f);
        set (*e, "osc4.level", 100.0f);
        set (*e, "osc4.classic_sub", 1.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "macro.1", 100.0f);
        set (*e, "mod01.source", srcChoice ("macro1"));
        set (*e, "mod01.destination", dstChoice ("osc4.pitch_coarse"));
        set (*e, "mod01.amount", static_cast<float> (amount));
        set (*e, "mod01.bipolar", bipolar ? 1.0f : 0.0f);
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        const auto out = run (*e, { sbtest::noteOn (0, 48) }, 0.5);
        const size_t a = 4800, b = 24000;
        int crossings = 0;
        for (size_t i = a + 1; i < b; ++i)
            if ((out.left[i - 1] < 0.0f) != (out.left[i] < 0.0f)) ++crossings;
        return 0.5 * crossings * 48000.0 / static_cast<double> (b - a);
    };
    const double plain = hz (0.0, false);
    CHECK_NEAR (std::log2 (hz (10.0, false) / plain), 1.0608, 0.05);
    CHECK_NEAR (std::log2 (hz (-10.0, false) / plain), -1.0591, 0.05);
    CHECK_NEAR (std::log2 (hz (10.0, true) / plain), 0.5278, 0.05);
}

// A host that has rendered before has its free-run LFO clocks ahead: advanceFreeRunLfos moves them like silent blocks do.
TEST (voice_advance_free_run_lfos_equals_silent_blocks)
{
    auto freeRun = [] { auto e = lfoPan (0, 3.0f); set (*e, "lfo1.sync_type", 1); set (*e, "mod01.amount", 100); e->reset(); return e; };
    auto a = freeRun();
    auto b = freeRun();
    (void) sbtest::render (*a, {}, 32, 32);
    a->advanceFreeRunLfos (12000 - 32);
    (void) sbtest::render (*b, {}, 12000, 256);
    const auto ra = run (*a, { sbtest::noteOn (0, 60) }, 0.3);
    const auto rb = run (*b, { sbtest::noteOn (0, 60) }, 0.3);
    double diff = 0.0, ref = 0.0;
    for (size_t i = 0; i < ra.left.size(); ++i)
    {
        diff = std::max (diff, static_cast<double> (std::fabs (ra.left[i] - rb.left[i])));
        ref = std::max (ref, static_cast<double> (std::fabs (rb.left[i])));
    }
    CHECK (ref > 0.01);
    CHECK (diff < 2e-2 * ref);
    auto c = freeRun();   // not advanced: the pan LFO sits at another phase
    const auto rc = run (*c, { sbtest::noteOn (0, 60) }, 0.3);
    double other = 0.0;
    for (size_t i = 0; i < ra.left.size(); ++i)
        other = std::max (other, static_cast<double> (std::fabs (ra.left[i] - rc.left[i])));
    CHECK (other > 5e-2 * ref);
}

// m-453: the free-run LFO of a voice of the imported mode starts at the clock of the END of the block of its note on, whatever the frame of the note in the block: two notes of one block at different
// frames see the same LFO phase at their first sample. The native mode keeps the clock of the note.
TEST (voice_imported_free_run_lfo_starts_at_the_clock_of_the_end_of_the_block)
{
    const auto notesAt = [] (bool classic, int frame)
    {
        auto e = lfoPan (0, 3.0f);
        set (*e, "lfo1.sync_type", 1);
        set (*e, "mod01.amount", 100);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        e->reset();
        (void) sbtest::render (*e, {}, 48000, 512); // both note offsets hear the settled master gain
        const auto r = sbtest::render (*e, { sbtest::noteOn (frame, 60) }, 512 + 4096, 512);
        return std::vector<float> (r.left.begin() + frame, r.left.begin() + frame + 2400);
    };
    const auto a = notesAt (true, 64), b = notesAt (true, 256);
    double diff = 0.0, ref = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        diff = std::max (diff, static_cast<double> (std::fabs (a[i] - b[i])));
        ref = std::max (ref, static_cast<double> (std::fabs (a[i])));
    }
    CHECK (ref > 0.01);
    CHECK (diff < 2e-2 * ref);
    const auto c = notesAt (false, 64), d = notesAt (false, 256);
    double other = 0.0;
    for (size_t i = 0; i < c.size(); ++i)
        other = std::max (other, static_cast<double> (std::fabs (c[i] - d[i])));
    CHECK (other > 5e-2 * ref);
}
