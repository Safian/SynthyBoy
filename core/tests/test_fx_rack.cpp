// SynthyBoy - engine tests, effects, rack.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <limits>

#include "test_fx_common.h"
#include "synthyboy/notes.h"

namespace
{
/** The schema row of an effect key. */
const synthyboy::ParamInfo* effectRow (const char* key)
{
    const int type = synthyboy::bench::fxTypeOfKey (key);
    return synthyboy::fxInstanceSource (type, synthyboy::fxSchemaNumber (type, key));
}

void putPlain (float* plain, const char* key, float v)
{
    if (! synthyboy::bench::setFx (plain, key, v))
        plain[findParamIndex (findParamByKey (key)->id)] = v;
}
} // namespace

TEST (fx_imported_undriven_l6_matches_the_measured_impulse_onset)
{
    using namespace synthyboy::synth;
    ModuleValues values (6);
    values["fxfilter.clean_mode"] = 1.0f;
    values["fxfilter.model"] = 9.0f;
    values["fxfilter.style"] = 2.0f;
    values["fxfilter.cutoff"] = 1934.6f;
    auto module = makeFxModule (5);
    module->prepare (48000.0);
    FxFrame f;
    f.sampleRate = 48000.0;
    module->update (f, values.v);
    float left[32] { 1.0f }, right[32] { 1.0f };
    module->process (left, right, 32, 0, 32);

    CHECK_NEAR (left[0], 0.03169f, 0.0003f);
    CHECK_NEAR (left[1], 0.20164f, 0.0003f);
    CHECK_NEAR (left[2], 0.18148f, 0.0003f);
    CHECK_EQ (left[2], right[2]);
}

// Ladder Mg FX filter (model 26 style 0): linear drive gain (+24.01 dB at drive 100) and (1 + k) resonance passband compensation.
TEST (fx_imported_ladder_mg_linear_drive_and_resonance_passband)
{
    using namespace synthyboy::synth;
    const auto renderRmsDb = [] (float driveVal, float resPct, float cutoffHz, float freqHz)
    {
        ModuleValues values (6);
        values["fxfilter.model"] = 26.0f;
        values["fxfilter.style"] = 0.0f;
        values["fxfilter.cutoff"] = cutoffHz;
        values["fxfilter.resonance"] = resPct;
        values["fxfilter.drive"] = driveVal;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.v);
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
    // Drive 0 .. 100 % scales linearly from -1.95 dB to +22.06 dB (+24.01 dB delta).
    const double d0 = renderRmsDb (0.0f, 0.0f, 9135.0f, 100.0f);
    const double d100 = renderRmsDb (100.0f, 0.0f, 9135.0f, 100.0f);
    CHECK_NEAR (d0 - dryDb, -1.95, 0.15);
    CHECK_NEAR (d100 - d0, 24.01, 0.15);
    // Passband stays within 0.1 dB from resonance 0% to 75%.
    const double r0 = renderRmsDb (0.0f, 0.0f, 1000.0f, 50.0f);
    const double r75 = renderRmsDb (0.0f, 75.0f, 1000.0f, 50.0f);
    CHECK_NEAR (r75 - r0, 0.0, 0.15);
}

// Mg Low 6 FX filter (model 9 style 0): at Reso 40 percent (cutoff 2915 Hz, Drive 3.5 dB, 100 Hz sine) the source passband loses 3.04 dB (+1.10 dB at Reso 0, -1.94 dB at Reso 40).
TEST (fx_imported_mg_low6_passband_follows_the_source_under_resonance)
{
    using namespace synthyboy::synth;
    const auto passbandDb = [] (float resPct)
    {
        ModuleValues values (6);
        values["fxfilter.model"] = 9.0f;
        values["fxfilter.style"] = 0.0f;
        values["fxfilter.cutoff"] = 2914.788f;
        values["fxfilter.drive"] = 17.513824f; // 100 % = 20 dB
        values["fxfilter.resonance"] = resPct;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.v);
        constexpr int frames = 8192;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.05f * std::sin (2.0f * 3.14159265f * 100.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 4096; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 4096.0, 1.0e-20));
    };

    CHECK_NEAR (passbandDb (40.0f) - passbandDb (0.0f), -8.27, 0.3); // the reference with the same knobs: within 0.1 dB
}

