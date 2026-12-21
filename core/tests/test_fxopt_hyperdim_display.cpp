// SynthyBoy - core tests: Hyper/Dimension display tap layout against native DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <vector>
#include "synthyboy/fx/hyper_dimension.h"
#include "test_runner.h"
#include "../../shell-mpc/ui/fx_displays/hyperdim.h"

namespace disp = synthyboy_mpc::ui::fxdisp;
using DSP = synthyboy::fx::HyperDimension;

namespace
{
// Catmull-Rom fractional-delay response of a unit impulse at a fixed delay,
// with the DSP writing the current input sample before reading its taps.
void addTap (std::vector<float>& expected, float ms, float sampleRate, float gain,
             int dimIndex = -1)
{
    const float samples = ms * 0.001f * sampleRate;
    const int d = static_cast<int> (samples);
    const float u = samples - static_cast<float> (d);
    const float u2 = u * u, u3 = u2 * u;
    const float weights[] = {
        -0.5f * u + u2 - 0.5f * u3,
        1.0f - 2.5f * u2 + 1.5f * u3,
        0.5f * u + 2.0f * u2 - 1.5f * u3,
        -0.5f * u2 + 0.5f * u3
    };
    for (int k = 0; k < 4; ++k)
    {
        const int n = d + k - 1;
        const float phase = 6.28318530718f * 0.25f * static_cast<float> (n) / sampleRate;
        // The graph uses the nominal amplitude; the native Dimension varies it at 0.25 Hz.
        const float mod = dimIndex < 0 ? 1.0f : 1.0f + (dimIndex < 2 ? 0.12f : -0.12f)
                               * ((dimIndex & 1) == 0 ? std::sin (phase) : std::cos (phase));
        expected[n] += gain * weights[k] * mod;
    }
}
}

TEST (hyperdim_display_taps_match_native_impulse)
{
    for (float sr : { 44100.0f, 48000.0f, 96000.0f })
        for (int count : { 0, 1, 4, 7 })
            for (float size : { 0.0f, 0.5f, 1.0f })
                for (float hm : { 0.0f, 0.5f, 1.0f })
                    for (float dm : { 0.0f, 0.5f, 1.0f })
                    {
                        disp::HyperDimState s;
                        s.unison = count; s.detune = 0.0f; s.hyperMix = hm; s.dimSize = size; s.dimMix = dm;
                        const auto taps = disp::hyperDimTaps (s);
                        DSP::Params p;
                        p.hyperUnison = count; p.hyperDetune = 0.0f; p.hyperMix = hm; p.dimSize = size; p.dimMix = dm;
                        DSP fx;
                        fx.setParams (p);
                        fx.prepare (sr, 512);
                        const int n = static_cast<int> (sr * 0.05f);
                        std::vector<float> l (n), r (n), expectedL (n), expectedR (n);
                        l[0] = r[0] = 1.0f;
                        fx.process (l.data(), r.data(), n);
                        expectedL[0] = expectedR[0] = taps.dry;
                        CHECK_EQ (taps.voices, count);
                        for (int v = 0; v < taps.voices; ++v)
                        {
                            const auto& t = taps.hyper[v];
                            addTap (expectedL, t.centerMs, sr, t.gain[0]);
                            addTap (expectedR, t.centerMs, sr, t.gain[1]);
                        }
                        for (int k = 0; k < DSP::kDimensionTaps; ++k)
                        {
                            const auto& t = taps.dimension[k];
                            addTap (expectedL, t.centerMs, sr, t.gain[0], k);
                            addTap (expectedR, t.centerMs, sr, t.gain[1], k);
                        }
                        float maxErrorL = 0.0f, maxErrorR = 0.0f;
                        for (int i = 0; i < n; ++i)
                        {
                            maxErrorL = std::max (maxErrorL, std::fabs (l[i] - expectedL[i]));
                            maxErrorR = std::max (maxErrorR, std::fabs (r[i] - expectedR[i]));
                        }
                        CHECK (maxErrorL < 0.001f);
                        CHECK (maxErrorR < 0.001f);
                    }
}

