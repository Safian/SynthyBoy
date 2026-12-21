// SynthyBoy - MPC: host popup list container (`nativeListOverlay`, `MenuOverlay`).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "host_popup_close.h"

/** Every list of the plugin (choice lists and screen-owned lists) opens in the host's `MenuOverlay` popup (`nativeListOverlay`, opened by `Show Overlay`).
    The host keeps the popup open after a row tap, so the overlay controller injects one tap beside the drawer (`host_popup_close.h`); the session ends when
    the page markers return (or after `kPopupOpenGuardMs` if the popup never appeared). */
namespace synthyboy_mpc { namespace listcontainer {

/** Why a choice list session ended (diagnostics of the overlay status file, `kReasonNames`). */
enum CloseReason { kCloseNone, kClosePreset, kCloseScreen, kCloseMarkers, kCloseGuard, kCloseApply, kClosePlugin };
inline constexpr const char* kReasonNames[] = { "none", "preset", "screen", "markers", "guard", "apply", "plugin" };

// Allow roughly 7.5 times the largest sampled XL burst gap (m-689) for marker loss. This is a fallback, not a measured popup duration.
inline constexpr double kPopupOpenGuardMs = 1500.0;

/** Host name of "Choice List Open": the host draws this name in the title bar of the list popup (`MenuOverlay` is bound to this handle). */
inline constexpr const char* kGateName = "Select";
/** Highest integer of "Choice List Open": three steps matching its `replacementStrings` (the host closes its popup on a tap beside it only for a handle that has them). */
inline constexpr int kGateMaxInteger = 2;

/** What the display thread keeps per open choice list session (display thread only). */
struct SessionWatch
{
    double openedAtMs = 0.0;     // when the session opened (the popup open guard)
    bool popupSeen = false;      // true once the page markers went off while the session is open (the host popup is on screen)
};

/** Records that a choice list session just opened (display thread). */
inline void sessionOpened (SessionWatch& watch, bool reporting, int screen, double nowMs) noexcept
{
    watch.openedAtMs = nowMs;
    watch.popupSeen = reporting && screen < 0;
}

/** Returns `kCloseNone`, or why the open session ends by what is on screen (display thread, every poll): markers gone then back, or never gone within the guard time. */
inline int endedByScreen (SessionWatch& watch, bool reporting, int screen, double nowMs) noexcept
{
    if (! reporting)
        return kCloseNone;
    if (screen < 0)
    {
        watch.popupSeen = true;   // the host popup obscured the page markers
        return kCloseNone;
    }
    if (watch.popupSeen)
        return kCloseMarkers;     // the markers returned after the popup closed
    if (nowMs - watch.openedAtMs >= kPopupOpenGuardMs)
        return kCloseGuard;       // the popup never appeared before the guard timeout
    return kCloseNone;
}

}} // namespace synthyboy_mpc::listcontainer
