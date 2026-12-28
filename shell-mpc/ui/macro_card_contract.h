// Macros tab bounds and card-local touch targets for the native skin.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>

#include "core.h"

namespace synthyboy_mpc::ui::macrocard
{
struct Point { int x, y; };

// Generated card geometry. Run python3 -m components.native.macro_card.macro_card to refresh.
inline constexpr int kCardW = 151;
inline constexpr int kCardH = 245;
inline constexpr Rect kNativeKnobRect { 27, 0, 96, 96 };
inline constexpr Rect kNameHitRect { 0, 132, 151, 56 };
inline constexpr Rect kTargetRect { 0, 189, 151, 56 };

inline constexpr int kBarH = 64;
inline constexpr Rect kTitleRect { 14, 4, 260, 56 };

inline constexpr std::array<Point, 16> kCardPositions {{
    { 8, 60 },
    { 167, 60 },
    { 326, 60 },
    { 485, 60 },
    { 644, 60 },
    { 803, 60 },
    { 962, 60 },
    { 1121, 60 },
    { 8, 375 },
    { 167, 375 },
    { 326, 375 },
    { 485, 375 },
    { 644, 375 },
    { 803, 375 },
    { 962, 375 },
    { 1121, 375 }
}};
} // namespace synthyboy_mpc::ui::macrocard
