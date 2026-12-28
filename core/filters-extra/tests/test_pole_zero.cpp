// SynthyBoy - core/filters-extra: the drawn poles and zeros of the PZ SVF against measured responses.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "test_runner.h"

#include <cmath>
#include <complex>
#include <vector>

#include "synthyboy/filters/space_filter.h"

using namespace synthyboy::filters;

namespace
{
float cutoffHz (float knob) { return kStageCutoffMinHz * std::pow (kStageCutoffMaxHz / kStageCutoffMinHz, knob); }

/** The response of the running filter (dB) at `hz` to a quiet impulse. */
double playedDb (const PoleZeroGraphs& graphs, StageFilterParams p, double hz)
{
    constexpr int kLength = 32768;
    std::vector<float> in (kLength, 0.0f), l (kLength), r (kLength);
    in[0] = 0.01f;
    SpaceFilter f;
    f.prepare (48000.0);
    f.draw (&graphs);
    f.set (static_cast<int> (FilterType::PZSVF), p, 0);
    for (int at = 0; at < kLength; at += 32)
        f.process (in.data() + at, in.data() + at, l.data() + at, r.data() + at, 32);
    std::complex<double> sum;
    for (int i = 0; i < kLength; ++i)
        sum += static_cast<double> (l[static_cast<size_t> (i)]) * std::polar (100.0, -2.0 * 3.14159265358979 * hz * i / 48000.0);
    return 20.0 * std::log10 (std::abs (sum));
}
} // namespace

TEST (pole_zero_sections_have_the_measured_responses)
{
    struct Point { double hz, db; };
    using K = PoleZeroKind;
    PoleZeroGraphs one, two, blend;
    for (auto& g : one.graph) g.section[0] = { K::zeros, 0.8f, 0.5f, 0.4f, 0.3f };
    for (auto& g : two.graph)
    {
        g.section[0] = { K::allPass, 0.4f, 0.5f, 0.6f, 0.25f };
        g.section[1] = { K::bandCut, 0.6f, 0.4f, 0.5f, 0.5f };
    }
    blend.graph[0].section[0] = { K::highPass, 0.3f, 0.5f, 0.5f, 0.5f };
    blend.graph[1].section[0] = { K::softNotch, 0.7f, 0.5f, 0.5f, 0.5f };
    blend.graph[1].gain = 0.3f;
    blend.graph[2].section[0] = { K::bandCut, 0.6f, 0.4f, 0.5f, 0.5f };
    blend.graph[3].section[0] = { K::zeros, 0.8f, 0.5f, 0.4f, 0.3f };
    for (auto& g : blend.graph) g.section[1] = { K::lowPass, 0.8f, 0.4f, 0.5f, 0.5f };
    StageFilterParams half, mixed;
    half.cutoffHz[0] = half.cutoffHz[1] = cutoffHz (0.5f);
    half.resonance = 0.5f;
    mixed.cutoffHz[0] = mixed.cutoffHz[1] = cutoffHz (0.6f);
    mixed.resonance = 0.6f;
    mixed.x = 0.4f;
    mixed.y = 0.7f;
    auto check = [] (PoleZeroGraphs& g, const StageFilterParams& p, float knob, std::vector<Point> points, double tolerance)
    {
        g.stamp();
        for (const Point& at : points)
        {
            const double drawn = 20.0 * std::log10 (poleZeroMagnitude (g, p.x, p.y, knob, p.resonance, 96000.0, static_cast<float> (at.hz)));
            CHECK (std::fabs (drawn - at.db) < tolerance);
            CHECK (std::fabs (playedDb (g, p, at.hz) - drawn) < 0.1);
        }
    };
    check (one, half, 0.5f, { { 130.81, -73.354 }, { 523.25, -59.210 }, { 1340.83, -41.916 }, { 9843.66, -15.290 } }, 0.02);
    check (two, half, 0.5f, { { 130.81, -11.108 }, { 523.25, -7.926 }, { 1340.83, -1.345 }, { 9843.66, -11.124 } }, 0.02);
    check (blend, mixed, 0.6f, { { 130.81, -22.258 }, { 523.25, -22.472 }, { 1340.83, -23.911 }, { 9843.66, 6.816 } }, 0.08);
}