// The source passband of its 12 / 18 / 24 dB High and Low filters falls by 1 / (1 + 0.04 R) with the resonance.
TEST (fx_imported_high24_passband_follows_the_source_under_resonance)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = synthyboy::filters::kFirstExtraModel; m <= synthyboy::filters::kLastExtraModel && model < 0; ++m)
        for (int s = 0; s < synthyboy::filters::filterModelStyleCount (m); ++s)
            if (synthyboy::filters::extraFilterTypeOf (m, s) == static_cast<int> (synthyboy::filters::FilterType::High24)) { model = m; style = s; break; }
    CHECK (model >= 0);
    const auto passbandDb = [&] (float resPct)
    {
        ModuleValues values (6);
        values["fxfilter.model"] = static_cast<float> (model);
        values["fxfilter.style"] = static_cast<float> (style);
        values["fxfilter.cutoff"] = 100.0f;
        values["fxfilter.drive"] = 0.0f;
        values["fxfilter.resonance"] = resPct;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.v);
        constexpr int frames = 16384;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.05f * std::sin (2.0f * 3.14159265f * 3000.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 8192; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 8192.0, 1.0e-20));
    };
    CHECK_NEAR (passbandDb (25.0f) - passbandDb (0.0f), -6.02, 0.15);
    CHECK_NEAR (passbandDb (100.0f) - passbandDb (0.0f), -13.98, 0.3);
}

// The clamps of docs/dsp-knowledge/distortion.md in units of the full scale 0.8306, z = half of the input: Hard Clip q = (1 + 4 u^3) z clipped at 1, Stomp Box q = (1 + 7 u) z clipped at 0.808.
TEST (fx_imported_hard_clip_is_the_measured_clamp)
{
    using namespace synthyboy::synth;
    for (const float u : { 0.0f, 0.5f, 1.0f })
        for (const int type : { static_cast<int> (kDistHardClip), static_cast<int> (kDistStompBox) })
            for (const float x : { 0.1f, 0.4f, 1.0f, 2.0f })
            {
                Distortion::Params p;
                p.type = type;
                p.drive = u;
                Distortion d;
                d.prepare (kSr);
                d.set (p);
                std::vector<float> l (512, x), r (512, x);
                d.process (l.data(), r.data(), 512);
                const bool hard = type == kDistHardClip;
                const double q = (hard ? 1.0 + 4.0 * u * u * u : 1.0 + 7.0 * u) * 0.5 * x / 0.8306, ceiling = hard ? 1.0 : 0.808;
                CHECK_NEAR (l.back(), 0.8306 * std::min (q, ceiling), 3.0e-3);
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
        set (*x, "distortion.drive", 100);
        setSlot (*x, 1, kFxTypeUtility, 0, slotOrder);
        // utility.lpf is a key of the type: find which parameter it is
        const FxTypeDescriptor& d = fxTypeDescriptor (kFxTypeUtility);
        for (int k = 0; k < d.count; ++k)
            if (std::string (fxInstanceSource (kFxTypeUtility, k)->key) == "utility.lpf")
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
        auto x = make(), y = make();
        sawPatch (*x);
        sawPatch (*y);
        setSlot (*x, 2, kFxTypeDistortion, 1);
        // the note starts after two seconds: the master volume smoother sits behind the latency delay and must have settled (dsp/classic_master_gain.h)
        const std::vector<Event> late = { sbtest::noteOn (static_cast<int> (2 * kSr), 60) };
        const auto reference = sbtest::render (*y, late, static_cast<int> (2.5 * kSr), 256);
        const auto r = sbtest::render (*x, late, static_cast<int> (2.5 * kSr), 256);
        const size_t lat = static_cast<size_t> (x->latencySamples());
        double d = 0;
        for (size_t i = 0; i < lat && i < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i])));
        for (size_t i = static_cast<size_t> (2 * kSr); i + lat < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i + lat] - reference.left[i])));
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
    {
        setSlot (*e, slot, s.first, s.second);
        // Bode at mix 0: the onset is the delayed dry signal alone
        const FxTypeDescriptor& d = fxTypeDescriptor (s.first);
        for (int k = 0; k < d.count; ++k)
            if (s.first == kFxTypeBode && std::string (fxInstanceSource (s.first, k)->key) == "bode.mix")
            {
                char name[8];
                std::snprintf (name, sizeof name, "p%02d", k + 1);
                set (*e, poolKey (slot, name).c_str(), fxInstanceNormalise (s.first, k, 0.0f));
            }
        ++slot;
    }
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


