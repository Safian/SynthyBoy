// SynthyBoy - MPC overlay: host list popup lifecycle hooks for Controller (`nativeListOverlay`).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <ostream>

#include "page_detector.h"

namespace synthyboy_mpc { namespace overlay {

class Controller;

/** Tracks host list popups (`nativeListOverlay`, `MenuOverlay`) for `Controller`: keeps a view-owned list running while the host popup obscures the page markers,
    and injects one closing tap beside the drawer after a leaf row applies (`host_popup_close.h`). Inline definitions live in `list_surface_popup.h`, included at the end of `controller.h`. */
class PopupSurface
{
public:
    /** Shortest sleep while a closing tap is held so the next step releases it. */
    inline double limitWait (double wait) const noexcept;
    /** Releases a held closing tap and schedules an immediate page check when a screen-owned list requests close. */
    inline void service (Controller& c, double nowMs);
    /** Injects one closing tap beside the drawer when the page markers are gone and a close is due. */
    inline void closeIfDue (Controller& c, const Detection& d, int view, double nowMs);
    /** Slot assumed when a full-screen page's instance picture is unreadable after a popup closes. */
    inline int assumedSlot (Controller& c, int view) const;
    /** Follows a view-owned popup across marker loss and return; returns true while the page's UI stack must stay open. */
    inline bool afterCheck (Controller& c, const Detection& d, int view, int slot, double nowMs);
    inline int stackSlot() const noexcept { return popupSlot_ >= 0 ? popupSlot_ : graceSlot_; }
    /** True when the view went off screen only because the host popup is over it (do not hide the view). */
    inline bool keepsView (const Controller& c, int view, bool holdStack) const noexcept;
    /** Pumps a view-owned popup while no page markers are on screen; returns true if the step is done. */
    inline bool serviceAbsent (Controller& c, double nowMs);
    /** Status file lines for popup close diagnostics. */
    inline void status (std::ostream& out) const;

private:
    static constexpr double kOpenerGraceMs = 150.0;   // host Show Overlay can obscure page markers a few ms before setParameter delivers the list opener

    inline void endGraceLocked (Controller& c, bool hideView);
    inline void closePopupListLocked (Controller& c);
    inline void pumpPopupList (Controller& c, double nowMs);

    int popupView_ = -1, popupSlot_ = -1;
    double popupOpenedAtMs_ = 0.0;
    double returningUntilMs_ = 0.0;
    bool popupMarkersLost_ = false;
    bool popupTapDown_ = false;          // closing tap is down (released by `service`)
    unsigned popupCloseTaps_ = 0;
    unsigned popupCloseBridge_ = 0;
    int graceView_ = -1, graceSlot_ = -1;
    double graceUntilMs_ = 0.0;
};

}} // namespace synthyboy_mpc::overlay
