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

/** `frames` cycles of a sine, frame f at the amplitude amp * (1 - 0.1 f): no edge in the cycle, so what a table switch adds to the slope of the output is not hidden by the wave. */
std::vector<float> makeSineSamples (int frames, float amp)
{
    std::vector<float> out (static_cast<size_t> (frames) * Wavetable::kCycle, 0.0f);
    for (int f = 0; f < frames; ++f)
        for (int i = 0; i < Wavetable::kCycle; ++i)
            out[static_cast<size_t> (f) * Wavetable::kCycle + static_cast<size_t> (i)] =
                static_cast<float> (amp * (1.0 - 0.1 * f) * std::sin (kTwoPi * static_cast<double> (i) / static_cast<double> (Wavetable::kCycle)));
    return out;
}

constexpr int kPrePeriods = 2;

/** kPrePeriods control periods of table `a`, then table `b` for `kPostPeriods`; `fadeSamples`: the length of the crossfade (0: none), `semis`: the note, `frame` / `smooth`: the frame position. */
std::vector<float> renderWtOscSwitch (const Wavetable* a, const Wavetable* b, int fadeSamples, double sr, float startPhase, int splitChunk = 0, int kPostPeriods = 3, float semis = 60.0f,
                                      float frame = 0.0f, bool smooth = false)
{
    WtOsc osc;
    osc.setTableFadeSamples (fadeSamples);
    Rng rng;
    osc.start (startPhase, 0.0f, rng);

    OscTick t;
    t.wt = a;
    t.semis = semis;
    t.voices = 1;
    t.level = 1.0f;
    t.active = true;
    t.frame = frame;
    t.smooth = smooth;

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

        // startPhase 0.75: the switch window (samples 64..96) stays in phase [0.10..0.27], away from the edges at 0 and 0.5, where the two tables are far apart
        const std::vector<float> noFade = renderWtOscSwitch (a, b, 0, kSr, 0.75f);
        const std::vector<float> withFade = renderWtOscSwitch (a, b, kControlPeriod, kSr, 0.75f);
        const std::vector<float> withFadeSplit = renderWtOscSwitch (a, b, kControlPeriod, kSr, 0.75f, 11);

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

    const std::vector<float> scaledNoFade = renderWtOscSwitch (wt1.get(), wt2.get(), 0, kSr, 0.75f);
    const std::vector<float> scaledFade = renderWtOscSwitch (wt1.get(), wt2.get(), kControlPeriod, kSr, 0.75f);
    const SwitchMetrics mScaledNo = measureSwitchWindow (scaledNoFade, kSwitchSample, kControlPeriod + 4);
    const SwitchMetrics mScaledYes = measureSwitchWindow (scaledFade, kSwitchSample, kControlPeriod + 4);
    const double scaledDb = 20.0 * std::log10 (mScaledNo.maxJump / std::max (mScaledYes.maxJump, 1.0e-12));
    std::printf ("INFO scaled multi-frame switch   jump_nofade=%.4f jump_fade=%.4f (%.1f dB)\n",
                 mScaledNo.maxJump, mScaledYes.maxJump, scaledDb);
    CHECK (scaledDb >= 20.0);
}

