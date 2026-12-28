// SynthyBoy - the places of the native cells and of the drawn window of the Voice page (tab coordinates, 1280 x 628; components/native/tabs/tabs.py builds the Voice tab from the numbers of this file).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "core.h"
namespace synthyboy_mpc::ui::voicelayout {
// ---- the window the overlay draws and, around it, the native cells
constexpr Rect kWindow { 8, 60, 1064, 338 };
constexpr Rect kPlot { 40, 86, 1000, 248 };   // the eight columns of the window; a value of +100 / -100 ends on its upper / lower edge, zero is its middle
constexpr Rect kPower { 206, 8, 40, 40 };
constexpr Rect kShow { 1084, 100, 188, 84 };
constexpr Rect kLength { 1084, 294, 188, 56 };
constexpr Rect kStep { 1084, 350, 188, 56 };
constexpr Rect kValue { 8, 443, 104, 168 };
constexpr Rect kRandPan { 136, 443, 104, 168 };
constexpr Rect kRandDetune { 240, 443, 104, 168 };
constexpr Rect kRandCutoff { 344, 443, 104, 168 };
constexpr Rect kRandEnv { 448, 443, 104, 168 };
constexpr Rect kScaleEnv { 576, 443, 104, 168 };
constexpr Rect kScaleLfo { 680, 443, 104, 168 };
constexpr Rect kScaleLfoMode { 804, 485, 108, 74 };
constexpr Rect kOscA { 936, 474, 112, 56 };
constexpr Rect kOscB { 1048, 474, 112, 56 };
constexpr Rect kOscC { 1160, 474, 112, 56 };
constexpr Rect kOscD { 936, 530, 112, 56 };
constexpr Rect kOscNoise { 1048, 530, 112, 56 };
// the captioned groups: the rectangle is the group; its caption and line start at the left edge, the line ends at the right edge (page grid 8 .. 1272, side column 1084)
constexpr Rect kShowGroup { 1084, 64, 188, 120 };
constexpr Rect kSequenceGroup { 1084, 260, 188, 146 };
constexpr Rect kStepGroup { 8, 408, 104, 212 };
constexpr Rect kRandomGroup { 136, 408, 416, 212 };
constexpr Rect kScaleGroup { 576, 408, 336, 212 };
constexpr Rect kTargetsGroup { 936, 408, 336, 212 };
// ---- the Q banks
constexpr int kBlocks = 4;
/** The areas of the Q banks in reading order: STEP (the window and the column beside it), RANDOM, SCALING, TARGETS. kValue stands outside the area of its bank (STEP). */
constexpr Rect kBlock[kBlocks] { Rect { 8, 60, 1264, 338 }, kRandomGroup, kScaleGroup, kTargetsGroup };
}
