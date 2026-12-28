// SynthyBoy - a + b * c and a - b * c on NEON.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// 32 bit ARM: vmla / vmls, one operation for the price of a multiply (m-1185). Both round after the multiply and again after the add, so the samples are those of the two separate operations.
// AArch64 has only the fused form, which rounds once: there the two operations stay apart and equal the scalar code.
#pragma once

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
 #include <arm_neon.h>

namespace synthyboy
{
namespace neon
{
#if defined(__arm__)
inline float32x4_t madd (float32x4_t a, float32x4_t b, float32x4_t c) noexcept { return vmlaq_f32 (a, b, c); }
inline float32x4_t msub (float32x4_t a, float32x4_t b, float32x4_t c) noexcept { return vmlsq_f32 (a, b, c); }
inline float32x4_t maddN (float32x4_t a, float32x4_t b, float c) noexcept { return vmlaq_n_f32 (a, b, c); }
inline float32x4_t msubN (float32x4_t a, float32x4_t b, float c) noexcept { return vmlsq_n_f32 (a, b, c); }
inline float32x2_t madd (float32x2_t a, float32x2_t b, float32x2_t c) noexcept { return vmla_f32 (a, b, c); }
inline float32x2_t msub (float32x2_t a, float32x2_t b, float32x2_t c) noexcept { return vmls_f32 (a, b, c); }
inline float32x2_t maddN (float32x2_t a, float32x2_t b, float c) noexcept { return vmla_n_f32 (a, b, c); }
inline float32x2_t msubN (float32x2_t a, float32x2_t b, float c) noexcept { return vmls_n_f32 (a, b, c); }
#else
inline float32x4_t madd (float32x4_t a, float32x4_t b, float32x4_t c) noexcept { return vaddq_f32 (a, vmulq_f32 (b, c)); }
inline float32x4_t msub (float32x4_t a, float32x4_t b, float32x4_t c) noexcept { return vsubq_f32 (a, vmulq_f32 (b, c)); }
inline float32x4_t maddN (float32x4_t a, float32x4_t b, float c) noexcept { return vaddq_f32 (a, vmulq_n_f32 (b, c)); }
inline float32x4_t msubN (float32x4_t a, float32x4_t b, float c) noexcept { return vsubq_f32 (a, vmulq_n_f32 (b, c)); }
inline float32x2_t madd (float32x2_t a, float32x2_t b, float32x2_t c) noexcept { return vadd_f32 (a, vmul_f32 (b, c)); }
inline float32x2_t msub (float32x2_t a, float32x2_t b, float32x2_t c) noexcept { return vsub_f32 (a, vmul_f32 (b, c)); }
inline float32x2_t maddN (float32x2_t a, float32x2_t b, float c) noexcept { return vadd_f32 (a, vmul_n_f32 (b, c)); }
inline float32x2_t msubN (float32x2_t a, float32x2_t b, float c) noexcept { return vsub_f32 (a, vmul_n_f32 (b, c)); }
#endif
} // namespace neon
} // namespace synthyboy
#endif
