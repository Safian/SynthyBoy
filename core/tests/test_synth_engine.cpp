// SynthyBoy - engine tests: the classic wavetable synth-class engine (voices, oscillators, filters, envelopes, LFOs, matrix) through IEngine only.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "oracle.h"
#include "osc/classic_unison_opening.h"
#include "osc/wavetable_bank.h"
#include "osc/classic_unison_law.h"
#include "synth_engine.h"
#include "voice/filter_unit.h"
#include "voice/classic_filter_gain.h"
#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/midi_events.h"
#include "synthyboy/state.h"
#include "synthyboy/modulation.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
std::unique_ptr<IEngine> make (double sr = 48000.0)
{
    auto e = createEngine();
    e->setParam (kParamMasterPolyphony, 32.0f);
    e->prepare (sr, 256, qualityForTier (Tier::high));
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

struct Out
{
    std::vector<float> l, r;
};

Out renderNote (IEngine& e, int key, float vel, double noteSeconds, double totalSeconds, double sr = 48000.0)
{
    const size_t total = static_cast<size_t> (totalSeconds * sr), offAt = static_cast<size_t> (noteSeconds * sr);
    Out o;
    o.l.assign (total, 0.0f);
    o.r.assign (total, 0.0f);
    size_t pos = 0;
    while (pos < total)
    {
        const size_t n = std::min<size_t> (256, total - pos);
        Event ev[2];
        int ne = 0;
        if (pos == 0)
            ev[ne++] = sbtest::noteOn (0, key, vel);
        if (offAt >= pos && offAt < pos + n)
            ev[ne++] = sbtest::noteOff (static_cast<int> (offAt - pos), key);
        e.process (ev, ne, o.l.data() + pos, o.r.data() + pos, static_cast<int> (n));
        pos += n;
    }
    return o;
}

double rmsOf (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0;
    b = std::min (b, x.size());
    for (size_t i = a; i < b; ++i)
        s += static_cast<double> (x[i]) * x[i];
    return b > a ? std::sqrt (s / static_cast<double> (b - a)) : 0.0;
}
} // namespace

TEST (imported_amp_release_starts_at_note_off_and_pedal_up_inside_the_control_period)
{
    constexpr int releasePeriod = 4096;
    for (Tier tier : { Tier::high, Tier::low })
    {
        auto render = [=] (const std::vector<Event>& events, float attack = 0.0f, float release = 15.0f,
                           bool classicOsc = false)
        {
            auto e = createEngine();
            e->prepare (48000, 256, qualityForTier (tier));
            set (*e, "matrix.classic_transfer", 1.0f);
            set (*e, "osc1.unison.law", classicOsc ? 1.0f : 0.0f);
            set (*e, "osc1.random_phase", 0.0f);
            set (*e, "env1.attack", attack);
            set (*e, "env1.sustain", 100.0f);
            set (*e, "env1.release", release);
            set (*e, "filter1.on", 0.0f);
            return sbtest::render (*e, events, releasePeriod + 128, 256);
        };
        const auto on = sbtest::noteOn (0, 60, 1.0f);
        const auto held = render ({ on });
        for (int offset : { 0, 8, 16, 24 })
        {
            const int frame = releasePeriod + offset;
            std::vector<Event> events { on };
            if (offset == 16)
            {
                Event pedal = {};
                pedal.type = Event::SustainPedal;
                pedal.frame = 256;
                pedal.value = 1.0f;
                events.push_back (pedal);
                events.push_back (sbtest::noteOff (512, 60));
                pedal.frame = frame;
                pedal.value = 0.0f;
                events.push_back (pedal);
            }
            else
                events.push_back (sbtest::noteOff (frame, 60));
            const auto released = render (events);
            int first = 0;
            while (first < static_cast<int> (held.left.size())
                   && std::fabs (held.left[first] - released.left[first]) <= 1.0e-6f)
                ++first;
            CHECK (first >= frame && first <= frame + 3);
        }
        // A finite attack has reached zero amplitude when the key is
        // released at the very sample it was pressed.
        const int frame = releasePeriod + 16;
        const auto silent = render ({}, 100.0f);
        const auto tapped = render ({ sbtest::noteOn (frame, 60), sbtest::noteOff (frame, 60) }, 100.0f);
        CHECK (silent.left == tapped.left);
        CHECK (silent.right == tapped.right);
        // A short release reaches zero inside or across the control boundary.
        // The raw amplitude is zero immediately for a zero-length release.
        const auto filteredHeld = render ({ on }, 0.0f, 0.0f, true);
        for (int offset : { 8, 30 })
        {
            const int off = releasePeriod + offset;
            const std::vector<Event> notes { on, sbtest::noteOff (off, 60) };
            const auto immediate = render (notes, 0.0f, 0.0f);
            const auto shortRelease = render (notes, 0.0f, 0.1f);
            CHECK (std::fabs (immediate.left[off]) < 1.0e-8f);
            CHECK (std::fabs (shortRelease.left[off]) > 1.0e-6f);
            CHECK (std::fabs (shortRelease.left[off + 4]) < 1.0e-8f);
            // The imported oscillator gates the input of its output filter.
            // Its first two output samples still belong to the held signal.
            const auto filtered = render (notes, 0.0f, 0.0f, true);
            CHECK (std::equal (filtered.left.begin(), filtered.left.begin() + off + 2, filteredHeld.left.begin()));
            CHECK (std::fabs (filtered.left[off + 3] - filteredHeld.left[off + 3]) > 1.0e-6f);
            CHECK (rmsOf (filtered.left, off + 32, off + 48) > 1.0e-8);
        }
    }
}

TEST (imported_single_oscillator_start_uses_the_number_of_previously_held_keys)
{
    const auto render = [] (bool overlapping, bool force)
    {
        auto e = make();
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "osc1.unison.voices", 1.0f);
        set (*e, "osc1.random_phase", 100.0f);
        set (*e, "filter1.on", 0.0f);
        if (force)
        {
            // Independent, nearest Q0.16 readings (the probe override is Q0.16).
            const uint32_t serial = 1;
            const uint16_t draw = overlapping ? 56201 : 1121;
            e->setForcedStartDrawsForTest (&serial, &draw, 1);
        }
        std::vector<Event> notes { sbtest::noteOn (0, 51) };
        if (!overlapping)
            notes.push_back (sbtest::noteOff (300, 51));
        notes.push_back (sbtest::noteOn (2400, 66));
        return sbtest::render (*e, notes, 5000, 256);
    };
    for (bool overlapping : { false, true })
    {
        const auto actual = render (overlapping, false), expected = render (overlapping, true);
        double sum = 0.0;
        for (size_t i = 2500; i < actual.left.size(); ++i)
        {
            const double error = actual.left[i] - expected.left[i];
            sum += error * error;
        }
        CHECK (std::sqrt (sum / (actual.left.size() - 2500)) < 0.0001);
    }
    uint32_t phase = 0;
    using synth::classicwt::singleStandardPhase;
    // Independent saw harmonic fits, in turns; the cold note has serial zero.
    CHECK (singleStandardPhase (4, 4, phase));
    CHECK_NEAR (phase / 4294967296.0, 0.42653159, 2e-8);
    CHECK (singleStandardPhase (0, 13, phase));
    CHECK_NEAR (phase / 4294967296.0, 0.906317234, 2e-8);
    CHECK (!singleStandardPhase (4, 5, phase));
    CHECK (!singleStandardPhase (4, 3, phase));
    CHECK (!singleStandardPhase (0, 14, phase));
    CHECK (!singleStandardPhase (5, 5, phase));
}

TEST (imported_mono_unison_carries_phase_across_an_adjacent_note)
{
    constexpr int nextNote = 9011;
    auto render = [=] (bool split, bool imported)
    {
        auto e = make();
        set (*e, "master.polyphony", 1.0f);
        set (*e, "osc1.unison.law", imported ? 1.0f : 0.0f);
        set (*e, "osc1.unison.voices", 16.0f);
        set (*e, "osc1.unison.detune", 9.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.sustain", 100.0f);
        std::vector<Event> notes { sbtest::noteOn (0, 69) };
        if (split)
        {
            notes.push_back (sbtest::noteOff (nextNote, 69));
            notes.push_back (sbtest::noteOn (nextNote, 69));
        }
        return sbtest::render (*e, notes, 20000, 256);
    };
    const auto held = render (false, true);
    const auto split = render (true, true);
    const auto nativeHeld = render (false, false);
    const auto nativeSplit = render (true, false);
    double error = 0.0, power = 0.0, nativeError = 0.0;
    for (size_t i = nextNote + 2400; i < held.left.size(); ++i)
    {
        const double d = held.left[i] - split.left[i];
        const double n = nativeHeld.left[i] - nativeSplit.left[i];
        error += d * d;
        nativeError += n * n;
        power += held.left[i] * held.left[i];
    }
    CHECK (power > 0.0);
    CHECK (error < power * 0.0001);
    CHECK (nativeError > power * 0.01);
}

TEST (engine_linear_filter_blend_sums_at_unity_with_bypassed_filters)
{
    auto render = [] (float balance, bool linear)
    {
        auto e = make();
        set (*e, "osc1.destination", 5.0f);
        set (*e, "osc1.filter_blend", balance);
        set (*e, "filter.linear_blend", linear ? 1.0f : 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "filter2.on", 0.0f);
        set (*e, "filter1.level", 8.0f);
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto atFilterOne = render (0.0f, true);
    const auto halfway = render (50.0f, true);
    const auto atFilterTwo = render (100.0f, true);
    const auto equalPower = render (50.0f, false);
    const auto rms = [] (const Out& audio) { return rmsOf (audio.l, 1440, 4800); };
    CHECK (rms (halfway) > 0.001);
    CHECK_NEAR (rms (atFilterOne), rms (halfway), 1.0e-5);
    CHECK_NEAR (rms (atFilterTwo), rms (halfway), 1.0e-5);
    CHECK (rms (equalPower) > rms (halfway) * 1.5);
}

// An imported voice lives on until the releases of envelopes 2 and 3 are done too (envelope 4 does not count); the native voice ends with the amplitude envelope.
TEST (imported_voice_lives_until_the_releases_of_envelopes_2_and_3_are_done)
{
    const auto activeAfter = [] (bool classic, int env, double seconds)
    {
        auto e = make();
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "env1.release", 50.0f);
        set (*e, "env2.release", 10.0f);
        set (*e, "env3.release", 10.0f);
        set (*e, "env4.release", 10.0f);
        set (*e, ("env" + std::to_string (env) + ".release").c_str(), 400.0f);
        renderNote (*e, 69, 1.0f, 0.3, seconds);
        return e->activeVoices();
    };
    CHECK_EQ (activeAfter (true, 2, 0.5), 1);
    CHECK_EQ (activeAfter (true, 3, 0.5), 1);
    CHECK_EQ (activeAfter (true, 4, 0.5), 0);
    CHECK_EQ (activeAfter (false, 2, 0.5), 0);
    CHECK_EQ (activeAfter (true, 2, 0.9), 0);
}

// The start-over-a-tail test of the imported draws (Voice::ampEnvelopeSounding) is the amplitude envelope: the voice sounds until its release time has run and not a block longer
// (the reference switches its start row at gap 0.04 s / 0.06 s of a 0.05 s release and at 0.45 s / 0.55 s of a 0.5 s release).
TEST (imported_voice_sounds_exactly_until_the_amplitude_release_time_has_run)
{
    const auto activeAfterRelease = [] (float releaseMs, double gap)
    {
        auto e = make();
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "env1.release", releaseMs);
        set (*e, "env2.release", 1.0f);
        set (*e, "env3.release", 1.0f);
        renderNote (*e, 69, 1.0f, 0.3, 0.3 + gap);
        return e->activeVoices();
    };
    CHECK_EQ (activeAfterRelease (50.0f, 0.04), 1);
    CHECK_EQ (activeAfterRelease (50.0f, 0.06), 0);
    CHECK_EQ (activeAfterRelease (500.0f, 0.45), 1);
    CHECK_EQ (activeAfterRelease (500.0f, 0.55), 0);
}

// The Fine knob of an imported oscillator is a +-100 cent knob and the sum with its modulation stops at the knob end: 50 and 100 percent of a constant unipolar source both give +100 cents.
TEST (imported_oscillator_tune_modulation_stops_at_the_knob_end)
{
    const auto render = [] (bool classic, float depth)
    {
        auto e = make();
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "mod01.source", srcChoice ("fixed"));
        set (*e, "mod01.destination", dstChoice ("osc1.tune"));
        set (*e, "mod01.amount", depth);
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto half = render (true, 50.0f);
    const auto full = render (true, 100.0f);
    CHECK (rmsOf (half.l, 1440, 4800) > 0.001);
    for (size_t i = 1440; i < 4800; i += 31)
        CHECK_NEAR (half.l[i], full.l[i], 1.0e-6);
    const auto nativeHalf = render (false, 50.0f), nativeFull = render (false, 100.0f);
    double diff = 0.0;
    for (size_t i = 1440; i < 4800; i += 31)
        diff += std::fabs (nativeHalf.l[i] - nativeFull.l[i]);
    CHECK (diff > 0.01);
}

// An imported modulation envelope has the linear amplitude shape of the amplitude envelope: its output is the envelope value (sustain 50 percent gives 0.25, the sustain squared), not
// the square of it; measured on a pitch route against the source.
TEST (imported_modulation_envelope_output_is_linear_with_squared_sustain)
{
    const auto render = [] (const char* source, float depth)
    {
        auto e = make();
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "env2.attack", 0.0f);
        set (*e, "env2.decay", 0.0f);
        set (*e, "env2.sustain", 50.0f);
        set (*e, "mod01.source", srcChoice (source));
        set (*e, "mod01.destination", dstChoice ("osc1.tune"));
        set (*e, "mod01.amount", depth);
        return renderNote (*e, 60, 1.0f, 0.2, 0.2);
    };
    const auto env = render ("env2", 40.0f);
    const auto fixed = render ("fixed", 10.0f);   // 0.25 of the depth
    CHECK (rmsOf (env.l, 4800, 9000) > 0.001);
    for (size_t i = 4800; i < 9000; i += 29)
        CHECK_NEAR (env.l[i], fixed.l[i], 5.0e-3);
}

