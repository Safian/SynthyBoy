// SynthyBoy - core tests: compare the native Chorus display model with the frozen DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <complex>
#include <vector>
#include "fx/fx_effects.h"
#include "test_runner.h"
#include "../../shell-mpc/ui/fx_displays/chorus.h"

using namespace synthyboy::synth;
namespace disp = synthyboy_mpc::ui::fxdisp;

namespace
{
constexpr int kImpulseLength = 65536;
constexpr float kCycle = 0.125f;
constexpr float kAmplitude = 0.001f;

std::complex<double> response (const std::vector<float>& impulse, float hz, float sampleRate)
{
    const auto step = std::polar (1.0, -6.283185307179586 * hz / sampleRate);
    auto z = std::complex<double> (1.0), sum = std::complex<double> ();
    for (float sample : impulse)
    {
        sum += static_cast<double> (sample) * z;
        z *= step;
    }
    return sum / static_cast<double> (kAmplitude);
}
}

TEST (chorus_display_matches_native_independent_filtered_feedback_taps)
{
    for (float sr : { 44100.0f, 48000.0f })
        for (int voices : { 1, 2, 4 })
            for (float fb : { -0.5f, 0.0f, 0.75f })
                for (int profile : { 0, 1, 2 })
                {
                    disp::ChorusState s;
                    s.sampleRate = sr;
                    s.voices = voices;
                    s.feedback = fb;
                    s.cutoffHz = profile == 0 ? 260.0f : 4000.0f;
                    s.spread = profile == 0 ? 1.0f : (profile == 1 ? 0.2f : 0.0f);
                    s.depth = profile == 0 ? 0.8f : 0.0f;
                    s.delay1Ms = 3.2f;
                    s.delay2Ms = 19.8f;
                    s.mix = profile == 1 ? 1.0f : 0.7f;
                    Chorus fx;
                    fx.prepare (sr);
                    Chorus::Params p;
                    p.rate = 0.0f;
                    p.depth = s.depth;
                    p.feedback = fb;
                    p.delay1 = s.delay1Ms * 0.001f;
                    p.delay2 = s.delay2Ms * 0.001f;
                    p.cutoff = s.cutoffHz;
                    p.spread = s.spread;
                    p.mix = s.mix;
                    p.voices = voices;
                    fx.set (p);
                    fx.setPhase (kCycle);
                    std::vector<float> l (kImpulseLength), r (kImpulseLength);
                    l[0] = r[0] = kAmplitude;
                    fx.process (l.data(), r.data(), kImpulseLength);
                    const disp::ChorusResponse modelL (s, 0, kCycle), modelR (s, 1, kCycle);
                    for (float hz : { 20.0f, 70.0f, 250.0f, 1000.0f, 5400.0f, 12000.0f, 19800.0f })
                    {
                        CHECK (std::abs (modelL.response (hz) - response (l, hz, sr)) < 0.008);
                        CHECK (std::abs (modelR.response (hz) - response (r, hz, sr)) < 0.008);
                    }
                }
}

TEST (chorus_display_models_voice_pair_motion_and_sync_rate)
{
    disp::ChorusState s;
    s.voices = 4;
    s.depth = 1.0f;
    s.delay1Ms = 2.0f;
    s.delay2Ms = 8.0f;
    s.sampleRate = 48000.0f;
    const auto ms = [&] (int voice, int tap, int channel, float cycle)
    {
        return 1000.0f * disp::chorusDelaySamples (s, voice, tap, channel, cycle) / s.sampleRate;
    };
    CHECK_NEAR (ms (0, 0, 0, 0.25f), 47.0f, 0.001f);
    CHECK_NEAR (ms (0, 1, 0, 0.25f), 23.0f, 0.001f);
    CHECK_NEAR (ms (0, 0, 1, 0.0f), ms (0, 0, 0, 0.25f), 0.001f);
    CHECK_NEAR (ms (3, 0, 0, 0.0625f), 50.0f, 0.001f); // outer pair base delay has converged to avg.
    s.depth = 0.0f;
    CHECK_NEAR (ms (0, 0, 0, 0.1f), 2.0f, 0.001f);
    CHECK_NEAR (ms (3, 0, 0, 0.2f), 5.0f, 0.001f);
    CHECK_NEAR (ms (3, 1, 1, 0.9f), 5.0f, 0.001f);
    CHECK_NEAR (disp::chorusRateHz (0.4f, 0, 8, 120.0), 0.4f, 0.001f);
    CHECK_NEAR (disp::chorusRateHz (0.4f, 1, 0, 120.0), 0.0f, 0.001f);
    CHECK_NEAR (disp::chorusRateHz (0.4f, 1, 8, 120.0), 2.0f, 0.001f);
    CHECK_NEAR (disp::chorusRateHz (0.4f, 2, 8, 120.0), 4.0f / 3.0f, 0.001f);
    CHECK_NEAR (disp::chorusRateHz (0.4f, 3, 8, 120.0), 3.0f, 0.001f);
    CHECK_NEAR (disp::chorusRateHz (0.4f, 1, 12, 120.0), 32.0f, 0.001f);
    s.mix = 0.0f;
    CHECK_NEAR (std::abs (disp::ChorusResponse (s, 1).response (1000.0f)), 1.0f, 0.000001);
}

TEST (chorus_display_draws_two_taps_per_channel_and_native_response_in_bounds)
{
    using namespace synthyboy_mpc;
    namespace gpu = synthyboy_mpc::overlay::gpu;
    const auto* old = ui::theme::g_look;
    auto theme = ui::theme::L();
    theme.fSmall = 14.0f;
    theme.gap = 8;
    theme.pad = 8;
    theme.curve = 1.5f;
    theme.curveBack = 1.0f;
    ui::theme::g_look = &theme;
    for (int voices : { 1, 4 })
        for (float rate : { 0.0f, 0.02f, 8.0f, 64.0f })
        {
            gpu::SceneData data;
            gpu::SceneBuilder sb (data);
            ui::Pen pen (sb, true);
            const ui::Rect plot { 12, 12, 506, 316 };
            disp::ChorusState s;
            s.voices = voices;
            s.rateHz = rate;
            s.depth = 1.0f;
            s.feedback = -0.95f;
            s.delay1Ms = 20.0f;
            disp::drawChorus (pen, sb, plot, plot, s, 192);
            CHECK (!sb.overflow);
            int curves = 0;
            for (uint32_t i = 0; i < data.numOps; ++i)
            {
                const auto& op = data.ops[i];
                if (op.op != gpu::kOpCurve)
                    continue;
                ++curves;
                CHECK (op.f[2] >= plot.x);
                CHECK (op.f[2] + op.f[3] <= plot.right());
                CHECK_EQ (static_cast<int> (op.f[1]), 192);
            }
            CHECK_EQ (curves, 4 * voices + 2);
            for (uint32_t i = 0; i < data.numPoints; ++i)
                CHECK (std::isfinite (data.y[i]) && data.y[i] >= plot.y && data.y[i] <= plot.bottom());
        }
    ui::theme::g_look = old;
}
