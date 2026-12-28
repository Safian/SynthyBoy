// SynthyBoy - engine tests: adaptive keyframe selection, int16 mip storage, O(1) locate, step-path crossfade across segments, and on-demand spectrum.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

#include "osc/morph.h"
#include "osc/wavetable_bank.h"
#include "osc/wt_osc.h"
#include "test_runner.h"

namespace synthyboy
{
namespace synth
{
struct WavetableStorageTest
{
    static std::unique_ptr<Wavetable> makeFloatSpectrumReference (const std::vector<std::vector<float>>& cc, const std::vector<std::vector<float>>& ss)
    {
        auto wt = std::make_unique<Wavetable>();
        const int frames = static_cast<int> (cc.size());
        wt->frames = frames;
        wt->keys = frames;
        wt->dataScale = 1.0f;
        wt->keyFrames.resize (static_cast<size_t> (frames));
        wt->segOf.resize (static_cast<size_t> (frames));
        for (int f = 0; f < frames; ++f)
        {
            wt->keyFrames[static_cast<size_t> (f)] = f;
            wt->segOf[static_cast<size_t> (f)] = static_cast<uint16_t> (frames > 1 ? std::min (f, frames - 2) : 0);
        }
        if (frames > 1)
            wt->segInvSpan.assign (static_cast<size_t> (frames - 1), 1.0f);
        wt->spec.assign (static_cast<size_t> (frames) * 2 * Wavetable::kHarmonics, 0.0f);
        for (int f = 0; f < frames; ++f)
        {
            float* sp = wt->spec.data() + static_cast<size_t> (f) * 2 * Wavetable::kHarmonics;
            sp[0] = cc[static_cast<size_t> (f)][0];
            for (int h = 1; h < Wavetable::kHarmonics; ++h)
            {
                sp[h] = cc[static_cast<size_t> (f)][static_cast<size_t> (h)];
                sp[Wavetable::kHarmonics + h] = ss[static_cast<size_t> (f)][static_cast<size_t> (h)];
            }
        }
        wt->specState.store (2, std::memory_order_release);
        return wt;
    }
};

struct WtOscStorageTest
{
    static uint64_t step3Reads (const WtOsc& o) noexcept { return o.step3Reads_; }
    static uint64_t step4Reads (const WtOsc& o) noexcept { return o.step4Reads_; }
    static const uint32_t* phases (const WtOsc& o) noexcept { return o.phase; }
    static float prevGainL0 (const WtOsc& o) noexcept { return o.prevGainL[0]; }
    static float curGainL0 (const WtOsc& o) noexcept { return o.curGainL[0]; }
    static float prevGainR0 (const WtOsc& o) noexcept { return o.prevGainR[0]; }
    static float curGainR0 (const WtOsc& o) noexcept { return o.curGainR[0]; }
    static float prevInc0 (const WtOsc& o) noexcept { return o.prevInc[0]; }
    static float curInc0 (const WtOsc& o) noexcept { return o.curInc[0]; }
    /** The Position knob value whose frame index (WtOsc::smoothFrame) is `index`. */
    static float positionOf (float index, int frames) noexcept { return (index * 255.0f / static_cast<float> (frames) + 1.0f) / 256.0f; }
};
} // namespace synth
} // namespace synthyboy

using namespace synthyboy::synth;

namespace
{
constexpr int kCyc = Wavetable::kCycle;

std::vector<float> makeSmoothSweepSamples (int frames)
{
    std::vector<float> s (static_cast<size_t> (frames) * kCyc, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        const double t = frames > 1 ? static_cast<double> (f) / static_cast<double> (frames - 1) : 0.0;
        const double count = 1.0 + 299.0 * t; // saw harmonic count 1 .. 300
        for (int i = 0; i < kCyc; ++i)
        {
            const double ph = kTwoPi * static_cast<double> (i) / static_cast<double> (kCyc);
            double y = 0.0;
            for (int h = 1; h <= 300; ++h)
            {
                const double w = std::clamp (count - h + 1.0, 0.0, 1.0);
                if (w > 0.0)
                    y += w * std::sin (h * ph) / static_cast<double> (h);
            }
            s[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)] = static_cast<float> (y * 0.5);
        }
    }
    return s;
}

