// SynthyBoy - engine tests, effects, modulation.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_fx_common.h"

TEST (fx_imported_delay_loop_band_follows_the_measured_width_at_bw_3_28)
{
    // Ladder Delay (Freq 685.67 Hz, BW 3.2816 octaves, Feedback 40 %): the loop gain of the source at 5.7 kHz is 3.54 dB below that at the centre
    // (echo 2 over echo 1, third-octave bands 5080-6400 and 1008-1270 Hz: -11.49 against -7.96 dB; ours before the knot -4.29 dB, after -3.54 dB).
    const double sr = 48000.0;
    const auto gainDb = [&] (float f)
    {
        synthyboy::synth::LoopBand band;
        band.setImported (685.6655f, 3.2816f);
        double peak = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            const float y = band.process (static_cast<float> (std::sin (6.283185307179586 * f * i / sr)));
            if (i > 24000)
                peak = std::max (peak, static_cast<double> (std::fabs (y)));
        }
        return 20.0 * std::log10 (peak);
    };
    CHECK_NEAR (gainDb (5700.0f) - gainDb (1130.0f), -3.54, 0.15);
}

TEST (fx_imported_delay_loop_band_rolls_off_like_two_bilinear_poles_at_the_top)
{
    // Echo 2 over echo 1 of the source (third-octave bands, ref = the band at 1.13 kHz for BW 3.2816 and at 1.43 kHz above): the loop band is two bilinear one poles, so the response
    // keeps falling steeply towards the Nyquist frequency at BW 3.28 (-8.94 dB at 11.4 kHz, -12.02 dB at 14.4 kHz) and stays flat at BW 8.25 (-0.08 / -0.17 dB); BW 6.0: -0.99 / -1.96 dB.
    const double sr = 48000.0;
    const auto gainDb = [&] (float bw, float f)
    {
        synthyboy::synth::LoopBand band;
        band.setImported (685.6655f, bw);
        double peak = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            const float y = band.process (static_cast<float> (std::sin (6.283185307179586 * f * i / sr)));
            if (i > 24000)
                peak = std::max (peak, static_cast<double> (std::fabs (y)));
        }
        return 20.0 * std::log10 (peak);
    };
    CHECK_NEAR (gainDb (3.2816f, 11400.0f) - gainDb (3.2816f, 1130.0f), -8.94, 0.2);
    CHECK_NEAR (gainDb (3.2816f, 14370.0f) - gainDb (3.2816f, 1130.0f), -12.02, 0.2);
    CHECK_NEAR (gainDb (6.0f, 11400.0f) - gainDb (6.0f, 1430.0f), -0.99, 0.2);
    CHECK_NEAR (gainDb (6.0f, 14370.0f) - gainDb (6.0f, 1430.0f), -1.96, 0.2);
    CHECK_NEAR (gainDb (8.25f, 11400.0f) - gainDb (8.25f, 1430.0f), -0.08, 0.2);
    CHECK_NEAR (gainDb (8.25f, 14370.0f) - gainDb (8.25f, 1430.0f), -0.17, 0.2);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// phaser depth 2 (P2)

namespace
{
std::vector<double> notchesOf (const KV& fx, double lo, double hi, int count)
{
    oracle::Overrides ov = noiseBase (fx);
    oracle::Overrides ref = noiseBase ({});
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
    std::vector<double> g (N / 2, 0.0);
    for (size_t i = 3; i + 3 < N / 2; ++i)
    {
        double u = 0, v = 0;
        for (size_t k = i - 2; k <= i + 2; ++k)
        {
            u += pa[k];
            v += pb[k];
        }
        g[i] = 10.0 * std::log10 (u / v);
    }
    struct N1 { double hz, db; };
    std::vector<N1> found;
    const double binHz = kSr / static_cast<double>(N);
    for (size_t i = 4; i + 4 < N / 2; ++i)
        if (g[i] < -12.0 && g[i] <= g[i - 1] && g[i] <= g[i + 1] && i * binHz >= lo && i * binHz <= hi)
            found.push_back ({ i * binHz, g[i] });
    // merge neighbours closer than 4 % keeping the deepest
    std::vector<N1> merged;
    for (const auto& f : found)
    {
        if (!merged.empty() && f.hz < merged.back().hz * 1.04)
        {
            if (f.db < merged.back().db)
                merged.back() = f;
        }
        else
            merged.push_back (f);
    }
    std::vector<double> out;
    for (const auto& m : merged)
        out.push_back (m.hz);
    (void) count;
    return out;
}
} // namespace

TEST (fx_imported_fixed_phaser_matches_the_measured_complex_response)
{
    using namespace synthyboy::synth;
    struct Probe { int bin; double real, imag; };
    const Probe probes[] = { { 8, .5190, .4277 }, { 16, .4812, -.1017 }, { 32, .6262, -.4571 },
                             { 64, .7481, 1.3178 }, { 128, .5284, -.1724 } };
    constexpr int frames = 1024;
    for (const auto& probe : probes)
    {
        Phaser phaser;
        phaser.prepare (48000.0);
        Phaser::Params params;
        params.mix = 1.0f;
        params.feedback = 0.8f;
        params.rate = 0.0f;
        params.depthSemis = 0.0f;
        params.centerHz = 600.0f;
        params.classicResponse = true;
        phaser.set (params);
        float left[frames], right[frames];
        for (int period = 0; period < 8; ++period)
        {
            for (int i = 0; i < frames; ++i)
                left[i] = right[i] = static_cast<float> (0.1 * std::cos (kTwoPi * probe.bin * i / frames));
            phaser.process (left, right, frames);
        }
        double real = 0.0, imag = 0.0;
        for (int i = 0; i < frames; ++i)
        {
            const double angle = kTwoPi * probe.bin * i / frames;
            real += left[i] * std::cos (angle);
            imag -= left[i] * std::sin (angle);
        }
        CHECK_NEAR (real * 20.0 / frames, probe.real, 0.055);
        CHECK_NEAR (imag * 20.0 / frames, probe.imag, 0.055);
    }
}

TEST (fx_imported_phaser_pole_count_and_spread_match_the_measured_chain)
{
    // source full wet response H = 0.75 + 0.5 P (Freq 600, Depth 0, Feedback 0) at the bins of a 1024 point probe, per pole count N and Depth 2
    using namespace synthyboy::synth;
    struct Probe { int bin; double real, imag; };
    struct Case { int poles; float spread; Probe probes[5]; };
    const Case cases[] = {
        { 1, 1.0f, { { 8, 1.2226, -0.1632 }, { 16, 1.1448, -0.3069 }, { 32, 0.8893, -0.4802 }, { 64, 0.3910, -0.3477 }, { 128, 0.3566, 0.3086 } } },
        { 8, 0.25f, { { 8, 0.2525, 0.0517 }, { 16, 0.8603, 0.4893 }, { 32, 0.2647, -0.1215 }, { 64, 1.2450, 0.0609 }, { 128, 1.2471, 0.0539 } } },
        { 16, 0.75f, { { 8, 0.5132, -0.4403 }, { 16, 0.9800, 0.4469 }, { 32, 1.1711, 0.2704 }, { 64, 0.8053, 0.4945 }, { 128, 0.9009, 0.4768 } } },
        { 18, 0.5f, { { 8, 0.4594, 0.4066 }, { 16, 0.2680, 0.1435 }, { 32, 0.9137, -0.4730 }, { 64, 0.2546, -0.0431 }, { 128, 0.6063, 0.4791 } } } };
    constexpr int frames = 1024;
    for (const Case& c : cases)
        for (const Probe& probe : c.probes)
        {
            Phaser phaser;
            phaser.prepare (48000.0);
            Phaser::Params params;
            params.mix = 1.0f;
            params.feedback = 0.0f;
            params.rate = 0.0f;
            params.depthSemis = 0.0f;
            params.centerHz = 600.0f;
            params.classicResponse = true;
            params.classicPoles = c.poles;
            params.classicSpread = c.spread;
            phaser.set (params);
            float left[frames], right[frames];
            for (int period = 0; period < 8; ++period)
            {
                for (int i = 0; i < frames; ++i)
                    left[i] = right[i] = static_cast<float> (0.1 * std::cos (kTwoPi * probe.bin * i / frames));
                phaser.process (left, right, frames);
            }
            double real = 0.0, imag = 0.0;
            for (int i = 0; i < frames; ++i)
            {
                const double angle = kTwoPi * probe.bin * i / frames;
                real += left[i] * std::cos (angle);
                imag -= left[i] * std::sin (angle);
            }
            CHECK_NEAR (real * 20.0 / frames, probe.real, 0.025);   // the largest difference of the 20 values is 0.021 (18 poles, 750 Hz: a notch of the chain where the response is 0.3)
            CHECK_NEAR (imag * 20.0 / frames, probe.imag, 0.025);
        }
}

TEST (fx_imported_phaser_mix_matches_the_measured_dry_and_wet_gains)
{
    using namespace synthyboy::synth;
    constexpr int frames = 64;
    const auto render = [] (float mix, float (&left)[frames], float (&right)[frames])
    {
        Phaser phaser;
        phaser.prepare (48000.0);
        Phaser::Params params;
        params.mix = mix;
        params.feedback = 0.8f;
        params.rate = 0.0f;
        params.depthSemis = 0.0f;
        params.centerHz = 600.0f;
        params.classicResponse = true;
        phaser.set (params);
        left[0] = right[0] = 1.0f;
        phaser.process (left, right, frames);
    };
    float full[frames] {}, fullR[frames] {};
    render (1.0f, full, fullR);
    struct Probe { float mix, dry, wet; };
    for (const Probe probe : { Probe { 0.2748538f, 0.92894084f, 0.09175520f }, Probe { 0.79f, 0.37863427f, 0.67605478f } })
    {
        float left[frames] {}, right[frames] {};
        render (probe.mix, left, right);
        CHECK_NEAR (left[0], probe.dry + probe.wet * full[0], 0.0002f);
        for (int i = 1; i < frames; ++i)
            CHECK_NEAR (left[i], probe.wet * full[i], 0.0002f);
    }
}

TEST (fx_phaser_depth2_notches_p2)
{
    const KV base = { { "phaser.on", 1 }, { "phaser.mix", 100 }, { "phaser.depth", 0 }, { "phaser.center", 1000 }, { "phaser.feedback", 0 }, { "phaser.blend", 100 }, { "phaser.rate", 0.04f } };
    struct Row { float d2; std::vector<double> hz; };
    const Row rows[] = { { 0, { 135, 416, 768, 1301, 2414, 7447 } }, { 12, { 129, 410, 762, 1312, 2455, 7617 } }, { -12, { 129, 410, 762, 1312, 2455, 7617 } },
                         { 24, { 123, 387, 750, 1336, 2572, 8121 } } };
    for (const Row& row : rows)
    {
        KV k = base;
        k.push_back ({ "phaser.depth2", row.d2 });
        const auto got = notchesOf (k, 60, 12000, 6);
        if (verbose())
        {
            std::printf ("    depth2 %g: ", row.d2);
            for (double f : got)
                std::printf ("%.0f ", f);
            std::printf ("\n");
        }
        CHECK_EQ (got.size(), row.hz.size());
        if (got.size() == row.hz.size())
            for (size_t i = 0; i < got.size(); ++i)
                // spec 8.1 (P2): +-3 % (+-8 Hz for the lowest); above 7 kHz the spec states the engine at the host rate is 5 .. 6 % low (the bilinear transform cramps the top octave): 6.5 %
                CHECK (std::fabs (got[i] - row.hz[i]) < (row.hz[i] > 7000 ? row.hz[i] * 0.065 : std::max (row.hz[i] * 0.03, i == 0 ? 8.0 : 0.0)));
    }
}

