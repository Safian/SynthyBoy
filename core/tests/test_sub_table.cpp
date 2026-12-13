// SynthyBoy - host test: Sub oscillator vs built-in "Sub" wavetable on Osc 4, plus Osc 4 path/bit-identity checks.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "heavy_patch.h"
#include "synthyboy/engine.h"
#include "synthyboy/params.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;
constexpr int kTotalFrames = 16384;
constexpr int kSteadyStart = 512;

void set (IEngine& e, const char* key, float v)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}

struct Stats
{
    double peak = 0.0;
    double rms = 0.0;
};

Stats measureStats (const std::vector<float>& left, const std::vector<float>& right, int from)
{
    double pk = 0.0;
    double sq = 0.0;
    const int count = static_cast<int> (left.size()) - from;
    for (int i = from; i < static_cast<int> (left.size()); ++i)
    {
        const double l = left[static_cast<size_t> (i)];
        const double r = right[static_cast<size_t> (i)];
        pk = std::max (pk, std::max (std::fabs (l), std::fabs (r)));
        sq += 0.5 * (l * l + r * r);
    }
    return { pk, count > 0 ? std::sqrt (sq / static_cast<double> (count)) : 0.0 };
}
} // namespace

TEST (sub_table_matches_sub_oscillator_per_frame_within_half_db)
{
    const char* const kFrameNames[6] = { "Sine", "Rounded Rect", "Triangle", "Saw", "Square", "Pulse" }; // the six frames of the built-in Sub table

    std::printf ("    -- osc4.type=Sub vs osc4.type=Wavetable (kWavetableSub, spread=0):\n");
    std::printf ("    frame | waveform     | sub peak | osc4 peak |  sub RMS | osc4 RMS | delta dB\n");
    std::printf ("    ------+--------------+----------+-----------+----------+----------+---------\n");
    auto renderOne = [] (bool useWavetableMode, int wf, float spread, bool classicSub = false)
    {
        auto e = createSynthEngine();
        set (*e, "osc1.on", 0.0f);
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 50.0f);
        set (*e, "osc4.on", 1.0f);
        set (*e, "osc4.classic_sub", classicSub ? 1.0f : 0.0f);
        set (*e, "osc4.frame", static_cast<float> (wf) * 20.0f);
        set (*e, "osc4.transpose", -12.0f);
        set (*e, "osc4.level", 50.0f);
        set (*e, "osc4.destination", 3.0f); // Effects only
        if (! useWavetableMode)
        {
            set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
        }
        else
        {
            set (*e, "osc4.type", static_cast<float> (kOscTypeWavetable));
            set (*e, "osc4.wavetable", static_cast<float> (kWavetableSub));
            set (*e, "osc4.unison.voices", 1.0f);
            set (*e, "osc4.unison.spread", spread);
            set (*e, "osc4.warp.type", 0.0f);
        }
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        return sbtest::render (*e, { sbtest::noteOn (0, 60, 1.0f) }, kTotalFrames, 256);
    };

    for (int frame = 0; frame < 6; ++frame)
    {
        const auto subOut = renderOne (false, frame, 0.0f);
        const auto osc4Out = renderOne (true, frame, 0.0f);
        const Stats subSt = measureStats (subOut.left, subOut.right, kSteadyStart);
        const Stats osc4St = measureStats (osc4Out.left, osc4Out.right, kSteadyStart);
        const double diffDb = 20.0 * std::log10 (osc4St.rms / subSt.rms);

        std::printf ("      %d   | %-12s | %8.5f |  %8.5f | %8.5f | %8.5f | %+7.4f\n",
                     frame, kFrameNames[frame], subSt.peak, osc4St.peak, subSt.rms, osc4St.rms, diffDb);
        // The imported Sub has a distinct measured gain per shape (m-274).
        const auto classicOut = renderOne (false, frame, 0.0f, true);
        const Stats classicSt = measureStats (classicOut.left, classicOut.right, kSteadyStart);
        constexpr double expectedDb[] = { -2.947, -4.870, -1.237, -0.353, -4.854, -0.752 };
        CHECK_NEAR (20.0 * std::log10 (classicSt.rms / subSt.rms), expectedDb[frame], 0.02);
        CHECK (subSt.rms > 0.01);
        CHECK (osc4St.rms > 0.01);
        CHECK (std::fabs (diffDb) <= 0.5);
    }

    // Also report default unison.spread = 100% difference transparently (Sub hardcodes spread = 0 -> +3.0103 dB in modern wavetable synth single-voice gain sa+sb).
    std::printf ("    -- osc4 with default unison.spread = 100 vs Sub (expected -3.0103 dB difference):\n");
    std::printf ("    frame | waveform     | sub peak | osc4 peak |  sub RMS | osc4 RMS | delta dB\n");
    std::printf ("    ------+--------------+----------+-----------+----------+----------+---------\n");
    for (int frame = 0; frame < 6; ++frame)
    {
        const auto subOut = renderOne (false, frame, 100.0f);
        const auto osc4Out = renderOne (true, frame, 100.0f);
        const Stats subSt = measureStats (subOut.left, subOut.right, kSteadyStart);
        const Stats osc4St = measureStats (osc4Out.left, osc4Out.right, kSteadyStart);
        const double diffDb = 20.0 * std::log10 (osc4St.rms / subSt.rms);
        std::printf ("      %d   | %-12s | %8.5f |  %8.5f | %8.5f | %8.5f | %+7.4f\n",
                     frame, kFrameNames[frame], subSt.peak, osc4St.peak, subSt.rms, osc4St.rms, diffDb);
        CHECK_NEAR (diffDb, -3.0103, 0.05);
    }
}