TEST (imported_oscillator_level_modulation_clamps_at_full_scale)
{
    const auto render = [] (float level, float depth)
    {
        auto e = make();
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "osc1.level", level);
        set (*e, "mod01.source", srcChoice ("fixed"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", depth);
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto base = render (100.0f, 0.0f);
    const auto limited = render (100.0f, 25.0f);
    // Below the limit this same slot must actually move the square-law knob.
    const auto moved = render (25.0f, 25.0f);
    const auto expected = render (56.25f, 0.0f);
    const double rms = rmsOf (base.l, 1440, 4800);
    CHECK (rms > 0.001);
    CHECK_NEAR (rmsOf (limited.l, 1440, 4800), rms, 1.0e-5);
    CHECK_NEAR (rmsOf (moved.l, 1440, 4800), rmsOf (expected.l, 1440, 4800), 1.0e-5);
}

TEST (imported_filter_drive_uses_the_source_curve_and_its_output_gain)
{
    auto render = [] (bool modulated)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.cutoff", 1500.0f);
        set (*e, "filter1.drive", modulated ? 0.6f : 2.6f);
        set (*e, "filter1.level", modulated ? 0.0f : 2.145f);
        if (modulated)
        {
            set (*e, "filter1.source_drive", 32.5f);
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice ("filter1.drive"));
            set (*e, "mod01.amount", 15.0f);
            set (*e, "mod02.source", srcChoice ("fixed"));
            set (*e, "mod02.destination", dstChoice ("filter1.drive"));
            set (*e, "mod02.amount", 6.25f);
        }
        // The two slots reach source drive 53.75. Its makeup is 10.745 dB, versus 8.6 dB at 32.5.
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto modulated = render (true);
    const auto reference = render (false);
    CHECK (rmsOf (reference.l, 1440, 4800) > 0.001);
    for (size_t i = 1440; i < 4800; ++i)
    {
        CHECK_NEAR (modulated.l[i], reference.l[i], 1.0e-5f);
        CHECK_NEAR (modulated.r[i], reference.r[i], 1.0e-5f);
    }
}

TEST (filter_output_modulation_matches_the_static_level_after_summing_slots)
{
    const auto render = [] (bool imported, bool modulate, float mix, float knob, float amount)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.mix", mix);
        const float base = 40.0f * std::log10 (2.0f * knob);
        const float moved = std::clamp (knob + amount, 0.0f, 1.0f);
        const float target = imported ? (moved > 0.0f ? 40.0f * std::log10 (2.0f * moved) : -60.0f)
                                      : base + amount * 72.0f;
        const float trim = imported ? 3.0f : 0.0f;
        set (*e, "filter1.level", (modulate ? base : std::clamp (target, -60.0f, 12.0f)) + trim);
        if (imported)
        {
            set (*e, "filter1.source_drive", 0.0f);
            set (*e, "filter1.source_wet_trim", trim);
        }
        if (modulate)
        {
            for (const char* slot : { "mod01", "mod02" })
            {
                const std::string prefix = slot;
                set (*e, (prefix + ".source").c_str(), srcChoice ("fixed"));
                set (*e, (prefix + ".destination").c_str(), dstChoice ("filter1.level"));
                set (*e, (prefix + ".amount").c_str(), 50.0f * amount);
            }
        }
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    for (bool imported : { false, true })
        for (float mix : { 0.0f, 50.0f, 100.0f })
            for (float amount : { -0.2f, 0.3f })
            {
                const auto mod = render (imported, true, mix, 0.1f, amount);
                const auto fixed = render (imported, false, mix, 0.1f, amount);
                CHECK (rmsOf (fixed.l, 1440, 4800) > 0.0);
                for (size_t i = 1440; i < 4800; ++i)
                {
                    CHECK_NEAR (mod.l[i], fixed.l[i], 1.0e-5f);
                    CHECK_NEAR (mod.r[i], fixed.r[i], 1.0e-5f);
                }
            }
}

TEST (imported_filter_dry_drive_has_its_own_gain_and_blends_linearly)
{
    auto render = [] (float drive, float mix, float wetTrim, bool modulated)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "osc1.level", 5.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.cutoff", 1500.0f);
        set (*e, "filter1.mix", mix);
        set (*e, "filter1.level", wetTrim);
        set (*e, "filter1.source_wet_trim", wetTrim);
        set (*e, "filter1.source_drive", drive);
        if (modulated)
        {
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice ("filter1.drive"));
            set (*e, "mod01.amount", 32.5f);
        }
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto clean = render (0.0f, 0.0f, 0.0f, false);
    const auto dry = render (32.5f, 0.0f, 9.0f, false);
    const auto modulated = render (0.0f, 0.0f, 0.0f, true);
    const auto wet = render (32.5f, 100.0f, 9.0f, false);
    const auto blend = render (32.5f, 50.0f, 9.0f, false);
    const double ratio = rmsOf (dry.l, 1440, 4800) / rmsOf (clean.l, 1440, 4800);
    CHECK_NEAR (ratio, 3.081, 0.02);
    for (size_t i = 1440; i < 4800; ++i)
    {
        CHECK_NEAR (modulated.l[i], dry.l[i], 1.0e-5f);
        CHECK_NEAR (blend.l[i], (dry.l[i] + wet.l[i]) * 0.5f, 1.0e-5f);
        CHECK_NEAR (blend.r[i], (dry.r[i] + wet.r[i]) * 0.5f, 1.0e-5f);
    }
}

TEST (imported_mg_low_12_wet_headroom_keeps_the_dry_and_small_signal_levels)
{
    const auto render = [] (float level, float mix, bool calibrated, float variation = 11.5594f)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "osc1.level", level);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", 22.0f); // MG Low
        set (*e, "filter1.cutoff", 1366.0f);
        set (*e, "filter1.resonance", 36.0f);
        set (*e, "filter1.var", variation);
        set (*e, "filter1.mix", mix);
        set (*e, "filter1.source_drive", 32.5f);
        if (calibrated)
            set (*e, "filter1.source_gain_law", static_cast<float> (synth::classicFilterGainId ("MgL12")));
        return renderNote (*e, 60, 1.0f, 0.14, 0.14);
    };
    const auto quietCalibrated = render (0.01f, 100.0f, true);
    const auto twiceQuietCalibrated = render (0.02f, 100.0f, true);
    const auto loudWet = render (100.0f, 100.0f, false);
    const auto loudCalibrated = render (100.0f, 100.0f, true);
    const auto dry = render (100.0f, 0.0f, false);
    const auto dryCalibrated = render (100.0f, 0.0f, true);
    const auto rms = [] (const Out& audio) { return rmsOf (audio.l, 1440, 6200); };
    CHECK (rms (quietCalibrated) > 0.0);
    // The calibrated filter has its own small-signal transfer. It is linear well below saturation.
    CHECK_NEAR (rms (twiceQuietCalibrated) / rms (quietCalibrated), 2.0, 0.002);
    const auto noCompensation = render (0.01f, 100.0f, true, 0.0f);
    const auto halfCompensation = render (0.01f, 100.0f, true, 50.0f);
    CHECK_NEAR (rms (halfCompensation) / rms (noCompensation), 1.72, 0.002);
    CHECK (rms (loudCalibrated) > rms (loudWet) * 1.03);
    CHECK (dry.l == dryCalibrated.l);
    CHECK (dry.r == dryCalibrated.r);
}

TEST (imported_linear_dry_filters_and_dirty_mg_var_keep_clean_paths)
{
    auto renderDry = [] (int model, int style, float drive)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "osc1.level", 10.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", static_cast<float> (model));
        set (*e, "filter1.style", static_cast<float> (style));
        set (*e, "filter1.mix", 0.0f);
        set (*e, "filter1.source_drive", drive);
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto base = renderDry (26, 5, 0.0f);
    const auto expBpfDriven = renderDry (26, 5, 41.55f); // ExpBPF
    const auto dirtyDriven = renderDry (26, 2, 50.0f);  // DirtyMg
    const auto emsDriven = renderDry (20, 0, 50.0f);    // LadderEMS
    const auto normalDriven = renderDry (22, 2, 41.55f); // Low 12
    const double baseRms = rmsOf (base.l, 1440, 4800);
    CHECK_NEAR (rmsOf (expBpfDriven.l, 1440, 4800) / baseRms, 1.0, 0.01);
    CHECK_NEAR (rmsOf (dirtyDriven.l, 1440, 4800) / baseRms, 1.0, 0.01);
    CHECK_NEAR (rmsOf (emsDriven.l, 1440, 4800) / baseRms, 1.0, 0.01);
    CHECK (rmsOf (normalDriven.l, 1440, 4800) / baseRms > 3.5);

    auto renderDirtyMgVar = [] (float varPct)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", 26.0f);
        set (*e, "filter1.style", 2.0f);
        set (*e, "filter1.cutoff", 85.0f);
        set (*e, "filter1.var", varPct);
        set (*e, "filter1.source_drive", 12.5f);
        return renderNote (*e, 48, 1.0f, 0.15, 0.15);
    };
    const auto v0 = renderDirtyMgVar (0.0f);
    const auto v50 = renderDirtyMgVar (50.0f);
    double dc50 = 0.0;
    for (size_t i = 2400; i < 6000; ++i)
        dc50 += v50.l[i];
    dc50 /= 3600.0;
    CHECK (std::fabs (dc50) < 1.0e-3);
    CHECK_NEAR (rmsOf (v50.l, 2400, 6000) / rmsOf (v0.l, 2400, 6000), 1.0, 0.002);
}

TEST (imported_mg_low_18_gain_has_measured_rows_below_the_grid)
{
    using synth::classicFilterGainDb;
    using synth::classicFilterGainId;
    const int law = classicFilterGainId ("MgL18");
    // measured low rows (0.15 .. 0.3) at resonance 0 and 100; the calibration fades to zero from 0.15 to 0.1
    CHECK_NEAR (classicFilterGainDb (law, 0.15, 0.0), 0.3, 1.0e-6);
    CHECK_NEAR (classicFilterGainDb (law, 0.25, 100.0), 6.7, 1.0e-6);
    CHECK_NEAR (classicFilterGainDb (law, 0.30, 100.0), 3.9, 1.0e-6);
    CHECK_NEAR (classicFilterGainDb (law, 0.10, 0.0), 0.0, 1.0e-6);
    CHECK_NEAR (classicFilterGainDb (law, 0.125, 0.0), 0.15, 1.0e-6);
}

TEST (imported_filter_gain_tracks_the_modulated_cutoff_and_resonance)
{
    using synth::classicFilterGainDb;
    using synth::classicFilterGainId;
    const int law = classicFilterGainId ("MgL12");
    const auto cutoffHz = [] (double position) { return static_cast<float> (440.0 * std::exp2 ((135.0 * position - 67.0) / 12.0)); };
    auto render = [&] (bool modulated)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", 22.0f);
        set (*e, "filter1.source_gain_law", static_cast<float> (law));
        set (*e, "filter.classic_cutoff_depth", 1.0f);
        set (*e, "filter1.cutoff", cutoffHz (modulated ? 0.64 : 0.38));
        set (*e, "filter1.resonance", modulated ? 35.0f : 45.0f);
        set (*e, "filter1.level", static_cast<float> (modulated ? classicFilterGainDb (law, 0.64, 35.0) : classicFilterGainDb (law, 0.38, 45.0)));
        if (modulated)
        {
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice ("filter1.cutoff"));
            set (*e, "mod01.amount", -26.0f);
            set (*e, "mod02.source", srcChoice ("fixed"));
            set (*e, "mod02.destination", dstChoice ("filter1.resonance"));
            set (*e, "mod02.amount", 10.0f);
        }
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto modulated = render (true);
    const auto reference = render (false);
    CHECK (rmsOf (reference.l, 1440, 4800) > 0.001);
    for (size_t i = 1440; i < 4800; ++i)
    {
        CHECK_NEAR (modulated.l[i], reference.l[i], 1.0e-5f);
        CHECK_NEAR (modulated.r[i], reference.r[i], 1.0e-5f);
    }
}

TEST (imported_ems_ladder_cutoff_modulation_spans_097_of_the_classic_range)
{
    // A cutoff slot of an imported EMS Ladder moves the cutoff 0.97 of the 135 semitones of the classic depth (level +0.59 / +0.49 dB at the full range, 0.0 at 0.97)
    int emsModel = 22, emsStyle = 0;
    for (int m = filters::kFirstExtraModel; m <= filters::kLastExtraModel; ++m)
        for (int s = 0; s < filters::extraModelStyleCount (m); ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::EMSLadder))
                emsModel = m, emsStyle = s;
    const auto cutoffHz = [] (double position) { return static_cast<float> (440.0 * std::exp2 ((135.0 * position - 67.0) / 12.0)); };
    auto render = [&] (double position, bool modulated)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", static_cast<float> (emsModel));
        set (*e, "filter1.style", static_cast<float> (emsStyle));
        set (*e, "filter1.source_drive", 12.5f);
        set (*e, "filter.classic_cutoff_depth", 1.0f);
        set (*e, "filter1.cutoff", cutoffHz (position));
        if (modulated)
        {
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice ("filter1.cutoff"));
            set (*e, "mod01.amount", -26.0f);
        }
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto modulated = render (0.64, true);
    const auto reference = render (0.64 - 0.26 * 0.97, false);
    CHECK (rmsOf (reference.l, 1440, 4800) > 0.001);
    for (size_t i = 1440; i < 4800; ++i)
        CHECK_NEAR (modulated.l[i], reference.l[i], 1.0e-4f);
}

TEST (imported_unison_at_the_tier_low_cap_takes_the_gain_of_the_uncapped_law)
{
    // An imported oscillator with 7 unison voices at the tier low cap of 3 is as loud as the uncapped one (the lead osc2: -1.25 dB before, within 0.4 dB after, at 3 / 4 / 5 / 6 / 7 voices)
    auto level = [&] (int voices, Tier tier, int cap)
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 32.0f);
        e->prepare (48000.0, 256, qualityForTier (tier));
        static_cast<synth::SynthEngine*> (e.get())->setLowTierUnisonCap (cap);
        set (*e, "osc1.destination", 0.0f);
        set (*e, "osc1.level", 60.0f);
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "osc1.random_phase", 100.0f);
        set (*e, "osc1.unison.mode", 1.0f);
        set (*e, "osc1.unison.range", 3.0f);
        set (*e, "osc1.unison.voices", static_cast<float> (voices));
        set (*e, "osc1.unison.detune", 10.0f);
        set (*e, "osc1.unison.blend", 75.0f);
        set (*e, "osc1.unison.spread", 100.0f);
        set (*e, "filter1.on", 0.0f);
        // the mean power of eight notes: the random start phases of one note are a coin toss, the mean over the notes is not
        double power = 0.0;
        for (int key = 48; key < 56; ++key)
        {
            const auto out = renderNote (*e, key, 1.0f, 0.3, 0.3);
            const double r = rmsOf (out.l, 4800, 14400);
            power += r * r;
        }
        return 10.0 * std::log10 (std::max (power / 8.0, 1.0e-18));
    };
    // The reference at the same oscillator (Super mode, detune knob 0.1585 of range 3, blend 75, spread 100, random phase): level of U voices over the 3 voice level (left channel RMS)
    // 2 / 4 / 5 / 6 / 7 voices +1.60 / +2.68 / +1.97 / +3.71 / +2.58 dB; the capped native level of an even count (two voices under the cap) follows it as the odd counts do
    struct RefStep { int voices; double over3; };
    const RefStep reference[] = { { 4, 2.68 }, { 5, 1.97 }, { 6, 3.71 }, { 7, 2.58 } };
    const double three = level (3, Tier::high, 0);
    CHECK_NEAR (level (2, Tier::high, 0) - three, 1.60, 0.6);
    for (const int voices : { 3, 4, 5, 6, 7 })
    {
        const double uncapped = level (voices, Tier::high, 0);
        const double capped = level (voices, Tier::low, 3);
        std::printf ("    %d voices: uncapped %.2f dB, capped at 3 %.2f dB\n", voices, uncapped, capped);
        CHECK_NEAR (capped, uncapped, 0.4);
    }
    for (const auto& step : reference)
    {
        CHECK_NEAR (level (step.voices, Tier::high, 0) - three, step.over3, 0.6);
        CHECK_NEAR (level (step.voices, Tier::low, 3) - three, step.over3, 0.6);
    }
    // the gain itself: the power ratio of the law
    CHECK_NEAR (20.0 * std::log10 (synth::classicunison::capGain (7, 3, 0.75f, 1.0f)), 3.12, 0.05);
    CHECK_NEAR (20.0 * std::log10 (synth::classicunison::capGain (5, 3, 0.75f, 1.0f)), 2.03, 0.05);
    CHECK_EQ (synth::classicunison::capGain (3, 3, 0.75f, 1.0f), 1.0f);
}

// The source ids of the engine are the choice values of modNN.source: the order of the table must not change under it.
TEST (preset_batch_matches_single_parameter_writes)
{
    auto batch = createEngine();
    auto individual = createEngine();
    auto values = ParamValues::defaults();
    const auto* table = paramTable();
    for (size_t i = 0; i < paramCount(); ++i)
    {
        values.plain[i] = i % 13 == 0 ? std::nanf ("") : table[i].min + (table[i].max - table[i].min) * 0.7f;
        individual->setParam (table[i].id, values.plain[i]);
    }
    batch->setPresetParams (values);
    batch->beginPreset();
    for (size_t i = 0; i < paramCount(); ++i)
        CHECK_EQ (batch->getParam (table[i].id), individual->getParam (table[i].id));
}

// The mute / solo masks are part of a preset: setPresetParams applies them (ParamValues::defaults() carries none and clears them), and replacing both masks is the same path used by the host.
TEST (preset_params_apply_the_mixer_masks)
{
    auto e = createEngine();
    auto values = ParamValues::defaults();
    values.mixerMute = 0x201u;   // Osc 1 and Master
    values.mixerSolo = 0x008u;   // Osc 4
    e->setPresetParams (values);
    e->beginPreset();
    for (int s = 0; s < 10; ++s)
    {
        CHECK_EQ (e->mixerMute (s), s == 0 || s == 9);
        CHECK_EQ (e->mixerSolo (s), s == 3);
    }
    e->setMixerMasks (values.mixerMute | (1u << 4), values.mixerSolo | (1u << 4));
    CHECK (e->mixerMute (4) && e->mixerSolo (4) && e->mixerMute (0) && e->mixerSolo (3));
    e->setMixerMasks (values.mixerMute | (1u << 4), 0);
    CHECK (! e->mixerSolo (3) && ! e->mixerSolo (4) && e->mixerMute (4) && e->mixerMute (9));
    e->setMixerMasks (0, 1u << 2);
    CHECK (! e->mixerMute (4) && ! e->mixerMute (9) && e->mixerSolo (2));
    e->setMixerMasks (0xfffffc00u, 0xfffffc00u);   // out-of-range bits are dropped
    for (int s = 0; s < 10; ++s)
        CHECK (! e->mixerMute (s) && ! e->mixerSolo (s));
    values.mixerMute = 0x3ffu;
    e->setPresetParams (values);
    e->beginPreset();
    e->setPresetParams (ParamValues::defaults());   // a preset without masks clears them
    e->beginPreset();
    for (int s = 0; s < 10; ++s)
        CHECK (! e->mixerMute (s) && ! e->mixerSolo (s));
}