TEST (fx_envelope_delay_quantised_to_the_chunk)
{
    struct Row { float delayMs; double onset; };
    const Row rows[] = { { 0, 0.04 }, { 3, 5.35 }, { 15, 17.35 }, { 50, 52.02 }, { 100, 102.69 }, { 202, 204.02 }, { 250, 252.02 } };
    for (const Row& r : rows)
    {
        const double ms = envOnsetMs ({ { "env1.delay", r.delayMs } });
        if (verbose())
            std::printf ("    static delay %g ms: onset %.2f ms (spec %.2f)\n", r.delayMs, ms, r.onset);
        CHECK (std::fabs (ms - r.onset) <= 1.6); // the spec's onsets are the earlier engine's; this one quantises to the chunk and is at most 1.36 ms off them (m-142)
        CHECK (ms >= r.delayMs - 0.1); // the stage lasts at least its time
    }
    // a macro as the source of the delay: 25 % of the range -> 15.6 ms, 50 % -> 250 ms (the target is read at the note start)
    const KV macro = { { "mod01.source", srcChoiceFx ("macro1") }, { "mod01.destination", dstChoiceFx ("env1.delay") }, { "macro.1", 100 } };
    for (auto [amount, want] : { std::pair<float, double> { 25, 17.35 }, { 50, 252.02 } })
    {
        KV k = macro;
        k.push_back ({ "mod01.amount", amount });
        const double ms = envOnsetMs (k);
        if (verbose())
            std::printf ("    macro -> delay %g %%: onset %.2f ms (spec %.2f)\n", amount, ms, want);
        CHECK (std::fabs (ms - want) <= 1.6); // as the static delays (m-142)
    }
    // a control rate modulator that is still at its start value when the note begins: the stage lasts one chunk, not the target time
    {
        KV k = { { "mod01.source", srcChoiceFx ("env2") }, { "mod01.destination", dstChoiceFx ("env1.delay") }, { "mod01.amount", 50 }, { "env2.attack", 500 }, { "env2.sustain", 100 } };
        const double ms = envOnsetMs (k);
        if (verbose())
            std::printf ("    env2 (attack 500 ms) -> delay: onset %.2f ms (spec 2.69)\n", ms);
        CHECK (std::fabs (ms - 2.69) <= 1.6); // the spec's 2.69 ms, as the static delays (m-142)
    }
}

// Reusing test patterns, types and checks from fx_distortion_reset_clears_dc_blocker_and_downsample_phase (line 1159)
TEST (fx_flanger_delay_cap_and_phaser_denormal_flush)
{
    // (1) Flanger 0.1 s delay cap and maximum valid delay verification
    {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.rate = 0.0f;
        p.phaseOffset = 0.5f;
        p.centerHz = 20.0f;
        p.depth = 5.0f;
        fl.set (p);

        const int n1 = 16000;
        std::vector<float> l1 (n1, 0.0f), r1 (n1, 0.0f);
        r1[0] = 1.0f;
        fl.process (l1.data(), r1.data(), n1);

        // Because readCubic is evaluated before push at sample 0, an impulse fed at index 0 echoes at index period + 1.
        // Before fix (0.85 * sr clamp): delay echoes at sample 14281 (r1[4801] == 0.0f, r1[14281] ≈ 0.7071f).
        // After fix (0.10 * sr clamp): delay clamped to 4800 samples (r1[4801] ≈ 0.7071f, r1[14281] == 0.0f).
        std::printf ("FLANGER: echo at sample 4801=%.4f (unclamped 14281=%.4f)\n", r1[4801], r1[14281]);
        CHECK (std::fabs (r1[4801]) > 0.5f);
        CHECK (std::fabs (r1[14281]) < 1.0e-5f);

        // Maximum valid delay: depth = 1.0, centerHz = 20.0 Hz -> delay = 0.0995 s = 4776 samples.
        // Echo appears at sample 4776 + 1 = 4777.
        fl.reset();
        p.depth = 1.0f;
        fl.set (p);

        const int n2 = 6000;
        std::vector<float> l2 (n2, 0.0f), r2 (n2, 0.0f);
        r2[0] = 1.0f;
        fl.process (l2.data(), r2.data(), n2);

        // Fits within the 0.105 s buffer (8192 floats) without wrap-around:
        CHECK (std::fabs (r2[4777]) > 0.5f);
    }

    // (2) Phaser bpA / bpB feedback denormal flush
    {
        synth::Phaser ph;
        ph.prepare (kSr);
        ph.fast = false;
        synth::Phaser::Params p;
        p.mix = 1.0f;
        p.feedback = 0.5f;
        p.rate = 0.0f;
        p.depthSemis = 0.0f;
        p.centerHz = 2000.0f;
        p.blend = 0.0f;
        p.phaseOffset = 0.0f;
        p.depth2 = 0.0f;
        ph.set (p);

        const int n = 501;
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[0] = 1.0e-15f;
        r[0] = 1.0e-15f;

        ph.process (l.data(), r.data(), n);

        float maxTail = 0.0f;
        for (int i = 400; i <= 500; ++i)
        {
            maxTail = std::max (maxTail, std::fabs (l[i]));
            maxTail = std::max (maxTail, std::fabs (r[i]));
        }
        // Fails on unfixed code: maxTail ≈ 2.3e-21 > 0.0f due to unflushed recursive bpA/bpB states.
        // In fixed code: bpB is flushed below 1.0e-18f, silencing tails to exact 0.0f.
        CHECK_EQ (maxTail, 0.0f);
    }

    // (3) Bit-identity reference checksums across commits 1 and 2
    {
        struct Lcg
        {
            uint32_t state;
            explicit Lcg (uint32_t seed) : state (seed) {}
            uint32_t next() noexcept { state = state * 1664525u + 1013904223u; return state; }
            float sample() noexcept { return static_cast<float> (next()) * (1.0f / 4294967296.0f) - 0.5f; } // [-0.5, 0.5]
        };

        const int n = 512;
        // Two valid Flanger configs:
        const synth::Flanger::Params flConfigs[2] = {
            [] () { synth::Flanger::Params p; p.centerHz = 330.0f; p.depth = 0.5f; p.rate = 0.25f; p.feedback = 0.5f; return p; } (),
            [] () { synth::Flanger::Params p; p.centerHz = 20.0f; p.depth = 1.0f; p.rate = 1.7f; p.feedback = -0.6f; return p; } ()
        };

        for (int cfg = 0; cfg < 2; ++cfg)
        {
            synth::Flanger fl;
            fl.prepare (kSr);
            fl.set (flConfigs[cfg]);

            std::vector<float> bufL (n), bufR (n);
            Lcg rng (123456789u + static_cast<uint32_t> (cfg * 100));
            for (int i = 0; i < n; ++i)
            {
                bufL[i] = rng.sample();
                bufR[i] = rng.sample();
            }

            fl.process (bufL.data(), bufR.data(), n);

            double sumAbs = 0.0;
            for (int i = 0; i < n; ++i)
                sumAbs += static_cast<double> (std::fabs (bufL[i])) + static_cast<double> (std::fabs (bufR[i]));

            std::printf ("FLANGER-CHECKSUM cfg=%d sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                         cfg, sumAbs,
                         static_cast<double> (bufL[n - 8]), static_cast<double> (bufL[n - 7]),
                         static_cast<double> (bufL[n - 6]), static_cast<double> (bufL[n - 5]),
                         static_cast<double> (bufL[n - 4]), static_cast<double> (bufL[n - 3]),
                         static_cast<double> (bufL[n - 2]), static_cast<double> (bufL[n - 1]));
        }

        // One normal-level Phaser config:
        {
            synth::Phaser ph;
            ph.prepare (kSr);
            ph.fast = false;
            synth::Phaser::Params p;
            p.centerHz = 1200.0f;
            p.depthSemis = 18.0f;
            p.rate = 0.7f;
            p.feedback = 0.6f;
            p.blend = 0.5f;
            p.mix = 0.7f;
            ph.set (p);

            std::vector<float> bufL (n), bufR (n);
            Lcg rng (987654321u);
            for (int i = 0; i < n; ++i)
            {
                bufL[i] = rng.sample();
                bufR[i] = rng.sample();
            }

            ph.process (bufL.data(), bufR.data(), n);

            double sumAbs = 0.0;
            for (int i = 0; i < n; ++i)
                sumAbs += static_cast<double> (std::fabs (bufL[i])) + static_cast<double> (std::fabs (bufR[i]));

            std::printf ("PHASER-CHECKSUM sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                         sumAbs,
                         static_cast<double> (bufL[n - 8]), static_cast<double> (bufL[n - 7]),
                         static_cast<double> (bufL[n - 6]), static_cast<double> (bufL[n - 5]),
                         static_cast<double> (bufL[n - 4]), static_cast<double> (bufL[n - 3]),
                         static_cast<double> (bufL[n - 2]), static_cast<double> (bufL[n - 1]));
        }
    }
}

TEST (fx_t013_chorus_wet_gain_scaling_across_voices)
{
    auto rmsForVoices = [] (int voices)
    {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.mix = 1.0f;
        p.depth = 0.4f;
        p.feedback = 0.0f;
        p.voices = voices;
        ch.set (p);
        ch.set (p);
        constexpr int n = 4096;
        std::vector<float> l (n), r (n);
        uint32_t rng = 0x12345678u;
        for (int i = 0; i < n; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float v = (static_cast<float> (rng >> 8) / 8388608.0f - 1.0f) * 0.5f;
            l[i] = r[i] = v;
        }
        ch.process (l.data(), r.data(), n);
        double sum = 0.0;
        for (int i = 2048; i < n; ++i)
            sum += static_cast<double> (l[i]) * l[i];
        return std::sqrt (sum / 2048.0);
    };
    const double r1 = rmsForVoices (1);
    const double r4 = rmsForVoices (4);
    // an unscaled sum of 4 voices is 2x (uncorrelated) to 4x (coherent) the rms of one voice, a sum scaled by 1/4 is 0.5x (uncorrelated): a wet gain that keeps the level lies between
    CHECK (r4 < r1 * 1.5);
    CHECK (r4 > r1 * 0.5);
}

TEST (fx_t013_int_delay_over_255_samples_does_not_clip)
{
    synth::IntDelay d;
    d.prepare();   // the owner prepares it off the audio thread; set () never allocates
    d.set (1000);
    CHECK_EQ (d.get(), 1000);
    std::vector<float> l (1200, 0.0f), r (1200, 0.0f);
    l[0] = 1.0f;
    r[0] = -1.0f;
    d.process (l.data(), r.data(), 1200);
    CHECK_EQ (l[1000], 1.0f);
    CHECK_EQ (r[1000], -1.0f);
    CHECK_EQ (l[255], 0.0f);
}

TEST (fx_t013_phaser_feedback_flushes_denormals)
{
    synth::Phaser ph;
    ph.prepare (kSr);
    synth::Phaser::Params p;
    p.mix = 1.0f;
    p.feedback = 0.5f;
    ph.set (p);
    ph.set (p);
    std::vector<float> l (32, 0.0f), r (32, 0.0f);
    l[0] = r[0] = 0.5f;
    ph.process (l.data(), r.data(), 32);
    for (int blk = 0; blk < 200; ++blk)
    {
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        ph.process (l.data(), r.data(), 32);
        for (int i = 0; i < 32; ++i)
        {
            CHECK (std::fpclassify (l[i]) != FP_SUBNORMAL);
            CHECK (std::fpclassify (r[i]) != FP_SUBNORMAL);
        }
    }
}

TEST (fx_t040_chorus_deterministic_reset)
{
    synth::Chorus ch;
    ch.prepare (kSr);
    synth::Chorus::Params p;
    p.mix = 0.5f;
    p.rate = 0.8f;
    p.depth = 0.6f;
    p.feedback = 0.35f;
    p.voices = 4;
    ch.set (p);

    constexpr int kN = 2048;
    std::vector<float> inL (kN), inR (kN);
    for (int i = 0; i < kN; ++i)
    {
        const float s = 0.25f * std::sin (2.0f * 3.14159265f * 220.0f * static_cast<float> (i) / static_cast<float> (kSr));
        inL[i] = s;
        inR[i] = s;
    }

    auto runOnce = [&] (double& peakOut, double& rmsOut)
    {
        ch.reset();
        std::vector<float> l = inL;
        std::vector<float> r = inR;
        ch.process (l.data(), r.data(), kN, 0, kN);
        double peak = 0.0;
        double sumSq = 0.0;
        for (int i = 0; i < kN; ++i)
        {
            peak = std::max (peak, static_cast<double> (std::fabs (l[i])));
            peak = std::max (peak, static_cast<double> (std::fabs (r[i])));
            sumSq += static_cast<double> (l[i]) * l[i] + static_cast<double> (r[i]) * r[i];
        }
        peakOut = peak;
        rmsOut = std::sqrt (sumSq / (2.0 * kN));
    };

    double peak1 = 0.0, rms1 = 0.0;
    runOnce (peak1, rms1);

    // Dirty LFO phase and delay state before second reset
    ch.idle (512);
    ch.setPhase (0.37f);

    double peak2 = 0.0, rms2 = 0.0;
    runOnce (peak2, rms2);

    CHECK (peak1 > 0.0);
    CHECK (rms1 > 0.0);
    CHECK (peak1 == peak2);
    CHECK (rms1 == rms2);
}