TEST (osc4_off_leaves_heavy_patch_bit_identical_and_matches_osc3_when_soloed)
{
    // 1. Changing osc4 parameters while osc4.on == 0 must leave heavy patch output bit-identical.
    auto renderHeavy = [] (bool dirtyOsc4Off)
    {
        auto e = createSynthEngine();
        bench::applyHeavyPatch (*e);
        if (dirtyOsc4Off)
        {
            set (*e, "osc4.on", 0.0f);
            set (*e, "osc4.wavetable", 8.0f);
            set (*e, "osc4.level", 99.0f);
            set (*e, "osc4.unison.voices", 16.0f);
            set (*e, "osc4.transpose", 24.0f);
        }
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        return sbtest::render (*e, { sbtest::noteOn (0, 60, 0.9f), sbtest::noteOn (128, 64, 0.8f) }, 8192, 256);
    };
    const auto a = renderHeavy (false);
    const auto b = renderHeavy (true);
    CHECK (sbtest::allFinite (a.left) && sbtest::allFinite (a.right));
    CHECK_EQ (std::memcmp (a.left.data(), b.left.data(), a.left.size() * sizeof (float)), 0);
    CHECK_EQ (std::memcmp (a.right.data(), b.right.data(), a.right.size() * sizeof (float)), 0);

    // 2. Same deterministic wavetable settings on Osc 3 alone vs Osc 4 alone render bit-identically.
    auto renderOsc = [] (const char* prefix)
    {
        auto e = createSynthEngine();
        set (*e, "osc1.on", 0.0f);
        set (*e, (std::string (prefix) + ".on").c_str(), 1.0f);
        set (*e, (std::string (prefix) + ".wavetable").c_str(), 5.0f);
        set (*e, (std::string (prefix) + ".frame").c_str(), 35.0f);
        set (*e, (std::string (prefix) + ".level").c_str(), 35.0f);
        set (*e, (std::string (prefix) + ".unison.voices").c_str(), 7.0f);
        set (*e, (std::string (prefix) + ".unison.detune").c_str(), 30.0f);
        set (*e, (std::string (prefix) + ".transpose").c_str(), 12.0f);
        set (*e, (std::string (prefix) + ".random_phase").c_str(), 0.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        return sbtest::render (*e, { sbtest::noteOn (0, 60, 0.9f) }, 8192, 256);
    };
    const auto o3 = renderOsc ("osc3");
    const auto o4 = renderOsc ("osc4");
    CHECK_EQ (std::memcmp (o3.left.data(), o4.left.data(), o3.left.size() * sizeof (float)), 0);
    CHECK_EQ (std::memcmp (o3.right.data(), o4.right.data(), o3.right.size() * sizeof (float)), 0);
}

TEST (heavy4_and_heavy4sub_variants_render_finite_nonzero_audio)
{
    for (int variant = 0; variant < 2; ++variant)
    {
        auto e = createSynthEngine();
        if (variant == 0)
            bench::applyHeavyPatch4 (*e);
        else
            bench::applyHeavyPatch4Sub (*e);
        e->prepare (kSr, 256, qualityForTier (Tier::low));
        const auto out = sbtest::render (*e, { sbtest::noteOn (0, 48, 0.8f), sbtest::noteOn (0, 55, 0.9f) }, 8192, 256);
        CHECK (sbtest::allFinite (out.left) && sbtest::allFinite (out.right));
        const Stats st = measureStats (out.left, out.right, kSteadyStart);
        CHECK (st.rms > 0.01);
    }
}
