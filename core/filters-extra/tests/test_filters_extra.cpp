// SynthyBoy - core/filters-extra: the table of the filter types and the levels of StageFilter types.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/filters/filter_types.h"
#include "synthyboy/filters/loop_filter.h"
#include "synthyboy/filters/stage_filter.h"
#include "test_runner.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

using namespace synthyboy::filters;

TEST (extra_filters_metadata)
{
    // the families of FilterType (filter_types.h): 18 Normal, 16 + 5 Multi, 9 Flanges, 26 Misc, 12 New
    CHECK_EQ (kFilterTypeCount, 86);
    int normal = 0, multi = 0, flanges = 0, misc = 0, added = 0;
    for (int t = 0; t < kFilterTypeCount; ++t)
    {
        const std::string family = getFilterFamilyName (t);
        normal += family == "Normal" ? 1 : 0;
        multi += family == "Multi" ? 1 : 0;
        flanges += family == "Flanges" ? 1 : 0;
        misc += family == "Misc" ? 1 : 0;
        added += family == "New" ? 1 : 0;
    }
    CHECK_EQ (normal, 18);
    CHECK_EQ (multi, 21);
    CHECK_EQ (flanges, 9);
    CHECK_EQ (misc, 26);
    CHECK_EQ (added, 12);

    for (int t = 0; t < kFilterTypeCount; ++t)
    {
        const char* name = getFilterTypeName (t);
        const char* family = getFilterFamilyName (t);
        const char* varName = getFilterVarName (t);

        CHECK (name != nullptr && name[0] != '\0');
        CHECK (family != nullptr && family[0] != '\0');
        CHECK (varName != nullptr && varName[0] != '\0');
    }
}

