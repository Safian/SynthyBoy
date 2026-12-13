// SynthyBoy - core tests: helpers of the optimisation tests: the largest sample difference and the CPU time ratio of two paths.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "test_runner.h"

namespace fxopt
{
inline float maxAbsDiff (const float* a, const float* b, size_t n)
{
    float m = 0.0f;
    for (size_t i = 0; i < n; ++i)
        m = std::max (m, std::fabs (a[i] - b[i]));
    return m;
}

/** CPU time of `newer` over the CPU time of `older`: the best (smallest) thread CPU time of each, measured in interleaved pairs (new, old, new, old, ...) so that a slow phase of the machine
    (a busy sibling hyper-thread, frequency steps, the rest of the suite running in parallel) hits both sides alike instead of one whole series; at least 12 pairs, because with the best of 5
    run one after the other the same build measured 0.69 to 1.14 for a true 0.72 on a loaded 4 vCPU x86 host. */
template <class FnNew, class FnOld>
double cpuRatio (FnNew&& newer, FnOld&& older, int reps)
{
    double a = 1.0e300, b = 1.0e300;
    for (int i = 0; i < (reps < 12 ? 12 : reps); ++i)
    {
        a = std::min (a, sbtest::bestCpuMs (1, newer));
        b = std::min (b, sbtest::bestCpuMs (1, older));
    }
    return b > 0.0 ? a / b : 1.0;
}
} // namespace fxopt