TEST (hyperdim_display_detune_range_contains_native_tap)
{
    for (float sr : { 44100.0f, 48000.0f, 96000.0f })
        for (float detune : { 0.0f, 0.25f, 1.0f })
            for (float rate : { 0.05f, 1.0f, 20.0f })
            {
                disp::HyperDimState s;
                s.unison = 1; s.detune = detune; s.hyperMix = 1.0f; s.dimMix = 0.0f;
                const auto tap = disp::hyperDimTaps (s).hyper[0];
                CHECK_NEAR (tap.excursionMs, 3.0f * detune, 1.0e-5f);
                DSP::Params p;
                p.hyperUnison = 1; p.hyperDetune = detune; p.hyperMix = 1.0f; p.hyperRate = rate; p.dimMix = 0.0f;
                DSP fx;
                fx.setParams (p);
                fx.prepare (sr, 512);
                // Sweep starting LFO phase independently of the test impulse.
                for (int k = 0; k < 8; ++k)
                {
                    const int warmup = static_cast<int> ((k / 8.0f) * sr / (rate * 0.85f));
                    std::vector<float> silenceL (512), silenceR (512);
                    fx.reset();
                    for (int i = 0; i < warmup; i += 512)
                        fx.process (silenceL.data(), silenceR.data(), std::min (512, warmup - i));
                    const int n = static_cast<int> (sr * 0.05f);
                    std::vector<float> l (n), r (n);
                    l[0] = r[0] = 1.0f;
                    fx.process (l.data(), r.data(), n);
                    const int lo = static_cast<int> ((tap.centerMs - tap.excursionMs) * sr * 0.001f) - 2;
                    const int hi = static_cast<int> (std::ceil ((tap.centerMs + tap.excursionMs) * sr * 0.001f)) + 2;
                    float maxInside = 0.0f, maxOutside = 0.0f;
                    for (int i = 0; i < n; ++i)
                        if (i >= lo && i <= hi)
                            maxInside = std::max (maxInside, std::fabs (l[i]));
                        else
                            maxOutside = std::max (maxOutside, std::fabs (l[i]));
                    CHECK (maxInside > 0.1f);
                    CHECK_EQ (maxOutside, 0.0f);
                }
            }
}

TEST (hyperdim_display_draws_only_audible_taps_inside_plot)
{
    namespace ui = synthyboy_mpc::ui;
    const auto previousLook = ui::theme::kLook1;
    const auto* previous = ui::theme::g_look;
    ui::theme::g_look = &ui::theme::kLook1;
    auto& look = ui::theme::kLook1;
    look.hair = 1.0f; look.curve = 2.0f;
    look.fSmall = 12.0f; look.fMin = 8.0f;
    look.grid = 0x112233; look.textFaint = 0x223344;
    look.textDim = 0x334455; look.flow[0] = 0x00aabb; look.flow[2] = 0xcc5500;
    for (const ui::Rect plot : { ui::Rect { 20, 40, 200, 80 }, ui::Rect { 20, 40, 460, 160 } })
        for (int count : { 0, 1, 7 })
            for (float hm : { 0.0f, 0.5f, 1.0f })
                for (float dm : { 0.0f, 1.0f })
                {
                    disp::HyperDimState s;
                    s.unison = count; s.hyperMix = hm; s.dimMix = dm;
                    s.detune = 1.0f; s.dimSize = 1.0f;
                    ui::gpu::SceneData data {};
                    ui::gpu::SceneBuilder sb (data);
                    ui::Pen pen (sb, true);
                    disp::drawHyperDim (pen, sb, plot, s);
                    CHECK (! sb.overflow);
                    int hyperBars = 0, dimensionBars = 0, dryBars = 0;
                    for (unsigned i = 0; i < data.numOps; ++i)
                    {
                        const auto& op = data.ops[i];
                        if (op.op != ui::gpu::kOpLine)
                            continue;
                        const float* v = op.f;
                        CHECK (v[0] >= plot.x && v[0] <= plot.right());
                        CHECK (v[2] >= plot.x && v[2] <= plot.right());
                        CHECK (v[1] >= plot.y && v[1] <= plot.bottom());
                        CHECK (v[3] >= plot.y && v[3] <= plot.bottom());
                        if (v[0] != v[2]) // horizontal range bars and baseline
                            continue;
                        if ((op.rgba >> 8) == look.flow[0]) ++hyperBars;
                        if ((op.rgba >> 8) == look.flow[2]) ++dimensionBars;
                        if ((op.rgba >> 8) == look.textFaint) ++dryBars;
                    }
                    const int expectedHyper = count <= 1 ? 2 * count : 2 * count - 2;
                    CHECK_EQ (hyperBars, hm > 0.0f ? expectedHyper : 0);
                    CHECK_EQ (dimensionBars, dm > 0.0f ? 4 : 0);
                    CHECK_EQ (dryBars, hm < 1.0f ? 2 : 0);
                }
    ui::theme::kLook1 = previousLook;
    ui::theme::g_look = previous;
}