// Model / style table of filterN.model (8 .. 28) -> FilterType and FilterVariant, shared by the engine and the UI
TEST (extra_filters_model_style_table_reaches_every_type_and_no_two_styles_are_the_same_filter)
{
    std::vector<int> hits (static_cast<size_t> (kFilterTypeCount), 0);
    std::set<std::tuple<int, int, bool, bool>> filtersOfStyles;
    int total = 0;
    for (int model = kFirstExtraModel; model <= kLastExtraModel; ++model)
    {
        const int styles = extraModelStyleCount (model);
        CHECK (styles >= 1 && styles <= 16);   // filterN.style has sixteen slots
        for (int style = 0; style < styles; ++style)
        {
            const int type = extraFilterTypeOf (model, style);
            CHECK (type >= 0 && type < kFilterTypeCount);
            if (type >= 0 && type < kFilterTypeCount)
                ++hits[static_cast<size_t> (type)];
            const FilterVariant v = extraFilterVariantOf (model, style);
            filtersOfStyles.insert ({ type, v.stages, v.negative, v.branchFilter });
            ++total;
        }
        // a style beyond the last clamps to the last, a negative one to the first
        CHECK_EQ (extraFilterTypeOf (model, styles + 5), extraFilterTypeOf (model, styles - 1));
        CHECK_EQ (extraFilterTypeOf (model, -3), extraFilterTypeOf (model, 0));
    }
    CHECK_EQ (static_cast<int> (filtersOfStyles.size()), total);
    // every type is reached; only the Comb / Phase / Flange types are shared by styles, which their FilterVariant tells apart
    for (int t = 0; t < kFilterTypeCount; ++t)
    {
        if (std::string (getFilterFamilyName (t)) == "Flanges")
            CHECK (hits[static_cast<size_t> (t)] >= 1);
        else
            CHECK_EQ (hits[static_cast<size_t> (t)], 1);
    }
    CHECK_EQ (extraModelStyleCount (7), 0);
    CHECK_EQ (extraModelStyleCount (29), 0);
    // the query of the UI: the styles a model really has (core models 0 .. 7, then the collection table)
    const int kExpected[8] = { 6, 6, 6, 6, 2, 3, 6, 2 };
    for (int model = 0; model < kFirstExtraModel; ++model)
        CHECK_EQ (filterModelStyleCount (model), kExpected[model]);
    for (int model = kFirstExtraModel; model <= kLastExtraModel; ++model)
        CHECK_EQ (filterModelStyleCount (model), extraModelStyleCount (model));
    CHECK_EQ (filterModelStyleCount (-1), 0);
    CHECK_EQ (filterModelStyleCount (29), 0);
    // the names of the new models' styles
    CHECK (std::string (getFilterTypeName (extraFilterTypeOf (22, 4))) == "High 12");
    CHECK (std::string (getFilterTypeName (extraFilterTypeOf (23, 3))) == "BPN");
    CHECK (std::string (getFilterTypeName (extraFilterTypeOf (28, 12))) == "Phs HL");
    CHECK (std::string (getFilterTypeName (extraFilterTypeOf (25, 11))) == "Dist.Comb 2 BP");
    CHECK (std::string (getFilterTypeName (extraFilterTypeOf (26, 5))) == "Exp BPF");
    CHECK (std::string (getFilterTypeName (extraFilterTypeOf (26, 6))) == "K35");

    // filterModelStyleNames and filterModelStyleName queries
    CHECK (filterModelStyleNames (-1) == nullptr);
    CHECK (filterModelStyleNames (29) == nullptr);
    CHECK (std::string (filterModelStyleName (-1, 0)).empty());
    CHECK (std::string (filterModelStyleName (29, 0)).empty());

    for (int model = 0; model <= kLastExtraModel; ++model)
    {
        const int cnt = filterModelStyleCount (model);
        CHECK (cnt > 0);
        const char* const* names = filterModelStyleNames (model);
        CHECK (names != nullptr);
        for (int s = 0; s < cnt; ++s)
        {
            CHECK (names[s] != nullptr);
            const char* name = filterModelStyleName (model, s);
            CHECK (name != nullptr && name[0] != '\0');
            CHECK_EQ (std::string (name), std::string (names[s]));
            if (model == 24 || model == 27 || model == 28)
            {
                // the name says what the variant does: "+" / "-", the branch filter styles (L6, H6, HL6, Flange Phase) and for Phase N the sections (12 per two)
                const std::string style = name;
                const FilterVariant v = extraFilterVariantOf (model, s);
                CHECK_EQ (v.negative, style.back() == '-');
                const bool flangePhase = style.rfind ("Flange Phase", 0) == 0;
                CHECK_EQ (v.branchFilter, style.find ("L6 ") != std::string::npos || style.find ("H6 ") != std::string::npos || flangePhase);
                if (model == 28 && ! flangePhase)
                    CHECK_EQ (v.stages, std::stoi (style.substr (6)) / 6);
            }
            else if (model >= kFirstExtraModel)
            {
                const char* expected = getFilterTypeName (extraFilterTypeOf (model, s));
                CHECK_EQ (std::string (name), std::string (expected));
            }
        }
        CHECK (std::string (filterModelStyleName (model, -1)).empty());
        CHECK (std::string (filterModelStyleName (model, cnt)).empty());
    }

    // Core model style names verification
    CHECK_EQ (std::string (filterModelStyleName (0, 0)), "Style A (12 dB)");
    CHECK_EQ (std::string (filterModelStyleName (0, 5)), "Style F (shelf)");
    CHECK_EQ (std::string (filterModelStyleName (4, 0)), "Style A (12 dB)");
    CHECK_EQ (std::string (filterModelStyleName (4, 1)), "Style B (24 dB)");
    CHECK_EQ (std::string (filterModelStyleName (5, 0)), "A-E-I-O-U");
    CHECK_EQ (std::string (filterModelStyleName (5, 1)), "I-E-A-O");
    CHECK_EQ (std::string (filterModelStyleName (5, 2)), "Vocal Tract");
    CHECK_EQ (std::string (filterModelStyleName (6, 0)), "Comb");
    CHECK_EQ (std::string (filterModelStyleName (7, 0)), "Positive Feedback");
    CHECK_EQ (std::string (filterModelStyleName (7, 1)), "Negative Feedback");
}