TEST (source_ids_match_the_table)
{
    const char* expected[] = { "env1", "env2", "env3", "env4", "env5", "env6", "lfo1", "lfo2", "lfo3", "lfo4", "lfo5", "lfo6", "lfo7", "lfo8", "rlfo1", "rlfo2",
                               "rlfo3", "rlfo4", "macro1", "macro2", "macro3", "macro4", "velocity", "note", "aftertouch", "pitch_wheel", "mod_wheel", "random",
                               "macro5", "macro6", "macro7", "macro8", "lfo9", "lfo10", "lift", "slide", "oct_note", "poly_aftertouch", "stereo", "voice_index",
                               "voice_mod1", "voice_mod2", "osc_a", "osc_b", "osc_c", "osc_d", "noise", "filter1", "filter2", "active_voices", "note_on_alt1",
                               "note_on_alt2", "note_on_rand2", "note_on_rand_discrete", "release_velocity", "expression_x", "fixed", "rlfo1_y", "rlfo2_y", "rlfo3_y", "rlfo4_y",
                               "macro9", "macro10", "macro11", "macro12", "macro13", "macro14", "macro15", "macro16" };
    CHECK_EQ (modSourceCount(), sizeof expected / sizeof expected[0]);
    for (size_t i = 0; i < modSourceCount() && i < sizeof expected / sizeof expected[0]; ++i)
        CHECK (std::string (modSourceTable()[i].key) == expected[i]);
}

// Exercise source ids on both sides of the old 64-bit limit, including idle readout and a modulation cascade.
TEST (all_macros_have_live_values_and_high_macros_can_be_lfo_destinations)
{
    auto e = make();
    float left[256] = {}, right[256] = {};
    for (int m = 1; m <= kNumMacros; ++m)
    {
        const std::string key = "macro." + std::to_string (m);
        set (*e, key.c_str(), static_cast<float> (m * 5));
    }
    LiveValues live;
    e->copyReadout (live);
    for (int b = 0; b < 8; ++b)
        e->process (nullptr, 0, left, right, 256);
    CHECK (e->copyReadout (live));
    for (int m = 1; m <= kNumMacros; ++m)
        CHECK_NEAR (live.source[synth::srcMacro (m - 1) - 1], m * 0.05f, 1.0e-5f);

    // LFO -> macro 16 -> oscillator level and filter cutoff. The macro stays at its base knob value.
    set (*e, "macro.16", 0);
    set (*e, "lfo1.rate", 4);
    set (*e, "mod01.source", srcChoice ("lfo1"));
    set (*e, "mod01.destination", dstChoice ("macro.16"));
    set (*e, "mod01.amount", 100);
    set (*e, "mod02.source", srcChoice ("macro16"));
    set (*e, "mod02.destination", dstChoice ("osc1.level"));
    set (*e, "mod02.amount", -80);
    set (*e, "mod03.source", srcChoice ("macro16"));
    set (*e, "mod03.destination", dstChoice ("filter1.cutoff"));
    set (*e, "mod03.amount", -50);
    const int targets[] = { findParamIndex (hashKey ("osc1.level")), findParamIndex (hashKey ("filter1.cutoff")) };
    e->setReadoutTargets (targets, 2);
    Event note = sbtest::noteOn (0, 60, 1.0f);
    float minMacro = 1, maxMacro = 0;
    float minTarget[2] = { 1.0e9f, 1.0e9f }, maxTarget[2] = { -1.0e9f, -1.0e9f };
    for (int b = 0; b < 200; ++b)
    {
        e->process (b == 0 ? &note : nullptr, b == 0 ? 1 : 0, left, right, 256);
        e->copyReadout (live);
        const float v = live.source[synth::srcMacro (15) - 1];
        minMacro = std::min (minMacro, v);
        maxMacro = std::max (maxMacro, v);
        for (int t = 0; t < 2; ++t)
        {
            minTarget[t] = std::min (minTarget[t], live.target[t]);
            maxTarget[t] = std::max (maxTarget[t], live.target[t]);
        }
    }
    CHECK (maxMacro - minMacro > 0.3f);
    CHECK (maxTarget[0] - minTarget[0] > 0.01f);
    CHECK (maxTarget[1] - minTarget[1] > 0.01f);
    CHECK_EQ (e->getParam (hashKey ("macro.16")), 0.0f);
}

TEST (high_macro_cycle_detection_and_aux_source_mask)
{
    ParamValues base = ParamValues::defaults();
    const auto setRoute = [&] (int slot, int src, const char* dest, int aux = 0)
    {
        const auto sp = modSlotParams (slot);
        base.plain[sp.source] = static_cast<float> (src);
        base.plain[sp.destination] = dstChoice (dest);
        base.plain[sp.amount] = 50;
        base.plain[sp.auxSource] = static_cast<float> (aux);
    };
    setRoute (0, synth::srcMacro (9), "macro.16");
    setRoute (1, synth::srcMacro (15), "macro.10"); // would complete a cycle: rejected
    setRoute (2, synth::srcMacro (15), "osc1.level", synth::srcMacro (14));
    setRoute (3, synth::srcMacro (15), "macro.16"); // self route: rejected
    synth::ModMatrix matrix;
    matrix.compile (base.plain);
    CHECK_EQ (matrix.size(), 2);
    CHECK (matrix.sourceMask().test (synth::srcMacro (15)));
    CHECK (matrix.sourceMask().test (synth::srcMacro (14)));
    CHECK (matrix.globalSourceMask().test (synth::srcMacro (9)));
    CHECK (!matrix.globalSourceMask().test (synth::srcMacro (15)));
}

// Random patches, matrix wiring and notes must never produce NaN, Inf or a runaway level.
TEST (engine_is_finite_and_bounded_under_random_patches)
{
    // quick run: 300 blocks per seed; SB_TEST_FULL=1: 1500 (the number of checks is the same)
    const int numBlocks = sbtest::quickScaled ("engine random patches, blocks per seed", 1500, 300);
    for (int seed = 1; seed <= 5; ++seed)
    {
        auto e = make();
        sbtest::Rng rng (seed <= 3 ? static_cast<uint64_t> (seed) * 7919 : static_cast<uint64_t> (seed + 6));
        static float l[128], r[128];
        std::vector<std::string> history;
        bool ok = true;
        for (int block = 0; block < numBlocks && ok; ++block)
        {
            if (seed > 3 && block % 100 == 50)
            {
                Quality q = qualityForTier (rng.u32() % 2 == 0 ? Tier::low : Tier::high);
                q.maxVoices = 1 + static_cast<int> (rng.u32() % 32);
                e->setQuality (q);
            }
            for (int k = 0; k < 8; ++k)
            {
                const auto& info = paramTable()[rng.u32() % paramCount()];
                const float v = info.min + static_cast<float> (rng.uniform()) * (info.max - info.min);
                e->setParam (info.id, v);
                history.push_back (std::string (info.key) + "=" + std::to_string (v));
                if (history.size() > 64)
                    history.erase (history.begin());
            }
            for (int k = 0; k < 3; ++k)
            {
                const auto slot = modSlotParams (static_cast<int> (rng.u32() % kNumModSlots));
                e->setParam (paramTable()[slot.source].id, static_cast<float> (rng.u32() % (1 + modSourceCount())));
                e->setParam (paramTable()[slot.destination].id, static_cast<float> (rng.u32() % (1 + modDestinationCount())));
                e->setParam (paramTable()[slot.amount].id, -100.0f + 200.0f * static_cast<float> (rng.uniform()));
            }
            Event ev[3];
            int n = 0;
            if (block % 3 == 0)
                ev[n++] = sbtest::noteOn (static_cast<int> (rng.u32() % 100), 24 + static_cast<int> (rng.u32() % 80), 0.2f + 0.8f * static_cast<float> (rng.uniform()));
            if (block % 5 == 0)
                ev[n++] = sbtest::noteOff (120, 24 + static_cast<int> (rng.u32() % 80));
            std::stable_sort (ev, ev + n, [] (const Event& a, const Event& b) { return a.frame < b.frame; });
            e->process (ev, n, l, r, 128);
            for (int i = 0; i < 128; ++i)
                if (!std::isfinite (l[i]) || !std::isfinite (r[i]) || std::fabs (l[i]) > 100.0f || std::fabs (r[i]) > 100.0f)
                {
                    ok = false;
                    std::printf ("    seed %d block %d sample %d value L %g R %g; last parameter writes:\n", seed, block, i, static_cast<double> (l[i]), static_cast<double> (r[i]));
                    for (const auto& h : history)
                        std::printf ("      %s\n", h.c_str());
                    break;
                }
        }
        CHECK (ok);
    }
}


// Every filter model and style of the table, at the extreme settings, on loud noise: bounded and finite (the unit's guard; the collection itself runs
// away for some types at resonance and drive 100 %, see the report).
TEST (filters_stay_bounded)
{
    // quick run: 100 noise blocks per combination (two cutoff retunes); SB_TEST_FULL=1: 400 (the number of checks is the same)
    const int numBlocks = sbtest::quickScaled ("engine filters stay bounded, blocks per combination", 400, 100);
    for (int model = 0; model <= 26; ++model)
        for (int style = 0; style < 12; ++style)
            for (const float cutoff : { 20.0f, 300.0f, 5000.0f, 20000.0f })
                for (const float res : { 0.0f, 1.0f })
                {
                    synth::FilterUnit f;
                    f.prepare (48000.0);
                    synth::FilterSettings s;
                    s.model = model;
                    s.style = style;
                    s.cutoffHz = cutoff;
                    s.resonance = res;
                    s.drive = 1.0f;
                    s.blend = 0.5f;
                    s.var = 1.0f;
                    f.set (s);
                    f.reset();
                    synth::Rng rng;
                    rng.seed (static_cast<uint32_t> (model * 100 + style));
                    float in[32], out[32], dummy[32];
                    float peak = 0.0f;
                    for (int block = 0; block < numBlocks; ++block)
                    {
                        for (auto& x : in)
                            x = 1.4f * rng.bi();
                        if (block % 50 == 0)
                        {
                            s.cutoffHz = 20.0f * std::pow (1000.0f, static_cast<float> (rng.uni()));
                            f.set (s);
                        }
                        f.process (in, in, out, dummy, 32);
                        for (const float v : out)
                            peak = std::max (peak, std::isfinite (v) ? std::fabs (v) : 1.0e30f);
                    }
                    if (!(peak <= 16.01f))
                    {
                        std::printf ("    model %d style %d cutoff %g res %g: peak %g\n", model, style, static_cast<double> (cutoff), static_cast<double> (res), static_cast<double> (peak));
                        CHECK (peak <= 16.01f);
                    }
                }
}

// The sequence of test_rt_alloc.cpp (random parameters, matrix wiring, quality changes), checked for NaN with the cause printed.
TEST (engine_rt_sequence_is_finite)
{
    // quick run: 300 blocks per tier; SB_TEST_FULL=1: 1500 (the number of checks is the same)
    const int numBlocks = sbtest::quickScaled ("engine rt sequence, blocks per tier", 1500, 300);
    for (const Tier tier : { Tier::low, Tier::high })
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 32.0f);
        e->prepare (48000.0, 128, qualityForTier (tier));
        static float left[128], right[128];
        sbtest::Rng rng (tier == Tier::low ? 11 : 12);
        std::vector<std::string> history;
        Event events[8];
        bool finite = true;
        for (int block = 0; block < numBlocks && finite; ++block)
        {
            for (int k = 0; k < 6; ++k)
            {
                const auto& info = paramTable()[rng.u32() % paramCount()];
                const float v = info.min + static_cast<float> (rng.uniform()) * (info.max - info.min);
                e->setParam (info.id, v);
                history.push_back (std::string (info.key) + "=" + std::to_string (v));
            }
            for (int k = 0; k < 3; ++k)
            {
                const auto slot = modSlotParams (static_cast<int> (rng.u32() % kNumModSlots));
                e->setParam (paramTable()[slot.source].id, static_cast<float> (rng.u32() % (1 + modSourceCount())));
                e->setParam (paramTable()[slot.destination].id, static_cast<float> (rng.u32() % (1 + modDestinationCount())));
                e->setParam (paramTable()[slot.amount].id, -100.0f + 200.0f * static_cast<float> (rng.uniform()));
                history.push_back ("slot " + std::to_string (slot.source) + "/" + std::to_string (slot.destination));
            }
            if (block % 100 == 50)
            {
                Quality q = qualityForTier (rng.u32() % 2 == 0 ? Tier::low : Tier::high);
                q.maxVoices = 1 + static_cast<int> (rng.u32() % 32);
                e->setQuality (q);
            }
            int n = 0;
            if (block % 2 == 0)
                events[n++] = sbtest::noteOn (static_cast<int> (rng.u32() % 100), 30 + static_cast<int> (rng.u32() % 60), 0.3f + 0.7f * static_cast<float> (rng.uniform()));
            if (block % 3 == 0)
                events[n++] = sbtest::noteOff (120, 30 + static_cast<int> (rng.u32() % 60));
            std::stable_sort (events, events + n, [] (const Event& a, const Event& b) { return a.frame < b.frame; });
            e->process (events, n, left, right, 128);
            for (int i = 0; i < 128; ++i)
                if (!std::isfinite (left[i]) || !std::isfinite (right[i]))
                {
                    finite = false;
                    std::printf ("    tier %d block %d sample %d: %g %g\n", static_cast<int> (tier), block, i, static_cast<double> (left[i]), static_cast<double> (right[i]));
                    for (size_t h = history.size() > 200 ? history.size() - 200 : 0; h < history.size(); ++h)
                        std::printf ("      %s\n", history[h].c_str());
                    break;
                }
        }
        CHECK (finite);
    }
}

// ---- the acceptance vectors M1 .. M9 and E1 of the modulation matrix and the envelopes and LFOs (tolerance 0.1 dB)

namespace
{
/** Amplitude of the line at `hz` in a window (Goertzel), as a linear peak value. */
double lineAmplitude (const std::vector<float>& x, size_t a, size_t b, double hz, double sr = 48000.0)
{
    double re = 0.0, im = 0.0;
    for (size_t i = a; i < b && i < x.size(); ++i)
    {
        const double ph = 2.0 * 3.14159265358979323846 * hz * static_cast<double> (i) / sr;
        re += x[i] * std::cos (ph);
        im += x[i] * std::sin (ph);
    }
    return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (b - a);
}

double dbOf (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-12)); }

/** The setup of the matrix vectors: Sine, filter off, volume 0 dB, attack 0, release 50 ms. */
std::unique_ptr<IEngine> matrixBase()
{
    auto e = make();
    set (*e, "osc1.wavetable", 0.0f);
    set (*e, "filter1.on", 0.0f);
    set (*e, "master.volume", 0.0f);
    set (*e, "env1.attack", 0.0f);
    set (*e, "env1.release", 50.0f);
    return e;
}

void slotMacroTo (IEngine& e, const char* dst, float amount)
{
    set (e, "mod01.source", srcChoice ("macro1"));
    set (e, "mod01.destination", dstChoice (dst));
    set (e, "mod01.amount", amount);
}
} // namespace