std::vector<float> makeSyncLikeSamples (int frames)
{
    // Band-limited moving-edge sync-like table (harmonics 1 .. 256)
    std::vector<float> s (static_cast<size_t> (frames) * kCyc, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        const double t = frames > 1 ? static_cast<double> (f) / static_cast<double> (frames - 1) : 0.0;
        const double ratio = 1.0 + 5.0 * t; // moving sync edge
        for (int i = 0; i < kCyc; ++i)
        {
            const double ph = static_cast<double> (i) / static_cast<double> (kCyc);
            const double sp = std::fmod (ph * ratio, 1.0);
            const double env = 0.5 - 0.5 * std::cos (kTwoPi * ph);
            s[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)] = static_cast<float> ((2.0 * sp - 1.0) * env);
        }
    }
    // Band-limit to kCyc/2 - 1 by keeping Fourier partials <= 256 so level-0 cycle represents exact source frame
    std::vector<float> bl (static_cast<size_t> (frames) * kCyc, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        const float* src = s.data() + static_cast<size_t> (f) * kCyc;
        double c0 = 0.0;
        for (int i = 0; i < kCyc; ++i)
            c0 += src[i];
        c0 /= kCyc;
        std::vector<double> ch (257, 0.0), sh (257, 0.0);
        for (int h = 1; h <= 256; ++h)
        {
            double ca = 0.0, sa = 0.0;
            const double w = kTwoPi * h / kCyc;
            for (int i = 0; i < kCyc; ++i)
            {
                ca += src[i] * std::cos (w * i);
                sa += src[i] * std::sin (w * i);
            }
            ch[static_cast<size_t> (h)] = 2.0 * ca / kCyc;
            sh[static_cast<size_t> (h)] = 2.0 * sa / kCyc;
        }
        for (int i = 0; i < kCyc; ++i)
        {
            double y = c0;
            const double ph = kTwoPi * i / kCyc;
            for (int h = 1; h <= 256; ++h)
                y += ch[static_cast<size_t> (h)] * std::cos (h * ph) + sh[static_cast<size_t> (h)] * std::sin (h * ph);
            bl[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)] = static_cast<float> (y);
        }
    }
    return bl;
}

std::vector<float> makeSteppedSamples (int frames)
{
    std::vector<float> s (static_cast<size_t> (frames) * kCyc, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        const int step = (f * 8) / std::max (1, frames); // 8 distinct plateaus
        const int harm = 1 + step * 3;
        for (int i = 0; i < kCyc; ++i)
        {
            const double ph = kTwoPi * static_cast<double> (i) / static_cast<double> (kCyc);
            s[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)] = static_cast<float> (0.8 * std::sin (harm * ph) + 0.2 * std::cos ((harm + 1) * ph));
        }
    }
    return s;
}

double reconstructFrameAndMaxRelErrorDb (const Wavetable& wt, const float* srcSamples, int frames, double& outMaxAbsOnSilence)
{
    double maxRms = 0.0;
    std::vector<double> frameRms (static_cast<size_t> (frames), 0.0);
    for (int f = 0; f < frames; ++f)
    {
        double sq = 0.0;
        for (int i = 0; i < kCyc; ++i)
        {
            const double v = srcSamples[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)];
            sq += v * v;
        }
        frameRms[static_cast<size_t> (f)] = std::sqrt (sq / kCyc);
        maxRms = std::max (maxRms, frameRms[static_cast<size_t> (f)]);
    }

    double worstDb = -200.0;
    outMaxAbsOnSilence = 0.0;
    const float sc = wt.scale();
    for (int f = 0; f < frames; ++f)
    {
        const Wavetable::KeyPair kp = wt.locate (static_cast<float> (f));
        const int16_t* a = wt.cycle (kp.a, 0);
        const int16_t* b = (wt.numKeys() > 1 && kp.w > 0.0f) ? wt.cycle (kp.a + 1, 0) : nullptr;
        double errSq = 0.0;
        for (int i = 0; i < kCyc; ++i)
        {
            const float va = static_cast<float> (a[i]) * sc;
            const float rec = b != nullptr ? va + (static_cast<float> (b[i]) * sc - va) * kp.w : va;
            const double d = static_cast<double> (rec) - static_cast<double> (srcSamples[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)]);
            errSq += d * d;
            if (frameRms[static_cast<size_t> (f)] <= 1.0e-6 * maxRms)
                outMaxAbsOnSilence = std::max (outMaxAbsOnSilence, std::fabs (static_cast<double> (rec)));
        }
        const double errRms = std::sqrt (errSq / kCyc);
        if (frameRms[static_cast<size_t> (f)] > 1.0e-6 * maxRms)
        {
            const double db = 20.0 * std::log10 (errRms / frameRms[static_cast<size_t> (f)] + 1.0e-12);
            worstDb = std::max (worstDb, db);
        }
    }
    return worstDb;
}
} // namespace

