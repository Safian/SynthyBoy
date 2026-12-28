// SynthyBoy - the places of the native cells and of the drawn window of the ARP / SEQ page (tab coordinates; components/native/tabs/tabs.py reads the numbers of this file).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "core.h"
namespace synthyboy_mpc::ui::arplayout {
constexpr Rect kPower { 148, 8, 40, 40 };
constexpr Rect kEngine { 206, 0, 190, 56 };
constexpr Rect kMore { 418, 0, 92, 56 };
constexpr Rect kLane { 550, 0, 324, 56 };
constexpr Rect kSetup { 920, 0, 160, 56 };
constexpr Rect kHold { 1112, 0, 160, 56 };
constexpr Rect kArpWindow { 8, 60, 956, 338 };
constexpr Rect kStepWindow { 8, 60, 956, 276 };
constexpr Rect kPrevious { 976, 342, 72, 56 };
constexpr Rect kPageText { 1048, 344, 152, 30 };
constexpr Rect kStepCount { 1048, 374, 152, 20 };
constexpr Rect kNext { 1200, 342, 72, 56 };
constexpr Rect kTiming { 976, 100, 120, 114 };
constexpr Rect kStart { 976, 254, 120, 84 };
constexpr Rect kMode { 1112, 100, 160, 234 };
constexpr Rect kTabs { 652, 398, 372, 56 };
constexpr Rect kTimeBlock { 8, 408, 620, 212 };
constexpr Rect kNotesBlock { 652, 408, 620, 212 };
constexpr Rect kDialSize { 0, 443, 150, 168 };
constexpr Rect kKeyLow { 1122, 478, 150, 56 };
constexpr Rect kKeyHigh { 1122, 546, 150, 56 };
constexpr Rect kKeysCaption { 1122, 443, 150, 28 };
constexpr Rect kSeqKeyLow { 964, 512, 150, 56 };
constexpr Rect kSeqKeyHigh { 1122, 512, 150, 56 };
constexpr Rect kSeqKeysCaption { 964, 443, 308, 28 };
// SETUP takes the place of TIME and NOTES.
constexpr Rect kRetrigBlock { 8, 408, 288, 212 };
constexpr Rect kRetrig { 8, 443, 92, 56 };
constexpr Rect kBeatRetrig { 112, 443, 184, 144 };
constexpr Rect kPatternBlock { 320, 408, 308, 212 };
constexpr Rect kChord { 478, 443, 150, 56 };
constexpr Rect kFold { 478, 503, 150, 56 };
constexpr Rect kFoldKey { 478, 563, 150, 56 };
constexpr Rect kRampBlock { 652, 408, 620, 212 };
constexpr Rect kVelRamp { 652, 443, 96, 84 };
constexpr Rect kVelTime { 876, 443, 124, 168 };
constexpr Rect kVelTarget { 1100, 443, 124, 168 };
/** The five dials of the group TIME: RATE, GATE, SWING, its DIVISION, CHANCE. */
constexpr Rect kTimeDial0 { 8, 443, 124, 168 };
constexpr Rect kTimeDial1 { 132, 443, 124, 168 };
constexpr Rect kTimeDial2 { 256, 443, 124, 168 };
constexpr Rect kTimeDial3 { 380, 443, 124, 168 };
constexpr Rect kTimeDial4 { 504, 443, 124, 168 };
/** The dials: 4 .. 7 the group NOTES / STEP; 0 .. 2 and 4 .. 6 also the two halves of FEEL; 2 is WRAP in SETUP. */
constexpr int kDialPitch = 156;
constexpr Rect dial (int i) noexcept { return { (i < 4 ? 8 : 652 - 4 * kDialPitch) + i * kDialPitch, kDialSize.y, kDialSize.w, kDialSize.h }; }
/** The sixteen step columns of the window and the buttons under them. */
constexpr int kColumns = 16, kColumnX = 50, kColumnsW = 908;
constexpr float kColumnW = 56.75f;
constexpr float columnX (float i) noexcept { return static_cast<float> (kColumnX) + i * kColumnW; }
constexpr Rect stepButton (int i) noexcept { return { static_cast<int> (columnX (static_cast<float> (i)) + 2.5f), 342, 53, 56 }; }
}
