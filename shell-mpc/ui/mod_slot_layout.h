// SynthyBoy - the places of the native cells and of the drawn window of the page of one modulation slot (tab coordinates, 1280 x 628; components/native/tabs/tabs.py builds the cells from the numbers of this file).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "core.h"
namespace synthyboy_mpc::ui::modslotlayout {
// ---- the header
constexpr Rect kBack { 8, 3, 120, 56 };
constexpr Rect kTitle { 139, 0, 985, 56 };
constexpr Rect kDelete { 1152, 3, 120, 56 };
constexpr Rect kSource { 8, 66, 236, 56 };
constexpr Rect kTarget { 252, 66, 320, 56 };
constexpr Rect kAmount { 580, 66, 384, 56 };
// ---- the window the overlay draws into
constexpr Rect kWindow { 8, 126, 956, 272 };
constexpr Rect kShapeGraph { 60, 170, 400, 196 };
constexpr Rect kTimeGraph { 540, 170, 392, 196 };
// ---- right of the window
constexpr Rect kPolarity { 976, 100, 146, 54 };
constexpr Rect kRoute { 1132, 98, 140, 56 };
constexpr Rect kStereo { 1132, 154, 140, 56 };
constexpr Rect kAuxSource { 976, 264, 296, 56 };
constexpr Rect kAuxInvert { 976, 328, 140, 56 };
constexpr Rect kAuxCurve { 1150, 328, 104, 168 };
// ---- under the window
constexpr Rect kShapeCurve { 8, 443, 104, 168 };
constexpr Rect kDelay { 136, 443, 104, 168 };
constexpr Rect kRise { 240, 443, 104, 168 };
constexpr Rect kFall { 344, 443, 104, 168 };
// ---- the captioned groups: the caption and its line span the rectangle (page grid: 8 .. 1272, side columns 976 and 1132)
constexpr Rect kPolarityGroup { 976, 64, 146, 34 };
constexpr Rect kRouteGroup { 1132, 64, 140, 34 };
constexpr Rect kScaledGroup { 976, 226, 296, 34 };
constexpr Rect kShapeGroup { 8, 408, 104, 34 };
constexpr Rect kTimeGroup { 136, 408, 312, 34 };
}
