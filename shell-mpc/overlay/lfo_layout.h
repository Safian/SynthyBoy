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
    ui::Rect instance, shape, retrig, style, sync, rateKnob, modeCells, rise, smoothTime, stereo, display;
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
    if (random)
    {
        c.style = { x, y, cw, pr::kCompactRowH };
        c.sync = { c.retrig.x, dialY + 20, cw, pr::kCompactRowH };
        c.stereo = { c.retrig.x, c.sync.bottom() + pr::kControlGap, cw, pr::kCompactRowH };
    }
    else
    {
        c.shape = { x, y, cw, pr::kCompactRowH };
        const int step = (w - pr::kDialW) / 3;
        c.modeCells = { x + step, dialY + (pr::kDialH - 108) / 2, pr::kDialW, 108 };
        c.rise = { x + 2 * step, dialY, pr::kDialW, pr::kDialH };
        c.smoothTime = { x + 3 * step, dialY, pr::kDialW, pr::kDialH };
    }
    return c;
}

/** The page of an LFO tab. */
struct Full
{
    static constexpr int kBandH = 290, kBandRandomH = 196, kMaxBlocks = 3;
    ui::Rect tab, targets, view, namedPicker, display;   // `view`: the EDIT end of the PLAY | EDIT toggle (the header row of an LFO page)
    ui::Rect blocks[kMaxBlocks];
    ui::Rect rate, rise, smoothTime, smoothArea, syncMode, mode, modeList, phase, delay, host, direction, swing, stereo, mono, stereoToggle, keyTranspose, keyTune;
};
inline Full full (const ui::Rect& tab, bool random, bool keyActive) noexcept
{
    Full f;
    f.tab = tab;
    const int W = tab.w, m = 8;
    const int bandH = random ? Full::kBandRandomH : Full::kBandH;   // kBandH: the LFO page has no band, only the RND page uses it
    const int bandY = tab.bottom() - m - bandH;
    constexpr int kPageCanvasW = 956, kPageCanvasH = 364, kPageCanvasY = 80;
    int midY;
    // Match the native Header recipe (title, waveform/style, then TARGETS).
    // Only the real control rectangles are passed through to the host.
    constexpr int titleW = 79, headerH = 40, targetsW = 84;
    const int topY = tab.y + m;
    midY = topY + 56 + m;
    f.targets = { tab.right() - m - targetsW, topY, targetsW, headerH };
    const int pickerX = tab.x + 2 * m + titleW;
    constexpr int viewW = 84;
    f.view = random ? ui::Rect {} : ui::Rect { f.targets.x - m - viewW, topY, viewW, headerH };
    f.namedPicker = { pickerX, topY, std::max (0, (random ? f.targets.x : f.view.x) - m - pickerX), headerH };
    f.display = random ? ui::Rect { tab.x + m, midY, W - 2 * m, std::max (0, bandY - m - midY) } : ui::Rect { tab.x + m, tab.y + kPageCanvasY, kPageCanvasW, kPageCanvasH };
    // the blocks of the bottom band
    const int n = 1;   // only the RND page has a bottom band (one block); the LFO page is the grid below
    static const int wt[1] = { 1 };
    int sum = 0;
    for (int i = 0; i < n; ++i)
        sum += wt[i];
    const int totalW = W - 2 * m - (n - 1) * m;
    int x = tab.x + m, used = 0;
    for (int i = 0; i < n; ++i)
    {
        used += wt[i];
        const int right = tab.x + m + totalW * used / sum + i * m;
        f.blocks[i] = { x, bandY, right - x, bandH };
        x = right + m;
    }
    const int pad = 6, titleH = 22, th = kLedRowH;
    auto inner = [&] (int i) { return ui::Rect { f.blocks[i].x + pad, f.blocks[i].y + titleH + ui::kQLane, f.blocks[i].w - 2 * pad, f.blocks[i].h - titleH - ui::kQLane - pad }; };
    auto stack2 = [&] (const ui::Rect& cell, ui::Rect& a, ui::Rect& b)   // two fields one above the other, as tall as the block lets them be (at most 96)
    {
        const int h = std::min (96, (cell.h - ui::kQLane) / 2);
        a = { cell.x, cell.y, cell.w, h };
        b = { cell.x, cell.y + h + ui::kQLane, cell.w, h };
    };
    if (! random)
    {
        // The page: the curve on the left (the rectangle of the shape editor's canvas), a column on the right with TIMING and MOTION, a bottom row of seven vertical cells.
        // The skin cells of `lfoNativeFullEditor` stand on these rectangles (tab coordinates + tab.y).
        const int y0 = tab.y;
        constexpr int rowY = 454, colX = 972;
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
        f.syncMode = { colX, y0 + 100, 96, 144 };
        f.mode = { colX + 136, y0 + 100, 164, 174 };
        f.host = { colX, y0 + 278, 196, 56 };
        f.keyTranspose = { colX, y0 + 278, 148, 56 };
        f.keyTune = { colX + 152, y0 + 278, 148, 56 };
        f.direction = { colX, y0 + 368, 120, 84 };
        f.mono = { colX + 136, y0 + 382, 96, 56 };
    }
    else
    {
        const ui::Rect in = inner (0);
        const int rw = std::min (220, in.w * 28 / 100), lh = 2 * th - 8;
        f.rate = { in.x, in.y, rw, in.h };
        if (keyActive)
            stack2 ({ in.x, in.y, rw, in.h }, f.keyTranspose, f.keyTune);
        const int x0 = in.x + rw + kGap, rest = in.right() - x0 - 2 * kGap;
        const int syncW = std::max (3 * 84, rest * 40 / 100), stereoW = std::max (112, rest * 18 / 100);
        // The three RND timing rows fill the band beside the RATE or DIVISION column.
        f.syncMode = { x0, bandY + 10, syncW, 3 * th + 2 * kMargin };
        f.stereoToggle = { x0 + syncW + kGap, in.y, stereoW, lh };
        f.modeList = { x0 + syncW + stereoW + 2 * kGap, in.y, in.right() - (x0 + syncW + stereoW + 2 * kGap), lh };
    }
    return f;
}

