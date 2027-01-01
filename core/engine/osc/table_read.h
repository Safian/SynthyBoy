// SynthyBoy - measured output filter of the oscillators.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>

#include "../dsp/sample_read.h"
#include "../dsp/simd.h"
#include "../dsp/util.h"

namespace synthyboy::synth::tableread
{

// The host-rate noise taps use the isolated step fit.
// See docs/dsp-knowledge/antialiasing.md.
inline constexpr float kTaps1[] = {
    0.000000000f, -0.001013129f, 0.003992385f, -0.008516380f, 0.013702606f, -0.018059634f,
    0.019684909f, -0.016153949f, 0.005221233f, 0.015062539f, -0.044862657f, 0.082006557f,
    -0.122277542f, 0.159259458f, -0.175551515f, 0.138158830f, 0.004275684f, -0.283393059f,
    0.489441563f, 0.575865128f, 0.153712353f, 0.009444621f, 0.000000000f, 0.000000000f,
};
// The host-rate wavetable taps also fit the measured harmonic magnitudes while
// constraining the onset, upper-band response and DC gain to the step fit.
inline constexpr float kWavetableTaps1[] = {
    0.002155374f, -0.001980637f, 0.002065956f, -0.006135836f, 0.015394469f, -0.021293482f,
    0.019189300f, -0.011788947f, 0.004570727f, 0.010297238f, -0.042090249f, 0.087302081f,
    -0.127269101f, 0.153980146f, -0.166910458f, 0.145025033f, -0.007656195f, -0.293358695f,
    0.495933808f, 0.587690939f, 0.152593222f, 0.000006724f, -0.002384494f, 0.004354979f,
};

// The host-rate wavetable taps of a table read to the exact harmonic count (OscTick::exactBand): the phase of kWavetableTaps1 (the measured onset), the magnitude 1 at every
// frequency (the reference holds 0.00 dB up to 24 kHz; kWavetableTaps1 falls to -10 dB at 24 kHz).
inline constexpr float kWavetableTapsBand[] = {
    0.001774395f, -0.002044885f, 0.002194202f, -0.002562191f, 0.002747553f, -0.000370923f,
    -0.006581722f, 0.019163180f, -0.038219442f, 0.066800598f, -0.107381177f, 0.158085544f,
    -0.210247595f, 0.250752027f, -0.260295220f, 0.206392125f, -0.022100051f, -0.310031480f,
    0.507400698f, 0.607518446f, 0.127775821f, 0.012993555f, 0.002075089f, -0.005660356f,
};

using sampleread::kReadKernel;
using sampleread::kHalfbandState;
using sampleread::halfbandNow;
using sampleread::halfbandSample;

// Reference A4 measured from the phase slope of held notes at two sample rates.
inline constexpr double kReferenceA4 = 440.003102476;
inline double cyclesPerSample (double hz, double sampleRate) noexcept
{
    // The sample interval has float precision, while pitch and phase have more.
    return hz * static_cast<float> (1.0 / sampleRate);
}

// The octave table occupies evenly spaced samples of the shared full-size FFT cycle.
inline float readOctaveTable (const float* cycle, unsigned fullSize, unsigned size, uint32_t turn) noexcept
{
    const uint64_t position = static_cast<uint64_t> (turn) * size;
    const unsigned cell = static_cast<unsigned> (position >> 32);
    const uint32_t frac = static_cast<uint32_t> (position);
    const auto& weights = kReadKernel.phase[frac >> 27];
    const float u = static_cast<float> (frac & 0x7ffffffu) * (1.0f / 134217728.0f);
    const unsigned stride = fullSize / size;
    unsigned index = (cell - 7u) * stride;
    float sum = 0.0f;
    for (const auto& w : weights)
    {
        sum += cycle[index & (fullSize - 1)] * (((w.c3 * u + w.c2) * u + w.c1) * u + w.c0);
        index += stride;
    }
    return sum;
}

/** Repeats the ends of an octave table for readOctaveRun (): `size` samples from packed[kOctaveLead] on, the last ones again in front of them and the first ones behind, so sixteen taps always lie in
    one piece. */
inline constexpr int kOctaveGuard = 16, kOctaveLead = 7;
inline void wrapOctaveTable (float* packed, int size) noexcept
{
    for (int i = kOctaveLead - 1; i >= 0; --i)
        packed[i] = packed[i + size];
    for (int i = kOctaveLead + size; i < size + kOctaveGuard; ++i)
        packed[i] = packed[i - size];
}

/** The read kernel at 128 phases of a cell (and the end of the last one), the sixteen taps next to each other. A straight line between two phases is within 8e-5 (-82 dB) of the kernel
    for the highest harmonic of the table, and closer by 12 dB for every octave below it. */
struct ReadKernelRows
{
    static constexpr int kPhases = 128;
    float row[kPhases + 1][16] = {};
    constexpr ReadKernelRows()
    {
        for (int p = 0; p <= kPhases; ++p)
        {
            const int cell = p < kPhases ? p / 4 : 31;
            const float u = p < kPhases ? static_cast<float> (p % 4) * 0.25f : 1.0f;
            for (int k = 0; k < 16; ++k)
            {
                const auto& w = kReadKernel.phase[cell][k];
                row[p][k] = ((w.c3 * u + w.c2) * u + w.c1) * u + w.c0;
            }
        }
    }
};
alignas (64) inline constexpr ReadKernelRows kReadKernelRows{};

/** readOctaveTable () at `count` turns of a packed table of `size` samples (a power of two). */
inline void readOctaveRun (const float* packed, unsigned size, const uint32_t* turn, int count, float* out) noexcept
{
    int bits = 0;
    while ((1u << bits) < size)
        ++bits;
#if SB_NEON
    // the places first, four at a time, by way of memory: a move from a vector to an integer register waits for the whole vector pipeline
    constexpr int kPiece = 32;
    uint32_t cell[kPiece + 4], row[kPiece + 4];
    float part[kPiece + 4];
    const int32x4_t up = vdupq_n_s32 (bits), down = vdupq_n_s32 (bits - 32);
    for (int from = 0; from < count; from += kPiece)
    {
        const int n = std::min (count - from, kPiece);
        uint32_t last[4] = {};
        for (int i = 0; i < n; i += 4)
        {
            const uint32_t* at = turn + from + i;
            if (n - i < 4)
            {
                std::copy_n (at, n - i, last);
                at = last;
            }
            const uint32x4_t t = vld1q_u32 (at), frac = vshlq_u32 (t, up);
            vst1q_u32 (cell + i, vshlq_u32 (t, down));   // (a shift by -32 gives 0)
            vst1q_u32 (row + i, vshrq_n_u32 (frac, 25));
            vst1q_f32 (part + i, vmulq_n_f32 (vcvtq_f32_s32 (vreinterpretq_s32_u32 (vandq_u32 (frac, vdupq_n_u32 (0x1ffffffu)))), 1.0f / 33554432.0f));
        }
        // the sum at both phases, then the line between them
        const auto sums = [&] (int i) noexcept
        {
            const float* const x = packed + cell[i];
            const float* const a = kReadKernelRows.row[row[i]];
            float32x4_t v = vld1q_f32 (x), s0 = vmulq_f32 (v, vld1q_f32 (a)), s1 = vmulq_f32 (v, vld1q_f32 (a + 16));
            for (int g = 4; g < 16; g += 4)
            {
                v = vld1q_f32 (x + g);
                s0 = neon::madd (s0, v, vld1q_f32 (a + g));
                s1 = neon::madd (s1, v, vld1q_f32 (a + 16 + g));
            }
            return vpadd_f32 (vadd_f32 (vget_low_f32 (s0), vget_high_f32 (s0)), vadd_f32 (vget_low_f32 (s1), vget_high_f32 (s1)));
        };
        int i = 0;
        for (; i + 1 < n; i += 2)
        {
            const float32x2x2_t both = vtrn_f32 (sums (i), sums (i + 1));
            vst1_f32 (out + from + i, neon::madd (both.val[0], vsub_f32 (both.val[1], both.val[0]), vld1_f32 (part + i)));
        }
        if (i < n)
        {
            const float32x2_t both = sums (i), first = vdup_lane_f32 (both, 0);
            vst1_lane_f32 (out + from + i, neon::maddN (first, vsub_f32 (both, first), part[i]), 1);
        }
    }
#else
    for (int i = 0; i < count; ++i)
    {
        const float* const x = packed + (bits > 0 ? turn[i] >> (32 - bits) : 0u);
        const uint32_t frac = turn[i] << bits;
        const float* const a = kReadKernelRows.row[frac >> 25];
        const float u = static_cast<float> (static_cast<int32_t> (frac & 0x1ffffffu)) * (1.0f / 33554432.0f);
        float sum = 0.0f;
        for (int k = 0; k < 16; ++k)
            sum += x[k] * (a[k] + (a[k + 16] - a[k]) * u);
        out[i] = sum;
    }
#endif
}

/** halfbandSample () for n host samples (first and midpoint of each, times `amp` when given), into `first`. The five stages of both chains lie side by side and work on five successive samples at a
    time: a stage waits only for its own last sample. The first and the last four steps hold the stages that have no sample of this call. */
inline void halfbandRun (float* first, const float* midpoint, const float* amp, int n, float* state) noexcept
{
#if SB_NEON
    using sampleread::kPlainHalfband;
    const float32x4_t ca = vld1q_f32 (kPlainHalfband[0]), cb = vld1q_f32 (kPlainHalfband[1]);
    const float lastC[2] = { kPlainHalfband[0][4], kPlainHalfband[1][4] }, lastS[2] = { state[4], state[9] };
    const float32x2_t cl = vld1_f32 (lastC);
    float32x4_t sa = vld1q_f32 (state), sb = vld1q_f32 (state + 5), xa = vdupq_n_f32 (0.0f), xb = xa;
    float32x2_t sl = vld1_f32 (lastS), xl = vdup_n_f32 (0.0f);
    float in[2][kControlPeriod + 4], out[kControlPeriod + 4 + 2];
    for (int k = 0; k < n; ++k)
    {
        const float a = amp != nullptr ? amp[k] : 1.0f;
        in[0][k] = first[k] * a;
        in[1][k] = midpoint[k] * a;
    }
    std::fill_n (in[0] + n, 4, 0.0f);
    std::fill_n (in[1] + n, 4, 0.0f);
    const uint32x4_t stages = { 0u, 1u, 2u, 3u };
    for (int t = 0; t < n + 4; ++t)
    {
        xa = vextq_f32 (vld1q_dup_f32 (in[0] + t), xa, 3);
        xb = vextq_f32 (vld1q_dup_f32 (in[1] + t), xb, 3);
        const float32x4_t ea = neon::madd (sa, ca, xa), eb = neon::madd (sb, cb, xb);
        const float32x2_t el = neon::madd (sl, cl, xl);
        const float32x4_t na = neon::msub (xa, ca, ea), nb = neon::msub (xb, cb, eb);
        const float32x2_t nl = neon::msub (xl, cl, el);
        if (t >= 4 && t < n)
        {
            sa = na;
            sb = nb;
            sl = nl;
        }
        else
        {
            const uint32x4_t held = vorrq_u32 (vcgtq_u32 (stages, vdupq_n_u32 (static_cast<uint32_t> (t))), vcltq_s32 (vreinterpretq_s32_u32 (stages), vdupq_n_s32 (t - n + 1)));
            sa = vbslq_f32 (held, sa, na);
            sb = vbslq_f32 (held, sb, nb);
            if (t >= 4)
                sl = nl;
        }
        vst1_lane_f32 (out + 2 + t, vmul_n_f32 (vpadd_f32 (el, el), 0.5f), 0);
        xl = vzip_f32 (vget_high_f32 (ea), vget_high_f32 (eb)).val[1];
        xa = ea;
        xb = eb;
    }
    vst1q_f32 (state, sa);
    vst1q_f32 (state + 5, sb);
    state[4] = vget_lane_f32 (sl, 0);
    state[9] = vget_lane_f32 (sl, 1);
    out[4] = state[10];
    out[5] = state[11];
    // out[6 + k] is the sample k of this call: two samples of delay in front of it
    state[10] = n >= 2 ? out[4 + n] : state[11];
    state[11] = out[5 + n];
    std::copy_n (out + 4, n, first);
#else
    for (int k = 0; k < n; ++k)
    {
        const float a = amp != nullptr ? amp[k] : 1.0f;
        first[k] = halfbandSample (first[k] * a, midpoint[k] * a, state);
    }
#endif
}

/** The time and phase of halfbandSample () for a stereo signal at the host rate: inside the band both chains turn the phase alike, so the first one does it alone. The level stays.
    `later`: one sample more, the time of the Spectral oscillator. */
struct HostRateOutput
{
    float stage[5][2] = {}, late[3][2] = {};
};
inline void hostRateOutput (float* left, float* right, int n, bool later, HostRateOutput& s) noexcept
{
    using sampleread::kPlainHalfband;
#if SB_NEON
    float32x2_t stage[5], late0 = vld1_f32 (s.late[0]), late1 = vld1_f32 (s.late[1]), late2 = vld1_f32 (s.late[2]);
    for (int i = 0; i < 5; ++i)
        stage[i] = vld1_f32 (s.stage[i]);
    for (int k = 0; k < n; ++k)
    {
        float32x2_t x = vld1_lane_f32 (right + k, vld1_dup_f32 (left + k), 1);
        for (int i = 0; i < 5; ++i)
        {
            const float32x2_t y = neon::maddN (stage[i], x, kPlainHalfband[0][i]);
            stage[i] = neon::maddN (x, y, -kPlainHalfband[0][i]);
            x = y;
        }
        const float32x2_t out = later ? late0 : late1;
        vst1_lane_f32 (left + k, out, 0);
        vst1_lane_f32 (right + k, out, 1);
        late0 = late1;
        late1 = late2;
        late2 = x;
    }
    for (int i = 0; i < 5; ++i)
        vst1_f32 (s.stage[i], stage[i]);
    vst1_f32 (s.late[0], late0);
    vst1_f32 (s.late[1], late1);
    vst1_f32 (s.late[2], late2);
#else
    float* const channel[2] = { left, right };
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < n; ++k)
        {
            float x = channel[c][k];
            for (int i = 0; i < 5; ++i)
            {
                const float y = s.stage[i][c] + kPlainHalfband[0][i] * x;
                s.stage[i][c] = x - kPlainHalfband[0][i] * y;
                x = y;
            }
            channel[c][k] = s.late[later ? 0 : 1][c];
            s.late[0][c] = s.late[1][c];
            s.late[1][c] = s.late[2][c];
            s.late[2][c] = x;
        }
#endif
}

