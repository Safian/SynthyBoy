// SynthyBoy - MPC overlay: the PLAIN DATA of the oscillator pages (the C++ layer has no UI elements). The controls of the oscillator pages are native cells of the host skin; this header holds what the plugin
// still has to know about them: the state of a cell (`Cell`: its rectangle, whether it is shown / enabled, the value and the text the owner reads from the parameter), the rectangles of the native cells of the compact view, of the full
// screen (the top row, the bottom band with its titled blocks, the unison box, the warp slots), of the detail pages (the grid of a preset under the display) and the detail pages of the types (`SpecPage`: which controls apply, the Q groups).
// Pure functions of rectangles and flags: no drawing, no touch, no virtuals. The skin's native cells are placed into these rectangles.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../ui/core.h"
#include "../ui/play_rows.h"
#include "mod_model.h"
#include "osc_presets.h"

namespace synthyboy_mpc { namespace overlay { namespace oscmodel {

using ui::Rect;
using modmodel::layoutRow;
constexpr int kGap = modmodel::kGap, kQLane = ui::kQLane;

enum class Instance : uint8_t { A, B, C, D, Noise };
enum class Kind : uint8_t { Wavetable, Multisample, Granular, Sample, Spectral, Sub };   // the six types of A .. D (engine oscN.type 0, 4, 2, 1, 3, 5)

/** The number format of a number cell. */
enum class NumberFormat : uint8_t { IntSigned, Decimal2, Degrees, IntPlain };

/** The state of one native cell as the page reads it from the parameter: the rectangle the host's control stands in, whether it applies (`shown`) and takes edits (`enabled`), the value and the text. Plain data: the owner writes it
    on every update, nothing in it is the truth. */
struct Cell
{
    Rect rect;
    bool shown = true, enabled = true;
    char label[24] = {};           // the name of the cell
    char text[48] = {};            // the text it shows (a stepper's item, a knob's value, a source's file name)
    double value = 0.0;            // a knob: normalised 0 .. 1; a number: its plain value; an up / down count: the count; a toggle: 0 / 1
    double min = 0.0, max = 1.0, step = 1.0, def = 0.0;
    int index = 0, count = 0;      // a stepper / pictogram selector: the position and the number of items
    bool on = false, wrap = false, bipolar = false;
    NumberFormat format = NumberFormat::IntSigned;
};
inline void setLabel (Cell& c, const char* s) noexcept { ui::setText (c.label, sizeof c.label, s != nullptr ? s : ""); }
inline void setText (Cell& c, const char* s) noexcept { ui::setText (c.text, sizeof c.text, s != nullptr ? s : ""); }

// =============================================================================================================================================================
// the bottom band of a full screen / the grid of a detail page : blocks, cells, the composites' parts
constexpr int kBlockTitleH = 38, kBlockPad = 6, kBlockGap = 8, kMaxStepperH = 72, kOneRowH = 128, kMaxBlocks = 4, kMaxItems = 12, kPanelMargin = 4;
constexpr int kUnisonGearH = 56, kWarpAmountW = 184, kWarpStepperMaxW = 300;

struct PanelCells
{
    Rect item[kMaxItems];            // the rectangle of every item of the preset (a composite: its whole rectangle)
    Rect block[kMaxBlocks];
    Rect unisonGear, unisonCount;
    Rect warpType[2], warpAmount[2], warpPhase[2], blend;
};

/** The warp slot (amount knob, type stepper) in a rectangle: with the amount hidden the type has the room (at most 120 px tall); `tall`: the slot has a whole block to itself. */
inline void layoutWarpSlot (const Rect& rect, bool applies, bool tall, Rect& amount, Rect& type) noexcept
{
    if (! applies)
    {
        const int sw = rect.w, sh = std::min (rect.h, 120);
        amount = {};
        type = { rect.x + (rect.w - sw) / 2, rect.y + (rect.h - sh) / 2, sw, sh };
        return;
    }
    const int contentW = kWarpAmountW + kGap + kWarpStepperMaxW;
    const Rect area = rect.w > contentW ? Rect { rect.x + (rect.w - contentW) / 2, rect.y, contentW, rect.h } : rect;
    Rect r[2];
    const int fixed[2] = { kWarpAmountW, 0 }, weight[2] = { 0, 1 };
    layoutRow (area, fixed, weight, 2, kGap, r);
    const int sh = std::min (r[1].h, tall ? 120 : 64);
    amount = r[0];
    type = { r[1].x, r[1].y + (r[1].h - sh) / 2, r[1].w, sh };
}

/** The rows of block `bl` inside `in`: the first row fixed when the block says so, the rows share what is left; kQLane between the rows. */
inline void blockRows (const PanelBlock& bl, const Rect& in, int* y, int* h) noexcept
{
    const int n = std::max (1, static_cast<int> (bl.innerRows)), gap = n > 1 ? kQLane : kGap;
    const int fixed = bl.firstRowH > 0 && n > 1 ? bl.firstRowH : 0, rest = n - (fixed > 0 ? 1 : 0);
    const int free = std::max (0, in.h - gap * (n - 1) - fixed);
    int yy = in.y;
    for (int r = 0; r < n; ++r)
    {
        h[r] = r == 0 && fixed > 0 ? fixed : (rest > 0 ? free / rest : 0);
        y[r] = yy;
        yy += h[r] + gap;
    }
}
inline bool blockHasCapped (const PanelPreset& p, int b) noexcept
{
    for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
        if (p.items[i].block == b && (p.items[i].kind == PartKind::Choice || p.items[i].kind == PartKind::Menu || p.items[i].kind == PartKind::Toggle || p.items[i].kind == PartKind::Number))
            return true;
    return false;
}

/** Lays the items of a preset out in `rect` (the grid, or the titled blocks), and the parts of the unison box and of the warp pair. */
inline PanelCells layoutPanel (const PanelPreset& p, const Rect& rect, bool warpSingle, const bool* warpApplies) noexcept
{
    PanelCells c;
    if (p.numBlocks > 0)
    {
        const int nb = std::min (p.numBlocks, kMaxBlocks);
        const int cw = std::max (0, (rect.w - kBlockGap * (p.cols - 1)) / p.cols), ch = std::max (0, (rect.h - kBlockGap * (p.rows - 1)) / p.rows);
        for (int b = 0; b < nb; ++b)
        {
            const PanelBlock& bl = p.blocks[b];
            const int x0 = rect.x + bl.col * (cw + kBlockGap), y0 = rect.y + bl.row * (ch + kBlockGap);
            const int x1 = rect.x + (bl.col + bl.colSpan - 1) * (cw + kBlockGap) + cw, y1 = rect.y + (bl.row + bl.rowSpan - 1) * (ch + kBlockGap) + ch;
            c.block[b] = { x0, y0, x1 - x0, y1 - y0 };
            const Rect in { x0 + kBlockPad, y0 + kBlockTitleH, std::max (0, x1 - x0 - 2 * kBlockPad), std::max (0, y1 - y0 - kBlockTitleH - kBlockPad) };
            const int icw = std::max (0, (in.w - kGap * (bl.innerCols - 1)) / bl.innerCols);
            int ry[4], rh[4];
            blockRows (bl, in, ry, rh);
            for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
            {
                const PanelItem& it = p.items[i];
                if (it.block != b)
                    continue;
                const int r0 = std::min<int> (it.row, 3), r1 = std::min<int> (it.row + it.rowSpan - 1, 3);
                const int ix0 = in.x + it.col * (icw + kGap), ix1 = in.x + (it.col + it.colSpan - 1) * (icw + kGap) + icw;
                int iy0 = ry[r0], iy1 = ry[r1] + rh[r1];
                const bool oneRow = bl.innerRows == 1 && blockHasCapped (p, b);
                const int cap = oneRow ? kOneRowH : (it.kind == PartKind::Choice || it.kind == PartKind::Menu ? kMaxStepperH : 0);
                if (cap > 0 && iy1 - iy0 > cap)
                {
                    const int mid = (iy0 + iy1) / 2;
                    iy0 = mid - cap / 2;
                    iy1 = iy0 + cap;
                }
                c.item[i] = { ix0, iy0, ix1 - ix0, iy1 - iy0 };
            }
        }
    }
    else
    {
        const Rect in = rect.inset (kPanelMargin);
        const int cw = std::max (0, (in.w - kGap * (p.cols - 1)) / p.cols), ch = std::max (0, (in.h - kGap * (p.rows - 1)) / p.rows);
        auto colX = [&] (int col) { return in.x + col * (cw + kGap); };
        auto rowY = [&] (int r) { return in.y + r * (ch + kGap); };
        for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
        {
            const PanelItem& it = p.items[i];
            const int x0 = colX (it.col), y0 = rowY (it.row), x1 = colX (it.col + it.colSpan - 1) + cw, y1 = rowY (it.row + it.rowSpan - 1) + ch;
            c.item[i] = { x0, y0, x1 - x0, y1 - y0 };
        }
    }
    const bool stacked = p.numBlocks > 0;
    for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
    {
        const Rect r = c.item[i];
        if (p.items[i].kind == PartKind::Unison)
        {
            c.unisonGear = { r.x, r.bottom() - kUnisonGearH, r.w, kUnisonGearH };
            c.unisonCount = { r.x, r.y, r.w, std::max (0, r.h - kGap - kUnisonGearH) };
        }
        else if (p.items[i].kind == PartKind::WarpPair && stacked)
        {
            Rect first = r, second {};
            if (! warpSingle)
            {
                const int h = std::max (0, (r.h - kQLane) / 2);
                first = { r.x, r.y, r.w, h };
                second = { r.x, r.y + h + kQLane, r.w, std::max (0, r.h - h - kQLane) };
            }
            layoutWarpSlot (first, warpApplies == nullptr || warpApplies[0], warpSingle, c.warpAmount[0], c.warpType[0]);
            if (! warpSingle)
                layoutWarpSlot (second, warpApplies == nullptr || warpApplies[1], false, c.warpAmount[1], c.warpType[1]);
        }
    }
    return c;
}

/** The least height of the preset's blocks (blockMinSize): what the part kinds need; the display of a detail page takes the room the blocks do not need. */
inline int partMinHeight (const PanelItem& it, bool warpSingle) noexcept
{
    switch (it.kind)
    {
        case PartKind::Dial: return 72;
        case PartKind::Unison: return 112 + kGap + kUnisonGearH;
        case PartKind::WarpPair: return warpSingle ? 72 : 72 + 72 + kQLane;
        default: return 56;
    }
}
inline int panelMinHeight (const PanelPreset& p, bool warpSingle) noexcept
{
    if (p.numBlocks == 0)
    {
        int rowH = 0;
        for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
            rowH = std::max (rowH, (partMinHeight (p.items[i], warpSingle) - (p.items[i].rowSpan - 1) * kGap + p.items[i].rowSpan - 1) / p.items[i].rowSpan);
        return rowH * p.rows + kGap * (p.rows - 1) + 2 * kPanelMargin;
    }
    const int nb = std::min (p.numBlocks, kMaxBlocks);
    int rowH = 0;
    for (int b = 0; b < nb; ++b)
    {
        const PanelBlock& bl = p.blocks[b];
        int ich = 0;
        for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
        {
            const PanelItem& it = p.items[i];
            if (it.block != b)
                continue;
            if (! (bl.firstRowH > 0 && it.row == 0))
                ich = std::max (ich, (partMinHeight (it, warpSingle) - (it.rowSpan - 1) * kQLane + it.rowSpan - 1) / it.rowSpan);
        }
        const int rowsH = (bl.firstRowH > 0 ? bl.firstRowH + std::max (1, bl.innerRows - 1) * ich : bl.innerRows * ich) + (bl.innerRows - 1) * (bl.innerRows > 1 ? kQLane : kGap);
        const int bh = rowsH + kBlockTitleH + kBlockPad;
        rowH = std::max (rowH, (bh - (bl.rowSpan - 1) * kBlockGap + bl.rowSpan - 1) / bl.rowSpan);
    }
    return rowH * p.rows + kBlockGap * (p.rows - 1);
}

// =============================================================================================================================================================
// the detail page of a preset (unison settings, grain window, multisample envelope): BACK, the display, the grid
struct DetailLayout
{
    static constexpr int kBarH = 64;
    Rect back, display, panel;
    PanelCells cells;
};
inline DetailLayout layoutDetail (const PanelPreset& p, const Rect& rect, bool warpSingle = false) noexcept
{
    DetailLayout d;
    d.back = { rect.x + 4, rect.y + 4, 120, DetailLayout::kBarH - 8 };
    int dh = p.displayH;
    if (dh > 0)   // the picture takes the room the blocks do not need (their minimum and a little air), never less than the preset says
        dh = std::max (dh, rect.h - DetailLayout::kBarH - 8 - panelMinHeight (p, warpSingle) - 24);
    d.display = dh > 0 ? Rect { rect.x + 4, rect.y + DetailLayout::kBarH + 4, rect.w - 8, dh } : Rect {};
    const int top = rect.y + DetailLayout::kBarH + (dh > 0 ? dh + 8 : 0);
    d.panel = { rect.x, top, rect.w, std::max (0, rect.bottom() - top) };
    bool applies[2] = { true, true };
    d.cells = layoutPanel (p, d.panel, warpSingle, applies);
    return d;
}

// =============================================================================================================================================================
// the compact view (the oscillator third of the Play page)
struct CompactLayout
{
    Rect third, display, power, route, instances, basic, first, second, pan, level;
    Rect plot() const noexcept { return ui::playrows::compactPlotRect (display); }   // Play phase 2: no band, the buttons stand in the header band above the display
};
inline CompactLayout layoutCompact (const Rect& third, Instance inst) noexcept
{
    namespace pr = ui::playrows;
    CompactLayout c;
    c.third = third;
    const int m = pr::kMargin, W = third.w - 2 * m, g = pr::kControlGap;
    (void) inst;
    c.display = pr::displayRect (third);
    c.power = pr::headerPowerRect (third);
    c.route = pr::headerRouteRect (third);
    c.instances = pr::headerSelectorRect (third, true, true);
    const int by = pr::controlsLine (third);
    c.basic = { third.x + m, by, W, std::max (0, third.bottom() - m - by) };
    const int cw = (W - g) / 2;
    const int row2Y = by + pr::kCompactRowH + g;
    c.first = { c.basic.x, by, cw, pr::kCompactRowH };
    c.second = { c.basic.x + cw + g, by, W - cw - g, pr::kCompactRowH };
    c.level = { c.basic.x, row2Y, cw, pr::kDialH };
    c.pan = { c.basic.x + cw + g, row2Y, W - cw - g, pr::kDialH };
    return c;
}

// =============================================================================================================================================================
// the full screen
struct FullState
{
    Instance inst = Instance::A;
    Kind kind = Kind::Wavetable;
    bool noiseSample = false;
    bool pageTab = false;          // the screen is a PAGE of a tab (the tab names the oscillator)
    bool nativeSelector = false, nativeRouting = false, nativePower = false;
};

/** The text width of the cell of a pictogram selector with these labels (the width of the longest at the label size, at least 56). */
inline int pictogramCellW (int longestLabel) noexcept
{
    return std::max (56, static_cast<int> (std::ceil (ui::sdf::textWidth ("MMMMMMMMMMMMMMMM", ui::theme::L().fLabel - 2.0f) * static_cast<float> (longestLabel) / 16.0f)) + 10);
}

constexpr int kMaxGroups = 8, kBottomH = 220, kSideW = 120, kNativeSelectorW = 200;
constexpr size_t kNativePanelCells = 24;
using NativeCells = std::array<Rect, kNativePanelCells>;
// Tab coordinates of the Osc A–D and Noise native cells in defs_osc.json. The position column
// fits one vertical dial and four granular button rows. Warp selectors sit above the same dial stack.
namespace abcpage
{
constexpr Rect kOutputTune { 940, 56, 332, 336 }, kDisplay { 10, 58, 684, 332 }, kRows { 8, 400, 1264, 212 }, kRight { 704, 56, 228, 336 };
/** The wave view radio group of the wavetable display (skin: oscWaveViewButtons, hit twin oscWaveViewHit; `osc.wave_view` in components/sizes.json): two adjacent 79 x 32 segments (2D, STACK) in one face, their 56 px touch slot
    inside the bottom right corner of the display, kWaveViewInset px from its frame so the frame line runs unbroken past the group. The plugin's picture keeps out of the faces (OscPageUi::draw shortens the plot area to the faces'
    top and cuts only the two faces out of the ground). */
constexpr int kWaveViewFaceW = 79, kWaveViewFaceH = 32, kWaveViewSlotH = 56, kWaveViews = 2, kWaveViewInset = 12;
constexpr Rect waveViewSlot (const Rect& display) noexcept
{
    return { display.right() - kWaveViewInset - kWaveViews * kWaveViewFaceW, display.bottom() - kWaveViewInset - kWaveViewSlotH,
             kWaveViews * kWaveViewFaceW, kWaveViewSlotH };
}
/** The two faces of the group (the bottom of the slot): the only part of the display the host paints itself. */
constexpr Rect waveViewFaces (const Rect& display) noexcept
{
    const Rect slot = waveViewSlot (display);
    return { slot.x, slot.bottom() - kWaveViewFaceH, slot.w, kWaveViewFaceH };
}
constexpr int kBlockH = 212, kCellW = 130, kCellY = 35, kVerticalCellH = 168;
constexpr int kBlockX[4] = { 8, 340, 644, 962 }, kBlockW[4] = { 324, 296, 310, 310 };
constexpr int kVoicesW = 138, kVoicesInset = 14, kVoicesY = 3, kVoicesH = 32;
constexpr int kDropX = 14, kDropY = 0, kDropW = 282, kDropH = 54, kWarpDialW = 142, kWarpDialH = 156;
constexpr Rect kLevel { kOutputTune.x + 16, 60, 142, kVerticalCellH }, kPan { kOutputTune.x + 174, 60, 142, kVerticalCellH };
constexpr Rect kTune { kOutputTune.x, 240, kOutputTune.w, 152 };
constexpr Rect kTuneOct { kTune.x + 16, 268, 138, 60 };
constexpr Rect kFrame { 720, 59, 196, kVerticalCellH }, kScan = kFrame, kMap { 720, 270, 56, 56 };
constexpr Rect kTrackOther { 720, 348, 196, 40 };
constexpr Rect kSetup { 1031, 8, 83, 40 };   // SETUP in oscHeaderAbc before Route
/** The block in the bottom row (col 0..3: UNISON, PHASE/RAND, WARP 1, WARP 2). */
constexpr Rect blockAt (int col) noexcept { return { kBlockX[col], kRows.y, kBlockW[col], kBlockH }; }
/** Warp uses the same bottom-row height as the other blocks (all 4 cards align top and bottom, 8 px gaps). */
constexpr Rect warpBlockAt (int col) noexcept { return { kBlockX[col], kRows.y, kBlockW[col], kRows.h }; }
/** The native integer field at the upper right of the UNISON block. */
constexpr Rect voicesOf (const Rect& b) noexcept { return { b.right() - kVoicesInset - kVoicesW, b.y + kVoicesY, kVoicesW, kVoicesH }; }
/** The type dropdown of a WARP block (it opens the popup list of its choices). */
constexpr Rect warpChoiceOf (const Rect& b) noexcept { return { b.x + kDropX, b.y + kDropY, kDropW, kDropH }; }
/** A vertical dial pair below the panel title, or centered when there is no title. */
constexpr Rect pairOf (const Rect& b, int which, int y = kCellY) noexcept { return { b.x + (b.w / 2 - kCellW) / 2 + which * (b.w / 2), b.y + y, kCellW, kVerticalCellH }; }
constexpr Rect phasePairOf (const Rect& b, int which) noexcept { return pairOf (b, which, (b.h - kVerticalCellH) / 2); }
/** The only dial of a block (PHASE alone on sample / spectral, RAND alone on multisample): centered on both axes. */
constexpr Rect singleOf (const Rect& b) noexcept { return { b.x + (b.w - kCellW) / 2, b.y + (b.h - kVerticalCellH) / 2, kCellW, kVerticalCellH }; }
/** The Sub page: PHASE (its vertical cell) and under it the MONO text button, one group centred in the right column where the position panel stands on the other types. */
/** The Noise page on the same grid: the ENVELOPE radio (OFF, ENV 1 .. ENV 4) under the title of the right column (the sample view puts RANDOM, LOOP and BOUNCE beside BLEND in the bottom row), PITCH and FINE in the TUNE panel with KEY TRACK under FINE, FILTER and STEREO (CHARACTER) or START (PLAYBACK) in block 0, BLEND in block 1. */
constexpr Rect kNoiseKey { 1119, 332, 132, 56 }, kNoiseEnv { 754, 111, 96, 144 }, kNoisePitch { 958, 270, 138, 60 }, kNoiseFine { 1116, 270, 138, 60 };
constexpr Rect kNoiseRandom { 735, 425, 132, 56 }, kNoiseLoop { 735, 481, 132, 56 }, kNoiseBounce { 735, 537, 132, 56 };
constexpr int kSubContentY = 41, kSubMonoGap = 24, kSubMonoW = 132, kSubMonoH = 56;
constexpr Rect kSubPhase { kRight.x + (kRight.w - kCellW) / 2, kRight.y + kSubContentY, kCellW, kVerticalCellH };
constexpr Rect kSubMono { kRight.x + (kRight.w - kSubMonoW) / 2, kRight.y + kSubContentY + kVerticalCellH + kSubMonoGap, kSubMonoW, kSubMonoH };
/** Granular centres a single PITCH dial. Other types show AMOUNT and PHASE. */
constexpr Rect warpCellOf (const Rect& b, int which) noexcept
{
    const int left = which < 0 ? (b.w - kWarpDialW) / 2 : kDropX + which * kWarpDialW;
    return { b.x + left, b.y + kDropY + kDropH + 2, kWarpDialW, kWarpDialH };
}
/** The three dials of the granular VARIATION block (98 x 168 cells). */
constexpr Rect tripleOf (const Rect& b, int which) noexcept { return { b.x + 2 + which * 100, b.y + kCellY, 98, kVerticalCellH }; }
/** The controls of the right column that the removed page held, and the page buttons it carried (the places by type; an empty rectangle: the control is not on the page of this type). */
enum Extra : int { ExEnv, ExRegion, ExSlice, ExFilter, ExScan, ExGrain, ExWindow, ExOptions, ExVelOverride, ExVelTrack, ExVoices, ExLenRand, ExPanRand, ExLvlRand, ExLoop, ExMono, kExtras };
constexpr int kColX0 = 722, kColX1 = 822, kBtnW = 96, kWideW = 196, kRowH = 40, kRow0 = 228, kRow1 = 268, kRow2 = 308;
constexpr int kPairRowMulti = 247, kVelTrackRow = 302, kPairRowSingle = 275;
constexpr Rect extraRect (int kindIndex, int which) noexcept   // kindIndex: Kind (0 wavetable, 1 multisample, 2 granular, 3 sample, 4 spectral, 5 sub)
{
    const bool multi = kindIndex == 1, gran = kindIndex == 2, sample = kindIndex == 3, spec = kindIndex == 4, sub = kindIndex == 5;
    switch (which)
    {
        case ExEnv: return multi ? Rect { kColX0, kPairRowMulti, kBtnW, kRowH } : Rect {};
        case ExVelOverride: return multi ? Rect { kColX1, kPairRowMulti, kBtnW, kRowH } : Rect {};
        case ExVelTrack: return multi ? Rect { kColX0, kVelTrackRow, kWideW, kRowH } : Rect {};
        case ExRegion: return sample ? Rect { kColX0, kPairRowSingle, kBtnW, kRowH } : Rect {};
        case ExSlice: return sample ? Rect { kColX1, kPairRowSingle, kBtnW, kRowH } : Rect {};
        case ExFilter: return spec ? Rect { kColX0, kPairRowSingle, kBtnW, kRowH } : Rect {};
        case ExScan: return spec ? Rect { kColX1, kPairRowSingle, kBtnW, kRowH } : Rect {};
        case ExGrain: return gran ? Rect { kColX0, kRow0, kBtnW, kRowH } : Rect {};
        case ExWindow: return gran ? Rect { kColX1, kRow0, kBtnW, kRowH } : Rect {};
        case ExVoices: return gran ? Rect { kColX0, kRow1, kWideW, kRowH } : Rect {};
        case ExLoop: return gran ? Rect { kColX0, kRow2, kWideW, kRowH } : Rect {};
        case ExLenRand: return gran ? tripleOf (blockAt (3), 0) : Rect {};
        case ExPanRand: return gran ? tripleOf (blockAt (3), 1) : Rect {};
        case ExLvlRand: return gran ? tripleOf (blockAt (3), 2) : Rect {};
        case ExOptions: return kSetup;
        case ExMono: return sub ? kSubMono : Rect {};
        default: return {};
    }
}
}
constexpr Rect tuneAreaAt (int x, int y) noexcept { return { x + abcpage::kTune.x, y + abcpage::kTune.y, abcpage::kTune.w, abcpage::kTune.h }; }
constexpr Rect legacyTuneAreaAt (int x, int y) noexcept { return { x + 994, y + 202, 278, 154 }; }   // the old card (a screen that is not a page of a tab)

struct FullLayout
{
    Rect selectorArea, routingArea, display, power, top, panel;
    Rect extra[abcpage::kExtras];   // the page of A / B / C: the controls of the right column (abcpage::Extra)
    // the top row (the first Q group): the cells of the members that exist for the instance
    Rect tSelector, tSource, tKind, tSound, tPos, tOct, tStartPhase, tRandomPhase, tWaveMap;
    PanelCells cells;
    const PanelPreset* preset = nullptr;
    bool warpSingle = false;
};

inline bool hasNativeTune (const FullState& s) noexcept { return s.nativeRouting && s.inst != Instance::Noise; }
/** The page of A .. D on a tab: the layout of `abcpage`. */
inline bool isAbcPage (const FullState& s) noexcept { return s.nativeSelector && hasNativeTune (s); }
/** The Noise on a tab stands on the grid of the oscillator page (display, OUTPUT, TUNE, right column, bottom row). */
inline bool isNoisePage (const FullState& s) noexcept { return s.nativeSelector && s.inst == Instance::Noise; }
/** LEVEL followed by PAN: in the OUTPUT panel of Osc A .. D and of the Noise, at the bottom right of every other screen. */
inline Rect panAreaOf (const FullState& s, const Rect& rect) noexcept
{
    return isAbcPage (s) || isNoisePage (s) ? Rect { rect.x + abcpage::kPan.x, rect.y + abcpage::kPan.y, abcpage::kPan.w, abcpage::kPan.h } : Rect { rect.right() - 210, rect.bottom() - 48, 202, 48 };
}
inline Rect levelAreaOf (const FullState& s, const Rect& rect) noexcept
{
    return isAbcPage (s) || isNoisePage (s) ? Rect { rect.x + abcpage::kLevel.x, rect.y + abcpage::kLevel.y, abcpage::kLevel.w, abcpage::kLevel.h } : Rect { rect.right() - 416, rect.bottom() - 48, 202, 48 };
}

/** The preset of the bottom band of the screen of an instance. */
inline const PanelPreset& fullPreset (Instance inst, Kind kind, bool noiseSample) noexcept
{
    if (inst == Instance::Noise)
        return noiseSample ? presets::kNoiseSampleFull : presets::kNoiseGenFull;
    return kind == Kind::Wavetable ? presets::kWavetableFull : kind == Kind::Multisample ? presets::kMultisampleFull : kind == Kind::Sample ? presets::kSampleFull
         : kind == Kind::Spectral ? presets::kSpectralFull : presets::kGranularFull;
}

/** The members of the top row (the first Q group), in order, by what they are: 0 selector, 1 source, 2 position knob, 3 OCT, 4 kind, 5 sound. */
enum TopMember : int { kTopSelector = 0, kTopSource, kTopPos, kTopOct, kTopKind, kTopSound };
inline int topRowMembers (const FullState& s, int* out) noexcept
{
    const bool noise = s.inst == Instance::Noise;
    int n = 0;
    if (noise) { out[n++] = kTopKind; if (! s.noiseSample) out[n++] = kTopSound; }
    else { out[n++] = kTopSelector; out[n++] = kTopSource; if (s.kind != Kind::Sub) out[n++] = kTopPos; out[n++] = kTopOct; }
    return n;
}

/** The warp block of the oscillator page at column col: the type's choice text, the amount dial (it stays while the warp does not apply, read-only) and the phase dial (it stays too, read-only while the warp does not apply). */
inline void layoutAbcWarp (const Rect& rect, int col, Rect& amount, Rect& phase, Rect& type) noexcept
{
    namespace a = abcpage;
    const Rect b = a::warpBlockAt (col);
    const auto move = [&] (const Rect& r) { return Rect { r.x + rect.x, r.y + rect.y, r.w, r.h }; };
    amount = move (a::warpCellOf (b, 0));
    phase = move (a::warpCellOf (b, 1));
    type = move (a::warpChoiceOf (b));
}

/** The items of a preset on the page of A / B / C, in the blocks of `abcpage` (wavetable, sample, spectral, multisample: UNISON (DETUNE, BLEND, voices), PHASE (wavetable), WARP 1, WARP 2 / granular: GRAIN (DENS, LENGTH),
    RANDOM (OFFSET, DIR), the WARP type, PITCH). The warp amount dials keep their place whatever the warp state is (they are read-only while the type is None). */
/** The cells of the Noise page (the slots of the noise presets on the grid of `abcpage`). */
inline PanelCells layoutNoiseCells (const PanelPreset& p, const Rect& rect) noexcept
{
    namespace a = abcpage;
    PanelCells c;
    const auto move = [&] (const Rect& r) { return Rect { r.x + rect.x, r.y + rect.y, r.w, r.h }; };
    for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
    {
        switch (p.items[i].slot)
        {
            case PanelSlot::NoisePitch: c.item[i] = move (a::kNoisePitch); break;
            case PanelSlot::NoiseFine: c.item[i] = move (a::kNoiseFine); break;
            case PanelSlot::NoiseKey: c.item[i] = move (a::kNoiseKey); break;
            case PanelSlot::NoiseEnvelope: c.item[i] = move (a::kNoiseEnv); break;
            case PanelSlot::Filter: c.item[i] = move (a::phasePairOf (a::blockAt (0), 0)); break;
            case PanelSlot::NoiseStereo: c.item[i] = move (a::phasePairOf (a::blockAt (0), 1)); break;
            case PanelSlot::FilterBlend: c.item[i] = move (a::singleOf (a::blockAt (1))); break;
            case PanelSlot::NoiseStart: c.item[i] = move (a::singleOf (a::blockAt (0))); break;
            case PanelSlot::NoiseRand: c.item[i] = move (a::kNoiseRandom); break;
            case PanelSlot::NoiseLoop: c.item[i] = move (a::kNoiseLoop); break;
            case PanelSlot::NoiseBounce: c.item[i] = move (a::kNoiseBounce); break;
            default: break;
        }
    }
    c.blend = move (a::singleOf (a::blockAt (1)));
    return c;
}
inline PanelCells layoutAbcCells (const PanelPreset& p, Kind kind, const Rect& rect, bool warpSingle, const bool* /*warpApplies*/) noexcept
{
    namespace a = abcpage;
    (void) kind;
    PanelCells c;
    const auto move = [&] (const Rect& r) { return Rect { r.x + rect.x, r.y + rect.y, r.w, r.h }; };
    c.unisonGear = Rect {};   // retired from root; SETUP in header opens unified Setup
    c.blend = move (a::pairOf (a::blockAt (0), 1));
    for (int i = 0; i < p.numItems && i < kMaxItems; ++i)
    {
        switch (p.items[i].slot)
        {
            case PanelSlot::Unison:
                c.unisonCount = move (a::voicesOf (a::blockAt (0)));
                c.item[i] = c.unisonCount;
                break;
            case PanelSlot::Detune: c.item[i] = move (a::pairOf (a::blockAt (0), 0)); break;
            case PanelSlot::Warp:
            {
                layoutAbcWarp (rect, 2, c.warpAmount[0], c.warpPhase[0], c.warpType[0]);
                c.item[i] = move (a::warpBlockAt (2));
                if (! warpSingle)
                {
                    layoutAbcWarp (rect, 3, c.warpAmount[1], c.warpPhase[1], c.warpType[1]);
                    c.item[i] = Rect::unite (c.item[i], move (a::warpBlockAt (3)));
                }
                break;
            }
            case PanelSlot::Dens: c.item[i] = move (a::pairOf (a::blockAt (0), 0)); break;
            case PanelSlot::Length: c.item[i] = move (a::pairOf (a::blockAt (0), 1)); break;
            case PanelSlot::WarpMenu: c.item[i] = move (a::warpChoiceOf (a::warpBlockAt (2))); break;
            case PanelSlot::Offset: c.item[i] = move (a::pairOf (a::blockAt (1), 0)); break;
            case PanelSlot::Dir: c.item[i] = move (a::pairOf (a::blockAt (1), 1)); break;
            case PanelSlot::Pitch: c.item[i] = move (a::warpCellOf (a::warpBlockAt (2), -1)); break;
            default: break;   // FIN: the tune card's
        }
    }
    return c;
}

inline FullLayout layoutFull (const Rect& rect, const FullState& s, const bool* warpApplies = nullptr) noexcept
{
    FullLayout L;
    const int W = rect.w, H = rect.h, m = 8;
    const bool noise = s.inst == Instance::Noise, abc = ! noise;
    const bool oneRow = noise;
    const bool isTab = H <= 650;
    const int topH = isTab ? 78 : 88;
    const bool tune = hasNativeTune (s);
    const int bottomH = oneRow ? kBlockTitleH + kOneRowH + kBlockPad : (s.nativeSelector && tune ? 176 : isTab ? 216 : kBottomH);
    const int lane = isTab ? 22 : (m + kQLane + 2);
    const Rect topR { rect.x + m, rect.y + lane, W - 2 * m, topH };
    Rect r[4];
    const int fixed[4] = { s.nativeSelector ? kNativeSelectorW : 84, 64, 0, 150 }, weight[4] = { 0, 0, 1, 0 };
    layoutRow (topR, fixed, weight, 4, kGap, r);
    L.selectorArea = { r[0].x, topR.y + (topH - 56) / 2, r[0].w, 56 };
    if (s.nativeSelector)
        L.selectorArea = {};   // a page of a tab has no strip: the hardware sub-tab names the oscillator
    const bool column = s.nativeSelector && tune;
    const bool page = isAbcPage (s);
    L.top = column ? Rect { rect.x, rect.y, W, 194 } : r[2];
    // ---- the top row
    const bool waveTools = column && s.kind == Kind::Wavetable && abc;
    if (column)
    {
        const int x = L.top.x, y = L.top.y, right = L.top.right() - 286;
        // The ABC header combines the source and type display in one selector, followed by SETUP and ROUTE.
        L.tSelector = { x + 131, y + 8, 220, 40 };
        L.tSource = page ? Rect { x + 131, y, 892, 56 } : Rect { x + 359, y + 8, 755, 40 };
        if (page)
        {
            // the right column and the bottom row (abcpage): position dial + MAP in the right column, PHASE / RAND in block 1 of the bottom row
            namespace a = abcpage;
            L.tPos = { x + (waveTools ? a::kFrame.x : a::kScan.x), y + a::kFrame.y, waveTools ? a::kFrame.w : a::kScan.w, a::kFrame.h };
            L.tWaveMap = { x + a::kMap.x, y + a::kMap.y, a::kMap.w, a::kMap.h };
            const Rect phase = a::blockAt (1);   // the PHASE block: PHASE and RAND side by side
            const Rect first = a::phasePairOf (phase, 0), second = a::phasePairOf (phase, 1);
            L.tStartPhase = { x + first.x, y + first.y, first.w, first.h };
            L.tRandomPhase = { x + second.x, y + second.y, second.w, second.h };
            if (s.kind == Kind::Sample || s.kind == Kind::Spectral || s.kind == Kind::Multisample)   // PHASE alone (sample, spectral) or RAND alone (multisample): the dial stands in the middle of the block
            {
                const Rect one = a::singleOf (phase);
                L.tStartPhase = L.tRandomPhase = Rect {};
                (s.kind == Kind::Multisample ? L.tRandomPhase : L.tStartPhase) = { x + one.x, y + one.y, one.w, one.h };
            }
            if (s.kind == Kind::Sub)   // PHASE alone in the right column (MONO below it), where the position panel stands on the other types
            {
                L.tStartPhase = { x + a::kSubPhase.x, y + a::kSubPhase.y, a::kSubPhase.w, a::kSubPhase.h };
                L.tRandomPhase = Rect {};
                L.tPos = Rect {};   // the Sub has no position dial, no MAP and no TRACK
            }
            L.tOct = { x + a::kTuneOct.x, y + (s.kind == Kind::Sub ? 301 : a::kTuneOct.y), a::kTuneOct.w, a::kTuneOct.h };
        }
        else
        {
            L.tPos = { right, y + 92, waveTools ? 146 : 278, 48 };
            L.tWaveMap = { right + 150, y + 92, 128, 48 };
            L.tStartPhase = { right, y + 146, 136, 48 };
            L.tRandomPhase = { right + 140, y + 146, 138, 48 };
            L.tOct = { right, y + 204, 64, 48 };
        }
    }
    else
    {
        int members[4];
        const int n = topRowMembers (s, members);
        if (n > 0)
        {
            // the cells of the row share its width in proportion to their least widths; a knob has the whole height, the others at most 72 px in the middle of it
            const int selW = (abc ? 5 : 6) * pictogramCellW (abc ? 6 : 5);
            int fx[4] = {}, wt[4] = {};
            for (int i = 0; i < n; ++i)
            {
                switch (members[i])
                {
                    case kTopSelector: wt[i] = selW; break;
                    case kTopSource: wt[i] = 208 + kGap + 56; break;
                    case kTopPos: wt[i] = 172; break;
                    case kTopOct: wt[i] = 80; break;
                    default: wt[i] = 208; break;
                }
            }
            Rect cells[4];
            layoutRow (L.top, fx, wt, n, kGap, cells);
            for (int i = 0; i < n; ++i)
            {
                const bool knob = members[i] == kTopPos;
                const int minH = 56;
                const int h = knob ? cells[i].h : std::min (cells[i].h, std::max (minH, 72));
                const Rect cell { cells[i].x, cells[i].y + (cells[i].h - h) / 2, cells[i].w, h };
                switch (members[i])
                {
                    case kTopSelector: L.tSelector = cell; break;
                    case kTopSource: L.tSource = cell; break;
                    case kTopPos: L.tPos = cell; break;
                    case kTopOct: L.tOct = cell; break;
                    case kTopKind: L.tKind = cell; break;
                    default: L.tSound = cell; break;
                }
            }
        }
    }
    const int routeH = s.nativeRouting ? 48 : 56;
    L.routingArea = page ? Rect { rect.x + 1122, rect.y, 150, 56 } : Rect { r[3].x, topR.y + (topH - routeH) / 2, r[3].w, routeH };
    const int gap = kGap + 4;
    const int panelY = rect.bottom() - (s.nativeSelector ? 48 : isTab ? 0 : m) - bottomH;
    const int midY = column ? rect.y + 64 : L.top.bottom() + gap;
    L.display = { rect.x + m, midY, W - 2 * m, std::max (0, panelY - gap - midY) };
    if (page)
        L.display = { rect.x + abcpage::kDisplay.x, rect.y + abcpage::kDisplay.y, abcpage::kDisplay.w, abcpage::kDisplay.h };
    else if (tune)
        L.display.w = legacyTuneAreaAt (rect.x, rect.y).x - m - L.display.x;
    L.power = ui::playrows::powerRect (column ? Rect { rect.x + 50, rect.y, L.display.w, 64 } : L.display);
    L.panel = { rect.x + m, panelY, W - 2 * m - (noise ? 0 : kSideW + m), bottomH };
    if (page)
        L.panel = { rect.x + abcpage::kRows.x, rect.y + abcpage::kRows.y, abcpage::kRows.w, abcpage::kRows.h };
    L.preset = &fullPreset (s.inst, s.kind, s.noiseSample);
    L.warpSingle = abc && s.kind != Kind::Wavetable && ! page;   // the old screens of the other types show warp 1 only; the page of A / B / C shows both warps of every type that has them
    if (isNoisePage (s))   // the display and the cells stand where the oscillator page has them
    {
        L.tKind = { rect.x + 134, rect.y + 5, 96, 46 };
        const Rect sound { rect.x + 238, rect.y + 8, 854, 40 };
        L.tSource = s.noiseSample ? sound : Rect {};
        L.tSound = s.noiseSample ? Rect {} : sound;
        L.routingArea = { rect.x + 1100, rect.y, 150, 56 };
        L.display = { rect.x + abcpage::kDisplay.x, rect.y + abcpage::kDisplay.y, abcpage::kDisplay.w, abcpage::kDisplay.h };
        L.panel = { rect.x + abcpage::kRows.x, rect.y + abcpage::blockAt (0).y, abcpage::kRows.w, abcpage::kBlockH };
    }
    L.cells = page ? layoutAbcCells (*L.preset, s.kind, rect, L.warpSingle, warpApplies) : isNoisePage (s) ? layoutNoiseCells (*L.preset, rect) : layoutPanel (*L.preset, L.panel, L.warpSingle, warpApplies);
    if (page)
        for (int e = 0; e < abcpage::kExtras; ++e)
        {
            const Rect r = abcpage::extraRect (static_cast<int> (s.kind), e);
            L.extra[e] = r.empty() ? Rect {} : Rect { rect.x + r.x, rect.y + r.y, r.w, r.h };
        }
    return L;
}


}}} // namespace synthyboy_mpc::overlay::oscmodel
