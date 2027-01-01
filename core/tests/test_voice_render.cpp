// SynthyBoy - engine tests, voice side, rendering.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_voice_common.h"
#include "synthyboy/notes.h"
#include "env_lfo/lfo_eval.h"

TEST (noise_loop_continues_on_mono_retrigger_until_the_voice_ends)
{
    MemoryContentStore store;
    constexpr int frames = 48000;
    std::vector<float> sample (frames);
    for (int i = 0; i < frames; ++i)
        sample[i] = static_cast<float> (0.25 * std::sin (2.0 * kTestPi * 220.0 * i / kSr));
    store.add ("voice", "noise.wav", encodeWav (sample.data(), nullptr, sample.size(), 48000, 16));
    StateContent content;
    attachSample (content, kNoiseSampleOsc, { "voice", "noise.wav", "", "Noise" }, 48000, frames, 1);
    auto playhead = [&] (bool loop, int polyphony, int gap)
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
        set (*e, "noise.loop_mode", loop ? 1.0f : 0.0f);
        const int stop = 4800, retrigger = stop + gap, tail = 512;
        (void) sbtest::render (*e, { sbtest::noteOn (0, 60), sbtest::noteOff (stop, 60),
                                   sbtest::noteOn (retrigger, 65) }, retrigger + tail, 256);
        LiveValues live;
        CHECK (e->copyReadout (live));
        return live.noisePos * frames;
    };
    constexpr float clock = 1.0000070f; // the measured playback clock of the sample read
    CHECK_NEAR (playhead (true, 1, 0), 5312.0f * clock, 0.02f);
    CHECK_NEAR (playhead (true, 1, 256), 5568.0f * clock, 0.02f);
    CHECK_NEAR (playhead (true, 1, 4096), 512.0f * clock, 0.02f);
    CHECK_NEAR (playhead (false, 1, 0), 512.0f * clock, 0.02f);
    CHECK_NEAR (playhead (true, 2, 0), 512.0f * clock, 0.02f);
}

TEST (voice_env1_lfo_delay_hold_and_prefader_crossmod)
{
    auto setup = []
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.env", 1.0f);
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

    // 1. Env1 at the middle of the attack curve control is linear amplitude and sustain 50 is 0.25 (-12.04 dB).
    {
        auto e = setup();
        set (*e, "env1.attack", 100.0f);
        set (*e, "env1.attack_curve", 50.0f);
        set (*e, "env1.hold", 10.0f);
        set (*e, "env1.decay", 100.0f);
        set (*e, "env1.sustain", 50.0f);
        set (*e, "env1.release", 50.0f);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 19200, 256);
        // Peak inside 10 ms hold plateau (4800..5280 at 48 kHz) and steady sustain (15000..19000).
        const double peak = rmsWindow (out.left, 4850, 5250);
        CHECK_NEAR (rmsWindow (out.left, 2200, 2600) / peak, 0.50, 0.05); // half of the attack
        CHECK_NEAR (rmsWindow (out.left, 15000, 19000) / peak, 0.25, 0.02);
    }

    // 2. Custom LFO pre-delay holds point[0].y across zero-width vertical jump [(0,0), (0,1), (1,0)].
    {
        auto e = setup();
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
        auto e = setup();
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
        auto e = setup();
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

    // 3. Pre-fader cross-modulation feeds muted enabled Osc1/Sub into Osc2 warp while silent at mixer.
    {
        auto renderPd = [&] (bool osc1On, bool muteSub)
        {
            auto e = make();
            set (*e, "master.volume", 0.0f);
            set (*e, "master.velocity_track", 0.0f);
            set (*e, "osc2.on", 1.0f);
            set (*e, "osc2.level", 100.0f);
            set (*e, "osc2.wavetable", static_cast<float> (kWavetableSub));
            set (*e, "osc2.frame", 0.0f);
            set (*e, "osc2.destination", 3.0f);
            set (*e, "osc2.warp.type", static_cast<float> (synth::kWarpFmLinA));
            set (*e, "osc2.warp.amount", 80.0f);
            set (*e, "osc1.on", osc1On ? 1.0f : 0.0f);
            set (*e, "osc1.level", muteSub ? 0.0f : 100.0f);
            set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
            set (*e, "osc1.frame", 0.0f);
            set (*e, "osc1.transpose", 12.0f);
            set (*e, "osc1.destination", 3.0f);
            return sbtest::render (*e, { sbtest::noteOn (0, 60) }, 8192, 256);
        };
        const auto dry = renderPd (false, true);
        const auto mod = renderPd (true, true);
        double diff = 0.0;
        for (size_t i = 2048; i < mod.left.size(); ++i)
        {
            const double d = mod.left[i] - dry.left[i];
            diff += d * d;
        }
        CHECK (diff > 1.0);
    }
}

