// SynthyBoy - MPC overlay: the ONE controller logic around the pages "targets of a source" and "modulations of a control" (Env, LFO, Filter, Osc): the context of a modulations page, the loading of its rows after a change,
// the add-target / add-source list, the cells of a row, and the touch on a row. A page hands over only what is its own (its source or target, its title, its ids and the extra conditions of its context).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "mod_rows_loader.h"
#include "mod_rows_page.h"
#include "ui_bind.h"

namespace synthyboy_mpc::overlay::uibind
{
/** The context of a modulations page: the parameter whose modulations it shows, the page of rows shown and the state generation the page was opened under. */
struct ModsContext
{
    int param = -1, pageIndex = 0;
    uint64_t generation = 0;

    /** The page is opened (or the state it was opened under is renewed): the first page of rows, under this state. */
    void begin (uint64_t stateGeneration) noexcept
    {
        pageIndex = 0;
        generation = stateGeneration;
    }
    /** The control the page is about is `target` now; another control starts on its first page. */
    void retarget (int target) noexcept
    {
        if (param != target)
        {
            pageIndex = 0;
            param = target;
        }
    }
    /** The common part of the validity of the page: it is on top, it has a control and the state is the one it was opened under. A page adds its own conditions. */
    bool valid (const IInstanceView& inst, bool pageOnTop) const noexcept { return pageOnTop && param >= 0 && generation == inst.stateGeneration(); }
};

/** Loads the rows of a modulations page: the window of `ctx.param` (page `ctx.pageIndex`), the page index it clamped to, the page. */
inline RowsWindow loadModulations (ModRowsPage& page, ModRow* rows, ModsContext& ctx, const IInstanceView& v, int selectedSource, const char* title, int focusSlot = -1)
{
    const RowsWindow w = modulationsWindow (v, ctx.param, selectedSource, ctx.pageIndex, focusSlot);
    ctx.pageIndex = w.page;
    loadRows (page, rows, w, title, 0xffffffu);
    return w;
}

/** Loads the rows of a targets page: the slots of `source`, page `pageIndex` (clamped to the pages there are). `fresh` false: only a change of the rows is loaded. */
inline void loadTargets (ModRowsPage& page, ModRow* rows, int& pageIndex, const IInstanceView& v, int source, const char* title, uint32_t colour, bool fresh)
{
    const RowsWindow w = targetsWindow (v, source, pageIndex);
    pageIndex = w.page;
    loadRows (page, rows, w, title, colour, fresh);
}

/** Ensures `source` modulates `ctx.param` when `contextValid` holds, then calls `onAdded (slot)`. Returns the slot index or -1. */
template <class OnAdded>
int addModulationSource (IInstanceView& v, bool contextValid, const ModsContext& ctx, int source, OnAdded&& onAdded)
{
    if (! contextValid)
        return -1;
    const int slot = ensureModulationSource (v, ctx.param, source);
    if (slot >= 0)
        onAdded (slot);
    return slot;
}

/** Refreshes whichever modulation row page (targets of a source, or modulations of a control) is active or beneath its add-target list. */
template <class LoadTargets, class LoadMods>
void refreshModPages (bool targetsOpen, bool modsOpen, int modsParam, LoadTargets&& onTargets, LoadMods&& onMods)
{
    if (targetsOpen)
        onTargets();
    else if (modsOpen && modsParam >= 0)
        onMods();
}

/** Rebuilds a page's modulation readouts whenever the matrix signature changes or `dirty` is set. */
template <class Fn>
void syncModSignature (const IInstanceView& inst, uint64_t& sig, bool& dirty, Fn&& onChanged)
{
    const uint64_t current = modsSignature (inst);
    if (current != sig || dirty)
    {
        onChanged();
        sig = current;
        dirty = false;
    }
}

/** ADD TARGET: the slot for `destChoice` under `source`, its page loaded by `reload` (a function loading the targets page fresh) and its row selected. False when the matrix has no slot for it. */
template <class Reload>
bool addTarget (IInstanceView& v, int source, int destChoice, int& pageIndex, ModRowsPage& page, Reload&& reload)
{
    const int slot = addTargetSlot (v, source, destChoice);
    if (slot < 0)
        return false;
    constexpr int rows = ModRowsPage::kPerPage;
    const int position = targetPosition (v, source, slot);
    pageIndex = position / rows;
    reload();
    page.selectRow (position % rows);
    return true;
}

/** The row and the cell of a native cell id of a row page whose rows start at `base` (row < 0: not a cell of the rows). Cells per row: 0 depth, 1 polarity, 2 on / off, 3 remove. */
struct RowCell { int row = -1, cell = -1; };
inline RowCell rowCellOf (int id, int base) noexcept
{
    if (id < base || id >= base + 4 * ModRowsPage::kPerPage)
        return {};
    return { (id - base) / 4, (id - base) % 4 };
}

/** What a change of a row cell did. Removed: the slot is back at its defaults and the page has to load its rows again. */
enum class RowEdit : uint8_t { None, Written, Removed };

/** A change of cell `cell` of the row whose matrix slot is `slot`: the depth, the polarity, the on / off switch (it says ON: bypassed is its opposite), or the remove request. */
inline RowEdit editRow (IInstanceView& v, int slot, int cell, const ui::Change& c, int rowSource = 0)
{
    using K = ui::ChangeKind;
    if (slot < 0)
        return RowEdit::None;
    const synthyboy::ModSlotParams sp = synthyboy::modSlotParams (slot);
    if (cell == 0 && c.kind == K::Value)
        writeNorm (v, sp.amount, c.value);
    else if (cell == 1 && c.kind == K::Index)
        writePlain (v, sp.bipolar, c.index != 0 ? 1.0 : 0.0);
    else if (cell == 2 && c.kind == K::Index)
        writePlain (v, sp.bypass, c.index != 0 ? 0.0 : 1.0);
    else if (cell == 3 && c.kind == K::Request)
    {
        removeSourceSlot (v, slot, rowSource);
        return RowEdit::Removed;
    }
    else
        return RowEdit::None;
    return RowEdit::Written;
}

/** A touch on a native cell of `page` (the skin owns it): when it is a cell of a row, that row becomes the active one. Returns whether the touch hit a native cell; `rowSelected` tells whether a row was selected. */
inline bool nativeRowTouch (ModRowsPage& page, int x, int y, bool& rowSelected) noexcept
{
    int row = -1;
    rowSelected = false;
    if (! page.nativeHit (x, y, &row))
        return false;
    if (row >= 0)
    {
        page.selectRow (row);
        rowSelected = true;
    }
    return true;
}

/** A touch on a row lane of `page` makes that row the active one (the cells themselves are the skin's). Returns whether a row was selected. */
inline bool selectRowAt (ModRowsPage& page, int x, int y) noexcept
{
    const int row = page.rowAt (x, y);
    if (row < 0)
        return false;
    page.selectRow (row);
    return true;
}

/** Whether the add-source choice of a modulations page is open, and the group the list shows (-1: the groups). */
struct AddState
{
    bool picking = false;
    int group = -1;

