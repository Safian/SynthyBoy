// SynthyBoy - MPC shell: the 32 placeholder parameters "Spectrum 1" .. "Spectrum 32". The spectrum display was removed (owner, 2026-11-28): nothing analyses the output and
// nothing shows these parameters; they keep their place in the parameter list (after the four LFO cursors) so that every later parameter keeps its index (the skin binds
// "Parameter N" by index). They always read 0, are not automatable, are not in the state and ignore writes.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy_mpc
{

constexpr int kSpectrumBands = 32;
constexpr int kSpectrumCount = kSpectrumBands;
constexpr int kSpectrumSteps = 64;

} // namespace synthyboy_mpc