TEST (fx_imported_delay_ping_pong_and_stereo_feedback)
{
    auto rmsWindow = [] (const std::vector<float>& buf, int start, int count) {
        double s = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double v = buf[start + i];
            s += v * v;
        }
        return std::sqrt (s / count);
    };
    const int n = static_cast<int> (kSr * 2.5);
    auto makeBurst = [&] (float gL, float gR) {
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        const int len = static_cast<int> (kSr * 0.05);
        for (int i = 0; i < len; ++i)
        {
            const float x = 0.5f * std::sin (2.0f * 3.14159265f * 440.0f * i / static_cast<float> (kSr));
            l[i] = x * gL;
            r[i] = x * gR;
        }
        return std::pair<std::vector<float>, std::vector<float>> (std::move (l), std::move (r));
    };

    // Classic Ping-Pong: mono sum 0.5*(xl+xr) -> L (tL) -> R (tL+tR) with feedback on R->L only.
    {
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 2;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.25f;
        p.timeR = 0.50f;
        p.cutoff = 685.67f;
        p.spread = 0.50f;

        auto runClassic = [&] (float gL, float gR) {
            synth::Delay d;
            d.prepare (kSr);
            d.set (p);
            auto [l, r] = makeBurst (gL, gR);
            for (int pos = 0; pos < n; pos += 128)
                d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
            return std::pair<std::vector<float>, std::vector<float>> (std::move (l), std::move (r));
        };

        auto [lC, rC] = runClassic (1.0f, 1.0f);
        auto [lL, rL] = runClassic (1.0f, 0.0f);
        const int w = static_cast<int> (kSr * 0.1);
        const int t250 = static_cast<int> (kSr * 0.25);
        const int t500 = static_cast<int> (kSr * 0.50);
        const int t750 = static_cast<int> (kSr * 0.75);
        const int t1000 = static_cast<int> (kSr * 1.00);
        // 1st echo on L only at 250ms; 500ms silent on both; 2nd echo on R only at 750ms; 3rd echo on L at 1000ms.
        CHECK (rmsWindow (lC, t250, w) > 0.1);
        CHECK (rmsWindow (rC, t250, w) < 1e-6);
        CHECK (rmsWindow (lC, t500, w) < 1e-6 && rmsWindow (rC, t500, w) < 1e-6);
        CHECK (rmsWindow (lC, t750, w) < 1e-6);
        CHECK (rmsWindow (rC, t750, w) > 0.1);
        const double l1 = rmsWindow (lC, t250, w), r2 = rmsWindow (rC, t750, w), l3 = rmsWindow (lC, t1000, w);
        CHECK_NEAR (r2 / l1, 1.0, 0.05);
        CHECK_NEAR (l3 / l1, 0.4, 0.05);
        // Mono sum: L-only burst gives exact half amplitude of center burst.
        CHECK_NEAR (rmsWindow (lL, t250, w) / l1, 0.5, 1e-5);
        CHECK (rmsWindow (rL, t250, w) < 1e-6);

        // Native Ping-Pong (classicMix = false) retains its original un-summed cross-feed behaviour.
        p.classicMix = false;
        synth::Delay dNat;
        dNat.prepare (kSr);
        dNat.set (p);
        auto [lN, rN] = makeBurst (1.0f, 0.0f);
        for (int pos = 0; pos < n; pos += 128)
            dNat.process (lN.data() + pos, rN.data() + pos, std::min (128, n - pos));
        CHECK (rmsWindow (lN, t250, w) < 1e-6);
        CHECK (rmsWindow (rN, t500, w) > 0.1);
    }

    // Classic Normal stereo mode scales slower channel feedback to match faster channel dB/s rate.
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 1;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.25f;
        p.timeR = 0.50f;
        p.cutoff = 685.67f;
        p.spread = 0.50f;
        d.set (p);
        auto [l, r] = makeBurst (1.0f, 1.0f);
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        const int w = static_cast<int> (kSr * 0.1);
        const double l250 = rmsWindow (l, static_cast<int> (kSr * 0.25), w);
        const double l500 = rmsWindow (l, static_cast<int> (kSr * 0.50), w);
        const double r500 = rmsWindow (r, static_cast<int> (kSr * 0.50), w);
        const double r1000 = rmsWindow (r, static_cast<int> (kSr * 1.00), w);
        CHECK_NEAR (l500 / l250, 0.4, 0.05);
        // R delay is 2 * L delay, so R feedback is 0.4^2 = 0.16 per echo.
        CHECK_NEAR (r1000 / r500, 0.16, 0.05);
    }
}

// Classic Ping-Pong loop gain with unequal times: a click through the source Ping-Pong with Offset L 1.0039 and Offset R 0.96875 (120 BPM) steps by -14.81 / -4.92 dB per loop at Feedback 20 / 60,
// with the times swapped or equal by -14.30 / -4.76 dB: the loop carries F^(tL / tR) when the left time is the longer one, as the Normal mode does for its longer lane.
TEST (fx_imported_delay_ping_pong_scales_the_feedback_of_a_longer_left_time)
{
    const int n = static_cast<int> (kSr * 6.0);
    auto loopRatio = [&] (float tL, float tR, float feedback)
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 2;
        p.mix = 1.0f;
        p.feedback = feedback;
        p.timeL = tL;
        p.timeR = tR;
        p.cutoff = 685.67f;
        p.spread = 0.50f;
        d.set (p);
        std::vector<float> l (static_cast<size_t> (n), 0.0f), r (static_cast<size_t> (n), 0.0f);
        const int len = static_cast<int> (kSr * 0.05);
        for (int i = 0; i < len; ++i)
            l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.5f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        auto rms = [&] (int k)
        {
            const int start = static_cast<int> (kSr * (tL + static_cast<float> (k) * (tL + tR)));
            double s = 0.0;
            for (int i = 0; i < len; ++i)
                s += static_cast<double> (l[static_cast<size_t> (start + i)]) * static_cast<double> (l[static_cast<size_t> (start + i)]);
            return std::sqrt (s / len);
        };
        return rms (2) / rms (1);
    };
    for (const float fb : { 0.2f, 0.6f })
    {
        const double equal = loopRatio (0.5f, 0.5f, fb);
        const double longerLeft = loopRatio (0.50195f, 0.484375f, fb);
        const double longerRight = loopRatio (0.484375f, 0.50195f, fb);
        CHECK_NEAR (longerLeft / equal, std::pow (static_cast<double> (fb), 0.50195 / 0.484375 - 1.0), 0.004);
        CHECK_NEAR (longerRight / equal, 1.0, 0.004);
    }
}

// The first echo of an imported delay against the settled source band (Freq knob 696.75 Hz, wet 100 %, no feedback, after the 0.1 s load settling transient): level of a sine at the given frequency over its input.
TEST (fx_imported_delay_first_echo_follows_the_measured_band)
{
    struct Probe { float bwKnob, hz, wantDb; };
    const Probe probes[] = {
        { 0.5f, 358.0f, -6.1f }, { 0.5f, 783.0f, 0.0f }, { 0.5f, 2617.0f, -11.1f },
        { 1.9f, 158.0f, -5.5f }, { 1.9f, 1050.0f, -0.3f }, { 1.9f, 4183.0f, -6.9f },
        { 4.587f, 158.0f, -0.4f }, { 4.587f, 1050.0f, 0.0f }, { 4.587f, 4183.0f, -0.6f },
        { 8.0f, 158.0f, 0.0f }, { 8.0f, 4183.0f, -0.1f },
    };
    for (const auto& probe : probes)
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 2;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.timeL = 0.2f;
        p.timeR = 0.2f;
        p.cutoff = 696.75f;
        p.spread = probe.bwKnob / 8.25f;
        d.set (p);
        const int n = static_cast<int> (kSr * 0.6);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < static_cast<int> (kSr * 0.25); ++i)
            l[i] = r[i] = 0.25f * std::sin (6.2831853f * probe.hz * static_cast<float> (i) / static_cast<float> (kSr));
        const std::vector<float> input = l;
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        // the echo of the steady part of the input: input window 0.10 .. 0.20 s, echo 0.2 s later
        double ein = 0.0, eout = 0.0;
        for (int i = static_cast<int> (kSr * 0.10); i < static_cast<int> (kSr * 0.20); ++i)
        {
            ein += static_cast<double> (input[i]) * input[i];
            eout += static_cast<double> (l[i + static_cast<int> (kSr * 0.2)]) * l[i + static_cast<int> (kSr * 0.2)];
        }
        const double gainDb = 10.0 * std::log10 (eout / ein);
        if (std::getenv ("SB_VERBOSE") != nullptr || std::fabs (gainDb - probe.wantDb) > 0.8)
            std::printf ("    bw %.3f at %.0f Hz: %.2f dB, want %.2f dB\n", probe.bwKnob, probe.hz, gainDb, probe.wantDb);
        CHECK_NEAR (gainDb, probe.wantDb, 0.8);
    }
}

// Discrete first and second Normal echoes fitted to a settled stereo pulse.
TEST (fx_imported_normal_delay_separates_first_tap_and_feedback_timing)
{
    for (const int rate : { 44100, 48000, 96000 })
        for (const bool hq : { false, true })
        {
            synth::Delay delay;
            delay.prepare (rate);
            synth::Delay::Params p;
            p.classicMix = true;
            p.hq = hq;
            p.timeL = p.timeR = 0.5f;
            p.mix = 1.0f;
            p.feedback = 0.4f;
            p.cutoff = 1462.8268f;
            p.spread = 1.4510711f / 8.25f;
            delay.set (p);
            const int first = rate / 2 - (hq ? 2 : 1);
            const int second = first + rate / 2 - (hq ? 1 : 0);
            std::vector<float> left (rate + 16), right (left.size());
            left[0] = 1.0f;
            delay.process (left.data(), right.data(), static_cast<int> (left.size()));
            CHECK_NEAR (left[first - 1], 0.0, 1e-6);
            CHECK_NEAR (left[first], 0.16949755, 1e-6);
            CHECK_NEAR (left[first + 1], 0.27544369, 2e-6);
            CHECK_NEAR (left[second - 1], 0.0, 1e-6);
            CHECK_NEAR (left[second], 0.4 * 0.16949755 * 0.16949755, 1e-6);
            CHECK (std::all_of (right.begin(), right.end(), [] (float v) { return v == 0.0f; }));

            delay.reset();
            p.classicFreeTime = true;
            p.timeL = p.timeR = 0.001f;
            delay.set (p);
            float pulse[16] = { 1.0f }, silent[16] = {};
            delay.process (pulse, silent, 16);
            const int shortest = hq ? 6 : 2;
            CHECK_NEAR (pulse[shortest - 1], 0.0, 1e-6);
            CHECK_NEAR (pulse[shortest], 0.16949755, 1e-6);
        }
}

// Imported Delay with BeatSync off (classicFreeTime): L=42.01ms / R=77.31ms lands at 1968 / 3662 samples (41.00 / 76.29 ms at 48 kHz),
// flat passband is 0.00 dB on settled notes, BeatSync keeps full time, and native Delay is bit-identical.
TEST (fx_imported_delay_free_time_offset_and_settled_echo_gain)
{
    const auto peakIdx = [] (bool classicFree, float timeL, float timeR, int n) {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.classicFreeTime = classicFree;
        p.style = 1;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.timeL = timeL;
        p.timeR = timeR;
        p.cutoff = 696.75f;
        p.spread = 1.0f;
        d.set (p);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[0] = r[0] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        auto argmax = [] (const std::vector<float>& v) {
            int best = 0;
            for (int i = 1; i < static_cast<int> (v.size()); ++i)
                if (std::abs (v[i]) > std::abs (v[best])) best = i;
            return best;
        };
        return std::pair<int, int> (argmax (l), argmax (r));
    };

    const auto [idxL, idxR] = peakIdx (true, 0.04201025f, 0.07731f, 6000);
    CHECK (std::abs (idxL - 1968) <= 1);
    CHECK (std::abs (idxR - 3662) <= 1);

    const auto [syncL, syncR] = peakIdx (false, 0.250f, 0.250f, 14000);
    CHECK (std::abs (syncL - 12000) <= 2);
    CHECK (std::abs (syncR - 12000) <= 2);

    // Settled flat passband gain is 0.00 dB (kImportedEchoGain = 1.0f) and native mode keeps 0.00 dB untouched.
    for (bool classic : { true, false })
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = classic;
        p.classicFreeTime = classic;
        p.style = 1;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.timeL = 0.04201f;
        p.timeR = 0.07731f;
        p.cutoff = 696.75f;
        p.spread = 1.0f;
        d.set (p);
        const int n = static_cast<int> (kSr * 0.4);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < static_cast<int> (kSr * 0.2); ++i)
            l[i] = r[i] = 0.25f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / static_cast<float> (kSr));
        const std::vector<float> in = l;
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        double ein = 0.0, eout = 0.0;
        for (int i = static_cast<int> (kSr * 0.08); i < static_cast<int> (kSr * 0.16); ++i)
        {
            ein += static_cast<double> (in[i]) * in[i];
            eout += static_cast<double> (l[i + idxL]) * l[i + idxL];
        }
        const double gainDb = 10.0 * std::log10 (eout / ein);
        CHECK_NEAR (gainDb, 0.0, 0.2);
    }
}

