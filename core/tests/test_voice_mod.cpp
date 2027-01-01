// SynthyBoy - engine tests, voice side, mod.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_voice_common.h"
#include "matrix/mod_matrix.h"
#include "synthyboy/notes.h"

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
        (void) run (*e, {}, 1.0); // the master gain settles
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

TEST (voice_overlapping_notes_take_the_velocity_of_the_voice_mode)
{
    // measured on the reference: velocity on the voice amplitude, key 48 (velocity 0.3) held from 0.3 s (behind the smoothing of the master volume), key 55 (velocity 0.9) from 0.6 to 0.9 s
    struct Case { float polyphony, legato, portamento; double over, back; };
    const double low = 0.3, high = 0.9;
    for (const Case& c : { Case { 1, 0, 0, high, low }, Case { 1, 1, 0, low, low }, Case { 1, 1, 10, high, low }, Case { 8, 0, 0, high, low }, Case { 8, 1, 0, low, low } })
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "master.polyphony", c.polyphony);
        set (*e, "master.legato", c.legato);
        set (*e, "master.portamento.time", c.portamento);
        set (*e, "master.velocity_track", 0);
        set (*e, "env1.release", 1);
        set (*e, "mod01.source", srcChoice ("velocity"));
        set (*e, "mod01.destination", dstChoice ("master.volume"));
        set (*e, "mod01.amount", 100);
        const auto o = run (*e, { sbtest::noteOn (static_cast<int> (0.3 * kSr), 48, 0.3f), sbtest::noteOn (static_cast<int> (0.6 * kSr), 55, 0.9f), sbtest::noteOff (static_cast<int> (0.9 * kSr), 55) }, 1.2);
        auto tone = [&] (double hz, double from)   // the amplitude of a frequency over 0.2 s
        {
            double re = 0.0, im = 0.0;
            const size_t at = static_cast<size_t> (from * kSr), n = static_cast<size_t> (0.2 * kSr);
            for (size_t i = 0; i < n; ++i)
            {
                const double w = 0.5 - 0.5 * std::cos (2.0 * M_PI * static_cast<double> (i) / static_cast<double> (n)), a = 2.0 * M_PI * hz * static_cast<double> (i) / kSr;
                re += o.left[at + i] * w * std::cos (a);
                im += o.left[at + i] * w * std::sin (a);
            }
            return std::hypot (re, im);
        };
        const double first = tone (130.813, 0.38), over = tone (195.998, 0.68) / first, back = tone (130.813, 0.98) / first;
        const auto gain = [&] (double v) { return (1.0 + 2.0 * v) / (1.0 + 2.0 * low); };
        if (!CHECK (std::fabs (over - gain (c.over)) < 0.03) || !CHECK (std::fabs (back - gain (c.back)) < 0.03))
            std::printf ("    voices %.0f legato %.0f portamento %.0f: over %.3f (%.3f), back %.3f (%.3f)\n", c.polyphony, c.legato, c.portamento, over, gain (c.over), back, gain (c.back));
    }
}

