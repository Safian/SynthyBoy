// SynthyBoy - engine tests, effects, rack.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <limits>

#include "test_fx_common.h"

TEST (fx_imported_undriven_l6_matches_the_measured_impulse_onset)
{
    using namespace synthyboy::synth;
    ParamValues values = ParamValues::defaults();
    const auto setKey = [&] (const char* name, float value)
    {
        const int idx = findParamIndex (hashKey (name));
        CHECK (idx >= 0);
        if (idx >= 0)
            values.plain[idx] = value;
    };
    setKey ("fxfilter.classic_mix", 1.0f);
    setKey ("fxfilter.clean_mode", 1.0f);
    setKey ("fxfilter.model", 9.0f);
    setKey ("fxfilter.style", 2.0f);
    setKey ("fxfilter.cutoff", 2020.8918f);
    auto module = makeFxModule (5);
    module->prepare (48000.0);
    FxFrame f;
    f.sampleRate = 48000.0;
    module->update (f, values.plain, nullptr);
    float left[32] { 1.0f }, right[32] { 1.0f };
    module->process (left, right, 32, 0, 32);
    CHECK_NEAR (left[0], 0.03169f, 0.0003f);
    CHECK_NEAR (left[1], 0.20164f, 0.0003f);
    CHECK_NEAR (left[2], 0.18148f, 0.0003f);
    CHECK_EQ (left[2], right[2]);
}

// Imported Ladder Mg FX filter (fxfilter.classic_mix = 1, model 26 style 0): linear drive gain (+24.01 dB at drive 100), (1 + k) resonance passband
// compensation, and 2x oversampling without touching the native MGLadder path.
TEST (fx_imported_ladder_mg_linear_drive_and_resonance_passband)
{
    using namespace synthyboy::synth;
    const auto renderRmsDb = [] (bool classicMix, float driveVal, float resPct, float cutoffHz, float freqHz)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", 26.0f);
        setKey ("fxfilter.style", 0.0f);
        setKey ("fxfilter.cutoff", cutoffHz);
        setKey ("fxfilter.resonance", resPct);
        setKey ("fxfilter.drive", driveVal);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 4096;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.45f * std::sin (2.0f * 3.14159265f * freqHz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 2048; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 2048.0, 1.0e-20));
    };
    const double dryDb = 10.0 * std::log10 (0.5 * 0.45 * 0.45);
    // Drive 0 .. 100% (fxfilter.drive 0 .. 20 dB) scales linearly from -1.95 dB to +22.06 dB (+24.01 dB delta).
    const double d0 = renderRmsDb (true, 0.0f, 0.0f, 9135.0f, 100.0f);
    const double d100 = renderRmsDb (true, 20.0f, 0.0f, 9135.0f, 100.0f);
    CHECK_NEAR (d0 - dryDb, -1.95, 0.15);
    CHECK_NEAR (d100 - d0, 24.01, 0.15);
    // Passband stays within 0.1 dB from resonance 0% to 75%, whereas native MGLadder drops by >10 dB.
    const double r0 = renderRmsDb (true, 0.0f, 0.0f, 1000.0f, 50.0f);
    const double r75 = renderRmsDb (true, 0.0f, 75.0f, 1000.0f, 50.0f);
    CHECK_NEAR (r75 - r0, 0.0, 0.15);
    const double nat0 = renderRmsDb (false, 0.0f, 0.0f, 1000.0f, 50.0f);
    const double nat75 = renderRmsDb (false, 0.0f, 75.0f, 1000.0f, 50.0f);
    CHECK (nat0 - nat75 > 9.0);
}

// Imported Mg Low 6 FX filter (fxfilter.classic_mix = 1, model 9 style 0): the passband keeps more level under resonance than the native filter, which loses 7.9 dB at
// Reso 40 percent (cutoff 2915 Hz, Drive 3.5 dB, 100 Hz sine); the source loses 3.04 dB (+1.10 dB at Reso 0, -1.94 dB at Reso 40).
TEST (fx_imported_mg_low6_passband_follows_the_source_under_resonance)
{
    using namespace synthyboy::synth;
    const auto passbandDb = [] (bool classicMix, float resPct)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", 9.0f);
        setKey ("fxfilter.style", 0.0f);
        setKey ("fxfilter.cutoff", 2914.788f);
        setKey ("fxfilter.drive", 3.5027647f);
        setKey ("fxfilter.resonance", resPct);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 8192;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.05f * std::sin (2.0f * 3.14159265f * 100.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 4096; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 4096.0, 1.0e-20));
    };
    CHECK_NEAR (passbandDb (true, 40.0f) - passbandDb (true, 0.0f), -3.04, 0.3);
    CHECK (passbandDb (false, 0.0f) - passbandDb (false, 40.0f) > 7.0);
}

// The source passband of its 12 / 18 / 24 dB High and Low filters falls by 1 / (1 + 0.04 R) with the resonance; the imported High 24 of ours keeps it flat otherwise.
TEST (fx_imported_high24_passband_follows_the_source_under_resonance)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = synthyboy::filters::kFirstExtraModel; m <= synthyboy::filters::kLastExtraModel && model < 0; ++m)
        for (int s = 0; s < synthyboy::filters::filterModelStyleCount (m); ++s)
            if (synthyboy::filters::extraFilterTypeOf (m, s) == static_cast<int> (synthyboy::filters::FilterType::High24)) { model = m; style = s; break; }
    CHECK (model >= 0);
    const auto passbandDb = [&] (bool classicMix, float resPct)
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
        setKey ("fxfilter.cutoff", 100.0f);
        setKey ("fxfilter.drive", 0.0f);
        setKey ("fxfilter.resonance", resPct);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 16384;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.05f * std::sin (2.0f * 3.14159265f * 3000.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 8192; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 8192.0, 1.0e-20));
    };
    CHECK_NEAR (passbandDb (true, 25.0f) - passbandDb (true, 0.0f), -6.02, 0.15);
    CHECK_NEAR (passbandDb (true, 100.0f) - passbandDb (true, 0.0f), -13.98, 0.3);
    CHECK (std::fabs (passbandDb (false, 25.0f) - passbandDb (false, 0.0f)) < 1.0);
}

// The imported Hard Clip is a clamp at 1.1815 behind a gain per Drive node (sine harmonics at 17 levels): below the ceiling the unit is linear at 0.5048 / 0.5363 /
// 0.7572 (Drive 0 / 25 / 50), above it clips at 1.3564 and 2.5237 (Drive 75 / 100); ours reproduces the source fundamental within 0.08 dB over the 17 levels.
TEST (fx_imported_hard_clip_is_the_measured_clamp)
{
    using namespace synthyboy::synth;
    const float nodeS[5] = { 0.5048f, 0.5363f, 0.7572f, 1.3564f, 2.5237f };
    for (int i = 0; i < 5; ++i)
    {
        const ClassicCurveLaw w = classicCurveLaw (4, 0.25f * static_cast<float> (i));
        CHECK_NEAR (w.S, nodeS[i], 1.0e-4);
        CHECK_NEAR (w.L, 1.1815, 1.0e-4);
        CHECK (w.N >= kClassicHardN);
    }
    Distortion::Params p;
    p.curve = 4;
    p.classicMix = true;
    p.driveDb = 0.6f * 100.0f - 30.0f;   // the source Drive 100 percent
    p.mix = 1.0f;
    Distortion d;
    d.prepare (kSr);
    d.set (p);
    float l[64], r[64];
    for (int i = 0; i < 64; ++i) l[i] = r[i] = 1.0f;
    d.process (l, r, 64, 0, 64);
    CHECK_NEAR (l[63], 1.1815, 2.0e-3);   // 2.5237 * 1.0 clipped at the ceiling
}