// The LEVEL that a drawn LFO moves sample by sample keeps the gain of the sub's shape: a route of amount 0 changes nothing (m-1304)
TEST (voice_lfo_level_route_keeps_the_gain_of_the_sub)
{
    auto peak = [] (bool routed)
    {
        auto e = make();
        set (*e, "osc1.on", 0);
        set (*e, "osc4.on", 1);
        set (*e, "osc4.type", kOscTypeSub);
        set (*e, "osc4.wavetable", kWavetableSub);
        set (*e, "osc4.level", 100);
        set (*e, "osc4.destination", 4);
        set (*e, "lfo1.shape", kLfoShapeCustom);
        set (*e, "lfo1.sync", 1);
        set (*e, "lfo1.rate_beat", static_cast<float> (synthyboy::notes::at (synthyboy::notes::kQuarter)));
        set (*e, "lfo1.smooth", 0);
        if (routed)
        {
            set (*e, "mod01.source", srcChoice ("lfo1"));
            set (*e, "mod01.destination", dstChoice ("osc4.level"));
            set (*e, "mod01.amount", 0);
        }
        StateContent content;
        ContentLfoShape sh;
        sh.lfo = 1;
        sh.points = { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } };
        content.lfoShapes.push_back (sh);
        e->setContent (content);
        float top = 0;
        for (float x : sbtest::render (*e, { sbtest::noteOn (0, 48) }, 9600, 256).left)
            top = std::max (top, std::fabs (x));
        return top;
    };
    const float plain = peak (false);
    CHECK (plain > 0.01f);
    CHECK_NEAR (peak (true), plain, plain * 0.01f);
}

