// SynthyBoy - the curve knobs of the envelopes.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>

namespace synthyboy::synth
{
/** The bend b of a segment expm1 (b x) / expm1 (b) for a curve knob k from 0 to 1. One law for the envelopes, the portamento and the points of LFO and modulation curves: in its middle the
    segment is at 4 (1 - k)^3 for k above a half, and mirrored below. The middle stops at 1e-12, which is a bend of 55.26 (m-1269). */
inline constexpr float kMaxSegmentBend = 55.262f;
inline float segmentBendOfKnob (float k) noexcept
{
    const float d = 1.0f - std::fmin (std::fmax (std::fabs (k - 0.5f) + 0.5f, 0.5f), 1.0f);
    const float middle = std::fmax (4.0f * d * d * d, 1.0e-12f);
    const float bend = 2.0f * std::log ((1.0f - middle) / middle);
    return k >= 0.5f ? bend : -bend;
}
/** The knob that gives a bend: the inverse of segmentBendOfKnob. */
inline float knobOfSegmentBend (float bend) noexcept
{
    const float d = std::cbrt (0.25f / (1.0f + std::exp (0.5f * std::fmin (std::fabs (bend), kMaxSegmentBend))));
    return bend >= 0.0f ? 1.0f - d : d;
}

/** The bend of a decay or release stage (Settings::decayCurve, releaseCurve) at the curve knob, 0 .. 100: 50 is a straight line, above it the level falls fast first. The attack takes the
    same value with the other sign. */
inline float envCurveOfKnob (float knob) noexcept { return -segmentBendOfKnob (0.01f * knob); }
/** The knob that gives a bend: the inverse of envCurveOfKnob. */
inline float envKnobOfCurve (float curve) noexcept { return 100.0f * knobOfSegmentBend (-curve); }
} // namespace synthyboy::synth
