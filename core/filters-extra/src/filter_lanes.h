// SynthyBoy - core/filters-extra: two floats side by side (the left and the right side of a filter).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// ScalarLanes is the reference form (two floats, any platform); NeonLanes is the same on a 64 bit NEON register: 32 bit ARM has no vector division, so there the two quotients are made
// one after the other, AArch64 divides both at once.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

#if (((defined(__arm__) || (defined(__aarch64__) && defined(__linux__))) && defined(__ARM_NEON)) || defined(SYNTHYBOY_FILTER_TEST_NEON)) && !defined(SB_NO_NEON)
 #include <arm_neon.h>
 #include "../../engine/dsp/neon_cmp.h"
 #include "../../engine/dsp/neon_mla.h"
 #define SYNTHYBOY_FILTER_NEON 1
#else
 #define SYNTHYBOY_FILTER_NEON 0
#endif

namespace synthyboy::filters
{
#ifndef M_PI
constexpr float kPi = 3.14159265358979323846f;
#else
constexpr float kPi = static_cast<float> (M_PI);
#endif

/** 0 for a NaN, an infinity and a magnitude below 1e-18, else x. Written on the bit pattern: x is kept where its magnitude bits m satisfy
    bits (1e-18) <= m < bits (infinity) (a NaN has m above the bits of infinity), one unsigned compare after a subtraction. The same result as the float tests
    (isnan || isinf, then |x| < 1e-18) for every input, without the float compares, which 32 bit ARM makes through the VFP
    flags (vcmp, vmrs) with a branch each. */
inline float sanitize (float x) noexcept
{
    const float tinyF = 1e-18f;
    uint32_t u, tiny;
    std::memcpy (&u, &x, 4);
    std::memcpy (&tiny, &tinyF, 4); // (folded to a constant by the compiler)
    return ((u & 0x7fffffffu) - tiny < 0x7f800000u - tiny) ? x : 0.0f;
}

struct ScalarLanes
{
    float v[2];

    static ScalarLanes set (float a, float b) noexcept { return { { a, b } }; }
    static ScalarLanes all (float a) noexcept { return { { a, a } }; }
    float get (int lane) const noexcept { return v[lane]; }

    friend ScalarLanes operator+ (ScalarLanes a, ScalarLanes b) noexcept { return { { a.v[0] + b.v[0], a.v[1] + b.v[1] } }; }
    friend ScalarLanes operator- (ScalarLanes a, ScalarLanes b) noexcept { return { { a.v[0] - b.v[0], a.v[1] - b.v[1] } }; }
    friend ScalarLanes operator* (ScalarLanes a, ScalarLanes b) noexcept { return { { a.v[0] * b.v[0], a.v[1] * b.v[1] } }; }
    friend ScalarLanes operator/ (ScalarLanes a, ScalarLanes b) noexcept { return { { a.v[0] / b.v[0], a.v[1] / b.v[1] } }; }

    /** sanitize () per lane. */
    static ScalarLanes sanitized (ScalarLanes a) noexcept { return { { sanitize (a.v[0]), sanitize (a.v[1]) } }; }
    /** The value limited to -1 .. 1 per lane. */
    static ScalarLanes clampedOne (ScalarLanes a) noexcept { return { { a.v[0] < -1.0f ? -1.0f : (a.v[0] > 1.0f ? 1.0f : a.v[0]), a.v[1] < -1.0f ? -1.0f : (a.v[1] > 1.0f ? 1.0f : a.v[1]) } }; }
    static ScalarLanes smaller (ScalarLanes a, ScalarLanes b) noexcept { return { { b.v[0] < a.v[0] ? b.v[0] : a.v[0], b.v[1] < a.v[1] ? b.v[1] : a.v[1] } }; }
    /** (1 + x^4)^(-1/4) per lane. */
    static ScalarLanes fourthRootPart (ScalarLanes x) noexcept
    {
        const ScalarLanes q = x * x, s = all (1.0f) + q * q;
        return { { 1.0f / std::sqrt (std::sqrt (s.v[0])), 1.0f / std::sqrt (std::sqrt (s.v[1])) } };
    }
};

#if SYNTHYBOY_FILTER_NEON
struct NeonLanes
{
    float32x2_t v;

    static NeonLanes set (float a, float b) noexcept
    {
        // the lanes written as the S halves of the D register (GCC's vector subscript): on 32 bit ARM a float t[2] went through the stack, two stores and a 64 bit load
        float32x2_t r = vdup_n_f32 (a);
        r[1] = b;
        return { r };
    }
    static NeonLanes all (float a) noexcept { return { vdup_n_f32 (a) }; }
    float get (int lane) const noexcept { return lane == 0 ? vget_lane_f32 (v, 0) : vget_lane_f32 (v, 1); }

