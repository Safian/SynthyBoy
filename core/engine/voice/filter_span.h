// SynthyBoy - engine: the span of the cutoff knobs.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy::synth
{
/** The semitones the cutoff knob spans. */
inline constexpr float kClassicFilterCutoffSpan = 136.8f;   // 11.4 octaves from 8.1758 Hz (filters::kStageCutoffMinHz)
/** The same of the effects filter. */
inline constexpr float kFxFilterCutoffSpan = 135.0f;
} // namespace synthyboy::synth
