// SynthyBoy - MPC overlay: the GEOMETRY of the LFO pages (the C++ layer has no UI elements). The controls of the compact view of the Play page and of the LFO tab are native
// cells of the host skin; the plugin only has to know the rectangles the skin puts them in (so that it leaves them open in its ground, does not swallow a touch on one and selects the Q group of the one that was
// touched) and the rectangles of its own displays. Pure functions of the sizes: no state.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <vector>

#include "../ui/core.h"
#include "../ui/play_rows.h"

namespace synthyboy_mpc { namespace overlay { namespace lfolayout {

constexpr int kGap = 4, kLedRowH = 56, kMargin = 6;

/** The compact view (the right third of the Play page): the rectangle `third`. */
struct Compact
{
    ui::Rect instance, shape, retrig, style, rateKnob, modeCells, rise, smoothTime, voices, display;   // modeCells: the switches SYNC and KEY
};
inline Compact compact (const ui::Rect& third, bool random) noexcept
{
    namespace pr = ui::playrows;
    Compact c;
    c.instance = pr::headerSelectorRect (third, false, false);
    c.display = pr::displayRect (third);
    const int x = c.display.x, w = c.display.w, y = pr::controlsLine (third);
    const int cw = (w - pr::kControlGap) / 2, dialY = y + pr::kCompactRowH + pr::kControlGap;
    c.retrig = { x + w - cw, y, cw, pr::kCompactRowH };
    c.rateKnob = { x, dialY, pr::kDialW, pr::kDialH };
    const int step = (w - pr::kDialW) / 3;
    c.modeCells = { x + step, dialY + (pr::kDialH - 112) / 2, pr::kDialW, 112 };
    if (random)
    {
        c.style = { x, y, cw, pr::kCompactRowH };
        c.voices = { c.retrig.x, dialY + (pr::kDialH - 108) / 2, cw, 108 };
    }
    else
    {
        c.shape = { x, y, cw, pr::kCompactRowH };
        c.rise = { x + 2 * step, dialY, pr::kDialW, pr::kDialH };
        c.smoothTime = { x + 3 * step, dialY, pr::kDialW, pr::kDialH };
    }
    return c;
}

/** The page of an LFO tab. */
struct Full
{
    ui::Rect tab, targets, view, namedPicker, display;   // `view`: the EDIT end of the PLAY | EDIT toggle (the header row of an LFO page)
    ui::Rect rate, rise, smoothTime, smoothArea, syncMode, mode, modeList, phase, delay, host, direction, swing, stereo, mono, voices, keyTranspose, keyTune;
};
inline Full full (const ui::Rect& tab, bool random, bool keyActive) noexcept
{
    Full f;
    f.tab = tab;
    const int m = 8;
    constexpr int kPageCanvasW = 956, kPageCanvasH = 384, kPageCanvasY = 60, kRandomCanvasH = 560;
    // Match the native Header recipe (title, waveform/style, then TARGETS).
    // Only the real control rectangles are passed through to the host.
    constexpr int titleW = 79, headerH = 40, targetsW = 84;
    const int topY = tab.y + m;
    f.targets = { tab.right() - m - targetsW, topY, targetsW, headerH };
    const int pickerX = tab.x + 2 * m + titleW;
    constexpr int viewW = 84;
    f.view = random ? ui::Rect {} : ui::Rect { f.targets.x - m - viewW, topY, viewW, headerH };
    f.namedPicker = { pickerX, topY, std::max (0, (random ? f.targets.x : f.view.x) - m - pickerX), headerH };
    f.display = { tab.x + m, tab.y + kPageCanvasY, kPageCanvasW, random ? kRandomCanvasH : kPageCanvasH };
    if (! random)
    {
        // The page: the curve on the left (the rectangle of the shape editor's canvas), a column on the right with TIMING and MOTION, a bottom row of seven vertical cells.
        // The skin cells of `lfoNativeFullEditor` stand on these rectangles (tab coordinates + tab.y).
        const int y0 = tab.y;
        constexpr int rowY = 452, colX = 976;
        auto slot = [&] (int i) {
            const int width = i < 4 ? 196 : 144;
            return ui::Rect { tab.x + (i < 4 ? 8 + i * 204 : 824 + (i - 4) * 152), y0 + rowY, width, ui::playrows::kDialH };
        };
        f.rate = slot (0);
        f.phase = slot (1);
        f.delay = slot (2);
        f.rise = slot (3);
        f.swing = slot (4);
        f.stereo = slot (5);
        const auto smooth = slot (6);
        f.smoothArea = { smooth.x + 22, smooth.y - 6, 100, 40 };
        f.smoothTime = { smooth.x, smooth.y + 36, smooth.w, smooth.h - 36 };
        f.syncMode = { colX, y0 + 100, 96, 112 };
        f.mode = { colX + 136, y0 + 100, 160, 174 };
        f.host = { colX + 136, y0 + 352, 160, 40 };
        f.keyTranspose = { colX, y0 + 276, 146, 40 };
        f.keyTune = { colX + 150, y0 + 276, 146, 40 };
        f.direction = { colX, y0 + 352, 120, 84 };
        f.mono = { colX + 136, y0 + 396, 160, 40 };
    }
    else
    {
        // The page of a random LFO: its trace over the whole height, the column on the right with TIMING, MODE and VOICES where the LFO page has TIMING, MODE and MOTION,
        // and RATE with SMOOTH on the line of the dials of the LFO page, FADE IN above SMOOTH. The skin cells of `rndNativeControls` stand on these rectangles (tab coordinates + tab.y).
        const int y0 = tab.y;
        constexpr int colX = 976, rightX = 1128, dialW = 144, dialY = 452;
        f.syncMode = { colX, y0 + 100, 96, 112 };
        f.modeList = { colX + 136, y0 + 100, 160, 54 };
        f.voices = { colX, y0 + 352, 144, 84 };
        f.rise = { rightX, y0 + 276, dialW, ui::playrows::kDialH };
        f.rate = { colX, y0 + dialY, dialW, ui::playrows::kDialH };
        f.smoothTime = { rightX, y0 + dialY, dialW, ui::playrows::kDialH };
        if (keyActive)
        {
            f.keyTranspose = { colX, y0 + 489, 146, 56 };
            f.keyTune = { colX, y0 + 551, 146, 56 };
        }
    }
    return f;
}

}}} // namespace synthyboy_mpc::overlay::lfolayout