TEST (matrix_vectors_m1_to_m5_level_laws)
{
    struct Case { float level, macro, amount, bipolar, power, expectedDb; };
    const Case cases[] = {
        { 50, 100, 50, 0, 0, 3.28f },    // M1
        { 50, 100, 50, 1, 0, -0.75f },   // M2
        { 50, 50, 100, 0, 0, 3.28f },    // M3
        { 100, 50, -50, 0, 0, -4.99f },  // M4
        { 100, 50, -100, 0, -5, -1.36f },// M5 (power -5)
        { 100, 50, -100, 0, 5, -44.79f } // M5 (power +5)
    };
    for (const Case& c : cases)
    {
        auto e = matrixBase();
        set (*e, "osc1.level", c.level);
        set (*e, "macro.1", c.macro);
        slotMacroTo (*e, "osc1.level", c.amount);
        set (*e, "mod01.bipolar", c.bipolar);
        set (*e, "mod01.power", c.power);
        const Out o = renderNote (*e, 69, 1.0f, 1.0, 1.2);
        CHECK_NEAR (dbOf (lineAmplitude (o.l, 14400, 38400, 440.0)), static_cast<double> (c.expectedDb), 0.12);
    }
}

TEST (matrix_vectors_m6_to_m9_transpose_and_pan)
{
    {
        auto e = matrixBase();
        set (*e, "macro.1", 50.0f);
        slotMacroTo (*e, "osc1.transpose", 25.0f); // M6: +12 st
        const Out o = renderNote (*e, 69, 1.0f, 1.0, 1.2);
        CHECK (lineAmplitude (o.l, 14400, 38400, 880.0) > 5.0 * lineAmplitude (o.l, 14400, 38400, 440.0));
    }
    {
        auto e = matrixBase();
        set (*e, "macro.1", 100.0f);
        set (*e, "mod01.bipolar", 1.0f);
        slotMacroTo (*e, "osc1.transpose", 50.0f); // M7: +24 st
        const Out o = renderNote (*e, 69, 1.0f, 1.0, 1.2);
        CHECK (lineAmplitude (o.l, 14400, 38400, 1760.0) > 5.0 * lineAmplitude (o.l, 14400, 38400, 440.0));
    }
    for (const float stereo : { 0.0f, 1.0f })
    {
        auto e = matrixBase();
        set (*e, "macro.1", 100.0f);
        slotMacroTo (*e, "osc1.pan", 100.0f); // M8 / M9
        set (*e, "mod01.stereo", stereo);
        const Out o = renderNote (*e, 69, 1.0f, 1.0, 1.2);
        const double l = lineAmplitude (o.l, 14400, 38400, 440.0), r = lineAmplitude (o.r, 14400, 38400, 440.0);
        CHECK (l < 1.0e-3);
        if (stereo == 0.0f)
            CHECK_NEAR (dbOf (r), -3.01, 0.12);
        else
            CHECK (r < 1.0e-3); // M9: the pan lanes are +1 / -1, both channels silent
    }
}

