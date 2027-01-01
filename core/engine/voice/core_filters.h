// SynthyBoy - engine: the eight core filter models (Analog, Dirty, Ladder, Digital, Diode, Formant, Comb, Phaser), original code written from their measured responses. Models 8 and up are the filters-extra collection.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

#include "../dsp/util.h"
#include "../dsp/simd.h"
#include "../dsp/fastmath.h"
#include "../dsp/neon_cmp.h"
#include "../fx/fx_dsp.h"

namespace synthyboy
{
namespace synth
{
struct CoreFilterParams
{
    int model = 3, style = 0;
    float cutoffHz = 1000.0f, res = 0.2f, driveDb = 0.0f, blendRaw = 0.0f; // blendRaw 0 .. 2
    float combOffset = 42.0f, fx = 0.5f, fy = 0.5f, fres = 0.85f, fspread = 0.0f, ftranspose = 0.0f;
    bool fast = false; // tier low: tanh by a rational approximation (error < 1e-4)
};

/** One channel of a core model. process () takes the block's start and end parameters and interpolates the coefficients every 8 samples. */
class CoreFilter
{
    friend struct CoreFilterTestAccess; // tests: the private setups and loops of the models, to compare them with a reference
public:
    /** The weights of the sections for a style and the blend `b` in -1 .. 1. */
    struct Wt { float lp, bp, hp; };
    /** Everything an svfModel call derives from its arguments (tan, divisions, weights, square roots): computed when the parameters change. */
    struct SvfSetup
    {
        float g = 0.0f, R = 0.0f, R1 = 0.0f, dEff = 1.0f, post = 1.0f;
        Wt wa {}, wb {};
        bool two = false, shelf = false;
    };
    struct LadderSetup
    {
        float G = 0.0f, k = 0.0f, pre = 1.0f, post = 1.0f, invDen = 1.0f, c[5] = {};
    };
    /** The values of the Diode loop that come from its parameters; a ramp stores and interpolates only these. */
    struct DiodeBase { float k = 0.0f, dIn = 0.0f, post = 1.0f, g = 0.0f, amount = 0.0f, gh = 0.0f, hfA = 0.0f; };
    /** With what follows from g, gh and k: the tridiagonal elimination (invD, cp), the answer e of the stages to the ladder's input, the reciprocal invSum of the feedback sum and the
        reciprocal hpInv of the high pass in front. */
    struct DiodeSetup : DiodeBase { float hpInv = 1.0f, invSum = 1.0f, invD[4] = {}, cp[3] = {}, e[4] = {}; };
    void prepare (double sampleRate, bool allocComb = true)
    {
        sr = sampleRate;
        memoValid = false;
        rampValid = false;
        svfRampValid = false;
        rampKey = false;
        svfKey = false;
        dioRampValid = false;
        dioKey = false;
        if (allocComb)
            comb.prepare (static_cast<int> (sampleRate * 0.1));
        else
            comb.bind (nullptr, 0);
        reset();
    }

    bool hasComb() const noexcept { return !comb.empty(); }
    void ensureComb() { if (comb.empty()) comb.prepare (static_cast<int> (sr * 0.1)); }
    static std::vector<float> makeCombStorage (double sampleRate)
    {
        return std::vector<float> (static_cast<size_t> (DelayLine::storageSize (static_cast<int> (sampleRate * 0.1))), 0.0f);
    }
    void adoptCombStorage (std::vector<float>&& buf) noexcept
    {
        comb.adopt (std::move (buf));
        combUsed = false;
    }

    void reset() noexcept
    {
        s[0] = s[1] = s[2] = s[3] = s[4] = s[5] = 0.0f;
        for (auto& x : dv) x = 0.0f;
        dHp[0] = dHp[1] = dFb = dU = tilt = 0.0f;
        for (auto& f : fm) f.reset();
        if (combUsed) // the comb line (32 KB) is cleared only if the Comb model has written into it
        {
            comb.reset();
            combUsed = false;
        }
        for (auto& z : ap) z = 0.0f;
        fbState = 0.0f;
        lpA = lpB = 0.0f;
    }

    /** The coefficients change on the absolute 8 sample grid of the control period (t0 = position in the period), so the result does not depend on how the
        host cuts the blocks. */
    void process (const float* in, float* out, int n, const CoreFilterParams& a, const CoreFilterParams& b, int t0) noexcept
    {
        if (sameParams (a, b) && a.cutoffHz >= 1.0f)
        {
            // nothing moves across the period: every 8 sample piece would get exactly b (pow (1, t) = 1, lerp (x, x, t) = x), and the sample loops
            // carry their state from piece to piece, so one call gives the same samples
            block (in, out, n, b);
            return;
        }
        if (b.fast && a.fast && a.model == b.model && a.style == b.style)
        {
            if (b.model == 2)
            {
                ladderRamp (in, out, n, a, b, t0);
                return;
            }
            if (b.model == 0 || b.model == 1 || b.model == 3)
            {
                svfRamp (in, out, n, a, b, t0);
                return;
            }
            if (b.model == 4)
            {
                diodeRamp (in, out, n, a, b, t0);
                return;
            }
        }
        PieceRamp ramp (a, b);
        for (int i = 0; i < n;)
        {
            const int pos = t0 + i;
            const int m = std::min (8 - (pos % 8), n - i);
            const CoreFilterParams p = ramp.at (pos);
            block (in + i, out + i, m, p);
            i += m;
        }
    }

public:
    /** The ramp setups of another channel with the same parameters (the right channel of a filter whose two cutoffs are equal needs what the left one just computed). */
    void adoptRamp (const CoreFilter& o) noexcept
    {
        rampA = o.rampA; rampB = o.rampB; rampP = o.rampP; rampPa = o.rampPa; rampPb = o.rampPb; rampValid = o.rampValid; rampKey = o.rampKey;
        svfRampA = o.svfRampA; svfRampB = o.svfRampB; svfRampP = o.svfRampP; svfRampPa = o.svfRampPa; svfRampPb = o.svfRampPb; svfRampValid = o.svfRampValid; svfKey = o.svfKey;
        dioRampA = o.dioRampA; dioRampB = o.dioRampB; dioRampP = o.dioRampP; dioRampPa = o.dioRampPa; dioRampPb = o.dioRampPb; dioRampValid = o.dioRampValid; dioKey = o.dioKey;
    }
    /** The memo of another channel with the same parameters (what remember (), ensureSvf (), the Ladder, Diode and Formant setups derived from them): the right channel of a
        filter whose two cutoffs are equal finds the setup the left one just computed instead of computing the same values again. States are not touched. */
    void adoptMemo (const CoreFilter& o) noexcept
    {
        memoP = o.memoP; memoValid = o.memoValid; fastMath = o.fastMath;
        mf = o.mf; md = o.md; mr = o.mr; mbraw = o.mbraw;
        svf = o.svf; svfValid = o.svfValid;
        lad = o.lad; ladValid = o.ladValid;
        dio = o.dio; dioValid = o.dioValid;
        fmt = o.fmt; fmtValid = o.fmtValid;
        cmb = o.cmb; cmbValid = o.cmbValid;
        phs = o.phs; phsValid = o.phsValid;
        for (int k = 0; k < 4; ++k)
            fmtCf[k] = o.fmtCf[k];
    }
    /** Two channels whose start parameters are equal and whose end parameters are equal (the pan of the filter is 0): the same samples as `A.process (inA, outA, n, a, b, t0)`
        followed by `B.process (inB, outB, n, a, b, t0)` (with `B.adoptRamp (A)` between them where the ramp setups apply), with the setup of every piece (the cutoff power,
        the tangents, square roots, exp2 and divisions of the model) computed once for the two channels instead of once for each. The states of the channels stay apart. */
    static void processTwin (CoreFilter& A, CoreFilter& B, const float* inA, float* outA, const float* inB, float* outB, int n, const CoreFilterParams& a, const CoreFilterParams& b,
                             int t0, bool steady) noexcept
    {
        // `steady`: sameParams (a, b), known to the caller
        if (steady && a.cutoffHz >= 1.0f)
        {
            A.block (inA, outA, n, b);
            B.adoptMemo (A);
            B.block (inB, outB, n, b);
            return;
        }
        if (b.fast && a.fast && a.model == b.model && a.style == b.style && (b.model == 2 || b.model == 0 || b.model == 1 || b.model == 3))
        {
            A.process (inA, outA, n, a, b, t0);
            B.adoptRamp (A);
            B.process (inB, outB, n, a, b, t0);
            return;
        }
        if (b.fast && a.fast && a.model == b.model && a.style == b.style && b.model == 4)
        {
            // the Diode ramp: the setup of the two ends once for the two channels, and the interpolated setup of every piece once as well
            A.ensureDiodeRamp (a, b);
            B.adoptRamp (A);
            B.fastMath = true;
            for (int i = 0; i < n;)
            {
                const int pos = t0 + i;
                const int m = std::min (8 - (pos % 8), n - i);
                const float t = static_cast<float> ((pos / 8) * 8 + 8) / static_cast<float> (kControlPeriod);
                const DiodeSetup z = diodeRampAt (A.dioRampA, A.dioRampB, t);
#if SB_NEON
                if (!A.scalarLoops && !B.scalarLoops)
                    diodePair (A, B, z, z, inA + i, outA + i, inB + i, outB + i, m);
                else
#endif
                {
                    A.diodeRun (z, inA + i, outA + i, m);
                    B.diodeRun (z, inB + i, outB + i, m);
                }
                i += m;
            }
            return;
        }
#if SB_NEON
        if (b.model == 7 && !A.scalarLoops && !B.scalarLoops)
        {
            phaserRampPair<true> (A, B, inA, outA, inB, outB, n, a, b, a, b, t0);
            return;
        }
#endif
        PieceRamp ramp (a, b);
        for (int i = 0; i < n;)
        {
            const int pos = t0 + i;
            const int m = std::min (8 - (pos % 8), n - i);
            const CoreFilterParams p = ramp.at (pos);
            A.block (inA + i, outA + i, m, p);
            B.adoptMemo (A);
            B.block (inB + i, outB + i, m, p);
            i += m;
        }
    }
    /** Per-period cutoff step multiplier: one std::pow per moving control period instead of one per 8-sample piece. */
    struct PieceRamp
    {
        CoreFilterParams start, end;
        float stepRatio = 1.0f;
        float curCutoff = 0.0f;
        int curPiece = -1;
        bool fixedCutoff = true;

        PieceRamp (const CoreFilterParams& a, const CoreFilterParams& b) noexcept : start (a), end (b)
        {
            fixedCutoff = (a.cutoffHz == b.cutoffHz && a.cutoffHz >= 1.0f);
            if (!fixedCutoff)
                stepRatio = std::pow (b.cutoffHz / std::max (a.cutoffHz, 1.0f), 8.0f / static_cast<float> (kControlPeriod));
        }

