// SynthyBoy - core/filters-extra: the step to the double rate and back (two path all-pass half-band filters), on a lane type of filter_lanes.h.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy::filters
{
/** Coefficients of the two path all-pass half-band (order 11, 70 dB stopband). */
inline constexpr float kHalfBandPath0[3] = { 0.084927909f, 0.502607611f, 0.903745454f };
inline constexpr float kHalfBandPath1[2] = { 0.275733408f, 0.713682430f };

template <class V> inline V halfBandSection (V x, float c, V& st) noexcept
{
    const V k = V::all (c), y = k * x + st;
    st = x - k * y;
    return y;
}

template <class V> struct HalfBandUp
{
    V p0[3], p1[2];
    void step (V x, V& even, V& odd) noexcept
    {
        even = odd = x;
        for (int i = 0; i < 3; ++i)
            even = halfBandSection (even, kHalfBandPath0[i], p0[i]);
        for (int i = 0; i < 2; ++i)
            odd = halfBandSection (odd, kHalfBandPath1[i], p1[i]);
    }
};

template <class V> struct HalfBandDown
{
    V p0[3], p1[2], previousOdd;
    V step (V even, V odd) noexcept
    {
        V a = even, b = previousOdd;
        previousOdd = odd;
        for (int i = 0; i < 3; ++i)
            a = halfBandSection (a, kHalfBandPath0[i], p0[i]);
        for (int i = 0; i < 2; ++i)
            b = halfBandSection (b, kHalfBandPath1[i], p1[i]);
        return V::all (0.5f) * (a + b);
    }
};
} // namespace synthyboy::filters