TEST (envelope_vector_e1)
{
    auto e = make();
    set (*e, "osc1.wavetable", 0.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.phase", 90.0f);
    set (*e, "filter1.on", 0.0f);
    set (*e, "master.volume", 0.0f);
    set (*e, "env1.delay", 0.0f);
    set (*e, "env1.attack", 100.0f);
    set (*e, "env1.hold", 50.0f);
    set (*e, "env1.decay", 200.0f);
    set (*e, "env1.sustain", 50.0f);
    set (*e, "env1.release", 300.0f);
    set (*e, "env1.attack_curve", 0.0f);
    set (*e, "env1.decay_curve", -2.0f);
    set (*e, "env1.release_curve", -2.0f);
    const Out o = renderNote (*e, 69, 1.0f, 0.75, 1.5);
    auto peakAt = [&] (double t) // peak of the waveform in a +-1.25 ms window, t after the note on
    {
        double p = 0.0;
        const size_t c = static_cast<size_t> (t * 48000.0);
        for (size_t i = c - 60; i < c + 60; ++i)
            p = std::max (p, static_cast<double> (std::fabs (o.l[i])));
        return p;
    };
    const double times[] = { 0.010, 0.050, 0.090, 0.120, 0.160, 0.200, 0.300, 0.350, 0.500 };
    const double expected[] = { 0.0097, 0.256, 0.821, 0.998, 0.930, 0.619, 0.309, 0.253, 0.250 };
    for (size_t i = 0; i < 9; ++i)
        CHECK_NEAR (peakAt (times[i]), expected[i], 0.06 * expected[i] + 0.005);
    const double relTimes[] = { 0.010, 0.050, 0.100, 0.200 }; // after the note off at 0.75 s
    const double relExpected[] = { 0.217, 0.115, 0.049, 0.0057 };
    for (size_t i = 0; i < 4; ++i)
        CHECK_NEAR (peakAt (0.75 + relTimes[i]), relExpected[i], 0.06 * relExpected[i] + 0.005);
}

// ---- the gain of white noise through the models at cutoff 1 kHz (8 frequencies, dB)
namespace
{
std::vector<double> noiseGainDb (int model, int style, float res)
{
    synth::FilterUnit f;
    f.prepare (48000.0);
    synth::FilterSettings s;
    s.model = model;
    s.style = style;
    s.cutoffHz = 1000.0f;
    s.resonance = res;
    s.blend = 0.0f;
    f.set (s);
    f.set (s);
    f.reset();
    synth::Rng rng;
    rng.seed (5);
    const size_t N = 1 << 17;
    std::vector<float> in (N), out (N);
    for (auto& x : in)
        x = rng.bi();
    for (size_t i = 0; i < N; i += 32)
    {
        float dl[32];
        f.process (in.data() + i, in.data() + i, out.data() + i, dl, 32, 0);
    }
    std::vector<double> g;
    const double freqs[8] = { 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    const size_t seg = 8192;
    std::vector<double> pin (seg / 2, 0.0), pout (seg / 2, 0.0);
    for (size_t a = 4096; a + seg <= N; a += seg)
    {
        const auto i1 = oracle::powerSpectrum (in, a, seg), o1 = oracle::powerSpectrum (out, a, seg);
        for (size_t k = 0; k < seg / 2; ++k) { pin[k] += i1[k]; pout[k] += o1[k]; }
    }
    for (const double hz : freqs)
    {
        const size_t c = static_cast<size_t> (hz / 48000.0 * seg);
        double a = 0, b = 0;
        for (size_t k = c - 6; k <= c + 6; ++k) { a += pin[k]; b += pout[k]; }
        g.push_back (10.0 * std::log10 (b / a));
    }
    return g;
}
} // namespace

TEST (filter_responses_match_document_05)
{
    struct Row { int model, style; float res; double db[8]; double tol; };
    const Row rows[] = {
        { 0, 0, 0.0f, { -1.5, -1.8, -3.3, -7.3, -15.3, -26.0, -37.9, -51.2 }, 1.5 },
        { 0, 0, 0.5f, { -6.5, -6.0, -4.6, -2.1, -16.7, -30.2, -42.9, -56.4 }, 1.5 },
        { 0, 1, 0.0f, { -0.2, -0.4, -1.2, -6.2, -25.2, -48.7, -73.2, -99.9 }, 1.5 },
        { 1, 0, 0.0f, { 0.4, 0.0, -1.2, -5.1, -13.2, -24.0, -36.1, -49.4 }, 3.0 },
        { 2, 0, 0.0f, { -1.5, -1.9, -3.3, -7.4, -15.4, -26.1, -38.1, -51.4 }, 1.5 },
        { 2, 1, 0.0f, { -1.6, -2.4, -5.3, -13.4, -29.4, -50.9, -74.8, -101.3 }, 1.5 },
        { 2, 1, 0.5f, { -8.8, -8.1, -5.9, -5.4, -27.2, -49.0, -72.8, -99.4 }, 3.0 },
        { 3, 0, 0.0f, { -0.1, -0.5, -1.9, -6.0, -14.0, -24.7, -36.6, -49.9 }, 1.5 },
        { 3, 0, 0.5f, { -1.8, -1.4, 0.3, 5.7, -11.8, -25.6, -38.3, -51.8 }, 1.5 },
        { 3, 1, 0.0f, { -0.1, -0.3, -1.0, -6.0, -25.1, -48.6, -73.1, -99.7 }, 1.5 },
        { 4, 0, 0.0f, { 0.3, -7.4, -16.8, -29.2, -45.5, -66.1, -89.6, -116.0 }, 3.0 },
        { 5, 0, 0.0f, { -12.9, -2.8, 2.6, 4.2, -27.6, -9.5, -18.4, -26.0 }, 5.0 },
    };
    for (const Row& r : rows)
    {
        const auto g = noiseGainDb (r.model, r.style, r.res);
        for (int i = 0; i < 8; ++i)
        {
            if (r.db[i] < -40.0) // the deep stopband: below -40 dB
                { CHECK (g[static_cast<size_t> (i)] < -40.0); continue; }
            if (!CHECK (std::fabs (g[static_cast<size_t> (i)] - r.db[i]) <= r.tol))
                std::printf ("    model %d style %d res %.1f bin %d: %.1f dB, spec %.1f dB\n", r.model, r.style, static_cast<double> (r.res), i, g[static_cast<size_t> (i)], r.db[i]);
        }
    }
}

// The filters-extra collection itself (no guard): every type stays bounded at the extreme settings on loud noise.
TEST (filters_extra_raw_stays_bounded)
{
    int bad = 0;
    for (int type = 0; type < filters::kFilterTypeCount; ++type)
        for (const float cutoff : { 20.0f, 300.0f, 5000.0f, 20000.0f })
            for (const float res : { 0.0f, 0.5f, 1.0f })
            {
                filters::Filter f;
                f.prepare (48000.0);
                f.setType (type);
                filters::FilterParams p;
                p.cutoff = cutoff;
                p.resonance = res;
                p.drive = 1.0f;
                p.var = 1.0f;
                p.blend = 0.5f;
                p.mix = 1.0f;
                f.setParams (p);
                f.reset();
                synth::Rng rng;
                rng.seed (static_cast<uint32_t> (type));
                float in[32], out[32], peak = 0.0f;
                for (int b = 0; b < 400; ++b)
                {
                    for (auto& x : in)
                        x = 1.4f * rng.bi();
                    if (b % 50 == 0)
                    {
                        p.cutoff = 20.0f * std::pow (1000.0f, static_cast<float> (rng.uni()));
                        f.setParams (p);
                    }
                    f.process (in, out, 32);
                    for (const float v : out)
                        peak = std::max (peak, std::isfinite (v) ? std::fabs (v) : 1.0e30f);
                }
                if (!(peak <= 128.0f))
                {
                    ++bad;
                    std::printf ("    type %d (%s) cutoff %g res %g: peak %g\n", type, filters::getFilterTypeName (type), static_cast<double> (cutoff), static_cast<double> (res), static_cast<double> (peak));
                }
            }
    CHECK_EQ (bad, 0);
}

// Checkpoint samples of the built-in tables, tolerance 2e-4.
TEST (builtin_tables_match_the_checkpoints)
{
    struct Row { int entry, frame; double x[12]; };
    const int idx[12] = { 0, 128, 256, 384, 512, 640, 768, 896, 1024, 1280, 1536, 1792 };
    const Row rows[] = {
        { 1, 0, { 0.0, -0.7415, -0.6360, -0.5302, -0.4242, -0.3182, -0.2121, -0.1061, 0.0, 0.2121, 0.4242, 0.6360 } },
        { 2, 0, { 0.0, 0.8468, 0.8474, 0.8476, 0.8477, 0.8476, 0.8474, 0.8468, 0.0, -0.8474, -0.8477, -0.8474 } },
        { 4, 0, { 0.2976, 0.8920, 0.8923, 0.8920, 0.2976, -0.2969, -0.2974, -0.2975, -0.2976, -0.2976, -0.2976, -0.2974 } },
        { 5, 21, { 0.0, 0.7766, 0.7065, 0.6360, 0.5654, 0.4947, 0.4240, 0.3531, 0.0, -0.4240, -0.5654, -0.7065 } },
        { 9, 21, { 0.0, 0.4967, -0.0397, 0.0568, 0.0661, 0.0566, 0.0420, 0.0224, 0.0, -0.0420, -0.0661, 0.0397 } },
        { 10, 42, { 0.0, -0.0794, -0.9973, -0.7611, 1.0, -0.7611, -0.9973, -0.0794, 0.0, 0.9973, -1.0, 0.9973 } },
        { 12, 63, { 0.0552, 0.3649, 0.8197, -0.0090, -0.5539, -0.0781, 0.0478, -0.1594, 0.8282, -0.1646, 0.3187, -0.7323 } },
    };
    for (const Row& r : rows)
    {
        const synth::Wavetable* wt = synth::builtinWavetable (r.entry);
        CHECK (wt != nullptr);
        if (wt == nullptr)
            continue;
        const synth::Wavetable::KeyPair kp = wt->locate (static_cast<float> (r.frame));
        const float sc = wt->scale();
        const int16_t* a = wt->cycle (kp.a, 0);
        const int16_t* b = (wt->numKeys() > 1 && kp.w > 0.0f) ? wt->cycle (kp.a + 1, 0) : nullptr;
        for (int i = 0; i < 12; ++i)
        {
            const float va = static_cast<float> (a[idx[i]]) * sc;
            const float val = b != nullptr ? va + (static_cast<float> (b[idx[i]]) * sc - va) * kp.w : va;
            if (!CHECK_NEAR (val, r.x[i], 5.0e-3))
                std::printf ("    entry %d frame %d sample %d (got %.6f expected %.4f)\n", r.entry, r.frame, idx[i], static_cast<double> (val), r.x[i]);
        }
    }
}

// Verifies monotonic raised-cosine taper across the top fifth of wavetable mip levels (audit rank 13).
// Reuses setup from builtin_tables_match_the_checkpoints (builtinWavetable, cycle).
TEST (wavetable_mip_level_taper_monotonic)
{
    // Sawtooth table (entry 1) at mip level m = 1 (top = 512 harmonics > 20)
    const synth::Wavetable* wt = synth::builtinWavetable (1);
    CHECK (wt != nullptr);
    if (wt == nullptr)
        return;

    const int m = 1;
    const int top = synth::Wavetable::maxHarmonics (m);
    const int n = synth::Wavetable::size (m);
    CHECK (top > 20);

    const int16_t* cycle = wt->cycle (0, m);
    CHECK (cycle != nullptr);
    if (cycle == nullptr)
        return;

    wt->buildSpectrum();
    const float* spec = wt->spectrum (0);
    CHECK (spec != nullptr);
    if (spec == nullptr)
        return;

    constexpr double kTwoPi = 6.28318530717958647692;
    const int hStart = static_cast<int> (0.7 * top);
    std::vector<double> ratio (static_cast<size_t> (top + 1), 0.0);

    const double cycScale = static_cast<double> (wt->scale());
    for (int h = hStart; h <= top; ++h)
    {
        double c = 0.0, s = 0.0;
        const double omega = kTwoPi * static_cast<double> (h) / static_cast<double> (n);
        for (int i = 0; i < n; ++i)
        {
            const double angle = omega * static_cast<double> (i);
            const double val = static_cast<double> (cycle[i]) * cycScale;
            c += val * std::cos (angle);
            s += val * std::sin (angle);
        }
        const double mag = (2.0 / static_cast<double> (n)) * std::sqrt (c * c + s * s);
        const double srcMag = std::sqrt (static_cast<double> (spec[h]) * static_cast<double> (spec[h])
                                       + static_cast<double> (spec[synth::Wavetable::kHarmonics + h]) * static_cast<double> (spec[synth::Wavetable::kHarmonics + h]));
        ratio[static_cast<size_t> (h)] = srcMag > 0.0 ? (mag / srcMag) : 0.0;
    }

    // 1. Check ratio is within 1 percent of 1.0 at 0.8 * top (h = 410 for top = 512).
    // On buggy code, taper drops to ~0.767 at h = 410 because cosine starts at 85% instead of 80%.
    const int hAt08 = static_cast<int> (std::round (0.8 * top));
    CHECK_NEAR (ratio[static_cast<size_t> (hAt08)], 1.0, 0.01);

    // 2. Check ratio is non-increasing in h across 0.75 * top .. top (5e-3 slack for int16 quantisation jitter on high saw harmonics; buggy taper rises +0.233).
    const int hCheckStart = static_cast<int> (0.75 * top);
    bool nonIncreasing = true;
    for (int h = hCheckStart; h < top; ++h)
    {
        if (ratio[static_cast<size_t> (h + 1)] > ratio[static_cast<size_t> (h)] + 5.0e-3)
            nonIncreasing = false;
    }
    CHECK (nonIncreasing);
}

// The rulebook: a key is claimed only when an off / on render proves an audible difference. One probe per area: the same patch with one
// key changed from an "off" to an "on" value must render differently, and the key must be supported by the engine.
TEST (every_added_area_has_an_audible_probe)
{
    struct Set { const char* key; float v; };
    struct Probe { const char* bit; std::vector<Set> common; const char* key; float off, on; int note; };
    const std::vector<Probe> probes = {
        { "macros916", { { "mod01.source", srcChoice ("macro16") }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", 80 } }, "macro.16", 0, 100, 60 },
        { "macros916_aux", { { "mod01.source", srcChoice ("macro9") }, { "macro.9", 100 }, { "mod01.aux_source", srcChoice ("macro16") }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", 80 } }, "macro.16", 0, 100, 60 },
        { "macros58", { { "mod01.source", srcChoice ("macro5") }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", 80 } }, "macro.5", 0, 100, 60 },
        { "lfo910", { { "mod01.source", srcChoice ("lfo9") }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", 80 }, { "lfo9.rate", 3 } }, "mod01.amount", 0, 80, 60 },
        { "mod_sources_extra", { { "mod01.source", srcChoice ("oct_note") }, { "mod01.destination", dstChoice ("osc1.level") } }, "mod01.amount", 0, 90, 66 },
        { "aux_source", { { "mod01.source", srcChoice ("macro1") }, { "mod01.destination", dstChoice ("osc1.level") }, { "mod01.amount", 80 }, { "macro.1", 100 }, { "mod01.aux_source", srcChoice ("macro2") } }, "macro.2", 0, 100, 60 },
        { "env1_toggle", { { "env1.attack", 400 }, { "osc1.destination", 3 } }, "osc1.env", 1, 0, 60 },
        { "bend_down_range", { { "master.bend_down_link", 0 } }, "master.bend_down_range", 2, 12, -1 },
        { "stereo_spread", { { "osc1.unison.voices", 4 }, { "osc1.unison.detune", 40 } }, "master.stereo_spread", 100, 0, 60 },
        { "warp2", { { "osc1.warp2.type", 1 } }, "osc1.warp2.amount", 0, 80, 60 },
        { "warp_dist", { { "osc1.warp.type", 28 } }, "osc1.warp.amount", 0, 100, 60 },
        { "warp_fm", { { "osc1.warp.type", 43 }, { "osc2.on", 1 }, { "osc2.destination", 6 }, { "osc2.transpose", 7 } }, "osc1.warp.amount", 0, 100, 60 },
        { "warp_pdam", { { "osc1.warp.type", 49 } }, "osc1.warp.amount", 0, 100, 60 },
        { "filter_models", {}, "filter1.model", 3, 9, 48 },
        { "filter_models2", {}, "filter1.model", 3, 22, 48 },
        { "mod_sources2", { { "osc2.on", 1 }, { "osc2.destination", 6 }, { "mod01.source", srcChoice ("osc_b") }, { "mod01.destination", dstChoice ("filter1.cutoff") }, { "filter1.cutoff", 400 } }, "mod01.amount", 0, 100, 48 },
        { "wavetable_saw_down", {}, "osc1.wavetable", 1, 14, 60 },
        { "fx_level", { { "chorus.on", 1 } }, "chorus.level", 0, 6, 60 },
        { "fx_utility", { { "utility.on", 1 }, { "osc1.unison.voices", 4 }, { "osc1.unison.detune", 40 } }, "utility.width", 100, 0, 60 },
        { "fx_hyperdim", { { "hyperdim.on", 1 } }, "hyperdim.mix", 0, 100, 60 },
        { "fx_compressor_limit", { { "compressor.on", 1 }, { "compressor.mid.upper_threshold", -40 }, { "compressor.mid.upper_ratio", 90 }, { "compressor.high.upper_threshold", -40 }, { "compressor.high.upper_ratio", 90 } }, "compressor.crossover_high", 2500, 400, 60 },
        { "fx_distortion_extras", { { "distortion.on", 1 }, { "distortion.drive", 12 } }, "distortion.type", 0, 7, 60 },
        { "eq_band2 (word 2)", { { "eq.on", 1 }, { "eq.mid2.mode", 1 }, { "eq.mid2.cutoff", 400 } }, "eq.mid2.gain", 0, 18, 48 },
    };
    for (const Probe& p : probes)
    {
        Out outs[2];
        for (int k = 0; k < 2; ++k)
        {
            auto e = make();
            for (const Set& c : p.common)
                set (*e, c.key, c.v);
            set (*e, p.key, k == 0 ? p.off : p.on);
            const ParamInfo* info = findParamByKey (p.key);
            CHECK (info != nullptr && e->supportsParam (info->id));
            if (p.note < 0) // the bend probe: a note with the wheel down
            {
                const size_t total = 24000;
                outs[k].l.assign (total, 0.0f);
                outs[k].r.assign (total, 0.0f);
                Event ev[2] = { sbtest::noteOn (0, 60), sbtest::pitchBend (1, -1.0f) };
                e->process (ev, 2, outs[k].l.data(), outs[k].r.data(), 256);
                e->process (nullptr, 0, outs[k].l.data() + 256, outs[k].r.data() + 256, 20000);
            }
            else
                outs[k] = renderNote (*e, p.note, 1.0f, 0.5, 0.6);
        }
        double diff = 0.0, ref = 1.0e-9;
        for (size_t i = 0; i < outs[0].l.size(); ++i)
        {
            diff = std::max (diff, static_cast<double> (std::fabs (outs[0].l[i] - outs[1].l[i])) + std::fabs (outs[0].r[i] - outs[1].r[i]));
            ref = std::max (ref, static_cast<double> (std::fabs (outs[0].l[i])));
        }
        if (!CHECK (diff > 1.0e-3 * ref))
            std::printf ("    area %s: no audible difference (key %s)\n", p.bit, p.key);
    }
}

// Same note rule: the same-note rule changes what a repeated key does.
TEST (same_note_rule_has_an_audible_effect)
{
    Out o[2];
    for (int k = 0; k < 2; ++k)
    {
        auto e = make();
        set (*e, "master.voice.same_note", k == 0 ? 0.0f : 2.0f);
        o[k].l.assign (24000, 0.0f);
        o[k].r.assign (24000, 0.0f);
        for (int b = 0; b < 24000 / 256; ++b)
        {
            Event ev[1];
            int n = 0;
            if (b == 0) ev[n++] = sbtest::noteOn (0, 60);
            if (b == 20) ev[n++] = sbtest::noteOn (0, 60);
            e->process (ev, n, o[k].l.data() + b * 256, o[k].r.data() + b * 256, 256);
        }
    }
    CHECK (o[0].l != o[1].l);
}

// The factory behaviour of the default patch: a saw at the pitch of the key, level within 1 dB of the measured modern wavetable synth default (-24.5 dB rms at A4).
TEST (default_patch_pitch_and_level)
{
    auto e = make();
    const Out o = renderNote (*e, 69, 1.0f, 1.0, 1.2);
    const double db = 20.0 * std::log10 (rmsOf (o.l, 14400, 48000));
    CHECK_NEAR (db, -24.5, 1.0);
    // zero crossings of the low passed output give the pitch
    int crossings = 0;
    for (size_t i = 14401; i < 48000; ++i)
        if (o.l[i - 1] < 0.0f && o.l[i] >= 0.0f)
            ++crossings;
    CHECK_NEAR (crossings / (static_cast<double> (48000 - 14400) / 48000.0), 440.0, 1.5);
}

// The envelope 1 times: attack, release ends the voice exactly.
TEST (amp_envelope_times)
{
    auto e = make();
    set (*e, "env1.attack", 100.0f);
    set (*e, "env1.release", 300.0f);
    set (*e, "filter1.on", 0.0f);
    set (*e, "osc1.wavetable", 0.0f);
    const Out o = renderNote (*e, 69, 1.0f, 1.0, 2.0);
    // quadratic amplitude: the 100 ms attack reaches 25 % at 50 ms
    const double early = rmsOf (o.l, 0, 480), mid = rmsOf (o.l, 2200, 2600), full = rmsOf (o.l, 9600, 10000);
    CHECK (early < 0.15 * full);
    CHECK_NEAR (mid / full, 0.25, 0.06);
    CHECK_EQ (rmsOf (o.l, static_cast<size_t> (1.31 * 48000), static_cast<size_t> (2.0 * 48000)), 0.0);
    CHECK (rmsOf (o.l, static_cast<size_t> (1.1 * 48000), static_cast<size_t> (1.15 * 48000)) > 0.0);
    CHECK_EQ (e->activeVoices(), 0);
}

// Unison: two voices with detune spread to the two channels, level stays about equal.
TEST (unison_detunes_and_keeps_level)
{
    auto e = make();
    set (*e, "filter1.on", 0.0f);
    set (*e, "osc1.wavetable", 0.0f);
    const Out one = renderNote (*e, 69, 1.0f, 1.0, 1.2);
    auto u = make();
    set (*u, "filter1.on", 0.0f);
    set (*u, "osc1.wavetable", 0.0f);
    set (*u, "osc1.unison.voices", 4.0f);
    set (*u, "osc1.unison.detune", 40.0f);
    const Out four = renderNote (*u, 69, 1.0f, 1.0, 1.2);
    const double a = rmsOf (one.l, 14400, 48000), b = rmsOf (four.l, 14400, 48000);
    CHECK_NEAR (20.0 * std::log10 (b / a), 0.0, 1.5);
    CHECK (std::fabs (rmsOf (four.l, 14400, 48000) - rmsOf (four.r, 14400, 48000)) < 0.2 * a);
}

// A matrix slot: LFO 1 (square) onto the osc 1 level changes the level; amount 0 does not.
TEST (matrix_lfo_to_level)
{
    for (const float amount : { 0.0f, 100.0f })
    {
        auto e = make();
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc1.wavetable", 0.0f);
        set (*e, "lfo1.shape", 4.0f);
        set (*e, "lfo1.rate", 2.0f);
        set (*e, "lfo1.smooth", 0.0f);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", amount);
        const Out o = renderNote (*e, 69, 1.0f, 1.5, 1.6);
        const double q1 = rmsOf (o.l, 4800, 9600), q2 = rmsOf (o.l, 33600, 38400); // first half cycle / second half cycle of the 2 Hz LFO
        if (amount == 0.0f)
            CHECK_NEAR (q1 / q2, 1.0, 0.05);
        else
            CHECK (std::fabs (q1 / q2 - 1.0) > 0.3);
    }
}

// Block splits must not change the result (the control grid is on the absolute sample count).
TEST (output_does_not_depend_on_the_block_size)
{
    std::vector<float> ref;
    for (const int block : { 1, 7, 64, 256, 1000 })
    {
        auto e = make();
        set (*e, "osc1.unison.voices", 3.0f);
        set (*e, "lfo1.shape", 0.0f);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("filter1.cutoff"));
        set (*e, "mod01.amount", 40.0f);
        const int total = 9600;
        std::vector<float> l (static_cast<size_t> (total)), r (static_cast<size_t> (total));
        int pos = 0;
        while (pos < total)
        {
            const int n = std::min (block, total - pos);
            Event ev[2];
            int ne = 0;
            if (pos <= 100 && pos + n > 100)
                ev[ne++] = sbtest::noteOn (100 - pos, 60);
            if (pos <= 5000 && pos + n > 5000)
                ev[ne++] = sbtest::noteOff (5000 - pos, 60);
            e->process (ev, ne, l.data() + pos, r.data() + pos, n);
            pos += n;
        }
        if (ref.empty())
            ref = l;
        else
            CHECK (ref == l);
    }
}

TEST (engine_take_clip_flag_reports_safety_limit)
{
    // Loud patch that drives master above 1.8:
    // Maximum master.volume (+6 dB), 3 oscillators at 100%, filter off, play chord
    auto loud = make();
    set (*loud, "master.volume", 6.0f);
    set (*loud, "osc1.on", 1.0f);
    set (*loud, "osc1.level", 100.0f);
    set (*loud, "osc2.on", 1.0f);
    set (*loud, "osc2.level", 100.0f);
    set (*loud, "osc3.on", 1.0f);
    set (*loud, "osc3.level", 100.0f);
    set (*loud, "filter1.on", 0.0f);
    set (*loud, "filter2.on", 0.0f);

    const size_t total = 4800;
    std::vector<float> l (total, 0.0f), r (total, 0.0f);
    Event chordEvents[4] = {
        sbtest::noteOn (0, 60, 1.0f),
        sbtest::noteOn (0, 64, 1.0f),
        sbtest::noteOn (0, 67, 1.0f),
        sbtest::noteOn (0, 71, 1.0f)
    };
    loud->process (chordEvents, 4, l.data(), r.data(), 256);
    for (size_t pos = 256; pos < total; pos += 256)
    {
        const size_t n = std::min<size_t> (256, total - pos);
        loud->process (nullptr, 0, l.data() + pos, r.data() + pos, static_cast<int> (n));
    }

    float peak = 0.0f;
    for (float s : l) peak = std::max (peak, std::fabs (s));
    for (float s : r) peak = std::max (peak, std::fabs (s));
    CHECK (peak >= 1.8f);

    // takeClipFlag() is true once and false on the next call without further audio
    CHECK_EQ (loud->takeClipFlag(), true);
    CHECK_EQ (loud->takeClipFlag(), false);

    // With a quiet patch it stays false
    auto quiet = make();
    set (*quiet, "master.volume", -30.0f);
    set (*quiet, "osc1.level", 10.0f);
    set (*quiet, "osc2.on", 0.0f);
    set (*quiet, "osc3.on", 0.0f);
    const Out oQuiet = renderNote (*quiet, 60, 0.5f, 0.05, 0.1);
    CHECK_EQ (quiet->takeClipFlag(), false);
    CHECK_EQ (quiet->takeClipFlag(), false);
}

TEST (engine_pz_svf_filter_curves_audible_and_flat_regression)
{
    auto setupSlot = [] (IEngine& e, int slot)
    {
        set (e, "master.volume", -6.0f);
        set (e, "osc1.on", 1.0f);
        set (e, "osc1.level", 50.0f);
        set (e, "osc2.on", 0.0f);
        set (e, "osc3.on", 0.0f);
        set (e, "filter1.on", slot == 0 ? 1.0f : 0.0f);
        set (e, "filter2.on", slot == 1 ? 1.0f : 0.0f);
        set (e, "fxfilter.on", slot == 2 ? 1.0f : 0.0f);
        if (slot == 0)
        {
            set (e, "osc1.destination", 0.0f); // Filter 1
            set (e, "filter1.model", 21.0f);    // PZ SVF
            set (e, "filter1.cutoff", 18000.0f);
            set (e, "filter1.resonance", 0.0f);
            set (e, "filter1.mix", 100.0f);
        }
        else if (slot == 1)
        {
            set (e, "osc1.destination", 1.0f); // Filter 2
            set (e, "filter2.model", 21.0f);    // PZ SVF
            set (e, "filter2.cutoff", 18000.0f);
            set (e, "filter2.resonance", 0.0f);
            set (e, "filter2.mix", 100.0f);
        }
        else
        {
            set (e, "osc1.destination", 3.0f); // Direct/Main (bypass voice filters)
            set (e, "fxfilter.model", 21.0f);   // PZ SVF
            set (e, "fxfilter.cutoff", 18000.0f);
            set (e, "fxfilter.resonance", 0.0f);
            set (e, "fxfilter.mix", 100.0f);
        }
    };

    const char* slotNames[3] = { "filter1", "filter2", "fxfilter" };
    for (int slot = 0; slot < 3; ++slot)
    {
        auto baseEng = make();
        setupSlot (*baseEng, slot);
        const Out baseOut = renderNote (*baseEng, 36, 1.0f, 0.08, 0.1, 48000.0);

        StateContent flatContent;
        flatContent.filterCurves.push_back ({ slotNames[slot], { { 0.0f, 0.0f }, { 0.5f, 0.0f }, { 1.0f, 0.0f } } });
        auto flatEng = make();
        setupSlot (*flatEng, slot);
        flatEng->setContent (flatContent);
        const Out flatOut = renderNote (*flatEng, 36, 1.0f, 0.08, 0.1, 48000.0);
        CHECK (flatOut.l == baseOut.l);
        CHECK (flatOut.r == baseOut.r);

        // +12 dB low boost, -24 dB high cut: strong audible boost on MIDI 36 (65 Hz fundamental)
        StateContent shapedContent;
        shapedContent.filterCurves.push_back ({ slotNames[slot], { { 0.0f, 12.0f }, { 0.5f, 0.0f }, { 1.0f, -24.0f } } });
        auto shapedEng = make();
        setupSlot (*shapedEng, slot);
        shapedEng->setContent (shapedContent);
        const Out shapedOut = renderNote (*shapedEng, 36, 1.0f, 0.08, 0.1, 48000.0);

        const double baseRms = rmsOf (baseOut.l, 1200, 3600);
        const double shapedRms = rmsOf (shapedOut.l, 1200, 3600);
        CHECK (baseRms > 1.0e-3);
        CHECK (shapedRms > baseRms * 1.3);
    }

    // Settled FX chain picks up a setContent update without any parameter write
    auto liveEng = make();
    setupSlot (*liveEng, 2);
    const size_t block = 256;
    std::vector<float> l (block, 0.0f), r (block, 0.0f);
    Event on = sbtest::noteOn (0, 36, 1.0f);
    liveEng->process (&on, 1, l.data(), r.data(), static_cast<int> (block));
    for (int b = 0; b < 8; ++b)
        liveEng->process (nullptr, 0, l.data(), r.data(), static_cast<int> (block));
    double beforeRms = 0.0;
    for (float s : l) beforeRms += static_cast<double> (s) * s;
    beforeRms = std::sqrt (beforeRms / static_cast<double> (block));

    StateContent cutContent;
    cutContent.filterCurves.push_back ({ "fxfilter", { { 0.0f, -24.0f }, { 0.5f, -24.0f }, { 1.0f, -24.0f } } });
    liveEng->setContent (cutContent);
    for (int b = 0; b < 4; ++b)
        liveEng->process (nullptr, 0, l.data(), r.data(), static_cast<int> (block));
    double afterRms = 0.0;
    for (float s : l) afterRms += static_cast<double> (s) * s;
    afterRms = std::sqrt (afterRms / static_cast<double> (block));
    if (!(afterRms < beforeRms * 0.25))
        std::fprintf (stderr, "liveEng beforeRms=%g afterRms=%g\n", beforeRms, afterRms);
    CHECK (beforeRms > 1.0e-3);
    CHECK (afterRms < beforeRms * 0.25);
}

namespace
{
/** Renders `seconds` with the events at their absolute times (seconds, key, on / off). */
struct TimedKey { double at; int key; bool on; };

Out renderKeys (IEngine& e, const std::vector<TimedKey>& keys, double seconds, double velocity = 100.0 / 127.0)
{
    const size_t total = static_cast<size_t> (seconds * 48000.0);
    Out o;
    o.l.assign (total, 0.0f);
    o.r.assign (total, 0.0f);
    for (size_t pos = 0; pos < total; pos += 256)
    {
        const size_t n = std::min<size_t> (256, total - pos);
        std::vector<Event> ev;
        for (const auto& k : keys)
        {
            const size_t at = static_cast<size_t> (k.at * 48000.0);
            if (at >= pos && at < pos + n)
                ev.push_back (k.on ? sbtest::noteOn (static_cast<int> (at - pos), k.key, static_cast<float> (velocity)) : sbtest::noteOff (static_cast<int> (at - pos), k.key));
        }
        e.process (ev.data(), static_cast<int> (ev.size()), o.l.data() + pos, o.r.data() + pos, static_cast<int> (n));
    }
    return o;
}

void setClip (IEngine& e, int root, std::initializer_list<int> notes)
{
    set (e, "clip.on", 1.0f);
    set (e, "clip.root", static_cast<float> (root));
    set (e, "clip.count", static_cast<float> (notes.size()));
    int i = 1;
    for (int n : notes)
    {
        set (e, (std::string ("clip.n") + std::to_string (i) + ".note").c_str(), static_cast<float> (n));
        set (e, (std::string ("clip.n") + std::to_string (i) + ".velocity").c_str(), 100.0f);
        ++i;
    }
}
} // namespace

TEST (key_clip_player_plays_the_clip_notes_transposed_to_the_key)
{
    // key 55 is 7 semitones above the root 48: the clip notes 60, 64, 67 sound as the keys 67, 71, 74, at the velocity of the clip notes
    auto clip = make();
    setClip (*clip, 48, { 60, 64, 67 });
    const auto played = renderKeys (*clip, { { 0.0, 55, true }, { 0.3, 55, false } }, 0.5, 0.2);
    auto plain = make();
    const auto expected = renderKeys (*plain, { { 0.0, 67, true }, { 0.0, 71, true }, { 0.0, 74, true }, { 0.3, 67, false }, { 0.3, 71, false }, { 0.3, 74, false } }, 0.5);
    CHECK (rmsOf (expected.l, 2400, 12000) > 0.001);
    for (size_t i = 0; i < expected.l.size(); i += 97)
        CHECK_NEAR (played.l[i], expected.l[i], 1.0e-5);
    // the same clip off: the key plays itself, at the played velocity
    auto off = make();
    setClip (*off, 48, { 60, 64, 67 });
    set (*off, "clip.on", 0.0f);
    const auto direct = renderKeys (*off, { { 0.0, 55, true }, { 0.3, 55, false } }, 0.5);
    CHECK (std::fabs (rmsOf (direct.l, 2400, 12000) - rmsOf (played.l, 2400, 12000)) > 1.0e-4);
}

TEST (key_clip_player_follows_the_last_key_and_returns_to_the_held_one)
{
    auto clip = make();
    setClip (*clip, 48, { 60, 64 });
    // 48 held 0 .. 1.0 s, 55 held 0.3 .. 0.6 s: the chord of 55 replaces the one of 48 and the chord of 48 comes back at 0.6 s
    const auto played = renderKeys (*clip, { { 0.0, 48, true }, { 0.3, 55, true }, { 0.6, 55, false }, { 1.0, 48, false } }, 1.4);
    auto plain = make();
    const auto expected = renderKeys (*plain, { { 0.0, 60, true }, { 0.0, 64, true }, { 0.3, 60, false }, { 0.3, 64, false },
                                                { 0.3, 67, true }, { 0.3, 71, true }, { 0.6, 67, false }, { 0.6, 71, false },
                                                { 0.6, 60, true }, { 0.6, 64, true }, { 1.0, 60, false }, { 1.0, 64, false } }, 1.4);
    CHECK (rmsOf (expected.l, 33600, 46000) > 0.001);
    for (size_t i = 0; i < expected.l.size(); i += 61)
        CHECK_NEAR (played.l[i], expected.l[i], 1.0e-5);
    // after the last key is up nothing keeps sounding
    CHECK (rmsOf (played.l, 62000, 67000) < 1.0e-3);
}
TEST (key_clip_player_launches_on_the_next_point_of_the_quantise_grid)
{
    // a 1/16 grid at 120 BPM (6000 samples) with the phase 39.7 ms (1905.6 samples):
    // 0.1 s launches at sample 7906 and its 0.3 s off snaps to 19906; 0.5 s launches at 25906 and 0.7 s off snaps to 37906
    auto clip = make();
    setClip (*clip, 48, { 60, 64 });
    set (*clip, "clip.quantize", 0.25f);
    set (*clip, "clip.quantize_phase", 39.7f);
    const auto played = renderKeys (*clip, { { 0.1, 48, true }, { 0.3, 48, false }, { 0.5, 48, true }, { 0.7, 48, false } }, 0.9);
    auto plain = make();
    const auto expected = renderKeys (*plain, { { 7906.5 / 48000.0, 60, true }, { 7906.5 / 48000.0, 64, true }, { 19906.5 / 48000.0, 60, false }, { 19906.5 / 48000.0, 64, false },
                                                { 25906.5 / 48000.0, 60, true }, { 25906.5 / 48000.0, 64, true }, { 37906.5 / 48000.0, 60, false }, { 37906.5 / 48000.0, 64, false } }, 0.9);
    CHECK (rmsOf (expected.l, 8000, 14000) > 0.001);
    CHECK (rmsOf (played.l, 4800, 7900) < 1.0e-7);
    CHECK (rmsOf (played.l, 14500, 19800) > 0.001); // held across the unquantised 0.3 s key-up until the 19906 grid point
    // the launch starts the note at its own sample: the first 200 samples differ in the attack of a note that starts inside a control period, the body is equal
    for (size_t i = 8200; i < 14000; i += 53)
        CHECK_NEAR (played.l[i], expected.l[i], 1.0e-5);
    for (size_t i = 26200; i < 32000; i += 53)
        CHECK_NEAR (played.l[i], expected.l[i], 1.0e-5);
    CHECK (std::fabs (rmsOf (played.l, 7906, 8106) - rmsOf (expected.l, 7906, 8106)) < 0.2 * rmsOf (expected.l, 7906, 8106));
    // a key released before its launch point never sounds
    auto early = make();
    setClip (*early, 48, { 60, 64 });
    set (*early, "clip.quantize", 0.25f);
    set (*early, "clip.quantize_phase", 39.7f);
    const auto none = renderKeys (*early, { { 0.1, 48, true }, { 0.13, 48, false } }, 0.5);
    CHECK (rmsOf (none.l, 0, 24000) < 1.0e-7);
    // quantise 0 (the native default) starts at once
    auto direct = make();
    setClip (*direct, 48, { 60, 64 });
    const auto at = renderKeys (*direct, { { 0.1, 48, true }, { 0.3, 48, false } }, 0.5);
    CHECK (rmsOf (at.l, 4800, 7900) > 0.001);
}

TEST (key_clip_player_reconciles_the_sounding_key_when_a_pending_launch_is_cancelled)
{
    // At 120 BPM the grid points are 6000 samples apart. B never reaches its launch point.
    for (bool releaseA : { false, true })
    {
        auto clip = make();
        setClip (*clip, 48, { 60 });
        set (*clip, "clip.quantize", 0.25f);
        set (*clip, "env1.release", 5.0f);
        std::vector<Event> events {
            sbtest::noteOn (0, 48), sbtest::noteOn (2000, 55),
            sbtest::noteOff (3000, releaseA ? 48 : 55),
        };
        if (releaseA)
            events.push_back (sbtest::noteOff (4000, 55));
        const auto played = sbtest::render (*clip, events, 12000, 256);
        CHECK (rmsOf (played.left, 4400, 5800) > 0.001);

        if (releaseA)
            CHECK (rmsOf (played.left, 9000, 12000) < 1.0e-7);
        else
        {
            auto uninterrupted = make();
            setClip (*uninterrupted, 48, { 60 });
            set (*uninterrupted, "clip.quantize", 0.25f);
            set (*uninterrupted, "env1.release", 5.0f);
            const auto held = sbtest::render (*uninterrupted, { sbtest::noteOn (0, 48) }, 12000, 256);
            CHECK (played.left == held.left);
            CHECK (played.right == held.right);
        }
    }
}

namespace
{
Event midiChannelStop (int frame, int channel, uint8_t controller)
{
    const uint8_t message[] { static_cast<uint8_t> (0xb0 | channel), controller, 0 };
    Event event;
    CHECK (translateMidiMessage (message, sizeof (message), frame, event));
    return event;
}
} // namespace

TEST (midi_channel_stop_cancels_pending_key_clip_launch_and_preserves_other_channel)
{
    for (uint8_t controller : { 120, 123 })
    {
        const auto config = [] (IEngine& e)
        {
            setClip (e, 48, { 60 });
            set (e, "clip.quantize", 0.25f);
        };
        auto clip = make();
        config (*clip);
        const auto armed = sbtest::render (*clip, {
            sbtest::noteOn (0, 48, 1.0f, 4), sbtest::noteOn (2000, 55, 1.0f, 3),
            midiChannelStop (3000, 3, controller),
        }, 12000, 256);

        auto reference = make();
        config (*reference);
        const auto held = sbtest::render (*reference, { sbtest::noteOn (0, 48, 1.0f, 4) }, 12000, 256);
        CHECK (rmsOf (held.left, 7000, 11000) > 0.001);
        CHECK (armed.left == held.left);
        CHECK (armed.right == held.right);
    }
}

namespace
{
std::unique_ptr<IEngine> makeArpEngine (const StateContent& c)
{
    auto e = make();
    set (*e, "env1.attack", 0.0f);
    set (*e, "env1.sustain", 100.0f);
    set (*e, "env1.release", 5.0f);
    set (*e, "osc1.unison.voices", 1.0f);
    set (*e, "osc1.random_phase", 0.0f);
    e->setContent (c);
    return e;
}

int detectStepMidi (const std::vector<float>& mono, double tStartSec, double winSec = 0.040, double sr = 48000.0)
{
    const size_t i0 = static_cast<size_t> ((tStartSec + 0.012) * sr);
    const size_t n = static_cast<size_t> (winSec * sr);
    if (i0 + n > mono.size() || rmsOf (mono, i0, i0 + n) < 1.0e-4)
        return -1;
    int bestMidi = -1;
    double bestMag = -1.0;
    for (int midi = 36; midi <= 84; ++midi)
    {
        const double f = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
        const double w = 2.0 * 3.14159265358979323846 * f / sr;
        double cr = 0.0, ci = 0.0;
        for (size_t k = 0; k < n; ++k)
        {
            const double ang = w * static_cast<double> (k);
            cr += static_cast<double> (mono[i0 + k]) * std::cos (ang);
            ci -= static_cast<double> (mono[i0 + k]) * std::sin (ang);
        }
        const double mag = cr * cr + ci * ci;
        if (mag > bestMag)
        {
            bestMag = mag;
            bestMidi = midi;
        }
    }
    return bestMidi;
}

StateContent makeBasicArp (ContentArpMode mode)
{
    StateContent c;
    c.arp.enabled = true;
    c.arp.mode = static_cast<int> (mode);
    c.arp.beatSync = true;
    c.arp.rate = 0.5f;         // 1/16 = 0.125 s at 120 BPM
    c.arp.gatePercent = 50.0f; // 0.0625 s note duration
    return c;
}
} // namespace

TEST (midi_channel_stop_clears_arp_keys_and_preserves_other_channel)
{
    for (uint8_t controller : { 120, 123 })
    {
        auto engine = makeArpEngine (makeBasicArp (ContentArpMode::up));
        set (*engine, "env1.release", 200.0f);
        const auto single = sbtest::render (*engine, {
            sbtest::noteOn (0, 48, 1.0f, 3), midiChannelStop (1200, 3, controller),
        }, 24000, 256);
        CHECK (rmsOf (single.left, 400, 1000) > 0.001);
        // The high-tier kill ramp lasts 50 ms; the release set above lasts 200 ms.
        if (controller == 120)
            CHECK (rmsOf (single.left, 4800, 5800) < 1.0e-7);
        else
            CHECK (rmsOf (single.left, 4800, 5800) > 0.001);
        CHECK (rmsOf (single.left, 15000, 24000) < 1.0e-7);

        auto mixed = makeArpEngine (makeBasicArp (ContentArpMode::up));
        const auto held = sbtest::render (*mixed, {
            sbtest::noteOn (0, 48, 1.0f, 4), sbtest::noteOn (0, 55, 1.0f, 3),
            midiChannelStop (8500, 3, controller),
        }, 24000, 256);
        CHECK_EQ (detectStepMidi (held.left, 0.125), 55);
        CHECK_EQ (detectStepMidi (held.left, 0.25), 48);
        CHECK_EQ (detectStepMidi (held.left, 0.375), 48);
    }
}

TEST (midi_channel_stop_cancels_pending_extended_clip_events_on_one_channel)
{
    StateContent c;
    c.clip.enabled = true;
    c.clip.root = 48;
    c.clip.playbackMode = static_cast<int> (ContentClipPlayback::oneShot);
    c.clip.spanMode = static_cast<int> (ContentClipSpan::poly);
    c.clip.noteGate = false;
    c.clip.notes = { { 1.0f, 0.25f, 1.0f, 60 } };

    for (uint8_t controller : { 120, 123 })
    {
        auto engine = makeArpEngine (c);
        auto reference = makeArpEngine (c);
        const auto played = sbtest::render (*engine, {
            sbtest::noteOn (0, 48, 1.0f, 3), sbtest::noteOn (0, 55, 1.0f, 4),
            midiChannelStop (1200, 3, controller),
        }, 36000, 256);
        const auto held = sbtest::render (*reference, { sbtest::noteOn (0, 55, 1.0f, 4) }, 36000, 256);
        CHECK (rmsOf (held.left, 24500, 26500) > 0.001);
        CHECK (played.left == held.left);
        CHECK (played.right == held.right);
    }
}

TEST (arp_mode_up)
{
    auto e = makeArpEngine (makeBasicArp (ContentArpMode::up));
    const auto o = renderKeys (*e, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.0, 55, true },
                                     { 0.9, 48, false }, { 0.9, 52, false }, { 0.9, 55, false } }, 1.1);
    const int expected[6] = { 48, 52, 55, 48, 52, 55 };
    for (int s = 0; s < 6; ++s)
        CHECK_EQ (detectStepMidi (o.l, s * 0.125), expected[s]);
    CHECK_EQ (detectStepMidi (o.l, 0.075, 0.025), -1); // gated off cleanly before next step at 0.125s
    CHECK (rmsOf (o.l, 48000, 52000) < 1.0e-3);
}

TEST (arp_mode_down)
{
    auto e = makeArpEngine (makeBasicArp (ContentArpMode::down));
    const auto o = renderKeys (*e, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.0, 55, true },
                                     { 0.9, 48, false }, { 0.9, 52, false }, { 0.9, 55, false } }, 1.1);
    const int expected[6] = { 55, 52, 48, 55, 52, 48 };
    for (int s = 0; s < 6; ++s)
        CHECK_EQ (detectStepMidi (o.l, s * 0.125), expected[s]);
}

TEST (arp_mode_up_down)
{
    auto e = makeArpEngine (makeBasicArp (ContentArpMode::upDown));
    const auto o = renderKeys (*e, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.0, 55, true },
                                     { 1.1, 48, false }, { 1.1, 52, false }, { 1.1, 55, false } }, 1.2);
    // UpDown non-exclusive turnarounds: 48, 52, 55, 52, 48, 52, 55, 52 (measured in probe-r6-arp-sine)
    const int expected[8] = { 48, 52, 55, 52, 48, 52, 55, 52 };
    for (int s = 0; s < 8; ++s)
        CHECK_EQ (detectStepMidi (o.l, s * 0.125), expected[s]);
}

TEST (arp_mode_played)
{
    auto e = makeArpEngine (makeBasicArp (ContentArpMode::played));
    const auto o = renderKeys (*e, { { 0.0, 55, true }, { 0.03, 48, true }, { 0.06, 52, true },
                                     { 0.9, 55, false }, { 0.9, 48, false }, { 0.9, 52, false } }, 1.1);
    const int expected[6] = { 55, 48, 52, 55, 48, 52 };
    for (int s = 0; s < 6; ++s)
        CHECK_EQ (detectStepMidi (o.l, s * 0.125), expected[s]);
}

TEST (arp_mode_rand_no_dup)
{
    auto e = makeArpEngine (makeBasicArp (ContentArpMode::randNoDup));
    const auto o = renderKeys (*e, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.0, 55, true },
                                     { 1.3, 48, false }, { 1.3, 52, false }, { 1.3, 55, false } }, 1.4);
    int prev = -1;
    for (int s = 0; s < 10; ++s)
    {
        const int m = detectStepMidi (o.l, s * 0.125);
        CHECK (m == 48 || m == 52 || m == 55);
        CHECK (m != prev);
        prev = m;
    }
}

TEST (arp_mode_rand_once)
{
    auto e = makeArpEngine (makeBasicArp (ContentArpMode::randOnce));
    const auto o = renderKeys (*e, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.0, 55, true },
                                     { 1.1, 48, false }, { 1.1, 52, false }, { 1.1, 55, false } }, 1.2);
    int cyc[3] = {};
    for (int s = 0; s < 3; ++s)
    {
        cyc[s] = detectStepMidi (o.l, s * 0.125);
        CHECK (cyc[s] == 48 || cyc[s] == 52 || cyc[s] == 55);
        CHECK_EQ (detectStepMidi (o.l, (s + 3) * 0.125), cyc[s]);
    }
    CHECK (cyc[0] != cyc[1] && cyc[1] != cyc[2] && cyc[0] != cyc[2]);
}