        CoreFilterParams at (int pos) noexcept
        {
            const int piece = pos / 8;
            const float t = static_cast<float> (piece * 8 + 8) / static_cast<float> (kControlPeriod);
            CoreFilterParams p = end;
            if (fixedCutoff)
                p.cutoffHz = start.cutoffHz;
            else if (piece * 8 + 8 == kControlPeriod)
                p.cutoffHz = end.cutoffHz;
            else
            {
                if (curPiece < 0)
                {
                    curCutoff = start.cutoffHz * stepRatio;
                    for (int k = 0; k < piece; ++k)
                        curCutoff *= stepRatio;
                }
                else
                {
                    for (int k = curPiece; k < piece; ++k)
                        curCutoff *= stepRatio;
                }
                curPiece = piece;
                p.cutoffHz = curCutoff;
            }
            p.res = lerp (start.res, end.res, t);
            p.driveDb = lerp (start.driveDb, end.driveDb, t);
            p.blendRaw = lerp (start.blendRaw, end.blendRaw, t);
            return p;
        }
    };
    /** The parameters of the piece that ends at t (0 .. 1) of the period: the cutoff by a power, the rest linearly. */
    static CoreFilterParams pieceParams (const CoreFilterParams& a, const CoreFilterParams& b, float t) noexcept
    {
        CoreFilterParams p = b;
        p.cutoffHz = (a.cutoffHz == b.cutoffHz && a.cutoffHz >= 1.0f) ? a.cutoffHz : a.cutoffHz * std::pow (b.cutoffHz / std::max (a.cutoffHz, 1.0f), t);
        p.res = lerp (a.res, b.res, t);
        p.driveDb = lerp (a.driveDb, b.driveDb, t);
        p.blendRaw = lerp (a.blendRaw, b.blendRaw, t);
        return p;
    }
    static bool sameParams (const CoreFilterParams& a, const CoreFilterParams& b) noexcept
    {
        return a.model == b.model && a.style == b.style && a.cutoffHz == b.cutoffHz && a.res == b.res && a.driveDb == b.driveDb && a.blendRaw == b.blendRaw
            && a.combOffset == b.combOffset && a.fx == b.fx && a.fy == b.fy && a.fres == b.fres && a.fspread == b.fspread && a.ftranspose == b.ftranspose && a.fast == b.fast;
    }
    static float sat (float v) noexcept { return v - 0.9f * v * v * v / (v * v + 3.0f); }
    /** tanh: the library function, or at tier low a [7/6] Pade approximant (absolute error below 1e-4, clamped to +-1 beyond |x| = 4.972 where it reaches 1). */
    float th (float x) const noexcept
    {
        return fastMath ? fastmath::tanh (x) : std::tanh (x);
    }
    float hardtanh (float v) const noexcept
    {
        // |v| <= 0.66f on the bit pattern (0x3f28f5c3 is 0.66f; a NaN is above it, as the float compare is false for it): the knee test without a VFP flag transfer
        uint32_t u;
        std::memcpy (&u, &v, sizeof u);
        if ((u & 0x7fffffffu) <= 0x3f28f5c3u)
            return v;
        const float a = std::fabs (v);
        return std::copysign (0.66f + 0.34f * th ((a - 0.66f) / 0.34f), v);
    }
    bool fastMath = false;
    bool scalarLoops = false; // measurements (setSavingsOff, kSavingVectorFilters): the scalar pair loop also where the NEON form exists
    /** The values derived from the parameters (several pow / sqrt / tan) are kept while the parameters stay the same, as they do for most control periods. */
    void remember (const CoreFilterParams& p) noexcept
    {
        if (memoValid && sameParams (p, memoP))
            return;
        // A cutoff ramp invalidates the model setup but leaves the drive gain intact.
        if (!memoValid || p.driveDb != memoP.driveDb)
            md = (p.driveDb == 0.0f) ? 1.0f : std::pow (10.0f, p.driveDb * 0.05f);
        // The three frequency terms only depend on the clamped cutoff and sample rate.
        const bool sameFrequency = memoValid && phsValid && p.cutoffHz == memoP.cutoffHz;
        memoP = p;
        fastMath = p.fast;
        memoValid = true;
        svfValid = false;
        ladValid = false;
        dioValid = false;
        fmtValid = false;
        cmbValid = false;
        phsValid = sameFrequency && p.model == 7;
        mf = std::clamp (p.cutoffHz, 8.0f, static_cast<float> (sr) * 0.45f);
        mr = clamp01 (p.res);
        mbraw = std::clamp (p.blendRaw, 0.0f, 2.0f);
        if (phsValid)
            phaserWeights (phs, mr, md, p);
    }
    /** The setup of the state variable models (0 Analog, 1 Dirty, 3 Digital) for the parameters last passed to remember (). */
    void ensureSvf (const CoreFilterParams& p) noexcept
    {
        if (svfValid)
            return;
        const float f = mf, d = md, r = mr;
        switch (p.model)
        {
            case 3: svf = svfSetup (f, 0.5f + 15.5f * r * r * r, 1.0f, d, d / (2.0f * r * r * r + 1.0f), 1.0f / std::sqrt (d), 3, p.style, p.blendRaw, r); break;
            case 0: svf = analogSetup (f, r, d, p); break;
            default: svf = dirtySetup (f, r, d, p); break;
        }
        svfValid = true;
    }

    void block (const float* in, float* out, int n, const CoreFilterParams& p) noexcept
    {
        remember (p);
        const float f = mf, d = md, r = mr, braw = mbraw;
        switch (p.model)
        {
            case 3: ensureSvf (p); svfModel (in, out, n, 3, true); break;
            case 0: ensureSvf (p); svfModel (in, out, n, 0, false); break;
            case 1: ensureSvf (p); svfModel (in, out, n, 1, false); break;
            case 2: ladder (in, out, n, f, r, d, p.style, braw - 1.0f); break;
            case 4: ensureDiode (p); diodeRun (dio, in, out, n); break;
            case 5: formant (in, out, n, p); break;
            case 6: combFilter (in, out, n, f, r, p); break;
            case 7: ensurePhaser (p); phaserRun (phs, in, out, n); break;
            default: std::copy (in, in + n, out); break;
        }
    }

public:
    /** Two channels of the state variable models with parameters that stay put across the period, in one loop: the two recurrences are independent, so they overlap
        instead of running one after the other. The samples are those of two separate process () calls. False (nothing done) if the case does not apply. */
    /** Two channels of the state variable models in one loop, the setups given (the two chains are independent and overlap). */
    static void svfPairLoop (CoreFilter& A, CoreFilter& B, const SvfSetup& za, const SvfSetup& zb, const float* inA, float* outA, const float* inB, float* outB, int n, int model) noexcept
    {
#if SB_NEON
        if (model == 0 && !A.scalarLoops && !B.scalarLoops && za.two && zb.two && n == kControlPeriod
            && A.fastMath && B.fastMath)
        {
            analogPair (A, B, za, zb, inA, outA, inB, outB);
            return;
        }
        if (model == 3 && !A.scalarLoops)
        {
            svfPairLoopDigitalNeon<true> (A, B, za, zb, inA, outA, inB, outB, n);
            return;
        }
#endif
        svfPairLoopScalar (A, B, za, zb, inA, outA, inB, outB, n, model);
    }
#if SB_NEON
    // Two stereo recurrences in one vector. The upper pair consumes the first
    // section's earlier samples. Prime and drain within this call, preserving
    // each section's boundary state and the original output sample indices.
    static void analogPair (CoreFilter& A, CoreFilter& B, const SvfSetup& za, const SvfSetup& zb,
                            const float* inA, float* outA, const float* inB, float* outB) noexcept
    {
        const auto pair = [] (float a, float b) noexcept { return float32x2_t { a, b }; };
        const auto four = [] (float a, float b, float c, float d) noexcept { return float32x4_t { a, b, c, d }; };
        const auto g = four (za.g, zb.g, za.g, zb.g), r = four (za.R1, zb.R1, kAnalogLoss, kAnalogLoss);
        const AnalogLoop la (za), lb (zb);
        const auto inv = four (1.0f / (1.0f + za.g * za.R1 + za.g * za.g), 1.0f / (1.0f + zb.g * zb.R1 + zb.g * zb.g), la.inv, lb.inv);
        const auto fb = pair (la.k, lb.k), sumInv = pair (la.sumInv, lb.sumInv);
        const auto lp = four (za.wa.lp, zb.wa.lp, za.wb.lp, zb.wb.lp);
        const auto bp = four (za.wa.bp, zb.wa.bp, za.wb.bp, zb.wb.bp);
        const auto hp = four (za.wa.hp, zb.wa.hp, za.wb.hp, zb.wb.hp);
        auto ic1 = four (A.s[0], B.s[0], 0, 0), ic2 = four (A.s[1], B.s[1], 0, 0);
        const auto gain = pair (za.dEff, zb.dEff), post = pair (za.post, zb.post);
        constexpr int delay = 4;
        static_assert (kControlPeriod % delay == 0);
        float32x2_t buf[delay] = {};
        for (int k = 0; k <= kControlPeriod; k += delay)
        {
            if (k == delay)
            {
                ic1 = vcombine_f32 (vget_low_f32 (ic1), pair (A.s[3], B.s[3]));
                ic2 = vcombine_f32 (vget_low_f32 (ic2), pair (A.s[4], B.s[4]));
            }
            if (k == kControlPeriod)
            {
                A.s[0] = ic1[0]; B.s[0] = ic1[1];
                A.s[1] = ic2[0]; B.s[1] = ic2[1];
            }
            for (int j = 0; j < delay; ++j)
            {
                const auto x = k < kControlPeriod ? vmul_f32 (pair (inA[k + j], inB[k + j]), gain) : vdup_n_f32 (0);
                // AnalogLoop::sum () in the upper pair
                const auto held = vmul_f32 (neon::msub (vget_high_f32 (ic1), vget_high_f32 (g), vget_high_f32 (ic2)), vget_high_f32 (inv));
                const auto q = vmul_f32 (neon::madd (buf[j], fb, held), sumInv);
                const auto u = vcombine_f32 (x, pair (fastmath::tanh (q[0]), fastmath::tanh (q[1])));
                const auto v1 = vmulq_f32 (neon::madd (ic1, g, vsubq_f32 (u, ic2)), inv);
                const auto v2 = neon::madd (ic2, g, v1);
                ic1 = neoncmp::flushTiny (vsubq_f32 (vaddq_f32 (v1, v1), ic1));
                ic2 = neoncmp::flushTiny (vsubq_f32 (vaddq_f32 (v2, v2), ic2));
                const auto h = vsubq_f32 (neon::msub (u, r, v1), v2);
                const auto y = neon::madd (neon::madd (vmulq_f32 (lp, v2), bp, v1), hp, h);
                buf[j] = vget_low_f32 (y);
                if (k > 0)
                {
                    const auto o = vmul_f32 (vget_high_f32 (y), post);
                    outA[k + j - delay] = o[0]; outB[k + j - delay] = o[1];
                }
            }
        }
        A.s[3] = ic1[2]; B.s[3] = ic1[3];
        A.s[4] = ic2[2]; B.s[4] = ic2[3];
    }
    static float32x2_t limitPair (CoreFilter& A, CoreFilter& B, float32x2_t v) noexcept
    {
        // hardtanh (): a <= 0.66 ? v : ...; the comparison of the scalar function, per lane (a NaN is not <= 0.66 and goes through the function, as there)
        const uint32x2_t below = neoncmp::absLe (v, 0.66f);
        if ((vget_lane_u32 (below, 0) & vget_lane_u32 (below, 1)) != 0u)
            return v;
        float32x2_t r = vdup_n_f32 (A.hardtanh (vget_lane_f32 (v, 0)));
        r[1] = B.hardtanh (vget_lane_f32 (v, 1));
        return r;
    }
    /** The Digital model (3) of svfPairLoopScalar () with the two channels in the two lanes of a NEON register: the operations of tpt () and of the loop one by one
        (separate multiply and add, the true division: one instruction on AArch64, two scalar divisions on 32 bit ARM), flushDenormal () as a select, and the limiter
        hardtanh () as the scalar function itself for a lane above its knee (below it the value passes: the common case costs a compare). The same samples. With `Recip` (tier low,
        both channels) the two divisions per sample are multiplications by the reciprocals of the denominators, made once per call by the same scalar expressions as in
        svfPairLoopScalar () and svfRun (): the same samples as those loops, within the bound of tpt () of the exact division. */
    template <bool Recip>
    static void svfPairLoopDigitalNeon (CoreFilter& A, CoreFilter& B, const SvfSetup& za, const SvfSetup& zb, const float* inA, float* outA, const float* inB, float* outB, int n) noexcept
    {
        // the lanes are written as the S halves of the D register (GCC's vector subscript; a float t[2] went through the stack on 32 bit ARM), and the compares are
        // the integer forms of dsp/neon_cmp.h (GCC makes a float compare on 32 bit ARM lane by lane through the VFP flags): the same masks for every input
        auto pair = [] (float a, float b) noexcept { float32x2_t r = vdup_n_f32 (a); r[1] = b; return r; };
        auto divide = [] (float32x2_t a, float32x2_t b) noexcept
        {
 #if defined(__aarch64__)
            return vdiv_f32 (a, b);
 #else
            float32x2_t r = a;
            r[0] = a[0] / b[0];
            r[1] = a[1] / b[1];
            return r;
 #endif
        };
        auto flush = [] (float32x2_t v) noexcept { return neoncmp::flushTiny (v); };
        const bool two = za.two;
        const float32x2_t g = pair (za.g, zb.g), R = pair (za.R, zb.R), dEff = pair (za.dEff, zb.dEff), post = pair (za.post, zb.post);
        const float32x2_t waLp = pair (za.wa.lp, zb.wa.lp), waBp = pair (za.wa.bp, zb.wa.bp), waHp = pair (za.wa.hp, zb.wa.hp);
        const float32x2_t wbLp = pair (za.wb.lp, zb.wb.lp), wbBp = pair (za.wb.bp, zb.wb.bp), wbHp = pair (za.wb.hp, zb.wb.hp);
        // the denominators of tpt (): 1 + g Rloop + g g, with Rloop = R1 in the first section and R in the last (the same expression, once instead of per sample)
        const float32x2_t den1 = (!Recip && two) ? pair (1.0f + za.g * za.R1 + za.g * za.g, 1.0f + zb.g * zb.R1 + zb.g * zb.g) : vdup_n_f32 (1.0f);
        const float32x2_t den2 = !Recip ? pair (1.0f + za.g * za.R + za.g * za.g, 1.0f + zb.g * zb.R + zb.g * zb.g) : vdup_n_f32 (1.0f);
        // tier low: the reciprocals, by the scalar divisions of svfPairLoopScalar () (one per denominator and call), not a vector estimate: the same values
        const float32x2_t inv1 = Recip && two ? pair (1.0f / (1.0f + za.g * za.R1 + za.g * za.g), 1.0f / (1.0f + zb.g * zb.R1 + zb.g * zb.g)) : vdup_n_f32 (1.0f);
        const float32x2_t inv2 = Recip ? pair (1.0f / (1.0f + za.g * za.R + za.g * za.g), 1.0f / (1.0f + zb.g * zb.R + zb.g * zb.g)) : vdup_n_f32 (1.0f);
        auto quotient = [&divide] (float32x2_t num, float32x2_t den, float32x2_t inv) noexcept { return Recip ? vmul_f32 (num, inv) : divide (num, den); };
        const float32x2_t twoV = vdup_n_f32 (2.0f);
        const int k2 = two ? 3 : 0;
        float32x2_t a1 = pair (A.s[0], B.s[0]), a2 = pair (A.s[1], B.s[1]);       // the states of the first section (the only one when !two)
        float32x2_t b1 = pair (A.s[k2], B.s[k2]), b2 = pair (A.s[k2 + 1], B.s[k2 + 1]); // the states of the last section
        for (int i = 0; i < n; ++i)
        {
            float32x2_t u = vmul_f32 (pair (inA[i], inB[i]), dEff);
            if (two)
            {
                // tpt (0, u, g, R1, R, ...): the loop runs with R1, the high pass output with the true R
                const float32x2_t v3 = vsub_f32 (u, a2);
                const float32x2_t v1 = quotient (neon::madd (a1, g, v3), den1, inv1);
                const float32x2_t v2 = neon::madd (a2, g, v1);
                a1 = flush (vsub_f32 (vmul_f32 (twoV, v1), a1));
                a2 = flush (vsub_f32 (vmul_f32 (twoV, v2), a2));
                const float32x2_t hp = vsub_f32 (neon::msub (u, R, v1), v2);
                const float32x2_t y1 = neon::madd (neon::madd (vmul_f32 (waLp, v2), waBp, v1), waHp, hp);
                u = limitPair (A, B, y1);
            }
            float32x2_t& c1 = two ? b1 : a1;
            float32x2_t& c2 = two ? b2 : a2;
            const float32x2_t v3 = vsub_f32 (u, c2);
            const float32x2_t v1 = quotient (neon::madd (c1, g, v3), den2, inv2);
            const float32x2_t v2 = neon::madd (c2, g, v1);
            c1 = flush (vsub_f32 (vmul_f32 (twoV, v1), c1));
            c2 = flush (vsub_f32 (vmul_f32 (twoV, v2), c2));
            const float32x2_t hp = vsub_f32 (neon::msub (u, R, v1), v2);
            const float32x2_t y = limitPair (A, B, neon::madd (neon::madd (vmul_f32 (wbLp, v2), wbBp, v1), wbHp, hp));
            const float32x2_t o = vmul_f32 (y, post);
            outA[i] = vget_lane_f32 (o, 0);
            outB[i] = vget_lane_f32 (o, 1);
        }
        if (two)
        {
            A.s[0] = vget_lane_f32 (a1, 0); B.s[0] = vget_lane_f32 (a1, 1);
            A.s[1] = vget_lane_f32 (a2, 0); B.s[1] = vget_lane_f32 (a2, 1);
            A.s[3] = vget_lane_f32 (b1, 0); B.s[3] = vget_lane_f32 (b1, 1);
            A.s[4] = vget_lane_f32 (b2, 0); B.s[4] = vget_lane_f32 (b2, 1);
        }
        else
        {
            A.s[0] = vget_lane_f32 (a1, 0); B.s[0] = vget_lane_f32 (a1, 1);
            A.s[1] = vget_lane_f32 (a2, 0); B.s[1] = vget_lane_f32 (a2, 1);
        }
    }
#endif
    /** The scalar loop of svfPairLoop (): every model, every build. */
    static void svfPairLoopScalar (CoreFilter& A, CoreFilter& B, const SvfSetup& za, const SvfSetup& zb, const float* inA, float* outA, const float* inB, float* outB, int n, int model) noexcept
    {
        const bool linearHard = model == 3;
        const bool two = za.two;
        // All tiers multiply by the per-call reciprocals of the tpt () denominators (verified within -103.6 dB RMS / 4.5e-7 abs in test_filter_savings.cpp)
        constexpr bool recip = true;
        const float inva1 = two ? 1.0f / (1.0f + za.g * za.R1 + za.g * za.g) : 1.0f, invb1 = two ? 1.0f / (1.0f + zb.g * zb.R1 + zb.g * zb.g) : 1.0f;
        const float inva2 = 1.0f / (1.0f + za.g * za.R + za.g * za.g), invb2 = 1.0f / (1.0f + zb.g * zb.R + zb.g * zb.g);
        const AnalogLoop la (za), lb (zb); // read by the Analog model only
        const DirtyLoop da (za), db (zb);  // read by the Dirty model only
        for (int i = 0; i < n; ++i)
        {
            float ua = inA[i] * za.dEff, ub = inB[i] * zb.dEff;
            if (two)
            {
                float lpa, bpa, hpa, lpb, bpb, hpb;
                A.tpt (0, ua, za.g, za.R1, model == 3 ? za.R : za.R1, lpa, bpa, hpa, recip, inva1);
                B.tpt (0, ub, zb.g, zb.R1, model == 3 ? zb.R : zb.R1, lpb, bpb, hpb, recip, invb1);
                const float y1a = za.wa.lp * lpa + za.wa.bp * bpa + za.wa.hp * hpa;
                const float y1b = zb.wa.lp * lpb + zb.wa.bp * bpb + zb.wa.hp * hpb;
                ua = linearHard ? A.hardtanh (y1a) : y1a;
                ub = linearHard ? B.hardtanh (y1b) : y1b;
            }
            float lpa, bpa, hpa, lpb, bpb, hpb;
            const int k = two ? 3 : 0;
            if (model == 1)
            {
                outA[i] = A.dirtySection (k, ua, da) * za.post;
                outB[i] = B.dirtySection (k, ub, db) * zb.post;
                continue;
            }
            if (model == 0)
            {
                A.tpt (k, A.th (la.sum (ua, A.s[k], A.s[k + 1])), za.g, kAnalogLoss, kAnalogLoss, lpa, bpa, hpa, recip, la.inv);
                B.tpt (k, B.th (lb.sum (ub, B.s[k], B.s[k + 1])), zb.g, kAnalogLoss, kAnalogLoss, lpb, bpb, hpb, recip, lb.inv);
            }
            else
            {
                A.tpt (k, ua, za.g, za.R, za.R, lpa, bpa, hpa, recip, inva2);
                B.tpt (k, ub, zb.g, zb.R, zb.R, lpb, bpb, hpb, recip, invb2);
            }
            float ya = za.wb.lp * lpa + za.wb.bp * bpa + za.wb.hp * hpa;
            float yb = zb.wb.lp * lpb + zb.wb.bp * bpb + zb.wb.hp * hpb;
            ya = linearHard ? A.hardtanh (ya) : ya;
            yb = linearHard ? B.hardtanh (yb) : yb;
            outA[i] = ya * za.post;
            outB[i] = yb * zb.post;
        }
    }
    /** Tier low, two channels with the same moving parameters: one setup for both, the four pieces of the period in the paired loops. False if the case does not apply. */
    static bool processRampPair (CoreFilter& A, CoreFilter& B, const float* inA, float* outA, const float* inB, float* outB, int n, const CoreFilterParams& a, const CoreFilterParams& b,
                                 int t0) noexcept
    {
        if (!(a.fast && b.fast && a.model == b.model && a.style == b.style && (b.model == 0 || b.model == 1 || b.model == 2 || b.model == 3)))
            return false;
        A.fastMath = B.fastMath = true;
        const bool ladder = b.model == 2;
        if (ladder)
            A.ensureLadderRamp (a, b);
        else
        {
            A.ensureSvfRamp (a, b);
            if (A.svfRampB.shelf || A.svfRampA.shelf)
                return false;
        }
        for (int i = 0; i < n;)
        {
            const int pos = t0 + i;
            const int m = std::min (8 - (pos % 8), n - i);
            const float t = static_cast<float> ((pos / 8) * 8 + 8) / static_cast<float> (kControlPeriod);
            if (ladder)
            {
                const LadderSetup z = rampAt (A.rampA, A.rampB, t);
                ladderPairLoop (A, B, z, z, inA + i, outA + i, inB + i, outB + i, m);
            }
            else
            {
                const SvfSetup z = svfRampAt (A.svfRampA, A.svfRampB, t);
                svfPairLoop (A, B, z, z, inA + i, outA + i, inB + i, outB + i, m, b.model);
            }
            i += m;
        }
        return true;
    }
    /** Two channels in one loop whose parameters the caller knows to stay put across the period (sameParams (a, b) and a cutoff of at least 1 Hz on both sides). */
    static bool processPairSteady (CoreFilter& A, CoreFilter& B, const float* inA, float* outA, const float* inB, float* outB, int n, const CoreFilterParams& bA, const CoreFilterParams& bB) noexcept
    {
        const int model = bA.model;
#if SB_NEON
        if (model == 7 && bB.model == 7 && !A.scalarLoops && !B.scalarLoops)
        {
            A.remember (bA);
            B.remember (bB);
            A.ensurePhaser (bA);
            B.ensurePhaser (bB);
            phaserPair (A, B, inA, outA, inB, outB, n);
            return true;
        }
        if (model == 4 && bB.model == 4 && bA.fast && bB.fast && !A.scalarLoops && !B.scalarLoops)
        {
            A.remember (bA);
            B.remember (bB);
            A.ensureDiode (bA);
            if (!B.dioValid && sameParams (bA, bB))
            {
                B.dio = A.dio;
                B.dioValid = true;
            }
            B.ensureDiode (bB);
            diodePair (A, B, A.dio, B.dio, inA, outA, inB, outB, n);
            return true;
        }
#endif
        if (bB.model != model || bB.style != bA.style || !(model == 0 || model == 1 || model == 2 || model == 3))
            return false;
        if (model == 2)
            return processPairLadder (A, B, inA, outA, inB, outB, n, bA, bB);
        A.remember (bA);
        B.remember (bB);
        A.ensureSvf (bA);
        B.ensureSvf (bB);
        if (A.svf.shelf || B.svf.shelf || A.svf.two != B.svf.two)
            return false;
        svfPairLoop (A, B, A.svf, B.svf, inA, outA, inB, outB, n, model);
        return true;
    }

private:
    CoreFilterParams memoP;
    bool memoValid = false;
    float mf = 0.0f, md = 1.0f, mr = 0.0f, mbraw = 0.0f;

