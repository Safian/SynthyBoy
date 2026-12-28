// SynthyBoy - engine tests: the level of the spectral morph types over the amount range (buildMorphCycle on a saw table and on a sparse "bell" table).
// Smear at 100 % and High Pass from 60 % gave silence, Random Amplitudes jumped between -73 dB and +6 dB from one step of the amount to the next.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <vector>

#include "osc/morph.h"
#include "test_runner.h"

using namespace synthyboy::synth;

namespace
{
constexpr int kCyc = Wavetable::kCycle;

/** A one frame table with the sine coefficients given (index = harmonic). */
Wavetable makeTable (const std::vector<std::pair<int, float>>& partials)
{
    std::vector<std::vector<float>> cc (1, std::vector<float> (kCyc / 2 + 1, 0.0f)), ss (1, std::vector<float> (kCyc / 2 + 1, 0.0f));
    for (const auto& p : partials)
        ss[0][static_cast<size_t> (p.first)] = p.second;
    Wavetable wt;
    wt.build (cc, ss, false);
    wt.buildSpectrum();
    return wt;
}

Wavetable sawTable()
{
    std::vector<std::pair<int, float>> p;
    for (int h = 1; h <= 1023; ++h)
        p.push_back ({ h, 1.0f / static_cast<float> (h) });
    return makeTable (p);
}

/** RMS of the cycle that buildMorphCycle makes. */
double cycleRms (const Wavetable& wt, int type, float m, int K)
{
    static MorphScratch scratch;
    static std::vector<float> buf (static_cast<size_t> (kCyc) + 4);
    buildMorphCycle (wt, 0.0f, false, type, m, K, 0.005f, 44100.0, buf.data() + 1, scratch);
    double acc = 0.0;
    for (int i = 0; i < kCyc; ++i)
        acc += static_cast<double> (buf[static_cast<size_t> (i) + 1]) * buf[static_cast<size_t> (i) + 1];
    return std::sqrt (acc / kCyc);
}

double relDb (const Wavetable& wt, int type, float m, int K)
{
    return 20.0 * std::log10 ((cycleRms (wt, type, m, K) + 1.0e-12) / cycleRms (wt, kMorphNone, 0.0f, K));
}
} // namespace

TEST (morph_smear_never_silent)
{
    const Wavetable saw = sawTable();
    for (int K : { 40, 84, 200 })
        for (int i = 0; i <= 20; ++i)
        {
            const float m = static_cast<float> (i) / 20.0f;
            const double db = relDb (saw, kMorphSmear, m, K);
            if (i % 5 == 0)
                std::printf ("    smear K %d m %.2f: %.1f dB against the dry table\n", K, static_cast<double> (m), db);
            CHECK (db > -50.0); // the end of the range (100 %) was -inf dB
        }
}

TEST (morph_high_pass_keeps_the_top_harmonic)
{
    const Wavetable saw = sawTable();
    for (int K : { 20, 42, 84, 200 })
    {
        double prevOk = 0.0;
        for (int i = 0; i <= 20; ++i)
        {
            const float m = static_cast<float> (i) / 20.0f;
            const double db = relDb (saw, kMorphHighPass, m, K);
            if (i % 5 == 0)
                std::printf ("    high pass K %d m %.2f: %.1f dB against the dry table\n", K, static_cast<double> (m), db);
            CHECK (db > -60.0); // from 60 % (cutoff 64 harmonics) up the notes above about C5 gave -inf dB
            CHECK (db <= prevOk + 0.1 || i == 0); // a higher cutoff never makes the output louder
            prevOk = db;
        }
        // the cutoff is inside the band: unchanged (25 % = harmonic 5.66: the first four are gone, as the vector of O14 says)
        CHECK (relDb (saw, kMorphHighPass, 0.25f, K) < -0.5);
    }
}

