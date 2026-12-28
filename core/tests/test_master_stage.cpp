// SynthyBoy - engine tests: the master stage of the engine (dsp/master_stage.h: smoothed master volume, stereo routing, Direct sum, safety limit) gives, in its hoisted scalar form and in its NEON form,
// the samples of the per sample loop it replaced (stageReference), to the bit, and leaves the volume smoother in the same state. Random blocks and special values (NaN, infinities, both zeros, subnormals,
// values around the 1.8 knee, huge values), every length 1 .. 32, every position in the control period, ramping and settled volume, routing on and off, a Direct gain that moves or stays.
// Compiled with the NEON forms on (also on Apple's arm64) and without fused multiply-add; links nothing of the engine.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "dsp/classic_master_gain.h"
#include "dsp/master_stage.h"
#include "test_runner.h"

using namespace synthyboy::synth;

namespace
{
uint32_t gState = 7771u;
uint32_t next() { gState ^= gState << 13; gState ^= gState >> 17; gState ^= gState << 5; return gState; }
float uni() { return static_cast<float> (next() >> 8) * (1.0f / 16777216.0f); }
float fromBits (uint32_t u) { float f; std::memcpy (&f, &u, 4); return f; }
uint32_t bitsOf (float f) { uint32_t u; std::memcpy (&u, &f, 4); return u; }

const float kSpecial[] = { 0.0f, -0.0f, 1.0f, -1.0f, 4.0f, -4.0f, 4.0000005f, -4.0000005f, 3.9999998f, 1.8f, 5.5f, -7.0f, 100.0f, 3.0e38f, -3.0e38f, std::numeric_limits<float>::infinity(),
                           -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(), -std::numeric_limits<float>::quiet_NaN(), 1.0e-40f, -1.0e-40f, 1.0e-20f, 0.9f };

float sampleOf (int style)
{
    switch (style)
    {
        case 0: return kSpecial[next() % (sizeof (kSpecial) / sizeof (kSpecial[0]))];
        case 1: return 1.6f * uni() - 0.8f;
        case 2: return 5.0f * uni() - 2.5f;        // often past the knee
        case 3: return fromBits (next());
        default: return next() % 12 == 0 ? kSpecial[next() % (sizeof (kSpecial) / sizeof (kSpecial[0]))] : 3.0f * (uni() - 0.5f);
    }
}

long long run (bool lanes, int reps, long long& samples)
{
    long long bad = 0;
    for (int rep = 0; rep < reps; ++rep)
    {
        LinearSmoother a, b;
        a.reset (44100.0, 0.02);
        b.reset (44100.0, 0.02);
        const float g0 = 0.05f + 3.0f * uni();
        a.setCurrentAndTarget (g0);
        b.setCurrentAndTarget (g0);
        int controlPos = 0;
        for (int blk = 0; blk < 80; ++blk)
        {
            if (blk % 9 == 2)   // a new target: a ramp of 882 samples starts
            {
                const float t = rep % 5 == 0 ? 0.0f : 0.05f + 3.0f * uni();
                a.setTarget (t);
                b.setTarget (t);
            }
            const int n = 1 + static_cast<int> (next() % 32);
            synthyboy::synth::master::Params p;
            const int rmode = (rep + blk) % 4;   // routing off (exact zero), on, on with the -3 dB centre, off again
            p.routeSin = rmode == 0 || rmode == 3 ? 0.0f : (rmode == 1 ? 0.7071068f * uni() : 0.7071068f);
            p.routeCos = rmode == 0 || rmode == 3 ? 1.0f : std::sqrt (1.0f - p.routeSin * p.routeSin);
            p.directNow = (blk % 3 == 0) ? 0.0f : uni() * 2.0f;
            p.directPrev = (blk % 4 == 0) ? p.directNow : ((rep % 7 == 0 && blk % 5 == 0) ? -0.0f : uni() * 2.0f);
            p.controlPos = controlPos;
            const int style = (rep + blk / 3) % 5;
            std::vector<float> l (static_cast<size_t> (n)), r (static_cast<size_t> (n)), dl (static_cast<size_t> (n)), dr (static_cast<size_t> (n));
            for (auto& v : l) v = sampleOf (style);
            for (auto& v : r) v = sampleOf ((style + blk) % 5);
            for (auto& v : dl) v = sampleOf ((style + 1) % 5);
            for (auto& v : dr) v = sampleOf ((style + 2) % 5);
            std::vector<float> l1 = l, r1 = r;
            bool clipRef = false, clipStage = false;
            synthyboy::synth::master::stageReference (l.data(), r.data(), dl.data(), dr.data(), n, p, a, &clipRef);
            synthyboy::synth::master::stage (l1.data(), r1.data(), dl.data(), dr.data(), n, p, b, lanes, &clipStage);
            bad += (clipRef != clipStage);
            for (int i = 0; i < n; ++i)
            {
                const bool d = bitsOf (l[static_cast<size_t> (i)]) != bitsOf (l1[static_cast<size_t> (i)]) || bitsOf (r[static_cast<size_t> (i)]) != bitsOf (r1[static_cast<size_t> (i)]);
                bad += d;
                if (d && bad < 4)
                    std::printf ("    differ: rep %d blk %d i %d: %08x %08x vs %08x %08x\n", rep, blk, i, bitsOf (l[static_cast<size_t> (i)]), bitsOf (r[static_cast<size_t> (i)]), bitsOf (l1[static_cast<size_t> (i)]), bitsOf (r1[static_cast<size_t> (i)]));
            }
            bad += (a.settled() != b.settled()) || bitsOf (a.targetValue()) != bitsOf (b.targetValue());
            LinearSmoother pa = a, pb = b;   // the same state: the next samples are the same
            for (int k = 0; k < 3; ++k)
                bad += bitsOf (pa.next()) != bitsOf (pb.next());
            samples += n;
            controlPos = (controlPos + n) % kControlPeriod;
        }
    }
    return bad;
}
} // namespace