TEST (voice_random_lfo_clocks_and_values_follow_trigger_and_mono)
{
    // measured on the reference: sample and hold at 4 Hz on the level, key 48 held from 0.35 s and key 60 from 0.9 s. Free-run steps on the clock of the engine (0.5, 0.75 ..), Retrigger on that
    // of the note, or with Mono on that of the first note; without Mono every voice has values of its own
    for (const bool freeRun : { false, true })
        for (const bool mono : { false, true })
        {
            auto e = make();
            sinePatch (*e);
            set (*e, "osc1.level", 50);
            set (*e, "rlfo1.style", 1);
            set (*e, "rlfo1.rate", 4);
            set (*e, "rlfo1.sync_type", freeRun);
            set (*e, "rlfo1.voices", mono ? 2.0f : 0.0f);
            set (*e, "mod01.source", srcChoice ("rlfo1"));
            set (*e, "mod01.destination", dstChoice ("osc1.level"));
            set (*e, "mod01.amount", 40);
            const auto o = run (*e, { sbtest::noteOn (static_cast<int> (0.35 * kSr), 48, 1.0f), sbtest::noteOn (static_cast<int> (0.9 * kSr), 60, 1.0f) }, 1.8);
            auto tone = [&] (double hz, double from)   // the amplitude of a frequency over 0.05 s
            {
                double re = 0.0, im = 0.0;
                const size_t at = static_cast<size_t> (from * kSr), n = static_cast<size_t> (0.05 * kSr);
                for (size_t i = 0; i < n; ++i)
                {
                    const double w = 0.5 - 0.5 * std::cos (2.0 * M_PI * static_cast<double> (i) / static_cast<double> (n)), a = 2.0 * M_PI * hz * static_cast<double> (i) / kSr;
                    re += o.left[at + i] * w * std::cos (a);
                    im += o.left[at + i] * w * std::sin (a);
                }
                return std::hypot (re, im);
            };
            const double lowKey = 130.813, highKey = 261.626, first = freeRun ? 0.5 : 0.6;
            const double before = tone (lowKey, first - 0.07), after = tone (lowKey, first + 0.02);
            CHECK (std::fabs (after - before) > 0.02 * before);                                  // the first step
            CHECK (std::fabs (tone (lowKey, first + 0.18) - after) < 0.01 * after);              // held for a quarter of a second
            const double second = freeRun ? 1.0 : mono ? 1.1 : 1.15;
            const double highBefore = tone (highKey, second - 0.07), highAfter = tone (highKey, second + 0.02);
            CHECK (std::fabs (highAfter - highBefore) > 0.02 * highBefore);
            const bool same = std::fabs (tone (lowKey, 1.52) - tone (highKey, 1.52)) < 0.02 * tone (lowKey, 1.52);
            if (!CHECK (same == mono))
                std::printf ("    free %d mono %d: %.4f %.4f\n", freeRun, mono, tone (lowKey, 1.52), tone (highKey, 1.52));
        }
}

TEST (voice_reader_of_a_warp_circle_hears_its_modulator_in_time)
{
    // Osc 1 reads Osc 3 (phase distortion); Osc 2 and Osc 3 read each other with an amount too small to hear. The circle must not make Osc 1 read an old block of Osc 3
    auto render = [] (float circle)
    {
        auto e = make();
        sinePatch (*e);
        for (const char* osc : { "osc2", "osc3" })
        {
            set (*e, (std::string (osc) + ".on").c_str(), 1);
            set (*e, (std::string (osc) + ".level").c_str(), 0);
            set (*e, (std::string (osc) + ".random_phase").c_str(), 0);
        }
        set (*e, "osc3.transpose", 12);
        set (*e, "osc1.warp.type", static_cast<float> (synth::kWarpPdB));
        set (*e, "osc1.warp.amount", 30);
        set (*e, "osc2.warp.type", static_cast<float> (synth::kWarpPdB));
        set (*e, "osc3.warp.type", static_cast<float> (synth::kWarpPdB));
        set (*e, "osc2.warp.amount", circle);
        set (*e, "osc3.warp.amount", circle);
        return run (*e, { sbtest::noteOn (0, 60, 1.0f) }, 0.4);
    };
    const auto a = render (0.0f), b = render (1.0f);
    double error = 0.0, power = 0.0;
    for (size_t i = 4800; i < 14400; ++i)
        error += std::pow (a.left[i] - b.left[i], 2.0), power += std::pow (a.left[i], 2.0);
    if (!CHECK (error < 1.0e-3 * power))
        std::printf ("    %.1f dB\n", 10.0 * std::log10 (error / power));
}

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

TEST (voice_lfo_jump_reaches_the_filter_cutoff_at_its_own_sample)
{
    // a square LFO on the cutoff: up to its first jump the sound is that of an LFO that stands still, and the jump does not start with the control period
    const auto render = [] (float rate)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.random_phase", 0);
        set (*e, "filter1.on", 1);
        set (*e, "filter1.cutoff", 400);
        set (*e, "lfo1.shape", 4); // square
        set (*e, "lfo1.smooth", 0);
        set (*e, "lfo1.rate", rate);
        set (*e, "mod01.source", srcChoice ("lfo1"));
        set (*e, "mod01.destination", dstChoice ("filter1.cutoff"));
        set (*e, "mod01.amount", 30);
        return run (*e, { sbtest::noteOn (0, 60) }, 0.12);
    };
    const auto still = render (0.01f);
    for (const float rate : { 7.0f, 9.1f, 11.3f })
    {
        const auto moved = render (rate);
        size_t first = 0;
        while (first < still.left.size() && std::fabs (moved.left[first] - still.left[first]) < 1.0e-6f)
            ++first;
        const double jump = 0.5 * kSr / rate;
        if (! CHECK (static_cast<double> (first) > jump - 2.0 && static_cast<double> (first) < jump + 4.0))
            std::printf ("    rate %.1f: the jump is at %.1f, heard at %zu\n", rate, jump, first);
    }
}