TEST (wavetable_storage_error_bounds_and_keys)
{
    // (a) Error bound: -50 dB keyframe blend + int16 quantisation (~ -96 dB relative to peak; allowance <= -49.0 dB relative to frame RMS)
    struct TableCase { const char* name; int frames; std::vector<float> samples; };
    std::vector<TableCase> cases;
    cases.push_back ({ "smooth_saw_1_300_256f", 256, makeSmoothSweepSamples (256) });
    cases.push_back ({ "sync_moving_edge_256f", 256, makeSyncLikeSamples (256) });
    cases.push_back ({ "stepped_8_plateaus_256f", 256, makeSteppedSamples (256) });
    cases.push_back ({ "silence_256f", 256, std::vector<float> (256u * kCyc, 0.0f) });
    cases.push_back ({ "single_frame_1f", 1, makeSmoothSweepSamples (1) });

    // Also include a table with interior silent frames surrounded by loud frames
    {
        std::vector<float> mixed = makeSmoothSweepSamples (64);
        for (int f = 16; f < 24; ++f)
            std::fill (mixed.begin() + static_cast<size_t> (f) * kCyc, mixed.begin() + static_cast<size_t> (f + 1) * kCyc, 0.0f);
        cases.push_back ({ "interior_silence_64f", 64, std::move (mixed) });
    }

    for (const auto& tc : cases)
    {
        auto wt = makeWavetableFromSamples (tc.samples.data(), tc.frames);
        CHECK (wt != nullptr);
        CHECK_EQ (wt->numFrames(), tc.frames);
        CHECK (wt->numKeys() >= 1 && wt->numKeys() <= tc.frames);
        CHECK_EQ (wt->keyFrame (0), 0);
        CHECK_EQ (wt->keyFrame (wt->numKeys() - 1), tc.frames - 1);
        for (int k = 1; k < wt->numKeys(); ++k)
            CHECK (wt->keyFrame (k) > wt->keyFrame (k - 1));

        double maxSilAbs = 0.0;
        const double worstDb = reconstructFrameAndMaxRelErrorDb (*wt, tc.samples.data(), tc.frames, maxSilAbs);
        std::printf ("INFO storage table %-24s frames=%3d keys=%3d worst_err_db=%7.2f max_sil_abs=%.2e\n",
                     tc.name, tc.frames, wt->numKeys(), worstDb, maxSilAbs);
        if (std::strcmp (tc.name, "silence_256f") == 0)
        {
            CHECK_EQ (wt->scale(), 0.0f);
            CHECK_EQ (maxSilAbs, 0.0);
        }
        else
        {
            CHECK (worstDb <= -49.0); // -50 dB keyframe blend + int16 quantisation allowance
            if (std::strcmp (tc.name, "interior_silence_64f") == 0)
                CHECK (maxSilAbs < 1.0e-5);
        }
    }
}

