// SynthyBoy - own engine tests: the ADAA kernels of the tanh family warps (archived-doc task W1).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "alias_warp_support.h"
#include "osc/warp.h"
#include "osc/warp_adaa_tanh.h"
#include "test_runner.h"

using namespace synthyboy::own;

TEST (own_alias_warp_tanh_kernels_equal_the_segment_average)
{
    const int types[] = { kWarpDistTube, kWarpDistSoftClip, kWarpDistDiode1, kWarpDistAsym };
    for (const int type : types)
        for (const bool fast : { false, true })
        {
            const double err = aliaswarp::worstError (type, fast, [type, fast] (warpadaa::State& s, float y, float a) {
                float out = 0.0f;
                const bool ok = warpadaa::stepTanh (type, s, y, a, fast, out);
                return ok ? out : 1.0e9f;
            });
            std::printf ("    warp %d fast=%d: worst difference to the segment average %.3g\n", type, fast ? 1 : 0, err);
            CHECK (err < (fast ? 1.0e-3 : 3.0e-4));
        }
}

TEST (own_alias_warp_tanh_soft_clip_unit_value)
{
    // gain 1 (a = 0), (0 -> 1): the average of tanh over [0, 1] is ln (cosh 1) = 0.433781
    warpadaa::State s;
    float out = 0.0f;
    CHECK (warpadaa::stepTanh (kWarpDistSoftClip, s, 0.0f, 0.0f, false, out));
    CHECK (warpadaa::stepTanh (kWarpDistSoftClip, s, 1.0f, 0.0f, false, out));
    CHECK_NEAR (out, 0.433781, 1e-5);
    CHECK (!warpadaa::stepTanh (kWarpDistHardClip, s, 1.0f, 0.0f, false, out));
}

// T-020, the question whether polynomial forms should replace the per sample library calls of the exact tiers: the time of the two forms the code already has, alternating in
// one process. The tanh family's ADAA (stepTanh: one exp and one log1p per sample, or the polynomial exp2 and log2 of dsp/fastmath.h) and a phase warp with a sine and a
// cosine (warpPhase, Bend: the library's or the table sine). Printed (WARP-LIBM-TIMING), not checked: a time on a shared machine. On the Mac the library is the faster one for
// the tanh family (m-119); the Cortex-A76 with glibc is not measured.
TEST (own_alias_warp_libm_against_the_polynomial_forms_timing_report)
{
    std::vector<float> in (4096);
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = 0.9f * std::sin (0.013f * static_cast<float> (i)); // a table sample that moves like a low note at 4x
    double best[4] = { 1.0e30, 1.0e30, 1.0e30, 1.0e30 };
    volatile float sink = 0.0f;
    for (int rep = 0; rep < 40; ++rep)
    {
        const int form = rep % 4;
        const bool fast = (form & 1) != 0;
        float acc = 0.0f;
        const auto t0 = std::chrono::steady_clock::now();
        if (form < 2)
        {
            warpadaa::State st;
            for (int it = 0; it < 100; ++it)
                for (const float y : in)
                {
                    float out = 0.0f;
                    warpadaa::stepTanh (kWarpDistSoftClip, st, y, 0.5f, fast, out);
                    acc += out;
                }
        }
        else
            for (int it = 0; it < 100; ++it)
                for (const float y : in)
                {
                    float window = 1.0f;
                    acc += warpPhase (kWarpBend, 0.5f + 0.5f * y, 0.5f, 0.0f, 0.0f, window, nullptr, fast);
                }
        sink = sink + acc;
        best[form] = std::min (best[form], std::chrono::duration<double, std::nano> (std::chrono::steady_clock::now() - t0).count() / (100.0 * static_cast<double> (in.size())));
    }
    std::printf ("WARP-LIBM-TIMING ns per sample: Soft Clip ADAA with the library's exp and log1p %.2f, with the polynomial forms %.2f (%+.1f %%); Bend phase warp with the library's sine and "
                 "cosine %.2f, with the table sine %.2f (%+.1f %%)\n", best[0], best[1], 100.0 * (best[1] / best[0] - 1.0), best[2], best[3], 100.0 * (best[3] / best[2] - 1.0));
}