    static void styleWeights (int style, float b, Wt& A, Wt& B) noexcept
    {
        const float t = 0.5f * (b + 1.0f), pn = std::min (b, 0.0f), m = std::sqrt (0.5f * std::max (b, 0.0f) * std::max (b, 0.0f) + 0.5f);
        switch (style)
        {
            case 2: A = B = { std::min (1.0f - b, 1.0f), 0.0f, std::min (1.0f + b, 1.0f) }; break;
            case 3: A = { t, 0.0f, 1.0f }; B = { 1.0f, 0.0f, t }; break;
            case 4: A = B = { m * (1.0f + pn), 2.0f * m * (1.0f + pn - b), m * (1.0f + pn) }; break;
            default: A = B = { std::max (-b, 0.0f), std::sqrt (std::max (0.0f, 1.0f - b * b)), std::max (b, 0.0f) }; break;
        }
    }

    // one or two (24 dB) state variable sections with the weights of the style; the first section of the Analog and Dirty models is linear, the last one holds the saturation:
    // Analog in its feedback sum (AnalogLoop), Dirty at its output, from which the feedback is taken (DirtyLoop)
    // `dRaw` is the drive as set, `dComp` the drive compensated by the resonance of the model; the style blends them
    SvfSetup svf;
    bool svfValid = false;