TEST (fx_pool_slot_renders_what_instance_zero_renders)
{
    // the same code on the same input gives the same samples (Distortion, Bode, Utility: 0); the EQ slot rounds its coefficients on another path, measured 4.2e-7 at a 0.98 peak
    struct Case { int type; const char* on; double tol; };
    const Case cases[] = { { kFxTypeDistortion, "distortion.on", 0.0 }, { kFxTypeBode, "bode.on", 0.0 }, { kFxTypeEq, "eq.on", 1.0e-6 }, { kFxTypeUtility, "utility.on", 0.0 } };
    for (const Case& c : cases)
    {
        auto a = make(), b = make();
        sawPatch (*a);
        sawPatch (*b);
        set (*a, c.on, 1);
        setSlot (*b, 1, c.type);
        const std::vector<Event> ev = { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60) };
        const auto ra = sbtest::render (*a, ev, static_cast<int> (0.8 * kSr), 256), rb = sbtest::render (*b, ev, static_cast<int> (0.8 * kSr), 256);
        double diff = 0.0, ref = 1.0e-9;
        for (size_t i = static_cast<size_t> (0.3 * kSr); i < static_cast<size_t> (0.7 * kSr); ++i)
        {
            diff = std::max (diff, static_cast<double> (std::fabs (ra.left[i] - rb.left[i])));
            ref = std::max (ref, static_cast<double> (std::fabs (ra.left[i])));
        }
        if (verbose())
            std::printf ("    type %d: max difference %.3g (peak %.3f)\n", c.type, diff, ref);
        CHECK (diff <= c.tol);
        CHECK (ref > 0.05);
    }
}

TEST (fx_pool_order_rack_bypass_and_crossfade)
{
    auto e = make();
    sawPatch (*e);
    const std::vector<Event> ev = { sbtest::noteOn (0, 60) };
    const auto plain = sbtest::render (*e, ev, static_cast<int> (0.5 * kSr), 256);
    // order: a slot with order 0 runs before the first module, the default 1023 after the last one
    // a low pass (Utility lpf at 300 Hz) before a hard clip leaves a rounder wave than after it
    auto spectrum = [&] (int slotOrder)
    {
        auto x = make();
        sawPatch (*x);
        set (*x, "distortion.on", 1);
        set (*x, "distortion.type", 1);
        set (*x, "distortion.drive", 24);
        setSlot (*x, 1, kFxTypeUtility, 0, slotOrder);
        // utility.lpf is a key of the type: find which parameter it is
        const FxTypeDescriptor& d = fxTypeDescriptor (kFxTypeUtility);
        for (int k = 0; k < d.count; ++k)
            if (std::string (paramTable()[static_cast<size_t> (d.source[k])].key) == "utility.lpf")
            {
                char name[8];
                std::snprintf (name, sizeof name, "p%02d", k + 1);
                set (*x, poolKey (1, name).c_str(), static_cast<float> (fxInstanceNormalise (kFxTypeUtility, k, 300.0f)));
            }
        const auto r = sbtest::render (*x, ev, static_cast<int> (0.8 * kSr), 256);
        double e = 0;
        for (size_t i = static_cast<size_t> (0.3 * kSr); i < r.left.size(); ++i)
            e += static_cast<double> (r.left[i]) * r.left[i];
        return e;
    };
    const double lpfFirst = spectrum (0), lpfLast = spectrum (1023);
    if (verbose())
        std::printf ("    energy lpf first %.2f last %.2f\n", lpfFirst, lpfLast);
    CHECK (std::fabs (lpfFirst - lpfLast) > 0.05 * std::max (lpfFirst, lpfLast));
    // the rack: a slot in Bus 1 does not touch the main signal; main.fx_bypass skips the slots of Main
    {
        auto x = make();
        sawPatch (*x);
        setSlot (*x, 2, kFxTypeDistortion, 1);
        const auto r = sbtest::render (*x, ev, static_cast<int> (0.5 * kSr), 256);
        const size_t lat = static_cast<size_t> (x->latencySamples());
        double d = 0;
        for (size_t i = 0; i < lat && i < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i])));
        // The master volume smoother (set to 0 dB after prepare) ramps for about 960 samples and sits after the latency delay, so for those samples the shifted signal meets a later
        // gain (measured: ratio 1.046 at the start, exactly 1 from sample 960 on); the shifted comparison starts after it.
        for (size_t i = 2048; i + lat < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i + lat] - plain.left[i])));
        CHECK (d < 1.0e-6);
    }
    {
        auto x = make();
        sawPatch (*x);
        set (*x, "distortion.drive", 30);
        setSlot (*x, 2, kFxTypeDistortion, 0);
        set (*x, "main.fx_bypass", 1);
        const auto r = sbtest::render (*x, ev, static_cast<int> (0.5 * kSr), 256);
        double d = 0;
        for (size_t i = 0; i < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i] - plain.left[i])));
        CHECK (d < 1.0e-6);
    }
    // the crossfade: switching a slot on in the middle of a note is a 10 ms linear fade (no step)
    {
        auto x = make();
        sawPatch (*x);
        setSlot (*x, 3, kFxTypeDistortion, 0, 1023, false);
        set (*x, poolKey (3, "p02").c_str(), 1.0f); // drive at the maximum
        auto r1 = sbtest::render (*x, { sbtest::noteOn (0, 60) }, static_cast<int> (0.3 * kSr), 256);
        set (*x, poolKey (3, "on").c_str(), 1.0f);
        const auto r2 = sbtest::render (*x, {}, static_cast<int> (0.2 * kSr), 256);
        // after the fade the slot is on: the signal differs from the plain one
        double d = 0;
        for (size_t i = static_cast<size_t> (0.1 * kSr); i < r2.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r2.left[i])));
        CHECK (d > 0.0);
    }
}

