// SynthyBoy - output-gain calibration of the imported voice filters.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <string_view>

namespace synthyboy::synth
{
struct ClassicFilterGainRow
{
    const char* type;
    float db[4][7];
};

// Keep the order stable because imported presets store a one-based row number.
inline constexpr ClassicFilterGainRow kClassicFilterGains[] = {
#include "classic_filter_gain.inc"
};
inline constexpr int kNumClassicFilterGains = sizeof (kClassicFilterGains) / sizeof (kClassicFilterGains[0]);

inline constexpr int classicFilterGainId (std::string_view type) noexcept
{
    for (int i = 0; i < kNumClassicFilterGains; ++i)
        if (type == kClassicFilterGains[i].type)
            return i + 1;
    return 0;
}

inline double classicFilterGainDb (int id, double cutoff, double resonance) noexcept
{
    if (id <= 0 || id > kNumClassicFilterGains)
        return 0.0;
    static constexpr double frequencies[] = { 0.35, 0.5, 0.65, 0.8 };
    static constexpr double resonances[] = { 0.0, 10.0, 20.0, 35.0, 50.0, 75.0, 100.0 };
    const auto& row = kClassicFilterGains[id - 1];
    // The below-grid calibration fades to zero as the measured band reaches the stop band.
    const double edge = std::clamp ((cutoff - 0.2) / (frequencies[0] - 0.2), 0.0, 1.0);
    const double f = std::clamp (cutoff, frequencies[0], frequencies[3]);
    const double r = std::clamp (resonance, resonances[0], resonances[6]);
    int fi = 0, ri = 0;
    while (fi < 2 && f > frequencies[fi + 1]) ++fi;
    while (ri < 5 && r > resonances[ri + 1]) ++ri;
    const double tf = (f - frequencies[fi]) / (frequencies[fi + 1] - frequencies[fi]);
    const double tr = (r - resonances[ri]) / (resonances[ri + 1] - resonances[ri]);
    const double a = row.db[fi][ri] + (row.db[fi][ri + 1] - row.db[fi][ri]) * tr;
    const double b = row.db[fi + 1][ri] + (row.db[fi + 1][ri + 1] - row.db[fi + 1][ri]) * tr;
    return (a + (b - a) * tf) * edge;
}
} // namespace synthyboy::synth
