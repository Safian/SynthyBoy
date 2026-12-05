// SynthyBoy - engine tests: click-free crossfade on wavetable switches (Task 3).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

#include "alloc_hook.h"
#include "osc/content_set.h"
#include "osc/wavetable_bank.h"
#include "osc/wt_osc.h"
#include "synth_engine.h"
#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/engine.h"
#include "synthyboy/params.h"
#include "synthyboy/quality.h"
#include "synthyboy/user_content.h"
#include "synthyboy/wavetable_catalogue.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;
using namespace synthyboy::synth;

namespace
{
void setKey (IEngine& e, const char* key, float v)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}

struct SwitchMetrics
{
    double maxJump = 0.0;
    double hfClickEnergy = 0.0;
};

SwitchMetrics measureSwitchWindow (const std::vector<float>& audio, size_t switchSample, size_t windowLen)
{
    SwitchMetrics m;
    const size_t start = switchSample >= 2 ? switchSample - 2 : 0;
    const size_t end = std::min (audio.size(), switchSample + windowLen);
    for (size_t i = start + 1; i < end; ++i)
        m.maxJump = std::max (m.maxJump, static_cast<double> (std::fabs (audio[i] - audio[i - 1])));
    for (size_t i = start + 2; i < end; ++i)
    {
        const double d2 = static_cast<double> (audio[i]) - 2.0 * static_cast<double> (audio[i - 1]) + static_cast<double> (audio[i - 2]);
        m.hfClickEnergy += d2 * d2;
    }
    return m;
}

std::vector<float> makeSawSamples (int frames, float amp = 0.8f)
{
    std::vector<float> out (static_cast<size_t> (frames) * Wavetable::kCycle, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        for (int i = 0; i < Wavetable::kCycle; ++i)
        {
            const double ph = kTwoPi * static_cast<double> (i) / static_cast<double> (Wavetable::kCycle);
            double y = 0.0;
            for (int h = 1; h <= 256; ++h)
                y += -2.0 / ((0.5 * kTwoPi) * h) * std::sin (h * ph);
            out[static_cast<size_t> (f) * Wavetable::kCycle + static_cast<size_t> (i)] = static_cast<float> (y * amp);
        }
    }
    return out;
}

std::vector<float> makeSquareSamples (int frames, float amp = 0.8f)
{
    std::vector<float> out (static_cast<size_t> (frames) * Wavetable::kCycle, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        for (int i = 0; i < Wavetable::kCycle; ++i)
        {
            const double ph = kTwoPi * static_cast<double> (i) / static_cast<double> (Wavetable::kCycle);
            double y = 0.0;
            for (int h = 1; h <= 255; h += 2)
                y += 4.0 / ((0.5 * kTwoPi) * h) * std::sin (h * ph);
            out[static_cast<size_t> (f) * Wavetable::kCycle + static_cast<size_t> (i)] = static_cast<float> (y * amp);
        }
    }
    return out;
}

std::vector<float> renderWtOscSwitch (const Wavetable* a, const Wavetable* b, bool fadeOn, double sr, float startPhase, int splitChunk = 0)
{
    WtOsc osc;
    osc.setTableCrossfade (fadeOn);
    Rng rng;
    osc.start (startPhase, 0.0f, rng);

    OscTick t;
    t.wt = a;
    t.semis = 60.0f;
    t.voices = 1;
    t.level = 1.0f;
    t.active = true;

    constexpr int kPrePeriods = 2;
    constexpr int kPostPeriods = 3;
    std::vector<float> out (static_cast<size_t> ((kPrePeriods + kPostPeriods) * kControlPeriod), 0.0f);
    float dummyR[kControlPeriod] = {};

    for (int p = 0; p < kPrePeriods + kPostPeriods; ++p)
    {
        if (p == kPrePeriods)
            t.wt = b;
        osc.update (t, sr, rng);
        float* dst = out.data() + static_cast<size_t> (p) * kControlPeriod;
        if (splitChunk > 0 && splitChunk < kControlPeriod)
        {
            osc.render (0, splitChunk, dst, dummyR, nullptr, sr);
            osc.render (splitChunk, kControlPeriod - splitChunk, dst + splitChunk, dummyR + splitChunk, nullptr, sr);
        }
        else
        {
            osc.render (0, kControlPeriod, dst, dummyR, nullptr, sr);
        }
    }
    return out;
}
} // namespace

constexpr int kSquareChoice = 2;