TEST (morph_random_amplitudes_keeps_its_level)
{
    const Wavetable saw = sawTable();
    const Wavetable bell = makeTable ({ { 1, 1.0f }, { 3, 0.7f }, { 5, 0.45f }, { 8, 0.3f } }); // few partials: the draw used to delete all of them
    for (const Wavetable* wt : { &saw, &bell })
        for (int K : { 64, 200 })
        {
            double worst = 0.0;
            for (int i = 0; i <= 40; ++i)
            {
                const float m = static_cast<float> (i) / 40.0f;
                const double db = relDb (*wt, kMorphRandomAmplitudes, m, K);
                worst = std::max (worst, std::fabs (db));
                CHECK (std::fabs (db) < 1.0); // energy kept at the dry value: no silence, no jump at any amount
            }
            std::printf ("    random amplitudes %s K %d: largest level change %.2f dB over 0 .. 100 %%\n", wt == &saw ? "saw" : "bell", K, worst);
        }
    // the amount 0 is the plain table
    CHECK (std::fabs (relDb (saw, kMorphRandomAmplitudes, 0.0f, 64)) < 1.0e-4);
    // deterministic: the same arguments give the same cycle
    CHECK (cycleRms (bell, kMorphRandomAmplitudes, 0.3f, 64) == cycleRms (bell, kMorphRandomAmplitudes, 0.3f, 64));
}

// buildBandCycle (the cycle an imported plain table reads, OscTick::exactBand) is the table cut at the exact harmonic count: the same cycle as buildMorphCycle of type none at
// that count (the spectrum path), made from the stored level 0 cycles, so a table that is no stored spectrum needs none.
TEST (band_cycle_is_the_table_cut_at_the_exact_harmonic_count)
{
    const Wavetable saw = sawTable();
    static MorphScratch scratch;
    static std::vector<float> band (static_cast<size_t> (kCyc) + 4), spec (static_cast<size_t> (kCyc) + 4);
    for (int K : { 22, 45, 91, 183, 366 })
    {
        buildBandCycle (saw, 0.0f, K, band.data() + 1, scratch);
        buildMorphCycle (saw, 0.0f, true, kMorphNone, 0.0f, K, 0.005f, 44100.0, spec.data() + 1, scratch);
        double err = 0.0, ref = 0.0;
        for (int i = 0; i < kCyc; ++i)
        {
            const double a = band[static_cast<size_t> (i) + 1], b = spec[static_cast<size_t> (i) + 1];
            err += (a - b) * (a - b);
            ref += b * b;
        }
        CHECK (10.0 * std::log10 (err / ref + 1.0e-20) < -60.0); // the 16 bit storage of the level 0 cycles is the difference
        CHECK_EQ (band[0], band[static_cast<size_t> (kCyc)]); // the guard samples of the read
        CHECK_EQ (band[static_cast<size_t> (kCyc) + 1], band[1]);
    }
}

// buildOctaveTable is the cycle of its harmonics at its own points (the highest one keeps its cosine alone), with and without the shared spectrum; expandOctaveTable gives that cycle back.
TEST (octave_table_is_the_band_cycle_at_its_own_points)
{
    const Wavetable saw = sawTable();
    static MorphScratch scratch;
    MorphCache cache;
    cache.prepare();
    constexpr int kN = Wavetable::kCycle;
    double worst = 0.0, worstBack = 0.0;
    for (int top : { 1, 2, 4, 64, 256, 1024 })
        for (MorphCache* c : { static_cast<MorphCache*> (nullptr), &cache, &cache })
        {
            std::vector<float> below (kN + 4), full (kN + 4), table (2 * static_cast<size_t> (top)), back (kN + 4);
            buildBandCycle (saw, 0.0f, top - 1, below.data() + 1, scratch);
            buildBandCycle (saw, 0.0f, std::min (top, kN / 2 - 1), full.data() + 1, scratch);
            buildOctaveTable (saw, 0.0f, top, table.data(), scratch, c);
            expandOctaveTable (table.data(), top, back.data() + 1, scratch);
            // the part of the harmonic `top` that the table holds: its cosine
            double cosine = 0.0;
            for (int i = 0; i < kN; ++i)
                cosine += (full[i + 1] - below[i + 1]) * std::cos (2.0 * 3.14159265358979323846 * top * i / kN) * 2.0 / kN;
            const int stride = kN / (2 * top);
            if (top < kN / 2)
                for (int i = 0; i < 2 * top; ++i)
                    worst = std::max (worst, std::fabs (table[i] - (below[1 + i * stride] + cosine * (i % 2 ? -1.0 : 1.0))));
            for (int i = 0; i < 2 * top; ++i)
                worstBack = std::max (worstBack, std::fabs (static_cast<double> (table[i]) - back[1 + i * stride]));
        }
    CHECK (worst < 2.0e-6);
    CHECK (worstBack < 2.0e-6);
}