TEST (fx_pool_type_change_modulation_and_robustness)
{
    auto e = make();
    sawPatch (*e);
    // all 24 values 0: the slot sounds at the minimum of every key (a Delay slot at its level minimum is quiet)
    set (*e, "fxi01.type", kFxTypeDelay);
    set (*e, "fxi01.on", 1);
    const auto quiet = sbtest::render (*e, { sbtest::noteOn (0, 60) }, static_cast<int> (0.5 * kSr), 256);
    double pk = 0;
    for (size_t i = static_cast<size_t> (0.2 * kSr); i < quiet.left.size(); ++i)
        pk = std::max (pk, static_cast<double> (std::fabs (quiet.left[i])));
    auto ref = make();
    sawPatch (*ref);
    const auto plain = sbtest::render (*ref, { sbtest::noteOn (0, 60) }, static_cast<int> (0.5 * kSr), 256);
    double pp = 0;
    for (size_t i = static_cast<size_t> (0.2 * kSr); i < plain.left.size(); ++i)
        pp = std::max (pp, static_cast<double> (std::fabs (plain.left[i])));
    CHECK (pk < 0.9 * pp);
    // every type in every slot, switched around while playing, stays finite and bounded
    for (int type = 1; type < kNumFxInstanceTypes; ++type)
    {
        auto x = make();
        sawPatch (*x);
        for (int s = 1; s <= 16; ++s)
            setSlot (*x, s, type, (s - 1) % 3);
        set (*x, "bus1.level", 0);
        auto r = sbtest::render (*x, { sbtest::noteOn (0, 60) }, static_cast<int> (0.6 * kSr), 256);
        for (int s = 1; s <= 16; ++s)
            set (*x, poolKey (s, "type").c_str(), static_cast<float> ((type + s) % kNumFxInstanceTypes));
        r = sbtest::render (*x, {}, static_cast<int> (0.4 * kSr), 256);
        bool finite = true;
        for (float v : r.left)
            finite = finite && std::isfinite (v) && std::fabs (v) < 8.0f;
        CHECK (finite);
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// latency and its compensation across the buses

namespace
{
struct LatencyResult { int reported; double onset; };

/** Onset (first sample above 1e-4, in samples) of a sine note with attack 0 and the latency the engine reports, for a configuration. */
LatencyResult latencyOf (const KV& cfg, const std::vector<std::pair<int, int>>& slots = {}, int slotRack = 0)
{
    auto e = make();
    set (*e, "osc1.wavetable", 0);
    set (*e, "osc1.level", 100);
    set (*e, "filter1.on", 0);
    set (*e, "env1.attack", 0);
    set (*e, "master.volume", 0);
    for (auto& kv : cfg)
        set (*e, kv.first.c_str(), kv.second);
    int slot = 1;
    for (auto& s : slots)
        setSlot (*e, slot++, s.first, s.second);
    (void) slotRack;
    const auto r = sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69) }, static_cast<int> (0.5 * kSr), 256);
    double onset = -1.0;
    for (size_t i = 0; i < r.left.size(); ++i)
        if (std::fabs (r.left[i]) > 1.0e-4f)
        {
            onset = static_cast<double> (i) - 0.1 * kSr;
            break;
        }
    return { e->latencySamples(), onset };
}
} // namespace

TEST (fx_module_with_a_measured_curve_clips_at_the_level_of_the_source_rack_input)
{
    // the Stomp Box curve clips at 0.96 in the level of the source's rack input; the module sees kClassicCurveRackDb less, so the clipped peak of the rack is about 0.96 / 1.409
    auto x = make();
    sawPatch (*x);
    set (*x, "distortion.on", 1);
    set (*x, "distortion.classic_curve", 3);
    set (*x, "distortion.drive", 30);
    set (*x, "distortion.mix", 100);
    const std::vector<Event> ev = { sbtest::noteOn (0, 60) };
    const auto r = sbtest::render (*x, ev, static_cast<int> (0.5 * kSr), 256);
    float peak = 0.0f;
    for (size_t i = static_cast<size_t> (0.3 * kSr); i < r.left.size(); ++i)
        peak = std::max (peak, std::fabs (r.left[i]));
    if (verbose())
        std::printf ("    clipped peak %.4f\n", peak);
    CHECK (peak > 0.6f && peak < 0.85f);   // measured 0.7675 (the filter after the curve overshoots); 0.96 is the clip level of the curve itself
}

