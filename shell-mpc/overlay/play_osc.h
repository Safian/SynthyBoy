// SynthyBoy - MPC overlay: the five oscillator instances of the Play page's "Play Osc" selector, in the order of the selector: 1 A, 2 B, 3 C, 4 D, 5 Noise.
// Shared by the plugin's parameter code (shell-mpc/play_params.h) and the overlay's views.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "synthyboy/content_decode.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace playosc {

constexpr int kInstances = 5;
constexpr int kA = 1, kB = 2, kC = 3, kD = 4, kNoise = 5;
/** The number N of the engine's "oscN.*" parameters of a selector instance (1 ..): 1 .. 4 for A, B, C, D; 0 for Noise and for a value outside 1 .. 5. */
constexpr int oscNumber (int instance) noexcept { return instance >= kA && instance <= kD ? instance : 0; }

/** Match the voice's generator fallback when Sample has no usable file. */
template<class Instance>
bool noiseUsesSample (const Instance& inst)
{
    static const int type = synthyboy::findParamIndex (synthyboy::hashKey ("noise.type"));
    if (type < 0 || inst.param (type) < 0.5f)
        return false;
    const auto prepared = inst.oscContent().prepared;
    return prepared && synthyboy::contentSlotUsable (*prepared, synthyboy::ContentSlotKind::sample, kNoise - 1);
}

}} // namespace synthyboy_mpc::playosc