TEST (table_switch_crossfades_over_256_samples_far_below_the_control_period_fade)
{
    // A sine into its inverse on a low note (C1), the 256 samples of the switch around the crest of the wave: the tables differ by nearly twice the amplitude for the whole crossfade, and
    // the wave itself is slow, so the slope and the second difference of the output are those of the crossfade.
    constexpr double kSr = 48000.0;
    constexpr float kSemis = 24.0f;
    const double cycle = kSr / (440.0 * std::exp2 ((kSemis - 69.0) / 12.0));   // samples per cycle
    const size_t switchSample = static_cast<size_t> (kPrePeriods) * kControlPeriod;
    const float startPhase = static_cast<float> (0.25 - (static_cast<double> (switchSample) + 0.5 * kTableSwitchFadeSamples) / cycle);
    const int post = kTableSwitchFadeSamples / kControlPeriod + 2;
    const size_t window = static_cast<size_t> (kTableSwitchFadeSamples) + 8u;
    CHECK_EQ (kTableSwitchFadeSamples, 256);

    struct Case
    {
        const char* label;
        std::shared_ptr<const Wavetable> a, b;
        float frame;
        bool smooth;
    };
    const std::vector<float> up1 = makeSineSamples (1, 0.8f), down1 = makeSineSamples (1, -0.8f), quiet1 = makeSineSamples (1, 0.25f), loud4 = makeSineSamples (4, -0.9f), up4 = makeSineSamples (4, 0.8f);
    const Case cases[] = {
        { "sine_to_inverse (two cycles)", makeWavetableFromSamples (up1.data(), 1), makeWavetableFromSamples (down1.data(), 1), 0.0f, false },
        { "scaled, 1 to 4 frames (pair)", makeWavetableFromSamples (quiet1.data(), 1), makeWavetableFromSamples (loud4.data(), 4), 0.0f, false },
        { "between frames (four cycles)", makeWavetableFromSamples (up4.data(), 4), makeWavetableFromSamples (loud4.data(), 4), 0.4f, true },
    };
    for (const Case& c : cases)
    {
        CHECK (c.a != nullptr && c.b != nullptr);
        if (c.a == nullptr || c.b == nullptr)
            continue;
        const auto render = [&] (const Wavetable* a, const Wavetable* b, int fade) { return renderWtOscSwitch (a, b, fade, kSr, startPhase, 0, post, kSemis, c.frame, c.smooth); };
        const SwitchMetrics none = measureSwitchWindow (render (c.a.get(), c.b.get(), 0), switchSample, window);
        const SwitchMetrics period = measureSwitchWindow (render (c.a.get(), c.b.get(), kControlPeriod), switchSample, window);
        const std::vector<float> faded = render (c.a.get(), c.b.get(), kTableSwitchFadeSamples);
        const SwitchMetrics full = measureSwitchWindow (faded, switchSample, window);
        // the two tables alone over the same samples: their largest distance is the most the crossfade has to cover, their own largest step is the wave's slope
        const std::vector<float> onlyA = render (c.a.get(), c.a.get(), 0), onlyB = render (c.b.get(), c.b.get(), 0);
        double distance = 0.0;
        for (size_t i = switchSample; i < switchSample + static_cast<size_t> (kTableSwitchFadeSamples); ++i)
            distance = std::max (distance, static_cast<double> (std::fabs (onlyA[i] - onlyB[i])));
        const double ownStep = std::max (measureSwitchWindow (onlyA, switchSample, window).maxJump, measureSwitchWindow (onlyB, switchSample, window).maxJump);
        const double bound = distance / kTableSwitchFadeSamples + ownStep;   // a linear crossfade moves the output by distance / length per sample, on top of the wave's own step
        std::printf ("INFO table switch %-30s jump none=%.5f 32=%.5f 256=%.5f (bound %.5f)  hf_energy none=%.3e 32=%.3e 256=%.3e\n", c.label, none.maxJump, period.maxJump, full.maxJump, bound,
                     none.hfClickEnergy, period.hfClickEnergy, full.hfClickEnergy);
        CHECK (distance > 0.5 * ownStep * kTableSwitchFadeSamples);   // the case does switch between two tables that are far apart
        CHECK (full.maxJump <= bound * 1.02);
        CHECK (full.maxJump <= period.maxJump / 4.0);                // 12 dB below the 32 sample fade (the lengths differ by 8)
        CHECK (full.hfClickEnergy <= period.hfClickEnergy / 16.0);   // 12 dB below (the two corners of the ramp are 1 / 8 as steep each: 1 / 64 of the energy)
        // after the crossfade the output is the new table alone
        double tail = 0.0;
        for (size_t i = switchSample + static_cast<size_t> (kTableSwitchFadeSamples); i < faded.size(); ++i)
            tail = std::max (tail, static_cast<double> (std::fabs (faded[i] - onlyB[i])));
        CHECK (tail < 1.0e-6);
        // rendering the periods in two parts is the same crossfade
        const std::vector<float> split = renderWtOscSwitch (c.a.get(), c.b.get(), kTableSwitchFadeSamples, kSr, startPhase, 11, post, kSemis, c.frame, c.smooth);
        double maxSplitDiff = 0.0;
        for (size_t i = 0; i < faded.size(); ++i)
            maxSplitDiff = std::max (maxSplitDiff, static_cast<double> (std::fabs (faded[i] - split[i])));
        CHECK (maxSplitDiff < 1.0e-5);
    }
}