TEST (fx_imported_delay_tap_delay_topology)
{
    auto rmsWindow = [] (const std::vector<float>& buf, int start, int count) {
        double s = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double v = buf[start + i];
            s += v * v;
        }
        return std::sqrt (s / count);
    };
    const int n = static_cast<int> (kSr * 1.4);
    const int w = static_cast<int> (kSr * 0.08);
    auto makeBurst = [&] (float ampL, float ampR) {
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        const int len = static_cast<int> (kSr * 0.05);
        for (int i = 0; i < len; ++i)
        {
            const float v = std::sin (2.0f * 3.14159265f * 440.0f * i / static_cast<float> (kSr));
            l[i] = ampL * v;
            r[i] = ampR * v;
        }
        return std::pair<std::vector<float>, std::vector<float>> { std::move (l), std::move (r) };
    };

    // Classic Tap->Delay (style=3, classicMix=true): first echo at tL + tR on both L & R equal,
    // zero output at tL alone, subsequent echoes every tR with feedback^k decay.
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 3;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.20f;
        p.timeR = 0.30f;
        p.cutoff = 1000.0f;
        p.spread = 0.50f;
        d.set (p);
        auto [l, r] = makeBurst (0.8f, 0.4f);
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        // At tL (200 ms): silent before initial tL+tR arrival.
        CHECK (rmsWindow (l, static_cast<int> (kSr * 0.20), w) < 1e-5);
        CHECK (rmsWindow (r, static_cast<int> (kSr * 0.20), w) < 1e-5);
        // At tL + tR (500 ms): equal L & R output.
        const double l500 = rmsWindow (l, static_cast<int> (kSr * 0.50), w);
        const double r500 = rmsWindow (r, static_cast<int> (kSr * 0.50), w);
        CHECK (l500 > 0.3);
        CHECK_NEAR (l500, r500, 1e-6);
        // Second echo at tL + 2*tR (800 ms): scaled by ~feedback (0.4).
        const double l800 = rmsWindow (l, static_cast<int> (kSr * 0.80), w);
        CHECK_NEAR (l800 / l500, 0.4, 0.06);
    }

    // Native style=3 (classicMix=false): mid ping pong keeps distinct asymmetric L/R behavior.
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = false;
        p.style = 3;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.20f;
        p.timeR = 0.30f;
        p.cutoff = 1000.0f;
        p.spread = 0.50f;
        d.set (p);
        auto [l, r] = makeBurst (0.8f, 0.4f);
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        const double r300 = rmsWindow (r, static_cast<int> (kSr * 0.30), w);
        const double l300 = rmsWindow (l, static_cast<int> (kSr * 0.30), w);
        CHECK (r300 > 0.3);
        CHECK (l300 < 1e-5);
    }
}

// The imported chorus: the first and second tap delay of an impulse train follow the source sweep. The reference positions are the
// first peaks of the taps of the source's isolated FX Chorus (Rate 0.5 Hz, Delay 5 and 12 ms, Wet 100 %, Filt 6000, no feedback) on clicks 125 ms apart
// from 50 ms, left channel, clicks 2 to 5 (the source treats its first click differently and is not modelled). The sweep is gated by the activity of the stage
// (the clicks leave it idle part of the 125 ms), so the sweep law of the active stage and the idle hold enter; the model is within 0.55 ms of the source (0.45 ms before the start lead, which fits the chact captures at depth 6 / 12 / 20 to 0.2 / 0.25 / 0.4 ms and moves this older set by up to 0.5 ms).
TEST (fx_imported_chorus_taps_follow_the_measured_source_sweep)
{
    struct Case { float depthKnob; float tap1[4]; float tap2[4]; };
    const Case cases[] = {
        { 12.0f, { 9.02f, 11.15f, 13.21f, 15.21f }, { 36.35f, 34.33f, 32.40f, 30.48f } },
        { 4.0f, { 6.08f, 6.60f, 7.15f, 7.69f }, { 20.69f, 20.17f, 19.65f, 19.12f } },
    };
    for (const auto& c : cases)
    {
        // The imported mapping of the source knobs: depth 3.125 x knob, delays 0.95 x knob + 1 ms, sweep phase 0 degrees.
        ParamValues values = ParamValues::defaults();
        const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
        values.plain[key ("chorus.mix")] = 100.0f;
        values.plain[key ("chorus.rate")] = 0.5f;
        values.plain[key ("chorus.sync")] = 0.0f;
        values.plain[key ("chorus.depth")] = 3.125f * c.depthKnob;
        values.plain[key ("chorus.feedback")] = 0.0f;
        values.plain[key ("chorus.delay1")] = 0.95f * 5.0f + 1.0f;
        values.plain[key ("chorus.delay2")] = 0.95f * 12.0f + 1.0f;
        values.plain[key ("chorus.voices")] = 1.0f;
        values.plain[key ("chorus.filter_cutoff")] = 6000.0f;
        values.plain[key ("chorus.classic_phase")] = 0.0f;
        auto module = synth::makeFxModule (0);
        module->prepare (kSr);
        synth::FxFrame frame;
        frame.sampleRate = kSr;
        module->update (frame, values.plain, nullptr);
        const int n = static_cast<int> (kSr * 0.9);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (int k = 0; k < 7; ++k)
        {
            const size_t at = static_cast<size_t> (kSr * (0.05 + 0.125 * k));
            l[at] = r[at] = 1.0f;
        }
        module->process (l.data(), r.data(), n, 0, n);
        for (int k = 0; k < 4; ++k)
        {
            const int click = static_cast<int> (kSr * (0.05 + 0.125 * (k + 2)));
            for (int tap = 0; tap < 2; ++tap)
            {
                const float want = tap == 0 ? c.tap1[k] : c.tap2[k];
                int best = 0;
                float peak = 0.0f;
                for (int j = static_cast<int> ((want - 0.9f) * 0.001f * kSr); j <= static_cast<int> ((want + 0.9f) * 0.001f * kSr); ++j)
                    if (std::fabs (l[static_cast<size_t> (click + j)]) > peak) { peak = std::fabs (l[static_cast<size_t> (click + j)]); best = j; }
                const float got = 1000.0f * best / static_cast<float> (kSr);
                if (std::fabs (got - want) > 0.55f)
                    std::printf ("    depth %.0f click %d tap %d: want %.2f ms got %.2f ms\n", c.depthKnob, k + 2, tap + 1, want, got);
                CHECK (std::fabs (got - want) < 0.55f);
            }
        }
    }
}

// The imported chorus while the stage is always active (feedback 13.4 %, clicks 100 ms apart): the taps of the source's FX Chorus of a factory keyboard preset
// (Rate 0.2 Hz, depth knob 26.458, Delay 4.543 and 0.936 ms, Wet 71.93 %, Filt 2963, Feedback 13.39 %, sweep phase 0) sweep at 24.4 ms/s each (the
// deconvolved tap positions of clicks 2 to 8 and 2 to 7, left channel; the engine peak is found within 0.9 ms and may differ from them by the filter delay).
TEST (fx_imported_chorus_sweep_follows_the_measured_always_active_rate)
{
    const float tap1[7] = { 27.90f, 25.50f, 23.06f, 20.60f, 18.17f, 15.73f, 13.29f };
    const float tap2[6] = { 40.75f, 43.33f, 45.90f, 48.46f, 51.02f, 53.58f };
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 71.93f;
    values.plain[key ("chorus.rate")] = 0.2f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 3.125f * 26.458f;
    values.plain[key ("chorus.feedback")] = 13.39f;
    values.plain[key ("chorus.delay1")] = 0.95f * 4.543f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 0.9364f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2963.0f;
    values.plain[key ("chorus.classic_phase")] = 0.0f;
    auto module = synth::makeFxModule (0);
    module->prepare (kSr);
    synth::FxFrame frame;
    frame.sampleRate = kSr;
    module->update (frame, values.plain, nullptr);
    const int n = static_cast<int> (kSr * 1.0);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    for (int k = 0; k < 9; ++k)
    {
        const size_t at = static_cast<size_t> (kSr * (0.05 + 0.1 * k));
        l[at] = r[at] = 1.0f;
    }
    module->process (l.data(), r.data(), n, 0, n);
    // the strongest sample of the click response within 3 ms of the wanted tap
    const auto peakNear = [&] (int click, float wantMs) {
        const int base = static_cast<int> (kSr * (0.05 + 0.1 * click));
        int best = 0;
        float bestAbs = -1.0f;
        for (int j = static_cast<int> ((wantMs - 1.5f) * 0.001f * kSr); j <= static_cast<int> ((wantMs + 1.5f) * 0.001f * kSr); ++j)
            if (std::fabs (l[static_cast<size_t> (base + j)]) > bestAbs)
            {
                bestAbs = std::fabs (l[static_cast<size_t> (base + j)]);
                best = j;
            }
        return 1000.0f * static_cast<float> (best) / static_cast<float> (kSr);
    };
    // the raw peak scatters by about 1.5 ms around the deconvolved source taps (the satellite taps and the feedback tail share the window), so the sweep is judged by
    // the move of the mean tap position between the first and the last three clicks of the series: 9.76 ms (tap 1) and 7.69 ms (tap 2) in the source
    const auto mean3 = [&] (const float* want, int first) {
        float sum = 0.0f;
        for (int k = first; k < first + 3; ++k)
            sum += peakNear (k + 1, want[k]) / 3.0f;
        return sum;
    };
    CHECK_NEAR (mean3 (tap1, 0) - mean3 (tap1, 4), 9.76f, 1.0f);
    CHECK_NEAR (mean3 (tap2, 3) - mean3 (tap2, 0), 7.69f, 1.0f);
}

// The sweep of the imported chorus after a click: the stop rule (the sweep runs while the input or a tap is above 1.4e-6 and 32 ms longer, 3 ms after the first burst) and the first burst after the very
// first input (tolerance 1.2 ms: the matched-filter estimate of the test differs from the deconvolution of the measurement by up to 1 ms). Reference: the source chorus of a factory keyboard preset with depth knob 6, Delay 18 and 1 ms, Rate 0.8 Hz, Feedback 13.4 %, sweep phase 94.97 degrees (the stored LFO phasor),
// a click at 0.5 s (the first input), then clicks at 6.0 and 6.3 s and 11.0 s (deconvolved taps of the left channel, longer tap / shorter tap in ms:
// 31.56 / 2.92, 27.98 / 5.33, 23.08 / 10.44). The click is a 12 ms damped burst of the peak level 0.134 of the source oscillator.
TEST (fx_imported_chorus_sweep_after_clicks_follows_the_source_stop_rule_and_first_burst)
{
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 71.93f;
    values.plain[key ("chorus.rate")] = 0.8f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 3.125f * 6.0f;
    values.plain[key ("chorus.feedback")] = 13.4f;
    values.plain[key ("chorus.delay1")] = 0.95f * 18.0f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 1.0f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2963.0f;
    values.plain[key ("chorus.classic_phase")] = 94.9685f;
    auto module = synth::makeFxModule (0);
    module->prepare (kSr);
    synth::FxFrame frame;
    frame.sampleRate = kSr;
    module->update (frame, values.plain, nullptr);
    const int n = static_cast<int> (kSr * 12.0);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    const double clicks[4] = { 0.5, 6.0, 6.3, 11.0 };
    for (double c : clicks)
    {
        const size_t at = static_cast<size_t> (kSr * c);
        for (int j = 0; j < 580; ++j)
            l[at + static_cast<size_t> (j)] = r[at + static_cast<size_t> (j)] = 0.134f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f);
    }
    module->process (l.data(), r.data(), n, 0, n);
    // the two strongest taps of a click response of the left channel: the wet response is the output (dry part removed by the burst length: taps lie beyond 1.5 ms)
    const auto taps = [&] (double click, float* longer, float* shorter) {
        const int base = static_cast<int> (kSr * click);
        const int from = static_cast<int> (kSr * 0.0015), to = static_cast<int> (kSr * 0.044);
        // matched filter with the burst: the correlation of the response with the click at every delay
        std::vector<float> corr (static_cast<size_t> (to + 1), 0.0f);
        for (int d = from; d <= to; ++d)
        {
            float s = 0.0f;
            for (int j = 0; j < 580; ++j)
                s += l[static_cast<size_t> (base + d + j)] * (0.134f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f));
            corr[static_cast<size_t> (d)] = s;
        }
        int a = from;
        for (int d = from; d <= to; ++d)
            if (corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (a)]) a = d;
        int b = -1;
        for (int d = from; d <= to; ++d)
            if (std::abs (d - a) > static_cast<int> (kSr * 0.004) && (b < 0 || corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (b)])) b = d;
        const float ta = 1000.0f * static_cast<float> (a) / static_cast<float> (kSr), tb = 1000.0f * static_cast<float> (b) / static_cast<float> (kSr);
        *longer = std::max (ta, tb);
        *shorter = std::min (ta, tb);
    };
    const double at[3] = { 6.0, 6.3, 11.0 };
    const float wantLong[3] = { 31.56f, 27.98f, 23.08f }, wantShort[3] = { 2.92f, 5.33f, 10.44f };
    for (int k = 0; k < 3; ++k)
    {
        float longer = 0.0f, shorter = 0.0f;
        taps (at[k], &longer, &shorter);
        if (std::fabs (longer - wantLong[k]) > 1.4f || std::fabs (shorter - wantShort[k]) > 1.4f)
            std::printf ("    click %.1f s: want %.2f / %.2f ms got %.2f / %.2f ms\n", at[k], wantLong[k], wantShort[k], longer, shorter);
        CHECK (std::fabs (longer - wantLong[k]) < 1.4f);
        CHECK (std::fabs (shorter - wantShort[k]) < 1.4f);
    }
}