TEST (voice_lfo_level_reads_a_corner_between_two_equal_tick_endpoints)
{
    // At 120 BPM a quarter lasts 24000 frames. The complete notch fits inside
    // tick [992,1024), during ENV1 release. Its two control endpoints are unity.
    auto render = [] (bool notch, int block)
    {
        auto e = make();
        set (*e, "osc1.random_phase", 0);
        set (*e, "osc1.level", 0);
        set (*e, "osc1.destination", 4);
        set (*e, "env1.attack", 0);
        set (*e, "env1.release", 100);
        set (*e, "lfo1.shape", kLfoShapeCustom);
        set (*e, "lfo1.sync", 1);
        set (*e, "lfo1.rate_beat", static_cast<float> (synthyboy::notes::at (synthyboy::notes::kQuarter)));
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

// A modulation of the master volume scales every voice linearly (gain 1 + modulation, knob domain [0, 2]); a bipolar velocity at 100 % gives gain 2 at
// velocity 127, 1 near velocity 64 and about 0 at velocity 1.
TEST (voice_voice_amp_linear_gain_and_pd_phase)
{
    auto level = [] (int velocity)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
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
    const double v127 = level (127), v64 = level (64), v1 = level (1);
    CHECK_NEAR (v127 / v64, 2.0, 0.08);
    CHECK_NEAR (v64 / level (65), 1.0, 0.05);
    CHECK (v1 / v64 < 0.05);

    // Phase distortion A: the phase moves by modulator * 8 * amount^4.
    float window = 0.0f;
    const float p0 = synth::warpPhase (synth::kWarpPdA, 0.25f, 0.5f, 0.0f, 0.0f, window);
    const float p1 = synth::warpPhase (synth::kWarpPdA, 0.25f, 0.5f, 0.0f, 0.1f, window);
    CHECK_NEAR (p0, 0.25f, 1e-6f);
    CHECK_NEAR (p1, 0.25f + 0.1f * 8.0f * 0.0625f, 1e-5f);
}

// An oscillator read as the AM / RM modulator of another is rendered first (no one period lag) and carries the measured source gain: a sine carrier with kAM_OSC
// from a sine of the same pitch and phase gives 1 + 2.009 a m, so the second harmonic equals the fundamental at amount 100 % and is half of it at 50 % (reference: -0.0 / -6.0 dB);
// kRM_OSC gives (1 - a) + 2.009 a m: the fundamental of the product falls to (1 - a), the second harmonic stays a.
TEST (voice_osc_modulator_renders_first_and_carries_the_measured_source_gain)
{
    auto harmonics = [] (int warpType, float amount)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSine));
        set (*e, "osc1.destination", 3.0f);
        set (*e, "osc1.warp.type", static_cast<float> (warpType));
        set (*e, "osc1.warp.amount", amount);
        set (*e, "osc2.on", 1.0f);
        set (*e, "osc2.level", 0.0f);
        set (*e, "osc2.wavetable", static_cast<float> (kWavetableSine));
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

// The VoiceAmp gain is 1 + 2 x amount x source for a unipolar source, unclamped at the top and inverting below zero (reference measurement): a unipolar
// macro at 100 % amount gives gain 3 (+9.54 dB), 75 % gives 2.5, -50 % gives 0, -75 % gives -0.5 (the voice is inverted), -100 % gives -1.
TEST (voice_voice_amp_unipolar_span_reaches_three_and_inverts)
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

// A level destination sums the modulation on the knob (gain = knob squared) and stops at the knob end: a 50 % oscillator level (gain 0.25) with a
// constant +100 % modulation reaches the full level (amplitude x4) and stops there.
TEST (voice_level_modulation_stops_at_the_knob_end)
{
    auto rms = []
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "osc1.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc1.frame", 0.0f);
        set (*e, "osc1.destination", 3.0f);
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
        set (*e, "osc1.level", 50.0f);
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
    CHECK_NEAR (rms() / b, 4.0, 0.15);
}

// A Free-mode LFO with fade_in > 0 fades from its phase-knob start value (-1 bipolar for Triangle 0) rather than from the position it has.
TEST (voice_free_lfo_fade_in_and_sample_self_pd)
{
    auto lrRatioAtOnset = []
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
    CHECK (lrRatioAtOnset() > 8.0);
}

