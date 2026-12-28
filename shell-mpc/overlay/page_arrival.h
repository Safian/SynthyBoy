// SynthyBoy - MPC overlay: the times of the last page arrivals for the status file: the press on the function key bar, the host's first change of a framebuffer that is not on screen, the page found, the first
// scene handed over, the first picture on the plane. Overlay thread only.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <ostream>

namespace synthyboy_mpc { namespace overlay {

class PageArrivals
{
public:
    struct Entry
    {
        int from = -1, to = -1, hiddenView = -1, updates = 0;
        double pressMs = -1.0, hiddenMs = -1.0, foundMs = -1.0, sceneMs = -1.0, shownMs = -1.0;   // the caller's clock; -1: did not happen
        double updateMs = 0.0, describeMs = 0.0, renderMs = 0.0, setPlaneMs = 0.0;               // updateMs: the sum of the updates before the first scene
        uint32_t seq = 0;
    };

    void press (double nowMs) noexcept
    {
        pressMs_ = nowMs;
        hiddenMs_ = -1.0;
        hiddenView_ = -1;
    }
    /** The press brought no page: a later arrival has another cause. */
    void pressExpired() noexcept { pressMs_ = hiddenMs_ = -1.0; }
    /** A framebuffer that is not on screen changed its page after the press (`view`: -1 no page of ours). The first change counts. */
    void hiddenChanged (int view, double nowMs) noexcept
    {
        if (hiddenMs_ < 0.0)
        {
            hiddenMs_ = nowMs;
            hiddenView_ = view;
        }
    }
    void found (int from, int to, double nowMs) noexcept
    {
        Entry e;
        e.from = from;
        e.to = to;
        e.pressMs = pressMs_;
        e.hiddenMs = hiddenMs_;
        e.hiddenView = hiddenView_;
        e.foundMs = nowMs;
        pressMs_ = hiddenMs_ = -1.0;
        ring_[count_++ % kKept] = e;
        open_ = true;
    }
    void updated (double ms) noexcept
    {
        if (! open_ || last().seq != 0)
            return;
        last().updateMs += ms;
        ++last().updates;
    }
    void scene (uint32_t seq, double describeMs, double nowMs) noexcept
    {
        if (! open_ || last().seq != 0)
            return;
        last().seq = seq;
        last().describeMs = describeMs;
        last().sceneMs = nowMs;
    }
    /** The scene to wait for (0: none). */
    uint32_t awaited() const noexcept { return open_ ? ring_[(count_ - 1) % kKept].seq : 0; }
    void shown (double renderMs, double setPlaneMs, double nowMs) noexcept
    {
        last().renderMs = renderMs;
        last().setPlaneMs = setPlaneMs;
        last().shownMs = nowMs;
        open_ = false;
    }

    template <class Name>
    void write (std::ostream& o, Name&& name) const
    {
        const unsigned long n = count_ < kKept ? count_ : kKept;
        for (unsigned long i = count_ - n; i < count_; ++i)
        {
            const Entry& e = ring_[i % kKept];
            const auto after = [&e] (double t) { return t < 0.0 ? -1.0 : t - e.foundMs; };
            char line[320];
            std::snprintf (line, sizeof line, "page_arrival: %s -> %s press=%.1f hidden=%.1f(%s) scene=%.1f shown=%.1f updates=%d update_ms=%.1f describe_ms=%.1f render_ms=%.1f setplane_ms=%.1f\n", name (e.from), name (e.to),
                           e.pressMs < 0.0 ? 0.0 : e.pressMs - e.foundMs, e.hiddenMs < 0.0 ? 0.0 : e.hiddenMs - e.foundMs, name (e.hiddenView), after (e.sceneMs), after (e.shownMs), e.updates, e.updateMs, e.describeMs,
                           e.renderMs, e.setPlaneMs);
            o << line;
        }
    }

private:
    static constexpr unsigned long kKept = 12;
    Entry& last() noexcept { return ring_[(count_ - 1) % kKept]; }
    std::array<Entry, kKept> ring_ {};
    unsigned long count_ = 0;
    bool open_ = false;
    double pressMs_ = -1.0, hiddenMs_ = -1.0;
    int hiddenView_ = -1;
};

}} // namespace synthyboy_mpc::overlay