TEST (wavetable_switch_saw_square_crossfade_reduces_click_by_at_least_20db)
{
    ensureAllBuiltinWavetables();
    const Wavetable* saw = builtinWavetable (kWavetableSaw);
    const Wavetable* sqr = builtinWavetable (kSquareChoice);
    CHECK (saw != nullptr && sqr != nullptr);

    constexpr double kSr = 48000.0;
    constexpr size_t kSwitchSample = 2u * kControlPeriod;

    for (const char* label : { "saw_to_square", "square_to_saw" })
    {
        const Wavetable* a = (label[1] == 'a') ? saw : sqr;
        const Wavetable* b = (label[1] == 'a') ? sqr : saw;

        // Pick startPhase = 0.25f so the switch window (samples 64..96) stays in phase [0.60..0.77], away from 0.0 / 0.5 cycle edges
        const std::vector<float> noFade = renderWtOscSwitch (a, b, false, kSr, 0.25f);
        const std::vector<float> withFade = renderWtOscSwitch (a, b, true, kSr, 0.25f);
        const std::vector<float> withFadeSplit = renderWtOscSwitch (a, b, true, kSr, 0.25f, 11);

        const SwitchMetrics mNo = measureSwitchWindow (noFade, kSwitchSample, kControlPeriod + 4);
        const SwitchMetrics mYes = measureSwitchWindow (withFade, kSwitchSample, kControlPeriod + 4);

        const double reductionDb = 20.0 * std::log10 (mNo.maxJump / std::max (mYes.maxJump, 1.0e-12));
        const double hfReductionDb = 10.0 * std::log10 (mNo.hfClickEnergy / std::max (mYes.hfClickEnergy, 1.0e-20));
        std::printf ("INFO table switch %-14s jump_nofade=%.4f jump_fade=%.4f (%.1f dB) "
                     "hf_energy_nofade=%.4f hf_energy_fade=%.4f (%.1f dB)\n",
                     label, mNo.maxJump, mYes.maxJump, reductionDb,
                     mNo.hfClickEnergy, mYes.hfClickEnergy, hfReductionDb);

        CHECK (reductionDb >= 20.0);
        CHECK (hfReductionDb >= 20.0);

        // Split-period rendering (11 + 21) matches full-period crossfade cleanly
        double maxSplitDiff = 0.0;
        for (size_t i = 0; i < withFade.size(); ++i)
            maxSplitDiff = std::max (maxSplitDiff, static_cast<double> (std::fabs (withFade[i] - withFadeSplit[i])));
        CHECK (maxSplitDiff < 1.0e-5);
    }

    // Also test cross-table switch with different dataScale and multi-frame interpolation (1-frame vs 4-frame)
    const std::vector<float> s1 = makeSawSamples (1, 0.25f);
    const std::vector<float> s2 = makeSquareSamples (4, 0.90f);
    auto wt1 = makeWavetableFromSamples (s1.data(), 1);
    auto wt2 = makeWavetableFromSamples (s2.data(), 4);
    CHECK (wt1 && wt2 && wt1->scale() != wt2->scale());

    const std::vector<float> scaledNoFade = renderWtOscSwitch (wt1.get(), wt2.get(), false, kSr, 0.25f);
    const std::vector<float> scaledFade = renderWtOscSwitch (wt1.get(), wt2.get(), true, kSr, 0.25f);
    const SwitchMetrics mScaledNo = measureSwitchWindow (scaledNoFade, kSwitchSample, kControlPeriod + 4);
    const SwitchMetrics mScaledYes = measureSwitchWindow (scaledFade, kSwitchSample, kControlPeriod + 4);
    const double scaledDb = 20.0 * std::log10 (mScaledNo.maxJump / std::max (mScaledYes.maxJump, 1.0e-12));
    std::printf ("INFO scaled multi-frame switch   jump_nofade=%.4f jump_fade=%.4f (%.1f dB)\n",
                 mScaledNo.maxJump, mScaledYes.maxJump, scaledDb);
    CHECK (scaledDb >= 20.0);
}