TEST (wavetable_storage_ram_and_load_time)
{
    // (b) RAM before and after spectrum for a 256-frame smooth sweep vs old 63,776 B * 256
    const std::vector<float> sweep256 = makeSmoothSweepSamples (256);
    const std::vector<float> sweep64 = makeSmoothSweepSamples (64);

    auto wt256 = makeWavetableFromSamples (sweep256.data(), 256);
    CHECK (wt256 != nullptr);
    const size_t oldBytes = size_t { 256 } * 63776u;
    const size_t newBytesNoSpec = wt256->memoryBytes();
    wt256->buildSpectrum();
    const size_t newBytesWithSpec = wt256->memoryBytes();
    std::printf ("INFO RAM 256f smooth sweep: keys=%d old=%zu B new_no_spec=%zu B (%.2f MB) new_with_spec=%zu B (%.2f MB)\n",
                 wt256->numKeys(), oldBytes, newBytesNoSpec, static_cast<double> (newBytesNoSpec) / 1.0e6,
                 newBytesWithSpec, static_cast<double> (newBytesWithSpec) / 1.0e6);
    CHECK (newBytesNoSpec < oldBytes / 2);
    CHECK (newBytesWithSpec > newBytesNoSpec);
    CHECK (newBytesWithSpec < oldBytes);

    // (c) Load time: makeWavetableFromSamples for 64 and 256 frames, 5 repeats, plus buildSpectrum for 256 frames
    double best64 = 1.0e9, sum64 = 0.0;
    double best256 = 1.0e9, sum256 = 0.0;
    double bestSpec256 = 1.0e9, sumSpec256 = 0.0;
    for (int r = 0; r < 5; ++r)
    {
        const auto t0 = std::chrono::steady_clock::now();
        auto w64 = makeWavetableFromSamples (sweep64.data(), 64);
        const auto t1 = std::chrono::steady_clock::now();
        auto w256 = makeWavetableFromSamples (sweep256.data(), 256);
        const auto t2 = std::chrono::steady_clock::now();
        w256->buildSpectrum();
        const auto t3 = std::chrono::steady_clock::now();
        const double ms64 = std::chrono::duration<double, std::milli> (t1 - t0).count();
        const double ms256 = std::chrono::duration<double, std::milli> (t2 - t1).count();
        const double msSpec = std::chrono::duration<double, std::milli> (t3 - t2).count();
        best64 = std::min (best64, ms64); sum64 += ms64;
        best256 = std::min (best256, ms256); sum256 += ms256;
        bestSpec256 = std::min (bestSpec256, msSpec); sumSpec256 += msSpec;
        CHECK (w64 != nullptr && w256 != nullptr);
    }
    std::printf ("INFO Mac load time (5 repeats): 64f best=%.2f ms mean=%.2f ms | 256f best=%.2f ms mean=%.2f ms | 256f buildSpectrum best=%.2f ms mean=%.2f ms\n",
                 best64, sum64 / 5.0, best256, sum256 / 5.0, bestSpec256, sumSpec256 / 5.0);
}

TEST (wavetable_storage_locate_correctness)
{
    // (d) locate() correctness at every virtual frame and fractional positions, a == last segment at pos = numFrames - 1
    const std::vector<float> sweep = makeSmoothSweepSamples (256);
    auto wt = makeWavetableFromSamples (sweep.data(), 256);
    CHECK (wt != nullptr);
    CHECK (wt->numKeys() < wt->numFrames());
    const int keys = wt->numKeys();
    const int frames = wt->numFrames();

    for (int v = 0; v < frames; ++v)
    {
        const Wavetable::KeyPair kp = wt->locate (static_cast<float> (v));
        CHECK (kp.a >= 0 && kp.a <= keys - 2);
        CHECK (kp.w >= 0.0f && kp.w <= 1.0f);
        const float ka = static_cast<float> (wt->keyFrame (kp.a));
        const float kb = static_cast<float> (wt->keyFrame (kp.a + 1));
        const float virt = ka + (kb - ka) * kp.w;
        CHECK_NEAR (virt, static_cast<float> (v), 1.0e-4);
    }
    const Wavetable::KeyPair kpEnd = wt->locate (static_cast<float> (frames - 1));
    CHECK_EQ (kpEnd.a, keys - 2);
    CHECK_EQ (kpEnd.w, 1.0f);

    const Wavetable::KeyPair kpNeg = wt->locate (-1.5f);
    CHECK_EQ (kpNeg.a, 0);
    CHECK_EQ (kpNeg.w, 0.0f);

    const Wavetable::KeyPair kpNan = wt->locate (std::numeric_limits<float>::quiet_NaN());
    CHECK_EQ (kpNan.a, 0);
    CHECK_EQ (kpNan.w, 0.0f);

    for (int v = 0; v < frames - 1; ++v)
    {
        for (float frac : { 0.1f, 0.25f, 0.5f, 0.75f, 0.9f })
        {
            const float pos = static_cast<float> (v) + frac;
            const Wavetable::KeyPair kp = wt->locate (pos);
            CHECK (kp.a >= 0 && kp.a <= keys - 2);
            CHECK (kp.w >= 0.0f && kp.w <= 1.0f);
            const float ka = static_cast<float> (wt->keyFrame (kp.a));
            const float kb = static_cast<float> (wt->keyFrame (kp.a + 1));
            const float virt = ka + (kb - ka) * kp.w;
            CHECK_NEAR (virt, pos, 1.0e-4);
        }
    }

    // Single-frame table
    const std::vector<float> one = makeSmoothSweepSamples (1);
    auto wt1 = makeWavetableFromSamples (one.data(), 1);
    CHECK (wt1 != nullptr);
    CHECK_EQ (wt1->numKeys(), 1);
    for (float pos : { -1.0f, 0.0f, 0.5f, 1.0f })
    {
        const Wavetable::KeyPair kp = wt1->locate (pos);
        CHECK_EQ (kp.a, 0);
        CHECK_EQ (kp.w, 0.0f);
    }
}