// The first signal after a fresh state starts the sweep 22 ms of sweep time behind the stored phase. Reference: the source chorus (Rate 0.8 Hz, depth knob 12, Delay 18 and 1 ms,
// Wet 100 %, no feedback) on 12 ms damped bursts in pairs 0.7 s apart every 5 s from 1.0 s; deconvolved taps of the left channel, longer tap / shorter tap in ms at the burst of 11.7, 16.0 and
// 21.0 s: 39.58 / 7.17, 35.92 / 11.19, 29.04 / 18.73. Without the lead the taps are 1.1 to 1.2 ms away (the matched filter of the test reads the taps to about 0.5 ms).
TEST (fx_imported_chorus_start_lead_puts_the_later_bursts_on_the_source_taps)
{
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 100.0f;
    values.plain[key ("chorus.rate")] = 0.8f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 3.125f * 12.0f;
    values.plain[key ("chorus.feedback")] = 0.0f;
    values.plain[key ("chorus.delay1")] = 0.95f * 18.0f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 1.0f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2963.0f;
    values.plain[key ("chorus.classic_phase")] = 94.9685f;
    auto module = synth::makeFxModule (0);
    module->prepare (kSr);
    synth::FxFrame frame;
    frame.sampleRate = kSr;
    module->update (frame, values.plain, nullptr);
    const int n = static_cast<int> (kSr * 21.2);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    const auto burst = [] (int j) { return 0.15f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f); };
    const double clicks[9] = { 1.0, 1.7, 6.0, 6.7, 11.0, 11.7, 16.0, 16.7, 21.0 };
    for (double c : clicks)
    {
        const size_t at = static_cast<size_t> (kSr * c);
        for (int j = 0; j < 580; ++j)
            l[at + static_cast<size_t> (j)] = r[at + static_cast<size_t> (j)] = burst (j);
    }
    module->process (l.data(), r.data(), n, 0, n);
    const auto taps = [&] (double click, float* longer, float* shorter) {
        const int base = static_cast<int> (kSr * click);
        const int from = static_cast<int> (kSr * 0.0015), to = static_cast<int> (kSr * 0.044);
        std::vector<float> corr (static_cast<size_t> (to + 1), 0.0f);
        for (int d = from; d <= to; ++d)
        {
            float s = 0.0f;
            for (int j = 0; j < 580; ++j)
                s += l[static_cast<size_t> (base + d + j)] * burst (j);
            corr[static_cast<size_t> (d)] = s;
        }
        int a = from;
        for (int d = from; d <= to; ++d)
            if (corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (a)]) a = d;
        int b = -1;
        for (int d = from; d <= to; ++d)
            if (std::abs (d - a) > static_cast<int> (kSr * 0.004) && (b < 0 || corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (b)])) b = d;
        const float ta = 1000.0f * static_cast<float> (a) / static_cast<float> (kSr), tb = 1000.0f * static_cast<float> (b) / static_cast<float> (kSr);
        *longer = std::max (ta, tb);
        *shorter = std::min (ta, tb);
    };
    const double at[3] = { 11.7, 16.0, 21.0 };
    const float wantLong[3] = { 39.58f, 35.92f, 29.04f }, wantShort[3] = { 7.17f, 11.19f, 18.73f };
    for (int k = 0; k < 3; ++k)
    {
        float longer = 0.0f, shorter = 0.0f;
        taps (at[k], &longer, &shorter);
        CHECK (std::fabs (longer - wantLong[k]) < 0.6f);
        CHECK (std::fabs (shorter - wantShort[k]) < 0.6f);
    }
}

// The sweep of the imported chorus stands still through a pause (rack clock). Reference: the source ladder chorus (Rate 0.0614 Hz, Feedback 13.4, Delay 4.54 and 0.94 ms,
// Wet 71.9, the depth of the imported default 0.8125) on clicks: a click at 3.05 s after a lead-in click at 0.05 s has the taps of the click at 3.55 s after a first click at 3.05 s (the sweep did not move in the 3 s pause), deconvolved
// taps of the left channel 28.29 / 40.17 ms (shorter / longer) in both series. A stop level that keeps the sweep awake for the decaying tail of a click moves the taps after the pause.
TEST (fx_imported_chorus_sweep_stands_still_through_a_pause_of_three_seconds)
{
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 71.93f;
    values.plain[key ("chorus.rate")] = 0.0613916f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 81.25f;
    values.plain[key ("chorus.feedback")] = 13.3889f;
    values.plain[key ("chorus.delay1")] = 0.95f * 4.5431f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 0.93636f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2962.9f;
    values.plain[key ("chorus.classic_phase")] = 94.9685f;
    const auto burst = [] (int j) { return 0.15f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f); };
    const auto render = [&] (const std::vector<double>& clicks) {
        auto module = synth::makeFxModule (0);
        module->prepare (kSr);
        synth::FxFrame frame;
        frame.sampleRate = kSr;
        module->update (frame, values.plain, nullptr);
        const int n = static_cast<int> (kSr * 5.0);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (double c : clicks)
        {
            const size_t at = static_cast<size_t> (kSr * c);
            for (int j = 0; j < 580; ++j)
                l[at + static_cast<size_t> (j)] = r[at + static_cast<size_t> (j)] = burst (j);
        }
        module->process (l.data(), r.data(), n, 0, n);
        return l;
    };
    const auto taps = [&] (const std::vector<float>& l, double click, float* longer, float* shorter) {
        const int base = static_cast<int> (kSr * click);
        const int from = static_cast<int> (kSr * 0.0015), to = static_cast<int> (kSr * 0.060);
        std::vector<float> corr (static_cast<size_t> (to + 1), 0.0f);
        for (int d = from; d <= to; ++d)
        {
            float s = 0.0f;
            for (int j = 0; j < 580; ++j)
                s += l[static_cast<size_t> (base + d + j)] * burst (j);
            corr[static_cast<size_t> (d)] = s;
        }
        int a = from;
        for (int d = from; d <= to; ++d)
            if (corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (a)]) a = d;
        int b = -1;
        for (int d = from; d <= to; ++d)
            if (std::abs (d - a) > static_cast<int> (kSr * 0.004) && (b < 0 || corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (b)])) b = d;
        const float ta = 1000.0f * static_cast<float> (a) / static_cast<float> (kSr), tb = 1000.0f * static_cast<float> (b) / static_cast<float> (kSr);
        *longer = std::max (ta, tb);
        *shorter = std::min (ta, tb);
    };
    const std::vector<float> withLeadIn = render ({ 0.05, 3.05 }), withoutLeadIn = render ({ 3.05, 3.55 });
    float longerA = 0.0f, shorterA = 0.0f, longerB = 0.0f, shorterB = 0.0f;
    taps (withLeadIn, 3.05, &longerA, &shorterA);
    taps (withoutLeadIn, 3.55, &longerB, &shorterB);
    CHECK (std::fabs (longerA - longerB) < 0.35f);
    CHECK (std::fabs (shorterA - shorterB) < 0.35f);
    CHECK (std::fabs (longerA - 40.17f) < 1.4f);
    CHECK (std::fabs (shorterA - 28.29f) < 1.4f);
}

// The Ring Mod carrier of the imported mode runs on the rack clock: it advances for the samples the chain reports as awake (units behind it still have signal, FxModule::rackAwakeSamples),
// as the source carrier of a rack runs through the tails behind it. Reference: the source carrier peaks after a note at the knob 0 (8.176 Hz) 0.100 at 0.45 .. 0.575 s of running time. A 0.1 s tone,
// awake reported up to 0.45 s, 1.5 s of rest and a second tone start the carrier of the second tone at the value of a tone that ran 0.45 s; without the report it starts at that of 0.13 s (0.053 against 0.116 measured here).
TEST (fx_imported_ring_mod_carrier_runs_through_the_awake_time_reported_by_the_rack)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::RingMod))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    const auto render = [&] (bool reportAwake)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", 1.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 8.17579937f);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> in (static_cast<size_t> (sr * 3), 0.0f);
        for (size_t i = 0; i < in.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr;
            if (t < 0.1 || (t >= 2.0 && t < 2.4))
                in[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
        }
        std::vector<float> left (in), right (in);
        for (int pos = 0; pos + kControlPeriod <= static_cast<int> (in.size()); pos += kControlPeriod)
        {
            const double t = static_cast<double> (pos) / sr;
            module->rackAwakeSamples = (reportAwake && t >= 0.1 && t < 0.45) ? kControlPeriod : 0;
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        // the carrier peak over the first 0.125 s of the second tone: the gain of the output against the input over 8 ms windows
        double best = 0.0;
        const int win = sr / 125;
        for (int i = 2 * sr; i < static_cast<int> (2.125 * sr); i += win / 2)
        {
            double xy = 0.0, xx = 0.0;
            for (int k = 0; k < win; ++k)
            {
                xy += static_cast<double> (in[static_cast<size_t> (i + k)]) * left[static_cast<size_t> (i + k)];
                xx += static_cast<double> (in[static_cast<size_t> (i + k)]) * in[static_cast<size_t> (i + k)];
            }
            best = std::max (best, std::fabs (xy / xx));
        }
        return best;
    };
    CHECK_NEAR (render (true), 0.100, 0.03);
    CHECK (render (false) < 0.07);
}