    friend NeonLanes operator+ (NeonLanes a, NeonLanes b) noexcept { return { vadd_f32 (a.v, b.v) }; }
    friend NeonLanes operator- (NeonLanes a, NeonLanes b) noexcept { return { vsub_f32 (a.v, b.v) }; }
    /** A product that has not been made yet: in front of an add or a subtract it is part of that operation (dsp/neon_mla.h), anywhere else it is the multiply. */
    struct Product
    {
        float32x2_t a, b;
        operator NeonLanes() const noexcept { return { vmul_f32 (a, b) }; }
    };
    friend Product operator* (NeonLanes a, NeonLanes b) noexcept { return { a.v, b.v }; }
    friend NeonLanes operator+ (NeonLanes a, Product p) noexcept { return { neon::madd (a.v, p.a, p.b) }; }
    friend NeonLanes operator+ (Product p, NeonLanes a) noexcept { return { neon::madd (a.v, p.a, p.b) }; }
    friend NeonLanes operator+ (Product p, Product q) noexcept { return { neon::madd (vmul_f32 (p.a, p.b), q.a, q.b) }; }
    friend NeonLanes operator- (NeonLanes a, Product p) noexcept { return { neon::msub (a.v, p.a, p.b) }; }
    friend NeonLanes operator- (Product p, NeonLanes a) noexcept { return { vsub_f32 (vmul_f32 (p.a, p.b), a.v) }; }
    friend NeonLanes operator- (Product p, Product q) noexcept { return { neon::msub (vmul_f32 (p.a, p.b), q.a, q.b) }; }
    friend NeonLanes operator/ (NeonLanes a, NeonLanes b) noexcept
    {
 #if defined(__aarch64__)
        return { vdiv_f32 (a.v, b.v) };
 #else
        // no vector division on 32 bit ARM: two true divisions, written straight into the S halves of the result (no round trip through the stack)
        float32x2_t r = a.v;
        r[0] = a.v[0] / b.v[0];
        r[1] = a.v[1] / b.v[1];
        return { r };
 #endif
    }

    /** sanitize (): 0 for a NaN, an infinity and a magnitude below 1e-18, else the value. On the bit patterns (dsp/neon_cmp.h): the value is kept where its magnitude
        bits m satisfy bits (1e-18) <= m < bits (infinity), which is |x| >= 1e-18 and |x| < infinity of the scalar function (a NaN has m above the bits of infinity);
        one subtraction makes the range a single unsigned compare. A cleared lane is +0, as the scalar 0.0f. */
    static NeonLanes sanitized (NeonLanes a) noexcept
    {
        const uint32x2_t b = vreinterpret_u32_f32 (a.v);
        const uint32_t lo = neoncmp::bitsOf (1e-18f);
        const uint32x2_t m = vand_u32 (b, vdup_n_u32 (neoncmp::kAbsMask));
        const uint32x2_t keep = vclt_u32 (vsub_u32 (m, vdup_n_u32 (lo)), vdup_n_u32 (neoncmp::kInfBits - lo));
        return { vreinterpret_f32_u32 (vand_u32 (b, keep)) };
    }
    static NeonLanes smaller (NeonLanes a, NeonLanes b) noexcept { return { vmin_f32 (a.v, b.v) }; }
    static NeonLanes clampedOne (NeonLanes a) noexcept { return { vmin_f32 (vmax_f32 (a.v, vdup_n_f32 (-1.0f)), vdup_n_f32 (1.0f)) }; }
    /** (1 + x^4)^(-1/4) per lane, to 2e-4: s^(-1/4) = 1 / sqrt (s / sqrt s). */
    static NeonLanes fourthRootPart (NeonLanes x) noexcept
    {
        auto inverseRoot = [] (float32x2_t s) noexcept { const float32x2_t e = vrsqrte_f32 (s); return vmul_f32 (e, vrsqrts_f32 (vmul_f32 (s, e), e)); };
        const float32x2_t q = vmin_f32 (vmul_f32 (x.v, x.v), vdup_n_f32 (1e8f)), s = neon::madd (vdup_n_f32 (1.0f), q, q);
        return { inverseRoot (vmul_f32 (s, inverseRoot (s))) };
    }
};
#endif
} // namespace synthyboy::filters