TEST (wavetable_storage_step_crossfade_across_segments)
{
    // (e) Step-path crossfade across 1, 2, and 3+ segments gives the same samples as reconstructing both virtual frames and blending
    const std::vector<float> sweep = makeSmoothSweepSamples (256);
    auto wt = makeWavetableFromSamples (sweep.data(), 256);
    CHECK (wt != nullptr);
    CHECK (wt->numKeys() < 200); // dropped frames exist so virtual frames hit interior segment weights

    // Pick pairs (fold, fnew) across 0, 1, 2, and >=3 segments (both directions)
    std::vector<std::pair<int, int>> pairs;
    for (int f0 = 1; f0 < 256; f0 += 17)
        for (int f1 = 2; f1 < 256; f1 += 19)
            pairs.emplace_back (f0, f1);

    WtOsc osc;
    Rng rng;
    OscTick t;
    t.wt = wt.get();
    t.semis = 52.0f;
    t.voices = 1;
    t.level = 0.8f;
    t.pan = 0.0f;
    t.smooth = false;
    t.active = true;

    double maxDiff = 0.0;
    uint64_t total3 = 0, total4 = 0;
    const double sr = 44100.0;
    for (const auto& pr : pairs)
    {
        const int fold = pr.first;
        const int fnew = pr.second;
        osc.clearState();
        osc.start (0.0f, 0.0f, rng);
        t.frame = WtOscStorageTest::positionOf (static_cast<float> (fold) + 0.5f, 256);   // the middle of the interval of the stepped frame
        osc.update (t, sr, rng);
        float tmpL[32], tmpR[32];
        osc.render (0, 32, tmpL, tmpR, nullptr, sr); // settles frameIdx[0] = fold

        // Now step to fnew in two split chunks (11 + 21 = 32)
        t.frame = WtOscStorageTest::positionOf (static_cast<float> (fnew) + 0.5f, 256);
        osc.update (t, sr, rng);
        const uint32_t phStart = WtOscStorageTest::phases (osc)[0];
        const float pgL = WtOscStorageTest::prevGainL0 (osc), cgL = WtOscStorageTest::curGainL0 (osc);
        const float pgR = WtOscStorageTest::prevGainR0 (osc), cgR = WtOscStorageTest::curGainR0 (osc);
        const float pInc = WtOscStorageTest::prevInc0 (osc), cInc = WtOscStorageTest::curInc0 (osc);
        const float invP = 1.0f / 32.0f;

        float L[32] = {}, R[32] = {};
        osc.render (0, 11, L, R, nullptr, sr);
        osc.render (11, 21, L + 11, R + 11, nullptr, sr);

        // Reference: reconstruct both virtual frames at level and blend per sample
        const float fmax = std::max (cInc, pInc) * static_cast<float> (sr);
        const float ratio = static_cast<float> (0.5 * sr) / std::max (fmax, 1.0f);
        const int level = wt->classicLevel (Wavetable::levelFor (ratio), ratio);
        const int N = Wavetable::size (level);
        const Wavetable::KeyPair kOld = wt->locate (static_cast<float> (fold));
        const Wavetable::KeyPair kNew = wt->locate (static_cast<float> (fnew));
        const float sc = wt->scale();
        const int16_t* oA = wt->cycle (kOld.a, level);
        const int16_t* oB = wt->numKeys() > 1 ? wt->cycle (kOld.a + 1, level) : oA;
        const int16_t* nA = wt->cycle (kNew.a, level);
        const int16_t* nB = wt->numKeys() > 1 ? wt->cycle (kNew.a + 1, level) : nA;

        uint32_t ph = phStart;
        for (int k = 0; k < 32; ++k)
        {
            const float tk = static_cast<float> (k + 1) * invP;
            const float p = static_cast<float> (ph >> 8) * (1.0f / 16777216.0f);
            const float pos = p * static_cast<float> (N);
            const int idx = std::clamp (static_cast<int> (pos), 0, N);
            const float fr = pos - static_cast<float> (idx);
            const float yOld = lerp (hermite (oA + idx, fr, sc), hermite (oB + idx, fr, sc), kOld.w);
            const float yNew = lerp (hermite (nA + idx, fr, sc), hermite (nB + idx, fr, sc), kNew.w);
            const float yRef = lerp (yOld, yNew, tk);
            const float refL = yRef * lerp (pgL, cgL, tk);
            const float refR = yRef * lerp (pgR, cgR, tk);
            maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (L[k] - refL)));
            maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (R[k] - refR)));
            ph += static_cast<uint32_t> (lerp (pInc, cInc, tk) * 4294967296.0f);
        }
        total3 += WtOscStorageTest::step3Reads (osc);
        total4 += WtOscStorageTest::step4Reads (osc);
    }
    std::printf ("INFO step crossfade sweep (%zu pairs): max_diff=%.3e step3_reads=%llu step4_reads=%llu\n",
                 pairs.size(), maxDiff, static_cast<unsigned long long> (total3), static_cast<unsigned long long> (total4));
    CHECK (maxDiff < 1.0e-5);
    CHECK (total3 > 0);
    CHECK (total4 > 0);

    // Also verify smooth=true jump path (|fpos - pfpos| >= 1.0) hits multi-read crossfade cleanly
    t.smooth = true;
    osc.clearState();
    osc.start (0.0f, 0.0f, rng);
    t.frame = 3.0f / 255.0f;
    osc.update (t, sr, rng);
    float jTmpL[32], jTmpR[32];
    osc.render (0, 32, jTmpL, jTmpR, nullptr, sr);
    t.frame = 200.0f / 255.0f;
    osc.update (t, sr, rng);
    float jL[32], jR[32];
    osc.render (0, 32, jL, jR, nullptr, sr);
    CHECK (WtOscStorageTest::step3Reads (osc) + WtOscStorageTest::step4Reads (osc) > 0);
}

