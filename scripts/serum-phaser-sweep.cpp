// SynthyBoy - gain and phase of the imported phaser filter against frequency, on a sine or white noise input (native side of a gain table).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
// Usage: serum-phaser-sweep TYPE STAGES NEG VAR_ON CUTOFF_HZ RESO VAR MIX F_LO F_HI COUNT [noise [MOD_RATE_HZ MOD_OCT] | match | roundtrip | impulse]
//   TYPE: PhsL | PhsH | PhsHL; NEG 0 / 1 (the N types); VAR_ON 0 / 1 (L6 / H6 / HL6 names); CUTOFF_HZ is the all-pass cutoff the filter runs on;
//   RESO, VAR, MIX in 0..1. Prints `f Hz  gain dB  phase deg` for COUNT log spaced sine frequencies from F_LO to F_HI (phase against the input);
//   the last argument `noise` prints the power gain of white noise per third octave band instead.
//   `roundtrip` prints the gain and phase of Filter::matchPhaserLatency itself (the half-band round trip) against the input.
//   `match` as the last argument measures against the input after the round trip of Filter::matchPhaserLatency (the phase relation the voice gives the dry branch).
//   Optional after `noise`: MOD_RATE_HZ MOD_OCT: the cutoff follows CUTOFF_HZ * 2^(MOD_OCT sin (2 pi MOD_RATE_HZ t)) per sample (processWithCutoffs, as the voice runs it).
// Build: c++ -O2 -std=c++17 -Icore/filters-extra/include scripts/serum-phaser-sweep.cpp build-dev/core/filters-extra/libsynthyboy_filters_extra.a -o OUT
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "synthyboy/filters/filter.h"

using namespace synthyboy::filters;

static void setup (Filter& f, int type, int stages, bool neg, bool varOn, float cutoff, float reso, float var, float mix)
{
    f.prepare (48000.0);
    f.setType (type);
    FilterParams p;
    p.jump = true;
    p.cutoff = cutoff;
    p.resonance = reso;
    p.var = var;
    p.mix = mix;
    p.classicImported = true;
    p.phaserStages = stages;
    p.phaserNegative = neg;
    p.phaserVar = varOn;
    f.setParams (p);
    f.reset();
}