TEST (voice_voice_amp_prefilter_and_continuous_phase_mod)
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

    // 1. VoiceAmp scales signal before the voice filter so high VoiceAmp increases filter saturation.
    auto thdAtVel = [&] (int velocity)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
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

    // 2. Continuous osc1.phase modulation shifts the running oscillator phase (+90 deg).
    auto phaseAtMacro = [] (float macroVal)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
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
    const double pC0 = phaseAtMacro (0.0f);
    const double pC90 = phaseAtMacro (100.0f);
    // Mid-note test: trigger at macro1=0, switch macro1=100 at sample 2000, compare against steady macro1=0
    auto midNoteShift = []
    {
        auto renderMid = [] (bool stepMacro)
        {
            auto e = make();
            set (*e, "master.volume", 0.0f);
            set (*e, "master.velocity_track", 0.0f);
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
    CHECK_NEAR (midNoteShift(), 0.0, 0.05);        // a step of the macro shifts the running phase by 90 deg
}

// Pre-fader Sub cross-modulation (kPD_SUB) delivers unit-peak oscMono[3] without 1/sqrt(2) excess
// and renders Sub before Osc 1..3 so carrier/modulator have zero control-period lag (matching the reference sin(x + b*sin(x))).
TEST (voice_sub_prefader_crossmod_unit_level_and_zero_lag)
{
    auto renderCase = [] (float osc4Level, float warpPct)
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc2.on", 1.0f);
        set (*e, "osc2.level", 100.0f);
        set (*e, "osc2.wavetable", static_cast<float> (kWavetableSine));
        set (*e, "osc2.phase", 0.0f);
        set (*e, "osc2.random_phase", 0.0f);
        set (*e, "osc2.destination", 3.0f);
        set (*e, "osc2.warp.type", 62.0f); // PD from Osc 4
        set (*e, "osc2.warp.amount", warpPct);
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        set (*e, "osc4.wavetable", static_cast<float> (kWavetableSub));
        set (*e, "osc4.frame", 0.0f);
        set (*e, "osc4.phase", 0.0f);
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
    const auto out50Mute = renderCase (0.0f, 50.0f);
    const auto out50Full = renderCase (100.0f, 50.0f);
    const auto [dc50, h1_50, h2_50, h12_50] = harmonics (out50Mute.left);
    (void) h12_50;
    CHECK (std::fabs (dc50) < 0.015);
    CHECK (h2_50 > h1_50 * 2.5);
    double maxDiff50 = 0.0;
    for (size_t i = 0; i < out50Mute.left.size(); ++i)
        maxDiff50 = std::max (maxDiff50, static_cast<double> (std::fabs (out50Mute.left[i] - out50Full.left[i])));
    CHECK (maxDiff50 < 1.0e-5);

    // 2. At Keys amount 80.7086% (beta = 2.238 cycles): h12 peaks above h1 (capture sin_pd_0807 h1=0.091, h12=0.146).
    const auto out807 = renderCase (0.0f, 80.708605f);
    const auto [dc807, h1_807, h2_807, h12_807] = harmonics (out807.left);
    (void) h2_807;
    CHECK (std::fabs (dc807) < 0.005);
    CHECK (h12_807 > h1_807 * 1.2);
}

TEST (voice_unison_detune_mod_moves_the_square_root_knob)
{
    // The unison detune parameter is the square of its knob and the modulation moves the knob: 100 * (sqrt (b / 100) + mod)^2.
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
        set (*e, "osc1.random_phase", 0.0f);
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
    // base 100 %, mod -30 % -> 100 * (1.0 - 0.30)^2 = 49 % detune parameter: the same render as 49 % set directly
    const auto outMod = makeUnison (100.0f, -30.0f);
    const auto outDirect = makeUnison (49.0f, 0.0f);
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

TEST (voice_phaser_dry_branch_is_divided_by_one_plus_resonance)
{
    // The source phaser divides its whole output by 1 + k, the dry branch of Mix included: at Mix 0 the level falls to 1 / (1 + k) with the resonance k.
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
        set (*e, "filter1.on", 1.0f);
        set (*e, "filter1.model", static_cast<float> (phsModel));
        set (*e, "filter1.style", static_cast<float> (phsStyle));
        set (*e, "filter1.cutoff", 420.0f);
        set (*e, "filter1.resonance", resonance);
        set (*e, "filter1.blend", 0.0f);
        set (*e, "filter1.mix", 0.0f);
        set (*e, "osc1.destination", 0.0f);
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

TEST (voice_audio_source_mod_matrix_unclamped_prefader_and_audio_rate_filter_cutoff)
{
    int mgModel = 22, mgStyle = 1;
    for (int m = filters::kFirstExtraModel; m <= filters::kLastExtraModel; ++m)
        for (int s = 0; s < filters::extraModelStyleCount (m); ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::MGLow24))
                mgModel = m, mgStyle = s;
    auto renderWith = [&] (bool enableFm, float osc1Level, int osc1Dest, const char* modSrc)
    {
        auto e = make();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "master.volume", 0.0f);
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
    const auto base = renderWith (false, 0.0f, 6, "osc_a");
    const auto fmMute = renderWith (true, 0.0f, 6, "osc_a");
    const auto fmLoud = renderWith (true, 100.0f, 6, "osc_a");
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
    // Sub (osc_d) takes its 2/3 source scaling in ModMatrix even with osc4 muted and unrouted.
    CHECK (diffRms (renderWith (true, 0.0f, 6, "osc_d").left, base.left) > 0.005);
}

TEST (voice_mgl24_applies_cutoff_curve_and_var_resonance_gain)
{
    int mgModel = 22, mgStyle = 1;
    for (int m = filters::kFirstExtraModel; m <= filters::kLastExtraModel; ++m)
        for (int s = 0; s < filters::extraModelStyleCount (m); ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::MGLow24))
                mgModel = m, mgStyle = s;
    auto measureRmsDb = [&] (float varPct)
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
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 36) }, 24000, 256);
        double s = 0.0;
        for (size_t i = 4800; i < 24000; ++i)
            s += static_cast<double> (out.left[i]) * static_cast<double> (out.left[i]);
        return 10.0 * std::log10 (s / 19200.0 + 1.0e-18);
    };
    const double dbV0 = measureRmsDb (0.0f);
    const double dbV31 = measureRmsDb (30.77f);
    const double dbV100 = measureRmsDb (100.0f);
    CHECK_NEAR (dbV31 - dbV0, 0.536, 0.08);
    CHECK_NEAR (dbV100 - dbV0, 1.633, 0.08);
}