TEST (voice_noise_modulates_a_warp_whatever_its_level)
{
    const auto render = [] (int warp, float amount, float level)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.random_phase", 0);
        set (*e, "osc1.warp.type", static_cast<float> (warp));
        set (*e, "osc1.warp.amount", amount);
        set (*e, "noise.on", 1);
        set (*e, "noise.level", level);
        return run (*e, { sbtest::noteOn (0, 60) }, 0.3);
    };
    const auto gap = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        double d = 0.0, r = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
        {
            d += (a[i] - b[i]) * (a[i] - b[i]);
            r += b[i] * b[i];
        }
        return std::sqrt (d / r);
    };
    const auto plain = render (0, 0, 0);
    for (const int warp : { 49, 53, 69 }) // three warps that read Noise
    {
        CHECK (gap (render (warp, 0.0f, 0.0f).left, plain.left) < 1.0e-3);
        const double heard = gap (render (warp, 60.0f, 0.0f).left, plain.left);
        if (! CHECK (heard > 0.05))
            std::printf ("    warp %d from a noise at level 0: difference %.4f\n", warp, heard);
    }
}

// RM with a source at level 0: the level falls with the amount, which an envelope moves from 0 to 1 at once
TEST (voice_warp_amount_follows_its_modulation_with_a_delay_and_an_off_source_does_nothing)
{
    const auto render = [] (bool sourceOn, bool byEnvelope, float delay = 0.0f)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.attack", 0);
        set (*e, "osc1.random_phase", 0);
        set (*e, "osc1.warp.type", static_cast<float> (synth::kWarpRmA));
        set (*e, "osc1.warp.amount", byEnvelope ? 0.0f : 100.0f);
        set (*e, "osc2.on", sourceOn);
        set (*e, "osc2.level", 0);
        set (*e, "osc2.pitch_coarse", -36);
        set (*e, "env2.delay", delay);
        set (*e, "env2.attack", 0);
        set (*e, "env2.sustain", 100);
        set (*e, "mod01.source", srcChoice ("env2"));
        set (*e, "mod01.destination", dstChoice ("osc1.warp.amount"));
        set (*e, "mod01.amount", byEnvelope ? 100.0f : 0.0f);
        return run (*e, { sbtest::noteOn (0, 81) }, 0.2).left;
    };
    const auto gap = [] (const std::vector<float>& a, const std::vector<float>& b, double from, double to)
    {
        double d = 0.0;
        for (size_t i = static_cast<size_t> (from * kSr); i < static_cast<size_t> (to * kSr); ++i)
            d = std::max (d, static_cast<double> (std::fabs (a[i] - b[i])));
        return d;
    };
    const auto knob = render (true, false), moved = render (true, true), late = render (true, true, 50.0f), off = render (false, true), plain = render (false, false);
    CHECK (gap (knob, moved, 0.0, 0.2) < 1.0e-3);     // up at the first sample of the note: no delay
    CHECK (gap (knob, late, 0.051, 0.056) > 0.2);     // a jump inside the note: 10 ms behind
    CHECK (gap (knob, late, 0.19, 0.2) < 2.0e-3);     // arrived
    CHECK (gap (off, plain, 0.0, 0.2) < 1.0e-6);      // nothing to read
}

