// SynthyBoy - native read-only text of the Mod page and the lists of the oscillator pages: what the plugin writes (the overlay thread) and the host reads through effGetParamDisplay.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Two plain data holders, no control and no drawing (owner decision 2026-11-27: the C++ layer has no UI elements):
//  * `Lines`: a few text lines (the Mod page title, the slot count, the title of the slot page, the two lines of the empty matrix). A line is a parameter of the host skin (nativeui::kNativeText + line) shown by a native Label of type
//    Value; its display text is the line, its value changes with every new text (the host reads the text again only when the value changed, docs/dsp-knowledge/skin-host-behaviour.md).
//  * `ListText`: the names of the rows of a list the host skin shows with native cells (the file browsers and the source of a new modulation of the oscillator pages): the title and the rows of ONE page of the list. The cells are
//    the modulation picker's (nativeui::modboard); this holds the text those cells show while the page is active.
// The writer is the overlay thread, the reader the host's UI thread: a mutex guards the characters (held for a copy of a few dozen bytes, never in the audio thread).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "native_mod_controls.h"

namespace synthyboy_mpc::nativeui::nativetext
{
enum Line
{
    ModTitle, ModCount, ModDetail, ModEmpty1, ModEmpty2,
    kLegacyLines,   // the lines above sit at nativeui::kNativeText; the ones below at nativeui::kDrawText (appended 2026-11-28: the texts the pages of the overlay used to draw)
    TargetsTitle = kLegacyLines, TargetsCount, TargetsEmpty,                                  // the TARGETS / MODULATIONS pages (mod_rows_page.h): title, count (or the value of the control), the empty hint
    EdSelected, EdHint, EdGrid, EdTrigger, EdInfo, EdStatus, EdMarkerHint, PointModSummary,   // the LFO shape editor and its point modulation page
    OscDetailTitle, OscDetailBlock0, OscDetailBlock1, OscDetailBlock2, OscDetailBlock3, OscDetailBlock4, OscDetailBlock5, OscDetailBlock6, OscDetailBlock7,   // the title and the block titles of the oscillator detail pages
    OscMissingCompact, OscMissingPage, OscMessage,
    OscDetailGraph, OscDetailGraphBlock0, OscDetailGraphBlock1, OscDetailGraphBlock2, OscDetailGraphBlock3, OscDetailGraphBlock4, OscDetailGraphBlock5, OscDetailGraphBlock6, OscDetailGraphBlock7,   // a detail page with a graph: "1" and the block titles at the lower rows                                                         // the "content missing" line of the oscillator display (Play compact view, oscillator page)
    // appended 2026-11-28 (ng/drawenvfx): the target tags of the Env page, the filter page title and block names, the NOTE / VELO used-by list, the FX gallery headline
    EnvTag0, EnvTag1, EnvTag2, EnvTagMore,                                                // the first three targets and "+n"
    FilterTitle, FilterTitleOff,                                                          // the page title of Filter 1 / 2 (on / off: the colour differs)
    FilterBlock0, FilterBlock1, FilterBlock2, FilterBlock3,                               // the block names, dim
    FilterBlockActive0, FilterBlockActive1, FilterBlockActive2, FilterBlockActive3,       // the block names of the active Q group
    CurveUsed0, CurveUsed1, CurveUsed2, CurveUsed3,                                       // NOTE / VELO used-by: the destination of a row
    CurveUsedFaint0, CurveUsedFaint1, CurveUsedFaint2, CurveUsedFaint3,                   // the same for a bypassed row
    CurveUsedAmount0, CurveUsedAmount1, CurveUsedAmount2, CurveUsedAmount3,               // the depth of a row
    CurveUsedMore, CurveUsedEmpty,                                                        // "+ n more", "NOT ROUTED: tap TARGETS to add"
    FxGalleryHeadUnused,                                                                  // retired headline of the removed effect gallery (kept for ordinal stability)
    kLines
};
constexpr int kDrawLines = kLines - kLegacyLines;
/** The text lines of the Macros tab: the names of the eight cards. The three lines after them are unused and always empty (the targets page of a macro writes the shared TargetsTitle / TargetsCount /
    TargetsEmpty lines like every other targets page); they stay so that kMacroSubpage and every later parameter keep the index the skin binds. */
enum MacroLine { MacroName0, MacroName7 = MacroName0 + 7, MacroUnused0, MacroUnused1, MacroUnused2, kMacroLines };
constexpr int kLineLen = 80;

template <int N>
class BasicLines
{
public:
    /** Set a line; the revision (and with it the value the host sees) changes only when the text does. */
    void set (int line, const char* text) noexcept
    {
        if (line < 0 || line >= N)
            return;
        if (text == nullptr)
            text = "";
        char next[kLineLen];
        std::strncpy (next, text, kLineLen - 1);
        next[kLineLen - 1] = '\0';
        std::lock_guard<std::mutex> guard (mutex_);
        if (std::strcmp (text_[line], next) == 0)
            return;
        std::memcpy (text_[line], next, sizeof next);
        ++revision_[line];
    }
    void copy (int line, char* out, size_t cap) const noexcept
    {
        if (out == nullptr || cap == 0)
            return;
        out[0] = '\0';
        if (line < 0 || line >= N)
            return;
        std::lock_guard<std::mutex> guard (mutex_);
        std::strncpy (out, text_[line], cap - 1);
        out[cap - 1] = '\0';
    }
    /** 0 while the line is empty (the skin uses that as a gate: a native cell that belongs to the line shows only while it has text); otherwise a value in (0, 1] that differs from the one before at every new text. */
    float value (int line) const noexcept
    {
        if (line < 0 || line >= N)
            return 0.0f;
        std::lock_guard<std::mutex> guard (mutex_);
        return text_[line][0] == '\0' ? 0.0f : static_cast<float> ((revision_[line] - 1) % 250 + 1) / 251.0f;
    }

private:
    mutable std::mutex mutex_;
    char text_[N][kLineLen] {};
    uint32_t revision_[N] {};
};

using Lines = BasicLines<kLines>;
using MacroLines = BasicLines<kMacroLines>;

constexpr int kRowLen = 64;

/** One page of a list: the title, the rows (at most modboard::kListRows), and whether the header is a way UP (a browser) or the group list (the modulation sources). */
struct ListPage
{
    char title[kRowLen] {};
    char rows[modboard::kListRows][kRowLen] {};
    int count = 0;
    bool up = false;
};

class ListText
{
public:
    /** The title the host title bar shows while no list has named itself (the name of Parameter 3871 "Choice List Open"). */
    static constexpr const char* kDefaultTitle = "SELECT";