// The noise generator's 2-pole Butterworth colour filter (low pass below the dial middle, high pass above).
// The noise low pass has no gain hump when its corner nears Nyquist (dial 0.46 .. 0.5, where the source passes the noise unfiltered): the matched design alone rose up to 10 dB
TEST (voice_noise_low_pass_near_nyquist_has_no_hump)
{
    for (const float amount : { -0.02f, -0.04f, -0.06f, -0.1f })
    {
        const synth::NoiseCoeffs lp = synth::computeNoiseCoeffs (0.0f, amount, kSr);
        for (const double hz : { 100.0, 1000.0, 5000.0, 10000.0, 16000.0 })
        {
            const double w = 2.0 * kTestPi * hz / kSr;
            const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
            const std::complex<double> h = (double (lp.b0) + double (lp.b1) * z1 + double (lp.b2) * z2) / (1.0 + double (lp.a1) * z1 + double (lp.a2) * z2);
            CHECK (20.0 * std::log10 (std::abs (h)) < 0.3);
        }
    }
}

TEST (voice_noise_generator_has_butterworth_filters)
{
    auto gainDb = [] (const synth::NoiseCoeffs& c, double hz)
    {
        const double w = 2.0 * kTestPi * hz / kSr;
        const std::complex<double> z1 = std::polar (1.0, -w), z2 = std::polar (1.0, -2.0 * w);
        const std::complex<double> h = (double (c.b0) + double (c.b1) * z1 + double (c.b2) * z2) / (1.0 + double (c.a1) * z1 + double (c.a2) * z2);
        return 20.0 * std::log10 (std::abs (h));
    };
    // measured: 12 dB per octave from 20.09 * 2^(11.1 (1 + amount)) Hz (low pass) and 19.82 * 2^(11.114 amount) Hz (high pass), designed at twice the rate, down to the ends of the knob
    for (const float amount : { -1.0f, -0.8f, -0.5f, -0.2f, 0.2f, 0.5f, 0.84f, 1.0f })
    {
        const synth::NoiseCoeffs c = synth::computeNoiseCoeffs (0.0f, amount, kSr);
        const double corner = amount < 0.0f ? 20.09 * std::exp2 (11.1 * (1.0 + amount)) : 19.82 * std::exp2 (11.114 * amount);
        for (const double hz : { 50.0, 1000.0, 8000.0, 20000.0 })
        {
            const double r = std::pow (std::tan (0.5 * kTestPi * hz / kSr) / std::tan (0.5 * kTestPi * std::min (corner / kSr, 0.9156)), 4.0);
            CHECK_NEAR (gainDb (c, hz), 10.0 * std::log10 ((amount < 0.0f ? 1.0 : r) / (1.0 + r)), hz > 10000.0 ? 1.3 : 0.4);
        }
    }
}

// The noise generator plays one noise stream from the note start (without random phase): two notes that start together carry the same noise and add coherently.
TEST (voice_noise_generator_notes_that_start_together_carry_the_same_noise)
{
    auto rmsOf = [] (int notes)
    {
        auto e = make();
        sinePatch (*e);
        set (*e, "osc1.on", 0);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "noise.on", 1);
        set (*e, "noise.type", 0);
        set (*e, "noise.level", 50);
        std::vector<Event> ev;
        for (int i = 0; i < notes; ++i)
            ev.push_back (sbtest::noteOn (0, 60 + 4 * i));
        const auto out = run (*e, ev, 0.5);
        double acc = 0.0;
        for (size_t i = 6000; i < 20000; ++i)
            acc += static_cast<double> (out.left[i]) * static_cast<double> (out.left[i]);
        return std::sqrt (acc / 14000.0);
    };
    // the coherent sum of two voices is +6 dB (independent noise would give +3 dB)
    CHECK_NEAR (20.0 * std::log10 (rmsOf (2) / rmsOf (1)), 6.02, 0.6);
}

