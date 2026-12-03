// SynthyBoy - core/fx-extra-b tests: the frozen reference of Convolve (archived-doc task T05).
// conv_reference_matches_live_at_pin proves, while nothing has changed yet, that the copy equals the live Convolve bit for bit (gate V0 then pins the checksums into kGolden and deletes this case).
// conv_reference_is_original asserts the checksums against kGolden for ever after (while kGolden is empty it prints UNPINNED and passes).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "conv_util.h"
#include "convolve.h"
#include "fxopt_util.h"
#include "ref/convolve_reference.h"
#include "test_runner.h"

namespace
{
// "ir=<frames> block=<n>" -> the checksum of the reference render (pinned with -ffp-contract=off)
const std::map<std::string, uint64_t> kGolden = {
    { "ir=1 block=1", 0xd844dedcb00887a8ull },
    { "ir=1 block=37", 0xd844dedcb00887a8ull },
    { "ir=1 block=512", 0xd844dedcb00887a8ull },
    { "ir=129 block=1", 0xac0f0af7768280d4ull },
    { "ir=129 block=37", 0xac0f0af7768280d4ull },
    { "ir=129 block=512", 0xac0f0af7768280d4ull },
    { "ir=3000 block=1", 0x42d559e22180e685ull },
    { "ir=3000 block=37", 0x42d559e22180e685ull },
    { "ir=3000 block=512", 0x42d559e22180e685ull },
    { "ir=20000 block=1", 0xded152c347b388f3ull },
    { "ir=20000 block=37", 0xded152c347b388f3ull },
    { "ir=20000 block=512", 0xded152c347b388f3ull },
};

template <class C>
fxopt::Program render (int irFrames, int block, const fxopt::Program& in)
{
    C convolve;
    convolve.prepare (44100.0, 512);
    const std::vector<float> ir = convutil::decayingNoise (irFrames, static_cast<double> (irFrames) * 0.3 + 1.0, 5);
    convolve.params.tone = 0.4f;
    convolve.params.preDelay = 0.01f;
    convolve.loadIr (ir.data(), irFrames, 1, 44100.0);
    fxopt::Program out = in;
    for (size_t pos = 0; pos < out.l.size(); pos += static_cast<size_t> (block))
    {
        const int n = static_cast<int> (std::min (static_cast<size_t> (block), out.l.size() - pos));
        convolve.process (out.l.data() + pos, out.r.data() + pos, n);
    }
    return out;
}

uint64_t hashOf (const fxopt::Program& p)
{
    std::vector<float> all (p.l);
    all.insert (all.end(), p.r.begin(), p.r.end());
    return fxopt::fnv1a (all.data(), all.size());
}

std::string keyOf (int irFrames, int block)
{
    char b[64];
    std::snprintf (b, sizeof b, "ir=%d block=%d", irFrames, block);
    return b;
}

const int kIrFrames[4] = { 1, 129, 3000, 20000 };
const int kBlocks[3] = { 1, 37, 512 };
} // namespace

TEST (conv_reference_is_original)
{
    if (kGolden.empty())
    {
        std::printf ("CONVOLVE-REF UNPINNED\n");
        return;
    }
    const fxopt::Program in = fxopt::makeProgram (40000, 44100.0, 13);
    for (const int irFrames : kIrFrames)
        for (const int block : kBlocks)
        {
            const auto it = kGolden.find (keyOf (irFrames, block));
            CHECK (it != kGolden.end());
            if (it == kGolden.end())
                continue;
            CHECK_EQ (hashOf (render<synthyboy::fx::ref::Convolve> (irFrames, block, in)), it->second);
        }
}

TEST (conv_live_matches_reference_across_ir_sizes_and_blocks)
{
    const fxopt::Program in = fxopt::makeProgram (80000, 44100.0, 13);
    const int irSizes[] = { 1, 129, 3000, 19200, 30870, 63945 };
    const int blocks[] = { 1, 37, 128, 512 };
    for (const int irFrames : irSizes)
    {
        for (const int block : blocks)
        {
            const fxopt::Program refOut = render<synthyboy::fx::ref::Convolve> (irFrames, block, in);
            const fxopt::Program liveOut = render<synthyboy::fx::Convolve> (irFrames, block, in);
            const float diffL = fxopt::maxAbsDiff (liveOut.l.data(), refOut.l.data(), refOut.l.size());
            const float diffR = fxopt::maxAbsDiff (liveOut.r.data(), refOut.r.data(), refOut.r.size());
            const float diff = std::max (diffL, diffR);
            const float peak = std::max (fxopt::maxAbs (refOut.l.data(), refOut.l.size()),
                                         fxopt::maxAbs (refOut.r.data(), refOut.r.size()));
            if (! (diff <= 1.5e-4f * std::max (1.0f, peak)))
            {
                size_t firstAt = 0;
                while (firstAt < refOut.l.size()
                       && std::fabs (liveOut.l[firstAt] - refOut.l[firstAt]) <= 1.5e-4f
                       && std::fabs (liveOut.r[firstAt] - refOut.r[firstAt]) <= 1.5e-4f)
                    ++firstAt;
                std::printf ("CONV-PARITY ir=%d block=%d maxAbs=%.6g firstAt=%zu (liveL=%.6g refL=%.6g)\n",
                             irFrames, block, static_cast<double> (diff), firstAt,
                             firstAt < liveOut.l.size() ? static_cast<double> (liveOut.l[firstAt]) : 0.0,
                             firstAt < refOut.l.size() ? static_cast<double> (refOut.l[firstAt]) : 0.0);
            }
            CHECK (diff <= 1.5e-4f * std::max (1.0f, peak));
        }
    }
}