    ListText() noexcept { std::snprintf (title_, sizeof title_, "%s", kDefaultTitle); }
    void set (const ListPage& page) noexcept
    {
        std::lock_guard<std::mutex> guard (mutex_);
        page_ = page;
        active_ = true;
        std::snprintf (title_, sizeof title_, "%s", page.title[0] != '\0' ? page.title : kDefaultTitle);   // kept after clear (): the host caches the name, so it changes only when another list names itself
    }
    /** The title of the list that is open now (or was open last), kDefaultTitle before any list: the name the plugin reports for the list popup's handle. Any thread. */
    void copyTitle (char* out, size_t cap) const noexcept
    {
        if (out == nullptr || cap == 0)
            return;
        std::lock_guard<std::mutex> guard (mutex_);
        std::snprintf (out, cap, "%s", title_);
    }
    void clear() noexcept
    {
        std::lock_guard<std::mutex> guard (mutex_);
        page_ = {};
        active_ = false;
    }
    bool active() const noexcept
    {
        std::lock_guard<std::mutex> guard (mutex_);
        return active_;
    }
    bool up() const noexcept
    {
        std::lock_guard<std::mutex> guard (mutex_);
        return active_ && page_.up;
    }
    /** The title (row < 0) or the text of row `row` into `out`; false while no page is active (the caller then uses the modulation picker's own names). */
    bool copy (int row, char* out, size_t cap) const noexcept
    {
        if (out == nullptr || cap == 0)
            return false;
        out[0] = '\0';
        std::lock_guard<std::mutex> guard (mutex_);
        if (! active_)
            return false;
        const char* source = row < 0 ? page_.title : row < page_.count && row < modboard::kListRows ? page_.rows[row] : "";
        std::strncpy (out, source, cap - 1);
        out[cap - 1] = '\0';
        return true;
    }

private:
    mutable std::mutex mutex_;
    ListPage page_;
    char title_[kRowLen] {};
    bool active_ = false;
};
}