// The Sub sine (frame 0) has the polarity -sin: the first half cycle after the start is negative.
TEST (voice_sub_sine_starts_inverted)
{
    auto firstHalfSum = []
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
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        // C2 (65.4 Hz): half a cycle is 367 samples
        const auto out = run (*e, { sbtest::noteOn (0, 36) }, 0.1);
        double acc = 0.0;
        for (size_t i = 8; i < 340; ++i)
            acc += static_cast<double> (out.left[i]);
        return acc;
    };
    CHECK (firstHalfSum() < -0.5);
}

// The sub oscillator without key tracking plays one pitch at every key: the reference plays 523 Hz at the keys 36 .. 84 (the oscillator's note 60 and its octave);
// with tracking it follows the key.
TEST (voice_sub_without_pitch_tracking_plays_one_pitch)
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

// A wavetable oscillator without pitch tracking and without a fixed note plays from MIDI note 0 plus its octave, pitch and coarse (8.18 Hz at octave 0 in the reference).
TEST (voice_wavetable_without_pitch_tracking_plays_from_note_zero)
{
    auto hz = []
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "osc1.pitch_track", 0.0f);
        set (*e, "osc1.pitch_coarse", 48.0f);
        set (*e, "env1.attack", 1.0f);
        set (*e, "env1.sustain", 100.0f);
        const auto out = run (*e, { sbtest::noteOn (0, 40) }, 0.5);
        const size_t a = 4800, b = 24000;
        int crossings = 0;
        for (size_t i = a + 1; i < b; ++i)
            if ((out.left[i - 1] < 0.0f) != (out.left[i] < 0.0f)) ++crossings;
        return 0.5 * crossings * 48000.0 / static_cast<double> (b - a);
    };
    CHECK_NEAR (hz() / 130.81, 1.0, 0.05);        // note 48
}

// Stack: the note off of the second note of one key ends both stacked voices
TEST (voice_same_note_stack_note_off_releases_every_voice_of_the_key)
{
    auto tail = []
    {
        auto e = make();
        set (*e, "master.volume", 0.0f);
        set (*e, "master.same_note", 1.0f);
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
    CHECK (tail() < 1.0e-4);
}

// The mono voice (polyphony 1, no legato) retaken by a new note attacks from the envelope value it had: the level of the second note's attack (150 ms) starts at the level
// the first note had decayed to, not at zero.
TEST (voice_mono_retrigger_attacks_from_the_current_envelope_value)
{
    auto levels = []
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
        set (*e, "env1.attack", 150.0f);
        set (*e, "env1.decay", 400.0f);
        set (*e, "env1.sustain", 30.0f);
        set (*e, "env1.release", 300.0f);
        const int second = static_cast<int> (0.6 * kSr);
        const auto out = run (*e, { sbtest::noteOn (0, 60), sbtest::noteOn (second, 64) }, 0.8);
        // the 20 ms before and after the second note on
        const size_t n = static_cast<size_t> (0.02 * kSr), at = static_cast<size_t> (second);
        return std::make_pair (oracle::rms (out.left, at - n, at), oracle::rms (out.left, at, at + n));
    };
    const auto [held, after] = levels();
    CHECK (held > 0.0);
    CHECK (after > 0.9 * held);
}

// The Coarse modulation of the sub oscillator spans 128 st at 100 % like the other oscillators: a unipolar source at full value at 10 % moves it 12.8 st
// (1.0608 octaves on the reference), a bipolar one half of that.
TEST (voice_sub_coarse_modulation_spans_128_semitones)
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

