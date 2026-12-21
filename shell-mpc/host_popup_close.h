// SynthyBoy - MPC: closing the host's list popup (nativeListOverlay) after a final row was applied.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace synthyboy_mpc { namespace hostpopup {

/** Width in upright UI pixels of the host's list drawer: the rows the plugin gives the popup are 426 px wide (skin component `nativeListRow_426x62`, docs/dsp-knowledge/skin-host-behaviour.md "Who draws the
    names": x 0..426), the drawer is on the left side. The host closes the popup only at a tap beside it (same page, "the popup container"; SDK ui-reference.md has no close for a plugin). */
inline constexpr int kDrawerWidth = 426;

/** The point of the closing tap in upright UI pixels, from the panel size and its rotation: the middle of the screen strip to the right of the drawer (no fixed pixel: it follows the screen the device reports). */
inline void tapPoint (int panelW, int panelH, int rotation, int& x, int& y) noexcept
{
    const bool turned = rotation == 90 || rotation == 270;   // the upright screen is panelH wide for 90 / 270 degrees (touch_decoder.h mapUiToPanel)
    const int uprightW = turned ? panelH : panelW;
    const int uprightH = turned ? panelW : panelH;
    x = (kDrawerWidth + uprightW) / 2;
    y = uprightH / 2;
}

}} // namespace synthyboy_mpc::hostpopup
