// SynthyBoy - MPC overlay: inline implementation of `PopupSurface` (`nativeListOverlay`).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
// Included at the end of controller.h (a friend of Controller): not a header of its own.

#include "../host_popup_close.h"

namespace synthyboy_mpc { namespace overlay {

inline double PopupSurface::limitWait (double wait) const noexcept
{
    if (popupTapDown_)
        return std::min (wait, Controller::kMinFrameGapMs);   // a closing tap is held: the next step (the loop's shortest) releases it
    if (graceView_ >= 0)
        return std::min (wait, Controller::kTouchPollMs);
    return wait;
}

/** Screen-owned lists publish a leaf from the overlay thread. Confirm marker loss again
    before injecting: a stale page check must never direct a closing tap onto a graph. */
inline void PopupSurface::service (Controller& c, double nowMs)
{
    if (graceView_ >= 0)
        c.nextDetectMs_ = nowMs;
    if (popupView_ >= 0)
    {
        std::lock_guard g (c.mu_);
        if (const auto* v = c.screenInstanceLocked(); v && v->screenListClosePending())
            c.nextDetectMs_ = nowMs;
    }
    if (popupTapDown_)
    {
        if (c.touchIn_ != nullptr)
            c.touchIn_->injectTapUp();
        popupTapDown_ = false;
    }
}

inline void PopupSurface::closeIfDue (Controller& c, const Detection& d, int view, double nowMs)
{
    const bool haveBridgeClose = c.hostBridge_ != nullptr && c.hostBridge_->live();
    if (! d.readable || (! haveBridgeClose && c.touchIn_ == nullptr) || c.nativeParameterModal_)
        return;
    {
        std::lock_guard g (c.mu_);
        auto* v = c.screenInstanceLocked();
        if (! v)
            return;
        const bool screenClose = v->takeScreenListClose() && popupView_ >= 0 && popupSlot_ == c.screenSlot_
                                 && ! v->nativeChoiceListOpen() && ! v->nativeScreenListRequested();
        if (view >= 0 || d.partialView >= 0 || d.rightView >= 0 || (! screenClose && ! v->takeNativePopupClose()))
            return;
    }
    int tapX = 0, tapY = 0;
    hostpopup::tapPoint (c.presenter_.panelWidth(), c.presenter_.panelHeight(), c.rotation_, tapX, tapY);
    if (haveBridgeClose && c.hostBridge_->closePopup (tapX, tapY))
    {
        if (popupView_ >= 0 && popupMarkersLost_)
            returningUntilMs_ = nowMs + listcontainer::kPopupOpenGuardMs;
        ++popupCloseBridge_;
        return;
    }
    if (c.touchIn_ == nullptr)
        return;
    c.touchIn_->configure (c.presenter_.panelWidth(), c.presenter_.panelHeight(), c.rotation_);
    if (c.touchIn_->injectTapDown (tapX, tapY))
    {
        // The final row can leave the published board visible for one more update.
        // From the closing tap onward only the markers or the guard end the hold.
        if (popupView_ >= 0 && popupMarkersLost_)
            returningUntilMs_ = nowMs + listcontainer::kPopupOpenGuardMs;
        popupTapDown_ = true;
        ++popupCloseTaps_;
    }
}

/** While a list popup of the host is open the page's markers are gone and no instance is active; when it closes over a full screen page (a targets page), that page is the popup's instance's. */
inline int PopupSurface::assumedSlot (Controller& c, int view) const
{
    return c.activeSlot() >= 0 ? c.activeSlot() : (popupView_ == view ? popupSlot_ : -1);
}

inline bool PopupSurface::afterCheck (Controller& c, const Detection& d, int view, int slot, double nowMs)
{
    closeIfDue (c, d, view, nowMs);
    bool holdPopupStack = false;
    std::lock_guard g (c.mu_);
    int candView = popupView_ >= 0 ? popupView_ : (c.current_ >= 0 ? c.current_ : graceView_);
    int candSlot = popupView_ >= 0 ? popupSlot_ : (c.activeSlot() >= 0 ? c.activeSlot() : graceSlot_);
    if (view < 0)
    {
        if ((candView < 0 || candSlot < 0) && c.screenView_ >= 0 && c.screenSlot_ >= 0)
            if (const mpckit::IInstance* sv = c.screenInstanceLocked(); sv != nullptr && sv->nativeScreenListRequested())
            {
                candView = c.screenView_;
                candSlot = c.screenSlot_;
            }
        if (candView >= 0 && candSlot >= 0 && c.isUiPage (candView) && c.screenInstanceLocked())
        {
            if (mpckit::IInstance* v = c.slots_.at (candSlot); v != nullptr
                && (returningUntilMs_ > 0.0 ? candSlot == c.screenSlot_ && nowMs < returningUntilMs_
                                            : v->nativeScreenListOpen()))
            {
                if (popupView_ < 0)
                {
                    popupView_ = candView;
                    popupSlot_ = candSlot;
                    popupOpenedAtMs_ = nowMs;
                }
                endGraceLocked (c, false);
                popupMarkersLost_ = true;
                holdPopupStack = true;
            }
            else if (popupView_ < 0 && v != nullptr)
            {
                if (graceView_ < 0)
                {
                    graceView_ = candView;
                    graceSlot_ = candSlot;
                    graceUntilMs_ = nowMs + kOpenerGraceMs;
                    holdPopupStack = true;
                }
                else if (nowMs < graceUntilMs_)
                {
                    holdPopupStack = true;
                }
            }
        }
        if (! holdPopupStack && graceView_ >= 0)
            endGraceLocked (c, true);
        if (! holdPopupStack && popupView_ >= 0)
            closePopupListLocked (c);
    }
    else
    {
        if (graceView_ >= 0)
            endGraceLocked (c, graceView_ != view || graceSlot_ != slot);
        if (popupView_ >= 0)
        {
            const mpckit::IInstance* pv = c.screenInstanceLocked();
            if (popupMarkersLost_ || pv == nullptr || ! pv->nativeScreenListOpen()
                || popupView_ != view || popupSlot_ != slot
                || (nowMs - popupOpenedAtMs_ >= listcontainer::kPopupOpenGuardMs))
                closePopupListLocked (c);
        }
        if (popupView_ < 0 && slot >= 0 && c.isUiPage (view))
        {
            if (const mpckit::IInstance* v = c.slots_.at (slot); v != nullptr && v->nativeScreenListOpen())
            {
                popupView_ = view;
                popupSlot_ = slot;
                popupOpenedAtMs_ = nowMs;
                popupMarkersLost_ = false;
            }
        }
    }
    return holdPopupStack;
}

inline bool PopupSurface::keepsView (const Controller& c, int view, bool holdStack) const noexcept
{
    if (view >= 0 || ! holdStack)
        return false;
    return (popupView_ == c.current_ && popupSlot_ == c.activeSlot_)
        || (graceView_ == c.current_ && graceSlot_ == c.activeSlot_);
}

inline void PopupSurface::endGraceLocked (Controller& c, bool hideView)
{
    if (graceView_ < 0)
        return;
    if (hideView && graceView_ != c.current_)
    {
        if (graceSlot_ >= 0 && c.viewSlot_[graceView_] == graceSlot_ && c.slots_.at (graceSlot_) != nullptr
            && c.viewGeneration_[graceView_] == c.slots_.generation (graceSlot_))
            c.views_[static_cast<size_t> (graceView_)]->onHidden();
        c.views_[static_cast<size_t> (graceView_)]->setHostBackground (false);
        c.needFrame_ = true;
    }
    graceView_ = -1;
    graceSlot_ = -1;
    graceUntilMs_ = 0.0;
}

/** No page is on screen and a list popup of a view is open: the page keeps running (its rows are published), until the popup closes. */
inline bool PopupSurface::serviceAbsent (Controller& c, double nowMs)
{
    if (popupView_ < 0)
        return false;
    pumpPopupList (c, nowMs);
    return true;
}

inline void PopupSurface::status (std::ostream& out) const
{
    out << "\npopup_close_taps: " << popupCloseTaps_
        << "\npopup_close_bridge: " << popupCloseBridge_;
}

inline void PopupSurface::closePopupListLocked (Controller& c)
{
    if (popupView_ < 0)
        return;
    if (popupSlot_ >= 0)
    {
        if (mpckit::IInstance* v = c.screenInstanceLocked())
        {
            v->clearNativeScreenListRequested();
            if (c.viewSlot_[popupView_] == popupSlot_ && c.viewGeneration_[popupView_] == c.slots_.generation (popupSlot_))
                c.views_[static_cast<size_t> (popupView_)]->closeOwnedList (c.ui_[popupSlot_], *v);
        }
    }
    popupView_ = -1;
    popupSlot_ = -1;
    popupOpenedAtMs_ = 0.0;
    returningUntilMs_ = 0.0;
    popupMarkersLost_ = false;
    c.needFrame_ = true;
}

inline void PopupSurface::pumpPopupList (Controller& c, double nowMs)
{
    std::lock_guard g (c.mu_);
    if (popupView_ < 0 || popupSlot_ < 0)
        return;
    mpckit::IInstance* v = c.screenInstanceLocked();
    if (v == nullptr)
    {
        closePopupListLocked (c);
        return;
    }
    // An update can withdraw the board and clear the owner before the markers
    // return. Leave the final cleanup to afterCheck, even with a published board.
    if (returningUntilMs_ > 0.0)
        return;
    if (c.isUiPage (popupView_))
        c.ensureUiPage (popupSlot_, popupView_);
    IView& view = *c.views_[static_cast<size_t> (popupView_)];
    const size_t liveBytes = c.factory_.liveBytes();
    const bool haveLive = liveBytes > 0 && v->readLive (c.liveBuf_.data(), liveBytes);
    ViewInput in;
    in.instance = v;
    in.live = haveLive ? c.liveBuf_.data() : nullptr;
    const int base = c.targetBase_[popupView_];
    in.targets = haveLive ? c.factory_.viewTargets (c.liveBuf_.data(), base, c.targetCount_[popupView_]) : nullptr;
    in.nowMs = nowMs;
    in.rotation = c.rotation_;
    in.panelEdgeX = c.keyEdge_;
    in.io = v;
    in.ui = &c.ui_[popupSlot_];
    view.update (in);
    v->clearNativeScreenListRequested();
    // A page can take its opener after it published its list: the second pass publishes the rows before the list counts as closed.
    if (! v->nativeScreenListOpen() && ! v->screenListClosePending())
        view.update (in);
    if (! v->nativeScreenListOpen() && ! v->screenListClosePending())
        closePopupListLocked (c);
}

}} // namespace synthyboy_mpc::overlay
