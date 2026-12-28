// SynthyBoy - core: the laws of the effects for their pictures. Every number comes from the effect itself (core/engine/fx), so a picture cannot leave the sound.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy::fxpicture
{
struct Mix { float dry = 1.0f, wet = 0.0f; };

/** The MIX knob (0 .. 1) of the Distortion. */
Mix rackMix (float mix) noexcept;

/** Distortion: the wet output for the input x (1 = full scale), without the filter. `curves`: the drawn curves A and B of the X-Shaper (contentShaper). Down sample gives its level only, Overdrive its
    settled level for a signal of the height x, Sine shaper the curve before its DC filter. */
float distortion (int type, float drive, int stages, float x, const float* const* curves) noexcept;

} // namespace synthyboy::fxpicture