TEST (conv_live_matches_reference_delayed_impulses)
{
    const double sr = 48000.0;
    const struct { int irFrames; int irDelay; int inDelay; int block; } cases[] = {
        { 19200, 4800, 4800, 32 },
        { 19200, 4800, 4800, 256 },
        { 63945, 25000, 3000, 32 },
        { 63945, 25000, 3000, 128 },
    };
    for (const auto& c : cases)
    {
        std::vector<float> ir (static_cast<size_t> (c.irFrames), 0.0f);
        ir[static_cast<size_t> (c.irDelay)] = 0.8f;
        for (int i = c.irDelay + 1; i < c.irFrames; ++i)
            ir[static_cast<size_t> (i)] = 0.2f * std::exp (-static_cast<float> (i - c.irDelay) / 4000.0f);

        const int total = 48000;
        std::vector<float> inL (static_cast<size_t> (total), 0.0f);
        inL[static_cast<size_t> (c.inDelay)] = 1.0f;

        auto run = [&] (auto& conv)
        {
            conv.prepare (sr, c.block);
            conv.loadIr (ir.data(), c.irFrames, 1, sr);
            std::vector<float> l = inL, r = inL;
            for (int pos = 0; pos < total; pos += c.block)
            {
                const int n = std::min (c.block, total - pos);
                conv.process (l.data() + pos, r.data() + pos, n);
            }
            return l;
        };
        synthyboy::fx::ref::Convolve refConv;
        synthyboy::fx::Convolve liveConv;
        const std::vector<float> refOut = run (refConv);
        const std::vector<float> liveOut = run (liveConv);
        const float diff = fxopt::maxAbsDiff (liveOut.data(), refOut.data(), refOut.size());
        if (! (diff <= 1.5e-5f))
        {
            size_t firstAt = 0;
            while (firstAt < refOut.size() && std::fabs (liveOut[firstAt] - refOut[firstAt]) <= 1.5e-5f)
                ++firstAt;
            std::printf ("CONV-DELAY-MISMATCH ir=%d d=%d+%d blk=%d maxDiff=%.6g firstAt=%zu live=%.6g ref=%.6g\n",
                         c.irFrames, c.irDelay, c.inDelay, c.block, static_cast<double> (diff), firstAt,
                         firstAt < liveOut.size() ? static_cast<double> (liveOut[firstAt]) : 0.0,
                         firstAt < refOut.size() ? static_cast<double> (refOut[firstAt]) : 0.0);
        }
        CHECK (diff <= 1.5e-5f);
    }
}

TEST (conv_live_matches_direct_and_beats_reference_speed)
{
    const int irFrames = 63945;
    const std::vector<float> ir = convutil::decayingNoise (irFrames, 18000.0, 17);
    const fxopt::Program in = fxopt::makeProgram (64000, 44100.0, 29);

    auto runConv = [&] (auto& conv)
    {
        conv.prepare (44100.0, 128);
        conv.params.mix = 1.0f;
        conv.loadIr (ir.data(), irFrames, 1, 44100.0);
        fxopt::Program out = in;
        for (size_t pos = 0; pos < out.l.size(); pos += 128)
        {
            const int n = static_cast<int> (std::min<size_t> (128, out.l.size() - pos));
            conv.process (out.l.data() + pos, out.r.data() + pos, n);
        }
        return out;
    };

    synthyboy::fx::Convolve live;
    synthyboy::fx::ref::Convolve ref;

    // Exact double-precision direct convolution check spanning Head (0..127), Stage 0 (128..3071), Stage 1 (3072..24575), Stage 2 (24576+)
    {
        const std::vector<float> burst (in.l.begin(), in.l.begin() + 512);
        const std::vector<double> direct = convutil::directConvolve (burst, ir, 0);
        live.prepare (44100.0, 128);
        live.params.mix = 1.0f;
        live.loadIr (ir.data(), irFrames, 1, 44100.0);
        std::vector<float> outL (direct.size(), 0.0f), outR (direct.size(), 0.0f);
        std::copy (burst.begin(), burst.end(), outL.begin());
        std::copy (burst.begin(), burst.end(), outR.begin());
        for (size_t pos = 0; pos < outL.size(); pos += 128)
        {
            const int n = static_cast<int> (std::min<size_t> (128, outL.size() - pos));
            live.process (outL.data() + pos, outR.data() + pos, n);
        }
        double maxErr = 0.0;
        for (size_t i = 0; i < direct.size(); ++i)
            maxErr = std::max (maxErr, std::fabs (static_cast<double> (outL[i]) - direct[i]));
        CHECK (maxErr <= 1.5e-4);
    }

    runConv (live);
    runConv (ref);
    fxopt::Program tmp = in;
    const double ratio = fxopt::cpuRatio (
        [&] {
            live.reset();
            tmp = in;
            for (size_t pos = 0; pos < tmp.l.size(); pos += 128)
                live.process (tmp.l.data() + pos, tmp.r.data() + pos, 128);
        },
        [&] {
            ref.reset();
            tmp = in;
            for (size_t pos = 0; pos < tmp.l.size(); pos += 128)
                ref.process (tmp.l.data() + pos, tmp.r.data() + pos, 128);
        },
        12);
    CHECK (ratio < 0.65);
}
