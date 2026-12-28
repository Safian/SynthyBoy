// SynthyBoy - MPC plugin-drawn layer: the parts the drawings of the oscillator detail windows share: the veil of the window's ground, the marker line, the handle and its touch box.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "core.h"

namespace synthyboy_mpc { namespace ui { namespace detailparts {

constexpr int kHit = 56;
constexpr float kGripRadius = 9.0f;

/** The touch box of a handle at (x, y): 56 x 56 centred on it, moved inside the window where the handle stands near its edge. */
inline Rect hitBox (const Rect& window, int x, int y) noexcept
{
    return { std::clamp (x - kHit / 2, window.x, std::max (window.x, window.right() - kHit)), std::clamp (y - kHit / 2, window.y, std::max (window.y, window.bottom() - kHit)), kHit, kHit };
}

/** The square of the distance of the finger from a handle it is inside the touch box of; -1: outside. */
inline int hitDistance (const Rect& window, int hx, int hy, int x, int y) noexcept
{
    return hitBox (window, hx, hy).contains (x, y) ? (x - hx) * (x - hx) + (y - hy) * (y - hy) : -1;
}

/** The ground of the window (the gradient of the native frame) over `area` with the alpha `alpha`: what lies under it looks dimmed. */
inline void veil (Pen& pen, const Rect& window, const Rect& area, int alpha)
{
    if (area.empty())
        return;
    const theme::Look& T = theme::L();
    pen.paintY2 (static_cast<float> (window.y), static_cast<float> (window.bottom()), T.panel0, T.panel1, alpha);
    pen.rrect (area, 0.0f, pen.c (T.panel1, 255));   // (a plain rect takes no paint)
    pen.paintOff();
}

/** A vertical marker line from `top` to `bottom`. */
inline void marker (Pen& pen, int x, int top, int bottom, uint32_t rgb)
{
    pen.line (static_cast<float> (x), static_cast<float> (top), static_cast<float> (x), static_cast<float> (bottom), theme::L().curveHi * 1.5f, pen.c (rgb, 255));
}

/** The name of a marker next to its line (`left`: on the left of it), its top at `top`. */
inline void markerName (Pen& pen, const Rect& window, int x, int top, const char* name, bool left, uint32_t rgb)
{
    const theme::Look& T = theme::L();
    constexpr int kWidth = 80, kGap = 8, kHeight = 20;
    if (left)
        pen.textRight ({ std::max (window.x, x - kGap - kWidth), top, std::min (kWidth, std::max (0, x - kGap - window.x)), kHeight }, name, T.fLabel, pen.c (rgb, 255), T.fMin, T.faceLabel);
    else
        pen.textLeft ({ x + kGap, top, std::min (kWidth, std::max (0, window.right() - x - kGap)), kHeight }, name, T.fLabel, pen.c (rgb, 255), T.fMin, T.faceLabel);
}

/** The round handle of a marker or an edge. */
inline void grip (Pen& pen, int x, int y)
{
    const theme::Look& T = theme::L();
    pen.disc (static_cast<float> (x), static_cast<float> (y), kGripRadius, pen.c (T.bg1, 255));
    pen.disc (static_cast<float> (x), static_cast<float> (y), kGripRadius - 2.0f, pen.c (T.text, 255));
}

}}} // namespace synthyboy_mpc::ui::detailparts