// Imported Chorus clamps depth above knob 26.0 (p.depth <= 0.8125 -> 62.6 ms max extent, equal on L and R),
// sweeps at the Rate knob in Hz while the stage is active and pauses on silence, and leaves native Chorus untouched.
TEST (fx_imported_chorus_depth_clamp_and_rate_law)
{
    auto renderImpulse = [] (bool classic, float depthPct, float delay2Ms, float rateHz) {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.classic = classic;
        p.mix = 1.0f;
        p.rate = rateHz;
        p.depth = depthPct * 0.01f;
        p.feedback = 0.0f;
        p.delay1 = classic ? (0.95f * 5.0f + 1.0f) * 0.001f : 0.005f;
        p.delay2 = classic ? (0.95f * delay2Ms + 1.0f) * 0.001f : delay2Ms * 0.001f;
        p.voices = 1;
        p.cutoff = 6000.0f;
        p.spread = 1.0f;
        ch.set (p);
        ch.setPhase (0.0f);
        const int n = static_cast<int> (kSr * 2.2);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        // Click at t = 0.05s, 0.55s, 1.05s, 1.55s
        for (int k = 0; k < 4; ++k)
        {
            const size_t at = static_cast<size_t> (kSr * (0.05 + 0.5 * k));
            l[at] = r[at] = 1.0f;
        }
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        return std::pair<std::vector<float>, std::vector<float>> (std::move (l), std::move (r));
    };

    // Depth 81.25% (knob 26.0) and 100.0% (knob 32.0) produce identical classic output, whereas native Chorus differs.
    const auto [c26L, c26R] = renderImpulse (true, 81.25f, 12.0f, 0.5f);
    const auto [c32L, c32R] = renderImpulse (true, 100.0f, 12.0f, 0.5f);
    double maxDiffClassic = 0.0;
    for (size_t i = 0; i < c26L.size(); ++i)
        maxDiffClassic = std::max (maxDiffClassic, static_cast<double> (std::max (std::abs (c26L[i] - c32L[i]), std::abs (c26R[i] - c32R[i]))));
    CHECK (maxDiffClassic < 1e-6);

    const auto [n81L, n81R] = renderImpulse (false, 81.25f, 12.0f, 0.5f);
    const auto [n100L, n100R] = renderImpulse (false, 100.0f, 12.0f, 0.5f);
    double maxDiffNative = 0.0;
    for (size_t i = 0; i < n81L.size(); ++i)
        maxDiffNative = std::max (maxDiffNative, static_cast<double> (std::abs (n81L[i] - n100L[i])));
    CHECK (maxDiffNative > 0.05);

    // The imported sweep pauses on silence: the position of the first tap at the second click does not depend on the gap between the clicks
    // (0.5 s or 1.5 s of silence, no feedback), whereas the same gap with clicks in between would move it.
    const auto gapRender = [&] (double gapSec) {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.classic = true;
        p.mix = 1.0f;
        p.rate = 0.5f;
        p.depth = 0.375f;
        p.feedback = 0.0f;
        p.delay1 = (0.95f * 5.0f + 1.0f) * 0.001f;
        p.delay2 = (0.95f * 12.0f + 1.0f) * 0.001f;
        p.voices = 1;
        p.cutoff = 6000.0f;
        p.spread = 1.0f;
        ch.set (p);
        ch.setPhase (0.0f);
        const int n = static_cast<int> (kSr * (0.2 + gapSec));
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[static_cast<size_t> (kSr * 0.05)] = r[static_cast<size_t> (kSr * 0.05)] = 1.0f;
        l[static_cast<size_t> (kSr * (0.05 + gapSec))] = r[static_cast<size_t> (kSr * (0.05 + gapSec))] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        return l;
    };
    const auto firstPeakAt = [] (const std::vector<float>& buf, double tClickSec) {
        const int base = static_cast<int> (kSr * tClickSec);
        int best = 100;
        float bestAmp = 0.0f;
        for (int j = static_cast<int> (0.002 * kSr); j < static_cast<int> (0.038 * kSr); ++j)
            if (std::abs (buf[static_cast<size_t> (base + j)]) > bestAmp) { bestAmp = std::abs (buf[static_cast<size_t> (base + j)]); best = j; }
        return 1000.0 * best / kSr;
    };
    const double shortGap = firstPeakAt (gapRender (0.5), 0.55);
    const double longGap = firstPeakAt (gapRender (1.5), 1.55);
    CHECK_NEAR (shortGap, longGap, 0.03);
}

// Both taps of the imported chorus share one base delay: the source taps sit 0.255 ms above the Delay knob value on both taps (Filt 2318 Hz, depth 0) for knobs 18 / 1, 5 / 0 and
// 2 / 15; a different base delay per tap left them 0.164 ms early and 0.186 ms late.
TEST (fx_imported_chorus_taps_share_one_base_delay)
{
    // white noise through the chorus, the impulse response of the left channel from the cross correlation with the input; the centroid of its square within +-0.5 ms of each tap
    const auto centroidOffsetMs = [] (float delay1Ms, float delay2Ms, float tapMs) {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.classic = true;
        p.mix = 1.0f;
        p.rate = 0.078125f;
        p.depth = 0.0f;
        p.feedback = 0.0f;
        p.delay1 = delay1Ms * 0.001f;
        p.delay2 = delay2Ms * 0.001f;
        p.voices = 1;
        p.cutoff = 2318.0f;
        p.spread = 1.0f;
        ch.set (p);
        ch.setPhase (0.0f);
        const int n = static_cast<int> (kSr * 3.0);
        std::vector<float> in (static_cast<size_t> (n)), l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
        uint32_t state = 777u;
        for (int i = 0; i < n; ++i)
        {
            state = state * 1664525u + 1013904223u;
            in[static_cast<size_t> (i)] = l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.1f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
        }
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        const int skip = static_cast<int> (kSr * 0.2);
        const auto response = [&] (int lag) {
            double s = 0.0;
            for (int i = skip; i < n - 8000; ++i)
                s += static_cast<double> (l[static_cast<size_t> (i + lag)]) * static_cast<double> (in[static_cast<size_t> (i)]);
            return s;
        };
        const int centre = static_cast<int> (0.001 * kSr * tapMs), half = static_cast<int> (0.0005 * kSr);
        double num = 0.0, den = 0.0;
        for (int lag = centre - half; lag <= centre + half; ++lag)
        {
            const double e = response (lag) * response (lag);
            num += lag * e;
            den += e;
        }
        return 1000.0 * num / den / kSr - tapMs;
    };
    const double a = centroidOffsetMs (18.1f, 1.1f, 18.1f), b = centroidOffsetMs (18.1f, 1.1f, 1.1f), c = centroidOffsetMs (2.0f, 15.25f, 15.25f), d = centroidOffsetMs (2.0f, 15.25f, 2.0f);
    // reference values of this estimator (offset of the centroid from the tap delay, ms): the estimator is the one of the probe scripts (the same bias on the source); with the earlier base delays
    // (-0.05 ms on tap 1, +0.30 ms on tap 2) the engine taps read 0.164 ms earlier and 0.186 ms later than the source
    CHECK_NEAR (a, 0.151, 0.02);
    CHECK_NEAR (b, -0.420, 0.02);
    CHECK_NEAR (c, 0.004, 0.02);
    CHECK_NEAR (d, -0.402, 0.02);
}

TEST (fx_classic_hyper_preserves_stereo_and_dimension_taps)
{
    synth::ClassicHyper ch;
    ch.prepare (kSr);
    ch.set (1.0f, 4, 0.5f, 4.0f, 0.0f, 0.0f);

    const int n = static_cast<int> (kSr * 0.25);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    for (int i = 0; i < n; ++i)
        l[i] = 0.3f * std::sin (2.0f * synth::kPif * 440.0f * i / static_cast<float> (kSr));
    ch.process (l.data(), r.data(), n, n);

    double rSq = 0.0, lSq = 0.0;
    for (int i = 0; i < n; ++i)
    {
        lSq += l[i] * l[i];
        rSq += r[i] * r[i];
    }
    CHECK (lSq > 1e-3);
    CHECK (rSq == 0.0);

    // Classic Dimension: pure-Side tap pairs P (15.02 + 100 s, 20.9075 + 139.24 s ms, polarity +, -) and Q (17.7225 + 118 s, 24.6675 + 164.30 s ms, polarity +, -)
    // whose gains are 0.4765 * cos and 0.4765 * sin of an LFO at 0.455 Hz that starts at -90 degrees on the first audio sample (dimSize s = 0.645).
    ch.reset();
    ch.set (0.0f, 4, 0.6f, 4.0f, 1.0f, 0.645f);
    const int nd = static_cast<int> (kSr * 0.25);
    std::vector<float> dl (nd, 0.0f), dr (nd, 0.0f);
    dl[0] = dr[0] = 1.0f;
    ch.process (dl.data(), dr.data(), nd, nd);
    CHECK_NEAR (dl[0] + dr[0], 2.0f, 1e-5f);
    CHECK_NEAR (dl[0] - dr[0], 0.0f, 1e-5f);

    for (int i = 100; i < nd; ++i)
        CHECK_NEAR (dl[i] + dr[i], 0.0f, 1e-5f);
    // the gain of the echo around a tap: the sum of the interpolated pulse (+- 3 samples; the interpolation kernel sums to 1)
    const auto echo = [&] (double ms) {
        const int c = static_cast<int> (std::lround (ms * 0.001 * kSr));
        double e = 0.0;
        for (int i = c - 3; i <= c + 3; ++i)
            e += static_cast<double> (dl[i]);
        return e;
    };
    const auto expectedGain = [] (double ms, bool qPair, bool positive) {
        const double ang = 2.0 * 3.14159265358979323846 * (-0.25 + 0.4550 * ms * 0.001);
        return 0.4765 * (qPair ? std::sin (ang) : std::cos (ang)) * (positive ? 1.0 : -1.0);
    };
    const double s = 0.645;
    const double p1 = 15.020 + 100.0 * s, p2 = 20.9075 + 139.24 * s, q1 = 17.7225 + 118.0 * s, q2 = 24.6675 + 164.30 * s;
    CHECK_NEAR (echo (p1), expectedGain (p1, false, true), 0.03);
    CHECK_NEAR (echo (p2), expectedGain (p2, false, false), 0.03);
    CHECK_NEAR (echo (q1), expectedGain (q1, true, true), 0.03);
    CHECK_NEAR (echo (q2), expectedGain (q2, true, false), 0.03);
    // a quarter of the LFO period (0.5495 s) after the start the P pair carries the full gain
    ch.reset();
    ch.set (0.0f, 4, 0.6f, 4.0f, 1.0f, 0.0f);
    const int late = static_cast<int> (kSr * 0.5495);
    std::vector<float> el (late + nd, 0.0f), er (late + nd, 0.0f);
    el[0] = er[0] = 1.0e-4f;
    el[late] = er[late] = 1.0f;
    for (int pos = 0; pos < late + nd; pos += 512)
        ch.process (el.data() + pos, er.data() + pos, std::min (512, late + nd - pos), 512);
    const double t0 = 0.5495;
    const double angP = 2.0 * 3.14159265358979323846 * (-0.25 + 0.4550 * (t0 + 0.01502));
    const int pAt = late + static_cast<int> (std::lround (15.02 * 0.001 * kSr));
    double pe = 0.0;
    for (int i = pAt - 3; i <= pAt + 3; ++i) pe += static_cast<double> (el[i]);
    CHECK_NEAR (pe, 0.4765 * std::cos (angP), 0.03);
}