TEST (band_eq_6_is_a_peak_of_the_band_eq_12_with_the_damping_held_at_1)
{
    // the gain at the cutoff is 1 + a / k, a = 8 t^3 above the middle of Var and t^3 below, t = 2 Var - 1; the resonance does nothing
    using synthyboy::filters::StageFilter;
    for (const float r : { 0.0f, 0.9f })
        for (const float v : { 0.2f, 0.5f, 0.8f })
        {
            StageFilter f;
            f.prepare (48000.0);
            synthyboy::filters::StageFilterParams p;
            p.cutoffHz[0] = p.cutoffHz[1] = 1000.0f;
            p.resonance = r;
            p.var = v;
            f.set (static_cast<int> (FilterType::BandEQ6), p, 0);
            double re = 0.0, im = 0.0;
            for (int b = 0; b < 600; ++b)
            {
                float in[32], outL[32], outR[32];
                for (int i = 0; i < 32; ++i)
                    in[i] = 0.001f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 1000.0 * (b * 32 + i) / 48000.0));
                f.process (in, in, outL, outR, 32);
                if (b >= 300)
                    for (int i = 0; i < 32; ++i)
                    {
                        const double a = 2.0 * 3.14159265358979 * 1000.0 * (b * 32 + i) / 48000.0;
                        re += outL[i] * std::cos (a);
                        im += outL[i] * std::sin (a);
                    }
            }
            const double t = 2.0 * static_cast<double> (v) - 1.0, amount = t * t * t * (t > 0.0 ? 8.0 : 1.0);
            CHECK_NEAR (std::sqrt (re * re + im * im) * 2.0 / 9600.0 / 0.001 / (1.0 + amount), 1.0, 0.03);
        }
}

namespace
{
/** The root mean square of the settled output for a sine. */
float rmsOf (FilterType type, float cutoff, float resonance, float hz, float level)
{
    StageFilter f;
    f.prepare (48000.0);
    StageFilterParams p;
    p.cutoffHz[0] = p.cutoffHz[1] = cutoff;
    p.resonance = resonance;
    f.set (static_cast<int> (type), p, 0);
    double sum = 0.0;
    for (int b = 0; b < 600; ++b)
    {
        float in[32], outL[32], outR[32];
        for (int i = 0; i < 32; ++i)
            in[i] = level * static_cast<float> (std::sin (2.0 * 3.14159265358979 * static_cast<double> (hz) * (b * 32 + i) / 48000.0));
        f.process (in, in, outL, outR, 32);
        if (b >= 300)
            for (int i = 0; i < 32; ++i)
                sum += static_cast<double> (outL[i]) * static_cast<double> (outL[i]);
    }
    return static_cast<float> (std::sqrt (sum / 9600.0));
}

/** The same of a sine of the amplitude a, cut at c. */
float rmsOfCutSine (float a, float c)
{
    const float half = std::asin (std::min (1.0f, c / a)), pi = 3.14159265f;
    return std::sqrt ((a * a * (0.5f * half - 0.25f * std::sin (2.0f * half)) + c * c * (0.5f * pi - half)) * 2.0f / pi);
}
}

TEST (exp_and_wsp_cut_a_loud_input_at_their_measured_level)
{
    // far below the cutoff the low pass passes the cut input; 5.49 = the level in front of the filter over the measured one (m-1246)
    CHECK_NEAR (rmsOf (FilterType::ExpMM, 15000.0f, 0.2f, 200.0f, 1.0f), 0.9088f * rmsOfCutSine (1.0f, 1.0f), 0.01f);
    CHECK_NEAR (rmsOf (FilterType::ExpMM, 15000.0f, 0.2f, 200.0f, 6.0f), 0.9088f * rmsOfCutSine (6.0f, 0.302f * 5.49f), 0.02f);
    CHECK_NEAR (rmsOf (FilterType::NewWsp, 22094.0f, 0.2f, 200.0f, 6.0f), 0.9328f * rmsOfCutSine (6.0f, 0.181f * 5.49f), 0.02f);
}