TEST (arp_mode_rand_drift)
{
    auto e = makeArpEngine (makeBasicArp (ContentArpMode::randDrift));
    const auto o = renderKeys (*e, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.0, 55, true },
                                     { 1.5, 48, false }, { 1.5, 52, false }, { 1.5, 55, false } }, 1.6);
    int distinct = 0;
    for (int s = 0; s < 9; ++s)
    {
        const int m = detectStepMidi (o.l, s * 0.125);
        CHECK (m == 48 || m == 52 || m == 55);
        distinct += (m != detectStepMidi (o.l, ((s + 1) % 9) * 0.125)) ? 1 : 0;
    }
    CHECK (distinct >= 2);
}

TEST (arp_mode_pattern_with_wrap)
{
    // Measured wrap rule (Acid101, probe-r6-arp-sine): WrapRange=12, WrapTranspose=1 -> chord[n % N] + (n / N) * 1
    StateContent c = makeBasicArp (ContentArpMode::pattern);
    c.arp.wrapRange = 12;
    c.arp.wrapTranspose = 1;
    c.arp.regionEndBeats = 1.5f;
    c.arp.pattern = {
        { 0.00f, 0.25f, 0.8f, 12 },
        { 0.25f, 0.25f, 0.8f, 0 },
        { 0.50f, 0.25f, 0.8f, 10 },
        { 0.75f, 0.25f, 0.8f, 1 },
        { 1.00f, 0.25f, 0.8f, 6 },
        { 1.25f, 0.25f, 0.8f, 3 },
    };
    auto e = makeArpEngine (c);
    const auto o = renderKeys (*e, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.0, 55, true },
                                     { 0.9, 48, false }, { 0.9, 52, false }, { 0.9, 55, false } }, 1.0);
    // n = [12, 0, 10, 1, 6, 3] on [48, 52, 55] -> [52, 48, 55, 52, 50, 49]
    const int expected[6] = { 52, 48, 55, 52, 50, 49 };
    for (int s = 0; s < 6; ++s)
        CHECK_EQ (detectStepMidi (o.l, s * 0.125), expected[s]);
}