// Source Hyper voice starts on first non-zero sample with per-voice L/R phases and rate spreads:
// Voice 0 starts at L=0.1408 (~3.44 ms at detune 59.76%), R=0.1314 (~3.21 ms), dry tap 0.45 and voice gain 1.00 with 240 Hz 2-pole HPF.
TEST (fx_classic_hyper_voice_follows_the_measured_delay_triangle)
{
    auto tapMsAt = [] (int channel, double clickSec, double dryPreSec) {
        synth::ClassicHyper ch;
        ch.prepare (kSr);
        ch.set (1.0f, 1, 0.5976f, 0.0964f, 0.0f, 0.0f);
        const int dryAt = static_cast<int> (dryPreSec * kSr);
        const int clickAt = static_cast<int> (clickSec * kSr);
        const int n = clickAt + static_cast<int> (0.020 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        // Feed a tiny constant carrier from dryPreSec if >= 0 so the stage stays active like continuous audio.
        if (dryPreSec >= 0.0)
            for (int i = dryAt; i < n; ++i) l[i] = r[i] = 1e-4f;
        (channel == 0 ? l : r)[clickAt] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
        const std::vector<float>& out = channel == 0 ? l : r;
        int peak = clickAt + static_cast<int> (0.001 * kSr);
        for (int i = peak; i < n; ++i)
            if (std::fabs (out[i]) > std::fabs (out[peak])) peak = i;
        CHECK_NEAR (out[clickAt], 0.45f, 0.05f);
        CHECK (std::fabs (out[peak]) > 0.45f && std::fabs (out[peak]) < 1.02f);
        return 1000.0 * (peak - clickAt) / kSr;
    };

    // Leading silence (0.4 s) must not advance phases before the first audio sample.
    const double silentStartL = tapMsAt (0, 0.4, -1.0);
    const double zeroStartL = tapMsAt (0, 0.0, -1.0);
    const double zeroStartR = tapMsAt (1, 0.0, -1.0);
    CHECK_NEAR (silentStartL, zeroStartL, 0.05);
    CHECK (zeroStartL > 3.2 && zeroStartL < 3.6);
    CHECK (zeroStartR > 3.0 && zeroStartR < 3.4);

    // After continuous excitation at t=0, Voice 0 advances along the triangle at 0.0964 Hz (L 0.980x, R 1.018x).
    const double t1L = tapMsAt (0, 1.15, 0.0);
    const double t2L = tapMsAt (0, 2.15, 0.0);
    CHECK (t2L > t1L + 2.0 && t2L < t1L + 2.6);
}

// The start phase of every voice triangle is stored in the source preset (field `lfo`): the voice delay starts at tri(stored + 0.5) times the detune extent.
// Keys preset, Detune 100 %, Rate 0: voice 0 starts at 14.196 ms (L) and 17.789 ms (R) in the source. The unison 1 voice is voice 0.
TEST (fx_classic_hyper_start_phases_follow_the_stored_lfo_field)
{
    auto tapMs = [] (int channel, size_t voice) {
        synth::ClassicHyper ch;
        ch.prepare (kSr);
        float left[7], right[7];
        for (int v = 0; v < 7; ++v) left[v] = right[v] = -1.0f;
        left[0] = 0.14908740f;  right[0] = 0.06028127f;
        ch.setStartPhases (left, right);
        ch.set (1.0f, static_cast<int> (voice) + 1, 1.0f, 0.0f, 0.0f, 0.0f);
        const int n = static_cast<int> (0.060 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        (channel == 0 ? l : r)[0] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
        const std::vector<float>& out = channel == 0 ? l : r;
        // one voice (unison 1): the strongest tap beyond 1 ms
        int peak = static_cast<int> (0.001 * kSr);
        for (int i = peak; i < n; ++i)
            if (std::fabs (out[i]) > std::fabs (out[peak])) peak = i;
        return 1000.0 * peak / kSr;
    };
    CHECK_NEAR (tapMs (0, 0), 14.196, 0.3);
    CHECK_NEAR (tapMs (1, 0), 17.789, 0.3);
}

// Delay law of the source voices: delay = 1 sample + 0.2 ms * (1 + detune in percent) * triangle, read on continuous white noise at Detune 15 / 40 / 100 %
// (maximum 3.2000 / 8.2000 / 20.2000 ms plus 1.0007 / 1.0010 / 1.0017 samples). Stored phase 0 starts the voice at the triangle peak (stored + 0.5 = 0.5).
TEST (fx_classic_hyper_delay_follows_one_sample_plus_two_tenth_ms_per_detune_percent)
{
    const double expectedMs[3] = { 3.2000, 8.2000, 20.2000 };
    const float detune[3] = { 0.15f, 0.40f, 1.0f };
    for (int k = 0; k < 3; ++k)
    {
        synth::ClassicHyper ch;
        ch.prepare (kSr);
        float left[7], right[7];
        for (int v = 0; v < 7; ++v) left[v] = right[v] = -1.0f;
        left[0] = 0.0f;
        ch.setStartPhases (left, right);
        ch.set (1.0f, 1, detune[k], 0.0f, 0.0f, 0.0f);
        const int n = static_cast<int> (0.060 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[0] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
        int peak = static_cast<int> (0.001 * kSr);
        for (int i = peak; i < n; ++i)
            if (std::fabs (l[i]) > std::fabs (l[peak])) peak = i;
        CHECK_NEAR (1000.0 * peak / kSr, expectedMs[k] + 1000.0 / kSr, 0.5 * 1000.0 / kSr);
    }
}

// The four voices of a source Hyper stage 3.4 s after the first audio: continuous white noise through the Zenatrope bell HyperD (unison 4, Detune 65.43 %, Rate 21.423 %), the impulse response read in an
// 80 ms window: left voices 0.99 / 6.82 / 9.81 / 12.00 ms, right 3.67 / 6.10 / 11.03 / 12.40 ms (read to about 0.03 ms, compared at 0.08 ms with the engine peak pick of one sample); the waveform residual of the fitted model is -47 dB over 6 s.
TEST (fx_classic_hyper_voices_after_continuous_excitation_match_the_source_taps)
{
    float left[7], right[7];
    for (int v = 0; v < 7; ++v) left[v] = right[v] = -1.0f;
    const float storedL[4] = { 0.976076f, 0.782089f, 0.396905f, 0.551884f };
    const float storedR[4] = { 0.201725f, 0.886141f, 0.097442f, 0.963242f };
    for (int v = 0; v < 4; ++v) { left[v] = storedL[v]; right[v] = storedR[v]; }
    const double clickSec = 3.4;
    const int clickAt = static_cast<int> (clickSec * kSr);
    const auto voiceMs = [&] (int channel, int unison) {
        const auto run = [&] (int count) {
            synth::ClassicHyper ch;
            ch.prepare (kSr);
            ch.setStartPhases (left, right);
            ch.set (1.0f, count, 0.654331f, 0.0458954f, 0.0f, 0.0f);
            const int n = clickAt + static_cast<int> (0.020 * kSr);
            std::vector<float> l (n, 1e-4f), r (n, 1e-4f);
            (channel == 0 ? l : r)[clickAt] = 1.0f;
            for (int pos = 0; pos < n; pos += 128)
                ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
            return channel == 0 ? l : r;
        };
        const auto a = run (unison);
        const auto b = run (unison - 1);
        int best = clickAt + 1;
        float peak = 0.0f;
        for (size_t i = static_cast<size_t> (clickAt + 1); i < a.size(); ++i)
            if (std::fabs (a[i] - b[i]) > peak) { peak = std::fabs (a[i] - b[i]); best = static_cast<int> (i); }
        return 1000.0 * (best - clickAt) / kSr;
    };
    double gotL[4], gotR[4];
    for (int v = 0; v < 4; ++v) { gotL[v] = voiceMs (0, v + 1); gotR[v] = voiceMs (1, v + 1); }
    std::sort (gotL, gotL + 4);
    std::sort (gotR, gotR + 4);
    const double wantL[4] = { 0.99, 6.82, 9.81, 12.00 };
    const double wantR[4] = { 3.67, 6.10, 11.03, 12.40 };
    for (int v = 0; v < 4; ++v)
    {
        CHECK_NEAR (gotL[v], wantL[v], 0.08);
        CHECK_NEAR (gotR[v], wantR[v], 0.08);
    }
}

// Per-voice start phases and rate multipliers measured across unison 1..7 on continuous noise,
// plus hyperdim.classic_rate allowing rates below 0.05 Hz while keeping native HyperDimension bit-identical.
TEST (fx_classic_hyper_unison_phases_and_classic_rate)
{
    using namespace synthyboy::synth;
    const auto tapAt = [] (int channel, int unisonCount, float rateHz, double clickSec) {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value) {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("hyperdim.on", 1.0f);
        setKey ("hyperdim.classic_mode", 1.0f);
        setKey ("hyperdim.unison", static_cast<float> (unisonCount));
        setKey ("hyperdim.detune", 60.0f);
        setKey ("hyperdim.rate", std::max (0.05f, rateHz));
        setKey ("hyperdim.classic_rate", rateHz < 0.05f ? rateHz : -1.0f);
        setKey ("hyperdim.mix", 100.0f);
        setKey ("hyperdim.dim_mix", 0.0f);
        auto module = makeFxModule (9); // HyperModule
        module->prepare (kSr);
        FxFrame f;
        f.sampleRate = kSr;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        const int clickAt = static_cast<int> (clickSec * kSr);
        const int n = clickAt + static_cast<int> (0.015 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (int i = 0; i < clickAt; ++i) l[i] = r[i] = 1e-4f;   // a constant carrier keeps the stage active
        (channel == 0 ? l : r)[clickAt] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            module->process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 0, 128);
        const std::vector<float>& out = channel == 0 ? l : r;
        // Return the newest voice tap peak in [loMs, hiMs] by isolating the added voice vs (unisonCount - 1).
        return out;
    };
    const auto addedTapMs = [&] (int channel, int unisonCount, float rateHz, double clickSec) {
        const auto a = tapAt (channel, unisonCount, rateHz, clickSec);
        const auto b = tapAt (channel, unisonCount - 1, rateHz, clickSec);
        const int clickAt = static_cast<int> (clickSec * kSr);
        int best = clickAt + 1;
        float peak = 0.0f;
        for (size_t i = static_cast<size_t> (clickAt + 1); i < a.size(); ++i)
        {
            const float diff = std::fabs (a[i] - b[i]);
            if (diff > peak) { peak = diff; best = static_cast<int> (i); }
        }
        CHECK (peak > 0.3f);
        return 1000.0 * (best - clickAt) / kSr;
    };
    // Measured at detune 60 % (max 12.24 ms), t=0: v1 R starts at 5.21 ms (ascending), v3 R at 2.84 ms (descending), v5 L at 9.17 ms, v6 L at 4.29 ms.
    const double v1R0 = addedTapMs (1, 2, 0.0225f, 0.0);
    const double v1R2 = addedTapMs (1, 2, 0.0225f, 2.0);
    CHECK_NEAR (v1R0, 5.21, 0.12);
    CHECK_NEAR (v1R2 - v1R0, +1.03, 0.12); // classic_rate = 0.0225 Hz (if clamped to 0.05 Hz this would be +2.29 ms)
    CHECK_NEAR (addedTapMs (1, 4, 0.0225f, 0.0), 2.84, 0.12);
    CHECK_NEAR (addedTapMs (0, 6, 0.0225f, 0.0), 9.17, 0.12);
    CHECK_NEAR (addedTapMs (0, 7, 0.0225f, 0.0), 4.29, 0.12);

    // Native HyperDimension (classic_mode = 0) ignores classic_rate and stays bit-identical across runs.
    auto runNative = [] (float classicRate) {
        ParamValues values = ParamValues::defaults();
        values.plain[findParamIndex (hashKey ("hyperdim.on"))] = 1.0f;
        values.plain[findParamIndex (hashKey ("hyperdim.classic_mode"))] = 0.0f;
        values.plain[findParamIndex (hashKey ("hyperdim.classic_rate"))] = classicRate;
        values.plain[findParamIndex (hashKey ("hyperdim.mix"))] = 60.0f;
        auto m = makeFxModule (9);
        m->prepare (kSr);
        FxFrame f;
        f.sampleRate = kSr;
        f.noSmoothing = true;
        m->update (f, values.plain, nullptr);
        std::vector<float> l (1024, 0.0f), r (1024, 0.0f);
        for (int i = 0; i < 1024; ++i) l[i] = r[i] = 0.25f * std::sin (2.0f * kPif * 220.0f * i / static_cast<float> (kSr));
        m->process (l.data(), r.data(), 1024, 0, 1024);
        return l;
    };
    const auto natA = runNative (-1.0f);
    const auto natB = runNative (0.0225f);
    for (size_t i = 0; i < natA.size(); ++i)
        CHECK_EQ (natA[i], natB[i]);
}

TEST (fx_classic_flanger_r_offset_and_delay_sweep)
{
    auto runDc = [] (float mix, float feedback, float depth, float phaseOff, double& outGainL, double& outGainR) {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.classicMode = true;
        p.mix = mix;
        p.feedback = feedback;
        p.rate = 0.07f;
        p.depth = depth;
        p.phaseOffset = phaseOff;
        fl.set (p);
        const int n = static_cast<int> (kSr * 0.25);
        std::vector<float> l (n, 1.0f), r (n, 1.0f);
        for (int pos = 0; pos < n; pos += 128)
            fl.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        outGainL = l.back();
        outGainR = r.back();
    };

    // Unipolar feedback clamps negative feedback to zero; SB_MIX_TABLES[7] mix=0.5 gives ~1.26x DC gain at feedback=0.
    double gL0 = 0.0, gR0 = 0.0, gLNeg = 0.0, gRNeg = 0.0, gL50 = 0.0, gR50 = 0.0;
    runDc (1.0f, 0.0f, 0.0f, 0.0f, gL0, gR0);
    runDc (1.0f, -0.5f, 0.0f, 0.0f, gLNeg, gRNeg);
    CHECK_NEAR (gL0, 1.25, 1e-3);
    CHECK_NEAR (gLNeg, gL0, 1e-6);
    CHECK_NEAR (gRNeg, gR0, 1e-6);

    runDc (0.5f, 0.0f, 0.0f, 0.0f, gL50, gR50);
    CHECK_NEAR (gL50, 0.7589 + 1.25 * 0.2929, 2e-3);

    // Phase offset shifts only R ahead of L; L remains bit-identical regardless of phaseOffset.
    auto runSweep = [] (float phaseOff, std::vector<float>& outL, std::vector<float>& outR) {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.classicMode = true;
        p.mix = 1.0f;
        p.feedback = 0.5f;
        p.rate = 0.0707f;
        p.depth = 0.6617f;
        p.phaseOffset = phaseOff;
        fl.set (p);
        const int n = static_cast<int> (kSr * 0.2);
        outL.resize (n);
        outR.resize (n);
        for (int i = 0; i < n; ++i)
            outL[i] = outR[i] = 0.3f * std::sin (2.0f * synth::kPif * 650.0f * i / static_cast<float> (kSr));
        for (int pos = 0; pos < n; pos += 128)
            fl.process (outL.data() + pos, outR.data() + pos, std::min (128, n - pos));
    };
    std::vector<float> l0, r0, lOff, rOff;
    runSweep (0.0f, l0, r0);
    runSweep (0.24f, lOff, rOff);
    double maxDiffL = 0.0, maxDiffR = 0.0;
    for (size_t i = 0; i < l0.size(); ++i)
    {
        maxDiffL = std::max (maxDiffL, static_cast<double> (std::fabs (l0[i] - lOff[i])));
        maxDiffR = std::max (maxDiffR, static_cast<double> (std::fabs (r0[i] - rOff[i])));
    }
    CHECK_NEAR (maxDiffL, 0.0, 1e-6);
    CHECK (maxDiffR > 0.02);
}

TEST (fx_classic_flanger_triangle_linear_depth_and_start_phase)
{
    auto tapMs = [] (float depth, float classicPhase) {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.classicMode = true;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.rate = 0.0f;
        p.depth = depth;
        p.phaseOffset = 0.5f;
        fl.set (p);
        fl.setPhase (classicPhase);
        std::vector<float> l (512, 0.0f), r (512, 0.0f);
        l[0] = r[0] = 1.0f;
        fl.process (l.data(), r.data(), 512);
        int peakIdx = 1;
        for (int i = 2; i < 512; ++i)
            if (l[i] > l[peakIdx]) peakIdx = i;
        return static_cast<double> (peakIdx) * 1000.0 / kSr;
    };

    // Triangle peak (phase=0.5) follows linear depth 0.14 + 3.50 * depth ms (48 kHz -> nearest sample).
    CHECK_NEAR (tapMs (0.0f, 0.5f), 0.14, 0.03);
    CHECK_NEAR (tapMs (0.5f, 0.5f), 1.89, 0.03);
    CHECK_NEAR (tapMs (1.0f, 0.5f), 3.64, 0.03);

    // Leading silence must not advance classic LFO phase before the first non-zero sample.
    synth::Flanger flA, flB;
    flA.prepare (kSr);
    flB.prepare (kSr);
    synth::Flanger::Params p;
    p.classicMode = true;
    p.mix = 1.0f;
    p.feedback = 0.5921f;
    p.rate = 0.5f;
    p.depth = 0.5307f;
    p.phaseOffset = 0.5f;
    flA.set (p);
    flB.set (p);
    flA.setPhase (0.709737f);
    flB.setPhase (0.709737f);

    const int silence = 4800;
    const int n = 1024;
    std::vector<float> lZero (silence, 0.0f), rZero (silence, 0.0f);
    flB.process (lZero.data(), rZero.data(), silence);

    std::vector<float> lA (n), rA (n), lB (n), rB (n);
    for (int i = 0; i < n; ++i)
        lA[i] = rA[i] = lB[i] = rB[i] = 0.25f * std::sin (2.0f * synth::kPif * 261.6f * i / static_cast<float> (kSr));
    flA.process (lA.data(), rA.data(), n);
    flB.process (lB.data(), rB.data(), n);
    double maxDiff = 0.0;
    for (int i = 0; i < n; ++i)
        maxDiff = std::max (maxDiff, static_cast<double> (std::max (std::fabs (lA[i] - lB[i]), std::fabs (rA[i] - rB[i]))));
    CHECK_NEAR (maxDiff, 0.0, 1e-6);

    // Native mode (classicMode=false, classicPhase=-1) stays unaffected and sample-identical across runs.
    synth::Flanger nat1, nat2;
    nat1.prepare (kSr);
    nat2.prepare (kSr);
    synth::Flanger::Params np;
    np.classicMode = false;
    np.mix = 0.5f;
    np.feedback = 0.4f;
    np.rate = 0.5f;
    np.depth = 0.6f;
    np.centerHz = 500.0f;
    nat1.set (np);
    nat2.set (np);
    std::vector<float> nl1 (n, 0.2f), nr1 (n, 0.2f), nl2 (n, 0.2f), nr2 (n, 0.2f);
    nat1.process (nl1.data(), nr1.data(), n);
    nat2.process (nl2.data(), nr2.data(), n);
    for (int i = 0; i < n; ++i)
        CHECK_EQ (nl1[i], nl2[i]);
}

// Imported Allpasses FX filter (fxfilter.classic_mix = 1): a pure delay that follows the Freq knob with a second order low cut behind it, not a dispersive allpass chain
// (source impulse response of the Lead R0-4 filter at Wet 100 %, one tap of +0.946 at 373 samples for 141 Hz, -3.5 dB at 159 Hz, -0.5 dB at 400 Hz).
TEST (fx_imported_allpasses_is_a_delay_with_a_low_cut)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::Allpasses))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    const auto render = [&] (bool classicMix, float cutoffHz, const std::vector<float>& input)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", cutoffHz);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        std::vector<float> l = input, r = input;
        module->process (l.data(), r.data(), static_cast<int> (l.size()), 0, static_cast<int> (l.size()));
        CHECK_EQ (l[100], r[100]);
        return l;
    };
    // the delay: 373 samples at 141.061 Hz, 129 at 403.5 Hz, 3022 at 17.83 Hz, one tap (the second order low cut leaves 0.985 of it)
    const auto tapOf = [&] (float hz, int frames)
    {
        std::vector<float> impulse (static_cast<size_t> (frames), 0.0f);
        impulse[0] = 1.0f;
        const auto out = render (true, hz, impulse);
        int best = 0;
        for (int i = 1; i < frames; ++i)
            if (std::fabs (out[static_cast<size_t> (i)]) > std::fabs (out[static_cast<size_t> (best)]))
                best = i;
        return std::make_pair (best, out[static_cast<size_t> (best)]);
    };
    const auto t141 = tapOf (141.061f, 1024);
    CHECK_EQ (t141.first, 373);
    CHECK_NEAR (t141.second, 0.985f, 0.02f); // the source tap is +0.946 with a second tap of -0.021 half a millisecond later, which are not modelled
    CHECK_EQ (tapOf (403.497f, 1024).first, 129);
    CHECK_EQ (tapOf (17.832f, 4096).first, 3022);
    // the low cut: sine RMS relative to the input, -7.7 dB at 100 Hz, -3.5 at 159, -0.5 at 400, flat at 2 kHz
    const auto gainDb = [&] (float freqHz)
    {
        constexpr int frames = 16384;
        std::vector<float> in (frames);
        for (int i = 0; i < frames; ++i)
            in[static_cast<size_t> (i)] = 0.45f * std::sin (2.0f * 3.14159265f * freqHz * static_cast<float> (i) / 48000.0f);
        const auto out = render (true, 9130.0f, in);
        double a = 0.0, b = 0.0;
        for (int i = 8192; i < frames; ++i)
        {
            a += static_cast<double> (in[static_cast<size_t> (i)]) * in[static_cast<size_t> (i)];
            b += static_cast<double> (out[static_cast<size_t> (i)]) * out[static_cast<size_t> (i)];
        }
        return 10.0 * std::log10 (b / a);
    };
    CHECK_NEAR (gainDb (100.0f), -7.7, 1.0);
    CHECK_NEAR (gainDb (159.0f), -3.5, 0.6);
    CHECK_NEAR (gainDb (400.0f), -0.5, 0.4);
    CHECK_NEAR (gainDb (2000.0f), 0.0, 0.3);
    // the native path keeps its own dispersive chain: its impulse response is not one tap at the delay
    std::vector<float> impulse (1024, 0.0f);
    impulse[0] = 1.0f;
    const auto native = render (false, 141.061f, impulse);
    CHECK (std::fabs (native[373]) < 0.5f);
}

