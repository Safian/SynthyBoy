// SynthyBoy - core tests: Convolve scalar gain display compared with the native IR shaper.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <vector>
#include "convolve.h"
#include "test_runner.h"

namespace fx = synthyboy::fx;

TEST (convolve_display_matches_shaped_ir_gain_envelope)
{
    // Compare with and without the scalar envelope, holding IR/stretch/law fixed. This cancels
    // resampling and the imported law's peak normalisation instead of assuming a synthetic waveform.
    for (double sr : { 44100.0, 48000.0 })
        for (bool classic : { false, true })
            for (float size : { 0.0f, 0.5f, 1.0f })
            {
                const int rawFrames = 2400;
                const double rawRate = 48000.0;
                std::vector<float> raw (rawFrames);
                for (int i = 0; i < rawFrames; ++i)
                    raw[i] = 0.5f + 0.2f * std::sin (0.03f * i);
                fx::Convolve conv;
                conv.prepare (sr, 512);
                conv.params.classicLaw = classic;
                conv.params.hostRate = sr;
                const float sourceSeconds = static_cast<float> (rawFrames / rawRate);
                conv.params.size = fx::convolveShape (size, 0.0f, 1.0f, sourceSeconds, classic).size;
                std::vector<float> baseL, baseR, shapedL, shapedR;
                const int frames = conv.shapedIr (raw.data(), rawFrames, 1, rawRate, baseL, baseR);
                CHECK_EQ (frames, fx::convolveTargetFrames (rawFrames, rawRate, sr, conv.params.size, classic));
                for (float attack : { 0.0f, 10.0f, 2000.0f })
                    for (float decay : { 0.0f, 0.4f, 1.0f })
                    {
                        const auto shape = fx::convolveShape (size, attack, decay, sourceSeconds, classic);
                        conv.params.size = shape.size;
                        conv.params.attack = shape.attack;
                        conv.params.decay = shape.decay;
                        conv.params.irGain = -6.0f;
                        CHECK_EQ (conv.shapedIr (raw.data(), rawFrames, 1, rawRate, shapedL, shapedR), frames);
                        const fx::ConvolveGainEnvelope model (rawFrames, rawRate, sr, shape, 73.0f, -6.0f, 1.0f, classic, false);
                        CHECK_EQ (model.frames, frames);
                        for (int n = 0; n < frames; n += std::max (1, frames / 30))
                        {
                            const double amp = model.atFrame (model.predelayFrames + n);
                            CHECK (std::abs (shapedL[n] - baseL[n] * amp) < 0.00002);
                        }
                        CHECK_EQ (model.atFrame (model.predelayFrames - 1), 0.0);
                        CHECK_EQ (model.atFrame (model.predelayFrames + frames), 0.0);
                        const fx::ConvolveGainEnvelope dry (rawFrames, rawRate, sr, shape, 73.0f, -6.0f, 0.0f, classic, false);
                        CHECK_EQ (dry.atFrame (model.predelayFrames + frames / 2), 0.0);
                    }
            }
}

TEST (convolve_display_size_decay_mix_and_short_ir_bin_edges)
{
    const auto full = fx::convolveShape (0.5f, 0.0f, 1.0f, 1.0f, false);
    CHECK_EQ (full.size, 1.0f);
    CHECK_EQ (full.decay, 0.0f);
    CHECK_EQ (fx::convolveShape (0.0f, 0.0f, 0.5f, 1.0f, false).size, 0.25f);
    CHECK_EQ (fx::convolveShape (1.0f, 0.0f, 0.5f, 1.0f, false).size, 4.0f);
    CHECK_EQ (fx::convolveShape (0.5f, 0.0f, 0.0f, 1.0f, false).decay, 0.01f);
    CHECK_EQ (fx::convolveShape (0.5f, 0.0f, 0.0f, 1.0f, true).decay, 0.0f);
    const fx::ConvolveGainEnvelope native (1, 48000.0, 48000.0, full, 73.0f, 0.0f, 0.5f, false, false);
    const fx::ConvolveGainEnvelope classic (1, 48000.0, 48000.0, full, 73.0f, 0.0f, 0.5f, false, true);
    CHECK (std::abs (native.atFrame (native.predelayFrames) - std::sqrt (0.5)) < 1e-8);
    CHECK (std::abs (classic.atFrame (classic.predelayFrames) - 0.5) < 1e-8);
    CHECK_EQ (native.maxInFrames (native.predelayFrames - 17, native.predelayFrames + 17), native.wetGain);
    CHECK_EQ (native.maxInFrames (0, native.predelayFrames - 1), 0.0);
    CHECK_EQ (native.maxInFrames (native.predelayFrames + 1, native.predelayFrames + 20), 0.0);
    CHECK_EQ (fx::convolveTargetFrames (fx::kConvolveMaxIrFrames, 48000.0, 48000.0, 4.0f, false), fx::kConvolveMaxIrFrames);
    for (bool law : { false, true })
    {
        const auto shape = fx::convolveShape (0.5f, 10.0f, 0.05f, 1.0f, law);
        const fx::ConvolveGainEnvelope model (48000, 48000.0, 48000.0, shape, 13.0f, 0.0f, 1.0f, law, false);
        for (int first = model.predelayFrames - 32; first < model.frames + model.predelayFrames; first += 127)
        {
            double maximum = 0.0;
            for (int i = first; i <= first + 126; ++i)
                maximum = std::max (maximum, model.atFrame (i));
            CHECK (std::abs (maximum - model.maxInFrames (first, first + 126)) < 1e-12);
        }
    }
}

TEST (convolve_display_predelay_matches_native_processed_impulse)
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
            const auto shape = fx::convolveShape (0.5f, 0.0f, 1.0f, static_cast<float> (rawFrames / sr), false);
            const float predelayMs = tempoSync ? 150.0f : 73.0f;
            const fx::ConvolveGainEnvelope model (rawFrames, sr, sr, shape, predelayMs, 0.0f, 1.0f, false, false);
            CHECK (conv.loadIr (raw.data(), rawFrames, 1, sr));
            std::vector<float> l (model.predelayFrames + rawFrames + 8), r (l.size());
            l[0] = r[0] = 1.0f;
            conv.process (l.data(), r.data(), static_cast<int> (l.size()));
            for (int i = 0; i < static_cast<int> (l.size()); ++i)
            {
                const double expected = model.atFrame (i) * 0.5;
                CHECK (std::abs (l[i] - expected) < 0.00002);
                CHECK (std::abs (r[i] - expected) < 0.00002);
            }
        }
}