TEST (engine_table_switch_and_contentset_lifetime_are_rt_safe_and_click_free)
{
    auto e = createSynthEngine();
    setKey (*e, "master.polyphony", 4.0f);
    setKey (*e, "filter1.on", 0.0f);
    setKey (*e, "master.volume", 0.0f);
    setKey (*e, "osc1.level", 100.0f);
    setKey (*e, "osc1.random_phase", 0.0f);
    setKey (*e, "osc1.phase", 72.0f); // 0.20 cycles -> switch at sample 64..96 falls in [0.55..0.72], away from 0.0/0.5 edges
    setKey (*e, "env1.attack", 0.0f);
    setKey (*e, "osc1.wavetable", static_cast<float> (kWavetableSaw));
    e->prepare (48000.0, 128, qualityForTier (Tier::high));

    // Built-in switch in SynthEngine with zero audio-thread allocations/frees
    const int block = 32;
    std::vector<float> audio (6 * 32, 0.0f);
    float L[32], R[32];
    const Event on = sbtest::noteOn (0, 60, 1.0f);
    const unsigned long alloc0 = g_allocations.load();
    const unsigned long free0 = g_threadFrees.load();
    e->process (&on, 1, L, R, block);
    std::copy (L, L + block, audio.data());
    e->process (nullptr, 0, L, R, block);
    std::copy (L, L + block, audio.data() + block);
    setKey (*e, "osc1.wavetable", static_cast<float> (kSquareChoice));
    for (int b = 0; b < 4; ++b)
    {
        e->process (nullptr, 0, L, R, block);
        std::copy (L, L + block, audio.data() + static_cast<size_t> ((2 + b) * block));
    }
    CHECK_EQ (g_allocations.load() - alloc0, 0ul);
    CHECK_EQ (g_threadFrees.load() - free0, 0ul);

    const SwitchMetrics engMetrics = measureSwitchWindow (audio, 2u * 32u, 36u);
    std::printf ("INFO SynthEngine built-in Saw->Square switch: max_jump=%.4f hf_energy=%.4f\n",
                 engMetrics.maxJump, engMetrics.hfClickEnergy);
    CHECK (engMetrics.maxJump < 0.12);

    // ContentSet user-table switch across sub-control-period blocks (16 frames < 32):
    // old ContentSet must remain alive until controlPos wraps back to 0 even if a 3rd set is published mid-fade!
    const std::vector<float> sawSamp = makeSawSamples (1, 0.8f);
    const std::vector<float> sqrSamp = makeSquareSamples (1, 0.8f);
    MemoryContentStore store;
    store.add (kUserWavetablePack, "saw.wav", encodeWav (sawSamp.data(), nullptr, sawSamp.size(), 44100, 16));
    store.add (kUserWavetablePack, "sqr.wav", encodeWav (sqrSamp.data(), nullptr, sqrSamp.size(), 44100, 16));

    StateContent cSaw, cSqr, cThird;
    attachWavetable (cSaw, 1, ContentFileRef { kUserWavetablePack, "saw.wav", "", "saw" }, "", 1);
    attachWavetable (cSqr, 1, ContentFileRef { kUserWavetablePack, "sqr.wav", "", "sqr" }, "", 1);
    attachWavetable (cThird, 1, ContentFileRef { kUserWavetablePack, "saw.wav", "", "saw" }, "", 1);

    std::atomic<int> sawSetFreed { 0 };
    auto rawSaw = ContentSet::build (cSaw, &store);
    std::shared_ptr<const ContentSet> setSaw (rawSaw.release(), [&] (const ContentSet* p)
    {
        sawSetFreed.fetch_add (1, std::memory_order_release);
        delete p;
    });
    std::shared_ptr<const ContentSet> setSqr = ContentSet::build (cSqr, &store);
    std::shared_ptr<const ContentSet> setThird = ContentSet::build (cThird, &store);

    auto e2 = createSynthEngine();
    setKey (*e2, "master.polyphony", 4.0f);
    setKey (*e2, "filter1.on", 0.0f);
    setKey (*e2, "master.volume", 0.0f);
    setKey (*e2, "osc1.level", 100.0f);
    setKey (*e2, "osc1.random_phase", 0.0f);
    setKey (*e2, "osc1.phase", 216.0f); // 0.60 cycles -> after 32 samples, switch window [32..64] is in phase [0.77..0.95], away from 0.0/0.5 edges
    setKey (*e2, "env1.attack", 0.0f);
    setKey (*e2, "osc1.wavetable", static_cast<float> (kWavetablePresetTable));
    e2->prepare (48000.0, 128, qualityForTier (Tier::high));
    e2->setPreparedContent (cSaw, std::move (setSaw));

    float L16[16], R16[16];
    std::vector<float> csAudio (48, 0.0f);
    const Event on2 = sbtest::noteOn (0, 60, 1.0f);
    e2->process (&on2, 1, L16, R16, 16);
    e2->process (nullptr, 0, L16, R16, 16); // completes first 32-sample control period
    std::copy (L16, L16 + 16, csAudio.data());

    // Now publish setSqr; next 16-frame block adopts setSqr and starts the 32-sample crossfade from setSaw
    e2->setPreparedContent (cSqr, std::move (setSqr));
    const unsigned long allocCs0 = g_allocations.load();
    const unsigned long freeCs0 = g_threadFrees.load();

    e2->process (nullptr, 0, L16, R16, 16); // controlPos: 0 -> 16 (mid-fade!)
    std::copy (L16, L16 + 16, csAudio.data() + 16);
    CHECK_EQ (g_allocations.load() - allocCs0, 0ul);
    CHECK_EQ (g_threadFrees.load() - freeCs0, 0ul);
    CHECK_EQ (sawSetFreed.load (std::memory_order_acquire), 0);

    // Publish a 3rd ContentSet mid-fade (at controlPos == 16): setSaw MUST STILL NOT be freed!
    e2->setPreparedContent (cThird, std::move (setThird));
    CHECK_EQ (sawSetFreed.load (std::memory_order_acquire), 0);

    const unsigned long allocCs1 = g_allocations.load();
    const unsigned long freeCs1 = g_threadFrees.load();
    e2->process (nullptr, 0, L16, R16, 16); // controlPos: 16 -> 0 (fade finishes safely!)
    std::copy (L16, L16 + 16, csAudio.data() + 32);
    CHECK_EQ (g_allocations.load() - allocCs1, 0ul);
    CHECK_EQ (g_threadFrees.load() - freeCs1, 0ul);

    const SwitchMetrics csMetrics = measureSwitchWindow (csAudio, 16u, 32u);
    std::printf ("INFO SynthEngine ContentSet sub-period switch: max_jump=%.4f\n", csMetrics.maxJump);
    CHECK (csMetrics.maxJump < 0.12);

    // Finish next period and publish once more -> now old setSaw is released cleanly
    e2->process (nullptr, 0, L16, R16, 16);
    e2->process (nullptr, 0, L16, R16, 16);
    e2->setPreparedContent (cThird, ContentSet::build (cThird, &store));
    CHECK_EQ (sawSetFreed.load (std::memory_order_acquire), 1);
}