TEST (master_stage_hoisted_scalar_form_is_the_per_sample_loop)
{
    long long samples = 0;
    const long long bad = run (false, 600, samples);
    std::printf ("    %lld samples: %lld differ\n", samples, bad);
    CHECK_EQ (bad, 0);
}

#if !defined(__arm__)   // (the NEON of ARMv7 flushes subnormals whatever the float mode is: on 32 bit ARM only the flush-to-zero test below is the contract, the shell runs in that mode)
TEST (master_stage_neon_form_is_the_per_sample_loop)
{
    static_assert (SB_NEON == 1, "this test is built with the NEON forms on");
    long long samples = 0;
    const long long bad = run (true, 600, samples);
    std::printf ("    %lld samples: %lld differ\n", samples, bad);
    CHECK_EQ (bad, 0);
}
#endif

#if defined(__aarch64__) || defined(__arm__)
TEST (master_stage_neon_form_is_the_per_sample_loop_with_flush_to_zero_set)
{
#if defined(__aarch64__)
    uint64_t saved;
    asm volatile ("mrs %0, fpcr" : "=r"(saved));
    const uint64_t fz = saved | (1ull << 24);   // FPCR.FZ: what the MPC shell sets around the audio callback
    asm volatile ("msr fpcr, %0" :: "r"(fz) : "memory");
#else
    uint32_t saved;
    asm volatile ("vmrs %0, fpscr" : "=r"(saved));
    const uint32_t fz = saved | (1u << 24);   // FPSCR.FZ: the same bit on 32 bit ARM
    asm volatile ("vmsr fpscr, %0" :: "r"(fz) : "memory");
#endif
    long long samples = 0;
    const long long bad = run (true, 400, samples);
#if defined(__aarch64__)
    asm volatile ("msr fpcr, %0" :: "r"(saved) : "memory");
#else
    asm volatile ("vmsr fpscr, %0" :: "r"(saved) : "memory");
#endif
    std::printf ("    %lld samples: %lld differ\n", samples, bad);
    CHECK_EQ (bad, 0);
}
#endif

