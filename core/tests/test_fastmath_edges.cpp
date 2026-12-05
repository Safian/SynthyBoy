// SynthyBoy - engine tests: edge inputs and accuracy of fastmath::log2, exp2, pow, exp, pow10.
// The accuracy bounds are the errors fastmath.h states, widened to what a float result can hold (measured worst cases are printed); every reference is
// computed in double from the float the function was given. Before this file only exp2 had an edge input test (test_compressor_opt.cpp).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <limits>

#include "dsp/fastmath.h"
#include "test_runner.h"

// log2 special inputs: each as its own CHECK with volatile float variables.
TEST (log2_special_inputs)
{
    volatile float zero = 0.0f;
    CHECK (std::isinf (synthyboy::synth::fastmath::log2 (zero)) && synthyboy::synth::fastmath::log2 (zero) < 0);

    volatile float neg = -1.0f;
    CHECK (std::isnan (synthyboy::synth::fastmath::log2 (neg)));

    volatile float pinf = std::numeric_limits<float>::infinity();
    CHECK (std::isinf (synthyboy::synth::fastmath::log2 (pinf)) && synthyboy::synth::fastmath::log2 (pinf) > 0);

    volatile float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK (std::isnan (synthyboy::synth::fastmath::log2 (nan)));

    volatile float sub = 1.0e-40f;
    double ref_sub = std::log2 (static_cast<double> (sub));
    double err_sub = std::fabs (static_cast<double> (synthyboy::synth::fastmath::log2 (sub)) - ref_sub);
    CHECK (err_sub < 1e-3);

    volatile float fmin = std::numeric_limits<float>::min();
    double ref_min = std::log2 (static_cast<double> (fmin));
    double err_min = std::fabs (static_cast<double> (synthyboy::synth::fastmath::log2 (fmin)) - ref_min);
    CHECK (err_min < 1e-4);

    volatile float fmax = std::numeric_limits<float>::max();
    double ref_max = std::log2 (static_cast<double> (fmax));
    double err_max = std::fabs (static_cast<double> (synthyboy::synth::fastmath::log2 (fmax)) - ref_max);
    CHECK (err_max < 1e-4);
}

// log2 accuracy: geometric sweep from 1e-30 to 1e30 (>=6000 points) and exact powers of two.
TEST (log2_accuracy_sweep)
{
    double worst_ratio = 0.0;
    const int N = 7000;
    double log10_lo = -30.0, log10_hi = 30.0;
    for (int i = 0; i <= N; ++i)
    {
        double log10x = log10_lo + (log10_hi - log10_lo) * static_cast<double> (i) / static_cast<double> (N);
        double x = std::pow (10.0, log10x);
        float fx = static_cast<float> (x);
        double ref = std::log2 (static_cast<double> (fx));
        double got = static_cast<double> (synthyboy::synth::fastmath::log2 (fx));
        double err = std::fabs (got - ref);
        double tol = 2e-7 + std::fabs (ref) * 1.3e-7;
        double ratio = err / tol;
        if (ratio > worst_ratio)
            worst_ratio = ratio;
    }
    std::printf ("log2 sweep worst ratio to tolerance: %.2e\n", worst_ratio);
    CHECK (worst_ratio < 1.0);

    // Exact powers of two: 2^e for e = -126..127 must be within 1e-6 of e.
    double worst_pow2 = 0.0;
    for (int e = -126; e <= 127; ++e)
    {
        float x = std::ldexp (1.0f, e);
        double ref = static_cast<double> (e);
        double got = static_cast<double> (synthyboy::synth::fastmath::log2 (x));
        double err = std::fabs (got - ref);
        if (err > worst_pow2)
            worst_pow2 = err;
    }
    std::printf ("log2 powers-of-two worst abs error: %.2e\n", worst_pow2);
    CHECK (worst_pow2 < 1e-6);
}

// exp2 special inputs and exact integer powers.
TEST (exp2_special_inputs)
{
    volatile float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK (std::isnan (synthyboy::synth::fastmath::exp2 (nan)));

    volatile float ninf = -std::numeric_limits<float>::infinity();
    CHECK (synthyboy::synth::fastmath::exp2 (ninf) == 0.0f);

    volatile float neg121 = -121.0f;
    CHECK (synthyboy::synth::fastmath::exp2 (neg121) == 0.0f);

    volatile float neg120 = -120.0f;
    CHECK (synthyboy::synth::fastmath::exp2 (neg120) > 0.0f);

    volatile float pinf = std::numeric_limits<float>::infinity();
    CHECK (synthyboy::synth::fastmath::exp2 (pinf) == synthyboy::synth::fastmath::exp2 (120.0f));
}

