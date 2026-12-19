// SynthyBoy - engine tests, effects, tone.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "test_fx_common.h"

// ------------------------------------------------------------------------------------------------------------------------------------
TEST (tape_saturation_matches_measured_linear_knee_and_fold)
{
    // Reference samples from the dry/wet eight-note capture.
    for (bool fast : { false, true })
    {
        synth::Distortion fx;
        fx.fast = fast;
        fx.prepare (kSr);
        synth::Distortion::Params p;
        p.type = synth::Distortion::kTape;
        p.driveDb = 0.6f * 18.2749f - 30.0f;
        fx.set (p);
        float l[] = { 0.1f, 0.65f, 1.3f, 2.402f, 3.803f }, r[] = { -0.1f, -0.65f, -1.3f, -2.402f, -3.803f };
        const float wet[] = { 0.07745f, 0.50295f, 0.78850f, 0.65851f, -0.26602f };
        fx.process (l, r, 5);
        for (int i = 0; i < 5; ++i)
        {
            CHECK_NEAR (l[i], wet[i], 0.005);
            CHECK_NEAR (r[i], -wet[i], 0.005);
        }
        // Halfway Mix gives 0.75 dry and 0.5 wet, even when Drive is at zero.
        p.mix = 0.5f;
        p.driveDb = -30.0f;
        fx.set (p);
        float left = 2.0f, right = -0.5f;
        fx.process (&left, &right, 1);
        CHECK_NEAR (left, 2.0, 1.0e-5);
        CHECK_NEAR (right, -0.5, 1.0e-5);
    }
}

namespace
{
/** The cosine coefficients of the harmonics 1 and 3 of the steady output of the distortion for a sine of the given peak at 120 Hz (the measured rows are for a sine at 110 Hz: a memoryless law and a
    limiter that follows the peak give the same). */
void curveHarmonics (int curve, float drive, float peak, bool fast, double& c1, double& c3, bool os2 = false)
{
    synth::Distortion fx;
    fx.fast = fast;
    fx.prepare (kSr);
    synth::Distortion::Params p;
    p.curve = curve;
    p.os2 = os2;
    p.driveDb = drive * 60.0f - 30.0f;
    fx.set (p);
    const int period = static_cast<int> (kSr / 120.0), blocks = 40;
    std::vector<float> l (static_cast<size_t> (period * blocks)), r;
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = peak * std::cos (6.283185307179586f * static_cast<float> (i % static_cast<size_t> (period)) / static_cast<float> (period));
    r = l;
    for (size_t b = 0; b < l.size(); b += 32)
        fx.process (l.data() + b, r.data() + b, 32, static_cast<int> (b % 64), 64);
    c1 = c3 = 0.0;
    const size_t from = l.size() - static_cast<size_t> (8 * period);
    for (size_t i = from; i < l.size(); ++i)
    {
        const double th = 6.283185307179586 * static_cast<double> ((i - from) % static_cast<size_t> (period)) / period;
        c1 += 2.0 * l[i] * std::cos (th) / (8.0 * period);
        c3 += 2.0 * l[i] * std::cos (3.0 * th) / (8.0 * period);
    }
}
} // namespace

TEST (distortion_overdrive_and_soft_saturation_follow_the_measured_sine_harmonics)
{
    // Overdrive and Soft Saturation of the source at Wet 100: harmonics 1 and 3 of a steady sine at constant peak levels (rows of the 17 level captures, fits in fx_classic_curve.h)
    struct Row { int curve; float drive, peak; double c1, c3; };
    const Row rows[] = {
        { 1, 0.50f, 0.1585f, 0.5513, 0.0 }, { 1, 0.50f, 0.5012f, 1.6556, -0.0690 }, { 1, 0.50f, 0.6310f, 1.7850, -0.2331 }, { 1, 0.50f, 1.4125f, 1.8153, -0.2883 },
        { 1, 1.00f, 1.4125f, 1.9105, -0.5037 },
        { 2, 0.0978f, 0.50f, 0.2882, 0.0 }, { 2, 0.125f, 0.50f, 0.31245, 0.0 },
        { 3, 0.50f, 1.0000f, 1.2160, -0.2826 }, { 2, 0.50f, 0.5012f, 1.1274, -0.0615 }, { 2, 0.50f, 1.0000f, 1.4184, -0.3108 }, { 2, 0.50f, 1.4125f, 1.4554, -0.3989 },
    };
    for (bool fast : { false, true })
        for (const Row& row : rows)
        {
            double c1, c3;
            curveHarmonics (row.curve, row.drive, row.peak, fast, c1, c3);
            CHECK_NEAR (c1, row.c1, 0.035);
            CHECK_NEAR (c3, row.c3, 0.04);
        }
}

TEST (imported_soft_saturation_matches_the_measured_impulse_on_both_tiers)
{
    // Full wet, zero Drive, input below the knee. Coefficients from deconvolving the source step.
    const float measured[] = { 0.00081642f, 0.02269774f, 0.17154407f, 0.36560871f, 0.01342325f,
                               -0.16670675f, 0.16509566f, -0.12090472f, 0.07754010f };
    for (bool os2 : { false, true })
    {
        synth::Distortion fx;
        fx.prepare (48000);
        synth::Distortion::Params p;
        p.classicMix = true;
        p.curve = synth::kClassicSoftSaturation;
        p.driveDb = -30.0f;
        p.os2 = os2;
        fx.set (p);
        CHECK_EQ (fx.latencySamples(), 7);
        float l[24] {}, r[24] {};
        l[0] = 0.1f;
        fx.process (l, r, 24);
        for (size_t j = 0; j < sizeof (measured) / sizeof (measured[0]); ++j)
            CHECK_NEAR (l[j + 4] * 10.0f, measured[j], 0.00001f);
        for (float v : r) CHECK_EQ (v, 0.0f);
    }
}

TEST (fx_eq_svf_law_vectors_e1_e7)
{
    const KV on = { { "eq.on", 1 } };
    auto with = [&] (KV more) { KV k = on; for (auto& m : more) k.push_back (m); return k; };
    expectGains (fxGain (with ({ { "eq.mid.mode", 0 }, { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 12 } }), kEqFreqs), { 0.4, 1.0, 3.4, 7.9, 12.0, 7.9, 3.3, 1.0, 0.3 }, kEqTolDb, "E1");
    expectGains (fxGain (with ({ { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 12 }, { "eq.mid.resonance", 100 } }), kEqFreqs), { 0.0, 0.0, 0.0, 0.1, 10.8, 0.1, 0.0, 0.0, 0.0 }, 1.5, "E2");
    expectGains (fxGain (with ({ { "eq.low.mode", 0 }, { "eq.low.cutoff", 250 }, { "eq.low.gain", 12 } }), kEqFreqs), { 12.2, 12.4, 10.5, 1.4, -0.4, -0.2, 0.0, 0.0, 0.0 }, kEqTolDb, "E3");
    expectGains (fxGain (with ({ { "eq.high.mode", 0 }, { "eq.high.cutoff", 4000 }, { "eq.high.gain", -12 } }), kEqFreqs), { 0.0, 0.0, 0.0, 0.0, 0.2, 0.4, -1.4, -10.8, -12.4 }, kEqTolDb, "E4");
    expectGains (fxGain (with ({ { "eq.low.mode", 1 }, { "eq.low.cutoff", 250 } }), kEqFreqs), { -20.3, -11.7, -0.7, 0.7, 0.2, 0.1, 0.0, 0.0, 0.0 }, kEqTolDb, "E5");
    expectGains (fxGain (with ({ { "eq.high.mode", 1 }, { "eq.high.cutoff", 4000 } }), kEqFreqs), { 0.0, 0.0, 0.0, 0.1, 0.2, 0.7, -0.7, -11.7, -25.5 }, kEqTolDb, "E6");
    expectGains (fxGain (with ({ { "eq.mid.mode", 1 }, { "eq.mid.cutoff", 1000 } }), kEqFreqs), { 0.0, -0.1, -0.4, -1.9, -28.3, -1.8, -0.3, -0.1, 0.0 }, kEqTolDb, "E7");
}

TEST (fx_eq_extra_law_and_second_band)
{
    const KV on = { { "eq.on", 1 }, { "eq.law", 1 } };
    auto with = [&] (KV more) { KV k = on; for (auto& m : more) k.push_back (m); return k; };
    expectGains (fxGain (with ({ { "eq.mid.mode", 0 }, { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 12 } }), kEqFreqs), { 1.1, 2.5, 6.3, 10.1, 11.9, 10.1, 6.2, 2.6, 0.7 }, kEqTolDb, "E8");
    // the second peak band: two peaks add in dB
    const auto two = fxGain ({ { "eq.on", 1 }, { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 6 }, { "eq.mid2.mode", 1 }, { "eq.mid2.cutoff", 1000 }, { "eq.mid2.gain", 6 } }, kEqFreqs);
    CHECK (std::fabs (two[4] - 12.0) < 1.0); // spec 6: +-1 dB
    const auto none = fxGain ({ { "eq.on", 1 }, { "eq.mid2.mode", 0 }, { "eq.mid2.gain", 12 } }, kEqFreqs);
    for (double g : none)
        {
            if (verbose())
                std::printf ("    mid2 off: %.4f dB\n", g);
            CHECK (std::fabs (g) < 1.0e-6); // a band switched off leaves the signal as it was (measured 0.0000 dB)
        }
}

