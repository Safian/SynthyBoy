// SynthyBoy - the places of the native cells and of the drawn window of the Master and Tuning pages (tab coordinates, 1280 x 628; components/native/tabs/tabs.py builds the Master and Tuning tabs from the numbers of this file).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "core.h"
namespace synthyboy_mpc::ui::masterlayout {
// ---- Master: the window the overlay draws and, around it, the native cells
constexpr Rect kWindow { 8, 60, 956, 338 };
constexpr Rect kLevels { 56, 90, 790, 70 };
constexpr Rect kVoices { 28, 246, 584, 122 };
constexpr Rect kGlideCurve { 660, 246, 280, 122 };
constexpr Rect kOutputClip { 854, 97, 100, 56 };
constexpr Rect kQualityNoSmoothing { 750, 0, 180, 56 };
constexpr Rect kQualityOversample4x { 938, 0, 186, 56 };
constexpr Rect kOutputLimiter { 1132, 0, 140, 56 };
constexpr Rect kVoiceStealPriority { 976, 100, 134, 144 };
constexpr Rect kVoiceSameNote { 1132, 100, 140, 84 };
constexpr Rect kVoiceOverride { 1132, 219, 140, 54 };
constexpr Rect kPolyphony { 976, 295, 140, 56 };
constexpr Rect kVelocityTrack { 1132, 295, 140, 56 };
constexpr Rect kShellPadPressure { 975, 353, 142, 56 };
constexpr Rect kShellPadPressureAmount { 1132, 353, 140, 56 };
constexpr Rect kVolume { 8, 443, 104, 168 };
constexpr Rect kStereoRouting { 114, 443, 104, 168 };
constexpr Rect kStereoSpread { 220, 443, 130, 168 };
constexpr Rect kTune { 374, 443, 104, 168 };
constexpr Rect kTranspose { 482, 443, 130, 168 };
constexpr Rect kBendRange { 636, 474, 140, 56 };
constexpr Rect kBendDownRange { 636, 530, 140, 56 };
constexpr Rect kPortamentoTime { 800, 443, 104, 168 };
constexpr Rect kPortamentoSlope { 908, 443, 104, 168 };
constexpr Rect kPortamentoAlways { 1016, 474, 92, 56 };
constexpr Rect kPortamentoScaled { 1016, 530, 92, 56 };
constexpr Rect kLegato { 1142, 474, 120, 56 };
constexpr Rect kPhaseLegato { 1142, 530, 120, 56 };
// the captioned groups: the rectangle is the group; its caption and line start at the left edge, the line ends at the right edge (page grid 8 .. 1272, side columns 976 and 1132)
constexpr Rect kKeepGroup { 976, 64, 140, 180 };
constexpr Rect kSameGroup { 1132, 64, 140, 120 };
constexpr Rect kLimitGroup { 1132, 183, 140, 90 };
constexpr Rect kOutputGroup { 8, 408, 342, 212 };
constexpr Rect kPitchGroup { 374, 408, 238, 212 };
constexpr Rect kBendGroup { 636, 408, 140, 212 };
constexpr Rect kGlideGroup { 800, 408, 308, 212 };
constexpr Rect kLegatoGroup { 1132, 408, 140, 212 };
// ---- Tuning: the header, the window with the piano (native) and the cents of the tuning (drawn, ui/tuning_display.h), the side columns, the bottom groups
constexpr Rect kScaleInputStatus { 390, 8, 360, 40 };
constexpr Rect kScaleInput { 760, 8, 204, 40 };
constexpr Rect kScaleType { 976, 0, 296, 48 };
constexpr Rect kTuningWindow { 8, 60, 956, 338 };
constexpr Rect kScaleKey { 24, 76, 918, 206 };
constexpr Rect kTuningCents { 24, 292, 924, 100 };
constexpr Rect kTuningScale { 976, 100, 146, 114 };
constexpr Rect kScaleMode { 976, 280, 140, 54 };
constexpr Rect kTuningA4 { 26, 443, 104, 168 };
constexpr Rect kMpeOn { 172, 502, 128, 56 };
constexpr Rect kMpeBendRange { 292, 443, 104, 168 };
constexpr Rect kMpeXyzMacro { 428, 465, 300, 114 };
constexpr Rect kMpeYModwheel { 757, 502, 164, 56 };
constexpr Rect kMpeBendToX { 930, 502, 164, 56 };
constexpr Rect kMpeYBipolar { 1103, 502, 164, 56 };
constexpr Rect kScaleGroup { 976, 64, 296, 160 };
constexpr Rect kOtherGroup { 976, 244, 296, 100 };
constexpr Rect kA4Group { 8, 408, 140, 212 };
constexpr Rect kMpeGroup { 172, 408, 232, 212 };
constexpr Rect kMacrosGroup { 428, 408, 300, 212 };
constexpr Rect kAxesGroup { 752, 408, 520, 212 };
// ---- the Q banks
constexpr int kBlocks = 7;
/** The areas of the Q banks in reading order: OUTPUT, PITCH with BEND, POLY with VEL, GLIDE; on Tuning the scale (header list, piano, side columns), A4 with MPE and macros, the MPE axes. */
constexpr Rect kBlock[kBlocks] { kOutputGroup, Rect { 374, 408, 402, 212 }, Rect { 970, 291, 306, 64 }, kGlideGroup, Rect { 8, 60, 1264, 338 }, Rect { 8, 408, 720, 212 }, kAxesGroup };
constexpr bool kBlockOnTuning[kBlocks] { false, false, false, false, true, true, true };
}