// exp2 exact integer powers for n = -100..100.
TEST (exp2_integer_powers)
{
    double worst = 0.0;
    for (int n = -100; n <= 100; ++n)
    {
        float got = synthyboy::synth::fastmath::exp2 (static_cast<float> (n));
        double ref = static_cast<double> (std::ldexp (1.0f, n));
        double err = std::fabs (static_cast<double> (got) - ref);
        if (err > worst)
            worst = err;
    }
    std::printf ("exp2 integer powers worst abs error: %.2e\n", worst);
    CHECK (worst < 1e-12);
}

// exp2 sweep: >=4000 non-integer points in -27..27, relative error < 2e-6.
TEST (exp2_accuracy_sweep)
{
    double worst = 0.0;
    const int N = 5000;
    for (int i = 0; i <= N; ++i)
    {
        double x = -27.0 + 54.0 * static_cast<double> (i) / static_cast<double> (N);
        // Skip exact integers to test non-integer path.
        if (std::fabs (x - std::round (x)) < 1e-6)
            continue;
        float fx = static_cast<float> (x);
        double ref = std::exp2 (static_cast<double> (fx));
        double got = static_cast<double> (synthyboy::synth::fastmath::exp2 (fx));
        double rel = std::fabs (got - ref) / std::fabs (ref);
        if (rel > worst)
            worst = rel;
    }
    std::printf ("exp2 sweep worst rel error: %.2e\n", worst);
    CHECK (worst < 2e-6);
}

// pow grid: x in 1e-3..1e3 (>=60 geometric), y in -4..4 (>=80), rel error < 2e-5.
TEST (pow_grid_accuracy)
{
    double worst = 0.0;
    const int Nx = 80;
    const int Ny = 100;
    for (int i = 0; i <= Nx; ++i)
    {
        double log10x = -3.0 + 6.0 * static_cast<double> (i) / static_cast<double> (Nx);
        float x = static_cast<float> (std::pow (10.0, log10x));
        for (int j = 0; j <= Ny; ++j)
        {
            double y = -4.0 + 8.0 * static_cast<double> (j) / static_cast<double> (Ny);
            float fy = static_cast<float> (y);
            double ref = std::pow (static_cast<double> (x), static_cast<double> (fy));
            double got = static_cast<double> (synthyboy::synth::fastmath::pow (x, fy));
            double rel = std::fabs (got - ref) / std::fabs (ref);
            if (rel > worst)
                worst = rel;
        }
    }
    std::printf ("pow grid worst rel error: %.2e\n", worst);
    CHECK (worst < 2e-5);
}

// pow special cases: pow(0,2)=0, pow(negative,0.5)=NaN, pow(3,0)=1.
TEST (pow_special_cases)
{
    volatile float three = 3.0f, zero = 0.0f, neg = -1.0f;
    CHECK (synthyboy::synth::fastmath::pow (zero, 2.0f) == 0.0f);
    CHECK (std::isnan (synthyboy::synth::fastmath::pow (neg, 0.5f)));
    CHECK (synthyboy::synth::fastmath::pow (three, zero) == 1.0f);
}

// exp sweep: >=2000 points in -20..20, relative error < 4e-6.
TEST (exp_accuracy_sweep)
{
    double worst = 0.0;
    const int N = 3000;
    for (int i = 0; i <= N; ++i)
    {
        double x = -20.0 + 40.0 * static_cast<double> (i) / static_cast<double> (N);
        float fx = static_cast<float> (x);
        double ref = std::exp (static_cast<double> (fx));
        double got = static_cast<double> (synthyboy::synth::fastmath::exp (fx));
        double rel = std::fabs (got - ref) / std::fabs (ref);
        if (rel > worst)
            worst = rel;
    }
    std::printf ("exp sweep worst rel error: %.2e\n", worst);
    CHECK (worst < 4e-6);
}

// pow10 sweep: >=2000 points in -10..10, relative error < 4e-6.
TEST (pow10_accuracy_sweep)
{
    double worst = 0.0;
    const int N = 3000;
    for (int i = 0; i <= N; ++i)
    {
        double x = -10.0 + 20.0 * static_cast<double> (i) / static_cast<double> (N);
        float fx = static_cast<float> (x);
        double ref = std::pow (10.0, static_cast<double> (fx));
        double got = static_cast<double> (synthyboy::synth::fastmath::pow10 (fx));
        double rel = std::fabs (got - ref) / std::fabs (ref);
        if (rel > worst)
            worst = rel;
    }
    std::printf ("pow10 sweep worst rel error: %.2e\n", worst);
    CHECK (worst < 4e-6);
}