TEST (a_loud_signal_holds_the_resonance_of_the_wsp_filter)
{
    const float quiet = rmsOf (FilterType::NewWsp, 300.0f, 0.8f, 300.0f, 0.01f) / 0.01f, loud = rmsOf (FilterType::NewWsp, 300.0f, 0.8f, 300.0f, 3.0f) / 3.0f;
    CHECK (quiet > 2.0f);
    CHECK (loud < 0.6f * quiet);
}

TEST (the_wsp_filter_gives_a_loud_signal_a_second_harmonic)
{
    const auto second = [] (float level)
    {
        StageFilter f;
        f.prepare (48000.0);
        StageFilterParams p;
        p.cutoffHz[0] = p.cutoffHz[1] = 1000.0f;
        p.resonance = 0.3f;
        f.set (static_cast<int> (FilterType::NewWsp), p, 0);
        std::complex<double> h[2];
        for (int n = 0; n < 19200; n += 32)
        {
            float in[32], outL[32], outR[32];
            for (int i = 0; i < 32; ++i)
                in[i] = level * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 400.0 * (n + i) / 48000.0));
            f.process (in, in, outL, outR, 32);
            for (int i = 0; n >= 9600 && i < 32; ++i)
                for (int k = 0; k < 2; ++k)
                    h[k] += static_cast<double> (outL[i]) * std::polar (1.0, -2.0 * 3.14159265358979 * 400.0 * (k + 1) * (n + i) / 48000.0);
        }
        return std::abs (h[1]) / std::abs (h[0]);
    };
    CHECK (second (4.0f) > 0.01);
    CHECK (second (0.01f) < 0.001);
}

TEST (an_effect_filter_keeps_its_type_at_the_top_of_the_cutoff)
{
    // at the rate of the host the highest cutoff lies just below half the rate
    const auto level = [] (FilterType type, int stages, float hz)
    {
        StageFilterParams p;
        p.cutoffHz[0] = p.cutoffHz[1] = kStageCutoffMaxHz;
        StageFilter f;
        LoopFilter l;
        std::vector<float> line (65536);
        FilterVariant v;
        v.stages = stages;
        f.prepare (48000.0, false);
        l.prepare (48000.0, false);
        l.attach (line.data(), line.size());
        if (stages > 0) l.set (static_cast<int> (type), v, p, 0);
        else f.set (static_cast<int> (type), p, 0);
        std::complex<double> h;
        for (int n = 0; n < 19200; n += 32)
        {
            float in[32], outL[32], outR[32];
            for (int i = 0; i < 32; ++i)
                in[i] = 0.01f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * static_cast<double> (hz) * (n + i) / 48000.0));
            if (stages > 0) l.process (in, in, outL, outR, 32);
            else f.process (in, in, outL, outR, 32);
            for (int i = 0; n >= 9600 && i < 32; ++i)
                h += static_cast<double> (outL[i]) * std::polar (1.0, -2.0 * 3.14159265358979 * static_cast<double> (hz) * (n + i) / 48000.0);
        }
        return std::abs (h) * 2.0 / 9600.0 / 0.01;
    };
    CHECK (level (FilterType::High12, 0, 500.0f) < 1.0e-3);   // a high pass leaves no lows
    CHECK (level (FilterType::High24, 0, 500.0f) < 1.0e-5);
    CHECK_NEAR (level (FilterType::PhsL, 2, 500.0f), 1.0, 0.01);   // the phaser is not silent
    CHECK_NEAR (level (FilterType::PhsL, 8, 500.0f), 1.0, 0.05);
}

