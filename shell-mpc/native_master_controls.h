// SynthyBoy - the native handles of the Master page: which side is up, the gates of the controls that do not always apply, the output limiter and the CLIP light.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy_mpc::nativeui::master
{
enum View { Hidden = 0, Main, Tuning };
constexpr int kLastFrame = Tuning;

/** GlideOn: a glide can happen (SLOPE, ALWAYS and SCALED apply). PolyOn: PHASE legato applies. LimitOn: AT LIMIT applies
    (overlay/master_rules.h). All are exactly 0 or 1. */
enum OutputField { GlideOn, PolyOn, LimitOn, Limiter, Clip, kOutputFields };
}