int main (int argc, char** argv)
{
    if (argc < 12 || ! std::strcmp (argv[1], "--help"))
    {
        std::puts ("usage: serum-phaser-sweep TYPE(PhsL|PhsH|PhsHL) STAGES NEG VAR_ON CUTOFF_HZ RESO VAR MIX F_LO F_HI COUNT [noise [MOD_RATE_HZ MOD_OCT] | match | roundtrip | impulse]");
        return argc < 12 && std::strcmp (argv[1], "--help") ? 1 : 0;
    }
    const int type = ! std::strcmp (argv[1], "PhsL") ? static_cast<int> (FilterType::PhsL)
                   : ! std::strcmp (argv[1], "PhsH") ? static_cast<int> (FilterType::PhsH) : static_cast<int> (FilterType::PhsHL);
    const int stages = std::atoi (argv[2]);
    const bool neg = std::atoi (argv[3]) != 0, varOn = std::atoi (argv[4]) != 0;
    const float cutoff = static_cast<float> (std::atof (argv[5])), reso = static_cast<float> (std::atof (argv[6])), var = static_cast<float> (std::atof (argv[7])), mix = static_cast<float> (std::atof (argv[8]));
    const double lo = std::atof (argv[9]), hi = std::atof (argv[10]);
    const int count = std::atoi (argv[11]);
    const bool noise = argc > 12 && ! std::strcmp (argv[12], "noise");
    const bool match = argc > 12 && ! std::strcmp (argv[12], "match");
    const bool roundTrip = argc > 12 && ! std::strcmp (argv[12], "roundtrip");
    const double sr = 48000.0;
    if (argc > 12 && ! std::strcmp (argv[12], "impulse"))
    {
        Filter f, g;
        setup (f, type, stages, neg, varOn, cutoff, reso, var, mix);
        setup (g, type, stages, neg, varOn, cutoff, reso, var, mix);
        std::printf ("n  filter  roundtrip\n");
        for (int i = 0; i < 24; ++i)
        {
            const float in = i == 0 ? 1.0f : 0.0f;
            float h = 0.0f;
            g.matchPhaserLatency (&in, &h, 1, 0);
            std::printf ("%2d %+8.4f %+8.4f\n", i, f.process (in), h);
        }
        return 0;
    }
    if (noise)
    {
        Filter f;
        setup (f, type, stages, neg, varOn, cutoff, reso, var, mix);
        std::mt19937 rng (1);
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        const int n = 1 << 18;
        std::vector<float> in (n), out (n), cuts (n);
        const double modRate = argc > 13 ? std::atof (argv[13]) : 0.0, modOct = argc > 14 ? std::atof (argv[14]) : 0.0;
        for (int i = 0; i < n; ++i)
        {
            in[i] = 0.05f * u (rng);
            cuts[i] = static_cast<float> (cutoff * std::pow (2.0, modOct * std::sin (2.0 * M_PI * modRate * i / sr)));
        }
        if (modRate > 0.0)
            f.processWithCutoffs (in.data(), out.data(), cuts.data(), n);
        else
            for (int i = 0; i < n; ++i)
                out[i] = f.process (in[i]);
        // power per band by a Goertzel-free DFT on a grid of band centres (Hann windowed blocks of 4096, averaged)
        const int blk = 4096;
        for (int k = 0; k < count; ++k)
        {
            const double fc = lo * std::pow (hi / lo, count > 1 ? static_cast<double> (k) / (count - 1) : 0.0);
            double pin = 0.0, pout = 0.0;
            int cnt = 0;
            for (int b0 = 8192; b0 + blk <= n; b0 += blk)
                for (int m = -4; m <= 4; ++m)
                {
                    const double fr = fc * std::pow (2.0, m / 24.0);
                    double ri = 0, ii = 0, ro = 0, io = 0;
                    for (int i = 0; i < blk; ++i)
                    {
                        const double w = 0.5 - 0.5 * std::cos (2.0 * M_PI * i / blk), ph = 2.0 * M_PI * fr * (b0 + i) / sr;
                        ri += w * in[b0 + i] * std::cos (ph); ii += w * in[b0 + i] * std::sin (ph);
                        ro += w * out[b0 + i] * std::cos (ph); io += w * out[b0 + i] * std::sin (ph);
                    }
                    pin += ri * ri + ii * ii; pout += ro * ro + io * io; ++cnt;
                }
            std::printf ("%9.1f %+8.2f\n", fc, 10.0 * std::log10 (pout / pin));
        }
        return 0;
    }
    for (int k = 0; k < count; ++k)
    {
        const double fr = lo * std::pow (hi / lo, count > 1 ? static_cast<double> (k) / (count - 1) : 0.0);
        Filter f;
        setup (f, type, stages, neg, varOn, cutoff, reso, var, mix);
        const int n = 48000;
        double ri = 0, ii = 0, ro = 0, io = 0;
        constexpr int kBlock = 16;   // the voice runs the filter in blocks of its control period
        for (int b = 0; b < n; b += kBlock)
        {
            float in[kBlock], y[kBlock], ref[kBlock];
            for (int j = 0; j < kBlock; ++j)
                in[j] = 0.01f * static_cast<float> (std::sin (2.0 * M_PI * fr * (b + j) / sr));
            if (roundTrip)
                f.matchPhaserLatency (in, y, kBlock, 1);
            else
                f.process (in, y, kBlock);
            if (match)
                f.matchPhaserLatency (in, ref, kBlock, 0);
            else
                std::memcpy (ref, in, sizeof in);
            for (int j = 0; j < kBlock; ++j)
                if (b + j >= 24000)
                {
                    const double ph = 2.0 * M_PI * fr * (b + j) / sr;
                    ri += ref[j] * std::cos (ph); ii += ref[j] * std::sin (ph);
                    ro += y[j] * std::cos (ph); io += y[j] * std::sin (ph);
                }
        }
        const double gain = std::hypot (ro, io) / std::hypot (ri, ii);
        const double phase = std::atan2 (io, ro) - std::atan2 (ii, ri);
        std::printf ("%9.1f %+8.2f %+8.1f\n", fr, 20.0 * std::log10 (gain), std::fmod (phase * 180.0 / M_PI + 540.0, 360.0) - 180.0);
    }
    return 0;
}