TEST (master_stage_clip_flag_reports_safety_limit)
{
    const int testLengths[] = { 1, 3, 4, 5, 127, 128 };
    for (int n : testLengths)
    {
        for (bool lanes : { false, true })
        {
            // (a) a block whose samples all stay at or below 1.8 in magnitude after the gain, including exactly 1.8 and -1.8: no clip
            {
                std::vector<float> l (static_cast<size_t> (n), 0.5f);
                std::vector<float> r (static_cast<size_t> (n), -0.5f);
                std::vector<float> dl (static_cast<size_t> (n), 0.0f);
                std::vector<float> dr (static_cast<size_t> (n), 0.0f);
                l[0] = 4.0f;
                r[0] = -4.0f;
                if (n > 1) { l[1] = -4.0f; r[1] = 4.0f; }
                if (n > 3) { l[3] = 4.0f; r[3] = -4.0f; }

                LinearSmoother a, b;
                a.reset (44100.0, 0.02);
                b.reset (44100.0, 0.02);
                a.setCurrentAndTarget (1.0f);
                b.setCurrentAndTarget (1.0f);

                master::Params p;
                p.controlPos = 0;
                bool clipRef = false, clipStage = false;
                auto lRef = l, rRef = r;
                auto lStage = l, rStage = r;

                master::stageReference (lRef.data(), rRef.data(), dl.data(), dr.data(), n, p, a, &clipRef);
                master::stage (lStage.data(), rStage.data(), dl.data(), dr.data(), n, p, b, lanes, &clipStage);

                CHECK_EQ (clipRef, false);
                CHECK_EQ (clipStage, false);
                for (int i = 0; i < n; ++i)
                {
                    CHECK_EQ (bitsOf (lRef[static_cast<size_t> (i)]), bitsOf (lStage[static_cast<size_t> (i)]));
                    CHECK_EQ (bitsOf (rRef[static_cast<size_t> (i)]), bitsOf (rStage[static_cast<size_t> (i)]));
                }
            }

            // (b) a block with ONE sample at 4.01 in the left channel at an index that is not a multiple of 4, and one with -4.1 in the right channel: clip
            {
                std::vector<float> l (static_cast<size_t> (n), 0.2f);
                std::vector<float> r (static_cast<size_t> (n), -0.2f);
                std::vector<float> dl (static_cast<size_t> (n), 0.0f);
                std::vector<float> dr (static_cast<size_t> (n), 0.0f);

                const size_t idxLeft = n >= 4 ? 3 : (n > 1 ? 1 : 0);
                const size_t idxRight = n >= 4 ? 1 : (n > 1 ? 1 : 0);
                l[idxLeft] = 4.01f;
                r[idxRight] = -4.1f;

                LinearSmoother a, b;
                a.reset (44100.0, 0.02);
                b.reset (44100.0, 0.02);
                a.setCurrentAndTarget (1.0f);
                b.setCurrentAndTarget (1.0f);

                master::Params p;
                p.controlPos = 0;
                bool clipRef = false, clipStage = false;
                auto lRef = l, rRef = r;
                auto lStage = l, rStage = r;

                master::stageReference (lRef.data(), rRef.data(), dl.data(), dr.data(), n, p, a, &clipRef);
                master::stage (lStage.data(), rStage.data(), dl.data(), dr.data(), n, p, b, lanes, &clipStage);

                CHECK_EQ (clipRef, true);
                CHECK_EQ (clipStage, true);
                for (int i = 0; i < n; ++i)
                {
                    CHECK_EQ (bitsOf (lRef[static_cast<size_t> (i)]), bitsOf (lStage[static_cast<size_t> (i)]));
                    CHECK_EQ (bitsOf (rRef[static_cast<size_t> (i)]), bitsOf (rStage[static_cast<size_t> (i)]));
                }
            }

            // (c) a block containing a NaN and nothing above 1.8: no clip
            {
                std::vector<float> l (static_cast<size_t> (n), 0.4f);
                std::vector<float> r (static_cast<size_t> (n), -0.4f);
                std::vector<float> dl (static_cast<size_t> (n), 0.0f);
                std::vector<float> dr (static_cast<size_t> (n), 0.0f);

                const float qnan = std::numeric_limits<float>::quiet_NaN();
                l[0] = qnan;
                if (n > 1) r[n - 1] = qnan;
                if (n > 3) l[3] = 4.0f;

                LinearSmoother a, b;
                a.reset (44100.0, 0.02);
                b.reset (44100.0, 0.02);
                a.setCurrentAndTarget (1.0f);
                b.setCurrentAndTarget (1.0f);

                master::Params p;
                p.controlPos = 0;
                bool clipRef = false, clipStage = false;
                auto lRef = l, rRef = r;
                auto lStage = l, rStage = r;

                master::stageReference (lRef.data(), rRef.data(), dl.data(), dr.data(), n, p, a, &clipRef);
                master::stage (lStage.data(), rStage.data(), dl.data(), dr.data(), n, p, b, lanes, &clipStage);

                CHECK_EQ (clipRef, false);
                CHECK_EQ (clipStage, false);
                for (int i = 0; i < n; ++i)
                {
                    CHECK_EQ (bitsOf (lRef[static_cast<size_t> (i)]), bitsOf (lStage[static_cast<size_t> (i)]));
                    CHECK_EQ (bitsOf (rRef[static_cast<size_t> (i)]), bitsOf (rStage[static_cast<size_t> (i)]));
                }
            }
        }
    }
}


TEST (classic_master_starts_at_a_quarter_and_snaps_at_the_measured_frame_after_reset)
{
    const float full = dbToGain (static_cast<float> (kClassicMasterTrimDb));
    ClassicMasterGain gain;
    struct Capture { float target, at5127; int snap; };
    // Stereo constant-amplitude ratios in fresh instances. Indices include every host sample before capture.
    for (const Capture c : { Capture { 0.125f, 0.16982922f, 20348 }, Capture { 1.0f, 0.73102349f, 29326 } })
    {
        CHECK (gain.settled());
        CHECK_NEAR (gain.targetValue() / full, 0.25f, 1.0e-7f);
        gain.setTarget (c.target * full);
        CHECK_NEAR (gain.next() / full, 0.25f, 1.0e-7f);
        for (int i = 1; i < c.snap; ++i)
        {
            const float sample = gain.next();
            if (i == 5127) CHECK_NEAR (sample / full, c.at5127, 2.0e-7f);
        }
        CHECK (!gain.settled());
        CHECK_EQ (gain.next(), c.target * full);
        CHECK (gain.settled());
        CHECK_EQ (gain.next(), c.target * full);
        gain.reset();
    }
}
