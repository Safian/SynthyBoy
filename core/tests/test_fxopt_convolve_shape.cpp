// SynthyBoy - core tests: the IR shaper of Convolve compared with its scalar gain law.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <vector>
#include "convolve.h"
#include "test_runner.h"

namespace synthyboy::fx
{
/** The gain law: scalar attack and decay applied to the stretched IR, then IR gain
    and the wet coefficient. This is not the selected waveform, and deliberately excludes the time-varying
    damp filter, tone filter, minimum-phase conversion and output LEVEL trim. */
struct ConvolveGainEnvelope
{
    int frames = 0, attackFrames = 0, predelayFrames = 0, peakFrame = 0;
    double sampleRate = 48000.0, decayPerFrame = 0.0, wetGain = 0.0;

    ConvolveGainEnvelope (int rawFrames, double rawRate, double sr, const ConvolveShape& shape, float predelayMs,
                          float irGainDb, float mix) noexcept
        : sampleRate (sr > 0.0 ? sr : 48000.0)
    {
        frames = convolveTargetFrames (rawFrames, rawRate, sampleRate, shape.size);
        attackFrames = std::min (frames, static_cast<int> (std::round (std::max (0.0f, shape.attack) * sampleRate)));
        predelayFrames = static_cast<int> (std::round (std::clamp (static_cast<double> (predelayMs) * 0.001, 0.0, kConvolveMaxPredelaySec) * sampleRate));
        if (shape.decay > 0.0f)
            decayPerFrame = 6.0 / (static_cast<double> (shape.decay) * sampleRate);
        // The attack x exponential is unimodal, including the zero-attack / full-decay edges.
        double peak = attackFrames;
        if (decayPerFrame > 0.0 && attackFrames > 0)
            peak = std::min (peak, 1.0 / decayPerFrame);
        peakFrame = predelayFrames + std::clamp (static_cast<int> (std::round (peak)), 0, std::max (0, frames - 1));
        wetGain = std::sin (std::clamp (static_cast<double> (mix), 0.0, 1.0) * kConvolvePi * 0.5);
        wetGain *= wetGain;
        wetGain *= std::pow (10.0, std::clamp (static_cast<double> (irGainDb), -40.0, 24.0) / 20.0);
        // the engine scales the finished impulse to its peak
        const double top = atFrame (peakFrame);
        if (top > 1.0e-12)
            wetGain *= wetGain / top;
    }

    double lengthSeconds() const noexcept { return (predelayFrames + frames) / sampleRate; }
    double atFrame (int outputFrame) const noexcept
    {
        const int i = outputFrame - predelayFrames;
        if (i < 0 || i >= frames || wetGain == 0.0)
            return 0.0;
        double attack = 1.0;
        if (i < attackFrames)
        {
            const double t = static_cast<double> (i) / attackFrames;
            attack = t;
        }
        return wetGain * attack * std::exp (-decayPerFrame * i);
    }

    /** Max gain of a run of frames. */
    double maxInFrames (int first, int last) const noexcept
    {
        first = std::max (first, predelayFrames);
        last = std::min (last, predelayFrames + frames - 1);
        if (first > last)
            return 0.0;
        return std::max ({ atFrame (first), atFrame (last), atFrame (std::clamp (peakFrame, first, last)),
                           atFrame (std::clamp (peakFrame - 1, first, last)), atFrame (std::clamp (peakFrame + 1, first, last)) });
    }
};
} // namespace synthyboy::fx

namespace fx = synthyboy::fx;

TEST (convolve_shape_matches_shaped_ir_gain_envelope)
{
    // A constant impulse makes the shaped impulse its own envelope. The finished peak is IR Gain; the engine starts one sample late,
    // so the curves are compared against a reference frame and not sample for sample from the first.
    const double gain = std::pow (10.0, -6.0 / 20.0);
    for (double sr : { 44100.0, 48000.0 })
        for (float size : { 10.0f, 100.0f, 1000.0f })
        {
            const int rawFrames = 2400;
            const double rawRate = 48000.0;
            const std::vector<float> raw (rawFrames, 0.5f);
            fx::Convolve conv;
            conv.prepare (sr, 512);
            conv.params.hostRate = sr;
            for (float attack : { 0.0f, 10.0f, 2000.0f })
                for (float decay : { 40000.0f, 400.0f, 100.0f })
                {
                    const auto shape = fx::convolveShape (size, attack, decay);
                    conv.params.size = shape.size;
                    conv.params.attack = shape.attack;
                    conv.params.decay = shape.decay;
                    conv.params.irGain = -6.0f;
                    std::vector<float> l, r;
                    const int frames = conv.shapedIr (raw.data(), rawFrames, 1, rawRate, l, r);
                    CHECK_EQ (frames, fx::convolveTargetFrames (rawFrames, rawRate, sr, shape.size));
                    const fx::ConvolveGainEnvelope model (rawFrames, rawRate, sr, shape, 73.0f, -6.0f, 1.0f);
                    CHECK_EQ (model.frames, frames);
                    CHECK_NEAR (static_cast<double> (*std::max_element (l.begin(), l.end())), gain, 1e-4);
                    CHECK_NEAR (model.maxInFrames (0, model.predelayFrames + frames), gain, 1e-4);
                    const int ref = frames / 2;
                    for (int n = 1; n < frames - 8; n += std::max (1, frames / 30))
                        CHECK (std::abs (l[n] * model.atFrame (model.predelayFrames + ref) - l[ref] * model.atFrame (model.predelayFrames + n)) < 0.00002);
                    CHECK_EQ (model.atFrame (model.predelayFrames - 1), 0.0);
                    CHECK_EQ (model.atFrame (model.predelayFrames + frames), 0.0);
                    const fx::ConvolveGainEnvelope dry (rawFrames, rawRate, sr, shape, 73.0f, -6.0f, 0.0f);
                    CHECK_EQ (dry.atFrame (model.predelayFrames + frames / 2), 0.0);
                }
        }
}

