// SynthyBoy - standalone ENV editor handles.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy_mpc::nativeui::env
{
enum Field
{
    Attack, Decay, Sustain, Release, AttackCurve, DecayCurve, ReleaseCurve, Delay, Hold,
    Beats, Retrig, TagCount, Targets, Fit,
    Start, End, kFields   // the levels the attack starts from and the release runs to
};
/** A field that stands for one engine parameter. */
constexpr bool isValue (int field) noexcept { return (field >= Attack && field < TagCount) || field == Start || field == End; }
constexpr int kInstances = 6;
constexpr const char* kNames[kFields] {
    "Env Native Attack", "Env Native Decay", "Env Native Sustain", "Env Native Release",
    "Env Native Attack Curve", "Env Native Decay Curve", "Env Native Release Curve", "Env Native Delay", "Env Native Hold",
    "Env Native Beats", "Env Native Retrig", "Env Native Tag Count", "Env Native Targets", "Env Native Fit",
    "Env Native Start", "Env Native End"
};
}
