// SynthyBoy - core tests: the FROZEN REFERENCE of the exact 4x decimator of the wavetable oscillator before the two stage redesign (T-019, 2026-12-04): one low pass of 128 taps
// (Kaiser window, cutoff 0.105 cycles per sample of the 4x signal, beta 7.5), one sequential sum per output, and its transposed AArch64 run as it was at 7dbc11b3c. Test only; never
// edit it (test_own_alias_decimator.cpp and test_own_wt_osc_savings.cpp compare the two stage decimator with it). Namespace synthyboy::own::decref.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "osc/wt_osc.h"

namespace synthyboy
{
namespace own
{
namespace decref
{
constexpr int kTaps = 128;
inline const DecimatorTaps<kTaps> kDecimator4 { 0.105, 7.5 };
struct ReversedTaps4
{
    float c[kTaps];
    ReversedTaps4()
    {
        for (int i = 0; i < kTaps; ++i)
            c[i] = kDecimator4.c[kTaps - 1 - i];
    }
};
inline const ReversedTaps4 kDecimator4Rev {};

/** One output: the 128 taps in one sequential sum, newest sample first (x[kTaps - 1] is the newest sample of the window). */
inline float dec128 (const float* x) noexcept
{
    const float* const taps = kDecimator4.c;
    float acc = 0.0f;
    for (int i = 0; i < kTaps; ++i)
        acc += taps[i] * x[kTaps - 1 - i];
    return acc;
}

/** out[k] = dec128 (x + 4 k) for k = 0 .. n - 1; `lanes`: the transposed AArch64 form (a lane is an output, a step a tap, four groups of four outputs), the same bits. */
inline void dec128Run (const float* x, int n, float* out, bool lanes) noexcept
{
    int k = 0;
#if SB_NEON && defined (__aarch64__)
    if (lanes)
    {
        const float* const rev = kDecimator4Rev.c;
        for (; k + 16 <= n; k += 16)
        {
            const float* const b = x + 4 * k;
            float32x4_t a0 = vdupq_n_f32 (0.0f), a1 = a0, a2 = a0, a3 = a0;
            for (int j = kTaps - 4; j >= 0; j -= 4)
            {
                const float32x4x4_t v0 = vld4q_f32 (b + j), v1 = vld4q_f32 (b + j + 16), v2 = vld4q_f32 (b + j + 32), v3 = vld4q_f32 (b + j + 48);
                for (int c = 3; c >= 0; --c)
                {
                    const float32x4_t t = vdupq_n_f32 (rev[j + c]);
                    a0 = vaddq_f32 (a0, vmulq_f32 (t, v0.val[c]));
                    a1 = vaddq_f32 (a1, vmulq_f32 (t, v1.val[c]));
                    a2 = vaddq_f32 (a2, vmulq_f32 (t, v2.val[c]));
                    a3 = vaddq_f32 (a3, vmulq_f32 (t, v3.val[c]));
                }
            }
            vst1q_f32 (out + k, a0);
            vst1q_f32 (out + k + 4, a1);
            vst1q_f32 (out + k + 8, a2);
            vst1q_f32 (out + k + 12, a3);
        }
        for (; k + 4 <= n; k += 4)
        {
            const float* const b = x + 4 * k;
            float32x4_t a0 = vdupq_n_f32 (0.0f);
            for (int j = kTaps - 4; j >= 0; j -= 4)
            {
                const float32x4x4_t v0 = vld4q_f32 (b + j);
                for (int c = 3; c >= 0; --c)
                    a0 = vaddq_f32 (a0, vmulq_f32 (vdupq_n_f32 (rev[j + c]), v0.val[c]));
            }
            vst1q_f32 (out + k, a0);
        }
    }
#else
    (void) lanes;
#endif
    for (; k < n; ++k)
        out[k] = dec128 (x + 4 * k);
}
} // namespace decref
} // namespace own
} // namespace synthyboy