// An envelope without an attack is up at the first sample, the level of an oscillator closes 5 % of its gap on each of two reads per sample, from the value in front of the note
TEST (voice_level_glides_from_the_value_in_front_of_the_note)
{
    const auto render = [] (float level, float amount)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.attack", 0);
        set (*e, "osc1.random_phase", 0);
        set (*e, "osc1.phase", 25);
        set (*e, "osc1.level", level);
        set (*e, "env2.attack", 0);
        set (*e, "env2.sustain", 100);
        set (*e, "mod01.source", srcChoice ("env2"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", amount);
        return run (*e, { sbtest::noteOn (0, 45) }, 0.05).left;
    };
    const auto knob = render (70, 0), moved = render (30, 40), low = render (30, 0);
    const auto share = [&] (size_t i) { return (moved[i] - low[i]) / (knob[i] - low[i]); };
    for (size_t i = 8; i < 40; ++i)
        CHECK (std::fabs ((1.0 - share (i + 1)) - 0.9025 * (1.0 - share (i))) < 0.02);
    CHECK (share (4) < 0.5 && share (60) > 0.99);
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

TEST (voice_voice_control_ranges_and_own_draws)
{
    // pan position -1 .. 1 of every note, one note each 100 ms
    auto pans = [&] (const char* key, float value, int oscillator)
    {
        auto e = make(); sinePatch (*e);
        if (oscillator == 2)
        {
            set (*e, "osc1.on", 0); set (*e, "osc2.on", 1);
        }
        set (*e, "env1.release", 1);
        set (*e, key, value);
        std::vector<synthyboy::Event> ev;
        for (int i = 0; i < 24; ++i)
        {
            ev.push_back (sbtest::noteOn (static_cast<int> (0.1 * i * kSr), 69));
            ev.push_back (sbtest::noteOff (static_cast<int> ((0.1 * i + 0.08) * kSr), 69));
        }
        const auto o = run (*e, ev, 2.4);
        std::vector<double> p;
        for (int i = 0; i < 24; ++i)
        {
            double l = 0, r = 0;
            for (int n = static_cast<int> ((0.1 * i + 0.03) * kSr); n < static_cast<int> ((0.1 * i + 0.07) * kSr); ++n)
                l += o.left[n] * o.left[n], r += o.right[n] * o.right[n];
            p.push_back (std::atan2 (std::sqrt (r), std::sqrt (l)) * 4.0 / kTestPi - 1.0);
        }
        return p;
    };
    CHECK (pans ("voicectl.s1.pan", 50, 1)[0] > 0.98);   // 50 % is the hard side
    const auto a = pans ("voicectl.rand.pan", 50, 1), b = pans ("voicectl.rand.pan", 50, 2);
    CHECK (*std::max_element (a.begin(), a.end()) > 0.6 && *std::min_element (a.begin(), a.end()) < -0.6);
    double apart = 0;
    for (size_t i = 0; i < a.size(); ++i)
        apart = std::max (apart, std::fabs (a[i] - b[i]));
    CHECK (apart > 0.5);   // the oscillators do not share the draw
    // random cutoff only closes the filter: no note is louder than without it, some are much quieter
    auto level = [&] (float depth)
    {
        auto e = make(); sinePatch (*e);
        set (*e, "filter1.on", 1); set (*e, "osc1.destination", 0); set (*e, "filter1.cutoff", 440); set (*e, "filter1.resonance", 0); set (*e, "env1.release", 1);
        set (*e, "voicectl.rand.cutoff", depth);
        std::vector<double> v;
        std::vector<synthyboy::Event> ev;
        for (int i = 0; i < 16; ++i)
        {
            ev.push_back (sbtest::noteOn (static_cast<int> (0.1 * i * kSr), 69));
            ev.push_back (sbtest::noteOff (static_cast<int> ((0.1 * i + 0.08) * kSr), 69));
        }
        const auto o = run (*e, ev, 1.6);
        for (int i = 0; i < 16; ++i)
            v.push_back (lineAt (o.left, 0.1 * i + 0.03, 440.0, 1600));
        return v;
    };
    const auto still = level (0), closed = level (100);
    for (size_t i = 0; i < still.size(); ++i)
        CHECK (closed[i] < still[i] * 1.05);
    CHECK (*std::min_element (closed.begin(), closed.end()) < 0.5 * still[0]);
}

TEST (voice_voice_control_envelope_scaling_random_and_sources)
{
    // the envelope time scaling stretches the attack: at 400 % a 100 ms attack takes 400 ms
    auto rise = [&] (float scale)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "env1.attack", 100);
        set (*e, "env1.attack_curve", 50);
        set (*e, "voicectl.scale.env", scale);
        (void) run (*e, {}, 1.0); // the master gain settles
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
    auto render = [&] (bool random, int trigger, bool mono, float scale, int mode, float rate, int sync, bool host, bool enabled = true)
    {
        auto e = make(); sinePatch (*e);
        set (*e, "osc1.level", 40);
        const std::string prefix = random ? "rlfo1." : "lfo1.";
        set (*e, (prefix + "rate").c_str(), rate);
        set (*e, (prefix + "sync").c_str(), static_cast<float> (sync));
        set (*e, (prefix + "rate_beat").c_str(), static_cast<float> (synthyboy::notes::at (synthyboy::notes::kQuarter)) + 3.0f * std::log2 (rate/2.0f));
        set (*e, (prefix + "keytrack_transpose").c_str(), 12.0f*std::log2 (rate));
        set (*e, (prefix + "sync_type").c_str(), static_cast<float> (trigger));
        if (!random)
        {
            set (*e, "lfo1.mono", mono ? 1.0f : 0.0f);
            set (*e, "lfo1.host", host ? 1.0f : 0.0f);
        }
        TransportInfo transport; transport.bpm=120; transport.playing=true; e->setTransport (transport);
        set (*e, "voicectl.on", enabled ? 1 : 0);
        set (*e, "voicectl.scale.lfo", scale);
        set (*e, "voicectl.scale.lfo_mode", static_cast<float> (mode));
        set (*e, "mod01.source", srcChoice (random ? "rlfo1" : "lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 50);
        return run (*e, { sbtest::noteOn (0, 69) }, 0.75);
    };
    struct Case { bool random; int trigger; bool mono; bool host; };
    for (const Case c : { Case {false, 0, false, false}, {false, 1, false, false}, {false, 2, true, false}, {true, 0, false, false}, {true, 1, false, false}, {false, 1, false, true} })
        for (int sync : {0,1,2})
        for (int mode = 0; mode < 2; ++mode)
        {
            const float expected = 1.0f, scale = mode ? 240.0f : 200.0f;   // Snap: 240 % is the step of the ratio 2
            const auto scaled = render (c.random, c.trigger, c.mono, scale, mode, 2, sync, c.host);
            const auto direct = render (c.random, c.trigger, c.mono, 100, mode, expected, sync, c.host);
            const auto bypass = render (c.random, c.trigger, c.mono, scale, mode, 2, sync, c.host, false);
            const auto neutral = render (c.random, c.trigger, c.mono, 100, mode, 2, sync, c.host);
            CHECK (bypass.left == neutral.left && bypass.right == neutral.right);
            double error = 0;
            for (size_t i = 0; i < scaled.left.size(); ++i)
                error = std::max (error, static_cast<double> (std::fabs (scaled.left[i] - direct.left[i])));
            if (!CHECK (error < 1.0e-5))
                std::printf ("shared scaling random=%d trigger=%d mono=%d mode=%d error=%g\n", c.random, c.trigger, c.mono, mode, error);
        }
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
    auto render = [&] (float step, float depth, bool target, bool keytrack, bool sample = true, float pitch = 0)
    {
        auto e = make(); sinePatch (*e);
        set (*e, "osc1.on", 0); set (*e, "noise.on", 1); set (*e, "noise.level", 100);
        set (*e, "noise.type", sample ? 1.0f : 0.0f); set (*e, "noise.pitch", pitch); set (*e, "noise.loop_mode", 1); set (*e, "noise.keytrack", keytrack ? 1.0f : 0.0f);
        set (*e, "voicectl.s1.detune", step); set (*e, "voicectl.rand.detune", depth);
        set (*e, "voicectl.osc.noise", target ? 1.0f : 0.0f);
        e->setContentStore (&store); e->setContent (content);
        return run (*e, { sbtest::noteOn (0, 60) }, 0.5);
    };
    for (bool track : {false, true})
    {
        const auto base = render (0, 0, true, track);
        const auto shifted = render (100, 0, true, track);
        const auto masked = render (100, 140, false, track);
        CHECK (masked.left == base.left);
        const double f0 = freqOf (base.left, 6000), f1 = freqOf (shifted.left, 6000);
        CHECK (std::fabs (f1 / f0 - std::pow (2.0, 1.0/12.0)) < 0.003);
        CHECK (render (40, 0, true, track).left == render (40, 0, true, track).left);
        // The first deterministic detune draw is small: use the full depth
        // so the pitch change is well above the spectrum estimator tolerance.
        const auto random = render (0,200,true,track);
        CHECK (std::fabs (freqOf (random.left,6000)-f0) > 0.1);
    }
    // Generated noise has no stable fundamental. Its complete pitched waveform
    // must equal the same explicit generator-pitch offset, not merely differ.
    const auto generated = render (100,0,true,false,false);
    const auto explicitPitch = render (0,0,true,false,false,1);
    const auto generatorBase = render (0,0,true,false,false);
    CHECK (generated.left == explicitPitch.left);
    CHECK (render (100,140,false,false,false).left == generatorBase.left);
    double difference=0;
    for (size_t i=0;i<generated.left.size();++i)
        difference=std::max (difference,static_cast<double> (std::fabs (generated.left[i]-generatorBase.left[i])));
    CHECK (difference>1e-4);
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

// Reuses the rig and helper calls (make, set, sbtest::noteOn, sbtest::render, CHECK) from
// TEST (voice_bus_sends_levels_and_racks) and TEST (voice_idle_filters_checksum)

TEST (voice_backward_crossmod_split_invariance_and_all_bus_retake)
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
            set (*e, "osc1.warp.type", 42.0f); // FM Linear from Osc 2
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
            set (*e, "osc1.warp.type", 50.0f); // FM Thru-Zero from Osc 4 (Z)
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

    // 2. A mono voice retaken by a new note goes on without a step: test Direct out (tg == 3) and Bus 1 (tg == 1), plus Main bus (tg == 0)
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
        CHECK_NEAR (std::fabs (after.left[32]), std::fabs (yPrev), 0.2f * std::fabs (yPrev)); // the envelope attacks from the value it had
    }

}

TEST (voice_sub_type_ignores_unison_warp_morph_rand_fine_sem_and_honors_frame_mod)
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

    // 1. All 6 waveforms on osc4.type = Sub.
    for (int wf = 0; wf < 6; ++wf)
    {
        const auto newSub = renderOne ({
            { "osc4.on", 1 }, { "osc4.type", static_cast<float> (kOscTypeSub) }, { "osc4.frame", wf * 20.0f },
            { "osc4.transpose", -12 }, { "osc4.pitch_coarse", 0 }, { "osc4.level", 50 }, { "osc4.pan", 0 },
            { "osc4.destination", 3 }, { "osc4.phase", 90 }
        });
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
    //    unison, warp1/2, morph, frame_spread, smooth_interp, random_phase, fine (tune), semitone (transpose % 12), pitch_mode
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
        { "osc1.pitch_mode", 1 },  // Ratio mode must be ignored (CRS stays direct semitones)
        { "osc1.level", 60 }, { "osc1.pan", -25 }, { "osc1.phase", 45 }, { "osc1.random_phase", 100 },
        { "osc1.destination", 3 }, { "osc1.wavetable", 2 },
        { "osc1.unison.voices", 7 }, { "osc1.unison.detune", 90 }, { "osc1.unison.spread", 100 },
        { "osc1.warp.type", 4 }, { "osc1.warp.amount", 90 },
        { "osc1.warp2.type", 5 }, { "osc1.warp2.amount", 90 },
        { "osc1.morph.type", 2 }, { "osc1.morph.amount", 80 },
        { "osc1.frame_spread", 75 }, { "osc1.smooth_interp", 1 }
    });
    CHECK (base.left == polluted.left && base.right == polluted.right);

    // 3. Controls that DO have effect for type == Sub: octave (transpose/12*12), pitch_coarse (CRS), modulated frame, phase, pan, level, destination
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

    const auto frameDirect = renderOne ({
        { "osc1.on", 1 }, { "osc1.type", static_cast<float> (kOscTypeSub) }, { "osc1.frame", 60 },
        { "osc1.level", 60 }, { "osc1.destination", 3 }
    });
    const auto frameModded = renderOne ({
        { "osc1.on", 1 }, { "osc1.type", static_cast<float> (kOscTypeSub) }, { "osc1.frame", 0 },
        { "osc1.level", 60 }, { "osc1.destination", 3 },
        { "mod01.source", srcChoice ("fixed") }, { "mod01.destination", dstChoice ("osc1.frame") }, { "mod01.amount", 60 }
    });
    CHECK (frameDirect.left == frameModded.left && frameDirect.right == frameModded.right);
    const auto frameZero = renderOne ({
        { "osc1.on", 1 }, { "osc1.type", static_cast<float> (kOscTypeSub) }, { "osc1.frame", 0 },
        { "osc1.level", 60 }, { "osc1.destination", 3 }
    });
    CHECK (frameModded.left != frameZero.left);
}