TEST (fx_compressor_static_laws_c1_c2)
{
    for (float level : { 100.0f, 60.0f, 30.0f, 10.0f })
    {
        const double in = sinePeakDb ({}, level);
        for (float rho : { 0.0f, 50.0f, 100.0f })
        {
            const double out = sinePeakDb (compSingle (-20, rho, -120, 0), level);
            const double want = in > -20 ? in + rho * 0.01 * (-20 - in) : in;
            if (verbose())
                std::printf ("    upper level %g rho %g: in %.1f out %.1f want %.1f\n", level, rho, in, out, want);
            CHECK (std::fabs (out - want) <= 0.2); // measured at most 0.1 dB off the static law (m-142); twice that
        }
        // upward: lower threshold -8 dB (the sines of this test reach -20 dB); ratio 50 % lifts, -50 % expands
        for (float rho : { 50.0f, 100.0f, -50.0f })
        {
            const double out = sinePeakDb (compSingle (12, 0, -8, rho), level);
            const double want = in < -8 ? in + rho * 0.01 * (-8 - in) : in;
            if (verbose())
                std::printf ("    lower level %g rho %g: in %.1f out %.1f want %.1f\n", level, rho, in, out, want);
            CHECK (std::fabs (out - want) <= 0.2); // measured at most 0.1 dB off the static law (m-142); twice that
        }
    }
}

// The three-band peak mode passes the dry path through the same LR4 crossover (the band sum) at every Mix 0..100 %:
// sine amplitude stays flat across both crossovers (128.3 and 2500 Hz) and matches Mix 100 % within 0.05 dB.
TEST (fx_compressor_multiband_peak_dry_passes_through_crossover)
{
    const auto multiband = [] (float mix)
    {
        KV k = { { "compressor.on", 1 }, { "compressor.bands", 0 }, { "compressor.limit", 2 }, { "compressor.attack", 0 },
                 { "compressor.release", 50 }, { "compressor.crossover_low", 128.3f }, { "compressor.crossover_high", 2500.0f },
                 { "compressor.mix", mix } };
        for (const char* band : { "low", "mid", "high" })
        {
            k.push_back ({ std::string ("compressor.") + band + ".upper_threshold", 12 });
            k.push_back ({ std::string ("compressor.") + band + ".upper_ratio", 0 });
            k.push_back ({ std::string ("compressor.") + band + ".lower_ratio", 0 });
            k.push_back ({ std::string ("compressor.") + band + ".gain", 0 });
        }
        return k;
    };
    for (const int note : { 48, 69, 99 }) // 130.8 Hz (near 128.3 Hz), 440 Hz, 2489 Hz (near 2500 Hz)
    {
        const double full = sinePeakDb (multiband (100), 100, note);
        for (const float mix : { 0.0f, 25.0f, 50.0f, 75.0f })
        {
            const double blend = sinePeakDb (multiband (mix), 100, note);
            CHECK_NEAR (blend, full, 0.05);
        }
    }
}

// A fresh imported multiband wet path starts on the first input in either channel.
TEST (fx_compressor_peak_wet_start_survives_silence_and_block_boundaries)
{
    synth::Compressor c;
    c.prepare (48000);
    synth::Compressor::Params p;
    p.mode = 2;
    p.bands = 0;
    for (auto& band : p.band)
        band.upperRatio = 0.0f;

    auto render = [&] (float mix, int lead, int block)
    {
        p.mix = mix;
        c.set (p);
        c.reset();
        std::vector<float> left (lead + 4096), right (left.size());
        for (int i = lead; i < static_cast<int> (right.size()); ++i)
            right[i] = (i - lead) % 2 == 0 ? 0.25f : -0.25f;
        for (int i = 0; i < static_cast<int> (right.size()); i += block)
            c.process (left.data() + i, right.data() + i, std::min (block, static_cast<int> (right.size()) - i));
        return std::vector<float> (right.begin() + lead, right.end());
    };
    const auto wet = render (1.0f, 0, 4096);
    CHECK (wet == render (1.0f, 257, 31));
    const auto dry = render (0.0f, 0, 4096);
    CHECK_NEAR (wet.front() / dry.front(), 0.01, 0.002);
    CHECK_NEAR (wet[100] / dry[100], 0.63, 0.02);
    CHECK_NEAR (wet.back() / dry.back(), 1.00056, 0.00015);
}

TEST (fx_compressor_extra_mode_and_limiter)
{
    // classic wavetable synth mode: a hard knee at the threshold, the slope above it is 1 - rho
    const double in = sinePeakDb ({}, 100);
    const double s = sinePeakDb ([&] { auto k = compSingle (-20, 75, -120, 0); k.push_back ({ "compressor.limit", 2 }); return k; }(), 100);
    if (verbose())
        std::printf ("    classic: in %.1f out %.1f want %.1f\n", in, s, in + 0.75 * (-20 - in));
    CHECK (std::fabs (s - (in + 0.75 * (-20 - in))) <= 0.2); // measured 0.0 dB off (m-142); the bound of the other static laws
    // the limiter: the ceiling holds, the latency is the look-ahead
    double onsetPlain = 0, onsetLimit = 0;
    sinePeakDb ({}, 100, 69, &onsetPlain);
    const double lim = sinePeakDb ([&] { auto k = compSingle (-12, 0, -120, 0); k.push_back ({ "compressor.limit", 1 }); return k; }(), 100, 69, &onsetLimit);
    if (verbose())
        std::printf ("    limiter peak %.3f dB (ceiling -12)\n", lim);
    CHECK (lim < -12.0 + 0.05); // spec 6: the ceiling is the upper threshold; measured -12.000 dB (m-142)
    CHECK (lim > -12.0 - 0.05); // a sine above the threshold is brought to the ceiling, not below it
    auto e = make();
    set (*e, "compressor.on", 1);
    set (*e, "compressor.limit", 1);
    sbtest::render (*e, {}, 512, 256);
    CHECK_EQ (e->latencySamples(), static_cast<int> (std::lround (0.0015 * kSr)));
    set (*e, "compressor.limit_latency_comp", 0);
    sbtest::render (*e, {}, 512, 256);
    CHECK_EQ (e->latencySamples(), 0);
}

// Imported classic limiter (`compressor.classic_limit = 1`): hard-clips post-makeup output at +-3.3244 (+10.434 dBFS pre-master,
// corresponding to +-2.3425 = +7.394 dBFS post -3.04 dB master) before a 12 Hz 1-pole output high-pass filter, while keeping
// output linear below the ceiling and leaving native `compressor.limit = 1` bit-identical.
TEST (fx_compressor_classic_limiter_output_clip_and_highpass)
{
    auto runComp = [] (float threshDb, float gainDb, bool classicFlag)
    {
        synth::Compressor c;
        c.prepare (kSr);
        synth::Compressor::Params p;
        p.mix = 1.0f;
        // Match the native detector window at this rate to isolate the post-makeup stage.
        p.attack = std::log10 (103.0f / 0.1f) / 4.0f;
        p.release = 0.7235f;
        p.bands = 3;
        p.mode = 1;
        p.classicLimit = classicFlag;
        p.band[1].upperDb = threshDb;
        p.band[1].gainDb = gainDb;
        c.set (p);
        const int n = static_cast<int> (kSr);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i)
            l[i] = r[i] = 0.45f * (2.0f * std::fmod (130.81f * static_cast<float> (i) / static_cast<float> (kSr), 1.0f) - 1.0f);
        for (int pos = 0; pos < n; pos += 128)
            c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        double pk = 0.0, sq = 0.0;
        const int n0 = n / 4;
        for (int i = n0; i < n; ++i)
        {
            const double v = static_cast<double> (l[i]);
            pk = std::max (pk, std::fabs (v));
            sq += v * v;
        }
        return std::pair<double, double> { pk, std::sqrt (sq / static_cast<double> (n - n0)) };
    };

    // Below the ceiling (Thresh -31.22 dB -> ceilAmp 0.02748, +36.1236 dB = 64x -> peak ~1.41 < 3.3244): classic keeps full gain.
    const auto [natLowPk, natLowRms] = runComp (-31.22f, 36.1236f, false);
    const auto [clsLowPk, clsLowRms] = runComp (-31.22f, 36.1236f, true);
    if (verbose())
        std::printf ("    low nat=(%.3f,%.3f) cls=(%.3f,%.3f)\n", natLowPk, natLowRms, clsLowPk, clsLowRms);
    CHECK (natLowPk > 1.2 && natLowPk < 2.1);
    CHECK_NEAR (20.0 * std::log10 (clsLowRms / natLowRms), 0.0, 0.25);

    // Above the ceiling (Thresh -7.34 dB -> ceilAmp 0.4295, +25.98 / +36.12 dB makeup): native scales to ~6.88 / ~22.13,
    // while classic flattens around +-3.3244 (+10.434 dBFS pre-master, ~3.77..3.80 peak with HPF droop).
    const auto [nat10Pk, nat10Rms] = runComp (-7.34f, 25.9771f, false);
    const auto [cls10Pk, cls10Rms] = runComp (-7.34f, 25.9771f, true);
    const auto [nat31Pk, nat31Rms] = runComp (-7.34f, 36.1236f, false);
    const auto [cls31Pk, cls31Rms] = runComp (-7.34f, 36.1236f, true);
    if (verbose())
        std::printf ("    nat10=(%.2f,%.2f) cls10=(%.2f,%.2f) nat31=(%.2f,%.2f) cls31=(%.2f,%.2f)\n",
                     nat10Pk, nat10Rms, cls10Pk, cls10Rms, nat31Pk, nat31Rms, cls31Pk, cls31Rms);
    CHECK (nat10Pk > 6.0);
    CHECK (nat31Pk > 20.0);
    CHECK (cls10Pk > 3.2 && cls10Pk < 4.1);
    CHECK (cls31Pk > 3.2 && cls31Pk < 4.1);
    CHECK (20.0 * std::log10 (nat31Rms / cls31Rms) > 10.0);
    (void) cls10Rms;

    // Native SynthEngine output with compressor.classic_limit = 0 matches an explicit identical run bit-for-bit,
    // and toggling compressor.classic_limit = 1 wires through to CompressorModule in the live engine.
    auto renderEngine = [] (float classicFlag)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        for (const auto& kv : KV { { "master.volume", -18.0f }, { "master.velocity_track", 0.0f },
                                   { "osc1.wavetable", 1.0f }, { "osc1.level", 100.0f },
                                   { "filter1.on", 0.0f }, { "env1.attack", 0.0f },
                                   { "fx.order.1", 10.0f }, { "fx.order.2", 1.0f },
                                   { "utility.on", 1.0f }, { "utility.level", 12.0f },
                                   { "compressor.on", 1.0f }, { "compressor.bands", 3.0f }, { "compressor.limit", 1.0f },
                                   { "compressor.classic_limit", classicFlag },
                                   { "compressor.attack", 0.0f }, { "compressor.release", 72.35f },
                                   { "compressor.mid.upper_threshold", -10.0f }, { "compressor.mid.gain", 36.0f } })
            set (*e, kv.first.c_str(), kv.second);
        const sbtest::Rendered r = sbtest::render (*e, { sbtest::noteOn (0, 48) }, static_cast<int> (kSr), 256);
        double sq = 0.0;
        const size_t n0 = r.left.size() / 4;
        for (size_t i = n0; i < r.left.size(); ++i)
            sq += static_cast<double> (r.left[i]) * static_cast<double> (r.left[i]);
        return std::sqrt (sq / static_cast<double> (r.left.size() - n0));
    };
    const double engNatA = renderEngine (0.0f), engNatB = renderEngine (0.0f), engCls = renderEngine (1.0f);
    if (verbose())
        std::printf ("    engNat=%.4f engCls=%.4f diff=%.2f dB\n", engNatA, engCls, 20.0 * std::log10 (engNatA / engCls));
    CHECK (engNatA == engNatB);
    CHECK (20.0 * std::log10 (engNatA / engCls) > 1.0);
}