// Imported Ring Mod FX filter (fxfilter.classic_mix = 1): the carrier amplitude grows with the accumulated carrier phase, G y / sqrt (1 + y^2), y = 0.02663 exp (phase / 20), stands still while the
// input is silent, and the drive scales it with 0.345 d - 0.00145 d^2 dB (d in percent). Reference values: the source carrier peaks after a note at the knob 0 (8.176 Hz), 0.100 at 0.506 s,
// 0.385 at 1.056 s, 0.794 at 1.486 s, 1.004 at 1.974 s, 1.030 settled; the drive peaks of a settled carrier 1.082 / 1.534 / 4.80 times the unity peak at 2 / 11.4 / 50 percent.
TEST (fx_imported_ring_mod_carrier_grows_with_its_phase_and_rests_on_silence)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::RingMod))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    constexpr int seconds = 6;
    const auto render = [&] (float driveDb, const std::vector<float>& input)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", 1.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 8.17579937f);
        setKey ("fxfilter.drive", driveDb);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> left (input), right (input);
        for (int pos = 0; pos < static_cast<int> (input.size()); pos += kControlPeriod)
        {
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        return left;
    };
    // the carrier peak over [from, from + 0.125 s): the gain of the output against the input of a 261.6 Hz sine over 8 ms windows (the carrier period is 122 ms, so one half period lies inside)
    const auto peak = [&] (const std::vector<float>& in, const std::vector<float>& out, double from)
    {
        double best = 0.0;
        const int win = sr / 125;
        for (int i = static_cast<int> (from * sr); i < static_cast<int> ((from + 0.125) * sr) && i + win < static_cast<int> (in.size()); i += win / 2)
        {
            double xy = 0.0, xx = 0.0;
            for (int k = 0; k < win; ++k)
            {
                xy += static_cast<double> (in[i + k]) * out[i + k];
                xx += static_cast<double> (in[i + k]) * in[i + k];
            }
            best = std::max (best, std::fabs (xy / xx));
        }
        return best;
    };
    std::vector<float> input (sr * seconds);
    for (size_t i = 0; i < input.size(); ++i)
        input[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
    const auto out = render (0.0f, input);
    CHECK_NEAR (peak (input, out, 0.45), 0.100, 0.03);
    CHECK_NEAR (peak (input, out, 1.0), 0.385, 0.05);
    CHECK_NEAR (peak (input, out, 1.43), 0.794, 0.05);
    CHECK_NEAR (peak (input, out, 1.92), 1.004, 0.04);
    CHECK_NEAR (peak (input, out, 4.5), 1.030, 0.02);
    // the drive: percent = 5 x dB
    CHECK_NEAR (peak (input, render (0.4f, input), 4.5), 1.030 * 1.082, 0.03);
    CHECK_NEAR (peak (input, render (2.28f, input), 4.5), 1.030 * 1.534, 0.04);
    CHECK_NEAR (peak (input, render (10.0f, input), 4.5), 1.030 * 4.80, 0.15);
    // silence stops the carrier: 0.6 s of tone, 1.5 s of rest, 0.6 s of tone continues the growth (the source after a gap of 0.55 .. 1.5 s is at the amplitude of its summed active time)
    std::vector<float> gapped (sr * seconds, 0.0f);
    for (size_t i = 0; i < gapped.size(); ++i)
    {
        const double t = static_cast<double> (i) / sr;
        if (t < 0.6 || (t >= 2.1 && t < 2.7))
            gapped[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
    }
    const auto gappedOut = render (0.0f, gapped);
    const auto continuous = render (0.0f, input);
    CHECK_NEAR (peak (gapped, gappedOut, 2.1 + 0.4), peak (input, continuous, 0.6 + 0.4), 0.06);
}

// The imported Ring Mod carrier is one sine at the Freq knob for both channels: Pan does not move it (the source carrier of the Whistleblower FX filter, Pan +1.8 percent, runs at 8.1717 Hz over 56
// crossings against the knob 8.1758 Hz of the Pan 0 probe; the Pan law of the other filter models would have put it at 8.074 Hz, 1.2 percent slow, and the stage at 2.09 / 1.72 dB instead of 0.76 / 0.20).
TEST (fx_imported_ring_mod_carrier_ignores_pan)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::RingMod))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    const auto render = [&] (float pan, bool classic)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classic ? 1.0f : 0.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 8.17579937f);
        setKey ("fxfilter.pan", pan);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> left (sr * 3), right (sr * 3);
        for (size_t i = 0; i < left.size(); ++i)
            left[i] = right[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
        for (size_t pos = 0; pos < left.size(); pos += kControlPeriod)
        {
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        return left;
    };
    const auto centre = render (0.0f, true);
    const auto panned = render (1.8f, true);
    double worst = 0.0;
    for (size_t i = 0; i < centre.size(); ++i)
        worst = std::max (worst, static_cast<double> (std::fabs (centre[i] - panned[i])));
    CHECK (worst < 1e-6);
}