TEST (convolve_shape_size_decay_mix_and_short_ir_bin_edges)
{
    const auto full = fx::convolveShape (100.0f, 0.0f, 40000.0f);
    CHECK_EQ (full.size, 1.0f);
    CHECK_EQ (full.decay, 0.0f);
    CHECK_NEAR (fx::convolveShape (10.0f, 0.0f, 1000.0f).size, 0.2f, 1e-4f);
    CHECK_NEAR (fx::convolveShape (1000.0f, 0.0f, 1000.0f).size, 5.0f, 1e-3f);
    CHECK_NEAR (fx::convolveShape (100.0f, 0.0f, 1000.0f).decay, 1.0f, 1e-3f);
    CHECK (fx::convolveShape (100.0f, 0.0f, 0.0f).decay > 0.0f);                 // 0 is silence, not "no decay"
    CHECK (fx::convolveShape (100.0f, 0.0f, 0.0f).decay < 1e-5f);
    // the wet coefficient of the Mix knob is sin^2 (MixGains)
    const fx::ConvolveGainEnvelope half (1, 48000.0, 48000.0, full, 73.0f, 0.0f, 0.5f);
    CHECK (std::abs (half.atFrame (half.predelayFrames) - 0.5) < 1e-8);
    CHECK_EQ (half.maxInFrames (half.predelayFrames - 17, half.predelayFrames + 17), half.wetGain);
    CHECK_EQ (half.maxInFrames (0, half.predelayFrames - 1), 0.0);
    CHECK_EQ (half.maxInFrames (half.predelayFrames + 1, half.predelayFrames + 20), 0.0);
    CHECK_EQ (fx::convolveTargetFrames (fx::kConvolveMaxIrFrames, 48000.0, 48000.0, 5.0f), fx::kConvolveMaxIrFrames);
    const auto shape = fx::convolveShape (100.0f, 10.0f, 50.0f);
    const fx::ConvolveGainEnvelope model (48000, 48000.0, 48000.0, shape, 13.0f, 0.0f, 1.0f);
    for (int first = model.predelayFrames - 32; first < model.frames + model.predelayFrames; first += 127)
    {
        double maximum = 0.0;
        for (int i = first; i <= first + 126; ++i)
            maximum = std::max (maximum, model.atFrame (i));
        CHECK (std::abs (maximum - model.maxInFrames (first, first + 126)) < 1e-12);
    }
}

TEST (convolve_shape_predelay_matches_processed_impulse)
{
    for (double sr : { 44100.0, 48000.0 })
        for (bool tempoSync : { false, true })
        {
            constexpr int rawFrames = 64;
            std::vector<float> raw (rawFrames, 0.5f);
            fx::Convolve conv;
            conv.prepare (sr, 512);
            conv.params.preDelay = 0.073f;
            conv.params.bpm = tempoSync;
            conv.params.tempoBpm = 100.0;
            conv.params.preDelayBeats = 0.25;
            const auto shape = fx::convolveShape (100.0f, 0.0f, 40000.0f);
            const float predelayMs = tempoSync ? 150.0f : 73.0f;
            const fx::ConvolveGainEnvelope model (rawFrames, sr, sr, shape, predelayMs, 0.0f, 1.0f);
            CHECK (conv.loadIr (raw.data(), rawFrames, 1, sr));
            std::vector<float> l (model.predelayFrames + rawFrames + 8), r (l.size());
            l[0] = r[0] = 1.0f;
            conv.process (l.data(), r.data(), static_cast<int> (l.size()));
            for (int i = 0; i < model.predelayFrames + rawFrames; ++i)
            {
                const double expected = i == model.predelayFrames ? 0.0 : model.atFrame (i); // the impulse starts one sample late
                CHECK (std::abs (l[i] - expected) < 0.00002);
                CHECK (std::abs (r[i] - expected) < 0.00002);
            }
        }
}