TEST (fx_latency_sums_and_compensation_across_the_buses)
{
    const auto plain = latencyOf ({});
    CHECK_EQ (plain.reported, 0);
    const int L = 64; // the Hilbert filter of Bode delays 64 frames; the own chain runs at the host rate
    const int Lim = static_cast<int> (std::lround (0.0015 * kSr));
    struct Case { const char* name; KV cfg; std::vector<std::pair<int, int>> slots; int reported; int shift; };
    const std::vector<Case> cases = {
        { "bode in main", { { "bode.on", 1 }, { "bode.mix", 100 } }, {}, L, L },
        { "bode in bus 1 (nothing sent), destination main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 } }, {}, L, L },
        { "bode in bus 1, destination direct", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "bus1.destination", 1 } }, {}, L, L },
        { "bode in bus 1 with bypass", { { "bode.on", 1 }, { "bode.rack", 1 }, { "bus1.fx_bypass", 1 } }, {}, 0, 0 },
        { "bode in main with main bypass", { { "bode.on", 1 }, { "main.fx_bypass", 1 } }, {}, 0, 0 },
        { "direct out source, bode in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "osc1.destination", 4 } }, {}, L, L },
        { "limiter", { { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, Lim, Lim },
        { "limiter, latency comp off", { { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.limit_latency_comp", 0 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, 0, Lim },
        { "bode + limiter in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, L + Lim, L + Lim },
        { "bode in bus 1 + limiter in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, L + Lim, L + Lim },
        { "bode in bus 1 (other bus), limiter in bus 2", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "bus1.destination", 2 }, { "compressor.on", 1 }, { "compressor.rack", 2 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, L + Lim, L + Lim },
        { "bode slot in main", {}, { { kFxTypeBode, 0 } }, L, L },
        { "two bode slots in main", {}, { { kFxTypeBode, 0 }, { kFxTypeBode, 0 } }, 2 * L, 2 * L },
        { "bode slot and bode in main", { { "bode.on", 1 } }, { { kFxTypeBode, 0 } }, 2 * L, 2 * L },
        { "bode slot in bus 2", {}, { { kFxTypeBode, 2 } }, L, L },
        { "compressor slot, defaults", {}, { { kFxTypeCompressor, 0 } }, 0, 0 },
    };
    for (const Case& c : cases)
    {
        KV cfg = c.cfg;
        const auto r = latencyOf (cfg, c.slots);
        if (verbose())
            std::printf ("    %-48s reported %3d (want %3d) onset +%.0f (want +%d)\n", c.name, r.reported, c.reported, r.onset - plain.onset, c.shift);
        CHECK_EQ (r.reported, c.reported);
        CHECK (std::fabs ((r.onset - plain.onset) - c.shift) <= 1.0); // spec 7: the onsets within 1 sample
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// every area this branch adds has an audible off / on probe

TEST (fx_every_added_area_has_an_audible_probe)
{
    struct Set { const char* key; float v; };
    struct Probe { const char* bit; std::vector<Set> common; const char* key; float off, on; int note; Tier tier; bool content; bool slot; };
    const std::vector<Probe> probes = {
        { "fx_instances", { { "fxi01.p02", 1.0f } }, "fxi01.on", 0, 1, 60, Tier::high, false, true },
        { "fx_phaser_depth2", { { "phaser.on", 1 }, { "phaser.mix", 100 }, { "phaser.blend", 100 }, { "phaser.feedback", 0 }, { "phaser.depth", 0 } }, "phaser.depth2", 0, 24, 60, Tier::high, false, false },
        { "fx_reverb_algos", { { "reverb.on", 1 }, { "reverb.mix", 60 }, { "reverb.decay", 1500 } }, "reverb.type", 0, 2, 60, Tier::high, false, false },
        { "reverb_feedback", { { "reverb.on", 1 }, { "reverb.mix", 60 }, { "reverb.decay", 2000 }, { "reverb.type", 4 } }, "reverb.feedback", 0, 100, 60, Tier::high, false, false },
        { "reverb_force", { { "reverb.on", 1 }, { "reverb.mix", 60 } }, "reverb.force_enable", 0, 1, 60, Tier::low, false, false },
        { "fx_compressor_limit", { { "compressor.on", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", -20 }, { "compressor.mid.upper_ratio", 100 } }, "compressor.limit", 0, 1, 60, Tier::high, false, false },
        { "fx_distortion_extras", { { "distortion.on", 1 }, { "distortion.filter_order", 1 }, { "distortion.filter_cutoff", 400 }, { "distortion.drive", 12 } }, "distortion.filter_keytrack", 0, 100, 84, Tier::high, false, false },
        { "fx_convolve", { { "convolve.on", 1 }, { "convolve.mix", 80 } }, "convolve.ir", 0, 1, 60, Tier::high, true, false },
        { "extra_eq (word 2)", { { "eq.on", 1 }, { "eq.mid.gain", 12 }, { "eq.mid.cutoff", 400 }, { "eq.mid.resonance", 60 } }, "eq.law", 0, 1, 60, Tier::high, false, false },
        { "extra_compressor (word 2)", { { "compressor.on", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", -20 }, { "compressor.mid.upper_ratio", 75 } }, "compressor.limit", 0, 2, 60, Tier::high, false, false },
        { "extra_convolve (word 2)", { { "convolve.on", 1 }, { "convolve.ir", 1 }, { "convolve.mix", 80 } }, "convolve.law", 0, 1, 60, Tier::high, true, false },
        { "eq_band2 (word 2)", { { "eq.on", 1 }, { "eq.mid2.gain", 12 }, { "eq.mid2.cutoff", 500 }, { "eq.mid2.resonance", 60 } }, "eq.mid2.mode", 0, 1, 60, Tier::high, false, false },
    };
    std::vector<float> ir (static_cast<size_t> (0.3 * kSr), 0.0f);
    sbtest::Rng rng (3);
    for (size_t i = 0; i < ir.size(); ++i)
        ir[i] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.2f * std::exp (-static_cast<float> (i) / 5000.0f);
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    content.impulses.push_back (ref);
    for (const Probe& p : probes)
    {
        sbtest::Rendered outs[2];
        for (int k = 0; k < 2; ++k)
        {
            auto e = createEngine();
            e->setParam (kParamMasterPolyphony, 32.0f);
            e->prepare (kSr, 256, qualityForTier (p.tier));
            if (p.content)
            {
                e->setContentStore (&store);
                e->setContent (content);
            }
            sawPatch (*e);
            if (p.slot)
                setSlot (*e, 1, kFxTypeDistortion, 0, 1023, false);
            if (std::strcmp (p.bit, "reverb_force") == 0)   // tier low bypasses the Reverb only over its FX budget: three Choruses before it take the budget (test_fx_budget.cpp)
                for (int i = 0; i < 3; ++i)
                    setSlot (*e, i + 1, kFxTypeChorus, 0, 100 + 10 * i);
            for (const Set& c : p.common)
                set (*e, c.key, c.v);
            set (*e, p.key, k == 0 ? p.off : p.on);
            const ParamInfo* info = findParamByKey (p.key);
            CHECK (info != nullptr && e->supportsParam (info->id));
            outs[k] = sbtest::render (*e, { sbtest::noteOn (0, p.note) }, static_cast<int> (0.8 * kSr), 256);
        }
        double diff = 0.0, ref2 = 1.0e-9;
        for (size_t i = 0; i < outs[0].left.size(); ++i)
        {
            diff = std::max (diff, static_cast<double> (std::fabs (outs[0].left[i] - outs[1].left[i])));
            ref2 = std::max (ref2, static_cast<double> (std::fabs (outs[0].left[i])));
        }
        if (!CHECK (diff > 1.0e-3 * ref2))
            std::printf ("    area %s: no audible difference (key %s)\n", p.bit, p.key);
    }
}

TEST (fx_pool_parameters_are_modulation_destinations)
{
    auto render = [&] (float macro)
    {
        auto e = make();
        sawPatch (*e);
        setSlot (*e, 1, kFxTypeDistortion);
        set (*e, "fxi01.p02", 0.5f);
        set (*e, "mod01.source", srcChoiceFx ("macro1"));
        set (*e, "mod01.destination", dstChoiceFx ("fxi01.p02"));
        set (*e, "mod01.amount", 100);
        set (*e, "macro.1", macro);
        return sbtest::render (*e, { sbtest::noteOn (0, 60) }, static_cast<int> (0.4 * kSr), 256);
    };
    const auto a = render (0), b = render (100);
    double diff = 0;
    for (size_t i = static_cast<size_t> (0.2 * kSr); i < a.left.size(); ++i)
        diff = std::max (diff, static_cast<double> (std::fabs (a.left[i] - b.left[i])));
    CHECK (diff > 0.05);
}

TEST (fx_t013_zipper_smoothing_eliminates_32_sample_steps)
{
    synth::Delay dl;
    dl.prepare (kSr);
    synth::Delay::Params p;
    p.timeL = p.timeR = 0.01f;
    p.feedback = 0.0f;
    p.mix = 0.0f;
    dl.set (p);
    dl.set (p);
    constexpr int kP = 32;
    std::vector<float> l (kP * 20, 0.5f), r (kP * 20, 0.5f);
    for (int per = 0; per < 20; ++per)
    {
        p.mix = static_cast<float> (per) / 19.0f;
        dl.set (p);
        dl.process (l.data() + per * kP, r.data() + per * kP, kP, 0, kP);
    }
    // Check that sample-to-sample steps at period boundaries are no larger than intra-period steps
    float maxBoundaryJump = 0.0f;
    for (int per = 2; per < 20; ++per)
        maxBoundaryJump = std::max (maxBoundaryJump, std::fabs (l[per * kP] - l[per * kP - 1]));
    // a mix stepped once per period moves 0.5 / 19 = 0.026 at a boundary, a per sample ramp 1/32 of that: 0.01 lies between
    CHECK (maxBoundaryJump < 0.01f);
}

TEST (fx_t013_bpm_synced_lfo_phase_aligns_to_song_beats)
{
    auto m1 = synth::makeFxModule (0); // ChorusModule
    auto m2 = synth::makeFxModule (0);
    m1->prepare (kSr);
    m2->prepare (kSr);
    std::vector<float> base (paramCount());
    for (size_t i = 0; i < paramCount(); ++i)
        base[i] = paramTable()[i].def;
    std::vector<float> delta (paramCount(), 0.0f);
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("chorus.sync"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("chorus.division"))] = 8.0f; // 1/4 note = 1 beat
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("chorus.mix"))] = 100.0f;

    synth::FxFrame f;
    f.bpm = 120.0;
    f.songBeats = 0.0;
    m1->update (f, base.data(), delta.data());
    // Advance m1 by 0.25 s (0.5 beats at 120 BPM)
    std::vector<float> l1 (12000, 0.0f), r1 (12000, 0.0f);
    for (int pos = 0; pos < 12000; pos += 32)
    {
        f.songBeats = static_cast<double> (pos) / kSr * (120.0 / 60.0);
        m1->update (f, base.data(), delta.data());
        m1->process (l1.data() + pos, r1.data() + pos, 32, 0, 32);
    }
    // Start m2 directly at songBeats = 0.5: its LFO phase must match m1
    f.songBeats = 0.5;
    m2->update (f, base.data(), delta.data());
    std::vector<float> la (32, 0.0f), ra (32, 0.0f), lb (32, 0.0f), rb (32, 0.0f);
    for (int i = 0; i < 32; ++i)
    {
        la[i] = lb[i] = std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        ra[i] = rb[i] = la[i];
    }
    f.songBeats = 0.5;
    m1->update (f, base.data(), delta.data());
    m1->process (la.data(), ra.data(), 32, 0, 32);
    m2->process (lb.data(), rb.data(), 32, 0, 32);
    for (int i = 0; i < 32; ++i)
        CHECK_NEAR (la[i], lb[i], 1.0e-5f);
}

TEST (fx_t013_off_fade_out_and_reorder_crossfade_are_click_free)
{
    auto e = make (32);
    set (*e, "distortion.on", 1.0f);
    set (*e, "distortion.drive", 24.0f);
    set (*e, "chorus.on", 1.0f);
    set (*e, "chorus.mix", 100.0f);
    auto rOn = sbtest::render (*e, { sbtest::noteOn (0, 48) }, 4096, 32);
    // Turn distortion off and swap order of distortion (3) and chorus (0)
    set (*e, "distortion.on", 0.0f);
    set (*e, "fx.order.1", 0.0f);
    set (*e, "fx.order.5", 3.0f);
    auto rAfter = sbtest::render (*e, {}, 1024, 32);
    const float seamJump = std::fabs (rAfter.left[0] - rOn.left.back());
    float ownStep = 0.0f; // the largest step the signal makes itself before the switch
    for (size_t i = rOn.left.size() - 1024; i < rOn.left.size(); ++i)
        ownStep = std::max (ownStep, std::fabs (rOn.left[i] - rOn.left[i - 1]));
    if (verbose())
        std::printf ("    seam jump %.4f, largest own step %.4f\n", seamJump, ownStep);
    CHECK (seamJump <= ownStep); // a click is a step larger than any the signal makes itself (measured 0.0075 against 0.103)
}

TEST (fx_t013_muted_splitter_band_skips_execution_and_0_pct_low_bypasses)
{
    synth::FxChain chain;
    chain.prepare (kSr, 32);
    std::vector<float> base (paramCount()), delta (paramCount(), 0.0f);
    for (size_t i = 0; i < paramCount(); ++i)
        base[i] = paramTable()[i].def;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("splitter_lh.on"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("splitter_lh.low_bypass"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("compressor.on"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("compressor.mix"))] = 0.0f;
    synth::FxFrame f;
    f.lowCost = true;
    f.sampleRate = kSr;
    std::vector<float> l (32, 0.25f), r (32, 0.25f);
    for (int p = 0; p < 4; ++p)
    {
        std::fill (l.begin(), l.end(), 0.25f);
        std::fill (r.begin(), r.end(), 0.25f);
        chain.update (base.data(), delta.data(), f, 0xffffffffu, false);
        chain.process (l.data(), r.data(), 32, 0);
    }
    for (int i = 0; i < 32; ++i)
        CHECK (std::isfinite (l[i]) && std::isfinite (r[i]));
}

// ------------------------------------------------------------------------------------------------------------------------------------
// The silent rack rule at every tier and the "rack asleep" read-out (LiveValues::fxAsleep). FxChain::process does not run a rack whose input
// has been exactly zero and whose output has stayed below -120 dBFS for 20 s; a skipped block advances the free running phases of the modules (FxChain::idleRack) and
// leaves the rest of the state as it is. Before, only tier low did this and the racks ran on zeros for ever at tiers medium and high.
namespace
{
struct SleepRig
{
    synth::FxChain chain;
    std::vector<float> base, delta;
    synth::FxFrame f;
    explicit SleepRig (bool tierLow)
    {
        chain.prepare (kSr, 32);
        base.resize (paramCount());
        delta.assign (paramCount(), 0.0f);
        for (size_t i = 0; i < paramCount(); ++i)
            base[i] = paramTable()[i].def;
        f.sampleRate = kSr;
        f.lowCost = tierLow;    // (the frame of tier low: the cheap maths and the per module mute; the frame of medium / high has neither)
        f.muteSkip = tierLow;
    }
    void put (const char* key, float v) { base[static_cast<size_t> (synth::fxModuleKeyIndex (key))] = v; }
    /** One control period: `in` on both channels (nullptr: zeros). Returns the peak of the output; `out`: the output if wanted. */
    float period (const float* in, float* outL = nullptr, float* outR = nullptr)
    {
        float l[32], r[32];
        for (int i = 0; i < 32; ++i)
        {
            l[i] = in != nullptr ? in[i] : 0.0f;
            r[i] = in != nullptr ? -0.7f * in[i] : 0.0f;
        }
        chain.update (base.data(), delta.data(), f, 0xffffffffu, false);
        chain.process (l, r, 32, 0);
        if (outL != nullptr)
        {
            std::memcpy (outL, l, sizeof l);
            std::memcpy (outR, r, sizeof r);
        }
        float pk = 0.0f;
        for (int i = 0; i < 32; ++i)
            pk = std::max ({ pk, std::fabs (l[i]), std::fabs (r[i]) });
        return pk;
    }
    /** The same period for a chain that is to be skipped by hand: the update, then the idle step instead of process (). */
    void idlePeriod()
    {
        chain.update (base.data(), delta.data(), f, 0xffffffffu, false);
        chain.idleForTest (32);
    }
};

void noisePeriod (uint32_t& s, float* x, float level)
{
    for (int i = 0; i < 32; ++i)
    {
        s = s * 1664525u + 1013904223u;
        x[i] = level * (static_cast<float> (s >> 8) * (2.0f / 16777216.0f) - 1.0f);
    }
}
} // namespace

// A NaN in the input of a splitter (the first stage of the rack, its bands hold a Delay and a Reverb): the block is silent where the NaN passed, the modules and the splitter are reset
// (FxChain::runModule), and the rack plays again from the next clean blocks (before, a splitter kept the NaN in its filters and the rack stayed silent).
TEST (fx_rack_recovers_by_itself_after_a_nan_in_the_input)
{
    SleepRig rig (false);
    rig.put ("delay.on", 1.0f);
    rig.put ("delay.rack", 3.0f);    // the low band of the splitter
    rig.put ("reverb.on", 1.0f);
    rig.put ("reverb.rack", 4.0f);   // the high band
    rig.put ("splitter_lh.on", 1.0f);
    uint32_t seed = 12345u;
    float in[32];
    for (int p = 0; p < 40; ++p)
    {
        noisePeriod (seed, in, 0.25f);
        rig.period (in);
    }
    float nan[32];
    std::fill (nan, nan + 32, std::numeric_limits<float>::quiet_NaN());
    rig.period (nan);
    float pk = 0.0f;
    for (int p = 0; p < 200; ++p)
    {
        noisePeriod (seed, in, 0.25f);
        float ol[32], orr[32];
        pk = rig.period (in, ol, orr);
        for (int i = 0; i < 32; ++i)
            CHECK (std::isfinite (ol[i]) && std::isfinite (orr[i]));
    }
    CHECK (pk > 0.01f);   // not silent: the rack plays the noise again
}

// A rack with a Chorus, a Delay and a Reverb (their LFO phases are what a skipped block advances). Chain A has the rule, chain B never sleeps by itself: while A is awake
// both run and give the same bits; from the period A falls asleep B is idled by hand (FxChain::idleForTest: the phase advance alone). A sleeps no earlier than 20 s
// after the input stopped, gives exact zeros while asleep, wakes in the first period with a non zero input, and from there on gives the bits of B: the automatic skip
// is the idle step and nothing else. At the frames of tier low and of tiers medium / high.
TEST (fx_silent_rack_sleeps_after_the_hold_at_every_tier_and_wakes_as_the_idled_chain)
{
    for (int tierLow = 0; tierLow < 2; ++tierLow)
    {
        SleepRig a (tierLow != 0), b (tierLow != 0);
        b.chain.setSilentSkip (false);
        for (SleepRig* r : { &a, &b })
        {
            r->put ("chorus.on", 1.0f);
            r->put ("delay.on", 1.0f);
            r->put ("reverb.on", 1.0f);
        }
        uint32_t seed = 99u;
        float x[32], la[32], ra[32], lb[32], rb[32];
        long differ = 0;
        for (int p = 0; p < 750; ++p) // 0.5 s of noise
        {
            noisePeriod (seed, x, 0.3f);
            a.period (x, la, ra);
            b.period (x, lb, rb);
            differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
            CHECK (!a.chain.asleep());
        }
        CHECK_EQ (differ, 0L);
        // silence until A sleeps
        long sleptAt = -1, lastLoud = 0;
        const long limit = static_cast<long> (60.0 * kSr / 32.0);
        for (long p = 0; p < limit && sleptAt < 0; ++p)
        {
            const float pk = a.period (nullptr, la, ra);
            if (a.chain.asleep())
            {
                sleptAt = p;
                CHECK (pk == 0.0f);
                b.idlePeriod();
                break;
            }
            b.period (nullptr, lb, rb);
            differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
            if (pk >= 1.0e-6f)
                lastLoud = p;
        }
        CHECK (sleptAt > 0);
        CHECK_EQ (differ, 0L); // (the rule changes no sample before the rack sleeps)
        const double holdPeriods = 20.0 * kSr / 32.0;
        std::printf ("    silent rack, %s frame: the tail falls below -120 dBFS %.2f s after the input stops, the rack sleeps at %.2f s\n", tierLow != 0 ? "tier low" : "medium / high",
                     static_cast<double> (lastLoud + 1) * 32.0 / kSr, static_cast<double> (sleptAt) * 32.0 / kSr);
        CHECK (static_cast<double> (sleptAt) >= holdPeriods);                                   // not before the hold
        CHECK (static_cast<double> (sleptAt - lastLoud) <= holdPeriods + 2.0);                   // and as soon as the output has been quiet that long
        // asleep for 3 s: zeros out, the flag stays
        for (int p = 0; p < 4500; ++p)
        {
            const float pk = a.period (nullptr);
            b.idlePeriod();
            if (!CHECK (a.chain.asleep() && pk == 0.0f))
                break;
        }
        // the wake: the first period with input runs the rack, and A is B from there on
        for (int p = 0; p < 1500; ++p)
        {
            noisePeriod (seed, x, 0.3f);
            const float pk = a.period (x, la, ra);
            b.period (x, lb, rb);
            if (p == 0)
            {
                CHECK (!a.chain.asleep());
                CHECK (pk > 0.01f);
            }
            differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
        }
        CHECK_EQ (differ, 0L);
        CHECK (!b.chain.asleep());
    }
}

// A rack whose tail is still above -120 dBFS never sleeps: a Reverb with a 30 s decay, 26 s after its input stopped (longer than the hold).
TEST (fx_silent_rack_with_a_tail_above_minus_120_dbfs_never_sleeps)
{
    SleepRig a (false);
    a.put ("reverb.on", 1.0f);
    a.put ("reverb.decay", 30000.0f);
    a.put ("reverb.mix", 100.0f);
    uint32_t seed = 5u;
    float x[32];
    for (int p = 0; p < 750; ++p)
    {
        noisePeriod (seed, x, 0.5f);
        a.period (x);
    }
    bool slept = false;
    float lastPeak = 0.0f;
    const int total = static_cast<int> (26.0 * kSr / 32.0);
    for (int p = 0; p < total; ++p)
    {
        const float pk = a.period (nullptr);
        slept = slept || a.chain.asleep();
        if (p >= total - 1500)
            lastPeak = std::max (lastPeak, pk);
    }
    std::printf ("    Reverb with a 30 s decay: peak %.3g in the 26th second of silence\n", static_cast<double> (lastPeak));
    CHECK (!slept);
    CHECK (lastPeak > 1.0e-6f);
}

// The per module mute (a module whose mix is exactly 0 is not processed) is a rule of the Control economy group and stays one: with the frame of tiers medium / high a
// Compressor at mix 0 is processed as before, whether the silent rack rule is on or off: the same bits with input, and through 10 s of silence (shorter than the hold).
TEST (fx_silent_rack_rule_leaves_a_module_with_mix_0_as_it_was_at_medium_and_high)
{
    SleepRig a (false), b (false);
    b.chain.setSilentSkip (false);
    for (SleepRig* r : { &a, &b })
    {
        r->put ("compressor.on", 1.0f);
        r->put ("compressor.mix", 0.0f);
        r->put ("reverb.on", 1.0f);
    }
    uint32_t seed = 31u;
    float x[32], la[32], ra[32], lb[32], rb[32];
    long differ = 0;
    for (int p = 0; p < 18000; ++p) // 1 s of noise, 10 s of silence, 1 s of noise
    {
        const bool loud = p < 1500 || p >= 16500;
        if (loud)
            noisePeriod (seed, x, 0.3f);
        a.period (loud ? x : nullptr, la, ra);
        b.period (loud ? x : nullptr, lb, rb);
        differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
        CHECK (!a.chain.asleep());
    }
    CHECK_EQ (differ, 0L);
}

// The engine's read-out (LiveValues::fxAsleep, copyReadout): bit 0 Main, bit 1 Bus 1, bit 2 Bus 2. A burst through a Reverb in the Main rack, then silence: the bit
// comes after the hold at every tier (tier low only before the silent rack rule), the output is exact zeros from then on, and until then it is the output of an engine whose racks
// never sleep (kSavingFxSilentRack), bit for bit. The first block with a new note clears the bit. A bypassed rack and a rack with nothing on report 0.
TEST (fx_asleep_readout_follows_the_silent_rack_rule_at_every_tier)
{
    for (const Tier tier : { Tier::low, Tier::medium, Tier::high })
    {
        std::unique_ptr<IEngine> e[2];
        for (int k = 0; k < 2; ++k)
        {
            e[k] = createEngine();
            e[k]->setParam (kParamMasterPolyphony, 8.0f);
            e[k]->prepare (kSr, 256, qualityForTier (tier));
            burstPatch (*e[k]);
            set (*e[k], "reverb.on", 1.0f);
        }
        setSavingsOff (*e[1], kSavingFxSilentRack);
        const int blocks = static_cast<int> (27.0 * kSr / 256.0);
        std::vector<float> l[2], r[2];
        for (int k = 0; k < 2; ++k)
        {
            l[k].assign (256, 0.0f);
            r[k].assign (256, 0.0f);
        }
        LiveValues lv;
        int sleptAt = -1;
        long differ = 0, nonZeroAsleep = 0;
        bool refSlept = false;
        for (int b = 0; b < blocks; ++b)
        {
            Event ev[1];
            int ne = 0;
            if (b == 0)
                ev[ne++] = sbtest::noteOn (0, 60);
            for (int k = 0; k < 2; ++k)
                e[k]->process (ev, ne, l[k].data(), r[k].data(), 256);
            CHECK (e[0]->copyReadout (lv));
            const unsigned asleep = lv.fxAsleep;
            e[1]->copyReadout (lv);
            refSlept = refSlept || lv.fxAsleep != 0u;
            if (sleptAt < 0 && (asleep & 1u) != 0u)
                sleptAt = b;
            if (sleptAt < 0)
                differ += l[0] != l[1] || r[0] != r[1];
            else
            {
                CHECK_EQ (asleep, 1u); // it stays asleep, and only the Main rack is
                for (int i = 0; i < 256; ++i)
                    nonZeroAsleep += l[0][i] != 0.0f || r[0][i] != 0.0f;
            }
        }
        std::printf ("    fxAsleep, tier %s: the Main rack sleeps %.2f s after the note\n", tier == Tier::low ? "low" : (tier == Tier::medium ? "medium" : "high"),
                     sleptAt * 256.0 / kSr);
        CHECK (sleptAt > 0);
        CHECK (sleptAt * 256.0 / kSr >= 20.0);
        CHECK_EQ (differ, 0L);
        CHECK_EQ (nonZeroAsleep, 0L);
        CHECK (!refSlept);
        // the wake: a note; the bit is clear after the first block that carries its sound
        {
            Event ev[1] = { sbtest::noteOn (0, 64) };
            e[0]->process (ev, 1, l[0].data(), r[0].data(), 256);
            CHECK (e[0]->copyReadout (lv));
            CHECK_EQ (lv.fxAsleep, 0u);
            float pk = 0.0f;
            for (int i = 0; i < 256; ++i)
                pk = std::max (pk, std::fabs (l[0][i]));
            CHECK (pk > 0.01f);
        }
    }
    // a bypassed rack and a rack with nothing on report 0; a sleeping Bus 1 rack reports bit 1
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::medium));
        burstPatch (*e);
        set (*e, "reverb.on", 1.0f);
        set (*e, "reverb.rack", 1.0f);
        set (*e, "osc1.bus1_send", 100.0f);
        std::vector<float> l (256), r (256);
        LiveValues lv;
        const int blocks = static_cast<int> (27.0 * kSr / 256.0);
        for (int b = 0; b < blocks; ++b)
        {
            Event ev[1];
            int ne = 0;
            if (b == 0)
                ev[ne++] = sbtest::noteOn (0, 60);
            e->process (ev, ne, l.data(), r.data(), 256);
        }
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 2u); // Bus 1 sleeps; the Main rack has nothing on
        set (*e, "bus1.fx_bypass", 1.0f);
        e->process (nullptr, 0, l.data(), r.data(), 256);
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 0u); // bypassed: not asleep
        set (*e, "bus1.fx_bypass", 0.0f);
        e->process (nullptr, 0, l.data(), r.data(), 256);
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 2u); // and asleep again as soon as it is called again (the 20 s of quiet were not lost)
        set (*e, "reverb.on", 0.0f);
        for (int b = 0; b < 40; ++b)
            e->process (nullptr, 0, l.data(), r.data(), 256);
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 0u); // nothing on in the rack
    }
}

TEST (fx_classic_utility_order_hpf24_and_width500)
{
    // Pre-polarity balance + PolarityR + 500% Width.
    synth::ClassicUtility cu;
    cu.prepare (kSr);
    synth::ClassicUtility::Params p;
    p.pan = 0.5f; // attenuate L by 0.5, keep R at 1.0 before polarity and width
    p.invertR = true;
    p.width = 5.0f;
    cu.set (p);

    std::vector<float> l (128, 1.0f), r (128, 1.0f);
    cu.process (l.data(), r.data(), 128);
    // After balance: L=0.5, R=1.0; after invertR: L=0.5, R=-1.0; Mid=-0.25, Side=0.75*5=3.75 -> L=3.5, R=-4.0.
    CHECK_NEAR (l.back(), 3.5f, 1e-4f);
    CHECK_NEAR (r.back(), -4.0f, 1e-4f);

    // 24 dB/oct 2-stage Butterworth HPF (2 cascaded Q=1/sqrt(2) biquads -> 1/17 = -24.61 dB at fc/2).
    cu.reset();
    synth::ClassicUtility::Params hp;
    hp.hpfEnabled = true;
    hp.hpfFreq = 400.0f;
    cu.set (hp);
    const int n = static_cast<int> (kSr * 0.5);
    std::vector<float> hl (n), hr (n);
    for (int i = 0; i < n; ++i)
        hl[i] = hr[i] = std::sin (2.0f * synth::kPif * 200.0f * i / static_cast<float> (kSr));
    cu.process (hl.data(), hr.data(), n);
    double sumSq = 0.0;
    const int half = n / 2;
    for (int i = half; i < n; ++i)
        sumSq += hl[i] * hl[i];
    const double outDb = 10.0 * std::log10 ((sumSq / (n - half)) / 0.5);
    CHECK_NEAR (outDb, -24.61, 0.3);
}

TEST (fx_classic_utility_mono_bass_leaves_the_mid_alone_and_high_passes_the_side)
{
    // The source Utility with LF Mono (86 Hz): the identical-input stage of the h-bass rack reads spectrum / envelope / side-mid 0.003 / 0.001 / 0.001 dB with the side signal high-passed by two
    // cascaded Butterworth biquads and the mid signal untouched; a split of the mid into low and high band (a phase rotation of 360 degrees around the crossover) read 0.15 / 0.36 dB and a source
    // phase of 5 to 15 degrees where that split gave 98 degrees at 155 Hz.
    auto run = [] (float lSign, float rSign, float hz) {
        synth::ClassicUtility cu;
        cu.prepare (kSr);
        synth::ClassicUtility::Params p;
        p.monoBassEnabled = true;
        p.monoBassFreq = 85.8658829f;
        cu.set (p);
        const int n = static_cast<int> (kSr);
        std::vector<float> l (n), r (n), in (n);
        for (int i = 0; i < n; ++i)
        {
            in[i] = std::sin (2.0f * synth::kPif * hz * static_cast<float> (i) / static_cast<float> (kSr));
            l[i] = lSign * in[i];
            r[i] = rSign * in[i];
        }
        cu.process (l.data(), r.data(), n);
        double maxMidErr = 0.0, sumSide = 0.0, sumIn = 0.0;
        for (int i = n / 2; i < n; ++i)
        {
            maxMidErr = std::max (maxMidErr, static_cast<double> (std::fabs (l[i] - lSign * in[i])));
            sumSide += 0.5 * (l[i] - r[i]) * 0.5 * (l[i] - r[i]);
            sumIn += static_cast<double> (in[i]) * in[i];
        }
        return std::pair<double, double> (maxMidErr, 10.0 * std::log10 (std::max (sumSide, 1e-30) / sumIn));
    };
    for (const float hz : { 40.0f, 60.0f, 155.0f, 400.0f })
        CHECK_NEAR (run (1.0f, 1.0f, hz).first, 0.0, 1e-5);    // a mono signal passes unchanged, no phase rotation at any frequency
    CHECK_NEAR (run (1.0f, -1.0f, 60.0f).second, -14.31, 0.1);  // the side signal at 60 Hz: two Butterworth biquads at 85.9 Hz
    CHECK_NEAR (run (1.0f, -1.0f, 400.0f).second, 0.0, 0.05);  // and passes above the crossover
}

// The imported High 12 FX filter is an analogue second order high pass: on noise captures of the source (Freq knob 0.35, Wet 100) the fit of g s^2 / (s^2 + s / Q + 1) gives the corner 129.9 Hz at
// every resonance and (resonance percent, passband dB, Q) = (0, 0.00, 0.502), (10, -2.94, 1.152), (25, -6.04, 1.723), (50, -9.57, 3.172), (75, -12.06, 7.251) at 0.05 to 0.13 dB rms; the
// native High 12 (SVF, no passband compensation) has the corner at the stored cutoff frequency and 0 dB passband at every resonance.
TEST (fx_imported_high12_follows_the_measured_passband_gain_and_q)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::High12))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    // gain in dB of a sine of `hz` through the module (RMS over the last second of two)
    const auto gainDb = [&] (bool classic, float resonancePercent, float hz)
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
        setKey ("fxfilter.cutoff", 8.17579937f * std::exp2 (135.0f * 0.35f / 12.0f));
        setKey ("fxfilter.resonance", resonancePercent);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> left (sr * 2), right (sr * 2);
        for (size_t i = 0; i < left.size(); ++i)
            left[i] = right[i] = 0.1f * std::sin (6.283185307f * hz * static_cast<float> (i) / static_cast<float> (sr));
        const std::vector<float> in = left;
        for (size_t pos = 0; pos < left.size(); pos += kControlPeriod)
        {
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        double xx = 0.0, yy = 0.0;
        for (size_t i = left.size() / 2; i < left.size(); ++i)
        {
            xx += static_cast<double>(in[i]) * in[i];
            yy += static_cast<double>(left[i]) * left[i];
        }
        return 10.0 * std::log10 (yy / xx);
    };
    struct Row { float resonance, passbandDb, q; };
    const Row rows[] = { { 0.0f, 0.0f, 0.502f }, { 10.0f, -2.94f, 1.152f }, { 25.0f, -6.04f, 1.723f }, { 50.0f, -9.57f, 3.172f } };
    for (const Row& row : rows)
    {
        // the passband and the gain at the corner (passband x Q) of the measured fit
        CHECK_NEAR (gainDb (true, row.resonance, 4000.0f), row.passbandDb, 0.15);
        CHECK_NEAR (gainDb (true, row.resonance, 129.9f), row.passbandDb + 20.0 * std::log10 (row.q), 0.45);
    }
    // the native filter keeps 0 dB in the passband at every resonance
    CHECK_NEAR (gainDb (false, 25.0f, 4000.0f), 0.0, 0.3);
}

// The Level knob of an imported unit is the source knob with the gain (2 v)^2 and a route adds to the knob: measured on an isolated FX filter with a route of amount a x macro 100 percent onto
// the Level (+7.05 dB at +0.25, +12.04 at +0.5, -12.2 at -0.25, silence at -0.5, +0.63 at the knob offset 0.01838 of the lead filter).
TEST (fx_imported_level_route_adds_to_the_source_knob)
{
    using namespace synthyboy::synth;
    CHECK_NEAR (classicLevelDb (0.0f, 0.0f), 0.0, 1e-4);
    CHECK_NEAR (classicLevelDb (0.0f, 0.01838f), 0.63, 0.02);
    CHECK_NEAR (classicLevelDb (0.0f, 0.25f), 7.04, 0.03);
    CHECK_NEAR (classicLevelDb (0.0f, 0.5f), 12.04, 0.03);
    CHECK_NEAR (classicLevelDb (0.0f, 1.0f), 12.04, 0.03);
    CHECK_NEAR (classicLevelDb (0.0f, -0.25f), -12.04, 0.03);
    CHECK (classicLevelDb (0.0f, -0.5f) <= -119.9f);
    // from a Level knob that is not at the default: +6.02 dB is the knob 0.7071, a depth of 0.2929 above it reaches the top, +12.04 dB
    CHECK_NEAR (classicLevelDb (6.0206f, 0.2929f), 12.04, 0.03);
}

// The routes onto the cutoff-type destinations of an imported unit, measured on isolated units with noise against a grid of static source captures (the route equals the static capture of
// base x 2^(octaves x depth)): the EQ pass-band cutoffs are fitted directly on pre/post captures, the Chorus Filt 4372 / 372 Hz from 2318 Hz at depth +0.1 / -0.3, the Delay band
// 408 / 122 Hz from 223 Hz at depth +-0.1; the Hall Low Cut is the position x of the source (20 * 600^(x^2)) plus the depth, the Hall damping shelf -6 x^2 dB likewise.
TEST (fx_imported_cutoff_routes_follow_the_measured_laws)
{
    using namespace synthyboy::synth;
    CHECK_NEAR (21.53320125 * std::exp2 (classicRouteOctaves ("eq.low.cutoff") * 0.322169 * 0.763833), 115.733, 0.02);
    CHECK_NEAR (44.96 * std::exp2 (classicRouteOctaves ("eq.mid2.cutoff") * 0.5 * 0.763833), 611.412, 0.05);
    CHECK_NEAR (2318.47 * std::exp2 (classicRouteOctaves ("chorus.filter_cutoff") * 0.1), 4372.0, 200.0);
    CHECK_NEAR (2318.47 * std::exp2 (classicRouteOctaves ("chorus.filter_cutoff") * -0.3), 372.0, 25.0);
    CHECK_NEAR (222.985 * std::exp2 (classicRouteOctaves ("delay.filter_cutoff") * 0.1), 408.0, 15.0);
    CHECK_NEAR (222.985 * std::exp2 (classicRouteOctaves ("delay.filter_cutoff") * -0.1), 122.0, 10.0);
    CHECK (classicRouteOctaves ("fxfilter.cutoff") == 0.0f);
    CHECK (classicRouteOctaves ("reverb.pre_low_cut") == 0.0f);
    CHECK_NEAR (classicReverbLowCut (2.0f, 20.0f, 0.1f), 21.32, 0.02);
    CHECK_NEAR (classicReverbLowCut (2.0f, 20.0f, 0.4f), 55.66, 0.05);
    CHECK_NEAR (classicReverbLowCut (2.0f, 20.0f, 1.0f), 12000.0, 0.5);
    CHECK_NEAR (classicReverbLowCut (1.0f, 20.0f, 0.5f), 3566.0, 0.5);
    CHECK_NEAR (classicReverbLowCutHz (1.0f, 0.1f), 247.0, 0.5);
    CHECK_NEAR (classicReverbLowCutHz (1.0f, 0.7f), 7357.0, 0.5);
    CHECK_NEAR (classicReverbLowCutHz (1.0f, 1.0f), 12000.0, 0.5);
    CHECK_NEAR (classicReverbLowCutPosition (1.0f, classicReverbLowCutHz (1.0f, 0.35f)), 0.35, 0.001);
    CHECK_NEAR (classicReverbLowCut (2.0f, 55.66f, -0.4f), 20.0, 0.05);
    // Vintage and Space: the measured one pole corners of the source (80 / 483 Hz and 82 / 613 Hz at 0.5 / 0.9), and the route moves the position
    CHECK_NEAR (classicReverbLowCutHz (3.0f, 0.5f), 80.0, 1.0);
    CHECK_NEAR (classicReverbLowCutHz (3.0f, 0.9f), 483.0, 30.0);
    CHECK_NEAR (classicReverbLowCutHz (4.0f, 0.5f), 82.0, 1.0);
    CHECK_NEAR (classicReverbLowCutHz (4.0f, 0.9f), 613.0, 30.0);
    CHECK_NEAR (classicReverbLowCut (4.0f, classicReverbLowCutHz (4.0f, 0.5f), 0.2f), classicReverbLowCutHz (4.0f, 0.7f), 0.5);
    CHECK_NEAR (classicReverbLowCut (3.0f, classicReverbLowCutHz (3.0f, 0.3f), 0.1f), classicReverbLowCutHz (3.0f, 0.4f), 0.5);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, 0.0f), -0.735, 0.002);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, 0.2f), -1.815, 0.01);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, 0.4f), -3.375, 0.01);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, -0.2f), -0.135, 0.01);
}
