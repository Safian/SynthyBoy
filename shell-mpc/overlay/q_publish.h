// SynthyBoy - MPC overlay: how an overlay page publishes its Q slots. A page has up to four Q banks of four values. Two kinds of page state:
// - fixed (`publish`): bank n of the page is always on Q 4n-3 .. 4n, on the fixed area n of the tab (`page.q_zones` of components/sizes.json -> `qlinkBoundsData`). The host draws the frame of the active bank; the
//   Q-Link button and a touch of a cell (the `Q-Link` action) choose the bank.
// - touched (`publishTouched`): the groups are rows or cells that move (lists of routes, detail pages). Four knobs hold the touched group in every bank and the page draws its frame (Pen::qFocus); sixteen knobs hold up to
//   four groups where they are.
// This header knows no engine: the helpers for the modulation rows (modRowTargets) are in q_publish_mod.h.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstring>

#include "../q_router.h"
#include "../ui/qgroup.h"

namespace synthyboy_mpc { namespace overlay {

/** The sixteen slots of a page and what was published of them. `Inst` is any instance interface with setQGroup (const int*, int) and setQFrameOff (bool): IInstanceView of SynthyBoy, mpckit::IInstance of the kit. */
struct QSlots
{
    int target[QRouter::kCount];
    bool set = false;   // false: nothing published since the page was shown (the next publish always tells the instance)

    QSlots() noexcept { clear(); }
    void clear() noexcept { std::memset (target, 0xff, sizeof target); }   // -1 everywhere
    void forget() noexcept { set = false; }

    /** The controls of the page the engine leaves out now (nativeui::ignored): `beginIgnored`, then `ignore` for every control of the page the list names, then the publish. A control without effect is dim on the page and
        has no knob: `param` is its target (-1: it is in no bank). */
    void beginIgnored() noexcept { nIgnored_ = 0; }
    template <class Inst>
    void ignore (Inst& v, int control, bool ignored, int param = -1) noexcept
    {
        v.setIgnored (control, ignored);
        if (ignored && param >= 0 && nIgnored_ < QRouter::kCount)
            ignored_[nIgnored_++] = param;
    }
    const int* data() const noexcept { return target; }

    /** The banks of a page with fixed areas: targetsOf (bank, int* four) fills the targets of bank 0 .. nBanks - 1 (at most four). No bank: no knob does anything and no frame is shown. */
    template <class Inst, class TargetsOf>
    void publish (Inst& v, int nBanks, TargetsOf&& targetsOf)
    {
        int t[QRouter::kCount];
        QRouter::mapGroups (nBanks, 0, targetsOf, t);
        put (v, t, nBanks <= 0);
    }
    /** Fixed banks of a page that has them on no area of the tab (the rows of the matrix): no frame. */
    template <class Inst, class TargetsOf>
    void publishUnframed (Inst& v, int nBanks, TargetsOf&& targetsOf)
    {
        int t[QRouter::kCount];
        QRouter::mapGroups (nBanks, 0, targetsOf, t);
        put (v, t, true);
    }
    /** No knob does anything. */
    template <class Inst>
    void publishNone (Inst& v) { publish (v, 0, [] (int, int*) {}); }
    /** The groups of a page whose groups move: `active` is the touched one. */
    template <class Inst, class TargetsOf>
    void publishTouched (Inst& v, int nGroups, int active, TargetsOf&& targetsOf)
    {
        int t[QRouter::kCount];
        const int used = QRouter::mapGroups (nGroups, active, targetsOf, t);
        if (used > 0 && ! ui::QGroup::wideDevice())
        {
            targetsOf (active, t);
            for (int k = 1; k < QRouter::kGroups; ++k)
                std::memcpy (t + k * QRouter::kGroupSize, t, QRouter::kGroupSize * sizeof *t);
        }
        put (v, t, true);
    }

private:
    template <class Inst>
    void put (Inst& v, int* t, bool frameOff)
    {
        for (int k = 0; k < QRouter::kCount; ++k)
            if (std::find (ignored_, ignored_ + nIgnored_, t[k]) != ignored_ + nIgnored_)
                t[k] = -1;
        v.setQFrameOff (frameOff);
        if (! set || std::memcmp (t, target, sizeof target) != 0)
        {
            std::memcpy (target, t, sizeof target);
            v.setQGroup (t, QRouter::kCount);
            set = true;
        }
    }
    int ignored_[QRouter::kCount];   // the targets of the banks that have no effect now: at most one per knob
    int nIgnored_ = 0;
};

}} // namespace synthyboy_mpc::overlay