// The free-run LFO of a voice starts at the clock of the END of the block of its note on, whatever the frame of the note in the block: two notes of one block at different
// frames see the same LFO phase at their first sample.
TEST (voice_free_run_lfo_starts_at_the_clock_of_the_end_of_the_block)
{
    const auto notesAt = [] (int frame)
    {
        auto e = lfoPan (0, 3.0f);
        set (*e, "lfo1.sync_type", 1);
        set (*e, "mod01.amount", 100);
        e->reset();
        (void) sbtest::render (*e, {}, 48000, 512); // both note offsets hear the settled master gain
        const auto r = sbtest::render (*e, { sbtest::noteOn (frame, 60) }, 512 + 4096, 512);
        return std::vector<float> (r.left.begin() + frame, r.left.begin() + frame + 2400);
    };
    const auto a = notesAt (64), b = notesAt (256);
    double diff = 0.0, ref = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        diff = std::max (diff, static_cast<double> (std::fabs (a[i] - b[i])));
        ref = std::max (ref, static_cast<double> (std::fabs (a[i])));
    }
    CHECK (ref > 0.01);
    CHECK (diff < 2e-2 * ref);
}

// The velocity curve is a table of whole velocities whose segments take round (length * 127) entries (m-1307): the same straight line gives other velocities when a point divides it.
TEST (voice_velocity_curve_is_a_table_of_whole_velocities)
{
    using namespace synthyboy::synth;
    const auto read = [] (std::initializer_list<std::array<float, 2>> line, int velocity)
    {
        std::vector<ContentPoint> points;
        for (const auto& at : line)
        {
            ContentPoint p;
            p.x = at[0];
            p.y = at[1];
            points.push_back (p);
        }
        CompiledVelocityCurve curve;
        compileVelocityCurve (points, curve);
        return static_cast<int> (std::lround (velocityThroughCurve (static_cast<float> (velocity) / 127.0f, &curve) * 127.0f));
    };
    const int played[] = { 1, 54, 64, 65, 90, 115, 127 };
    const int none[] = { 1, 54, 64, 64, 89, 114, 127 }, start[] = { 1, 53, 63, 64, 89, 114, 127 }, end[] = { 1, 54, 64, 65, 90, 115, 127 };
    for (int i = 0; i < 7; ++i)
    {
        CHECK (static_cast<int> (std::lround (velocityThroughCurve (static_cast<float> (played[i]) / 127.0f, nullptr) * 127.0f)) == none[i]);
        CHECK (read ({ { 0.0f, 0.0f }, { 1.0f, 1.0f } }, played[i]) == none[i]);
        CHECK (read ({ { 0.0f, 0.0f }, { 0.1f, 0.1f }, { 1.0f, 1.0f } }, played[i]) == start[i]);
        CHECK (read ({ { 0.0f, 0.0f }, { 0.9f, 0.9f }, { 1.0f, 1.0f } }, played[i]) == end[i]);
    }
}

namespace
{
double windowRms (const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to && i < x.size(); ++i)
        sum += static_cast<double> (x[i]) * x[i];
    return std::sqrt (sum / static_cast<double> (to - from));
}
} // namespace

