// SynthyBoy - core: the racks of the effect chain as lists of modules, and the edits of those lists.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Pure functions on the plain values of the parameters (indexed like paramTable()): they read the racks as the engine builds them (the slots of the pool
// and the splitters that are on, by their order values) and turn an edit (add, remove, duplicate, move, bypass) into the list of parameter
// writes that makes it. The UI applies the writes through the host parameters, the tests apply them to a ParamValues; both use the same code.
#pragma once

#include <array>
#include <vector>

#include "fx_types.h"
#include "params.h"

namespace synthyboy
{
/** Number of racks of the chain: Main, Bus 1, Bus 2, then the bands of the three splitters. */
constexpr int kNumFxRacks = 10;
/** The racks that are a bus (Main, Bus 1, Bus 2): a splitter can only sit in one of these. */
constexpr int kNumBusRacks = 3;

/** One item of a rack: a slot of the pool (pool == true, index 0 .. kNumFxInstances - 1) or a splitter (pool == false, index 0 L/H, 1 L/M/H, 2 M/S). */
struct FxRackItem
{
    bool pool = true;
    int index = 0;
    bool operator== (const FxRackItem& o) const noexcept { return pool == o.pool && index == o.index; }
    bool operator!= (const FxRackItem& o) const noexcept { return ! (*this == o); }
};

/** The items of every rack in processing order: a slot while its type is not none, a splitter while it is on. */
struct FxRacks
{
    std::array<std::vector<FxRackItem>, kNumFxRacks> rack;

    /** The rack and index in it of an item, or false. */
    bool find (FxRackItem item, int& rackOut, int& indexOut) const noexcept;
};

/** Parameter table indices needed for rack membership, order, power and pool type. Individual effect controls are separate. */
const std::array<int, 3 * kNumFxSplitters + 4 * kNumFxInstances>& fxRackStructureIndices() noexcept;

/** plain: the values of all parameters, indexed like paramTable() (ParamValues::plain). */
FxRacks fxRacks (const float* plain) noexcept;

/** Rack (0 .. 9) an item is in; a splitter sits in a bus (0 .. 2). */
int fxItemRack (const float* plain, FxRackItem item) noexcept;
/** The power of the item (its on switch). */
bool fxItemOn (const float* plain, FxRackItem item) noexcept;
/** The type of the item: kFxType* of a slot; none for a slot without a type and for a splitter. */
int fxItemType (const float* plain, FxRackItem item) noexcept;
/** "Chorus", "Reverb" ... the name of the type (the number of a slot is not part of it), or of the splitter. */
const char* fxItemName (const float* plain, FxRackItem item) noexcept;

/** A parameter write: table index and plain value. */
struct FxWrite
{
    int param;
    float value;
};

/** The first slot without a module, or -1 if the pool is full. */
int fxFirstFreeSlot (const float* plain) noexcept;

/** Adds a module of `type` to `rack` (0 .. 9) at the end of it, in the first free slot; fills the writes of the slot (type, on, rack, order and the default
    parameters of the type), clearing stale modulation routes to the free slot. Returns the slot, or -1 (pool full, type not allowed: nothing is written). */
int fxAddModule (const float* plain, int type, int rack, std::vector<FxWrite>& writes);
/** Removes the module of a slot: the slot and all modulation routes targeting it are back at their defaults. False for a slot that has no module. */
bool fxRemoveSlot (const float* plain, int slot, std::vector<FxWrite>& writes);
/** Copies the slot (the parameters, the power, the rack) into the first free slot, right behind the original, without inheriting modulation routes. Returns the slot, or -1 (pool full, or a
    splitter). */
int fxDuplicate (const float* plain, FxRackItem item, std::vector<FxWrite>& writes);
/** Moves an item to `rack` (0 .. 9, a splitter 0 .. 2; clamped) at index `index` of that rack's list (counted without the item;
    clamped). Renumbers the orders of the rack so that the list comes out as asked. A splitter that is off (in no list) can be placed too: the caller switches it on in the same
    set of writes. False if nothing changes. */
bool fxMove (const float* plain, FxRackItem item, int rack, int index, std::vector<FxWrite>& writes);
/** The power of an item. */
void fxSetOn (const float* plain, FxRackItem item, bool on, std::vector<FxWrite>& writes);
/** The parameters of a slot back to the defaults of its type (type, power, rack and order stay): the Init of the module sheet. */
bool fxInitSlot (const float* plain, int slot, std::vector<FxWrite>& writes);

/** Gives the items of every rack distinct orders in the order the engine would process them (after a paste or a swap of slots, which copy the order of
    the other slot): nothing changes in what is played. */
void fxNormalise (const float* plain, std::vector<FxWrite>& writes);

/** The rack clipboard (classic wavetable synth manual p.158 "Cut / Copy / Paste / Clear FX Bus"): the modules of a bus as the parameters of pool slots,
    in processing order. The modulation assignments do not travel with it (a copy "without modulations"). */
struct FxRackClip
{
    struct Entry
    {
        int type = kFxTypeNone;
        bool on = true;
        float p[kFxInstanceParams] = {};   // the normalised parameters of the slot of this type
    };
    std::vector<Entry> entries;
    bool empty() const noexcept { return entries.empty(); }
};

/** Copies the slots of a rack; a splitter has no pool type and is left out. Nothing is written. */
FxRackClip fxCopyRack (const float* plain, int rack);
/** Clears a rack: its slots are removed (a splitter stays). Returns the number of slots that went. */
int fxClearRack (const float* plain, int rack, std::vector<FxWrite>& writes);
/** Pastes the clipboard at the end of a bus as new slots, as many as the pool has room for (the rest is left out). Returns the number of modules pasted. */
int fxPasteRack (const float* plain, const FxRackClip& clip, int rack, std::vector<FxWrite>& writes);

/** Applies writes to a plain value array (the tests, and the UI for its model). */
void fxApply (float* plain, const std::vector<FxWrite>& writes) noexcept;
} // namespace synthyboy