/** The list menu of the editor (the shapes, the actions) and of the targets (the destination): a header bar over at most eight rows, the same rows the host menu cells of nativeui::lfodetail take. */
struct Menu
{
    static constexpr int kRowH = 56, kPad = 4, kZoneW = 44, kBarW = 10, kBoxX = 340, kBoxW = 600, kMaxRows = 9;
    const char* header = nullptr;
    bool headerBack = false;
    std::vector<const char*> items;
    int first = 0;
    bool reserveZone = true;
    ui::Rect parent;   // the dimmed ground (the tab)

    int count() const noexcept { return static_cast<int> (items.size()); }
    int headerH() const noexcept { return header != nullptr ? kRowH : 0; }
    int contentHeight() const noexcept { return headerH() + std::max (1, count()) * kRowH + 2 * kPad; }
    /** THE rectangle of the box: the room of nine rows, as tall as its rows need, inside the dimmed tab. */
    ui::Rect box() const noexcept
    {
        ui::Rect r { kBoxX, parent.y + 20, kBoxW, kMaxRows * kRowH + 2 * kPad };
        r.h = std::max (kRowH + 2 * kPad + headerH(), std::min (r.h, contentHeight()));
        r.w = std::min (r.w, 1280);
        r.h = std::min (r.h, 800);
        r.x = std::clamp (r.x, 0, 1280 - r.w);
        r.y = std::clamp (r.y, 0, 800 - r.h);
        if (parent.w >= r.w && parent.h >= r.h)
        {
            r.x = std::clamp (r.x, parent.x, parent.right() - r.w);
            r.y = std::clamp (r.y, parent.y, parent.bottom() - r.h);
        }
        return r;
    }
    ui::Rect headerRect() const noexcept { const ui::Rect b = box(); return { b.x + kPad, b.y + kPad, b.w - 2 * kPad, headerH() }; }
    int visibleRows() const noexcept { return std::max (1, (box().h - 2 * kPad - headerH()) / kRowH); }
    int firstRow() const noexcept { return std::clamp (first, 0, std::max (0, count() - visibleRows())); }
    bool scrolls() const noexcept { return count() > visibleRows(); }
    ui::Rect rowRect (int row) const noexcept
    {
        const ui::Rect b = box();
        return { b.x + kPad, b.y + kPad + headerH() + (row - firstRow()) * kRowH, b.w - 2 * kPad - (scrolls() || reserveZone ? kZoneW : 0), kRowH };
    }
    ui::Rect zoneRect() const noexcept { const ui::Rect b = box(); return { b.right() - kPad - kZoneW, b.y + kPad + headerH(), kZoneW, b.h - 2 * kPad - headerH() }; }
    ui::Rect thumbRect() const noexcept
    {
        const ui::Rect b = box();
        const int n = std::max (1, count()), trackH = b.h - 2 * kPad - headerH(), thumbH = std::max (28, trackH * visibleRows() / n);
        const int thumbY = (trackH - thumbH) * firstRow() / std::max (1, n - visibleRows());
        return { b.right() - kPad - kZoneW / 2 - kBarW / 2, b.y + kPad + headerH() + thumbY, kBarW, thumbH };
    }
    /** The rows of the window that are native cells (at most `cap`). */
    int nativeRows (int cap) const noexcept { return std::clamp (count() - firstRow(), 0, std::min (visibleRows(), cap)); }
    void scroll (int rows) noexcept { first = std::clamp (firstRow() + rows, 0, std::max (0, count() - visibleRows())); }
    /** A drag in the scroll zone: the thumb follows the finger. */
    void dragThumb (int y) noexcept
    {
        const ui::Rect b = box();
        const int trackH = b.h - 2 * kPad - headerH(), thumbH = thumbRect().h, room = std::max (1, trackH - thumbH), rows = std::max (0, count() - visibleRows());
        const int ty = std::clamp (y - thumbH / 2 - (b.y + kPad + headerH()), 0, room);
        first = std::clamp ((ty * rows + room / 2) / room, 0, rows);
    }
};

}}} // namespace synthyboy_mpc::overlay::lfolayout
