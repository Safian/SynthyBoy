// SynthyBoy - core tests: compare the frozen-phase flanger and phaser display models with the native DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <complex>
#include <vector>
#include "fx/fx_effects.h"
#include "test_runner.h"
#include "../../shell-mpc/ui/fx_displays/flanger.h"
#include "../../shell-mpc/ui/fx_displays/phaser.h"

using namespace synthyboy::synth;
namespace disp = synthyboy_mpc::ui::fxdisp;

namespace
{
constexpr int kImpulseLength = 32768;
constexpr float kCycle = 0.125f;
constexpr float kAmplitude = 0.001f;

double magnitude(const std::vector<float>& impulse, float hz, float sampleRate)
{
    const auto step = std::polar (1.0, -6.283185307179586 * hz / sampleRate);
    auto z = std::complex<double> (1.0), response = std::complex<double> ();
    for (float sample : impulse)
    {
        response += static_cast<double> (sample) * z;
        z *= step;
    }
    return std::abs (response) / kAmplitude;
}
}

TEST (flanger_display_matches_native_frozen_delay_including_zero_feedback)
{
    for (float sr : { 44100.0f, 48000.0f })
        for (float fb : { -0.5f, 0.0f, 0.5f })
        {
            disp::FlangerState s;
            s.sampleRate = sr;
            s.feedback = fb;
            s.mix = 1.0f;
            Flanger fx;
            fx.prepare (sr);
            Flanger::Params p;
            p.rate = 0.0f;
            p.depth = s.depth;
            p.feedback = fb;
            p.centerHz = s.centerHz;
            p.phaseOffset = s.phaseDeg / 360.0f;
            p.mix = s.mix;
            fx.set (p);
            fx.setPhase (kCycle);
            std::vector<float> l (kImpulseLength), r (kImpulseLength);
            l[0] = r[0] = kAmplitude;
            fx.process (l.data(), r.data(), kImpulseLength);
            for (float hz : { 50.0f, 250.0f, 500.0f, 1000.0f, 5400.0f, 12000.0f })
            {
                CHECK (std::abs (disp::flangerMagnitude (s, hz, 0, kCycle) - magnitude (l, hz, sr)) < 0.005);
                CHECK (std::abs (disp::flangerMagnitude (s, hz, 1, kCycle) - magnitude (r, hz, sr)) < 0.005);
            }
        }
}

TEST (phaser_display_matches_native_allpass_taps_and_feedback)
{
    for (float sr : { 44100.0f, 48000.0f })
        for (float blend : { 0.0f, 0.3f, 0.5f, 1.0f })
            for (float feedback : { 0.0f, 0.5f })
            {
                disp::PhaserState s;
                s.sampleRate = sr;
                s.blend = blend;
                s.feedback = feedback;
                s.depth2St = 12.0f;
                s.mix = 0.8f;
                Phaser fx;
                fx.prepare (sr);
                Phaser::Params p;
                p.rate = 0.0f;
                p.depthSemis = s.depthSt;
                p.depth2 = s.depth2St;
                p.centerHz = s.centerHz;
                p.phaseOffset = s.phaseDeg / 360.0f;
                p.blend = blend;
                p.feedback = feedback;
                p.mix = s.mix;
                fx.set (p);
                fx.setPhase (kCycle);
                std::vector<float> l (kImpulseLength), r (kImpulseLength);
                l[0] = r[0] = kAmplitude;
                fx.process (l.data(), r.data(), kImpulseLength);
                for (float hz : { 50.0f, 250.0f, 500.0f, 1000.0f, 5400.0f, 12000.0f })
                {
                    CHECK (std::abs (disp::phaserMagnitude (s, hz, 0, kCycle) - magnitude (l, hz, sr)) < 0.005);
                    CHECK (std::abs (disp::phaserMagnitude (s, hz, 1, kCycle) - magnitude (r, hz, sr)) < 0.005);
                }
            }
}