TEST (engine_hands_the_voices_one_table_switch_at_a_time)
{
    // A user table (a sine) is replaced by its inverse, and 64 samples later by the first one again: the second switch waits for the crossfade of the first, so the output never steps, and the
    // content set of the first table lives until no voice can read it.
    const std::vector<float> up = makeSineSamples (1, 0.8f), down = makeSineSamples (1, -0.8f);
    MemoryContentStore store;
    store.add (kUserWavetablePack, "up.wav", encodeWav (up.data(), nullptr, up.size(), 44100, 16));
    store.add (kUserWavetablePack, "down.wav", encodeWav (down.data(), nullptr, down.size(), 44100, 16));
    StateContent cUp, cDown;
    attachWavetable (cUp, 1, ContentFileRef { kUserWavetablePack, "up.wav", "", "up" }, "", 1);
    attachWavetable (cDown, 1, ContentFileRef { kUserWavetablePack, "down.wav", "", "down" }, "", 1);
    std::atomic<int> firstFreed { 0 };
    auto rawUp = ContentSet::build (cUp, &store);
    std::shared_ptr<const ContentSet> setUp (rawUp.release(), [&] (const ContentSet* p)
    {
        firstFreed.fetch_add (1, std::memory_order_release);
        delete p;
    });

    constexpr int kKey = 0;   // 8.18 Hz: the run is a fifth of a cycle
    const double cycle = 48000.0 / (440.0 * std::exp2 ((kKey - 69.0) / 12.0));
    // Tier high reads exact band cycles: a switch enters with the next rebuild of the cycle (every WtOsc::kMorphRebuild samples) and crossfades over that rebuild period.
    // The first one runs from 192 to 384, the second one, taken 288 samples after the first, from 384 to 576.
    constexpr int kSwitchAt = 64, kSecondAt = 128, kTotal = 3 * kTableSwitchFadeSamples + 128;
    auto e = createEngine();
    setKey (*e, "master.polyphony", 4.0f);
    setKey (*e, "filter1.on", 0.0f);
    setKey (*e, "master.volume", 0.0f);
    setKey (*e, "osc1.level", 100.0f);
    setKey (*e, "osc1.random_phase", 0.0f);
    setKey (*e, "osc1.phase", static_cast<float> (360.0 * (0.25 - 0.5 * kTotal / cycle)));   // the crest of the wave in the middle of the run
    setKey (*e, "env1.attack", 0.0f);
    setKey (*e, "osc1.wavetable", static_cast<float> (kWavetablePresetTable));
    e->prepare (48000.0, 128, qualityForTier (Tier::high));
    e->setPreparedContent (cUp, std::move (setUp));

    std::vector<float> audio;
    float L[32], R[32];
    const Event on = sbtest::noteOn (0, kKey, 1.0f);
    unsigned long allocs = 0, frees = 0;
    for (int at = 0; at < kTotal; at += 32)
    {
        if (at == kSwitchAt)
            e->setPreparedContent (cDown, ContentSet::build (cDown, &store));
        if (at == kSecondAt)
        {
            e->setPreparedContent (cUp, ContentSet::build (cUp, &store));
            CHECK_EQ (firstFreed.load (std::memory_order_acquire), 0);   // the crossfade out of the first table runs: its set stays
        }
        const unsigned long a0 = g_allocations.load(), f0 = g_threadFrees.load();
        e->process (at == 0 ? &on : nullptr, at == 0 ? 1 : 0, L, R, 32);
        allocs += g_allocations.load() - a0;
        frees += g_threadFrees.load() - f0;
        if (at < kSwitchAt + kTableSwitchFadeSamples)
            CHECK_EQ (firstFreed.load (std::memory_order_acquire), 0);
        audio.insert (audio.end(), L, L + 32);
    }
    CHECK_EQ (allocs, 0ul);
    CHECK_EQ (frees, 0ul);
    double peak = 0.0, lowest = 1.0;
    for (size_t i = 64; i < audio.size(); ++i)
    {
        peak = std::max (peak, static_cast<double> (std::fabs (audio[i])));
        lowest = std::min (lowest, static_cast<double> (audio[i]));
    }
    const double first = audio[kSwitchAt - 1], last = audio.back();
    const SwitchMetrics m = measureSwitchWindow (audio, kSwitchAt, audio.size());   // from the first switch on (the note start is not a switch)
    // one crossfade at a time: at most the whole swing (2 * peak) over the crossfade length per sample, plus the step of the wave itself (peak * 2 pi / cycle)
    const double bound = 2.0 * peak / WtOsc::kMorphRebuild + peak * kTwoPi / cycle;
    constexpr double kCornerOvershoot = 1.4;   // where one crossfade ends and the next begins the slope turns from -bound to +bound: the decimation filter passes that corner with a ringing of about 0.23 of the change (measured ratio 1.30)
    std::printf ("INFO SynthEngine two user table switches 64 samples apart: max_jump=%.5f bound=%.5f peak=%.3f first=%.3f lowest=%.3f last=%.3f\n", m.maxJump, bound, peak, first, lowest, last);
    CHECK (peak > 0.1);
    CHECK (m.maxJump <= bound * kCornerOvershoot);
    CHECK (first > 0.6 * peak && lowest < -0.6 * peak && last > 0.6 * peak);   // the first table, then its inverse in full, then the first one again
    e->setPreparedContent (cDown, ContentSet::build (cDown, &store));
    CHECK_EQ (firstFreed.load (std::memory_order_acquire), 1);   // both crossfades are over: nothing holds the first set
}

TEST (engine_table_switch_and_contentset_lifetime_are_rt_safe_and_click_free)
{
    auto e = createEngine();
    setKey (*e, "master.polyphony", 4.0f);
    setKey (*e, "filter1.on", 0.0f);
    setKey (*e, "master.volume", 0.0f);
    setKey (*e, "osc1.level", 100.0f);
    setKey (*e, "osc1.random_phase", 0.0f);
    setKey (*e, "osc1.phase", 252.0f); // 0.70 cycles: the switch at sample 64..96 falls in [0.05..0.22], away from the edges at 0 and 0.5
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

    auto e2 = createEngine();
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

    // The crossfade out of setSaw runs kTableSwitchFadeSamples: until it is over the set stays, whatever is published
    for (int done = 32; done < kTableSwitchFadeSamples; done += 16)
    {
        e2->process (nullptr, 0, L16, R16, 16);
        CHECK_EQ (sawSetFreed.load (std::memory_order_acquire), 0);
    }
    // Then the third set is taken (the one that waited), and the next publication releases setSaw
    for (int done = 0; done < 2 * kControlPeriod; done += 16)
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

    auto e = createEngine();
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