// A path LFO walks its corners in equal time: x is the LFO, y its Y output; a corner that follows a source moves.
TEST (voice_path_lfo_outputs_x_and_y_and_moves_its_corners)
{
    using namespace synthyboy::synth;
    ContentLfoShape sh;
    sh.lfo = 1;
    sh.points = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } };
    sh.path = { { 0.2f, 0.4f, 0.5f }, { 0.8f, 0.0f, 0.5f }, { 0.2f, 1.0f, 0.5f } };
    CompiledShape x, y;
    ContentHub::compileLfoShape (sh, x);
    y = x;
    y.pathY = true;
    const float src[kNumSourceIds] = {};
    CHECK (std::fabs (evaluatePath (x, src, 0.25f) - 0.5f) < 1.0e-5f);
    CHECK (std::fabs (evaluatePath (y, src, 0.25f) - 0.2f) < 1.0e-5f);
    CHECK (std::fabs (evaluatePath (x, src, 0.75f) - 0.5f) < 1.0e-5f);
    CHECK (std::fabs (evaluatePath (y, src, 0.75f) - 0.5f) < 1.0e-5f);
    // a closed path goes back to its first corner in a segment of its own
    sh.pathClosed = true;
    ContentHub::compileLfoShape (sh, x);
    CHECK (std::fabs (evaluatePath (x, src, 5.0f / 6.0f) - 0.2f) < 1.0e-5f);
    // a bend of 1 is an arc of half a turn: its middle stands half a chord off the chord
    sh.pathClosed = false;
    sh.path = { { 0.0f, 0.5f, 1.0f }, { 1.0f, 0.5f, 0.5f } };
    ContentHub::compileLfoShape (sh, x);
    y = x;
    y.pathY = true;
    CHECK (std::fabs (evaluatePath (x, src, 0.5f) - 0.5f) < 1.0e-5f);
    CHECK (std::fabs (evaluatePath (y, src, 0.5f) - 1.0f) < 1.0e-5f);

    // through the engine: the Y output moves a level, and a plain shape has none
    for (const float height : { 0.0f, 1.0f, -1.0f })
    {
        auto e = make();
        set (*e, "osc1.level", 0.0f);
        set (*e, "lfo1.shape", static_cast<float> (kLfoShapeCustom));
        set (*e, "mod01.source", srcChoice ("lfo1_y"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 100.0f);
        StateContent content;
        ContentLfoShape flat;
        flat.lfo = 1;
        flat.points = { { 0.0f, 1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } };
        if (height >= 0.0f)
            flat.path = { { 0.0f, height, 0.5f }, { 1.0f, height, 0.5f } };
        content.lfoShapes.push_back (flat);
        e->setContent (content);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 9600, 256);
        CHECK (height > 0.0f ? windowRms (out.left, 4800, 9600) > 0.1 : windowRms (out.left, 4800, 9600) < 1.0e-6);
    }
}

TEST (voice_random_lfo_beyond_the_fourth_moves_its_destination)
{
    for (const char* source : { "rlfo5", "rlfo10" })
    {
        auto e = make();
        const std::string lfo (source);
        set (*e, "osc1.level", 0.0f);
        set (*e, (lfo + ".sync").c_str(), 0.0f);
        set (*e, (lfo + ".rate").c_str(), 20.0f);
        set (*e, "mod01.source", srcChoice (source));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 100.0f);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 48000, 256);
        double low = 1.0e9, high = 0.0;
        for (size_t at = 0; at + 2400 <= 48000; at += 2400)
        {
            const double v = windowRms (out.left, at, at + 2400);
            low = std::min (low, v);
            high = std::max (high, v);
        }
        CHECK (high > 0.05);
        CHECK (high > 2.0 * low);
    }
}

// A retrigger input that reaches 100 % starts its envelope again, once per crossing.
TEST (voice_retrigger_input_starts_the_envelope_again)
{
    for (const float amount : { 100.0f, 99.0f })
    {
        auto e = make();
        set (*e, "osc1.level", 0.0f);
        set (*e, "env2.attack", 0.0f);
        set (*e, "env2.decay", 50.0f);
        set (*e, "env2.sustain", 0.0f);
        set (*e, "lfo1.shape", 4.0f /* Square */);
        set (*e, "lfo1.sync", 0.0f);
        set (*e, "lfo1.rate", 4.0f);
        set (*e, "mod01.source", srcChoice ("env2"));
        set (*e, "mod01.destination", dstChoice ("osc1.level"));
        set (*e, "mod01.amount", 100.0f);
        set (*e, "mod02.source", srcChoice ("lfo1"));
        set (*e, "mod02.destination", dstChoice ("retrig.env2"));
        set (*e, "mod02.amount", amount);
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60) }, 96000, 256);
        int onsets = 0;
        bool loud = false;
        for (size_t at = 24000; at + 480 <= 96000; at += 480)
        {
            const double v = windowRms (out.left, at, at + 480);
            if (! loud && v > 0.1)
                ++onsets;
            loud = v > 0.1 || (loud && v > 0.02);
        }
        CHECK (amount == 100.0f ? onsets >= 5 && onsets <= 7 : onsets == 0); // 1.5 s at 4 Hz
    }
}