TEST (the_acid_ladder_cuts_hard_behind_its_drive)
{
    // 100 % Drive is a gain of 16: a sine far below the cutoff ends flat at 3.31 (the half-band pair rings a little over it)
    StageFilter f;
    f.prepare (48000.0);
    StageFilterParams p;
    p.cutoffHz[0] = p.cutoffHz[1] = 5000.0f;
    p.drive = 1.0f;
    f.set (static_cast<int> (FilterType::AcidLadder), p, 0);
    int flat = 0;
    float peak = 0.0f;
    for (int b = 0; b < 600; ++b)
    {
        float in[32], outL[32], outR[32];
        for (int i = 0; i < 32; ++i)
            in[i] = static_cast<float> (std::sin (2.0 * 3.14159265358979 * 100.0 * (b * 32 + i) / 48000.0));
        f.process (in, in, outL, outR, 32);
        for (int i = 0; b >= 300 && i < 32; ++i)
        {
            peak = std::max (peak, std::fabs (outL[i]));
            flat += std::fabs (std::fabs (outL[i]) - 3.31f) < 0.05f ? 1 : 0;
        }
    }
    CHECK (peak < 3.31f * 1.2f);
    CHECK (flat > 9600 / 3);
}

// The band pass state loses its growing damping inside its integrator, so a loud notch has the DC of its saturated input, not less (m-1300)
TEST (a_loud_notch_keeps_the_dc_of_its_saturated_input)
{
    StageFilter f;
    f.prepare (48000.0, true);
    StageFilterParams p;
    p.cutoffHz[0] = p.cutoffHz[1] = 400.0f;
    p.resonance = 0.6f;
    p.drive = 0.9f;
    f.set (static_cast<int> (FilterType::Notch12), p, 0);
    float in[32], outL[32], outR[32];
    double sum = 0.0, level = 0.0, expected = 0.0;
    int n = 0;
    for (int block = 0; block < 900; ++block)
    {
        for (int i = 0; i < 32; ++i, ++n)
        {
            const double w = 2.0 * 3.14159265358979323846 * 200.0 * n / 48000.0;   // 240 samples a period
            in[i] = static_cast<float> (0.3 * (std::sin (w) + 0.5 * std::cos (2.0 * w)));
        }
        f.process (in, in, outL, outR, 32);
        if (block >= 450)
            for (float v : in)
            {
                const double x = std::clamp (static_cast<double> (v * stageDriveGain (p.drive) * kStageDriveKnee), -1.0, 1.0);
                expected += (x - x * x * x / 3.0) / kStageDriveKnee;
            }
        if (block >= 450)
            for (float v : outL)
            {
                sum += v;
                level += std::fabs (v);
            }
    }
    CHECK (level > 0.0);
    CHECK (std::fabs (expected) > 0.02 * level);
    CHECK (std::fabs (sum - expected) < 0.01 * level);
}

TEST (german_lp_matches_scalar_path_and_keeps_level)
{
    StageFilter a, b;
    a.prepare (48000.0, true);
    b.prepare (48000.0, true);
    StageFilterParams p;
    p.cutoffHz[0] = 600.0f;
    p.cutoffHz[1] = 1800.0f;
    p.resonance = 0.85f;
    p.drive = 0.9f;
    a.set (static_cast<int> (FilterType::GermanLP), p, 0);
    b.set (static_cast<int> (FilterType::GermanLP), p, 0);
    float inL[64], inR[64], outAL[64], outAR[64], outBL[64], outBR[64];
    float maxDiff = 0.0f;
    double rms = 0.0;
    for (int block = 0; block < 200; ++block)
    {
        for (int i = 0; i < 64; ++i)
        {
            const float t = static_cast<float> (block * 64 + i) / 48000.0f;
            inL[i] = 0.8f * std::sin (2.0f * 3.14159265f * 130.8f * t);
            inR[i] = 0.5f * std::sin (2.0f * 3.14159265f * 261.6f * t);
        }
        a.process (inL, inR, outAL, outAR, 64);
        b.processReference (inL, inR, outBL, outBR, 64);
        for (int i = 0; i < 64; ++i)
        {
            maxDiff = std::max (maxDiff, std::max (std::fabs (outAL[i] - outBL[i]), std::fabs (outAR[i] - outBR[i])));
            rms += static_cast<double> (outAL[i]) * static_cast<double> (outAL[i]);
        }
    }
    CHECK (rms > 0.1);
    CHECK (maxDiff < 1e-5f);
}