TEST (fx_imported_filter_applies_mix_law_after_modulation)
{
    using namespace synthyboy::synth;
    constexpr int frames = 32;
    const auto render = [] (float mix, float modulation)
    {
        ParamValues values = ParamValues::defaults();
        const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
        values.plain[key ("fxfilter.classic_mix")] = 1.0f;
        values.plain[key ("fxfilter.cutoff")] = 800.0f;
        values.plain[key ("fxfilter.mix")] = mix;
        std::array<float, kParamCount> delta {};
        delta[key ("fxfilter.mix")] = modulation;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        module->update (FxFrame {}, values.plain, delta.data());
        std::array<float, frames> left {}, right {};
        for (int i = 0; i < frames; ++i)
            left[i] = right[i] = 0.3f * std::sin (i * 0.31f);
        module->process (left.data(), right.data(), frames, 0, frames);
        return left;
    };
    const auto dry = render (0.0f, 0.0f);
    const auto wet = render (100.0f, 0.0f);
    const auto mixed = render (25.0f, 0.25f);
    for (int i = 0; i < frames; ++i)
        CHECK_NEAR (mixed[i], dry[i] * 0.75f + wet[i] * 0.5f, 1.0e-6);
}

TEST (fx_imported_filter_drive_uses_the_measured_classic_input_stage)
{
    using namespace synthyboy::synth;
    constexpr int frames = 2048;
    constexpr float driveDb = 12.0f;
    std::vector<float> input (frames);
    for (int i = 0; i < frames; ++i)
        input[i] = 0.4f * std::sin (i * 0.043f) + 0.3f * std::sin (i * 0.171f);
    const auto render = [&] (bool classic)
    {
        ParamValues values = ParamValues::defaults();
        const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
        values.plain[key ("fxfilter.classic_mix")] = classic ? 1.0f : 0.0f;
        values.plain[key ("fxfilter.model")] = 22.0f;
        values.plain[key ("fxfilter.style")] = 0.0f;
        values.plain[key ("fxfilter.cutoff")] = 1366.0f;
        values.plain[key ("fxfilter.resonance")] = 36.0f;
        values.plain[key ("fxfilter.var")] = 50.0f;
        values.plain[key ("fxfilter.blend")] = 0.0f;
        values.plain[key ("fxfilter.drive")] = driveDb;
        values.plain[key ("fxfilter.mix")] = 100.0f;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        module->update (f, values.plain, nullptr);
        std::vector<float> left (input), right (input);
        module->process (left.data(), right.data(), frames, 0, frames);
        return left;
    };
    // The imported unit runs the voice filter's measured input stage: the cubic knee and small-signal gain of the source drive setting (5 % per dB).
    FilterUnit unit;
    unit.prepare (48000.0);
    FilterSettings s;
    s.model = 22;
    s.style = 0;
    s.cutoffHz = 1366.0f;
    s.resonance = 0.36f;
    s.var = 0.5f;
    s.blend = 0.0f;
    const auto drive = classicFilterDryDrive (driveDb * 5.0f);
    s.drive = 0.0f;
    s.inputHeadroomDb = kClassicMgLow12WetHeadroomDb;
    s.inputDriveScale = drive.gain / drive.knee;
    s.inputDriveKnee = drive.knee;
    unit.set (s);
    std::vector<float> outL (frames), outR (frames);
    for (int pos = 0; pos < frames; pos += 32)
        unit.process (input.data() + pos, input.data() + pos, outL.data() + pos, outR.data() + pos, 32, pos % kControlPeriod);
    const auto classic = render (true);
    const auto native = render (false);
    double diffClassic = 0.0, diffNative = 0.0;
    for (int i = 0; i < frames; ++i)
    {
        CHECK (std::isfinite (classic[i]));
        diffClassic = std::max (diffClassic, static_cast<double> (std::fabs (classic[i] - outL[i])));
        diffNative = std::max (diffNative, static_cast<double> (std::fabs (native[i] - classic[i])));
    }
    CHECK (diffClassic < 0.02);
    CHECK (diffNative > 0.02);
}

// The imported DJ Mixer FX filter (fxfilter.classic_mix = 1): a low pass below the centre of the Freq knob, a high pass above it, nothing in the dead zone around the centre; the
// gains at the listed frequencies are those of the source on noise (Reso 0, Freq knob 0.1 / 0.3 / 0.5 / 0.8 / 0.9).
TEST (fx_imported_dj_mixer_filter_follows_the_measured_sections)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = synthyboy::filters::kFirstExtraModel; m <= synthyboy::filters::kLastExtraModel && model < 0; ++m)
        for (int s = 0; s < synthyboy::filters::filterModelStyleCount (m); ++s)
            if (synthyboy::filters::extraFilterTypeOf (m, s) == static_cast<int> (synthyboy::filters::FilterType::DJMixerXfer)) { model = m; style = s; break; }
    CHECK (model >= 0);
    const auto gainDb = [&] (float knob, float resPct, float hz, bool classicMix)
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
        setKey ("fxfilter.cutoff", 440.0f * std::exp2 ((135.0f * knob - 69.0f) / 12.0f));
        setKey ("fxfilter.drive", 0.0f);
        setKey ("fxfilter.resonance", resPct);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 24000;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.1f * std::sin (2.0f * 3.14159265f * hz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 12000; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 12000.0 / (0.01 * 0.5), 1.0e-20));
    };
    struct Row { float knob, hz, want; };
    const Row rows[] = { { 0.1f, 296.0f, -4.3f }, { 0.1f, 440.0f, -9.9f }, { 0.1f, 656.0f, -16.6f }, { 0.1f, 976.0f, -23.4f },
                         { 0.3f, 2171.0f, -1.9f }, { 0.3f, 3237.0f, -5.3f }, { 0.3f, 4828.0f, -11.0f }, { 0.3f, 7198.0f, -17.8f },
                         { 0.5f, 440.0f, 0.0f },   { 0.5f, 5000.0f, 0.0f },
                         { 0.8f, 296.0f, -26.0f }, { 0.8f, 656.0f, -12.4f }, { 0.8f, 976.0f, -6.2f }, { 0.8f, 1456.0f, -1.9f },
                         { 0.9f, 2171.0f, -9.2f }, { 0.9f, 3237.0f, -3.8f }, { 0.9f, 4828.0f, -0.4f }, { 0.9f, 10731.0f, 1.3f } };
    for (const Row& row : rows)
        CHECK_NEAR (gainDb (row.knob, 0.0f, row.hz, true), row.want, 0.5);
    // the native filter of the same model is not the measured section
    CHECK (std::fabs (gainDb (0.8f, 0.0f, 976.0f, false) - gainDb (0.8f, 0.0f, 976.0f, true)) > 1.0);
}

// Imported non-tape Distortion (distortion.classic_mix = 1): evaluates (1 - sin^4) dry + sin^2 * trim wet at runtime after mix modulation while leaving native Distortion unchanged.
TEST (fx_imported_distortion_classic_mix_applies_at_runtime)
{
    using namespace synthyboy::synth;
    const auto renderRmsDb = [] (bool classicMix, float mixPct, float wetTrimDb)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("distortion.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("distortion.classic_wet_trim", wetTrimDb);
        setKey ("distortion.type", 1.0f); // HardClip (unity for |x| <= 1 at 0 dB drive)
        setKey ("distortion.drive", 0.0f);
        setKey ("distortion.mix", mixPct);
        auto module = makeFxModule (3);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 1920; // 4 full cycles of 100 Hz at 48 kHz
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 100.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 960; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 960.0, 1.0e-20));
    };
    const double dryDb = 10.0 * std::log10 (0.5 * 0.25 * 0.25);
    // At mix = 0%, classic_wet_trim does not alter the dry signal; at 50% mix, (1 - 0.5^2) + 0.5 = 1.25 -> +1.94 dB.
    CHECK_NEAR (renderRmsDb (true, 0.0f, -6.0f) - dryDb, 0.0, 0.02);
    CHECK_NEAR (renderRmsDb (true, 50.0f, 0.0f) - dryDb, 1.94, 0.05);
    CHECK_NEAR (renderRmsDb (true, 100.0f, -4.8f) - dryDb, -4.8, 0.05);
    // Native Distortion stays linear at mix = 50% (0.0 dB sum) and ignores classic_wet_trim.
    CHECK_NEAR (renderRmsDb (false, 50.0f, -6.0f) - dryDb, 0.0, 0.05);
}