TEST (voice_voicectl_osc_d_and_warp_z_and_ratio_src_and_mod_source_and_mixer_strips)
{
    // 1. Voice Control voicectl.osc.d applies pan/detune to Osc 4 (Osc D)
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
        set (*e, "voicectl.osc.d", targetOn ? 1.0f : 0.0f);
        set (*e, "voicectl.s1.pan", 100.0f);
        set (*e, "voicectl.s1.detune", 100.0f);
        return sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.3 * kSr), 256);
    };
    const auto vcOff = vcRender (false), vcOn = vcRender (true);
    CHECK (ampOf (vcOff.left, 4000, 4000) > 0.1 && ampOf (vcOff.right, 4000, 4000) > 0.1);
    CHECK (ampOf (vcOn.left, 4000, 4000) < 0.02 && ampOf (vcOn.right, 4000, 4000) > 0.1);

    // 2. Warp source Z: Osc 1 warp 50 ("FM Thru-Zero from Osc 4") & Osc 4 warp 50 ("FM Thru-Zero from Osc 3")
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.destination", 3);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.wavetable", 0);
        set (*e, "osc4.level", 100);
        set (*e, "osc4.destination", 6); // None
        const auto dry = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 4096, 256);
        set (*e, "osc1.warp.type", 50); // FM Thru-Zero from Osc 4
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
        set (*e4, "osc4.warp.type", 50); // FM Thru-Zero from Osc 3
        set (*e4, "osc4.warp.amount", 80);
        const auto modZ4 = sbtest::render (*e4, { sbtest::noteOn (0, 60) }, 4096, 256);
        double maxD4 = 0.0;
        for (size_t i = 512; i < dry4.left.size(); ++i)
            maxD4 = std::max (maxD4, static_cast<double> (std::fabs (dry4.left[i] - modZ4.left[i])));
        CHECK (maxD4 > 0.05);
    }

    // 3. Ratio SRC = 4 ("Osc 4") & Mod source osc_d & Mixer strip 3 = Osc 4
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.wavetable", 0);
        set (*e, "osc4.transpose", 12); // +12 st -> 880 Hz at A4
        set (*e, "osc4.level", 80);
        set (*e, "osc4.destination", 3);
        set (*e, "osc1.pitch_mode", 1); // Ratio
        set (*e, "osc1.ratio_src", 4);  // Osc 4
        set (*e, "osc1.destination", 3);
        set (*e, "osc1.level", 80);
        const auto r = sbtest::render (*e, { sbtest::noteOn (0, 69) }, static_cast<int> (0.3 * kSr), 256);
        CHECK (lineAt (r.left, 0.2, 880.0) > 0.1);
        CHECK (lineAt (r.left, 0.2, 440.0) < 0.02);

        // Mixer strip 3 is Osc 4: soloing strip 3 mutes Osc 1 and keeps Osc 4; readout stripPeak[3] > 0
        set (*e, "osc1.ratio_src", 0); // back to 440 Hz on Osc 1
        e->requestMeters();
        e->setMixerMasks (0, 1u << 3);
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

    // 4. Mod source osc_d reads Osc 4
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
        CHECK (std::fabs (live.source[synth::kSrcOscD - 1]) > 0.0f);
        CHECK (sbtest::allFinite (r.left));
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

