// SynthyBoy - core tests: shared helpers of the distortion tests.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "alias_measure.h"
#include "fx/fx_distortion.h"

namespace aliasfx
{
constexpr double kFs = 44100.0;
constexpr size_t kN = 65536;
constexpr size_t kBin = 1487;
constexpr size_t kSkip = 16384;

inline double f0()
{
    return static_cast<double> (kBin) * kFs / static_cast<double> (kN);
}

struct Lcg
{
    uint32_t state;
    explicit Lcg (uint32_t seed) : state (seed) {}
    uint32_t next() noexcept { state = state * 1664525u + 1013904223u; return state; }
    float sample() noexcept { return static_cast<float> (next()) * (2.0f / 4294967296.0f) - 1.0f; }
};

/** The coherent sine of peak 0.5: kSkip + kN samples, computed in double, stored as float. */
inline std::vector<float> sine (double peak = 0.5)
{
    std::vector<float> x (kSkip + kN);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = static_cast<float> (peak * std::sin (6.283185307179586 * static_cast<double> ((kBin * i) % kN) / static_cast<double> (kN)));
    return x;
}

/** drive and mix 0 .. 1, no filter. */
inline synthyboy::synth::Distortion::Params params (int type, float drive, float mix = 1.0f)
{
    synthyboy::synth::Distortion::Params p;
    p.type = type;
    p.drive = drive;
    p.mix = mix;
    return p;
}

/** The left channel of a run of d (both channels carry the input), the input processed in chunks of `chunk`. */
inline std::vector<float> run (synthyboy::synth::Distortion& d, const std::vector<float>& in, size_t chunk = 32)
{
    std::vector<float> l (in), r (in);
    for (size_t pos = 0; pos < l.size(); pos += chunk)
        d.process (l.data() + pos, r.data() + pos, static_cast<int> (std::min (chunk, l.size() - pos)));
    return l;
}

inline bool same (const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
}
} // namespace aliasfx