template <unsigned N>
inline float filter (const float* input, const float (&taps)[N]) noexcept
{
    float sum = 0.0f;
    for (unsigned i = 0; i < N; ++i)
        sum += input[i] * taps[i];
    return sum;
}

inline constexpr int kPlainHistory = sizeof (kTaps1) / sizeof (float) - 1;

inline void filterPlain (float* samples, int length, float* history, const float (&taps)[kPlainHistory + 1] = kTaps1) noexcept
{
    float window[kPlainHistory + kControlPeriod];
    std::copy_n (history, kPlainHistory, window);
    std::copy_n (samples, length, window + kPlainHistory);
    int i = 0;
#if SB_NEON
    for (; i + 8 <= length; i += 8)
    {
        float32x4_t a = vdupq_n_f32 (0.0f), b = a;
        for (int k = 0; k <= kPlainHistory; ++k)
        {
            a = neon::maddN (a, vld1q_f32 (window + i + k), taps[k]);
            b = neon::maddN (b, vld1q_f32 (window + i + k + 4), taps[k]);
        }
        vst1q_f32 (samples + i, a);
        vst1q_f32 (samples + i + 4, b);
    }
#endif
    for (; i < length; ++i)
        samples[i] = filter (window + i, taps);
    std::copy_n (window + length, kPlainHistory, history);
}

/** The output of the oversampled carrier: the sum of the lanes at 2x through the same half band pair as the plain carrier, at its time; `early` is half a host sample before it. */
struct OversampledOutput
{
    static constexpr int kTail = 4; // the samples of the last call in front of the new ones
    float tail[2][kTail] = {};
    float state[2][kHalfbandState] = {};

    void clear() noexcept { *this = OversampledOutput(); }

    /** x: kTail free samples, then 2 n new ones. Adds n samples to out. */
    void run (int channel, float* x, int n, bool early, float* out) noexcept
    {
        std::copy_n (tail[channel], kTail, x);
        const float* const y = x + (early ? 1 : 0);
        for (int k = 0; k < n; ++k)
            out[k] += halfbandNow (y[2 * k], y[2 * k + 1], state[channel]);
        std::copy_n (x + 2 * n, kTail, tail[channel]);
    }
};

} // namespace synthyboy::synth::tableread