    /** The add-source choice is opened at the groups. */
    void open() noexcept
    {
        picking = true;
        group = -1;
    }
    /** The add-source choice is closed (and the list is back at its groups). */
    void close() noexcept
    {
        picking = false;
        group = -1;
    }
};

/** The add-target / add-source list of a page with a flat list of sources: it picks a target (the groups of the destinations, then the parameters of a group) or, over a modulations page, a source. */
class AddList : public AddState
{
public:
    const char* header = nullptr;
    bool headerBack = false;
    int current = -1;

    /** The groups of the destinations: the first level of the list of targets. */
    template <class Cells>
    void openGroups (Cells& cells)
    {
        group = -1;
        fillTargets (cells);
    }
    /** The list that picks a new target at its current level; coming back from a group, `focusGroup` is the group row to show. */
    template <class Cells>
    void fillTargets (Cells& cells, int focusGroup = -1)
    {
        const DestIndex& d = DestIndex::get();
        names_.clear();
        current = -1;
        if (group < 0)
        {
            for (const std::string& g : d.groups)
                names_.push_back (g.c_str());
            header = nullptr;
            headerBack = false;
        }
        else
        {
            targets_ = shownTargets (static_cast<size_t> (group));
            for (int c : targets_)
                names_.push_back (shownName (synthyboy::modDestinationParamIndex (static_cast<size_t> (c))));
            header = d.groups[static_cast<size_t> (group)].c_str();
            headerBack = true;
        }
        if (group < 0 && focusGroup >= 0 && focusGroup < static_cast<int> (names_.size()))
            cells.showRow (focusGroup);
        else
            cells.restart();
    }
    /** The header of the list (the way up from a group): back to the groups, the group left stays in view. */
    template <class Cells>
    void leaveGroup (Cells& cells)
    {
        const int leftGroup = group;
        group = -1;
        fillTargets (cells, leftGroup);
    }
    /** ADD SOURCE: the sources a modulation can come from: `selectedSource` first, then the first envelopes and LFOs. */
    template <class Cells>
    void openSources (Cells& cells, int selectedSource)
    {
        int offer[kOffered], n = 0;
        auto push = [&] (int s) { if (s == ui::kNoSource || n >= kOffered) return; for (int i = 0; i < n; ++i) if (offer[i] == s) return; offer[n++] = s; };
        push (selectedSource);
        for (int s : { 7, 8, 1, 2, 9, 3, 19, 20 }) push (s);
        names_.clear();
        sourceText_.clear();
        sourceText_.reserve (kOffered);
        for (int i = 0; i < n; ++i)
        {
            sourceIds_[i] = offer[i];
            sourceText_.push_back (sourceName (offer[i]));
        }
        for (const std::string& s : sourceText_)
            names_.push_back (s.c_str());
        sourceCount_ = n;
        header = "ADD SOURCE";
        headerBack = false;
        cells.restart();
        current = -1;
        picking = true;
    }
    /** A row of the list was chosen: a source (while picking) goes to `onSource`, a target of the open group to `onTarget` (the choice value), a group opens its parameters. A final choice ends the list. */
    template <class Cells, class OnSource, class OnTarget>
    void choose (IInstanceView& inst, Cells& cells, int index, OnSource&& onSource, OnTarget&& onTarget)
    {
        if (picking)
        {
            if (index >= 0 && index < sourceCount_)
            {
                onSource (sourceIds_[index]);
                current = index;
                inst.requestScreenListClose();
            }
            return;
        }
        if (group < 0)
        {
            group = index;
            fillTargets (cells);
            return;
        }
        if (index >= 0 && index < static_cast<int> (targets_.size()))
        {
            onTarget (targets_[static_cast<size_t> (index)]);
            current = index;
            inst.requestScreenListClose();
        }
    }
    /** The data of the native list: what is shown now. */
    template <class Data>
    void fill (Data& data) const
    {
        data.header = header;
        data.fallbackTitle = picking ? "ADD SOURCE" : "SELECT TARGET";
        data.items = names_.data();
        data.count = static_cast<int> (names_.size());
        data.current = current;
        data.hasCurrent = false;   // ADD SOURCE / SELECT TARGET: a command list, no row is current
        data.headerBack = headerBack;
        data.allRowsOpenLevel = ! picking && group < 0;
    }

private:
    static constexpr int kOffered = 8;
    std::vector<const char*> names_;
    std::vector<int> targets_;   // the targets of the rows shown
    std::vector<std::string> sourceText_;
    int sourceIds_[kOffered] = {}, sourceCount_ = 0;
};
}
