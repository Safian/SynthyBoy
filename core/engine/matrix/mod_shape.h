// SynthyBoy - engine: the two laws of a modulation slot that the slot page draws as well: the exponent of the CURVE knobs and the step of the RISE / FALL slew.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace synthyboy
{
namespace synth
{
/** The share of the way to the new value that the slew of a RISE / FALL time `ms` (more than 0; the time to -20 dB of the step) takes in `dt` seconds. */
inline float modSlewAlpha (float dt, float ms) noexcept
{
    return 1.0f - std::exp (-dt * 2.302585f / (ms * 0.001f));
}

// Exponents fitted to the source modulation knob at its integer-percent steps.
// Both input curves use this transfer. Compile it once whenever the slot changes.
inline float classicMatrixExponent (float knob) noexcept
{
    static constexpr float exponents[] = {
        -53.530f, -30.363f, -23.822f, -22.107f, -20.776f, -19.688f, -17.970f, -17.267f, -16.637f, -15.547f,
        -15.068f, -14.625f, -14.212f, -13.463f, -13.120f, -12.796f, -12.489f, -11.917f, -11.650f, -11.394f,
        -10.913f, -10.686f, -10.467f, -10.256f, -9.854f, -9.662f, -9.476f, -9.120f, -8.950f, -8.783f,
        -8.621f, -8.310f, -8.159f, -8.012f, -7.728f, -7.590f, -7.455f, -7.323f, -7.066f, -6.941f,
        -6.819f, -6.698f, -6.464f, -6.349f, -6.236f, -6.016f, -5.908f, -5.802f, -5.697f, -5.492f,
        -5.391f, -5.291f, -5.096f, -5.000f, -4.905f, -4.811f, -4.626f, -4.535f, -4.445f, -4.266f,
        -4.178f, -4.091f, -4.005f, -3.833f, -3.749f, -3.664f, -3.581f, -3.415f, -3.333f, -3.251f,
        -3.088f, -3.008f, -2.927f, -2.847f, -2.687f, -2.608f, -2.528f, -2.370f, -2.291f, -2.211f,
        -2.132f, -1.974f, -1.895f, -1.815f, -1.656f, -1.576f, -1.496f, -1.415f, -1.253f, -1.171f,
        -1.089f, -1.006f, -0.839f, -0.754f, -0.669f, -0.496f, -0.408f, -0.318f, -0.228f, -0.044f,
        0.000f, 0.143f, 0.325f, 0.414f, 0.502f, 0.589f, 0.761f, 0.845f, 0.929f, 1.096f,
        1.178f, 1.260f, 1.341f, 1.503f, 1.583f, 1.663f, 1.743f, 1.902f, 1.981f, 2.061f,
        2.219f, 2.298f, 2.378f, 2.457f, 2.616f, 2.696f, 2.776f, 2.936f, 3.017f, 3.098f,
        3.179f, 3.343f, 3.425f, 3.508f, 3.676f, 3.760f, 3.845f, 3.930f, 4.104f, 4.191f,
        4.279f, 4.368f, 4.549f, 4.640f, 4.733f, 4.921f, 5.016f, 5.112f, 5.210f, 5.409f,
        5.510f, 5.612f, 5.822f, 5.928f, 6.037f, 6.147f, 6.372f, 6.487f, 6.604f, 6.845f,
        6.968f, 7.094f, 7.222f, 7.485f, 7.621f, 7.760f, 7.901f, 8.194f, 8.346f, 8.501f,
        8.824f, 8.992f, 9.164f, 9.341f, 9.711f, 9.904f, 10.104f, 10.524f, 10.745f, 10.974f,
        11.212f, 11.719f, 11.989f, 12.271f, 12.878f, 13.206f, 13.552f, 13.920f, 14.729f, 15.178f,
        15.663f, 16.190f, 17.406f, 18.119f, 18.928f, 20.966f, 22.317f, 24.058f, 26.512f, 55.687f,
        55.687f,
    };
    if (!std::isfinite (knob)) return 0.0f;
    const int percent = static_cast<int> (std::round (std::clamp (knob, -10.0f, 10.0f) * 10.0f));
    return exponents[percent + 100];
}
}
}