TEST (engine_background_table_build_never_blocks_and_crossfades_when_ready)
{
    // Verify non-blocking build: paused background builder leaves old table playing until new table is ready
    resetBuiltinBankForTests();
    setBuiltinBuilderPausedForTests (true);

    Quality lazyLow = qualityForTier (Tier::low);
    lazyLow.realtime = true;
    lazyLow.lazyTables = true;

    auto e = createSynthEngine();
    setKey (*e, "master.polyphony", 4.0f);
    setKey (*e, "filter1.on", 0.0f);
    setKey (*e, "master.volume", 0.0f);
    setKey (*e, "osc1.level", 100.0f);
    setKey (*e, "osc1.random_phase", 0.0f);
    setKey (*e, "osc1.phase", 18.0f); // 0.05 cycles -> after 128 samples, switch window [128..164] is in [0.75..0.95], away from cycle edge 0.0
    setKey (*e, "env1.attack", 0.0f);
    setKey (*e, "osc1.wavetable", static_cast<float> (kWavetableSaw));
    e->prepare (48000.0, 64, lazyLow);

    constexpr int kTargetChoice = 5; // 64-frame table, not built yet under lazyTables
    CHECK (builtinWavetableIfReady (kTargetChoice) == nullptr);

    float L[64], R[64];
    const Event on = sbtest::noteOn (0, 60, 1.0f);
    e->process (&on, 1, L, R, 64);

    // Request target table while background builder is paused
    setKey (*e, "osc1.wavetable", static_cast<float> (kTargetChoice));
    CHECK (e->contentPending());

    const unsigned long alloc0 = g_allocations.load();
    const unsigned long free0 = g_threadFrees.load();
    e->process (nullptr, 0, L, R, 64); // must NOT block, continues playing Saw
    CHECK_EQ (g_allocations.load() - alloc0, 0ul);
    CHECK_EQ (g_threadFrees.load() - free0, 0ul);
    CHECK (sbtest::peak (std::vector<float> (L, L + 64)) > 0.01f);
    CHECK (builtinWavetableIfReady (kTargetChoice) == nullptr);

    // Unpause builder and wait off-audio-thread for build completion
    setBuiltinBuilderPausedForTests (false);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (5);
    while (! builtinWavetableSettled (kTargetChoice) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    CHECK (builtinWavetableIfReady (kTargetChoice) != nullptr);

    // Next audio block switches smoothly to newly built table with 0 allocations
    const unsigned long alloc1 = g_allocations.load();
    const unsigned long free1 = g_threadFrees.load();
    e->process (nullptr, 0, L, R, 64);
    CHECK_EQ (g_allocations.load() - alloc1, 0ul);
    CHECK_EQ (g_threadFrees.load() - free1, 0ul);
    const SwitchMetrics m = measureSwitchWindow (std::vector<float> (L, L + 64), 0, 36);
    CHECK (m.maxJump < 0.15);

    e.reset();
    resetBuiltinBankForTests();
}