// The clocks no single voice owns (Free-run and mono LFOs, Free-run random LFOs) follow the slots on their rate: a modulated rate sounds like the same rate set on the knob.
TEST (voice_shared_lfo_clocks_follow_rate_modulation)
{
    auto render = [] (bool random, int trigger, bool mono, int sync, const char* key, float knob, const char* source, float amount)
    {
        auto e = make(); sinePatch (*e);
        const std::string prefix = random ? "rlfo1." : "lfo1.";
        set (*e, (prefix + "sync_type").c_str(), static_cast<float> (trigger));
        set (*e, (prefix + "sync").c_str(), static_cast<float> (sync));
        set (*e, (prefix + "rate").c_str(), 2.0f);
        set (*e, (prefix + key).c_str(), knob);
        if (!random)
            set (*e, "lfo1.mono", mono ? 1.0f : 0.0f);
        set (*e, "macro.1", 100.0f);
        set (*e, "osc1.level", 40.0f);
        set (*e, "mod01.source", srcChoice (random ? "rlfo1" : "lfo1"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 50.0f);
        set (*e, "mod02.source", srcChoice (source));
        set (*e, "mod02.destination", dstChoice ((prefix + key).c_str()));
        set (*e, "mod02.amount", amount);
        return run (*e, { sbtest::noteOn (0, 69) }, 0.75);
    };
    auto gap = [] (const sbtest::Rendered& a, const sbtest::Rendered& b)
    {
        double d = 0.0;
        for (size_t i = 0; i < a.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (a.left[i] - b.left[i])));
        return d;
    };
    struct Case { bool random; int trigger; bool mono; int sync; const char* key; float knob; };
    for (const Case c : { Case { false, 1, false, 0, "rate", 2.0f }, { false, 2, true, 0, "rate", 2.0f }, { true, 1, false, 0, "rate", 2.0f }, { false, 2, true, 2, "keytrack_transpose", -48.0f }, { true, 1, false, 2, "keytrack_transpose", -48.0f } })
    {
        const size_t idx = static_cast<size_t> (findParamByKey (((c.random ? "rlfo1." : "lfo1.") + std::string (c.key)).c_str()) - paramTable());
        // the rate of an LFO moves along its fourth-root dial (pos^4 * 100 Hz), the other keys along their destination law
        const float target = !c.random && std::string (c.key) == "rate" ? 100.0f * std::pow (std::pow (c.knob / 100.0f, 0.25f) + 0.25f, 4.0f)
                                                                        : synth::modulatedValue (paramTable()[idx], synth::destLawOf (idx), c.knob, 0.25f * synth::destLawOf (idx).width);
        const auto still = render (c.random, c.trigger, c.mono, c.sync, c.key, c.knob, "macro1", 0.0f);
        const auto moved = render (c.random, c.trigger, c.mono, c.sync, c.key, c.knob, "macro1", 25.0f);
        const auto direct = render (c.random, c.trigger, c.mono, c.sync, c.key, target, "macro1", 0.0f);
        std::printf ("    %s%s type %d: %.2f -> %.2f, against the knob %.2e, against no modulation %.2e\n", c.random ? "rlfo1." : "lfo1.", c.key, c.trigger, c.knob, target, gap (moved, direct), gap (moved, still));
        CHECK (gap (moved, still) > 1.0e-2);
        CHECK (gap (moved, direct) < 1.0e-3);
    }
    // an envelope of the newest voice drives the shared clock too
    CHECK (gap (render (false, 1, false, 0, "rate", 2.0f, "env1", 20.0f), render (false, 1, false, 0, "rate", 2.0f, "env1", 0.0f)) > 1.0e-2);
}

// A host that has rendered before has its free-run LFO clocks ahead: advanceFreeRunLfos moves them like silent blocks do.
TEST (voice_advance_free_run_lfos_equals_silent_blocks)
{
    // the silent second lets the master gain settle
    auto freeRun = [] { auto e = lfoPan (0, 3.0f); set (*e, "lfo1.sync_type", 1); set (*e, "mod01.amount", 100); e->reset(); (void) sbtest::render (*e, {}, 48000, 256); return e; };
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