    void svfModel (const float* in, float* out, int n, int model, bool linearHard) noexcept
    {
        svfRun (svf, in, out, n, model, linearHard);
    }
    void svfRun (const SvfSetup& z, const float* in, float* out, int n, int model, bool linearHard, bool recip = true) noexcept
    {
        if (z.shelf)
        {
            std::copy (in, in + n, out); // the shelving mode at 0 dB: LP + HP + R BP = u exactly
            return;
        }
        const float g = z.g, R = z.R, R1 = z.R1, dEff = z.dEff, post = z.post;
        const Wt wa = z.wa, wb = z.wb;
        const bool two = z.two;
        // All tiers multiply by the per-call reciprocals of the tpt () denominators (`recip = false` kept for CoreFilterTestAccess tolerance comparison)
        const float inv1 = recip && two ? 1.0f / (1.0f + g * R1 + g * g) : 1.0f, inv2 = recip ? 1.0f / (1.0f + g * R + g * g) : 1.0f;
        const AnalogLoop loop (z); // read by the Analog model only
        const DirtyLoop dirt (z);  // read by the Dirty model only
        for (int i = 0; i < n; ++i)
        {
            float u = in[i] * dEff;
            if (two)
            {
                // the first section: R = 1 in the loop, the weights with the true R inside the high pass
                float lp, bp, hp;
                tpt (0, u, g, R1, model == 3 ? R : R1, lp, bp, hp, recip, inv1);
                float y1 = wa.lp * lp + wa.bp * bp + wa.hp * hp;
                u = linearHard ? hardtanh (y1) : y1;
            }
            float lp, bp, hp;
            const int k = two ? 3 : 0;
            if (model == 1)
            {
                out[i] = dirtySection (k, u, dirt) * post;
                continue;
            }
            if (model == 0)
                tpt (k, th (loop.sum (u, s[k], s[k + 1])), g, kAnalogLoss, kAnalogLoss, lp, bp, hp, recip, loop.inv);
            else
                tpt (k, u, g, R, R, lp, bp, hp, recip, inv2);
            float y = wb.lp * lp + wb.bp * bp + wb.hp * hp;
            y = linearHard ? hardtanh (y) : y;
            out[i] = y * post;
        }
    }
    /** The setup of the state variable models for parameters p, without touching the memo of block (). */
    SvfSetup svfSetupFor (const CoreFilterParams& p) const noexcept
    {
        const float f = std::clamp (p.cutoffHz, 8.0f, static_cast<float> (sr) * 0.45f);
        const float d = (p.driveDb == 0.0f) ? 1.0f : (p.fast ? fastmath::pow10 (p.driveDb * 0.05f) : std::pow (10.0f, p.driveDb * 0.05f));
        const float r = clamp01 (p.res);
        switch (p.model)
        {
            case 3: return svfSetup (f, 0.5f + 15.5f * r * r * r, 1.0f, d, d / (2.0f * r * r * r + 1.0f), 1.0f / std::sqrt (d), 3, p.style, p.blendRaw, r);
            case 0: return analogSetup (f, r, d, p);
            default: return dirtySetup (f, r, d, p);
        }
    }
    /** Tier low, state variable models with moving parameters: the setup (tan, pow, sqrt, divisions) is computed at the two ends of the period, its coefficients are
        interpolated linearly over the four pieces of 8 samples (see ladderRamp). */
    void ensureSvfRamp (const CoreFilterParams& a, const CoreFilterParams& b) noexcept
    {
        fastMath = true;
        if (!(svfKey && sameParams (svfRampPa, a) && sameParams (svfRampPb, b)))
        {
            const SvfSetup startSetup = (svfRampValid && sameParams (svfRampP, a)) ? svfRampB : svfSetupFor (a);
            svfRampA = startSetup;
            if (onlyCutoffDiffers (a, b))
            {
                svfRampB = startSetup; // only the cutoff moved: g is the only part of the setup that depends on it
                const float f = std::clamp (b.cutoffHz, 8.0f, static_cast<float> (sr) * 0.45f);
                svfRampB.g = std::tan (kPif * std::min (f / static_cast<float> (sr), 0.499f));
            }
            else
                svfRampB = svfSetupFor (b);
            svfRampP = b;
            svfRampValid = true;
            svfRampPa = a;
            svfRampPb = b;
            svfKey = true;
        }
    }
    static SvfSetup svfRampAt (const SvfSetup& A, const SvfSetup& B, float t) noexcept
    {
        SvfSetup z = B; // the flags (two, shelf) are those of the end of the period
        z.g = lerp (A.g, B.g, t);
        z.R = lerp (A.R, B.R, t);
        z.R1 = lerp (A.R1, B.R1, t);
        z.dEff = lerp (A.dEff, B.dEff, t);
        z.post = lerp (A.post, B.post, t);
        z.wa = { lerp (A.wa.lp, B.wa.lp, t), lerp (A.wa.bp, B.wa.bp, t), lerp (A.wa.hp, B.wa.hp, t) };
        z.wb = { lerp (A.wb.lp, B.wb.lp, t), lerp (A.wb.bp, B.wb.bp, t), lerp (A.wb.hp, B.wb.hp, t) };
        return z;
    }
    void svfRamp (const float* in, float* out, int n, const CoreFilterParams& a, const CoreFilterParams& b, int t0) noexcept
    {
        ensureSvfRamp (a, b);
        const bool linearHard = b.model == 3;
        for (int i = 0; i < n;)
        {
            const int pos = t0 + i;
            const int m = std::min (8 - (pos % 8), n - i);
            const float t = static_cast<float> ((pos / 8) * 8 + 8) / static_cast<float> (kControlPeriod);
            const SvfSetup z = svfRampAt (svfRampA, svfRampB, t);
            svfRun (z, in + i, out + i, m, b.model, linearHard);
            i += m;
        }
    }
    /** The resonant section of the Analog model: a section with the fixed loss 2 (Q 0.5) whose input is tanh (u + k bp). The positive feedback k gives the resonance and the tanh
        bounds both the driven signal and the oscillation from k = 2 on. SvfSetup::R holds the small signal loss 2 - k, so it interpolates like that of the other models. */
    static constexpr float kAnalogLoss = 2.0f;
    static constexpr float kAnalogFeedback = 2.16f, kAnalogDriveFeedback = 0.0304f; // k = 2.16 sqrt (r) + 0.0304 r per dB of drive
    struct AnalogLoop
    {
        float g, k, inv, sumInv;
        explicit AnalogLoop (const SvfSetup& z) noexcept
            : g (z.g), k (kAnalogLoss - z.R), inv (1.0f / (1.0f + z.g * kAnalogLoss + z.g * z.g)), sumInv (1.0f / (1.0f - k * (g * inv))) {}
        /** The feedback sum with its delay free part solved linearly, before the saturator; the denominator stays positive for k < 4. */
        float sum (float u, float ic1, float ic2) const noexcept { return (u + k * ((ic1 - g * ic2) * inv)) * sumInv; }
    };
    SvfSetup analogSetup (float f, float r, float d, const CoreFilterParams& p) const noexcept
    {
        SvfSetup z = svfSetup (f, 1.0f, 1.0f, d, d / (2.0f * r + 1.0f), 1.0f / std::sqrt (d), 0, p.style, p.blendRaw, r);
        z.R = kAnalogLoss - (kAnalogFeedback * std::sqrt (r) + kAnalogDriveFeedback * p.driveDb * r);
        return z;
    }
    /** The resonant section of the Dirty model, the Sallen-Key form with the saturator inside the loop: V = (N (s) u + k s tanh (V)) / (s + 1)^2 with N = wl + wb s + wh s^2, the output
        is tanh (V). In observer form this takes two states and one tanh for every blend of the outputs. SvfSetup::R holds the small signal loss 2 - k. */
    static constexpr float kDirtyLoss = 2.0f, kDirtyPost = 0.711f;
    struct DirtyLoop
    {
        float g, gk, hp, in, lp, inv, invSmall;
        explicit DirtyLoop (const SvfSetup& z) noexcept
            : g (z.g), gk (z.g * (kDirtyLoss - z.R)), hp (z.wb.hp), in (z.wb.hp + z.g * (z.wb.bp + z.g * z.wb.lp)), lp (z.wb.lp), inv (1.0f / (1.0f + z.g * kDirtyLoss + z.g * z.g)),
              invSmall (1.0f / (1.0f + z.g * z.R + z.g * z.g)) {}
    };
    /** One sample: the loop is solved linearly for the argument of the tanh, then V and the states follow from the saturated output (bounded for every feedback, the loss being fixed). */
    float dirtySection (int k, float u, const DirtyLoop& l) noexcept
    {
        float& ic1 = s[k];
        float& ic2 = s[k + 1];
        const float held = u * l.in + ic1 + l.g * ic2;
        const float y = th (held * l.invSmall);
        const float v = (held + l.gk * y) * l.inv;
        ic1 = flushDenormal (2.0f * (v - l.hp * u) - ic1);
        ic2 = flushDenormal (ic2 + 2.0f * l.g * (l.lp * u - v));
        return y;
    }
    /** The laws of the Dirty model (small signal responses): the feedback k = 0.105 + 2.055 sqrt (r) + 0.0013 per dB of drive, and the input gain a (r) + (d - 0.45) h (r), where the
        style blends h between the raw and the compensated form. The output gain is fixed: the drive is not compensated. */
    SvfSetup dirtySetup (float f, float r, float d, const CoreFilterParams& p) const noexcept
    {
        const float q = std::sqrt (r);
        const float raw = 1.0f / (0.35f + 0.17f * q + 1.6f * r), comp = 1.0f / (0.36f + 0.22f * q + r * (2.7f + 4.2f * r));
        SvfSetup z = svfSetup (f, 1.0f, 1.0f / kDirtyLoss, raw, comp, 1.0f, 1, p.style, p.blendRaw, r);
        z.dEff = 2.9f * q / (1.0f + 4.5f * r) + (d - 0.45f) * z.dEff;
        z.post = kDirtyPost;
        z.R = kDirtyLoss - (0.105f + 2.055f * q + 0.0013f * p.driveDb);
        return z;
    }
    SvfSetup svfRampA, svfRampB;
    CoreFilterParams svfRampP, svfRampPa, svfRampPb;
    bool svfRampValid = false, svfKey = false;
    SvfSetup svfSetup (float f, float Q, float Q1, float dRaw, float dComp, float postBase, int model, int style, float blendRaw, float resKnob) const noexcept
    {
        SvfSetup z;
        z.g = std::tan (kPif * std::min (f / static_cast<float> (sr), 0.499f));
        z.R = 1.0f / std::max (Q, 0.3f);
        z.R1 = 1.0f / Q1;
        const float b = std::clamp (blendRaw - 1.0f, -1.0f, 1.0f);
        if (model == 3 && style == 5)
        {
            z.shelf = true;
            return z;
        }
        styleWeights (style == 5 ? 1 : style, b, z.wa, z.wb);
        // the sections: the Digital model runs one for the styles 0 and 5, two for 1 .. 4; Analog and Dirty one for style 0, two for the others (style 3 the dual pair)
        z.two = style != 0;
        float w = 1.0f, dEff;
        switch (style)
        {
            case 2: w = std::fabs (b); break;
            case 4: w = std::min (1.0f - b, 1.0f); break;
            default: w = 1.0f; break;
        }
        const float t = 0.5f * (b + 1.0f);
        if (style == 3)
            dEff = lerp (dRaw, dComp * (2.0f - t), std::min (1.0f - b, 1.0f));
        else
            dEff = lerp (dRaw, dComp, w);
        float post = postBase; // Digital: 1 / sqrt (d) with the raw drive; Dirty: set by dirtySetup ()
        if (model == 0)
            post = postBase * std::sqrt ((2.0f * resKnob + 1.0f) * dComp) / std::sqrt (std::max ((2.0f * resKnob + 1.0f) * dEff, 1.0e-6f)); // 1 / sqrt ((2 r + 1) d_eff)
        z.dEff = dEff;
        z.post = post;
        return z;
    }
    /** One sample of a state variable section. With `recip` (tier low) the division by 1 + g Rloop + g g is the multiplication by `inv`, the caller's reciprocal of that
        denominator: the result differs from the quotient by at most one unit in the last place per step (the quotient is rounded once, the reciprocal and the product twice;
        the state recursion contracts, so the difference stays at that level: the bound is measured in test_filter_savings.cpp, svf_reciprocal). The exact tier keeps the division. */
    void tpt (int k, float u, float g, float Rloop, float Rhp, float& lp, float& bp, float& hp, bool recip, float inv) noexcept
    {
        float& ic1 = s[k];
        float& ic2 = s[k + 1];
        const float v3 = u - ic2;
        const float v1 = recip ? (ic1 + g * v3) * inv : (ic1 + g * v3) / (1.0f + g * Rloop + g * g);
        const float v2 = ic2 + g * v1;
        ic1 = flushDenormal (2.0f * v1 - ic1);
        ic2 = flushDenormal (2.0f * v2 - ic2);
        lp = v2;
        bp = v1;
        hp = u - Rhp * v1 - v2;
    }

    // four saturating one pole stages with global feedback (zero delay feedback solved linearly); the output is a weighted sum of the input and the stage outputs
    LadderSetup lad;
    bool ladValid = false;