TEST (wavetable_storage_on_demand_spectrum_and_morph)
{
    // (f) spectrumReady false after build, buildSpectrum makes it ready (thread-safe), morph output within -50 dB of float reference
    constexpr int kFrames = 256;
    std::vector<std::vector<float>> cc (kFrames, std::vector<float> (Wavetable::kHarmonics + 1, 0.0f));
    std::vector<std::vector<float>> ss = cc;
    for (int f = 0; f < kFrames; ++f)
    {
        const double t = static_cast<double> (f) / (kFrames - 1);
        const double damp = 0.02 + 0.5 * t;
        for (int h = 1; h <= 256; ++h)
        {
            const double amp = 0.5 / (static_cast<double> (h) * (1.0 + damp * static_cast<double> (h)));
            ss[static_cast<size_t> (f)][static_cast<size_t> (h)] = static_cast<float> (amp);
            cc[static_cast<size_t> (f)][static_cast<size_t> (h)] = static_cast<float> (0.15 * amp);
        }
    }

    Wavetable wt;
    wt.build (cc, ss, false);
    CHECK (! wt.spectrumReady());
    CHECK (wt.spectrum (0) == nullptr);
    CHECK (wt.numKeys() < kFrames); // exercises adaptive keyframe reduction as well

    auto refWt = WavetableStorageTest::makeFloatSpectrumReference (cc, ss);
    CHECK (refWt->spectrumReady());

    // Concurrent buildSpectrum calls on the same Wavetable
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
        threads.emplace_back ([&] { wt.buildSpectrum(); });
    for (auto& th : threads)
        th.join();
    CHECK (wt.spectrumReady());
    CHECK (wt.spectrum (0) != nullptr);

    MorphScratch scA, scB;
    std::vector<float> outA (static_cast<size_t> (kCyc) + 4, 0.0f);
    std::vector<float> outB (static_cast<size_t> (kCyc) + 4, 0.0f);
    double worstDb = -200.0;
    double worstDryDb = -200.0;
    const int morphTypes[] = { kMorphVocode, kMorphHarmonicStretch, kMorphSmear, kMorphLowPass, kMorphHighPass, kMorphTimeSkew };
    for (int type : morphTypes)
    {
        const float amt = (type == kMorphHighPass) ? 0.15f : 0.35f;
        const float pinc = (type == kMorphVocode) ? 0.0005f : 0.01f;
        for (float fpos : { 0.0f, 37.3f, 111.5f, 189.8f, 255.0f })
        {
            buildMorphCycle (*refWt, fpos, true, kMorphNone, 0.0f, 200, pinc, 44100.0, outB.data() + 1, scB);
            double drySq = 0.0;
            for (int i = 0; i < kCyc; ++i)
            {
                const double b = outB[static_cast<size_t> (i) + 1];
                drySq += b * b;
            }
            buildMorphCycle (wt, fpos, true, type, amt, 200, pinc, 44100.0, outA.data() + 1, scA);
            buildMorphCycle (*refWt, fpos, true, type, amt, 200, pinc, 44100.0, outB.data() + 1, scB);
            double errSq = 0.0, refSq = 0.0;
            for (int i = 0; i < kCyc; ++i)
            {
                const double a = outA[static_cast<size_t> (i) + 1];
                const double b = outB[static_cast<size_t> (i) + 1];
                errSq += (a - b) * (a - b);
                refSq += b * b;
            }
            if (refSq > 1.0e-12)
            {
                const double db = 10.0 * std::log10 (errSq / refSq + 1.0e-15);
                const double dryDb = 10.0 * std::log10 (errSq / std::max (refSq, drySq) + 1.0e-15);
                worstDryDb = std::max (worstDryDb, dryDb);
                if (type != kMorphHighPass)
                    worstDb = std::max (worstDb, db);
            }
        }
    }
    std::printf ("INFO spectrum morph vs float ref worst_err_db=%.2f (all types vs max(morph,dry): %.2f dB, keys=%d/%d)\n",
                 worstDb, worstDryDb, wt.numKeys(), kFrames);
    CHECK (worstDb <= -50.0);
    CHECK (worstDryDb <= -50.0);

    // Measure int16 quantisation max error in dB on the WTFRAME-CHECKSUM 2-frame sine table against unquantised float cycles
    {
        std::vector<std::vector<float>> c2 (2, std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f)), s2 = c2;
        s2[0][1] = 1.0f;
        s2[1][1] = -1.0f;
        Wavetable wt2;
        wt2.build (c2, s2, true);
        std::vector<float> f0 (Wavetable::kCycle + 4), f1 (Wavetable::kCycle + 4);
        for (int i = -1; i < Wavetable::kCycle + 2; ++i)
        {
            const float val = std::sin (static_cast<float> (kTwoPi * i / Wavetable::kCycle));
            f0[static_cast<size_t> (i + 1)] = val;
            f1[static_cast<size_t> (i + 1)] = -val;
        }
        WtOsc oInt;
        Rng rInt;
        oInt.start (0.25f, 0.0f, rInt);
        OscTick tk;
        tk.wt = &wt2; tk.voices = 1; tk.level = 1.0f; tk.smooth = true; tk.semis = 0.0f; tk.frame = WtOscStorageTest::positionOf (0.37f, 2); tk.jump = true; tk.active = true;
        float intL[320] = {}, intR[320] = {}, fltL[320] = {}, fltR[320] = {};
        uint32_t phF = 0x40000000u; // phase 0.25
        for (int p = 0; p < 10; ++p)
        {
            if (p > 0) tk.jump = false;
            oInt.update (tk, 48000.0, rInt);
            oInt.render (0, 32, intL + p * 32, intR + p * 32, nullptr, 48000.0);
            const float inc = WtOscStorageTest::curInc0 (oInt);
            const float gL = WtOscStorageTest::curGainL0 (oInt);
            const float gR = WtOscStorageTest::curGainR0 (oInt);
            WtOsc::renderPlain (fltL + p * 32, fltR + p * 32, 0, 32, phF, f0.data() + 1, f1.data() + 1, 0.37f, 0.37f,
                                static_cast<float> (Wavetable::kCycle), Wavetable::kCycle, gL, gL, gR, gR, inc, inc, 1.0f / 32.0f, 1.0f / 32.0f);
        }
        double maxErr = 0.0, maxSig = 0.0;
        for (int k = 0; k < 320; ++k)
        {
            maxErr = std::max (maxErr, static_cast<double> (std::fabs (intL[k] - fltL[k])));
            maxSig = std::max (maxSig, static_cast<double> (std::fabs (fltL[k])));
        }
        const double errDb = 20.0 * std::log10 (maxErr / maxSig + 1.0e-15);
        std::printf ("INFO WTFRAME float vs int16 max_err=%.3e max_err_db=%.2f dB\n", maxErr, errDb);
        CHECK (errDb < -90.0);
    }
}
