// SynthyBoy - the vector forms of the single exact wavetable carrier against their scalar definitions.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <random>
#include <vector>

#include "../engine/osc/table_read.h"
#include "test_runner.h"

using namespace synthyboy::synth;

TEST (single_carrier_vector_forms_match_the_scalar_definitions)
{
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    constexpr int kFull = 2048;
    std::vector<float> cycle (kFull), packed (kFull + tableread::kOctaveGuard);
    for (auto& x : cycle)
        x = u (rng);
    double worst = 0.0;
    for (int size = 4; size <= kFull; size *= 2)
    {
        for (int i = 0; i < size; ++i)
            packed[tableread::kOctaveLead + i] = cycle[i * (kFull / size)];
        tableread::wrapOctaveTable (packed.data(), size);
        for (int round = 0; round < 64; ++round)
        {
            uint32_t turn[9];
            float out[9];
            for (auto& t : turn)
                t = rng();
            turn[0] = 0;
            turn[1] = 0xffffffffu;
            tableread::readOctaveRun (packed.data(), static_cast<unsigned> (size), turn, 9, out);
            for (int i = 0; i < 9; ++i)
                worst = std::max (worst, std::fabs (static_cast<double> (out[i]) - tableread::readOctaveTable (cycle.data(), kFull, static_cast<unsigned> (size), turn[i])));
        }
    }
    CHECK (worst < 3.0e-4); // white tables: every harmonic up to the last one at full level (sixteen taps of noise)

    // every call length: the state carries over between them
    float a[tableread::kHalfbandState] = {}, b[tableread::kHalfbandState] = {}, ha[tableread::kPlainHistory] = {}, hb[tableread::kPlainHistory] = {};
    worst = 0.0;
    double worstTaps = 0.0;
    for (int round = 0; round < 4 * kControlPeriod; ++round)
    {
        const int n = 1 + round % kControlPeriod;
        float x[2][kControlPeriod], y[kControlPeriod], amp[kControlPeriod], p[kControlPeriod], window[tableread::kPlainHistory + kControlPeriod];
        for (int k = 0; k < n; ++k)
        {
            for (auto& c : x)
                c[k] = u (rng);
            amp[k] = round % 2 ? 1.0f : u (rng);
            y[k] = tableread::halfbandSample (x[0][k] * amp[k], x[1][k] * amp[k], a);
            p[k] = x[1][k];
        }
        std::copy_n (ha, tableread::kPlainHistory, window);
        std::copy_n (p, n, window + tableread::kPlainHistory);
        std::copy_n (window + n, tableread::kPlainHistory, ha);
        tableread::halfbandRun (x[0], x[1], round % 2 ? nullptr : amp, n, b);
        tableread::filterPlain (p, n, hb, tableread::kWavetableTapsBand);
        for (int k = 0; k < n; ++k)
        {
            worst = std::max (worst, std::fabs (static_cast<double> (x[0][k]) - y[k]));
            worstTaps = std::max (worstTaps, std::fabs (static_cast<double> (p[k]) - tableread::filter (window + k, tableread::kWavetableTapsBand)));
        }
    }
    CHECK (worst < 2.0e-6);
    CHECK (worstTaps < 2.0e-6);
}