    LadderSetup ladderSetup (float f, float r, float d, int style, float bRaw) const noexcept
    {
        LadderSetup z;
        const float g = std::tan (kPif * std::min (f / static_cast<float> (sr), 0.499f));
        z.G = g / (1.0f + g);
        const float b = std::clamp (bRaw, -1.0f, 1.0f);
        const float Lw = std::max (-b, 0.0f), Bw = std::sqrt (std::max (0.0f, 1.0f - b * b)), Hw = std::max (b, 0.0f);
        const float H = std::min (1.0f + b, 1.0f), L = std::min (1.0f - b, 1.0f);
        const float pn = std::min (b, 0.0f), m = std::sqrt (0.5f * Hw * Hw + 0.5f), q = m * (1.0f + pn), band = 2.0f * m * (1.0f + pn - b);
        const float ab = 1.0f - std::fabs (b);
        float* c = z.c;
        switch (style)
        {
            case 1: c[0] = Hw; c[1] = -4.0f * Hw; c[2] = 6.0f * Hw - ab; c[3] = -4.0f * Hw + 2.0f * ab; c[4] = Lw + Hw - ab; break;
            case 2: c[0] = H * H; c[1] = -4.0f * H * H; c[2] = 6.0f * H * H + 2.0f * H * L; c[3] = -4.0f * H * H - 4.0f * H * L; c[4] = H * H + L * L + 2.0f * H * L; break;
            case 3: c[0] = H; c[1] = -4.0f * H; c[2] = 8.0f * H + 4.0f * L; c[3] = -8.0f * H - 8.0f * L; c[4] = 4.0f * H + 4.0f * L; break;
            case 4: c[0] = q; c[1] = band - 2.0f * q; c[2] = 2.0f * q - band; c[3] = 0.0f; c[4] = 0.0f; break;
            default: c[0] = Hw; c[1] = Bw - 2.0f * Hw; c[2] = Lw - Bw + Hw; c[3] = 0.0f; c[4] = 0.0f; break; // style 0 and 5
        }
        const int st5 = style == 5 ? 0 : style;
        // drive: d (1 + r') faded to d as the blend goes to high pass; style 3 uses the raw drive, style 4 fades between d and that
        const float rp = st5 == 0 ? r : std::sin (r);
        const float dL = d * lerp (1.0f + rp, 1.0f, Hw);
        z.pre = st5 == 3 ? d : (st5 == 4 ? lerp (d, dL, std::min (1.0f - b, 1.0f)) : dL);
        z.post = 1.0f / std::sqrt ((d - 1.0f) * (st5 == 1 ? 0.25f : 0.5f) + 1.0f);
        const float rr = st5 == 0 ? r : std::sin (kPif * 0.5f * r);
        z.k = lerp (0.001f, 4.1f, rr);
        z.invDen = 1.0f / (1.0f + z.k * z.G * z.G * z.G * z.G);
        return z;
    }
    void ladder (const float* in, float* out, int n, float f, float r, float d, int style, float bRaw) noexcept
    {
        if (!ladValid)
        {
            lad = ladderSetup (f, r, d, style, bRaw);
            ladValid = true;
        }
        ladderRun (lad, in, out, n);
    }
    void ladderRun (const LadderSetup& z, const float* in, float* out, int n, bool recip = true) noexcept
    {
        const float G = z.G, k = z.k, pre = z.pre, post = z.post;
        const float c0 = z.c[0], c1 = z.c[1], c2 = z.c[2], c3 = z.c[3], c4 = z.c[4];
        const float omG = 1.0f - G, g2 = G * G, g3 = g2 * G;
        const float den = recip ? 1.0f : (1.0f + k * g2 * g2);
        for (int i = 0; i < n; ++i)
        {
            const float S = omG * (g3 * s[0] + g2 * s[1] + G * s[2] + s[3]); // what the four stages add to the input's share G^4 u (y = G x + (1 - G) s per stage)
            const float u = th ((recip ? (pre * in[i] - k * S) * z.invDen : (pre * in[i] - k * S) / den) * 0.9f) * 1.1f;
            float x = u, st[4];
            for (int j = 0; j < 4; ++j)
            {
                const float v = (x - s[j]) * G;
                const float y = v + s[j];
                s[j] = flushDenormal (y + v);
                st[j] = y;
                x = sat (y);
            }
            out[i] = (c0 * u + c1 * st[0] + c2 * st[1] + c3 * st[2] + c4 * st[3]) * post;
        }
    }
    /** The Ladder setup of parameters p, without touching the memo of block (). */
    LadderSetup ladderSetupFor (const CoreFilterParams& p) const noexcept
    {
        const float f = std::clamp (p.cutoffHz, 8.0f, static_cast<float> (sr) * 0.45f);
        const float d = (p.driveDb == 0.0f) ? 1.0f : (p.fast ? fastmath::pow10 (p.driveDb * 0.05f) : std::pow (10.0f, p.driveDb * 0.05f));
        return ladderSetup (f, clamp01 (p.res), d, p.style, std::clamp (p.blendRaw, 0.0f, 2.0f) - 1.0f);
    }
    /** Tier low, Ladder with moving parameters: the setup (tan, sin, sqrt) is computed at the two ends of the period and its coefficients are interpolated linearly over the
        four pieces of 8 samples, instead of the cutoff by a power and the whole setup again for every piece. The end of one period is the start of the next. */
    void ensureLadderRamp (const CoreFilterParams& a, const CoreFilterParams& b) noexcept
    {
        fastMath = true;
        if (!(rampKey && sameParams (rampPa, a) && sameParams (rampPb, b)))
        {
            // the setup is computed once for a pair of parameter sets: a second call in the same period (the period was cut by an event) and the other channel
            // (adoptRamp) find it again; the start of this period is the end of the last one
            const LadderSetup startSetup = (rampValid && sameParams (rampP, a)) ? rampB : ladderSetupFor (a);
            rampA = startSetup;
            if (onlyCutoffDiffers (a, b))
            {
                rampB = startSetup; // only the cutoff moved: everything but G (and what follows from it) is the setup of a
                rampB.G = cutoffToG (b);
                rampB.invDen = 1.0f / (1.0f + rampB.k * rampB.G * rampB.G * rampB.G * rampB.G);
            }
            else
                rampB = ladderSetupFor (b);
            rampP = b;
            rampValid = true;
            rampPa = a;
            rampPb = b;
            rampKey = true;
        }
    }
    static LadderSetup rampAt (const LadderSetup& A, const LadderSetup& B, float t) noexcept
    {
        LadderSetup z;
        z.G = lerp (A.G, B.G, t);
        z.k = lerp (A.k, B.k, t);
        z.pre = lerp (A.pre, B.pre, t);
        z.post = lerp (A.post, B.post, t);
        z.invDen = lerp (A.invDen, B.invDen, t);
        for (int j = 0; j < 5; ++j)
            z.c[j] = lerp (A.c[j], B.c[j], t);
        return z;
    }
    void ladderRamp (const float* in, float* out, int n, const CoreFilterParams& a, const CoreFilterParams& b, int t0) noexcept
    {
        ensureLadderRamp (a, b);
        for (int i = 0; i < n;)
        {
            const int pos = t0 + i;
            const int m = std::min (8 - (pos % 8), n - i);
            const float t = static_cast<float> ((pos / 8) * 8 + 8) / static_cast<float> (kControlPeriod);
            const LadderSetup z = rampAt (rampA, rampB, t);
            ladderRun (z, in + i, out + i, m);
            i += m;
        }
    }
    LadderSetup rampA, rampB;
    CoreFilterParams rampP, rampPa, rampPb;
    bool rampValid = false, rampKey = false;
    static bool onlyCutoffDiffers (const CoreFilterParams& a, const CoreFilterParams& b) noexcept
    {
        CoreFilterParams t = a;
        t.cutoffHz = b.cutoffHz;
        return sameParams (t, b);
    }
    /** g / (1 + g) of the Ladder for the cutoff of p (what ladderSetup () computes from f). */
    float cutoffToG (const CoreFilterParams& p) const noexcept
    {
        const float f = std::clamp (p.cutoffHz, 8.0f, static_cast<float> (sr) * 0.45f);
        const float g = std::tan (kPif * std::min (f / static_cast<float> (sr), 0.499f));
        return g / (1.0f + g);
    }
public:
    /** Two channels of the Ladder in one loop, the setups given. */
    static void ladderPairLoop (CoreFilter& A, CoreFilter& B, const LadderSetup& za, const LadderSetup& zb, const float* inA, float* outA, const float* inB, float* outB, int n) noexcept
    {
        const float omGa = 1.0f - za.G, ga2 = za.G * za.G, ga3 = ga2 * za.G;
        const float omGb = 1.0f - zb.G, gb2 = zb.G * zb.G, gb3 = gb2 * zb.G;
        for (int i = 0; i < n; ++i)
        {
            const float Sa = omGa * (ga3 * A.s[0] + ga2 * A.s[1] + za.G * A.s[2] + A.s[3]);
            const float Sb = omGb * (gb3 * B.s[0] + gb2 * B.s[1] + zb.G * B.s[2] + B.s[3]);
            const float ua = A.th (((za.pre * inA[i] - za.k * Sa) * za.invDen) * 0.9f) * 1.1f;
            const float ub = B.th (((zb.pre * inB[i] - zb.k * Sb) * zb.invDen) * 0.9f) * 1.1f;
            float xa = ua, xb = ub, sta[4], stb[4];
            for (int j = 0; j < 4; ++j)
            {
                const float va = (xa - A.s[j]) * za.G, vb = (xb - B.s[j]) * zb.G;
                const float ya = va + A.s[j], yb = vb + B.s[j];
                A.s[j] = flushDenormal (ya + va);
                B.s[j] = flushDenormal (yb + vb);
                sta[j] = ya;
                stb[j] = yb;
                xa = sat (ya);
                xb = sat (yb);
            }
            outA[i] = (za.c[0] * ua + za.c[1] * sta[0] + za.c[2] * sta[1] + za.c[3] * sta[2] + za.c[4] * sta[3]) * za.post;
            outB[i] = (zb.c[0] * ub + zb.c[1] * stb[0] + zb.c[2] * stb[1] + zb.c[3] * stb[2] + zb.c[4] * stb[3]) * zb.post;
        }
    }
    static bool processPairLadder (CoreFilter& A, CoreFilter& B, const float* inA, float* outA, const float* inB, float* outB, int n, const CoreFilterParams& bA, const CoreFilterParams& bB) noexcept
    {
        A.remember (bA);
        B.remember (bB);
        if (!A.ladValid)
        {
            A.lad = A.ladderSetup (A.mf, A.mr, A.md, bA.style, A.mbraw - 1.0f);
            A.ladValid = true;
        }
        if (!B.ladValid)
        {
            B.lad = B.ladderSetup (B.mf, B.mr, B.md, bB.style, B.mbraw - 1.0f);
            B.ladValid = true;
        }
        ladderPairLoop (A, B, A.lad, B.lad, inA, outA, inB, outB, n);
        return true;
    }
private:

    /** The diode ladder: a two pole high pass with Q 1 in front (cutoff by the blend), the saturated feedback sum tanh (d' hp - k y4), a 27 Hz high pass, four stages. Stages 1 to 3 couple through
        saturated states, the end stages take their neighbour in full (couplings 1, 1/2 1/2, 1/2 1/2, 1), stage 4 is a plain one pole; the small damping kDiodeDamp y4 keeps the bottom finite.
        The linear part is solved with the trapezoidal rule (tridiagonal, the feedback sum included: no delay in the loop); the saturators enter as the correction tanh (y) - y of the old states. */
    static constexpr float kDiodeCorner = 1.009f, kDiodeGain = 0.4788f, kDiodeDamp = 0.688f, kDiodeHpHz = 27.0f;
    /** The base values of the Diode setup for a cutoff f, resonance r, drive gain d (what remember () derived from the parameters p): a square root, tangents, an exp2. */
    DiodeBase diodeBase (float f, float r, float d, const CoreFilterParams& p) const noexcept
    {
        DiodeBase z;
        const float loop = 0.7f + 16.3f * r * r * r; // the feedback of the whole loop, of which the damping is a part
        z.k = 0.5f * loop - kDiodeDamp;
        z.dIn = kDiodeGain * (0.5f * loop + 1.0f) * d;
        z.post = 1.0f / std::sqrt (d);
        diodeCutoffTerms (z, f, p);
        z.amount = diodeAmount (p);
        const float gf = std::tan (kPif * kDiodeHpHz / static_cast<float> (sr));
        z.hfA = gf / (1.0f + gf);
        return z;
    }
    /** The high pass in front: 24 dB style: the corner moves from cutoff 2^-9 to 2^-1 with the blend; 12 dB style: fixed 2^-1, mixed in by the square of the blend. */
    static float diodeAmount (const CoreFilterParams& p) noexcept
    {
        const float brawS = clamp01 (p.blendRaw * 0.5f); // 0 .. 1
        return p.style == 0 ? brawS * brawS : 1.0f;
    }
    /** What the cutoff f sets in the Diode setup: the ladder's g and the corner of the high pass in front (gh). */
    void diodeCutoffTerms (DiodeBase& z, float f, const CoreFilterParams& p) const noexcept
    {
        const float fc = std::clamp (f * kDiodeCorner, 5.0f, static_cast<float> (sr) * 0.45f);
        z.g = std::tan (kPif * std::min (fc / static_cast<float> (sr), 0.499f));
        const float brawS = clamp01 (p.blendRaw * 0.5f); // 0 .. 1
        const bool style12S = p.style == 0;
        const float hpHz = f * std::exp2 (style12S ? -1.0f : -9.0f + 8.0f * brawS);
        z.gh = std::tan (kPif * std::clamp (hpHz, 1.0f, static_cast<float> (sr) * 0.45f) / static_cast<float> (sr));
    }
    /** What follows from g, gh and k: the tridiagonal elimination, the stages' answer to a unit input and the feedback sum. */
    static DiodeSetup diodeDerive (const DiodeBase& base) noexcept
    {
        DiodeSetup z { base };
        const float g = z.g, h = 0.5f * g;
        const float lo[4] = { 0.0f, h, h, g }, up[3] = { g, h, h };
        z.hpInv = 1.0f / (1.0f + z.gh + z.gh * z.gh);
        for (int j = 0; j < 4; ++j)
        {
            z.invD[j] = 1.0f / (1.0f + g + (j > 0 ? lo[j] * z.cp[j - 1] : 0.0f));
            z.e[j] = (j > 0 ? lo[j] * z.e[j - 1] : g) * z.invD[j];
            if (j < 3)
                z.cp[j] = -up[j] * z.invD[j];
        }
        z.invSum = 1.0f / (1.0f + (z.k + kDiodeDamp) * z.e[3]);
        return z;
    }
    /** The setup of the Diode for the parameters last passed to remember (). */
    void ensureDiode (const CoreFilterParams& p) noexcept
    {
        // Everything below up to the sample loop is a function of the parameters alone (a square root, four tangents, an exp2, a dozen divisions): it is kept while
        // they stay the same (remember ()), as the setups of the other models are. The same expressions, so the same values.
        if (!dioValid)
        {
            dio = diodeDerive (diodeBase (mf, mr, md, p));
            dioValid = true;
        }
    }
    /** Tier low, Diode with moving parameters: the base setup (square root, tangents, exp2) is computed at the two ends of the 32 sample control period (the end of one period is the
        start of the next: one setup per voice and period), and g, gh, k, dIn, post and amount are interpolated linearly over the four pieces of 8 samples, from which
        diodeDerive () makes the rest (six divisions) instead of the whole setup, the cutoff power and a pow of the drive for every piece. NOT bit identical to the
        generic piece loop (the cutoff moved by a power and every value derived from it): the bound is m-140 in docs/measurements, tested in test_filter_savings.cpp. */
    void ensureDiodeRamp (const CoreFilterParams& a, const CoreFilterParams& b) noexcept
    {
        fastMath = true;
        if (!(dioKey && sameParams (dioRampPa, a) && sameParams (dioRampPb, b)))
        {
            // the setup of the end of the last period is the start of this one (if the parameters are continuous), else it is made
            DiodeBase startSetup;
            if (dioRampValid && sameParams (dioRampP, a))
                startSetup = dioRampB;
            else
                startSetup = diodeBase (std::clamp (a.cutoffHz, 8.0f, static_cast<float> (sr) * 0.45f), clamp01 (a.res), a.driveDb == 0.0f ? 1.0f : fastmath::pow10 (a.driveDb * 0.05f), a);
            dioRampA = startSetup;
            const float fb = std::clamp (b.cutoffHz, 8.0f, static_cast<float> (sr) * 0.45f);
            if (onlyCutoffDiffers (a, b))
            {
                dioRampB = startSetup; // only the cutoff moved: g and the corner of the input high pass are what follows from it
                diodeCutoffTerms (dioRampB, fb, b);
            }
            else
                dioRampB = diodeBase (fb, clamp01 (b.res), b.driveDb == 0.0f ? 1.0f : fastmath::pow10 (b.driveDb * 0.05f), b);
            dioRampP = b;
            dioRampValid = true;
            dioRampPa = a;
            dioRampPb = b;
            dioKey = true;
        }
    }
    static DiodeSetup diodeRampAt (const DiodeBase& A, const DiodeBase& B, float t) noexcept
    {
        DiodeBase z = B; // hfA (a constant of the sample rate) is that of the end
        z.k = lerp (A.k, B.k, t);
        z.dIn = lerp (A.dIn, B.dIn, t);
        z.post = lerp (A.post, B.post, t);
        z.g = lerp (A.g, B.g, t);
        z.amount = lerp (A.amount, B.amount, t);
        z.gh = lerp (A.gh, B.gh, t);
        return diodeDerive (z);
    }
    void diodeRamp (const float* in, float* out, int n, const CoreFilterParams& a, const CoreFilterParams& b, int t0) noexcept
    {
        ensureDiodeRamp (a, b);
        for (int i = 0; i < n;)
        {
            const int pos = t0 + i;
            const int m = std::min (8 - (pos % 8), n - i);
            const float t = static_cast<float> ((pos / 8) * 8 + 8) / static_cast<float> (kControlPeriod);
            const DiodeSetup z = diodeRampAt (dioRampA, dioRampB, t);
            diodeRun (z, in + i, out + i, m);
            i += m;
        }
    }
    DiodeBase dioRampA, dioRampB;
    CoreFilterParams dioRampP, dioRampPa, dioRampPb;
    bool dioRampValid = false, dioKey = false;
    /** The sample loop of the Diode for a setup z (all tiers use the precomputed setup reciprocals; `recip = false` kept for CoreFilterTestAccess). */
    void diodeRun (const DiodeSetup& z, const float* in, float* out, int n, bool recip = true) noexcept
    {
        const float k = z.k, post = z.post, g = z.g, amount = z.amount, h = 0.5f * z.g, g2 = 2.0f * z.g, omG = 1.0f - z.g;
        const float gh = z.gh, hpInv = z.hpInv, hfA = z.hfA, sumK = z.k + kDiodeDamp;
        const float* const cp = z.cp;
        const float* const e = z.e;
        const float den[4] = { 1.0f + g, 1.0f + g + h * cp[0], 1.0f + g + h * cp[1], 1.0f + g + g * cp[2] }; // (read only with recip = false)
        const auto over = [&z, &den, recip] (float v, int j) noexcept { return recip ? v * z.invD[j] : v / den[j]; };
        for (int i = 0; i < n; ++i)
        {
            const float x = in[i];
            // two pole high pass (a state variable section with Q 1)
            const float v1 = (dHp[0] + gh * (x - dHp[1])) * hpInv, v2 = dHp[1] + gh * v1;
            dHp[0] = flushDenormal (2.0f * v1 - dHp[0]);
            dHp[1] = flushDenormal (2.0f * v2 - dHp[1]);
            const float hp = x - v1 - v2;
            const float drive = z.dIn * lerp (x, hp, amount);
            // the right hand side with the old states: the linear half of the trapezoidal rule plus the correction of the saturators over the whole step
            const float c0 = th (dv[0]) - dv[0], c1 = th (dv[1]) - dv[1], c2 = th (dv[2]) - dv[2], c3 = th (dv[3]) - dv[3];
            float p[4];
            p[0] = over (omG * dv[0] + g * (dU + dv[1]) + g2 * (c1 - c0), 0);
            p[1] = over (omG * dv[1] + h * (dv[0] + dv[2] + p[0]) + g * (c0 + c2) - g2 * c1, 1);
            p[2] = over (omG * dv[2] + h * (dv[1] + dv[3] + p[1]) + g * c1 - g2 * c2, 2); // (stage 4 acts back linearly)
            p[3] = over (omG * dv[3] + g * (dv[2] + p[2]) + g2 * c2, 3);
            // the feedback sum, solved linearly for y4, then saturated and high passed
            const float held = p[3] + c3;
            const float y4 = held + e[3] * ((drive - dFb - sumK * held) * z.invSum);
            const float sum = th (drive - k * y4);
            const float vf = (sum - dFb) * hfA;
            const float lpf = vf + dFb;
            dFb = flushDenormal (lpf + vf);
            const float u = sum - lpf - kDiodeDamp * y4;
            dU = u;
            float next = p[3] + e[3] * u;
            dv[3] = flushDenormal (next);
            for (int j = 2; j >= 0; --j)
            {
                next = p[j] + e[j] * u - cp[j] * next;
                dv[j] = flushDenormal (next);
            }
            out[i] = dv[3] * post;
        }
    }
#if SB_NEON
    /** th () at tier low (fastmath::tanh) in two lanes: the same operations and the same clamp. On 32 bit ARM, which has no vector division, the quotient is a reciprocal estimate with
        two Newton steps (as WtOsc::div4), a unit in the last place off the scalar one at most. */
    static float32x2_t tanhPair (float32x2_t x) noexcept
    {
        const float32x2_t x2 = vmul_f32 (x, x);
        const float32x2_t num = vmul_f32 (x, neon::madd (vdup_n_f32 (135135.0f), x2, neon::madd (vdup_n_f32 (17325.0f), x2, vadd_f32 (vdup_n_f32 (378.0f), x2))));
        const float32x2_t den = neon::madd (vdup_n_f32 (135135.0f), x2, neon::madd (vdup_n_f32 (62370.0f), x2, neon::madd (vdup_n_f32 (3150.0f), vdup_n_f32 (28.0f), x2)));
 #if defined(__aarch64__)
        const float32x2_t q = vdiv_f32 (num, den);
 #else
        float32x2_t r = vrecpe_f32 (den);
        r = vmul_f32 (r, vrecps_f32 (den, r));
        r = vmul_f32 (r, vrecps_f32 (den, r));
        const float32x2_t q = vmul_f32 (num, r);
 #endif
        const uint32x2_t bits = vreinterpret_u32_f32 (x), lo = vdup_n_u32 (0x409f1aa0u);
        const uint32x2_t beyond = vcle_u32 (vsub_u32 (vand_u32 (bits, vdup_n_u32 (neoncmp::kAbsMask)), lo), vsub_u32 (vdup_n_u32 (neoncmp::kInfBits), lo));
        const uint32x2_t one = vorr_u32 (vand_u32 (bits, vdup_n_u32 (0x80000000u)), vdup_n_u32 (0x3f800000u));
        return vbsl_f32 (beyond, vreinterpret_f32_u32 (one), q);
    }
    /** diodeRun () of two channels at tier low (both fastMath), each with its setup, in the two lanes: the operations of the scalar loop one by one. */
    static void diodePair (CoreFilter& A, CoreFilter& B, const DiodeSetup& za, const DiodeSetup& zb, const float* inA, float* outA, const float* inB, float* outB, int n) noexcept
    {
        const auto pair = [] (float a, float b) noexcept { float32x2_t r = vdup_n_f32 (a); r[1] = b; return r; };
        const float32x2_t k = pair (za.k, zb.k), post = pair (za.post, zb.post), g = pair (za.g, zb.g), amount = pair (za.amount, zb.amount), dIn = pair (za.dIn, zb.dIn);
        const float32x2_t h = vmul_f32 (vdup_n_f32 (0.5f), g), g2 = vadd_f32 (g, g), omG = vsub_f32 (vdup_n_f32 (1.0f), g);
        const float32x2_t gh = pair (za.gh, zb.gh), hpInv = pair (za.hpInv, zb.hpInv), hfA = pair (za.hfA, zb.hfA), invSum = pair (za.invSum, zb.invSum);
        const float32x2_t sumK = vadd_f32 (k, vdup_n_f32 (kDiodeDamp)), damp = vdup_n_f32 (kDiodeDamp);
        const float32x2_t cp0 = pair (za.cp[0], zb.cp[0]), cp1 = pair (za.cp[1], zb.cp[1]), cp2 = pair (za.cp[2], zb.cp[2]);
        const float32x2_t e0 = pair (za.e[0], zb.e[0]), e1 = pair (za.e[1], zb.e[1]), e2 = pair (za.e[2], zb.e[2]), e3 = pair (za.e[3], zb.e[3]);
        const float32x2_t i0 = pair (za.invD[0], zb.invD[0]), i1 = pair (za.invD[1], zb.invD[1]), i2 = pair (za.invD[2], zb.invD[2]), i3 = pair (za.invD[3], zb.invD[3]);
        float32x2_t dv0 = pair (A.dv[0], B.dv[0]), dv1 = pair (A.dv[1], B.dv[1]), dv2 = pair (A.dv[2], B.dv[2]), dv3 = pair (A.dv[3], B.dv[3]);
        float32x2_t hp0 = pair (A.dHp[0], B.dHp[0]), hp1 = pair (A.dHp[1], B.dHp[1]), dFb = pair (A.dFb, B.dFb), dU = pair (A.dU, B.dU);
        for (int i = 0; i < n; ++i)
        {
            const float32x2_t x = pair (inA[i], inB[i]);
            const float32x2_t v1 = vmul_f32 (neon::madd (hp0, gh, vsub_f32 (x, hp1)), hpInv), v2 = neon::madd (hp1, gh, v1);
            hp0 = neoncmp::flushTiny (vsub_f32 (vadd_f32 (v1, v1), hp0));
            hp1 = neoncmp::flushTiny (vsub_f32 (vadd_f32 (v2, v2), hp1));
            const float32x2_t hp = vsub_f32 (vsub_f32 (x, v1), v2);
            const float32x2_t drive = vmul_f32 (dIn, neon::madd (x, vsub_f32 (hp, x), amount));
            const float32x2_t c0 = vsub_f32 (tanhPair (dv0), dv0), c1 = vsub_f32 (tanhPair (dv1), dv1), c2 = vsub_f32 (tanhPair (dv2), dv2), c3 = vsub_f32 (tanhPair (dv3), dv3);
            const float32x2_t p0 = vmul_f32 (neon::madd (neon::madd (vmul_f32 (omG, dv0), g, vadd_f32 (dU, dv1)), g2, vsub_f32 (c1, c0)), i0);
            const float32x2_t p1 = vmul_f32 (neon::msub (neon::madd (neon::madd (vmul_f32 (omG, dv1), h, vadd_f32 (vadd_f32 (dv0, dv2), p0)), g, vadd_f32 (c0, c2)), g2, c1), i1);
            const float32x2_t p2 = vmul_f32 (neon::msub (neon::madd (neon::madd (vmul_f32 (omG, dv2), h, vadd_f32 (vadd_f32 (dv1, dv3), p1)), g, c1), g2, c2), i2);
            const float32x2_t p3 = vmul_f32 (neon::madd (neon::madd (vmul_f32 (omG, dv3), g, vadd_f32 (dv2, p2)), g2, c2), i3);
            const float32x2_t held = vadd_f32 (p3, c3);
            const float32x2_t y4 = neon::madd (held, e3, vmul_f32 (neon::msub (vsub_f32 (drive, dFb), sumK, held), invSum));
            const float32x2_t sum = tanhPair (neon::msub (drive, k, y4));
            const float32x2_t vf = vmul_f32 (vsub_f32 (sum, dFb), hfA), lpf = vadd_f32 (vf, dFb);
            dFb = neoncmp::flushTiny (vadd_f32 (lpf, vf));
            const float32x2_t u = neon::msub (vsub_f32 (sum, lpf), damp, y4);
            dU = u;
            float32x2_t next = neon::madd (p3, e3, u);
            dv3 = neoncmp::flushTiny (next);
            next = neon::msub (neon::madd (p2, e2, u), cp2, next);
            dv2 = neoncmp::flushTiny (next);
            next = neon::msub (neon::madd (p1, e1, u), cp1, next);
            dv1 = neoncmp::flushTiny (next);
            next = neon::msub (neon::madd (p0, e0, u), cp0, next);
            dv0 = neoncmp::flushTiny (next);
            const float32x2_t out = vmul_f32 (dv3, post);
            outA[i] = vget_lane_f32 (out, 0);
            outB[i] = vget_lane_f32 (out, 1);
        }
        const auto keep = [] (float& a, float& b, float32x2_t v) noexcept { a = vget_lane_f32 (v, 0); b = vget_lane_f32 (v, 1); };
        keep (A.dv[0], B.dv[0], dv0);
        keep (A.dv[1], B.dv[1], dv1);
        keep (A.dv[2], B.dv[2], dv2);
        keep (A.dv[3], B.dv[3], dv3);
        keep (A.dHp[0], B.dHp[0], hp0);
        keep (A.dHp[1], B.dHp[1], hp1);
        keep (A.dFb, B.dFb, dFb);
        keep (A.dU, B.dU, dU);
    }
#endif
    float dv[4] = {}, dHp[2] = {}, dFb = 0.0f, dU = 0.0f, tilt = 0.0f;
    DiodeSetup dio;      // the setup of the diode model for the parameters last passed to remember ()
    bool dioValid = false;
    struct FormantSetup { float gain[4] = {}, kq[4] = {}, bpGain[4] = {}; };
    bool fmtValid = false;

