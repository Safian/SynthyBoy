// SynthyBoy - core/filters-extra: the Dist.Combs, French LP, Scream, K35, Formant-III, Ring Mod x2 and Sample Hold against the measured laws (docs/dsp-knowledge/filters.md).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "test_runner.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "synthyboy/filters/space_filter.h"

using namespace synthyboy::filters;

namespace
{
constexpr double kPiD = 3.14159265358979;

std::vector<float> play (FilterType type, const StageFilterParams& p, const std::vector<float>& in, bool voice = true)
{
    std::vector<float> l (in.size()), r (in.size()), memory (SpaceFilter::kMemoryFloats);
    SpaceFilter f;
    f.prepare (48000.0, voice);
    f.attach (memory.data(), memory.size());
    f.set (static_cast<int> (type), p, 0);
    for (size_t at = 0; at < in.size(); at += 32)
    {
        const int n = static_cast<int> (std::min<size_t> (32, in.size() - at));
        f.process (in.data() + at, in.data() + at, l.data() + at, r.data() + at, n);
    }
    return l;
}

StageFilterParams open (float r, float drive, float var)
{
    StageFilterParams p;
    p.cutoffHz[0] = p.cutoffHz[1] = kStageCutoffMaxHz;
    p.resonance = r;
    p.drive = drive;
    p.var = var;
    return p;
}

std::vector<float> sine (float level, double hz, int n)
{
    std::vector<float> x (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        x[static_cast<size_t> (i)] = level * static_cast<float> (std::sin (2.0 * kPiD * hz * i / 48000.0));
    return x;
}

double levelAt (const std::vector<float>& x, double hz, size_t from)
{
    std::complex<double> sum;
    for (size_t i = from; i < x.size(); ++i)
        sum += static_cast<double> (x[i]) * (1.0 - std::cos (2.0 * kPiD * static_cast<double> (i - from) / static_cast<double> (x.size() - from))) * std::polar (1.0, -2.0 * kPiD * hz * static_cast<double> (i) / 48000.0);
    return 2.0 * std::abs (sum) / static_cast<double> (x.size() - from);
}
} // namespace

TEST (dist_comb_1_is_a_delay_of_var_with_the_gain_of_drive_and_a_hard_limit)
{
    // no resonance: one echo after 292 ticks of 96 kHz at Var 50 %, a third of the input
    std::vector<float> click (2048, 0.0f);
    click[100] = 0.1f;
    const auto echo = play (FilterType::DistComb1LP, open (0.0f, 0.0f, 0.5f), click);
    const auto loudest = std::max_element (echo.begin(), echo.end(), [] (float a, float b) { return std::fabs (a) < std::fabs (b); }) - echo.begin();
    CHECK (std::abs (static_cast<int> (loudest) - 246) <= 6);   // (the half bands are the rest)
    float sum = 0.0f;
    for (int i = 200; i < 300; ++i)
        sum += echo[static_cast<size_t> (i)];
    CHECK (std::fabs (sum / 0.1f - 1.0f / 3.0f) < 0.02f);
    // Drive: 1 + 4.8 drive^2, and never beyond the limit
    const auto driven = play (FilterType::DistComb1LP, open (0.0f, 0.5f, 0.5f), click);
    float more = 0.0f;
    for (int i = 200; i < 300; ++i)
        more += driven[static_cast<size_t> (i)];
    CHECK (std::fabs (more / sum - 2.2f) < 0.05f);
    const auto loud = play (FilterType::DistComb1LP, open (0.0f, 1.0f, 0.5f), sine (4.0f, 100.0, 24000));
    std::vector<float> sorted (loud.begin() + 12000, loud.end());
    std::sort (sorted.begin(), sorted.end());
    const float flat = sorted[sorted.size() * 3 / 4];
    CHECK (std::fabs (flat - 0.415f) < 0.02f);
}

TEST (dist_comb_2_has_no_comb_without_resonance_and_gives_the_lows_back_inverted)
{
    const auto p = open (0.0f, 0.0f, 0.5f);
    for (double hz : { 400.0, 565.0, 730.0 })   // flat: 4 / 3 / (1 - 4 / 9)
        CHECK (std::fabs (levelAt (play (FilterType::DistComb2LP, p, sine (0.01f, hz, 24000)), hz, 12000) / 0.01 - 2.4) < 0.06);
    const auto steady = play (FilterType::DistComb2LP, p, std::vector<float> (96000, 0.001f));
    CHECK (std::fabs (steady.back() / 0.001f + 19.04f / 3.0f) < 0.2f);
    CHECK (std::fabs (play (FilterType::DistComb2BP, p, std::vector<float> (96000, 0.001f)).back()) < 1e-5f);
}

TEST (dist_combs_stay_within_bounds_at_every_setting)
{
    std::vector<float> noise (24000);
    unsigned seed = 1;
    for (size_t i = 0; i < noise.size(); ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        noise[i] = i < 12000 ? static_cast<float> (static_cast<int> (seed)) * (1.0f / 2147483648.0f) : 0.0f;
    }
    float most = 0.0f;
    for (FilterType t : { FilterType::DistComb1LP, FilterType::DistComb1BP, FilterType::DistComb2LP, FilterType::DistComb2BP })
        for (bool voice : { true, false })
            for (float r : { 0.0f, 0.03f, 0.1f, 0.5f, 1.0f })
                for (float drive : { 0.0f, 1.0f })
                    for (float var : { 0.0f, 0.5f, 1.0f })
                        for (float hz : { kStageCutoffMinHz, 1000.0f, kStageCutoffMaxHz })
                        {
                            StageFilterParams p = open (r, drive, var);
                            p.cutoffHz[0] = p.cutoffHz[1] = hz;
                            for (float y : play (t, p, noise, voice))
                                most = std::max (most, std::isfinite (y) ? std::fabs (y) : 1e9f);
                        }
    CHECK (most < 8.0f);
}

TEST (sample_hold_keeps_steps_at_twice_the_cutoff_and_the_minus_type_is_the_rest)
{
    StageFilterParams p = open (0.2f, 0.0f, 0.0f);
    p.cutoffHz[0] = p.cutoffHz[1] = 500.0f;
    const auto x = sine (0.3f, 50.0, 4800);
    const auto held = play (FilterType::SampHold, p, x), rest = play (FilterType::SampHoldMinus, p, x);
    int changes = 0;
    for (size_t i = 1000; i + 48 < held.size(); i += 48)   // 1000 values a second
        changes += std::fabs (held[i + 48] - held[i]) > 1e-3f ? 1 : 0;
    CHECK (changes > 40);
    for (size_t i = 1000; i < held.size(); i += 100)
        CHECK (std::fabs (held[i] + rest[i] - x[i - 5]) < 0.03f);   // (the round trip of the half bands)
}

TEST (formants_stay_linear_at_full_drive)
{
    for (const FilterType t : { FilterType::FormantI, FilterType::FormantII, FilterType::FormantIII })
    {
        StageFilterParams p = open (0.0f, 0.0f, 0.5f);
        p.cutoffHz[0] = p.cutoffHz[1] = 800.0f;
        p.drive = 1.0f;
        const double quiet = levelAt (play (t, p, sine (0.001f, 700.0, 24000)), 700.0, 12000) / 0.001, loud = levelAt (play (t, p, sine (1.0f, 700.0, 24000)), 700.0, 12000);
        CHECK (quiet > 0.0);
        CHECK_NEAR (loud / quiet, 1.0, 0.001);
    }
}

TEST (ring_mod_x2_and_formant_3_follow_the_measured_laws)
{
    // both carriers at the cutoff (Var 50 %): sin^2 / 2, so the input is left at a quarter and moved by twice the cutoff at an eighth on each side
    StageFilterParams p = open (0.0f, 0.0f, 0.5f);
    p.cutoffHz[0] = p.cutoffHz[1] = 1000.0f;
    const auto ring = play (FilterType::RingModX2, p, sine (0.05f, 3000.0, 48000));
    CHECK (std::fabs (levelAt (ring, 3000.0, 24000) / 0.05 - 0.25 * 1.0307 * 1.0307) < 0.01);
    CHECK (levelAt (ring, 1004.5, 24000) / 0.05 > 0.08);
    // the first vowel of the third set at the lowest cutoff and Var 100 %
    p = open (0.0f, 0.0f, 1.0f);
    p.cutoffHz[0] = p.cutoffHz[1] = kStageCutoffMinHz;
    auto level = [&] (double hz) { return levelAt (play (FilterType::FormantIII, p, sine (0.01f, hz, 24000)), hz, 12000) / 0.01; };
    CHECK (std::fabs (level (1018.5) - 1.02) < 0.05);
    CHECK (level (700.0) < 0.3);
    CHECK (level (1700.0) < 0.3);
}

TEST (french_lp_is_a_low_pass_in_a_delayed_loop_that_var_and_drive_feed)
{
    // the linear loop at the double rate: 0.25 G^2 H / (1 - G h H L), H the 12 dB low pass in two steps per tick, L the delay, two high passes at 154.3 Hz and two low passes
    const double rate = 96000.0, cutoff = 1000.0, g = 2.0 * std::sin (0.5 * kPiD * cutoff / rate), high = 1.0 - std::exp (-2.0 * kPiD * 154.3 / rate);
    const auto gain = [&] (double hz, double r, double h)
    {
        using C = std::complex<double>;
        const C z = std::polar (1.0, -2.0 * kPiD * hz / rate), half = std::polar (1.0, -kPiD * hz / rate);
        const double k = 2.0 - 2.0 * std::pow (r, 0.25);
        const C low = g / (1.0 - (1.0 - g) * z), cut = 1.0 - high / (1.0 - (1.0 - high) * z);
        // one step of the filter: low += g band', band = band' + g (x - low - k band')
        const C step = g * g * half / ((1.0 - half) * (1.0 - (1.0 - g * k) * half) + g * g * half);
        const C filter = step * 0.25 * (1.0 + half) * (1.0 + half);   // the input in two parts, the mean of the two outputs
        return 0.25 * std::abs (filter / (1.0 - h * filter * low * low * cut * cut * std::pow (z, std::floor (2.06 + 0.723 * rate / cutoff))));
    };
    for (const float var : { 0.0f, 0.2f, 0.8f })
        for (const double hz : { 150.0, 400.0, 900.0 })
        {
            StageFilterParams p = open (0.3f, 0.0f, var);
            p.cutoffHz[0] = p.cutoffHz[1] = 1000.0f;
            const double is = levelAt (play (FilterType::FrenchLP, p, sine (0.001f, hz, 48000)), hz, 24000) / 0.001;
            CHECK_NEAR (is / gain (hz, 0.3, std::max (0.2, static_cast<double> (var))), 1.0, 0.02);
        }
    // the limit is 2 / 3 at a knee of 0.8, a quarter of that of the other types
    StageFilterParams p = open (0.0f, 1.0f, 0.0f);
    p.cutoffHz[0] = p.cutoffHz[1] = 4000.0f;
    const auto loud = play (FilterType::FrenchLP, p, sine (0.5f, 100.0, 24000));
    CHECK_NEAR (*std::max_element (loud.begin() + 12000, loud.end()), 0.8333f, 0.02f);
}

TEST (scream_is_a_loop_of_all_passes_in_front_of_the_filter_that_oscillates_from_45_percent_drive)
{
    const auto a = [] (double drive) { return 1.0 + 7.0 / 3.0 * (1.0 - std::pow (1.0 - drive, 3.0)); };
    // the linear loop at the double rate: gain m a L / (1 - 0.603 m a^2 z L), L = two all passes and a high pass at 3.97 Hz
    const double rate = 96000.0;
    const auto gain = [&] (double hz, double drive, double var, double g, double m)
    {
        using C = std::complex<double>;
        const C z = std::polar (1.0, -2.0 * kPiD * hz / rate), s (0.0, std::tan (kPiD * hz / rate));
        const C pass = s / std::tan (kPiD * 8.1758 * std::exp2 ((128.0 * var - 31.8) / 12.0) / rate), one = (1.0 - pass) / (1.0 + pass);
        const C loop = one * one * s / (s + std::tan (kPiD * 3.97 / rate));
        return g * m * a (drive) * std::abs (loop / (1.0 - 0.603 * g * m * a (drive) * a (drive) * z * loop));
    };
    for (const float var : { 0.3f, 0.6f, 1.0f })
        for (const float drive : { 0.0f, 0.3f })
            for (const double hz : { 60.0, 400.0, 2500.0 })
            {
                // quiet: the gain is lower by m
                const double is = levelAt (play (FilterType::ScreamLP, open (0.0f, drive, var), sine (1.0e-5f, hz, 48000)), hz, 24000) / 1.0e-5;
                const double g = 2.0 * std::sin (0.5 * kPiD * kStageCutoffMaxHz / rate), k = 2.0;
                const std::complex<double> half = std::polar (1.0, -kPiD * hz / rate);
                const double filter = std::abs (g * g * half / ((1.0 - half) * (1.0 - (1.0 - g * k) * half) + g * g * half) * 0.25 * (1.0 + half) * (1.0 + half));
                CHECK_NEAR (is / (filter * gain (hz, drive, var, 0.1945, 0.613)), 1.0, 0.02);
            }
    // from a loop gain of one on a click starts an oscillation that the limit holds; below it dies away
    std::vector<float> click (48000 * 2, 0.0f);
    for (int i = 0; i < 2400; ++i)
        click[static_cast<size_t> (i)] = 0.5f;
    const auto rest = [&] (float drive)
    {
        std::vector<float> in = click;
        for (size_t i = 0; i < in.size(); ++i)
            in[i] += i % 2 == 0 ? 0.02f : 0.01f;   // loud enough for the full gain
        const auto out = play (FilterType::ScreamLP, open (0.0f, drive, 0.5f), in);
        float most = 0.0f, least = 0.0f;
        for (size_t i = out.size() - 9600; i < out.size(); ++i) { most = std::max (most, out[i]); least = std::min (least, out[i]); }
        return most - least;
    };
    CHECK (rest (0.3f) < 0.05f);
    CHECK (rest (0.6f) > 0.3f);
    CHECK (rest (1.0f) < 1.3f);   // twice the limit times the gain, and the overshoot of the filter
}

TEST (k35_bends_a_loud_signal_as_measured)
{
    // K35: the diodes of the output, y + e sinh (y / a) = v in units of the limit; the cutoff far above the sine
    StageFilterParams p = open (0.06f, 0.0f, 0.0f);
    const double e = 2.19e-5, a = 0.0843, v = 8.0 / 5.16;
    double y = 0.0;
    for (int i = 0; i < 60; ++i)
        y += (v - y - e * std::sinh (y / a)) / (1.0 + e / a * std::cosh (y / a));
    const auto out = play (FilterType::K35, p, sine (8.0f, 60.0, 48000));
    CHECK_NEAR (*std::max_element (out.begin() + 24000, out.end()) / (0.632 * 5.16 * y), 1.0, 0.03);
    // not symmetric: a loud sine gets a second harmonic, a quiet one none
    p = open (0.3f, 0.0f, 0.0f);
    p.cutoffHz[0] = p.cutoffHz[1] = 1000.0f;
    const auto second = [&] (float level) { const auto x = play (FilterType::K35, p, sine (level, 400.0, 48000)); return levelAt (x, 800.0, 24000) / levelAt (x, 400.0, 24000); };
    CHECK (second (1.0f) > 0.015);
    CHECK (second (0.01f) < 0.001);
}

TEST (k35_is_two_low_passes_with_a_high_passed_way_back_and_a_soft_limit)
{
    // y = ((1 - var) L^2 x + var H' x) / (1 - K H L late), the corner of H' at 0.935 of that of L and H, K = 0 at about 6 %, 1.256 at 30 %, 1.761 at 60 % resonance; the tuning at 1 kHz is 0.965
    using C = std::complex<double>;
    const double cutoff = 1000.0;
    for (const bool voice : { true, false })
        for (const auto& [r, k] : { std::pair { 0.3f, 1.256 }, std::pair { 0.6f, 1.761 } })
            for (const float var : { 0.0f, 0.5f, 1.0f })
                for (const double hz : { 200.0, 1000.0, 3000.0 })
                {
                    StageFilterParams p = open (r, 0.0f, var);
                    p.cutoffHz[0] = p.cutoffHz[1] = static_cast<float> (cutoff);
                    const double is = levelAt (play (FilterType::K35, p, sine (1.0e-3f, hz, 48000), voice), hz, 24000) / 1.0e-3;
                    const double place = (std::log2 (cutoff / kStageCutoffMinHz) / 11.4 - 0.2) * 20.0, tuning = place < 8.0 ? 0.9735 + (place - 7.0) * (0.9575 - 0.9735) : 0.9575 + (place - 8.0) * (0.978 - 0.9575);
                    const C s (0.0, hz / (cutoff * tuning)), low = 1.0 / (1.0 + s), late = 1.0 + C (0.0, 2.0 * kPiD * hz / 192000.0);
                    const double law = 0.632 * std::abs (((1.0 - var) * low * low + static_cast<double> (var) * s / (s + 0.935)) / (1.0 - k * s * low * low * late));
                    CHECK_NEAR (is / law, 1.0, 0.05);
                }
    // at the end of the resonance a click starts an oscillation that the limit holds, as loud at every Var; at 60 % it dies away
    std::vector<float> click (48000, 0.0f);
    for (int i = 0; i < 480; ++i)
        click[static_cast<size_t> (i)] = 0.5f;
    const auto rest = [&] (float r, float var, bool clean)
    {
        StageFilterParams p = open (r, 0.0f, var);
        p.cutoffHz[0] = p.cutoffHz[1] = static_cast<float> (cutoff);
        p.clean = clean;
        const auto out = play (FilterType::K35, p, click);
        double sum = 0.0;
        for (size_t i = out.size() - 9600; i < out.size(); ++i)
            sum += out[i] * out[i];
        return std::sqrt (sum / 9600.0);
    };
    CHECK (rest (0.6f, 0.0f, false) < 1.0e-3);
    CHECK_NEAR (rest (1.0f, 0.0f, false), 2.05, 0.1);
    CHECK_NEAR (rest (1.0f, 1.0f, false), 2.05, 0.1);
    CHECK_NEAR (rest (1.0f, 0.0f, true) / rest (1.0f, 0.0f, false), 15.85, 0.2);   // Clean: 24 dB more room
    // finite and within bounds at the ends
    std::vector<float> noise (12000);
    unsigned seed = 1;
    for (float& x : noise)
    {
        seed = seed * 1664525u + 1013904223u;
        x = static_cast<float> (static_cast<int> (seed)) * (1.0f / 2147483648.0f);
    }
    float most = 0.0f;
    for (const bool voice : { true, false })
        for (const float drive : { 0.0f, 1.0f })
            for (const float var : { 0.0f, 1.0f })
                for (const float hz : { kStageCutoffMinHz, 1000.0f, kStageCutoffMaxHz })
                {
                    StageFilterParams p = open (1.0f, drive, var);
                    p.cutoffHz[0] = p.cutoffHz[1] = hz;
                    for (float y : play (FilterType::K35, p, noise, voice))
                        most = std::max (most, std::isfinite (y) ? std::fabs (y) : 1e9f);
                }
    CHECK (most < 8.0f);
}