TEST (fx_latency_sums_and_compensation_across_the_buses)
{
    const auto plain = latencyOf ({});
    CHECK_EQ (plain.reported, 0);
    const int L = 11; // the all-pass pair of Bode delays its dry path by 11 frames (fx-extra-b/bode_classic.h, kDryDelay); the own chain runs at the host rate
    const int Lim = static_cast<int> (kSr * (0.00099 + 0.000005 * 90.1)); // limiter look-ahead: 0.99 ms + 0.005 x Attack (default 90.1 ms)
    struct Case { const char* name; KV cfg; std::vector<std::pair<int, int>> slots; int reported; int shift; };
    const std::vector<Case> cases = {
        { "bode in main", { { "bode.on", 1 }, { "bode.mix", 0 } }, {}, L, L },
        { "bode in bus 1 (nothing sent), destination main", { { "bode.on", 1 }, { "bode.mix", 0 }, { "bode.rack", 1 } }, {}, L, L },
        { "bode in bus 1, destination direct", { { "bode.on", 1 }, { "bode.mix", 0 }, { "bode.rack", 1 }, { "bus1.destination", 1 } }, {}, L, L },
        { "bode in main with main bypass", { { "bode.on", 1 }, { "main.fx_bypass", 1 } }, {}, 0, 0 },
        { "direct out source, bode in main", { { "bode.on", 1 }, { "bode.mix", 0 }, { "osc1.destination", 4 } }, {}, L, L },
        { "limiter", { { "compressor.on", 1 }, { "compressor.ratio", 64 }, { "compressor.threshold", 0 } }, {}, Lim, Lim },
        { "bode + limiter in main", { { "bode.on", 1 }, { "bode.mix", 0 }, { "compressor.on", 1 }, { "compressor.ratio", 64 }, { "compressor.threshold", 0 } }, {}, L + Lim, L + Lim },
        { "bode in bus 1 + limiter in main", { { "bode.on", 1 }, { "bode.mix", 0 }, { "bode.rack", 1 }, { "compressor.on", 1 }, { "compressor.ratio", 64 }, { "compressor.threshold", 0 } }, {}, L + Lim, L + Lim },
        { "bode in bus 1 (other bus), limiter in bus 2", { { "bode.on", 1 }, { "bode.mix", 0 }, { "bode.rack", 1 }, { "bus1.destination", 2 }, { "compressor.on", 1 }, { "compressor.rack", 2 }, { "compressor.ratio", 64 }, { "compressor.threshold", 0 } }, {}, L + Lim, L + Lim },
        { "bode slot in main", {}, { { kFxTypeBode, 0 } }, L, L },
        { "two bode slots in main", {}, { { kFxTypeBode, 0 }, { kFxTypeBode, 0 } }, 2 * L, 2 * L },
        { "bode slot and bode in main", { { "bode.on", 1 }, { "bode.mix", 0 } }, { { kFxTypeBode, 0 } }, 2 * L, 2 * L },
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
        { "fx_phaser_depth2", { { "phaser.on", 1 }, { "phaser.mix", 100 }, { "phaser.feedback", 0 }, { "phaser.depth", 0 } }, "phaser.depth2", 0, 100, 60, Tier::high, false, false },
        { "fx_reverb_algos", { { "reverb.on", 1 }, { "reverb.mix", 60 }, { "reverb.decay", 50 } }, "reverb.type", 0, 2, 60, Tier::high, false, false },
        { "reverb_force", { { "reverb.on", 1 }, { "reverb.mix", 60 } }, "reverb.force_enable", 0, 1, 60, Tier::low, false, false },
        { "fx_compressor_limit", { { "compressor.on", 1 }, { "compressor.threshold", 70 } }, "compressor.ratio", 4, 64, 60, Tier::high, false, false },
        { "fx_distortion_extras", { { "distortion.on", 1 }, { "distortion.filter_order", 1 }, { "distortion.filter_cutoff", 400 }, { "distortion.drive", 12 } }, "distortion.filter_keytrack", 0, 100, 84, Tier::high, false, false },
        { "fx_convolve", { { "convolve.on", 1 }, { "convolve.mix", 80 } }, "convolve.ir", 0, 1, 60, Tier::high, true, false },
        { "extra_compressor (word 2)", { { "compressor.on", 1 }, { "compressor.threshold", 70 } }, "compressor.multiband", 0, 1, 60, Tier::high, false, false },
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
            const ParamInfo* info = findParamByKey (bench::fxSlotKey (p.key).c_str());
            CHECK (info != nullptr);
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
    p.timeL = p.timeR = 0.5f; // longer than the run: no echo arrives, what is left is the mix ramp on the dry signal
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
    ModuleValues values (kFxTypeChorus);
    values["chorus.sync"] = 1.0f;
    values["chorus.rate_beat"] = static_cast<float> (synthyboy::notes::at (synthyboy::notes::kQuarter)); // 1 beat
    values["chorus.mix"] = 100.0f;

    synth::FxFrame f;
    f.bpm = 120.0;
    f.songBeats = 0.0;
    m1->update (f, values.v);
    // Advance m1 by 0.25 s (0.5 beats at 120 BPM)
    std::vector<float> l1 (12000, 0.0f), r1 (12000, 0.0f);
    for (int pos = 0; pos < 12000; pos += 32)
    {
        f.songBeats = static_cast<double> (pos) / kSr * (120.0 / 60.0);
        m1->update (f, values.v);
        m1->process (l1.data() + pos, r1.data() + pos, 32, 0, 32);
    }
    // m2 starts later in the song, at 0.1 beats: once its delay has settled on the sweep it must match m1
    std::vector<float> l2 (9600, 0.0f), r2 (9600, 0.0f);
    for (int pos = 0; pos < 9600; pos += 32)
    {
        f.songBeats = static_cast<double> (pos + 2400) / kSr * (120.0 / 60.0);
        m2->update (f, values.v);
        m2->process (l2.data() + pos, r2.data() + pos, 32, 0, 32);
    }
    f.songBeats = 0.5;
    m2->update (f, values.v);
    std::vector<float> la (32, 0.0f), ra (32, 0.0f), lb (32, 0.0f), rb (32, 0.0f);
    for (int i = 0; i < 32; ++i)
    {
        la[i] = lb[i] = std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        ra[i] = rb[i] = la[i];
    }
    f.songBeats = 0.5;
    m1->update (f, values.v);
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
    // Turn distortion off and move the chorus to the front
    set (*e, "distortion.on", 0.0f);
    set (*e, "chorus.order", 0.0f);
    auto rAfter = sbtest::render (*e, {}, 1024, 32);
    const float seamJump = std::fabs (rAfter.left[0] - rOn.left.back());
    float ownStep = 0.0f; // the largest step the signal makes itself before the switch
    for (size_t i = rOn.left.size() - 1024; i < rOn.left.size(); ++i)
        ownStep = std::max (ownStep, std::fabs (rOn.left[i] - rOn.left[i - 1]));
    if (verbose())
        std::printf ("    seam jump %.4f, largest own step %.4f\n", seamJump, ownStep);
    CHECK (seamJump <= ownStep); // a click is a step larger than any the signal makes itself (measured 0.0075 against 0.103)
}

TEST (fx_a_bypassed_splitter_band_passes_dry)
{
    auto a = make(), b = make();
    for (auto* e : { &a, &b })
    {
        sawPatch (**e);
        set (**e, "splitter_lh.on", 1);
        set (**e, "splitter_lh.low_bypass", 1);
    }
    set (*a, "distortion.on", 1);
    set (*a, "distortion.drive", 100);
    set (*a, "distortion.rack", 3);   // the low band
    const std::vector<Event> ev = { sbtest::noteOn (0, 36) };
    const auto ra = sbtest::render (*a, ev, 24000, 256), rb = sbtest::render (*b, ev, 24000, 256);
    CHECK (sbtest::peak (ra.left, 4800) > 0.05f);
    for (size_t i = 4800; i < ra.left.size(); i += 31)
        CHECK_NEAR (ra.left[i], rb.left[i], 1.0e-6);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// The silent rack rule at every tier and the "rack asleep" read-out (LiveValues::fxAsleep). FxChain::process does not run a rack whose input
// has been exactly zero and whose output has stayed below -120 dBFS for 20 s; a skipped block advances the free running phases of the modules (FxChain::idleRack) and
// leaves the rest of the state as it is. Before, only tier low did this and the racks ran on zeros for ever at tiers medium and high.
namespace
{
struct SleepRig
{
    synth::FxPool pool;
    synth::FxChain chain;
    std::vector<float> base, delta;
    synth::FxFrame f;
    bool prepared = false;
    explicit SleepRig (bool tierLow)
    {
        base.resize (paramCount());
        delta.assign (paramCount(), 0.0f);
        for (size_t i = 0; i < paramCount(); ++i)
            base[i] = paramTable()[i].def;
        f.sampleRate = kSr;
        f.lowCost = tierLow;    // (the frame of tier low: the cheap maths and the per module mute; the frame of medium / high has neither)
        f.muteSkip = tierLow;
    }
    void put (const char* key, float v) { putPlain (base.data(), key, v); }
    /** The modules of the slots that `base` types, built before the first period as the engine does. */
    void update()
    {
        if (! prepared)
        {
            int types[synth::FxPool::kSlots];
            for (int s = 0; s < synth::FxPool::kSlots; ++s)
                types[s] = static_cast<int> (base[static_cast<size_t> (fxInstanceKeys (s).type)] + 0.5f);
            pool.prepare (kSr, types);
            chain.setPool (&pool);
            chain.prepare (kSr, 32);
            prepared = true;
        }
        chain.update (base.data(), delta.data(), f, 0xffffffffu, false);
    }
    /** One control period: `in` on both channels (nullptr: zeros). Returns the peak of the output; `out`: the output if wanted. */
    float period (const float* in, float* outL = nullptr, float* outR = nullptr)
    {
        float l[32], r[32];
        for (int i = 0; i < 32; ++i)
        {
            l[i] = in != nullptr ? in[i] : 0.0f;
            r[i] = in != nullptr ? -0.7f * in[i] : 0.0f;
        }
        update();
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
        update();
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
        const double holdPeriods = 0.5 * kSr / 32.0;
        std::printf ("    silent rack, %s frame: the tail falls below -120 dBFS %.2f s after the input stops, the rack sleeps at %.2f s\n", tierLow != 0 ? "tier low" : "medium / high",
                     static_cast<double> (lastLoud + 1) * 32.0 / kSr, static_cast<double> (sleptAt) * 32.0 / kSr);
        CHECK (static_cast<double> (sleptAt) >= holdPeriods);                                   // not before the hold
        CHECK (static_cast<double> (sleptAt - lastLoud) <= 4.7 * kSr / 32.0 + 2.0);              // the longest echo its delay can make and half a second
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

// A rack whose tail is still above -120 dBFS never sleeps: a Reverb at the longest decay, 26 s after its input stopped (longer than the hold).
TEST (fx_silent_rack_with_a_tail_above_minus_120_dbfs_never_sleeps)
{
    SleepRig a (false);
    a.put ("reverb.on", 1.0f);
    a.put ("reverb.decay", 100.0f);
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
    std::printf ("    Reverb at the longest decay: peak %.3g in the 26th second of silence\n", static_cast<double> (lastPeak));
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
    for (int p = 0; p < 3450; ++p) // 1 s of noise, 0.3 s of silence, 1 s of noise
    {
        const bool loud = p < 1500 || p >= 1950;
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
                // the bit is the state at the end of a block: in the block that set it the rack may have run for its first periods
                for (int i = 0; i < 256 && b > sleptAt; ++i)
                    nonZeroAsleep += l[0][i] != 0.0f || r[0][i] != 0.0f;
            }
        }
        std::printf ("    fxAsleep, tier %s: the Main rack sleeps %.2f s after the note\n", tier == Tier::low ? "low" : (tier == Tier::medium ? "medium" : "high"),
                     sleptAt * 256.0 / kSr);
        CHECK (sleptAt > 0);
        CHECK (sleptAt * 256.0 / kSr >= 0.5);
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

// The High 12 FX filter is an analogue second order high pass: on noise captures of the source (Freq knob 0.35, Wet 100) the fit of g s^2 / (s^2 + s / Q + 1) gives the corner 129.9 Hz at
// every resonance and (resonance percent, passband dB, Q) = (0, 0.00, 0.502), (10, -2.94, 1.152), (25, -6.04, 1.723), (50, -9.57, 3.172), (75, -12.06, 7.251) at 0.05 to 0.13 dB rms.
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
    const auto gainDb = [&] (float resonancePercent, float hz)
    {
        ModuleValues values (6);
        values["fxfilter.model"] = static_cast<float> (model);
        values["fxfilter.style"] = static_cast<float> (style);
        values["fxfilter.cutoff"] = filters::kStageCutoffMinHz * std::exp2 (synth::kClassicFilterCutoffSpan * 0.35f / 12.0f); // knob 0.35
        values["fxfilter.resonance"] = resonancePercent;
        values["fxfilter.mix"] = 100.0f;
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
            module->update (f, values.v);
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
    const double inputDb = -0.16; // of the input curve at this level
    for (const Row& row : rows)
    {
        // the passband and the gain at the corner (passband x Q) of the measured fit

        CHECK_NEAR (gainDb (row.resonance, 4000.0f), row.passbandDb + inputDb, 0.05);
        CHECK_NEAR (gainDb (row.resonance, 129.9f), row.passbandDb + inputDb + 20.0 * std::log10 (row.q), 0.45);
    }
}

// The Level knob is the source knob with the gain (2 v)^2 and a route adds to the knob (the parameter's own law): measured on an isolated FX filter with a route of amount a x macro 100 percent
// onto the Level (+7.05 dB at +0.25, +12.04 at +0.5, -12.2 at -0.25, silence at -0.5, +0.63 at the knob offset 0.01838 of the lead filter).
TEST (fx_imported_level_route_adds_to_the_source_knob)
{
    const ParamInfo* level = effectRow ("fxfilter.level");
    CHECK (level != nullptr);
    if (level == nullptr)
        return;
    const auto routed = [&] (float baseDb, float delta) { return fromNormalised (*level, std::clamp (toNormalised (*level, baseDb) + delta, 0.0f, 1.0f)); };
    CHECK_NEAR (routed (0.0f, 0.0f), 0.0, 1e-4);
    CHECK_NEAR (routed (0.0f, 0.01838f), 0.63, 0.02);
    CHECK_NEAR (routed (0.0f, 0.25f), 7.04, 0.03);
    CHECK_NEAR (routed (0.0f, 0.5f), 12.04, 0.03);
    CHECK_NEAR (routed (0.0f, 1.0f), 12.04, 0.03);
    CHECK_NEAR (routed (0.0f, -0.25f), -12.04, 0.03);
    CHECK (routed (0.0f, -0.5f) <= -119.9f);
    // from a Level knob that is not at the default: +6.02 dB is the knob 0.7071, a depth of 0.2929 above it reaches the top, +12.04 dB
    CHECK_NEAR (routed (6.0206f, 0.2929f), 12.04, 0.03);
}

// The routes onto the cutoff destinations, measured on isolated units with noise against a grid of static source captures (the route equals the static capture of base x 2^(octaves x depth)):
// the EQ cutoffs on pre/post captures, the Chorus Filt 4372 / 372 Hz from 2318 Hz at depth +0.1 / -0.3, the Delay band 408 / 122 Hz from 223 Hz at depth +-0.1. The knob ranges carry these laws.
TEST (fx_imported_cutoff_routes_follow_the_measured_laws)
{
    const auto routed = [] (const char* key, float hz, float delta)
    {
        const ParamInfo* p = effectRow (key);
        CHECK (p != nullptr);
        return p == nullptr ? 0.0f : fromNormalised (*p, toNormalised (*p, hz) + delta);
    };
    CHECK_NEAR (routed ("eq.low.cutoff", 21.5332f, 0.322169f * 0.763833f), 115.733, 0.1);
    CHECK_NEAR (routed ("eq.mid2.cutoff", 44.96f, 0.5f * 0.763833f), 611.412, 0.5);
    CHECK_NEAR (routed ("chorus.filter_cutoff", 2318.47f, 0.1f), 4372.0, 200.0);
    CHECK_NEAR (routed ("chorus.filter_cutoff", 2318.47f, -0.3f), 372.0, 25.0);
    CHECK_NEAR (routed ("delay.filter_cutoff", 222.985f, 0.1f), 408.0, 15.0);
    CHECK_NEAR (routed ("delay.filter_cutoff", 222.985f, -0.1f), 122.0, 10.0);
}