    void formant (const float* in, float* out, int n, const CoreFilterParams& p) noexcept
    {
        // vowels: gain dB, resonance share, centre note per formant
        static const float kV[5][4][3] = {
            { { -2, 0.66f, 75.755f }, { -8, 0.75f, 84.545f }, { -9, 1.0f, 100.085f }, { -10, 1.0f, 101.646f } },   // A
            { { 0, 0.66f, 67.350f }, { -14, 0.75f, 92.400f }, { -4, 1.0f, 99.755f }, { -14, 1.0f, 103.350f } },    // E
            { { 0, 0.80f, 61.783f }, { -15, 0.75f, 94.050f }, { -17, 1.0f, 101.038f }, { -20, 1.0f, 103.618f } },  // I
            { { -2, 0.70f, 67.350f }, { -6, 0.75f, 79.350f }, { -14, 1.0f, 99.755f }, { -14, 1.0f, 101.038f } },   // O
            { { 0, 0.70f, 65.038f }, { -20, 0.75f, 74.370f }, { -17, 1.0f, 100.409f }, { -14, 1.0f, 101.646f } } };// U
        static const int kStyle0[4] = { 0, 2, 4, 3 }, kStyle1[4] = { 0, 3, 2, 1 }, kStyle2[4] = { 1, 4, 3, 0 }; // corners (0,0) (1,0) (0,1) (1,1): A I U O / A O I E / E U O A
        // The gains and the coefficients of the four resonators (four pow, four exp2, four tan, eight divisions) are functions of the parameters alone: kept while
        // they stay the same (remember ()). The same expressions, so the same values.
        if (!fmtValid)
        {
        const int* c = p.style == 0 ? kStyle0 : (p.style == 1 ? kStyle1 : kStyle2);
        const float tract = p.style >= 2 ? 1.25f : 1.0f; // the vocal tract style: the same four resonators, narrower, with a gentle spectral tilt (the glottal source)
        float* const gain = fmt.gain;
        float note[4], q[4];
        for (int k = 0; k < 4; ++k)
        {
            auto mixv = [&] (int comp)
            {
                const float b0 = lerp (kV[c[0]][k][comp], kV[c[1]][k][comp], p.fx), b1 = lerp (kV[c[2]][k][comp], kV[c[3]][k][comp], p.fx);
                return lerp (b0, b1, p.fy);
            };
            gain[k] = std::pow (10.0f, mixv (0) * 0.05f);
            float nt = mixv (2) + p.ftranspose;
            nt = lerp (nt, 80.0f, std::clamp (p.fspread, -1.0f, 1.0f));
            note[k] = nt;
            const float rr = clamp01 (p.fres * mixv (1));
            q[k] = (4.0f + 26.0f * rr * rr * rr) * tract;
        }
        // the four resonators keep their frequency and Q for the whole block: the coefficients (an exp2, a tan, a division each) are computed once, not for every sample
        Svf::Coef* const cf = fmtCf;
        float* const kq = fmt.kq;
        float* const bpGain = fmt.bpGain;
        for (int k = 0; k < 4; ++k)
        {
            const float hz = 8.1757989f * std::exp2 (note[k] / 12.0f);
            kq[k] = 1.0f / q[k];
            cf[k] = Svf::coefficients (Svf::coefficient (hz, sr), kq[k]);
            bpGain[k] = kq[k];
        }
        fmtValid = true;
        }
        const Svf::Coef* const cf = fmtCf;
        const float* const gain = fmt.gain;
        const float* const kq = fmt.kq;
        const float* const bpGain = fmt.bpGain;
#if SB_NEON
        if (!scalarLoops && n > 0)
        {
            // The four resonators are four independent filters fed the same sample: one NEON register holds the four. Svf::step () lane by lane (separate multiply
            // and add, flushDenormal as a select); the four band outputs are weighted in the lanes and summed one after the other, as the scalar loop sums them.
            auto four = [] (float a, float b, float c, float d) noexcept { const float t[4] = { a, b, c, d }; return vld1q_f32 (t); };
            auto flush = [] (float32x4_t v) noexcept { return neoncmp::flushTiny (v); }; // flushDenormal () on the bit patterns (dsp/neon_cmp.h)
            const float32x4_t a1 = four (cf[0].a1, cf[1].a1, cf[2].a1, cf[3].a1), a2 = four (cf[0].a2, cf[1].a2, cf[2].a2, cf[3].a2), a3 = four (cf[0].a3, cf[1].a3, cf[2].a3, cf[3].a3);
            const float32x4_t vk = vld1q_f32 (kq), vgain8 = vmulq_f32 (vld1q_f32 (gain), vdupq_n_f32 (8.0f)); // * 8 is exact power-of-2
            const float32x4_t vbpGain = vld1q_f32 (bpGain), two = vdupq_n_f32 (2.0f);
            float32x4_t s1 = four (fm[0].s1, fm[1].s1, fm[2].s1, fm[3].s1), s2 = four (fm[0].s2, fm[1].s2, fm[2].s2, fm[3].s2);
            float32x4_t v1 = vdupq_n_f32 (0.0f), v2 = v1, x = v1;
            for (int i = 0; i < n; ++i)
            {
                x = vdupq_n_f32 (in[i]);
                const float32x4_t v3 = vsubq_f32 (x, s2);
                v1 = neon::madd (vmulq_f32 (a1, s1), a2, v3);
                v2 = neon::madd (neon::madd (s2, a2, s1), a3, v3);
                s1 = flush (vsubq_f32 (vmulq_f32 (two, v1), s1));
                s2 = flush (vsubq_f32 (vmulq_f32 (two, v2), s2));
                const float32x4_t wv = vmulq_f32 (vmulq_f32 (v1, vgain8), vbpGain);
                float y = 0.0f;
                y += vgetq_lane_f32 (wv, 0);
                y += vgetq_lane_f32 (wv, 1);
                y += vgetq_lane_f32 (wv, 2);
                y += vgetq_lane_f32 (wv, 3);
                if (p.style >= 2)
                {
                    tilt += 0.35f * (y - tilt);
                    y = 0.6f * y + 0.4f * tilt;
                }
                out[i] = y;
            }
            // the resonators keep what the last step left in them (states and outputs)
            float ts1[4], ts2[4], tlp[4], tbp[4], thp[4];
            vst1q_f32 (ts1, s1);
            vst1q_f32 (ts2, s2);
            vst1q_f32 (tlp, v2);
            vst1q_f32 (tbp, v1);
            vst1q_f32 (thp, vsubq_f32 (neon::msub (x, vk, v1), v2));
            for (int k = 0; k < 4; ++k)
            {
                fm[k].s1 = ts1[k];
                fm[k].s2 = ts2[k];
                fm[k].lp = tlp[k];
                fm[k].bp = tbp[k];
                fm[k].hp = thp[k];
            }
            return;
        }
#endif
        for (int i = 0; i < n; ++i)
        {
            float y = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                fm[k].step (in[i], cf[k], kq[k]);
                y += fm[k].bp * gain[k] * bpGain[k] * 8.0f;
            }
            if (p.style >= 2)
            {
                tilt += 0.35f * (y - tilt); // a one pole low pass mixed in: -6 dB per octave above 3 kHz like a glottal source
                y = 0.6f * y + 0.4f * tilt;
            }
            out[i] = y;
        }
    }

    /** What the Comb model derives from its parameters (the delay length, the one pole coefficients, the phase delay of the loop filter by a polar / atan2 / exp2 / exp):
        made when the parameters change (remember ()) and shared with the other channel (adoptMemo ()). */
    struct CombSetup
    {
        bool styled = false, band = false;
        int fbStyle = 0;
        float a = 0.0f, aA = 0.0f, aB = 0.0f, lowGain = 1.0f, highGain = 0.0f, readAt = 0.0f, fb = 0.0f, scale = 1.0f, sgn = 1.0f;
    };
    /** What the phaser model derives from its parameters (the stage coefficient by a tan, the tap weights, the two one pole coefficients by exp). */
    struct PhaserSetup
    {
        float a = 0.0f, p1 = 0.0f, p3 = 0.0f, p5 = 0.0f, inv = 1.0f, c1 = 0.0f, c2 = 0.0f, drive = 1.0f, r = 0.0f;
    };

    /** The Comb model: style 0 is the plain comb (the one-pole loop filter at the comb offset; blend and style are not read), styles 1 .. 5 are
        `style = feedback_style + 3 * filter_style` (feedback_style 0 comb, 1 positive flange, 2 negative flange; filter_style 0 low / high blend, 1 band); a style above 5 is 5. */
    void combFilter (const float* in, float* out, int n, float f, float r, const CoreFilterParams& p) noexcept
    {
        if (!cmbValid)
        {
            cmb = combSetup (f, r, p);
            cmbValid = true;
        }
        combRun (cmb, in, out, n);
    }

    CombSetup combSetup (float f, float r, const CoreFilterParams& p) const noexcept
    {
        CombSetup z;
        const int st = std::clamp (p.style, 0, 5);
        if (st == 0)
        {
            const float T = std::clamp (static_cast<float> (sr) / std::max (f, 20.0f), 2.0f, static_cast<float> (sr) * 0.09f);
            float fb = lerp (-1.0f, 1.0f, r);
            fb = fb / std::sqrt (std::fabs (fb) + 1.0e-5f);
            z.fb = std::clamp (fb, -0.98f, 0.98f);
            z.scale = 1.0f - 0.5f * z.fb * z.fb;
            const float loopHz = std::clamp (f * std::exp2 (p.combOffset / 12.0f), 20.0f, static_cast<float> (sr) * 0.45f);
            z.a = OnePole::coefficient (loopHz, sr);
            // The loop filter delays the signal as well: the phase delay of its one pole at the pitch (about T / 70 at the default offset of 42 semitones, 1.1 % of the period
            // = 19 cents flat) is taken off the length of the delay line, so the comb resonates at sr / T, the pitch of the cutoff.
            const float w0 = kTwoPif * std::max (f, 20.0f) / static_cast<float> (sr), bpole = 1.0f - z.a;
            const float loopDelay = std::atan2 (bpole * std::sin (w0), 1.0f - bpole * std::cos (w0)) / w0;
            z.readAt = std::max (T - 1.0f - loopDelay, 0.0f);
            return z;
        }
        z.styled = true;
        z.fbStyle = st % 3;
        z.band = st >= 3;
        const float srf = static_cast<float> (sr), fe = std::max (f, 20.0f);
        const float T = std::clamp (srf / fe, 2.0f, srf * 0.09f);
        const float fc = fe * std::exp2 (p.combOffset / 12.0f);
        const float edge = srf / 2.1f;
        if (!z.band)
        {
            // a low / high blend around the corner n_cut + comb_offset (one pole split), then a second one pole high pass at n_cut - 48 semitones
            z.aA = OnePole::coefficient (std::clamp (fc, 1.0f, edge), sr);
            z.lowGain = std::clamp (2.0f - p.blendRaw, 0.0f, 1.0f);
            z.highGain = std::clamp (p.blendRaw, 0.0f, 1.0f);
            z.aB = OnePole::coefficient (std::clamp (fe * 0.0625f, 1.0f, edge), sr);
        }
        else
        {
            // a band around n_cut + comb_offset whose half width is blend * 4 octaves: a high pass at the lower corner, a low pass at the upper one
            const float octaves = clamp01 (p.blendRaw * 0.5f) * 4.0f;
            z.aA = OnePole::coefficient (std::clamp (fc * std::exp2 (octaves), 1.0f, edge), sr);
            z.aB = OnePole::coefficient (std::clamp (fc * std::exp2 (-octaves), 1.0f, edge), sr);
        }
        // the loop filter delays the signal at the pitch: its phase delay is taken off the delay line (as for the plain comb), so the comb rings at sr / T
        using Cx = std::complex<float>;
        const float w0 = kTwoPif * fe / srf;
        const Cx zi = std::polar (1.0f, -w0);
        auto onePole = [&] (float a) { return Cx (a) / (Cx (1.0f) - Cx (1.0f - a) * zi); };
        Cx H;
        if (!z.band)
        {
            const Cx lp = onePole (z.aA);
            H = (z.lowGain * lp + z.highGain * (Cx (1.0f) - lp)) * (Cx (1.0f) - onePole (z.aB));
        }
        else
            H = (Cx (1.0f) - onePole (z.aB)) * onePole (z.aA);
        const float loopDelay = -std::arg (H) / w0;
        const float lineT = z.fbStyle == 2 ? 0.5f * T : T;
        z.readAt = std::max (lineT - 1.0f - loopDelay, 0.0f);
        if (z.fbStyle == 0)
        {
            float fb = lerp (-1.0f, 1.0f, r);
            fb = fb / std::sqrt (std::fabs (fb) + 1.0e-5f);
            z.fb = std::clamp (fb, -0.98f, 0.98f);
            z.scale = 1.0f - 0.5f * z.fb * z.fb;
        }
        else
        {
            // flanges: the delay line holds x / sqrt (2) + hardtanh (fb filtered (delay)); the output is x / sqrt (2) scale + filtered (negative: the feedback and the output term
            // inverted, the read at T / 2)
            z.fb = std::min (clamp01 (r), 0.98f);
            z.sgn = z.fbStyle == 2 ? -1.0f : 1.0f;
            z.scale = 1.0f / (1.0f + z.fb);
        }
        return z;
    }