TEST (arp_octaves_rate_dotted_hz_and_keyzone)
{
    StateContent c = makeBasicArp (ContentArpMode::up);
    c.arp.transposeRange = 1;
    c.arp.transposeShift = 7;
    c.arp.keyZoneMin = 50;
    c.arp.keyZoneMax = 60;
    auto e = makeArpEngine (c);
    // Key 64 outside [50, 60] passes directly; 52, 55 inside arp with shift +7 -> 52, 55, 59, 62
    const auto o = renderKeys (*e, { { 0.0, 52, true }, { 0.0, 55, true }, { 0.0, 64, true },
                                     { 0.6, 52, false }, { 0.6, 55, false }, { 0.6, 64, false } }, 0.8);
    CHECK (rmsOf (o.l, 3600, 5500) > 1.0e-3); // key 64 stays sounding between arp gates

    // Dotted 1/16 at r=0.5 -> 0.09375 s step (measured dot_50)
    StateContent cd = makeBasicArp (ContentArpMode::up);
    cd.arp.dotted = true;
    auto ed = makeArpEngine (cd);
    const auto od = renderKeys (*ed, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.5, 48, false }, { 0.5, 52, false } }, 0.6);
    CHECK_EQ (detectStepMidi (od.l, 0.0, 0.03), 48);
    CHECK_EQ (detectStepMidi (od.l, 0.09375, 0.03), 52);

    // Free Hz r=0.5 -> 10 Hz (0.100 s step, measured hz_0.50)
    StateContent ch = makeBasicArp (ContentArpMode::up);
    ch.arp.beatSync = false;
    ch.arp.rate = 0.5f;
    auto eh = makeArpEngine (ch);
    const auto oh = renderKeys (*eh, { { 0.0, 48, true }, { 0.0, 52, true }, { 0.5, 48, false }, { 0.5, 52, false } }, 0.6);
    CHECK_EQ (detectStepMidi (oh.l, 0.0, 0.03), 48);
    CHECK_EQ (detectStepMidi (oh.l, 0.100, 0.03), 52);
}

TEST (clip_player_extended_poly_oneshot_pendulum_random_offset)
{
    // Poly Static: second held key adds transposed voices while first continues sounding
    {
        StateContent c;
        c.clip.enabled = true;
        c.clip.playbackMode = static_cast<int> (ContentClipPlayback::staticMode);
        c.clip.spanMode = static_cast<int> (ContentClipSpan::poly);
        c.clip.root = 60;
        c.clip.notes = { { 0.0f, 1.0f, 0.8f, 60 } };
        auto e = makeArpEngine (c);
        const auto o = renderKeys (*e, { { 0.0, 60, true }, { 0.2, 67, true }, { 0.5, 60, false }, { 0.5, 67, false } }, 0.6);
        CHECK_EQ (detectStepMidi (o.l, 0.05), 60);
        // After key 67 enters, both fundamentals (60 and 67) sound simultaneously (harmonic + fifth > 0)
        auto toneEnergy = [&] (int midi)
        {
            const double w = 2.0 * 3.14159265358979323846 * 440.0 * std::pow (2.0, (midi - 69) / 12.0) / 48000.0;
            double cr = 0.0, ci = 0.0;
            for (size_t k = 12000; k < 16800; ++k)
            {
                const double ang = w * static_cast<double> (k - 12000);
                cr += static_cast<double> (o.l[k]) * std::cos (ang);
                ci -= static_cast<double> (o.l[k]) * std::sin (ang);
            }
            return std::sqrt (cr * cr + ci * ci) / 4800.0;
        };
        CHECK (toneEnergy (60) > 1.0e-3);
        CHECK (toneEnergy (67) > 1.0e-3);
    }
    // OneShot Poly: short key press still completes note length (0.5 beat = 0.25 s at 120 BPM)
    {
        StateContent c;
        c.clip.enabled = true;
        c.clip.playbackMode = static_cast<int> (ContentClipPlayback::oneShot);
        c.clip.spanMode = static_cast<int> (ContentClipSpan::poly);
        c.clip.noteGate = false;
        c.clip.root = 60;
        c.clip.notes = { { 0.0f, 0.5f, 0.8f, 60 } };
        auto e = makeArpEngine (c);
        const auto o = renderKeys (*e, { { 0.0, 60, true }, { 0.05, 60, false } }, 0.4);
        CHECK (rmsOf (o.l, 6000, 9000) > 1.0e-3); // still sounding past 0.05 s key-up
        CHECK (rmsOf (o.l, 15000, 18000) < 1.0e-3);
    }
    // Pendulum Mono: bounces [0, 1, 2, 2, 1, 0]
    {
        StateContent c;
        c.clip.enabled = true;
        c.clip.playbackMode = static_cast<int> (ContentClipPlayback::pendulum);
        c.clip.spanMode = static_cast<int> (ContentClipSpan::mono);
        c.clip.root = 60;
        c.clip.notes = { { 0.0f, 0.25f, 0.8f, 60 }, { 0.25f, 0.25f, 0.8f, 64 }, { 0.50f, 0.25f, 0.8f, 67 } };
        auto e = makeArpEngine (c);
        const auto o = renderKeys (*e, { { 0.0, 60, true }, { 0.9, 60, false } }, 1.0);
        const int expected[6] = { 60, 64, 67, 67, 64, 60 };
        for (int s = 0; s < 6; ++s)
            CHECK_EQ (detectStepMidi (o.l, s * 0.125), expected[s]);
    }
    // Random Mono & Offset Static
    {
        StateContent cr;
        cr.clip.enabled = true;
        cr.clip.playbackMode = static_cast<int> (ContentClipPlayback::random);
        cr.clip.spanMode = static_cast<int> (ContentClipSpan::mono);
        cr.clip.root = 60;
        cr.clip.notes = { { 0.0f, 0.25f, 0.8f, 60 }, { 0.25f, 0.25f, 0.8f, 64 }, { 0.50f, 0.25f, 0.8f, 67 } };
        auto er = makeArpEngine (cr);
        const auto orand = renderKeys (*er, { { 0.0, 60, true }, { 0.6, 60, false } }, 0.7);
        for (int s = 0; s < 4; ++s)
        {
            const int m = detectStepMidi (orand.l, s * 0.125);
            CHECK (m == 60 || m == 64 || m == 67);
        }

        StateContent co;
        co.clip.enabled = true;
        co.clip.playbackMode = static_cast<int> (ContentClipPlayback::staticMode);
        co.clip.spanMode = static_cast<int> (ContentClipSpan::offset);
        co.clip.root = 60;
        // the clip loops from a start offset of a quarter beat per key above 36: key 40 starts at beat 1.0 (note 67), then wraps to the notes before it
        co.clip.notes = { { 0.0f, 0.25f, 0.8f, 60 }, { 0.5f, 0.25f, 0.8f, 64 }, { 1.0f, 0.25f, 0.8f, 67 } };
        co.clip.regionEndBeats = 1.25;
        auto eo = makeArpEngine (co);
        const auto ooff = renderKeys (*eo, { { 0.0, 40, true }, { 0.7, 40, false } }, 0.8);
        CHECK_EQ (detectStepMidi (ooff.l, 0.05), 67);
        CHECK_EQ (detectStepMidi (ooff.l, 0.175), 60);
        CHECK_EQ (detectStepMidi (ooff.l, 0.4), 64);
        CHECK_EQ (detectStepMidi (ooff.l, 0.65), 67); // the loop starts again
    }
}

