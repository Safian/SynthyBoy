// SynthyBoy - MPC: closing the host's list popup (nativeListOverlay) after a final row was applied.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <atomic>
#include <chrono>

/** The host keeps a list popup (nativeListOverlay) open after a row was tapped; it closes when a tap lands beside the drawer.: every LEAF row closes the popup. The place that
    applies a leaf row calls requestClose() (any thread); the overlay controller asks takeDue() every step and, when it is due and no page of ours is on screen, injects ONE tap beside the drawer into the
    touch screen's evdev node (overlay/touch_linux.h injectTapDown / injectTapUp). Header only, one atomic: no lock, nothing allocated, never blocks the display or the audio thread. */
namespace synthyboy_mpc { namespace hostpopup {

/** A request older than this is dropped silently (the popup was closed some other way, or the controller did not run): a stray tap is never injected long after the row. It is a guard, not a wait. */
inline constexpr long long kExpireMs = 2000;
/** Upright UI pixels of the tap: beside the 426 px drawer (the drawer is on the right side of the screen), at mid height (the Key 61 probe's point). */
inline constexpr int kTapX = 900;
inline constexpr int kTapY = 400;

/** Milliseconds on the steady clock. */
inline long long steadyMs() noexcept
{
    return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** The time of the pending request, -1: none. */
inline std::atomic<long long>& requestAt() noexcept
{
    static std::atomic<long long> at { -1 };
    return at;
}

/** A leaf row of a host list was applied: the popup is to be closed. Any thread. The row is applied inside the host's own call, so the host has taken its value when this is called; the controller
    closes the popup on its next step. A second call before the first is taken renews the request. */
inline void requestClose (long long nowMs) noexcept { requestAt().store (nowMs, std::memory_order_release); }
inline void requestClose() noexcept { requestClose (steadyMs()); }

/** A request waits (due or not). */
inline bool pending() noexcept { return requestAt().load (std::memory_order_acquire) >= 0; }

/** True ONCE for a pending request, from the next controller step on. A request older than kExpireMs is dropped (false). */
inline bool takeDue (long long nowMs) noexcept
{
    std::atomic<long long>& at = requestAt();
    long long r = at.load (std::memory_order_acquire);
    if (r < 0)
        return false;
    const long long age = nowMs - r;
    if (age < 0)
        return false;   // a clock that went back
    if (! at.compare_exchange_strong (r, -1, std::memory_order_acq_rel))
        return false;   // renewed meanwhile: not ours to take
    return age <= kExpireMs;
}

/** Forgets a pending request (the popup is closed already: our page is on screen). */
inline void cancel() noexcept { requestAt().store (-1, std::memory_order_release); }

}} // namespace synthyboy_mpc::hostpopup