    void combRun (const CombSetup& z, const float* in, float* out, int n) noexcept
    {
        if (comb.empty())
        {
            std::fill (out, out + n, 0.0f);
            return;
        }
        combUsed = true;
        if (!z.styled)
        {
            const float a = z.a, fb = z.fb, scale = z.scale, readAt = z.readAt;
            for (int i = 0; i < n; ++i)
            {
                const float v = scale * in[i] + fb * comb.read (readAt);
                lpA += a * (v - lpA);
                lpA = flushDenormal (lpA);
                const float w = hardtanh (lpA);
                comb.push (w);
                out[i] = w;
            }
            return;
        }
        const bool band = z.band;
        const float aA = z.aA, aB = z.aB, lowGain = z.lowGain, highGain = z.highGain, readAt = z.readAt, fb = z.fb, scale = z.scale;
        auto filtered = [&] (float x) noexcept
        {
            if (!band)
            {
                lpA = flushDenormal (lpA + aA * (x - lpA));
                const float sp = lowGain * lpA + highGain * (x - lpA);
                lpB = flushDenormal (lpB + aB * (sp - lpB));
                return sp - lpB;
            }
            lpB = flushDenormal (lpB + aB * (x - lpB));
            const float h = x - lpB;
            lpA = flushDenormal (lpA + aA * (h - lpA));
            return lpA;
        };
        if (z.fbStyle == 0)
        {
            for (int i = 0; i < n; ++i)
            {
                const float w = hardtanh (filtered (scale * in[i] + fb * comb.read (readAt)));
                comb.push (w);
                out[i] = w;
            }
            return;
        }
        const float sgn = z.sgn;
        const float inGain = 0.70710678f;
        for (int i = 0; i < n; ++i)
        {
            const float fd = filtered (comb.read (readAt));
            comb.push (inGain * in[i] + hardtanh (sgn * fb * fd));
            out[i] = inGain * in[i] * scale + sgn * fd;
        }
    }

    void ensurePhaser (const CoreFilterParams& p) noexcept
    {
        if (!phsValid)
        {
            phs = phaserSetup (mf, mr, md, p);
            phsValid = true;
        }
    }

    PhaserSetup phaserSetup (float f, float r, float d, const CoreFilterParams& p) const noexcept
    {
        PhaserSetup z;
        const float g = phaserStageG (f, sr);
        z.a = g / (1.0f + g);
        z.c1 = OnePole::coefficient (f / 20.0f, sr);
        z.c2 = OnePole::coefficient (f * 20.0f, sr);
        phaserWeights (z, r, d, p);
        return z;
    }

    static void phaserWeights (PhaserSetup& z, float r, float d, const CoreFilterParams& p) noexcept
    {
        const float braw = std::clamp (p.blendRaw, 0.0f, 2.0f);
        z.p1 = clamp01 (1.0f - braw);
        z.p5 = clamp01 (braw - 1.0f);
        z.p3 = 1.0f - z.p1 - z.p5;
        z.inv = p.style == 1 ? -1.0f : 1.0f;
        z.drive = d * (1.0f + 0.5f * r); // the product the loop formed per sample first: (d * (1 + 0.5 r)) * in
        z.r = r;
    }

#if SB_NEON
    // Inline into both callers so that the stereo state stays local to the sample loop.
#if defined(__GNUC__) || defined(__clang__)
    __attribute__ ((always_inline))
#endif
    static inline void phaserSamples (CoreFilter& A, CoreFilter& B, const PhaserSetup& right,
                                      const float* inA, float* outA, const float* inB, float* outB, int n,
                                      float32x2_t (&ap)[12], float32x2_t& fb, float32x2_t& lo, float32x2_t& hi) noexcept
    {
        auto pair = [] (float a, float b) noexcept { float32x2_t r = vdup_n_f32 (a); r[1] = b; return r; };
        const auto a = pair (A.phs.a, right.a);
        const auto a2 = a * 2.0f;
        const auto k1 = vdup_n_f32 (1.0f) - a2;
        const auto k2 = (vdup_n_f32 (1.0f) - a) * -2.0f;
        const auto p1 = pair (A.phs.p1, right.p1);
        const auto p3 = pair (A.phs.p3, right.p3);
        const auto p5 = pair (A.phs.p5, right.p5);
        const auto inv = pair (A.phs.inv, right.inv);
        const auto c1 = pair (A.phs.c1, right.c1);
        const auto c2 = pair (A.phs.c2, right.c2);
        const auto drive = pair (A.phs.drive, right.drive);
        const auto r = pair (A.phs.r, right.r);
        for (int i = 0; i < n; ++i)
        {
            const auto input = pair (inA[i], inB[i]);
            auto x = limitPair (A, B, input * drive + fb * inv);
            auto stage4 = [&] (int base) noexcept
            {
                // Reformulated all-pass stage: x' = k1 * x + k2 * ap, ap' = a2 * x + k1 * ap.
                // Cuts serial dependency depth on x from 5 to 2 FP ops per stage while keeping
                // the state update off the x critical path; two stereo states flush together.
                for (int st = base; st < base + 4; st += 2)
                {
                    const auto s0 = ap[st];
                    const auto s1 = ap[st + 1];
                    const auto x0 = x;
                    x = x0 * k1 + s0 * k2;
                    const auto x1 = x;
                    x = x1 * k1 + s1 * k2;
                    const auto next = neoncmp::flushTiny (vcombine_f32 (x0 * a2 + s0 * k1, x1 * a2 + s1 * k1));
                    ap[st] = vget_low_f32 (next);
                    ap[st + 1] = vget_high_f32 (next);
                }
                return x;
            };
            const auto tap0 = stage4 (0);
            const auto tap1 = stage4 (4);
            const auto tap2 = stage4 (8);
            const auto y = tap0 * p1 + tap1 * p3 + tap2 * p5;
            lo = neoncmp::flushTiny (lo + (y - lo) * c2);
            hi = neoncmp::flushTiny (hi + (lo - hi) * c1);
            fb = neoncmp::flushTiny ((lo - hi) * r);
            const auto out = (input + y * inv) * 0.5f;
            outA[i] = out[0];
            outB[i] = out[1];
        }
    }

    /** The two channels of phaserRun with independent coefficients and recurrence per lane. */
    static void phaserPair (CoreFilter& A, CoreFilter& B, const float* inA, float* outA, const float* inB, float* outB, int n) noexcept
    {
        auto pair = [] (float a, float b) noexcept { float32x2_t r = vdup_n_f32 (a); r[1] = b; return r; };
        float32x2_t ap[12];
        // Interleave two stages per load. Keep the recursive sample order intact.
        for (int j = 0; j < 12; j += 2)
        {
            const auto states = vzip_f32 (vld1_f32 (A.ap + j), vld1_f32 (B.ap + j));
            ap[j] = states.val[0];
            ap[j + 1] = states.val[1];
        }
        auto fb = pair (A.fbState, B.fbState), lo = pair (A.lpA, B.lpA), hi = pair (A.lpB, B.lpB);
        phaserSamples (A, B, B.phs, inA, outA, inB, outB, n, ap, fb, lo, hi);
        for (int j = 0; j < 12; j += 2)
        {
            const auto states = vuzp_f32 (ap[j], ap[j + 1]);
            vst1_f32 (A.ap + j, states.val[0]);
            vst1_f32 (B.ap + j, states.val[1]);
        }
        A.fbState = fb[0]; B.fbState = fb[1];
        A.lpA = lo[0]; B.lpA = lo[1];
        A.lpB = hi[0]; B.lpB = hi[1];
    }

public:
    /** Pack the state once per ramp. Independent cutoffs keep independent setups. */
    template <bool Shared>
    static void phaserRampPair (CoreFilter& A, CoreFilter& B, const float* inA, float* outA, const float* inB, float* outB, int n,
                                const CoreFilterParams& start, const CoreFilterParams& end, const CoreFilterParams& startR, const CoreFilterParams& endR, int t0) noexcept
    {
        auto pair = [] (float a, float b) noexcept { float32x2_t r = vdup_n_f32 (a); r[1] = b; return r; };
        float32x2_t ap[12];
        // Interleave one four-stage section per load pair.
        for (int j = 0; j < 12; j += 4)
        {
            const auto states = vzipq_f32 (vld1q_f32 (A.ap + j), vld1q_f32 (B.ap + j));
            ap[j] = vget_low_f32 (states.val[0]);
            ap[j + 1] = vget_high_f32 (states.val[0]);
            ap[j + 2] = vget_low_f32 (states.val[1]);
            ap[j + 3] = vget_high_f32 (states.val[1]);
        }
        auto fb = pair (A.fbState, B.fbState), lo = pair (A.lpA, B.lpA), hi = pair (A.lpB, B.lpB);
        PieceRamp rampL (start, end);
        PieceRamp rampR (Shared ? start : startR, Shared ? start : endR);
        for (int i = 0; i < n;)
        {
            const int pos = t0 + i;
            const int m = std::min (8 - (pos % 8), n - i);
            const CoreFilterParams p = rampL.at (pos);
            A.remember (p);
            A.ensurePhaser (p);
            if constexpr (Shared)
                B.fastMath = A.fastMath; // limitPair reads both limiter modes
            else
            {
                const CoreFilterParams q = rampR.at (pos);
                B.remember (q);
                B.ensurePhaser (q);
            }
            phaserSamples (A, B, Shared ? A.phs : B.phs, inA + i, outA + i, inB + i, outB + i, m, ap, fb, lo, hi);
            i += m;
        }
        if (Shared && n > 0)
            B.adoptMemo (A);
        for (int j = 0; j < 12; j += 4)
        {
            const auto states = vuzpq_f32 (vcombine_f32 (ap[j], ap[j + 1]), vcombine_f32 (ap[j + 2], ap[j + 3]));
            vst1q_f32 (A.ap + j, states.val[0]);
            vst1q_f32 (B.ap + j, states.val[1]);
        }
        A.fbState = fb[0]; B.fbState = fb[1];
        A.lpA = lo[0]; B.lpA = lo[1];
        A.lpB = hi[0]; B.lpB = hi[1];
    }
private:
#endif

    void phaserRun (const PhaserSetup& z, const float* in, float* out, int n) noexcept
    {
        const float a2 = 2.0f * z.a, k1 = 1.0f - a2, k2 = -2.0f * (1.0f - z.a);
        const float p1 = z.p1, p3 = z.p3, p5 = z.p5, inv = z.inv, c1 = z.c1, c2 = z.c2, drive = z.drive, r = z.r;
        for (int i = 0; i < n; ++i)
        {
            float x = hardtanh (drive * in[i] + inv * fbState);
            auto stage4 = [&] (int base) noexcept
            {
                for (int st = base; st < base + 4; ++st)
                {
                    const float s = ap[st];
                    const float xIn = x;
                    x = xIn * k1 + s * k2;
                    ap[st] = flushDenormal (xIn * a2 + s * k1);
                }
                return x;
            };
            const float tap0 = stage4 (0);
            const float tap1 = stage4 (4);
            const float tap2 = stage4 (8);
            const float outAp = p1 * tap0 + p3 * tap1 + p5 * tap2;
            lpA = flushDenormal (lpA + c2 * (outAp - lpA));
            lpB = flushDenormal (lpB + c1 * (lpA - lpB));
            fbState = flushDenormal (r * (lpA - lpB));
            out[i] = 0.5f * (in[i] + inv * outAp);
        }
    }

    CombSetup cmb;       // the setups of the Comb and phaser models for the parameters last passed to remember ()
    PhaserSetup phs;
    bool cmbValid = false, phsValid = false;

    double sr = 48000.0;
    float s[6] = {};
    Svf fm[4];
    FormantSetup fmt;    // the setup of the formant model for the parameters last passed to remember ()
    Svf::Coef fmtCf[4];
    DelayLine comb;
    bool combUsed = false;
    float ap[12] = {};
    float fbState = 0.0f, lpA = 0.0f, lpB = 0.0f;
};
} // namespace synth
} // namespace synthyboy
