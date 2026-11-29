// Edit this file directly.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>

#include "core.h"

namespace synthyboy_mpc::ui::macrocard
{
struct Point { int x, y; };

inline constexpr int kCardW = 152;
inline constexpr int kCardH = 238;

inline constexpr Rect kNativeKnobRect { 29, 2, 94, 92 };
inline constexpr Rect kNameHitRect { 4, 120, 144, 56 };
inline constexpr Rect kTargetRect { 4, 178, 144, 56 };

inline constexpr int kBarH = 64;
inline constexpr Rect kTitleRect { 14, 4, 260, 56 };

inline constexpr std::array<Point, 8> kCardPositions {{
    { 8, 223 },
    { 166, 223 },
    { 324, 223 },
    { 482, 223 },
    { 646, 223 },
    { 804, 223 },
    { 962, 223 },
    { 1120, 223 }
}};
} // namespace synthyboy_mpc::ui::macrocard