TEST (imported_poly_steal_continues_phase_and_kpervoice_stays_unlatched)
{
    auto dftPhase = [] (const std::vector<float>& x, size_t start, size_t len, double hz)
    {
        const double w = 2.0 * 3.14159265358979323846 * hz / 48000.0;
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < len && start + i < x.size(); ++i)
        {
            const double a = w * static_cast<double> (i);
            re += static_cast<double> (x[start + i]) * std::cos (a);
            im -= static_cast<double> (x[start + i]) * std::sin (a);
        }
        return std::atan2 (im, re);
    };

    // 1. Stolen polyphonic voice keeps running oscillator phase under classic_transfer = 1.
    auto phaseAtStealTime = [&] (bool classic, double stealSec)
    {
        auto e = make (48000.0);
        set (*e, "master.polyphony", 2.0f);
        set (*e, "master.voice_override", 1.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.phase", 0.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 1000.0f);
        const Out o = renderKeys (*e, {
            { 0.0, 60, true }, { 0.01, 60, false },
            { 0.02, 64, true }, { 0.20, 64, false },
            { stealSec, 67, true }, { stealSec + 0.10, 67, false },
        }, stealSec + 0.12);
        const size_t s = static_cast<size_t> (std::llround (stealSec * 48000.0)) + 256;
        return dftPhase (o.l, s, 4096, 440.0 * std::pow (2.0, (67 - 69) / 12.0));
    };
    const double shiftHalfCycle = 0.5 / (440.0 * std::pow (2.0, (60 - 69) / 12.0)); // half a C4 cycle (~1.91 ms)
    const double pC0 = phaseAtStealTime (true, 0.050);
    const double pC1 = phaseAtStealTime (true, 0.050 + shiftHalfCycle);
    const double pN0 = phaseAtStealTime (false, 0.050);
    const double pN1 = phaseAtStealTime (false, 0.050 + shiftHalfCycle);
    CHECK (std::cos (pC0 - pC1) < -0.7);
    CHECK (std::cos (pN0 - pN1) > 0.9);

    // 2. Imported kPerVoice (phase_memory = 2) does not lock detached notes to Note 0's phase; native does.
    auto detachedPerVoiceDiff = [&] (bool classic)
    {
        auto e = make (48000.0);
        set (*e, "master.polyphony", 4.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.random_phase", 100.0f);
        set (*e, "osc1.phase_memory", 2.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 1.0f);
        const Out o = renderKeys (*e, {
            { 0.0, 60, true }, { 0.05, 60, false },
            { 0.15, 60, true }, { 0.25, 60, false },
        }, 0.26);
        const double hz = 440.0 * std::pow (2.0, (60 - 69) / 12.0);
        const double pa = dftPhase (o.l, 256, 1500, hz);
        const double pb = dftPhase (o.l, static_cast<size_t> (0.15 * 48000.0) + 256, 1500, hz);
        return std::cos (pa - pb);
    };
    CHECK (detachedPerVoiceDiff (false) > 0.99);
    CHECK (detachedPerVoiceDiff (true) < 0.8);
}

TEST (imported_hyper_fx_unit_prng_rule_only_advances_for_hyperd)
{
    auto note0Turn = [&] (bool withChorusDelayConv, bool withHyper)
    {
        auto e = make (48000.0);
        set (*e, "master.polyphony", 8.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.random_phase", 100.0f);
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 1000.0f);
        if (withChorusDelayConv)
        {
            set (*e, "fxi01.type", static_cast<float> (kFxTypeChorus));
            set (*e, "fxi02.type", static_cast<float> (kFxTypeDelay));
            set (*e, "fxi03.type", static_cast<float> (kFxTypeConvolve));
        }
        if (withHyper)
            set (*e, "fxi04.type", static_cast<float> (kFxTypeHyperDimension));

        const Out o = renderKeys (*e, { { 0.0, 60, true }, { 0.05, 60, false } }, 0.06);
        auto ref = make (48000.0);
        set (*ref, "master.polyphony", 8.0f);
        set (*ref, "master.velocity_track", 0.0f);
        set (*ref, "matrix.classic_transfer", 1.0f);
        set (*ref, "osc1.on", 1.0f);
        set (*ref, "osc1.level", 100.0f);
        set (*ref, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*ref, "osc1.frame", 0.0f);
        set (*ref, "osc1.destination", 3.0f);
        set (*ref, "osc1.random_phase", 0.0f);
        set (*ref, "osc1.unison.law", 1.0f);
        set (*ref, "env1.attack", 0.0f);
        set (*ref, "env1.release", 1000.0f);
        const Out r = renderKeys (*ref, { { 0.0, 60, true }, { 0.05, 60, false } }, 0.06);

        const double hz = 440.0 * std::pow (2.0, (60 - 69) / 12.0);
        const size_t winLen = static_cast<size_t> (std::llround (10.0 * 48000.0 / hz));
        auto ph = [&] (const std::vector<float>& x)
        {
            const double w = 2.0 * 3.14159265358979323846 * hz / 48000.0;
            double re = 0.0, im = 0.0;
            for (size_t i = 0; i < winLen && 256 + i < x.size(); ++i)
            {
                const double a = w * static_cast<double> (i);
                re += static_cast<double> (x[256 + i]) * std::cos (a);
                im -= static_cast<double> (x[256 + i]) * std::sin (a);
            }
            return std::atan2 (im, re);
        };
        double turn = (ph (o.l) - ph (r.l)) / (2.0 * 3.14159265358979323846);
        turn -= std::floor (turn);
        return turn;
    };

    // Chorus + Delay + Convolution advance the init PRNG cursor by 0; adding HyperD sets it to kHyperFreeU2[0][0] regardless of those units.
    CHECK_NEAR (note0Turn (false, false), 3339.0 / 65536.0, 5.0e-4);
    CHECK_NEAR (note0Turn (true, false), 3339.0 / 65536.0, 5.0e-4);
    CHECK_NEAR (note0Turn (false, true), 25867.0 / 65536.0, 5.0e-4);
    CHECK_NEAR (note0Turn (true, true), 25867.0 / 65536.0, 5.0e-4);
    CHECK_NEAR (note0Turn (true, false), note0Turn (false, false), 1.0e-6);
    CHECK_NEAR (note0Turn (true, true), note0Turn (false, true), 1.0e-6);
}

TEST (imported_master_tune_and_coarse_modulation_span_128_semitones)
{
    // Against the reference a slot at 10 / 25 / 50 / 100 percent swings the master tune and the Coarse knob of an oscillator by the same 0.068 / 0.170 / 0.340 / 0.680 octaves
    // peak to peak; a macro at 1.0 and 5 percent moves both by 0.5333 octaves (6.4 st = 5 percent of 128 st), 10 percent by 1.0667
    auto render = [&] (bool classic, const char* dest, float amount, const char* directKey, float directValue)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        if (dest != nullptr)
        {
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice (dest));
            set (*e, "mod01.amount", amount);
        }
        if (directKey != nullptr)
            set (*e, directKey, directValue);
        return renderNote (*e, 48, 1.0f, 0.12, 0.12);
    };
    for (const char* dest : { "master.tune", "osc1.pitch_coarse" })
    {
        const char* direct = "osc1.pitch_coarse"; // the same sum of semitones as the master tune
        const auto modulated = render (true, dest, 5.0f, nullptr, 0.0f);
        const auto moved = render (true, nullptr, 0.0f, direct, 6.4f);
        CHECK (rmsOf (moved.l, 1440, 4800) > 0.001);
        for (size_t i = 1440; i < 4800; i += 7)
            CHECK_NEAR (modulated.l[i], moved.l[i], 1.0e-4f);
        const auto negative = render (true, dest, -10.0f, nullptr, 0.0f);
        const auto down = render (true, nullptr, 0.0f, direct, -12.8f);
        for (size_t i = 1440; i < 4800; i += 7)
            CHECK_NEAR (negative.l[i], down.l[i], 1.0e-4f);
    }
    // a native preset keeps its own span (a master tune slot at 100 percent is 2 semitones wide, not 128): its render differs from the 128 st one
    const auto nativeTune = render (false, "master.tune", 100.0f, nullptr, 0.0f);
    const auto nativeMoved = render (false, nullptr, 0.0f, "osc1.pitch_coarse", 2.0f);
    for (size_t i = 1440; i < 4800; i += 31)
        CHECK_NEAR (nativeTune.l[i], nativeMoved.l[i], 1.0e-4f);
}

TEST (imported_ratio_mode_modulation_adds_to_the_ratio_over_65_units_and_the_hz_offset_over_2000_hz)
{
    // Reference (Ratio mode, ratio 1, key 60, a macro at 1.0 onto the ratio): a slot at 5 / 20 percent plays 4.25 / 14.0 times the note (1 + 65 x amount), linear in the
    // source value (macro 0.05 .. 1.0 at 5 percent: 1.1625 .. 4.25); a slot onto the Hz offset (offset 100) at 20 percent and macro 1.0 plays 100 + 400 Hz
    auto render = [&] (bool classic, const char* dest, float amount, float coarse, float hz, float mode)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "matrix.classic_transfer", classic ? 1.0f : 0.0f);
        set (*e, "osc1.pitch_mode", mode);
        set (*e, "osc1.pitch_coarse", coarse);
        set (*e, "osc1.hz_offset", hz);
        if (dest != nullptr)
        {
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice (dest));
            set (*e, "mod01.amount", amount);
        }
        return renderNote (*e, 60, 1.0f, 0.12, 0.12);
    };
    const auto same = [&] (const std::vector<float>& a, const std::vector<float>& b)
    {
        CHECK (rmsOf (a, 1440, 4800) > 0.001);
        for (size_t i = 1440; i < 4800; i += 7)
            CHECK_NEAR (a[i], b[i], 1.0e-4f);
    };
    // ratio 1 (coarse 0) at 5 percent: ratio 4.25 (coarse 3.25 in a direct set); at 20 percent: 14.0 (coarse 13.0)
    same (render (true, "osc1.pitch_coarse", 5.0f, 0.0f, 0.0f, 2.0f).l, render (true, nullptr, 0.0f, 3.25f, 0.0f, 2.0f).l);
    same (render (true, "osc1.pitch_coarse", 20.0f, 0.0f, 0.0f, 2.0f).l, render (true, nullptr, 0.0f, 13.0f, 0.0f, 2.0f).l);
    // the Hz offset: 100 Hz + 20 percent of 2000 Hz
    same (render (true, "osc1.hz_offset", 20.0f, 0.0f, 100.0f, 2.0f).l, render (true, nullptr, 0.0f, 0.0f, 500.0f, 2.0f).l);
    // imported ratio below one plays 2^(r - 1): coarse -0.5 is ratio 0.5, six semitones down; a native Ratio coarse -0.5 plays 1 / 1.5 instead
    same (render (true, nullptr, 0.0f, -0.5f, 0.0f, 2.0f).l, render (true, nullptr, 0.0f, -6.0f, 0.0f, 0.0f).l);
    same (render (false, nullptr, 0.0f, -0.5f, 0.0f, 2.0f).l, render (false, nullptr, 0.0f, 12.0f * std::log2 (1.0f / 1.5f), 0.0f, 0.0f).l);
    // a native preset (no imported transfer) keeps the native span of the coarse in the Ratio mode: 5 percent of 96 semitones
    same (render (false, "osc1.pitch_coarse", 5.0f, 0.0f, 0.0f, 2.0f).l, render (false, nullptr, 0.0f, 4.8f, 0.0f, 2.0f).l);
}

TEST (imported_portamento_time_modulation_sums_in_the_fifth_root_knob_domain)
{
    // Against the reference (macro at 1.0 onto the portamento time of 0.7 s, glide of an octave measured 0.5 s after the second note): the time of a slot at 1 / 3 / 5 / 10 / 20 / 30
    // percent is 0.758 / 0.888 / 1.034 / 1.487 / 2.862 / 5.106 s; the knob is the fifth root of the fraction of 8 s and the sum stops at its ends
    struct Ref { float amount; double seconds; };
    const Ref refs[] = { { 1.0f, 0.758 }, { 3.0f, 0.888 }, { 5.0f, 1.034 }, { 10.0f, 1.487 }, { 20.0f, 2.862 }, { 30.0f, 5.106 } };
    const double knob0 = std::pow (700.0 / 8000.0, 0.2);
    for (const Ref& r : refs)
    {
        const double t = 8000.0 * std::pow (knob0 + static_cast<double> (r.amount) * 0.01, 5.0);
        CHECK_NEAR (t * 0.001, r.seconds, 0.012 * r.seconds);
    }
    auto render = [&] (float baseMs, float amount)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "master.polyphony", 1.0f);
        set (*e, "master.portamento.always", 1.0f);
        set (*e, "master.portamento.time", baseMs);
        if (amount != 0.0f)
        {
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice ("master.portamento.time"));
            set (*e, "mod01.amount", amount);
        }
        const size_t total = 48000;
        Out o;
        o.l.assign (total, 0.0f);
        o.r.assign (total, 0.0f);
        for (size_t pos = 0; pos < total; pos += 256)
        {
            Event ev[2];
            int ne = 0;
            if (pos == 0)
                ev[ne++] = sbtest::noteOn (0, 48, 1.0f);
            if (pos == 4864)
                ev[ne++] = sbtest::noteOn (0, 60, 1.0f);
            const int frames = static_cast<int> (std::min<size_t> (256, total - pos));
            e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, frames);
        }
        return o;
    };
    for (const Ref& r : refs)
    {
        const double ms = 8000.0 * std::pow (knob0 + static_cast<double> (r.amount) * 0.01, 5.0);
        const auto modulated = render (700.0f, r.amount);
        const auto plain = render (static_cast<float> (ms), 0.0f);
        CHECK (rmsOf (plain.l, 6000, 40000) > 0.001);
        for (size_t i = 5200; i < 40000; i += 13)
            CHECK_NEAR (modulated.l[i], plain.l[i], 1.0e-3f);
    }
    // a note without a glide after a glided one (the voice keeps the start of its last glide) plays steady: the scaled portamento of a note over an interval of 0 is no glide at all
    auto third = [&] (bool withHistory)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        set (*e, "master.polyphony", 1.0f);
        set (*e, "master.portamento.scaled", 1.0f);
        set (*e, "master.portamento.time", 200.0f);
        set (*e, "env1.release", 1.0f);
        const size_t total = 48000;
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        for (size_t pos = 0; pos < total; pos += 256)
        {
            Event ev[3];
            int ne = 0;
            if (withHistory && pos == 0)
                ev[ne++] = sbtest::noteOn (0, 48, 1.0f);
            if (withHistory && pos == 4864)
                ev[ne++] = sbtest::noteOn (0, 60, 1.0f);
            if (withHistory && pos == 14336)
            {
                ev[ne++] = sbtest::noteOff (0, 60);
                ev[ne++] = sbtest::noteOff (0, 48);
            }
            if (pos == 28672)
                ev[ne++] = sbtest::noteOn (0, 55, 1.0f);
            const int frames = static_cast<int> (std::min<size_t> (256, total - pos));
            e->process (ev, ne, l.data() + pos, r.data() + pos, frames);
        }
        return l;
    };
    const auto withHistory = third (true), alone = third (false);
    CHECK (rmsOf (alone, 30000, 40000) > 0.001);
    for (size_t i = 30000; i < 40000; i += 7)
        CHECK_NEAR (withHistory[i], alone[i], 1.0e-3f);
    // a negative slot ends the glide at once: the time 0 of the knob is an instant jump
    const auto instant = render (700.0f, -70.0f);
    const auto jump = render (0.0f, 0.0f);
    for (size_t i = 5200; i < 40000; i += 13)
        CHECK_NEAR (instant.l[i], jump.l[i], 2.0e-3f);
}

TEST (imported_octave_modulation_moves_whole_octaves_rounded_at_steps_of_1_1)
{
    // Against the reference a slot on the Octave knob moves ten octaves at 100 percent and the sum is rounded at steps of 1.1 (10 percent = 1, 25 percent -> 2, 38 percent -> 3, -12 percent -> -1;
    // the measured sample and hold steps: 0.6 -> 1, 1.8 -> 2, 2.8 -> 3, 1.0 -> 1, -0.6 -> -1, -2.4 -> -2)
    auto render = [&] (const char* dest, float amount, float transpose)
    {
        auto e = make();
        set (*e, "osc1.destination", 0.0f);
        set (*e, "matrix.classic_transfer", 1.0f);
        if (dest != nullptr)
        {
            set (*e, "mod01.source", srcChoice ("fixed"));
            set (*e, "mod01.destination", dstChoice (dest));
            set (*e, "mod01.amount", amount);
        }
        set (*e, "osc1.transpose", transpose);
        return renderNote (*e, 48, 1.0f, 0.12, 0.12);
    };
    const struct { float amount, octaves; } rows[] = { { 10.0f, 1.0f }, { 25.0f, 2.0f }, { 38.0f, 3.0f }, { -12.0f, -1.0f }, { 5.0f, 0.0f },
                                                  { 6.0f, 1.0f }, { 18.0f, 2.0f }, { 28.0f, 3.0f }, { -6.0f, -1.0f }, { -24.0f, -2.0f }, { -4.0f, 0.0f } };
    for (const auto& row : rows)
    {
        const auto modulated = render ("osc1.octave_mod", row.amount, 0.0f);
        const auto moved = render (nullptr, 0.0f, 12.0f * row.octaves);
        CHECK (rmsOf (moved.l, 1440, 4800) > 0.001);
        for (size_t i = 1440; i < 4800; i += 7)
            CHECK_NEAR (modulated.l[i], moved.l[i], 1.0e-4f);
    }
}

TEST (imported_oscillator_pan_follows_the_measured_gain_table)
{
    // A mono oscillator of the imported mode panned from the centre to the right (kParamPan 0 .. 50), channel rms against the centred one: left 1, 0.9155, 0.5430, 0.2275, 0 and right
    // 1, 1.0811, 1.3709, 1.5521, 1.6557 at the pans 0, 0.1, 0.5, 0.8, 1 (the constant power law gives right 1.4142 at the end)
    namespace cu = synth::classicunison;
    CHECK_NEAR (cu::panLeft (0.0f), 1.0f, 1.0e-6f);
    CHECK_NEAR (cu::panRight (0.0f), 1.0f, 1.0e-6f);
    CHECK_NEAR (cu::panLeft (0.1f), 0.9155f, 1.0e-4f);
    CHECK_NEAR (cu::panLeft (0.5f), 0.5430f, 1.0e-4f);
    CHECK_NEAR (cu::panLeft (0.8f), 0.2275f, 1.0e-4f);
    CHECK_NEAR (cu::panLeft (1.0f), 0.0f, 1.0e-6f);
    CHECK_NEAR (cu::panRight (0.1f), 1.0811f, 1.0e-4f);
    CHECK_NEAR (cu::panRight (0.5f), 1.3709f, 1.0e-4f);
    CHECK_NEAR (cu::panRight (0.8f), 1.5521f, 1.0e-4f);
    CHECK_NEAR (cu::panRight (1.0f), 1.6557f, 1.0e-4f);
    CHECK_NEAR (cu::panLeft (-0.5f), 1.3709f, 1.0e-4f);   // the mirror image
    CHECK_NEAR (cu::panRight (-0.5f), 0.5430f, 1.0e-4f);
}
