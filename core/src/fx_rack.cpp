// SynthyBoy - core: the racks of the effect chain as lists of modules, and the edits of those lists (see fx_rack.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/fx_rack.h"
#include "synthyboy/modulation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>

namespace synthyboy
{
namespace
{
constexpr const char* kSplitterPrefix[kNumFxSplitters] = { "splitter_lh", "splitter_lmh", "splitter_ms" };
constexpr const char* kSplitterName[kNumFxSplitters] = { "Splitter L/H", "Splitter L/M/H", "Splitter M/S" };

struct Tables
{
    int on[kNumFxSplitters];
    int rack[kNumFxSplitters];
    int order[kNumFxSplitters];
    Tables()
    {
        const auto find = [] (const std::string& key) { const ParamInfo* info = findParamByKey (key.c_str()); return info != nullptr ? findParamIndex (info->id) : -1; };
        for (int s = 0; s < kNumFxSplitters; ++s)
        {
            on[s] = find (std::string (kSplitterPrefix[s]) + ".on");
            rack[s] = find (std::string (kSplitterPrefix[s]) + ".rack");
            order[s] = find (std::string (kSplitterPrefix[s]) + ".order");
        }
    }
};

const Tables& tables() noexcept
{
    static const Tables t;
    return t;
}

inline int safeRound (float v) noexcept
{
    return std::isfinite (v) ? static_cast<int> (std::lround (std::clamp (v, -1.0e6f, 1.0e6f))) : 0;
}

inline bool validItem (FxRackItem item) noexcept
{
    return item.index >= 0 && item.index < (item.pool ? kNumFxInstances : kNumFxSplitters);
}

int splitterRack (const float* plain, int splitter) noexcept
{
    const int rack = safeRound (plain[tables().rack[splitter]]);
    return rack >= 0 && rack < kNumBusRacks ? rack : 0; // a splitter cannot sit in the band of another splitter (the engine does the same)
}

int orderIndex (FxRackItem item) noexcept
{
    return item.pool ? fxInstanceKeys (item.index).order : tables().order[item.index];
}

struct Entry
{
    int key, kind, index;
    bool operator< (const Entry& o) const noexcept
    {
        if (key != o.key)
            return key < o.key;
        if (kind != o.kind)
            return kind < o.kind; // a splitter before a slot on a tie
        return index < o.index;
    }
};

void push (std::vector<FxWrite>& writes, const float* plain, int param, float value)
{
    if (param >= 0 && plain[param] != value)
        writes.push_back ({ param, value });
}

/** Pool destinations identify a slot and parameter index, not an effect type.
    Retire every route to that slot before releasing or reusing its identity. */
void clearSlotModulations (const float* plain, const FxInstanceKeys& keys, std::vector<FxWrite>& writes)
{
    for (int route = 0; route < kNumModSlots; ++route)
    {
        const auto params = modSlotParams (route);
        if (params.destination < 0)
            continue;
        const int choice = safeRound (plain[params.destination]);
        const int target = choice > 0 ? modDestinationParamIndex (static_cast<size_t> (choice)) : -1;
        if (target < 0 || std::find (std::begin (keys.p), std::end (keys.p), target) == std::end (keys.p))
            continue;
        for (int param : params.indices())
            if (param >= 0)
                push (writes, plain, param, paramTable()[param].def);
    }
}

/** Writes the orders of one rack list, in steps of kFxOrderStep. */
void placeList (const float* plain, const std::vector<FxRackItem>& list, std::vector<FxWrite>& writes)
{
    int key = 0;
    for (const FxRackItem& item : list)
    {
        key = std::min (kFxOrderMax, key + kFxOrderStep);
        push (writes, plain, orderIndex (item), static_cast<float> (key));
    }
}
} // namespace

bool FxRacks::find (FxRackItem item, int& rackOut, int& indexOut) const noexcept
{
    for (int r = 0; r < kNumFxRacks; ++r)
        for (size_t i = 0; i < rack[static_cast<size_t> (r)].size(); ++i)
            if (rack[static_cast<size_t> (r)][i] == item)
            {
                rackOut = r;
                indexOut = static_cast<int> (i);
                return true;
            }
    return false;
}

const std::array<int, 3 * kNumFxSplitters + 4 * kNumFxInstances>& fxRackStructureIndices() noexcept
{
    static const auto indices = []
    {
        std::array<int, 3 * kNumFxSplitters + 4 * kNumFxInstances> result;
        auto next = result.begin();
        const auto& splitters = tables();
        for (int s = 0; s < kNumFxSplitters; ++s)
            for (int index : { splitters.on[s], splitters.rack[s], splitters.order[s] })
                *next++ = index;
        for (int slot = 0; slot < kNumFxInstances; ++slot)
        {
            const FxInstanceKeys& keys = fxInstanceKeys (slot);
            for (int index : { keys.type, keys.on, keys.rack, keys.order })
                *next++ = index;
        }
        return result;
    }();
    return indices;
}

FxRacks fxRacks (const float* plain) noexcept
{
    FxRacks out;
    if (plain == nullptr)
        return out;
    std::array<std::vector<Entry>, kNumFxRacks> entries;
    for (int s = 0; s < kNumFxSplitters; ++s)
        if (plain[tables().on[s]] > 0.5f)
            entries[static_cast<size_t> (splitterRack (plain, s))].push_back ({ safeRound (plain[tables().order[s]]), 0, s });
    for (int s = 0; s < kNumFxInstances; ++s)
    {
        const FxInstanceKeys& k = fxInstanceKeys (s);
        if (k.type < 0 || safeRound (plain[k.type]) == kFxTypeNone)
            continue;
        const int rack = std::clamp (safeRound (plain[k.rack]), 0, kNumFxRacks - 1);
        entries[static_cast<size_t> (rack)].push_back ({ safeRound (plain[k.order]), 1, s });
    }
    for (int r = 0; r < kNumFxRacks; ++r)
    {
        auto& list = entries[static_cast<size_t> (r)];
        std::sort (list.begin(), list.end());
        for (const Entry& e : list)
            out.rack[static_cast<size_t> (r)].push_back ({ e.kind == 1, e.index });
    }
    return out;
}

int fxItemRack (const float* plain, FxRackItem item) noexcept
{
    if (plain == nullptr || ! validItem (item))
        return 0;
    if (item.pool)
        return std::clamp (safeRound (plain[fxInstanceKeys (item.index).rack]), 0, kNumFxRacks - 1);
    return splitterRack (plain, item.index);
}

bool fxItemOn (const float* plain, FxRackItem item) noexcept
{
    if (plain == nullptr || ! validItem (item))
        return false;
    const int idx = item.pool ? fxInstanceKeys (item.index).on : tables().on[item.index];
    return idx >= 0 && plain[idx] > 0.5f;
}

int fxItemType (const float* plain, FxRackItem item) noexcept
{
    if (plain == nullptr || ! validItem (item))
        return kFxTypeNone;
    if (! item.pool)
        return kFxTypeNone;
    return std::clamp (safeRound (plain[fxInstanceKeys (item.index).type]), 0, kNumFxInstanceTypes - 1);
}

const char* fxItemName (const float* plain, FxRackItem item) noexcept
{
    if (! validItem (item))
        return "None";
    return item.pool ? fxTypeName (fxItemType (plain, item)) : kSplitterName[item.index];
}

int fxFirstFreeSlot (const float* plain) noexcept
{
    if (plain == nullptr)
        return -1;
    for (int s = 0; s < kNumFxInstances; ++s)
    {
        const int idx = fxInstanceKeys (s).type;
        if (idx >= 0 && safeRound (plain[idx]) == kFxTypeNone)
            return s;
    }
    return -1;
}

int fxAddModule (const float* plain, int type, int rack, std::vector<FxWrite>& writes)
{
    if (type <= kFxTypeNone || type >= kNumFxInstanceTypes)
        return -1;
    const int slot = fxFirstFreeSlot (plain);
    if (slot < 0)
        return -1;
    rack = std::clamp (rack, 0, kNumFxRacks - 1);
    const FxInstanceKeys& k = fxInstanceKeys (slot);
    clearSlotModulations (plain, k, writes);
    push (writes, plain, k.type, static_cast<float> (type));
    push (writes, plain, k.on, 1.0f);
    push (writes, plain, k.rack, static_cast<float> (rack));
    float defaults[kFxInstanceParams];
    fxInstanceDefaults (type, defaults);
    for (int p = 0; p < kFxInstanceParams; ++p)
        push (writes, plain, k.p[p], defaults[p]);
    auto list = fxRacks (plain).rack[static_cast<size_t> (rack)];
    list.push_back ({ true, slot });
    placeList (plain, list, writes);
    return slot;
}

bool fxRemoveSlot (const float* plain, int slot, std::vector<FxWrite>& writes)
{
    if (slot < 0 || slot >= kNumFxInstances)
        return false;
    const FxInstanceKeys& k = fxInstanceKeys (slot);
    if (static_cast<int> (std::lround (plain[k.type])) == kFxTypeNone)
        return false;
    clearSlotModulations (plain, k, writes);
    for (const int index : { k.type, k.on, k.rack, k.order })
        push (writes, plain, index, paramTable()[index].def);
    for (int p = 0; p < kFxInstanceParams; ++p)
        push (writes, plain, k.p[p], paramTable()[k.p[p]].def);
    return true;
}

int fxDuplicate (const float* plain, FxRackItem item, std::vector<FxWrite>& writes)
{
    const int type = fxItemType (plain, item);
    if (type == kFxTypeNone)
        return -1;
    const int slot = fxFirstFreeSlot (plain);
    if (slot < 0)
        return -1;
    const FxInstanceKeys& k = fxInstanceKeys (slot);
    clearSlotModulations (plain, k, writes);
    const int rack = fxItemRack (plain, item);
    push (writes, plain, k.type, static_cast<float> (type));
    push (writes, plain, k.on, fxItemOn (plain, item) ? 1.0f : 0.0f);
    push (writes, plain, k.rack, static_cast<float> (rack));
    for (int p = 0; p < kFxInstanceParams; ++p)
        push (writes, plain, k.p[p], plain[fxInstanceKeys (item.index).p[p]]);
    // right behind the original when it is in the same rack, else at the end of the rack
    auto list = fxRacks (plain).rack[static_cast<size_t> (rack)];
    const auto at = std::find (list.begin(), list.end(), item);
    list.insert (at != list.end() ? at + 1 : list.end(), FxRackItem { true, slot });
    placeList (plain, list, writes);
    return slot;
}

bool fxMove (const float* plain, FxRackItem item, int rack, int index, std::vector<FxWrite>& writes)
{
    if (plain == nullptr || ! validItem (item))
        return false;
    // a splitter can only sit in a bus (0 .. 2), a slot in a band rack (3 .. 9) too
    rack = std::clamp (rack, 0, item.pool ? kNumFxRacks - 1 : kNumBusRacks - 1);
    const FxRacks racks = fxRacks (plain);
    int fromRack = -1, fromIndex = -1;
    if (! racks.find (item, fromRack, fromIndex) && item.pool)
        return false; // a slot without a type
    auto list = racks.rack[static_cast<size_t> (rack)];
    if (fromRack == rack)
        list.erase (list.begin() + fromIndex);
    index = std::clamp (index, 0, static_cast<int> (list.size()));
    if (fromRack == rack && index == fromIndex)
        return false;
    list.insert (list.begin() + index, item);

    push (writes, plain, item.pool ? fxInstanceKeys (item.index).rack : tables().rack[item.index], static_cast<float> (rack));
    placeList (plain, list, writes);
    return ! writes.empty();
}

void fxSetOn (const float* plain, FxRackItem item, bool on, std::vector<FxWrite>& writes)
{
    if (plain == nullptr || ! validItem (item))
        return;
    push (writes, plain, item.pool ? fxInstanceKeys (item.index).on : tables().on[item.index], on ? 1.0f : 0.0f);
}

bool fxInitSlot (const float* plain, int slot, std::vector<FxWrite>& writes)
{
    if (slot < 0 || slot >= kNumFxInstances)
        return false;
    const FxInstanceKeys& k = fxInstanceKeys (slot);
    const int type = static_cast<int> (std::lround (plain[k.type]));
    if (type == kFxTypeNone)
        return false;
    float defaults[kFxInstanceParams];
    fxInstanceDefaults (type, defaults);
    for (int p = 0; p < kFxInstanceParams; ++p)
        push (writes, plain, k.p[p], defaults[p]);
    return true;
}

void fxNormalise (const float* plain, std::vector<FxWrite>& writes)
{
    const FxRacks racks = fxRacks (plain);
    for (int r = 0; r < kNumFxRacks; ++r)
        placeList (plain, racks.rack[static_cast<size_t> (r)], writes);
}

FxRackClip fxCopyRack (const float* plain, int rack)
{
    FxRackClip clip;
    if (rack < 0 || rack >= kNumFxRacks)
        return clip;
    const FxRacks racks = fxRacks (plain);
    for (const FxRackItem& item : racks.rack[static_cast<size_t> (rack)])
    {
        const int type = fxItemType (plain, item);
        if (type <= kFxTypeNone || type >= kNumFxInstanceTypes)
            continue; // a splitter
        FxRackClip::Entry e;
        e.type = type;
        e.on = fxItemOn (plain, item);
        for (int p = 0; p < kFxInstanceParams; ++p)
            e.p[p] = plain[fxInstanceKeys (item.index).p[p]];
        clip.entries.push_back (e);
    }
    return clip;
}

int fxClearRack (const float* plain, int rack, std::vector<FxWrite>& writes)
{
    if (rack < 0 || rack >= kNumFxRacks)
        return 0;
    int removed = 0;
    const FxRacks racks = fxRacks (plain);
    for (const FxRackItem& item : racks.rack[static_cast<size_t> (rack)])
    {
        if (item.pool)
            removed += fxRemoveSlot (plain, item.index, writes) ? 1 : 0;
    }
    return removed;
}

int fxPasteRack (const float* plain, const FxRackClip& clip, int rack, std::vector<FxWrite>& writes)
{
    if (rack < 0 || rack >= kNumFxRacks)
        return 0;
    // every module is added to the state the earlier ones left: the next free slot, the end of the rack
    std::vector<float> state (plain, plain + paramCount());
    int pasted = 0;
    for (const FxRackClip::Entry& e : clip.entries)
    {
        std::vector<FxWrite> step;
        const int slot = fxAddModule (state.data(), e.type, rack, step);
        if (slot < 0)
            break; // the pool is full
        fxApply (state.data(), step);
        const FxInstanceKeys& k = fxInstanceKeys (slot);
        step.clear();
        push (step, state.data(), k.on, e.on ? 1.0f : 0.0f);
        for (int p = 0; p < kFxInstanceParams; ++p)
            push (step, state.data(), k.p[p], e.p[p]);
        fxApply (state.data(), step);
        ++pasted;
    }
    // the writes that make `plain` into `state`
    for (size_t i = 0; i < state.size(); ++i)
        if (state[i] != plain[i])
            writes.push_back ({ static_cast<int> (i), state[i] });
    return pasted;
}

void fxApply (float* plain, const std::vector<FxWrite>& writes) noexcept
{
    if (plain == nullptr)
        return;
    const size_t limit = paramCount();
    for (const FxWrite& w : writes)
        if (w.param >= 0 && static_cast<size_t> (w.param) < limit)
            plain[w.param] = w.value;
}
} // namespace synthyboy
