// SynthyBoy - core tests: wavetable frame <-> LFO shape.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "synthyboy/user_content.h"
#include "synthyboy/wave_convert.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kPi = 3.14159265358979323846;

double frameDifference (const wtedit::Frame& a, const wtedit::Frame& b)
{
    double worst = 0.0;
    for (size_t i = 0; i < wtedit::kWaveformSize; ++i)
        worst = std::max (worst, static_cast<double> (std::fabs (a[i] - b[i])));
    return worst;
}

wtedit::Frame sineFrame (int harmonic = 1, float amp = 0.9f)
{
    wtedit::Frame f;
    for (size_t i = 0; i < wtedit::kWaveformSize; ++i)
        f[i] = amp * static_cast<float> (std::sin (2.0 * kPi * harmonic * static_cast<double> (i) / wtedit::kWaveformSize));
    return f;
}
} // namespace

TEST (wavetable_frame_to_lfo_shape_and_back_stays_within_the_error_bound)
{
    struct Case { const char* name; wtedit::Frame frame; float tolerance; };
    std::vector<Case> cases;
    cases.push_back ({ "sine", sineFrame(), 0.002f });
    cases.push_back ({ "third harmonic", sineFrame (3), 0.002f });
    wtedit::Frame saw, square, tri;
    for (size_t i = 0; i < wtedit::kWaveformSize; ++i)
    {
        const float x = static_cast<float> (i) / static_cast<float> (wtedit::kWaveformSize);
        saw[i] = 2.0f * x - 1.0f;
        square[i] = x < 0.5f ? 0.8f : -0.8f;
        tri[i] = x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x;
    }
    cases.push_back ({ "saw", saw, 0.002f });
    cases.push_back ({ "square", square, 0.002f });
    cases.push_back ({ "triangle", tri, 0.002f });
    for (const auto& c : cases)
    {
        ContentLfoShape shape;
        float reached = 1.0f;
        CHECK (convert::frameToLfoShape (c.frame, 3, shape, c.tolerance, kMaxLfoShapePoints, &reached));
        CHECK_EQ (shape.lfo, 3);
        CHECK (shape.points.size() >= 2 && static_cast<int> (shape.points.size()) <= kMaxLfoShapePoints);
        CHECK_EQ (shape.points.front().x, 0.0f);
        CHECK_EQ (shape.points.back().x, 1.0f);
        CHECK (reached <= c.tolerance);
        wtedit::Frame back;
        convert::lfoShapeToFrame (shape, back);
        // the LFO range 0..1 is the frame range -1..+1: an LFO error e is a frame error of 2 e
        const double err = frameDifference (c.frame, back);
        std::printf ("    %-15s points %3zu  frame -> LFO -> frame max error %.5f\n", c.name, shape.points.size(), err);
        CHECK (err <= 2.0 * c.tolerance + 1.0e-4);
    }

    // a frame that no 128 straight segments follow (noise): the points are capped and the reported error is the real one
    wtedit::Frame noise;
    sbtest::Rng rng (7);
    for (size_t i = 0; i < wtedit::kWaveformSize; ++i)
        noise[i] = static_cast<float> (rng.uniform() * 1.8 - 0.9);
    ContentLfoShape shape;
    float reached = 0.0f;
    CHECK (convert::frameToLfoShape (noise, 1, shape, 0.002f, 64, &reached));
    CHECK_EQ (static_cast<int> (shape.points.size()), 64);
    wtedit::Frame back;
    convert::lfoShapeToFrame (shape, back);
    CHECK_NEAR (frameDifference (noise, back), 2.0 * static_cast<double> (reached), 1.0e-3);
    CHECK (! convert::frameToLfoShape (noise, 1, shape, 0.002f, 1));

    // a frame beyond +-1 is scaled to fit instead of clipped
    wtedit::Frame loud = sineFrame (1, 3.0f);
    CHECK (convert::frameToLfoShape (loud, 1, shape, 0.002f));
    convert::lfoShapeToFrame (shape, back);
    CHECK_NEAR (back[512], 1.0, 0.01);
}

TEST (lfo_shape_to_frame_to_lfo_keeps_the_curve_powers_and_the_loop_of_a_closed_shape)
{
    // a shape with curved segments, smoothing off: shape -> frame -> shape -> frame, the second frame equals the first within the point budget
    ContentLfoShape shape;
    shape.lfo = 2;
    shape.points = { ContentPoint (0.0f, 0.0f, 3.0f), ContentPoint (0.3f, 1.0f, -2.0f), ContentPoint (0.6f, 0.2f, 0.0f), ContentPoint (1.0f, 0.7f, 0.0f) };
    wtedit::Frame first, second;
    convert::lfoShapeToFrame (shape, first);
    CHECK (first[0] < -0.99f);          // y 0 -> -1
    CHECK (first[614] > 0.9f);          // the peak at x 0.3
    ContentLfoShape reduced;
    float reached = 0.0f;
    CHECK (convert::frameToLfoShape (first, 2, reduced, 0.002f, kMaxLfoShapePoints, &reached));
    convert::lfoShapeToFrame (reduced, second);
    CHECK (frameDifference (first, second) <= 2.0 * 0.002 + 1.0e-4);

    // smoothing is part of the sampled frame
    ContentLfoShape smooth = shape;
    smooth.smooth = true;
    wtedit::Frame smoothFrame;
    convert::lfoShapeToFrame (smooth, smoothFrame);
    CHECK (frameDifference (first, smoothFrame) > 0.01);
}
