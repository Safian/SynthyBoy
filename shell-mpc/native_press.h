// SynthyBoy - MPC momentary button input.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy_mpc::press
{
// m-688: Live III can send two presses without a release. Use the Open MPC per-button guard.
inline constexpr double kDebounceMs = 250.0;
}
