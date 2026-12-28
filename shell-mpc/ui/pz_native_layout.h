// SynthyBoy - the places of the PZ SVF editor (tab coordinates, 1280 x 628): the native header cells, the window and the plot the overlay draws in it (components/native/button/button.py builds the native page from the numbers of this file).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "core.h"
namespace synthyboy_mpc::ui::pzlayout {
constexpr Rect kBack { 8, 3, 120, 56 };
constexpr Rect kTitle { 139, 0, 325, 56 };
constexpr Rect kHint { 480, 0, 340, 56 };
constexpr Rect kReset { 854, 3, 120, 56 };
constexpr Rect kRemove { 984, 3, 150, 56 };
constexpr Rect kApply { 1152, 3, 120, 56 };
constexpr Rect kDraft { 984, 8, 288, 40 };   // the pictures of DELETE POINT and APPLY; every face is 40 high at y 8, the header line of every page; the touch cells start at y 3, below the view markers
constexpr Rect kWindow { 8, 60, 1264, 560 };
constexpr Rect kGraph { 88, 66, 88, 56 };   // the tab of graph A; the next ones follow at kGraphPitch
constexpr int kGraphPitch = 96;
constexpr Rect kKind { 496, 66, 300, 56 };   // the kind of the chosen point
constexpr Rect kPlot { 88, 134, 1165, 454 };
}