static void checkImportedDryTransport (bool downsample, bool enabled)
{
    auto plain = make(), bypassed = make();
    sawPatch (*plain);
    sawPatch (*bypassed);
    setSlot (*bypassed, 1, kFxTypeDistortion, 0, 0, enabled);
    const auto& keys = fxInstanceKeys (0);
    const auto& desc = fxTypeDescriptor (kFxTypeDistortion);
    for (int i = 0; i < desc.count; ++i)
    {
        const auto& param = paramTable()[desc.source[i]];
        float value;
        if (std::strcmp (param.key, "distortion.classic_mix") == 0) value = 1.0f;
        else if (std::strcmp (param.key, "distortion.classic_curve") == 0) value = downsample ? 0.0f : synth::kClassicSoftSaturation;
        else if (std::strcmp (param.key, "distortion.type") == 0) value = downsample ? synth::kDownsampleType : 0;
        else if (std::strcmp (param.key, "distortion.mix") == 0) value = 0.0f;
        else continue;
        bypassed->setParam (paramTable()[keys.p[i]].id, fxInstanceNormalise (kFxTypeDistortion, i, value));
    }
    const std::vector<Event> ev { sbtest::noteOn (4096, 60) };
    const auto a = sbtest::render (*plain, ev, 8192, 256);
    const auto b = sbtest::render (*bypassed, ev, 8192, 256);
    constexpr int delay = synth::ClassicSoftSaturation4x::kLatency;
    CHECK_EQ (plain->latencySamples(), 0);
    CHECK_EQ (bypassed->latencySamples(), delay);
    CHECK (std::equal (a.left.begin(), a.left.end() - delay, b.left.begin() + delay));
    CHECK (std::equal (a.right.begin(), a.right.end() - delay, b.right.begin() + delay));
}

TEST (imported_soft_saturation_bypass_keeps_dry_transport)
{
    checkImportedDryTransport (false, false);
}

TEST (imported_downsample_delays_the_dry_signal_with_the_slot_on_and_off)
{
    checkImportedDryTransport (true, false);
    checkImportedDryTransport (true, true);
}

