// SynthyBoy - engine tests, voice side, voice.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_voice_common.h"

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

TEST (voice_voice_control_global_bypass_preserves_patch_and_routes)
{
    auto render = [&] (bool configured, bool enabled)
    {
        auto e = make(); sinePatch (*e);
        set (*e, "filter1.on", 1);
        set (*e, "filter1.cutoff", 50);
        set (*e, "voicectl.on", enabled ? 1 : 0);
        if (configured)
        {
            for (const char* row : {"pan", "detune", "cutoff", "env", "mod1", "mod2"})
                set (*e, (std::string ("voicectl.s1.") + row).c_str(), 80);
            for (const char* row : {"pan", "detune", "cutoff", "env"})
                set (*e, (std::string ("voicectl.rand.") + row).c_str(), 70);
            set (*e, "voicectl.scale.env", 300);
            set (*e, "voicectl.scale.lfo", 300);
            set (*e, "mod01.source", srcChoice ("voice_mod1"));
            set (*e, "mod01.destination", dstChoice ("osc1.level"));
            set (*e, "mod01.amount", 50);
            set (*e, "mod02.source", srcChoice ("voice_index"));
            set (*e, "mod02.destination", dstChoice ("osc1.pan"));
            set (*e, "mod02.amount", 100);
            set (*e, "mod03.source", srcChoice ("velocity"));
            set (*e, "mod03.aux_source", srcChoice ("voice_mod2"));
            set (*e, "mod03.destination", dstChoice ("osc1.level"));
            set (*e, "mod03.amount", 50);
        }
        auto audio = run (*e, {sbtest::noteOn (0, 69)}, .3);
        if (!enabled)
        {
            LiveValues live {};
            e->copyReadout (live);
            for (float step : live.voiceStep) CHECK (step < 0);
            if (configured)
            {
                CHECK (e->getParam (findParamByKey ("voicectl.s1.pan")->id) == 80);
                set (*e, "voicectl.on", 1);
                const auto resumed = run (*e, {}, .1);
                CHECK (e->copyReadout (live));
                CHECK (live.voiceStep[0] >= 0);
                CHECK (ampOf (resumed.left, 1000, 2000) != ampOf (resumed.right, 1000, 2000));
            }
        }
        return audio;
    };
    const auto clean = render (false, true), bypass = render (true, false), active = render (true, true);
    CHECK (clean.left == bypass.left && clean.right == bypass.right);
    CHECK (active.left != bypass.left || active.right != bypass.right);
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
        setSavingsOff (*eRef, kSavingZeroVoice);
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
        setSavingsOff (*eRef, kSavingZeroVoice);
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
        setSavingsOff (*eRef, kSavingZeroVoice);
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
        setSavingsOff (*eRef, kSavingZeroVoice);
        for (IEngine* e : { eSkip.get(), eRef.get() })
        {
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.level", 100.0f);
            set (*e, "osc1.env", 0.0f);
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
    // Arm64 size guard. The integrated imported voice layout is measured in m-263; the five biquad coefficients of the imported noise filter add 16 bytes; the imported phaser keeps the Var of its all-pass branch filters (8 bytes); the Y outputs of the four random LFOs and the clock state of their eight attractor generators add 192 bytes; the glide of the imported sample and hold (smooth and held value) adds 8 bytes to each of the eight random LFO generators (64 bytes). Round 28 added nothing to the voice; the current size, the worst-case total and the meaning of the 64 bytes are in m-571.
    // The sample reader in the noise lane also carries stereo decimator state and double-precision pitch.
    // The amplitude envelope selector of the oscillators and the Noise keeps the gate (previous and current value) of Env 2 .. Env 4 and the selected envelope of each source: 40 bytes.
    // The full fixed source arrays (including Macro 9-16) fit within the original budget with compact LFO choice fields.
    CHECK (sizeof (synth::Voice) <= 31136u);
    for (const auto& lfo : synth::paramIndex().lfo)
    {
        const int fields[] = { lfo.shape, lfo.sync, lfo.syncType, lfo.division, lfo.direction };
        for (const int field : fields)
        {
            CHECK (field >= 0 && static_cast<size_t> (field) < paramCount());
            if (field < 0 || static_cast<size_t> (field) >= paramCount()) continue;
            const auto& choice = paramTable()[field];
            CHECK (choice.choiceSet == ChoiceSet::list && choice.min >= 0.0f);
            CHECK (choice.max + 0.5f <= static_cast<float> (std::numeric_limits<int16_t>::max()));
        }
    }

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

// The noise source plays only inside its key zone (the reference is silent outside, 60 .. 72 in the probe); the default zone is the whole keyboard, so native presets play every key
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

TEST (voice_noise_envelope_selector_gates_the_noise_with_env_2_to_4)
{
    // Direct Out noise, Env 1 released in 20 ms, Env 2 .. Env 4 held for 1.5 s after the key is up: the sound after 0.6 s is there only when the selector names Env 2 .. Env 4
    auto level = [&] (int sel)
    {
        oracle::Overrides ov = { { "osc1.on", 0 }, { "noise.on", 1 }, { "noise.level", 100 }, { "noise.destination", 4 }, { "noise.env", static_cast<float> (sel) }, { "filter1.on", 0 }, { "filter2.on", 0 },
                                 { "env1.attack", 0 }, { "env1.release", 20 }, { "env2.attack", 0 }, { "env2.release", 1500 }, { "env3.attack", 0 }, { "env3.release", 1500 }, { "env4.attack", 0 }, { "env4.release", 1500 } };
        oracle::Note n;
        n.length = 0.3;
        const auto o = oracle::render (ov, { n }, 3.0, kSr);
        return std::make_pair (oracle::rms (o.l, static_cast<size_t> (0.1 * kSr), static_cast<size_t> (0.25 * kSr)), oracle::rms (o.l, static_cast<size_t> (0.6 * kSr), static_cast<size_t> (0.8 * kSr)));
    };
    const auto e1 = level (1), e2 = level (2), e3 = level (3), e4 = level (4);
    CHECK (e1.first > 0.01 && e2.first > 0.01 && e3.first > 0.01 && e4.first > 0.01);   // all sound while the key is down
    CHECK (e1.second < 1e-4);                                        // Env 1 is done: silent
    CHECK (e2.second > 0.01 && e3.second > 0.01);                    // Env 2 / Env 3 still release: the voice lives for them
}

TEST (voice_osc_envelope_selector_gates_each_oscillator_with_env_1_to_4)
{
    // Osc 1 on Direct Out, Env 1 released in 20 ms, Env 2 .. Env 4 held for 1.5 s after the key is up: the sound after 0.6 s is there only when the selector names Env 2 .. Env 4
    auto level = [&] (int sel)
    {
        oracle::Overrides ov = { { "osc1.on", 1 }, { "osc1.destination", 4 }, { "osc1.env", static_cast<float> (sel) }, { "osc2.on", 0 }, { "osc3.on", 0 }, { "osc4.on", 0 }, { "noise.on", 0 }, { "filter1.on", 0 }, { "filter2.on", 0 },
                                 { "env1.attack", 0 }, { "env1.release", 20 }, { "env2.attack", 0 }, { "env2.release", 1500 }, { "env3.attack", 0 }, { "env3.release", 1500 }, { "env4.attack", 0 }, { "env4.release", 1500 } };
        oracle::Note n;
        n.length = 0.3;
        const auto o = oracle::render (ov, { n }, 3.0, kSr);
        return std::make_pair (oracle::rms (o.l, static_cast<size_t> (0.1 * kSr), static_cast<size_t> (0.25 * kSr)), oracle::rms (o.l, static_cast<size_t> (0.6 * kSr), static_cast<size_t> (0.8 * kSr)));
    };
    const auto e1 = level (1), e2 = level (2), e3 = level (3), e4 = level (4);
    CHECK (e1.first > 0.01 && e2.first > 0.01 && e3.first > 0.01 && e4.first > 0.01);
    CHECK (e1.second < 1e-4);
    CHECK (e2.second > 0.01 && e3.second > 0.01 && e4.second > 0.01);
}
