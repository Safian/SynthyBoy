// SynthyBoy - MPC UI: debounced, theme-tokenized overlay loading indicator (`OverlayLoader`).
// Shows a clean, non-flickering loading pill only when background work (wavetable build,
// content decode, heavy preset load) exceeds kShowDelayMs.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>

#include "core.h"
#include "theme.h"

namespace synthyboy_mpc { namespace ui {

class OverlayLoader
{
public:
    static constexpr double kShowDelayMs = 120.0;      // never flashes on quick <120 ms loads
    static constexpr double kCycleMs = 900.0;          // smooth sweep cycle
    static constexpr double kMinVisibleMs = 0.5 * kCycleMs;   // once shown it stays for half a sweep: a load that ends right after the delay does not flash it
    static constexpr int kAnimSteps = 12;              // quantized steps to avoid excess GPU submits

    /** Update loading state at timestamp `nowMs`. Returns true if visual output changed. */
    bool update (bool loading, double nowMs) noexcept
    {
        if (! loading && ! (visible_ && nowMs >= startedMs_ && nowMs - startedMs_ < kShowDelayMs + kMinVisibleMs))
        {
            const bool wasVisible = visible_;
            loading_ = false;
            startedMs_ = -1.0;
            visible_ = false;
            step_ = 0;
            return wasVisible;
        }
        if (! loading_)
        {
            loading_ = true;
            startedMs_ = nowMs;
            visible_ = false;
            step_ = 0;
            return false;
        }
        const double elapsed = nowMs - startedMs_;
        if (elapsed < kShowDelayMs)
            return false;
        const bool wasVisible = visible_;
        visible_ = true;
        const double phase = std::fmod (std::max (0.0, elapsed - kShowDelayMs), kCycleMs) / kCycleMs;
        const int nextStep = static_cast<int> (phase * static_cast<double> (kAnimSteps)) % kAnimSteps;
        const bool stepChanged = nextStep != step_;
        step_ = nextStep;
        return ! wasVisible || stepChanged;
    }

    bool active() const noexcept { return loading_; }
    bool visible() const noexcept { return visible_; }
    int animStep() const noexcept { return step_; }

    /** Draw a compact, theme-compliant loading pill centred at the top of the tab strip.
        Draws nothing when hidden or within the debounce window. Not a cached cell: it is the last thing of a picture, and a cell behind the live ops of a page
        would make a layer more than the helper caches (gpu/cell_plan.h), so the whole picture would be drawn again for every step. */
    void draw (gpu::SceneBuilder& sb, int canvasW, int tabY) const
    {
        if (! visible_)
            return;
        const theme::Look& T = theme::L();
        const int w = 136;
        const int h = 26;
        const int x = (canvasW - w) / 2;
        const int y = tabY + 6;
        const Rect r { x, y, w, h };

        Pen pen (sb, true);
        pen.plain();
        const float radius = static_cast<float> (h) * 0.5f;
        pen.rrect (r, radius, pen.c (T.panel0, 235));
        pen.rrect (r, radius, pen.c (T.flow[0], 220), T.frame);

        // Animated sweep bar along the bottom inside the pill
        const int barPad = 14;
        const int trackW = r.w - barPad * 2;
        const int segW = std::max (12, trackW / 3);
        const int segX = r.x + barPad + ((trackW - segW) * step_) / (kAnimSteps - 1);
        const Rect barRect { segX, r.bottom() - 5, segW, 3 };
        pen.rrect (barRect, 1.5f, pen.c (T.flow[0], 255));

        const Rect textRect { r.x + 8, r.y + 1, r.w - 16, r.h - 6 };
        pen.textCentered (textRect, "LOADING", T.fSmall, pen.c (T.text, 255), T.fMin, T.faceSmall);
    }

private:
    bool loading_ = false;
    bool visible_ = false;
    double startedMs_ = -1.0;
    int step_ = 0;
};

}} // namespace synthyboy_mpc::ui