TEST (imported_distortion_cold_bypass_passes_quiet_input_until_either_channel_wakes)
{
    synth::FxPool::Slot slot;
    constexpr int delay = synth::ClassicSoftSaturation4x::kLatency;
    float l[3 + delay + 2] = { 1e-8f, -2e-8f, 3e-8f, 1e-8f, 2e-8f };
    float r[3 + delay + 2] = { -3e-8f, 2e-8f, 1e-8f, -3e-7f, 1e-8f };
    slot.clockDry (l, r, l, r, 2);
    slot.clockDry (l + 2, r + 2, l + 2, r + 2, 1 + delay + 2);
    CHECK (l[0] == 1e-8f && l[1] == -2e-8f && l[2] == 3e-8f);
    CHECK (r[0] == -3e-8f && r[1] == 2e-8f && r[2] == 1e-8f);
    for (int i = 3; i < 3 + delay; ++i) CHECK (l[i] == 0.0f && r[i] == 0.0f);
    CHECK (l[3 + delay] == 1e-8f && r[3 + delay] == -3e-7f);
    CHECK (l[4 + delay] == 2e-8f && r[4 + delay] == 1e-8f);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// the SVF styles 2 .. 5 of Digital, Analog, Dirty and Ladder: the vectors (noise, cutoff 1 kHz, drive 0)

namespace
{
struct SvfRow { int model, style, res, blend; double want[8]; };
const SvfRow kSvfRows[] = {
    { 0, 0, 0, 0, { -1.5, -1.8, -3.3, -7.3, -15.3, -26.0, -37.9, -51.2 } }, // Analog, 0, 0, section 10
    { 0, 0, 50, 0, { -6.5, -6.0, -4.6, -2.1, -16.7, -30.2, -42.9, -56.4 } }, // Analog, 0, 50, section 10
    { 0, 1, 0, 0, { -0.2, -0.4, -1.2, -6.2, -25.2, -48.7, -73.2, -99.9 } }, // Analog, 1, 0, section 10
    { 0, 1, 50, 0, { -6.1, -5.4, -3.3, -0.5, -27.2, -53.8, -79.1, -105.9 } }, // Analog, 1, 50, section 10
    { 1, 0, 0, 0, { 0.4, 0.0, -1.2, -5.1, -13.2, -24.0, -36.1, -49.4 } }, // Dirty, 0, 0, section 10
    { 1, 0, 50, 0, { -4.8, -4.3, -2.7, 1.5, -14.8, -28.6, -41.3, -54.8 } }, // Dirty, 0, 50, section 10
    { 1, 1, 0, 0, { 0.6, -0.2, -2.8, -10.8, -26.8, -48.5, -72.4, -98.9 } }, // Dirty, 1, 0, section 10
    { 1, 1, 50, 0, { -4.5, -4.5, -4.3, -3.8, -28.2, -52.7, -77.5, -104.2 } }, // Dirty, 1, 50, section 10
    { 2, 0, 0, 0, { -1.5, -1.9, -3.3, -7.4, -15.4, -26.1, -38.1, -51.4 } }, // Ladder, 0, 0, section 10
    { 2, 0, 50, 0, { -6.6, -5.5, -2.2, -1.4, -13.1, -24.0, -35.9, -49.2 } }, // Ladder, 0, 50, section 10
    { 2, 1, 0, 0, { -1.6, -2.4, -5.3, -13.4, -29.4, -50.9, -74.8, -101.3 } }, // Ladder, 1, 0, section 10
    { 2, 1, 50, 0, { -8.8, -8.1, -5.9, -5.4, -27.2, -49.0, -72.8, -99.4 } }, // Ladder, 1, 50, section 10
    { 3, 0, 0, 0, { -0.1, -0.5, -1.9, -6.0, -14.0, -24.7, -36.6, -49.9 } }, // Digital, 0, 0, section 10
    { 3, 0, 50, 0, { -1.8, -1.4, 0.3, 5.7, -11.8, -25.6, -38.3, -51.8 } }, // Digital, 0, 50, section 10
    { 3, 1, 0, 0, { -0.1, -0.3, -1.0, -6.0, -25.1, -48.6, -73.1, -99.7 } }, // Digital, 1, 0, section 10
    { 3, 1, 50, 0, { -1.8, -1.1, 1.2, 5.7, -22.9, -49.5, -74.8, -101.5 } }, // Digital, 1, 50, section 10
    { 3, 2, 0, 0, { -0.1, -0.3, -1.0, -6.0, -25.1, -48.6, -73.1, -99.7 } }, // Digital, 2, r 0, 0 %
    { 3, 2, 0, 50, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 2, r 0, 50 %
    { 3, 2, 0, 100, { -30.3, -30.6, -19.0, -4.1, -0.9, -0.6, -0.6, -0.4 } }, // Digital, 2, r 0, 100 %
    { 3, 2, 50, 0, { -1.8, -1.1, 1.2, 5.7, -22.9, -49.5, -74.8, -101.5 } }, // Digital, 2, r 50, 0 %
    { 3, 2, 50, 50, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 2, r 50, 50 %
    { 3, 2, 50, 100, { -28.9, -29.8, -19.1, 6.6, 1.2, -1.3, -2.0, -2.1 } }, // Digital, 2, r 50, 100 %
    { 3, 3, 0, 0, { -9.4, -9.1, -4.3, -1.4, -9.6, -21.2, -33.7, -46.6 } }, // Digital, 3, r 0, 0 %
    { 3, 3, 0, 50, { -3.5, -4.6, -5.8, -10.3, -11.3, -5.4, -4.5, -3.8 } }, // Digital, 3, r 0, 50 %
    { 3, 3, 0, 100, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 3, r 0, 100 %
    { 3, 3, 50, 0, { -12.3, -10.0, -3.2, 10.8, -6.4, -20.9, -33.8, -47.4 } }, // Digital, 3, r 50, 0 %
    { 3, 3, 50, 50, { -4.5, -4.6, -4.7, 0.5, -8.7, -5.5, -5.1, -5.0 } }, // Digital, 3, r 50, 50 %
    { 3, 3, 50, 100, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 3, r 50, 100 %
    { 3, 4, 0, 0, { -30.5, -17.9, -7.0, -0.0, -7.0, -18.4, -30.6, -43.8 } }, // Digital, 4, r 0, 0 %
    { 3, 4, 0, 50, { -6.0, -6.0, -6.0, -6.0, -6.0, -6.0, -6.0, -6.0 } }, // Digital, 4, r 0, 50 %
    { 3, 4, 0, 100, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 4, r 0, 100 %
    { 3, 4, 50, 0, { -30.3, -18.6, -4.7, 11.8, -4.9, -19.2, -32.2, -45.8 } }, // Digital, 4, r 50, 0 %
    { 3, 4, 50, 50, { -7.7, -5.7, 0.4, 13.7, 0.3, -5.7, -7.6, -8.1 } }, // Digital, 4, r 50, 50 %
    { 3, 4, 50, 100, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 4, r 50, 100 %
    { 0, 2, 0, 0, { -0.2, -0.4, -1.2, -6.2, -25.2, -48.7, -73.2, -99.9 } }, // Analog, 2, r 0, 0 %
    { 0, 2, 0, 50, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 2, r 0, 50 %
    { 0, 2, 0, 100, { -59.7, -48.2, -27.3, -7.8, -2.6, -1.7, -1.5, -1.4 } }, // Analog, 2, r 0, 100 %
    { 0, 3, 0, 0, { -15.8, -17.6, -15.1, -7.8, -14.2, -25.3, -37.4, -50.6 } }, // Analog, 3, r 0, 0 %
    { 0, 3, 0, 50, { -6.4, -7.7, -13.3, -19.4, -15.1, -8.4, -7.1, -6.7 } }, // Analog, 3, r 0, 50 %
    { 0, 3, 0, 100, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 3, r 0, 100 %
    { 0, 4, 0, 0, { -30.8, -18.3, -7.3, -0.3, -7.3, -18.7, -30.8, -44.1 } }, // Analog, 4, r 0, 0 %
    { 0, 4, 0, 50, { -6.7, -6.1, -4.1, -1.0, -4.1, -6.1, -6.6, -6.8 } }, // Analog, 4, r 0, 50 %
    { 0, 4, 0, 100, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 4, r 0, 100 %
    { 0, 5, 0, 50, { -36.7, -24.1, -13.2, -6.2, -13.2, -24.5, -36.7, -50.0 } }, // Analog, 5, r 0, 50 %
    { 1, 2, 0, 0, { 0.6, -0.2, -2.8, -10.8, -26.8, -48.5, -72.4, -98.9 } }, // Dirty, 2, r 0, 0 %
    { 1, 2, 0, 50, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 2, r 0, 50 %
    { 1, 2, 0, 100, { -19.3, -20.6, -20.0, -14.2, -5.7, -2.7, -2.0, -1.5 } }, // Dirty, 2, r 0, 100 %
    { 1, 3, 0, 0, { -30.1, -18.2, -9.1, -5.1, -9.1, -18.6, -30.3, -43.4 } }, // Dirty, 3, r 0, 0 %
    { 1, 3, 0, 50, { -3.9, -6.0, -14.4, -18.6, -14.3, -5.7, -3.9, -3.3 } }, // Dirty, 3, r 0, 50 %
    { 1, 3, 0, 100, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 3, r 0, 100 %
    { 1, 4, 0, 0, { -29.7, -17.8, -8.7, -4.7, -8.7, -18.2, -29.9, -43.0 } }, // Dirty, 4, r 0, 0 %
    { 1, 4, 0, 50, { -6.0, -5.8, -5.7, -5.5, -5.7, -5.9, -5.9, -5.9 } }, // Dirty, 4, r 0, 50 %
    { 1, 4, 0, 100, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 4, r 0, 100 %
    { 1, 5, 0, 50, { -35.7, -23.7, -14.7, -10.6, -14.7, -24.2, -35.8, -48.9 } }, // Dirty, 5, r 0, 50 %
    { 2, 2, 0, 0, { -1.6, -2.4, -5.3, -13.4, -29.4, -50.9, -74.8, -101.3 } }, // Ladder, 2, r 0, 0 %
    { 2, 2, 0, 50, { -1.9, -3.6, -10.3, -48.1, -10.1, -3.5, -1.8, -1.4 } }, // Ladder, 2, r 0, 50 %
    { 2, 2, 0, 100, { -69.5, -51.2, -29.3, -13.3, -5.2, -2.4, -1.5, -1.3 } }, // Ladder, 2, r 0, 100 %
    { 2, 3, 0, 0, { -26.0, -14.0, -5.1, -1.3, -5.3, -14.6, -26.2, -39.3 } }, // Ladder, 3, r 0, 0 %
    { 2, 3, 0, 50, { -2.4, -6.6, -11.8, -1.3, -12.6, -6.3, -2.3, -1.5 } }, // Ladder, 3, r 0, 50 %
    { 2, 3, 0, 100, { -1.9, -3.6, -10.3, -48.1, -10.1, -3.5, -1.8, -1.4 } }, // Ladder, 3, r 0, 100 %
    { 2, 4, 0, 0, { -16.9, -10.7, -6.2, -4.3, -6.3, -11.0, -16.8, -23.3 } }, // Ladder, 4, r 0, 0 %
    { 2, 4, 0, 50, { -4.4, -4.3, -4.3, -4.3, -4.3, -4.3, -4.3, -4.3 } }, // Ladder, 4, r 0, 50 %
    { 2, 4, 0, 100, { -1.6, -2.4, -5.9, -33.4, -5.7, -2.4, -1.5, -1.4 } }, // Ladder, 4, r 0, 100 %
    { 2, 5, 0, 50, { -20.0, -13.7, -9.2, -7.3, -9.3, -14.0, -19.8, -26.4 } }, // Ladder, 5, r 0, 50 %
};

// The vectors were measured with white noise at level 100 when its sample level did not depend on the rate. White noise keeps its power per Hz, so at this
// test's 48 kHz it is sqrt (48000 / 44100) louder in sample terms (docs/dsp-knowledge/noise.md); 95.85 = 100 / that factor is the stimulus the vectors were measured with
// (the deep notches sit on the distortion floor of the loud noise: Digital style 3 blend 100 reads -26.7 dB at 100 and -27.3 dB at 95.85).
float noiseLevel() { const char* e = std::getenv ("SBFX_NOISE"); return e != nullptr ? static_cast<float> (std::atof (e)) : 95.85f; }

std::vector<double> filterGain (int model, int style, int res, int blend)
{
    const std::vector<double> freqs = { 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    oracle::Overrides base = { { "osc1.on", 0 }, { "noise.on", 1 }, { "noise.level", noiseLevel() }, { "filter1.on", 1 }, { "filter1.model", static_cast<float> (model) },
                               { "filter1.style", static_cast<float> (style) }, { "filter1.cutoff", 1000 }, { "filter1.resonance", static_cast<float> (res) }, { "filter1.keytrack", 0 },
                               { "filter1.drive", 0 }, { "filter1.blend", static_cast<float> (blend) }, { "filter1.mix", 100 }, { "filter1.level", 0 }, { "master.volume", -6 },
                               { "env1.attack", 0 }, { "env1.release", 50 } };
    oracle::Overrides refOv = base;
    refOv.push_back ({ "filter1.on", 0 });
    oracle::Note n;
    n.length = 3.0;
    const auto a = oracle::render (base, { n }, 3.1, kSr), b = oracle::render (refOv, { n }, 3.1, kSr);
    const auto pa = bandPowers (a.l, freqs, static_cast<size_t> (0.3 * kSr)), pb = bandPowers (b.l, freqs, static_cast<size_t> (0.3 * kSr));
    std::vector<double> g;
    for (size_t i = 0; i < freqs.size(); ++i)
        g.push_back (10.0 * std::log10 (pa[i] / pb[i]));
    return g;
}
} // namespace

TEST (fx_svf_styles_2_to_5_vectors)
{
    // quick run: every 4th row; SB_TEST_FULL=1: all rows
    const int rowStride = sbtest::quickScaled ("fx SVF styles 2 to 5 vectors, every Nth row", 1, 4, 48);
    int rowIndex = 0;
    for (const SvfRow& row : kSvfRows)
    {
        if (rowIndex++ % rowStride != 0)
            continue;
        const auto g = filterGain (row.model, row.style, row.res, row.blend);
        const char* names[4] = { "Analog", "Dirty", "Ladder", "Digital" };
        double worst = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            const double w = row.want[i];
            const double got = g[static_cast<size_t> (i)];
            const bool dirty = row.model == 1;
            double err;
            if (w < -40.0)
                err = got < -36.0 ? 0.0 : got + 36.0;
            else if (w < (dirty ? -10.0 : -20.0)) // a deeper stop band or notch than the reference is better (its floor comes from the distortion of a loud noise input)
                err = std::max (0.0, got - w);
            else
                err = std::fabs (got - w);
            // +-1.5 dB for Analog, Ladder, Digital, +-3 dB for Dirty and near a resonance; the dual / band styles (3, 4) sit on the distortion floor of the loud noise: +-3 dB
            double tol = (dirty || w > 0.0 || row.res > 0) ? 3.0 : 1.5;
            if (row.style == 3 || row.style == 4 || (row.style == 2 && row.blend != 0))
                tol = 3.0;
            if (row.style >= 2 && w < -10.0)
                tol = 5.0; // deep parts of the notch / band styles sit on the distortion floor of the loud noise (the reference noise is some 2 dB lower in the limiter)
            worst = std::max (worst, err - tol);
        }
        if (verbose() || worst > 0.0)
        {
            std::printf ("    %s style %d r %d blend %d: %s", names[row.model], row.style, row.res, row.blend, worst > 0.0 ? "FAIL" : "ok");
            for (int i = 0; i < 8; ++i)
                std::printf (" %.1f(%.1f)", g[static_cast<size_t> (i)], row.want[i]);
            std::printf ("\n");
        }
        CHECK (worst <= 0.0);
    }
}

TEST (fx_pool_imported_filter_modulates_cutoff_in_semitones)
{
    const auto render = [] (float cutoff, float depth)
    {
        auto e = make();
        sawPatch (*e);
        setSlot (*e, 1, kFxTypeFilter);
        set (*e, "filter.classic_cutoff_depth", 1.0f);
        set (*e, "fxi01.p03", fxInstanceNormalise (kFxTypeFilter, 2, cutoff));
        if (depth != 0.0f)
        {
            set (*e, "mod01.source", srcChoiceFx ("fixed"));
            set (*e, "mod01.destination", dstChoiceFx ("fxi01.p03"));
            set (*e, "mod01.amount", depth);
        }
        const std::vector<Event> ev = { sbtest::noteOn (480, 60) };
        return sbtest::render (*e, ev, 4800, 256);
    };
    for (const float amount : { -12.0f, 18.0f })
    {
        const auto modulated = render (880.0f, amount);
        const auto reference = render (880.0f * std::exp2 (1.35f * amount / 12.0f), 0.0f);
        double peak = 0.0;
        for (size_t i = 1440; i < reference.left.size(); ++i)
        {
            peak = std::max (peak, static_cast<double> (std::fabs (reference.left[i])));
            CHECK_NEAR (modulated.left[i], reference.left[i], 4.0e-5f);
            CHECK_NEAR (modulated.right[i], reference.right[i], 4.0e-5f);
        }
        CHECK (peak > 0.05);
    }
}

// Existing test in this file setting up distortion: fx_pool_order_rack_bypass_and_crossfade (line 558)
TEST (fx_distortion_reset_clears_dc_blocker_and_downsample_phase)
{
    // (a1) DC blocker reset:
    // Process 0.5 s of a signal with a DC offset of 0.5 through a distortion type using the DC blocker (type 6: Asymmetric).
    // In unfixed code, reset() does not clear dc[2], so the accumulated DC state leaks out as a decaying offset
    // during subsequent silence (first output sample is -0.37223658).
    // In fixed code, reset() clears dc[0] = dc[1] = 0.0f, so every output sample during silence is exactly 0.0f.
    {
        synth::Distortion dist;
        dist.prepare (kSr);
        synth::Distortion::Params p;
        p.type = 6; // Asymmetric (uses 10 Hz DC blocker)
        p.driveDb = 0.0f;
        p.mix = 1.0f;
        p.order = 0; // bypass SVF filter
        dist.set (p);

        const int nDc = static_cast<int> (0.5 * kSr);
        std::vector<float> dcL (nDc, 0.5f), dcR (nDc, 0.5f);
        dist.process (dcL.data(), dcR.data(), nDc);

        dist.reset();

        const int nSilence = static_cast<int> (0.1 * kSr);
        std::vector<float> silL (nSilence, 0.0f), silR (nSilence, 0.0f);
        dist.process (silL.data(), silR.data(), nSilence);

        bool allZero = true;
        float maxLeak = 0.0f;
        for (int i = 0; i < nSilence; ++i)
        {
            if (silL[i] != 0.0f || silR[i] != 0.0f)
                allZero = false;
            maxLeak = std::max (maxLeak, std::max (std::fabs (silL[i]), std::fabs (silR[i])));
        }
        // Fails on unfixed code (first sample is -0.37223658, maxLeak ~0.3722)
        CHECK_EQ (silL[0], 0.0f);
        CHECK (allZero);
        CHECK_EQ (maxLeak, 0.0f);
    }

    // (a2) Down Sample (sample-hold) phase reset:
    // Two instances: one fresh, one used then reset.
    // In unfixed code, reset() does not clear holdPhase[2], so the used instance retains its phase offset
    // and downsamples at different sample indices than the fresh instance (max diff ~0.28).
    // In fixed code, reset() clears holdPhase[0] = holdPhase[1] = 0.0f, giving bit-identical output.
    {
        synth::Distortion fresh, used;
        fresh.prepare (kSr);
        used.prepare (kSr);

        synth::Distortion::Params p;
        p.type = 5; // Down Sample
        p.driveDb = 15.0f; // period ≈ 8.62 samples at 48 kHz
        p.mix = 1.0f;
        p.order = 0;
        fresh.set (p);
        used.set (p);

        // Advance used instance by 5 samples so holdPhase becomes 5.0f
        std::vector<float> warmL (5, 0.7f), warmR (5, 0.7f);
        used.process (warmL.data(), warmR.data(), 5);

        used.reset();

        // Process identical input on both: test signal with sine wave (period not a multiple of downsample period)
        const int nTest = 480;
        std::vector<float> inFreshL (nTest), inFreshR (nTest);
        std::vector<float> inUsedL (nTest), inUsedR (nTest);
        for (int i = 0; i < nTest; ++i)
        {
            const float s = 0.8f * std::sin (2.0f * 3.14159265f * 333.0f * static_cast<float> (i) / static_cast<float> (kSr));
            inFreshL[i] = inUsedL[i] = s;
            inFreshR[i] = inUsedR[i] = s;
        }

        fresh.process (inFreshL.data(), inFreshR.data(), nTest);
        used.process (inUsedL.data(), inUsedR.data(), nTest);

        bool bitIdentical = true;
        float maxDiff = 0.0f;
        for (int i = 0; i < nTest; ++i)
        {
            if (inFreshL[i] != inUsedL[i] || inFreshR[i] != inUsedR[i])
                bitIdentical = false;
            maxDiff = std::max (maxDiff, std::max (std::fabs (inFreshL[i] - inUsedL[i]), std::fabs (inFreshR[i] - inUsedR[i])));
        }
        // Fails on unfixed code (maxDiff ~0.2828 > 0)
        CHECK (bitIdentical);
        CHECK_EQ (maxDiff, 0.0f);
    }

    // (b) Bit-identity reference checksums:
    // Print for 3 distortion types with fixed settings and fixed pseudo-random input (LCG).
    // The build worker compares these lines starting DIST-CHECKSUM between commit 1 and commit 2.
    {
        struct Lcg
        {
            uint32_t state;
            explicit Lcg (uint32_t seed) : state (seed) {}
            uint32_t next() noexcept { state = state * 1664525u + 1013904223u; return state; }
            float sample() noexcept { return static_cast<float> (next()) * (2.0f / 4294967296.0f) - 1.0f; }
        };

        const int kTypes[3] = { 0, 4, 6 }; // Soft Clip, Bit Crush, Asymmetric
        for (int t : kTypes)
        {
            synth::Distortion dist;
            dist.prepare (kSr);
            synth::Distortion::Params p;
            p.type = t;
            p.driveDb = 12.0f;
            p.mix = 1.0f;
            p.cutoff = 4000.0f;
            p.resonance = 0.5f;
            p.blend = 0.0f;
            p.order = 1; // active SVF pre-filter
            dist.set (p);

            const int n = 512;
            std::vector<float> bufL (n), bufR (n);
            Lcg rng (123456789u);
            for (int i = 0; i < n; ++i)
            {
                bufL[i] = rng.sample();
                bufR[i] = rng.sample();
            }

            dist.process (bufL.data(), bufR.data(), n);

            double sumAbs = 0.0;
            for (int i = 0; i < n; ++i)
                sumAbs += static_cast<double> (std::fabs (bufL[i])) + static_cast<double> (std::fabs (bufR[i]));

            std::printf ("DIST-CHECKSUM type=%d sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                         t, sumAbs,
                         static_cast<double> (bufL[n - 8]), static_cast<double> (bufL[n - 7]),
                         static_cast<double> (bufL[n - 6]), static_cast<double> (bufL[n - 5]),
                         static_cast<double> (bufL[n - 4]), static_cast<double> (bufL[n - 3]),
                         static_cast<double> (bufL[n - 2]), static_cast<double> (bufL[n - 1]));
        }
    }
}

// the drive of the distortion is reached across the control period (linear), never stepped; the ADAA state of the types that carry it stays right: the
// settled output after the ramp equals an instance that ran the new drive from the start (types without a DC blocker: the state is the last input and its integral, both re-made for a new gain).
TEST (fx_distortion_drive_ramps_across_the_period)
{
    const int period = 32;
    auto run = [] (int type, float driveA, float driveB, int jumpPeriod, int periods, std::vector<float>& out)
    {
        synth::Distortion d;
        d.prepare (kSr);
        out.clear();
        for (int k = 0; k < periods; ++k)
        {
            synth::Distortion::Params p;
            p.type = type;
            p.driveDb = k >= jumpPeriod ? driveB : driveA;
            p.mix = 1.0f;
            p.order = 0;
            d.set (p);
            std::vector<float> l (period), r (period);
            for (int i = 0; i < period; ++i)
                l[i] = r[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (k * period + i) / static_cast<float> (kSr));
            d.process (l.data(), r.data(), period, 0, period);
            out.insert (out.end(), l.begin(), l.end());
        }
    };
    // 1. a step of the drive from -10 to +20 dB on a constant small input: the output climbs across the period, no step of the size of the whole change
    {
        synth::Distortion d;
        d.prepare (kSr);
        synth::Distortion::Params p;
        p.type = 0;
        p.mix = 1.0f;
        p.order = 0;
        std::vector<float> y;
        for (int k = 0; k < 4; ++k)
        {
            p.driveDb = k < 2 ? -10.0f : 20.0f;
            d.set (p);
            std::vector<float> l (period, 0.05f), r (period, 0.05f);
            d.process (l.data(), r.data(), period, 0, period);
            y.insert (y.end(), l.begin(), l.end());
        }
        const float before = y[2 * period - 1], after = y[3 * period + period - 1];
        double maxStep = 0.0;
        for (size_t i = 2 * period - 1; i < y.size(); ++i)
            maxStep = std::max (maxStep, static_cast<double> (std::fabs (y[i] - y[i - 1])));
        CHECK (after - before > 0.3f);                                             // the change is there (tanh (0.05 * 0.316) = 0.016 -> tanh (0.5) = 0.46)
        CHECK (maxStep < 0.4 * static_cast<double> (after - before));              // and it is spread: one sample takes at most 40 % of it (a step takes all of it)
        CHECK (std::fabs (y[3 * period + period - 1] - std::tanh (0.5f)) < 1.0e-4f); // the end of the period has the new drive
    }
    // 2. the ADAA state after the ramp: settled output equals the instance with the new drive from the start
    for (int type : { 0, 1, 2, 3, 8, 9, 12 })
    {
        std::vector<float> a, b;
        run (type, -10.0f, 20.0f, 100, 300, a);
        run (type, 20.0f, 20.0f, 100, 300, b);
        std::vector<float> jumped;
        run (type, -10.0f, 20.0f, 100, 300, jumped);
        run (type, 20.0f, 20.0f, 0, 300, b);
        double maxDiff = 0.0;
        for (size_t i = 102 * period; i < jumped.size(); ++i)
            maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (jumped[i] - b[i])));
        bool finite = true;
        for (float v : jumped)
            finite = finite && std::isfinite (v);
        CHECK (finite);
        if (maxDiff > 1.0e-4)
            std::printf ("    type %d: settled output differs by %g\n", type, maxDiff);
        CHECK (maxDiff < 1.0e-4);
    }
    // 3. a still drive is bit for bit what it was without periods
    for (int type : { 0, 4, 5, 12 })
    {
        std::vector<float> withPeriods;
        run (type, 12.0f, 12.0f, 0, 50, withPeriods);
        synth::Distortion d;
        d.prepare (kSr);
        synth::Distortion::Params p;
        p.type = type;
        p.driveDb = 12.0f;
        p.mix = 1.0f;
        p.order = 0;
        d.set (p);
        std::vector<float> l (period * 50), r (period * 50);
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        d.process (l.data(), r.data(), static_cast<int> (l.size()));
        CHECK (l == withPeriods);
    }
}

TEST (fx_t012_eq_nyquist_behavior)
{
    using synth::Equalizer;
    const double rates[] = { 44100.0, 48000.0 };
    const float cutoffs[] = { 16000.0f, 18000.0f, 20000.0f, 21500.0f, 22000.0f, 23952.0f };
    double worstSvfThdDb = -200.0, worstRbjMidThdDb = -200.0, worstRbjNyqThdDb = -200.0, worstHarmDb = -200.0;
    for (double sr : rates)
    {
        // Integer-bin tone near 19 kHz; long settle (131072 samples) clears Q<=19 near-Nyquist ringing.
        const int settle = 131072;
        const int len = 4096;
        const int total = settle + len;
        const int bin = static_cast<int> (std::llround (19000.0 * len / sr));
        const double fTest = static_cast<double> (bin) * sr / len;
        auto foldBin = [] (int b) -> int
        {
            int k = b % len;
            if (k < 0) k += len;
            return k > len / 2 ? len - k : k;
        };
        const int h2Bin = foldBin (2 * bin);
        const int h3Bin = foldBin (3 * bin);

        for (int law : { 0, 1 })
        {
            for (int mode : { 0, 1 }) // high: 0 = Shelf, 1 = Low pass; mid: 0 = Peak, 1 = Notch
            {
                for (float fc : cutoffs)
                {
                    if (fc >= 0.4999f * static_cast<float> (sr))
                        continue;
                    for (float res : { 0.0f, 0.5f, 1.0f })
                    {
                        Equalizer eq;
                        eq.prepare (sr);
                        Equalizer::Params p;
                        p.law = law;
                        p.high.mode = mode;
                        p.high.hz = fc;
                        p.high.gainDb = (mode == 0) ? 12.0f : 0.0f;
                        p.high.res = res;
                        p.mid.mode = mode;
                        p.mid.hz = fc;
                        p.mid.gainDb = (mode == 0) ? 12.0f : 0.0f;
                        p.mid.res = res;
                        eq.set (p);

                        std::vector<float> l (total), r (total);
                        for (int i = 0; i < total; ++i)
                        {
                            const float s = 0.25f * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * fTest * i / sr));
                            l[i] = r[i] = s;
                        }
                        for (int pos = 0; pos < total; pos += 32)
                            eq.process (l.data() + pos, r.data() + pos, 32, 0, 32);

                        double peak = 0.0, totalSq = 0.0;
                        double re = 0.0, im = 0.0, h2Re = 0.0, h2Im = 0.0, h3Re = 0.0, h3Im = 0.0;
                        for (int i = 0; i < len; ++i)
                        {
                            const double v = l[settle + i];
                            peak = std::max (peak, std::fabs (v));
                            totalSq += v * v;
                            const double ph1 = 2.0 * 3.14159265358979323846 * bin * i / len;
                            const double ph2 = 2.0 * 3.14159265358979323846 * h2Bin * i / len;
                            const double ph3 = 2.0 * 3.14159265358979323846 * h3Bin * i / len;
                            re += v * std::cos (ph1);
                            im -= v * std::sin (ph1);
                            h2Re += v * std::cos (ph2);
                            h2Im -= v * std::sin (ph2);
                            h3Re += v * std::cos (ph3);
                            h3Im -= v * std::sin (ph3);
                        }
                        const double mag = 2.0 * std::sqrt (re * re + im * im) / len;
                        const double h2Mag = 2.0 * std::sqrt (h2Re * h2Re + h2Im * h2Im) / len;
                        const double h3Mag = 2.0 * std::sqrt (h3Re * h3Re + h3Im * h3Im) / len;
                        const double harmDb = 20.0 * std::log10 (std::max (std::hypot (h2Mag, h3Mag), 1e-12) / 0.25);
                        worstHarmDb = std::max (worstHarmDb, harmDb);
                        const double fundSq = 0.5 * mag * mag * len;
                        const double residSq = std::max (0.0, totalSq - fundSq);
                        // Input-referenced floor (0.25 amplitude) avoids artificially inflating SNR when a deep notch nulls 19 kHz.
                        const double refSq = std::max (fundSq, 0.5 * 0.25 * 0.25 * len);
                        const double thdN = std::sqrt (residSq / refSq);
                        const double thdNDb = 20.0 * std::log10 (std::max (thdN, 1e-12));
                        CHECK (std::isfinite (peak));
                        CHECK (peak < 20.0);
                        CHECK (harmDb < -115.0); // the floors here: measured worst -121.2 / -111.1 / -98.3 / -48.2 dB (m-142), each bound 3 to 6 dB above it
                        if (law == 0)
                        {
                            worstSvfThdDb = std::max (worstSvfThdDb, thdNDb);
                            CHECK (thdNDb < -105.0);
                        }
                        else if (fc <= 0.46f * static_cast<float> (sr))
                        {
                            worstRbjMidThdDb = std::max (worstRbjMidThdDb, thdNDb);
                            CHECK (thdNDb < -95.0);
                        }
                        else
                        {
                            // Float32 DF2T amplifies rounding noise by 1/(1 - a1 + a2) near 0.499*sr (narrowband around fc, non-harmonic).
                            worstRbjNyqThdDb = std::max (worstRbjNyqThdDb, thdNDb);
                            CHECK (thdNDb < -45.0);
                        }
                        if (res == 1.0f && (fc == 20000.0f || fc >= 21900.0f))
                            std::printf ("EQ-NYQ sr=%.0f law=%d mode=%d fc=%.0f res=%.1f: peak=%.4f mag=%.4f thdN=%.2f dB harm=%.2f dB\n",
                                         sr, law, mode, static_cast<double> (fc), static_cast<double> (res), peak, mag, thdNDb, harmDb);
                    }
                }
            }
        }
    }
    std::printf ("EQ-NYQ worst steady-state THD+N: svf=%.2f dB, rbj<=0.46sr=%.2f dB, rbj@0.499sr=%.2f dB, harmonics=%.2f dB\n",
                 worstSvfThdDb, worstRbjMidThdDb, worstRbjNyqThdDb, worstHarmDb);
    // Swept modulation across Nyquist in law 0 and law 1 (both alternating jump and smooth ramp).
    for (int law : { 0, 1 })
    {
        Equalizer eq;
        eq.prepare (44100.0);
        double maxPeakJump = 0.0, maxPeakRamp = 0.0;
        for (int blk = 0; blk < 100; ++blk)
        {
            Equalizer::Params p;
            p.law = law;
            p.mid.mode = 0;
            p.mid.hz = (blk % 2 == 0) ? 16000.0f : 22000.0f;
            p.mid.gainDb = 24.0f;
            p.mid.res = 1.0f;
            p.high.mode = 1;
            p.high.hz = (blk % 2 == 0) ? 16000.0f : 22000.0f;
            p.high.res = 1.0f;
            eq.set (p);
            float l[32], r[32];
            for (int i = 0; i < 32; ++i)
                l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 19000.0f * static_cast<float> (blk * 32 + i) / 44100.0f);
            eq.process (l, r, 32, 0, 32);
            for (int i = 0; i < 32; ++i)
            {
                CHECK (std::isfinite (l[i]));
                maxPeakJump = std::max (maxPeakJump, static_cast<double> (std::fabs (l[i])));
            }
        }
        eq.reset();
        for (int blk = 0; blk < 100; ++blk)
        {
            Equalizer::Params p;
            p.law = law;
            const float fc = 16000.0f + (22000.0f - 16000.0f) * (static_cast<float> (blk) / 99.0f);
            p.mid.mode = 0;
            p.mid.hz = fc;
            p.mid.gainDb = 24.0f;
            p.mid.res = 1.0f;
            p.high.mode = 1;
            p.high.hz = fc;
            p.high.res = 1.0f;
            eq.set (p);
            float l[32], r[32];
            for (int i = 0; i < 32; ++i)
                l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 19000.0f * static_cast<float> (blk * 32 + i) / 44100.0f);
            eq.process (l, r, 32, 0, 32);
            for (int i = 0; i < 32; ++i)
            {
                CHECK (std::isfinite (l[i]));
                maxPeakRamp = std::max (maxPeakRamp, static_cast<double> (std::fabs (l[i])));
            }
        }
        std::printf ("EQ-NYQ-SWEEP law=%d jumpPeak=%.4f rampPeak=%.4f\n", law, maxPeakJump, maxPeakRamp);
    }
}

// The recirculated echoes of the imported chorus are not filtered again: on white noise (Rate 0.078 Hz, depth 0, Delay 18 ms, Feedback 34.9 percent, Filt 2318 Hz, Wet 100 percent) the
// energy of the echo window of the source around 2 T over the window around T (T = the longer tap, 18.2 ms, windows +-2.5 ms of the impulse response) is -9.18 dB and the next echo over
// this one -9.24 dB, flat across the third octave bands from 40 Hz to 9 kHz; a band filter inside the loop gave -7.9 dB broadband with a loss of 17 dB per pass above 4 kHz.
TEST (fx_imported_chorus_feedback_echoes_follow_the_knob_gain_without_a_loop_filter)
{
    synth::Chorus ch;
    ch.prepare (kSr);
    synth::Chorus::Params p;
    p.classic = true;
    p.mix = 1.0f;
    p.rate = 0.078125f;
    p.depth = 0.0f;
    p.feedback = 0.349167f;
    p.delay1 = (0.95f * 18.0f + 1.0f) * 0.001f;
    p.delay2 = (0.95f * 1.0f + 1.0f) * 0.001f;
    p.voices = 1;
    p.cutoff = 2318.0f;
    p.spread = 1.0f;
    ch.set (p);
    ch.setPhase (0.0f);
    const int n = static_cast<int> (kSr * 12.0);
    std::vector<float> in (static_cast<size_t> (n)), l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
    uint32_t state = 12345u;
    for (int i = 0; i < n; ++i)
    {
        state = state * 1664525u + 1013904223u;
        in[static_cast<size_t> (i)] = l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.1f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
    }
    for (int pos = 0; pos < n; pos += 128)
        ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    // the impulse response of the left channel from the cross correlation with the white input (valid for lags far inside the block)
    const int skip = static_cast<int> (kSr * 0.2);
    const auto response = [&] (int lag) {
        double s = 0.0;
        for (int i = skip; i < n - 8000; ++i)
            s += static_cast<double> (l[static_cast<size_t> (i + lag)]) * static_cast<double> (in[static_cast<size_t> (i)]);
        return s;
    };
    int tap = 0;
    double best = 0.0;
    for (int lag = static_cast<int> (kSr * 0.016); lag <= static_cast<int> (kSr * 0.021); ++lag)
        if (std::fabs (response (lag)) > best) { best = std::fabs (response (lag)); tap = lag; }
    const auto windowEnergy = [&] (int centre) {
        double e = 0.0;
        for (int lag = centre - static_cast<int> (kSr * 0.0025); lag <= centre + static_cast<int> (kSr * 0.0025); ++lag)
            e += response (lag) * response (lag);
        return e;
    };
    // the estimate of the white input leaves a noise floor in every window: the energy of a window far behind the last echo is taken off
    const double floor = windowEnergy (static_cast<int> (kSr * 0.15));
    const double e1 = windowEnergy (tap) - floor, e2 = windowEnergy (2 * tap) - floor, e3 = windowEnergy (3 * tap) - floor;
    const double first = 10.0 * std::log10 (e2 / e1), second = 10.0 * std::log10 (e3 / e2);
    if (std::fabs (first + 9.18) > 0.5 || std::fabs (second + 9.24) > 0.5)
        std::printf ("    echo ratios %.2f / %.2f dB (source -9.18 / -9.24), tap %.2f ms\n", first, second, 1000.0 * tap / kSr);
    CHECK (std::fabs (first + 9.18) < 0.5);
    CHECK (std::fabs (second + 9.24) < 0.5);
}

// Imported (classic) Utility keeps its 24 dB/oct high pass and 12 dB/oct low pass in the path at the ends of their knobs (20 Hz, 20 kHz), as the source does:
// the source Utility at HPF 20 Hz / LPF 20 kHz on white noise is -0.29 dB at 50 Hz, -0.06 dB at 71 Hz and -1.12 dB at 18 kHz; the native Utility bypasses both ends.
TEST (fx_imported_utility_keeps_the_filters_in_the_path_at_the_knob_ends)
{
    using namespace synthyboy::synth;
    const auto gainDb = [] (bool classic, float freqHz)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("utility.on", 1.0f);
        setKey ("utility.classic_mode", classic ? 1.0f : 0.0f);
        setKey ("utility.hpf", 20.0f);
        setKey ("utility.lpf", 20000.0f);
        auto module = makeFxModule (10);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 8192;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.45f * std::sin (2.0f * 3.14159265f * freqHz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 4096; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 4096.0, 1.0e-20)) - 10.0 * std::log10 (0.5 * 0.45 * 0.45);
    };
    CHECK_NEAR (gainDb (true, 50.0f), -0.29, 0.1);
    CHECK_NEAR (gainDb (true, 71.0f), -0.06, 0.05);
    CHECK_NEAR (gainDb (true, 18000.0f), -0.70, 0.05); // a sine at 18 kHz; the -1.12 dB above is the energy of the 15 .. 21 kHz band
    CHECK_NEAR (gainDb (true, 1000.0f), 0.0, 0.01);
    // native path unchanged: its own 20 Hz high pass response at 50 Hz, the 20 kHz low pass stays bypassed
    CHECK_NEAR (gainDb (false, 50.0f), -0.049, 0.002);
    CHECK_NEAR (gainDb (false, 18000.0f), 0.0, 1.0e-4);
}

// Imported three band peak compressor: the gain of an upward stage ends at a ceiling. A saw at 5274 Hz 100 dB below full scale (crossovers 114.4 / 3996.6 Hz) with the full lower ratio on the high band
// reads the plateau of the source (+34.18 dB through the probe, ours +34.17 dB); a negative lower ratio expands (slope -0.5 below the knee at -50 percent).
TEST (fx_compressor_multiband_peak_upward_gain_ends_at_the_measured_ceiling)
{
    const auto gainDb = [] (float levelDb, float lowerRatio)
    {
        synth::Compressor c;
        c.prepare (kSr);
        synth::Compressor::Params p;
        p.mix = 1.0f;
        p.attack = 0.0f;
        p.release = 0.5f;
        p.crossLow = 128.3f;
        p.crossHigh = 2500.0f;
        p.bands = 0;
        p.mode = 2;
        for (auto& b : p.band)
        {
            b.upperDb = 12.0f;
            b.upperRatio = 0.0f;
            b.lowerDb = -33.22f;
            b.lowerRatio = &b == &p.band[2] ? lowerRatio : -1.0f;   // the other bands expand at the full ratio, as the probe's bands at RatioBelow 0 do
            b.gainDb = 0.0f;
        }
        c.set (p);
        const int n = static_cast<int> (kSr);
        const float amp = std::pow (10.0f, levelDb / 20.0f);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i)
            l[i] = r[i] = amp * (2.0f * std::fmod (5274.0f * static_cast<float> (i) / static_cast<float> (kSr), 1.0f) - 1.0f) * 1.7320508f;
        const std::vector<float> in = l;
        for (int pos = 0; pos < n; pos += 128)
            c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        double si = 0.0, so = 0.0;
        for (int i = n / 2; i < n; ++i)
        {
            si += static_cast<double> (in[i]) * in[i];
            so += static_cast<double> (l[i]) * l[i];
        }
        return 10.0 * std::log10 (so / si);
    };
    if (verbose())
        std::printf ("    ceiling %.2f  -100: %.2f  -110: %.2f  expand -50: %.2f\n", gainDb (-100.0f, 1.0f), gainDb (-100.0f, 1.0f), gainDb (-110.0f, 1.0f), gainDb (-60.0f, -0.5f));
    CHECK_NEAR (gainDb (-100.0f, 1.0f), 35.69, 0.1);   // the ceiling kClassicBandGainCap in this chain; through the probe chain the engine reads +34.17 dB against the source's +34.18 dB
    CHECK_NEAR (gainDb (-110.0f, 1.0f), gainDb (-100.0f, 1.0f), 0.05);   // the plateau, not a slope
    CHECK_NEAR (gainDb (-60.0f, -0.5f) - gainDb (-50.0f, -0.5f), -5.0, 0.6);   // 10 dB lower input, 5 dB less gain
}

// Imported three band peak compressor, fresh instance: the source stays neutral until its first sample (a note 0.2 s after the start: -2.1 dB in the first 2 ms, settled -1.4 dB; ours before +10.2 dB
// in the first 2 ms, after -0.4 dB), so the first 2 ms of a saw at -35 dBFS (lower knee at -60 dB, settled gain -0.1 dB) show no burst above the settled gain, where a detector rising from zero sits at the gain cap.
TEST (fx_compressor_multiband_peak_fresh_instance_starts_neutral)
{
    synth::Compressor c;
    c.prepare (kSr);
    synth::Compressor::Params p;
    p.mix = 1.0f;
    p.attack = 0.0f;
    p.release = 0.5f;
    p.crossLow = 128.3f;
    p.crossHigh = 2500.0f;
    p.bands = 0;
    p.mode = 2;
    for (auto& b : p.band)
    {
        b.upperDb = 12.0f;
        b.upperRatio = 0.0f;
        b.lowerDb = -60.0f;
        b.lowerRatio = 1.0f;
        b.gainDb = 0.0f;
    }
    c.set (p);
    const int lead = static_cast<int> (0.2 * kSr), n = static_cast<int> (0.4 * kSr);
    const float amp = std::pow (10.0f, -35.0f / 20.0f);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    for (int i = lead; i < n; ++i)
        l[i] = r[i] = amp * (2.0f * std::fmod (261.6f * static_cast<float> (i - lead) / static_cast<float> (kSr), 1.0f) - 1.0f) * 1.7320508f;
    const std::vector<float> in = l;
    for (int pos = 0; pos < n; pos += 128)
        c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    const auto rmsDb = [&] (const std::vector<float>& x, int a, int b)
    {
        double s = 0.0;
        for (int i = a; i < b; ++i) s += static_cast<double> (x[i]) * x[i];
        return 10.0 * std::log10 (s / (b - a) + 1.0e-30);
    };
    const int ms2 = static_cast<int> (0.002 * kSr);
    const double first = rmsDb (l, lead, lead + ms2) - rmsDb (in, lead, lead + ms2);
    const double settled = rmsDb (l, n - 4 * ms2, n) - rmsDb (in, n - 4 * ms2, n);
    if (verbose())
        std::printf ("    first 2 ms %.2f dB  settled %.2f dB\n", first, settled);
    CHECK (first - settled < 3.0);   // no burst at the gain cap (the crossover start-up only lowers the first milliseconds)
}
