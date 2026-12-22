// SynthyBoy - MPC unified choice list cache (`ChoiceListCache`): single canonical cached
// item tables shared across all screens and slots, avoiding redundant 1536-row rebuilds and
// duplicate list definitions.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "native_choice_list.h"

namespace synthyboy_mpc::nativeui::choicelist
{

/** Logical identity of a choice list independent of which host handle or screen opened it.
    Example: Osc A..D destination, Noise destination, Osc routing, and Play Osc Route all
    resolve to CanonicalKind::OscRouting and share one cached item table. */
enum class CanonicalKind : uint16_t
{
    Uncached = 0,
    EngineParam,       // id = engine param index
    OscRouting,        // 7 oscillator / noise destinations
    WarpType,          // id = (oscType == Spectral ? 1 : 0)
    FilterStyle,       // grouped (model -> styles) table, shared by Filter 1/2 and FX Filter
    FilterChain,       // 3 filter chain routes
    ModSourceGroup,    // 6 mod matrix source filter groups
    ModDestGroup,      // 12 mod matrix destination filter groups
    ModSource,         // id = (hasNone ? 1 : 0), context = macroNamesHash
    ModDest,           // full grouped mod destination hierarchy, context = macroNamesHash
    LfoField,          // id = lfo field, context = division sync mode
    LfoPointTarget,    // TIME / LEVEL / CURVE
    VoiceRow,          // Voice sequence rows
    VoiceStep,         // STEP 1..N
    OscType,           // 6 oscillator types
    OscUnisonCount,    // 1..N unison voices
    OscSnapRoot,       // 12 pitch classes
    OscSnapScale,      // scale names
    FxRack,            // id = rackCount
    FxAdd,             // context = offered bitmask
    FxBand,            // context = permitted band bitmask
};

struct CacheKey
{
    CanonicalKind kind = CanonicalKind::Uncached;
    int32_t id = 0;
    uint64_t context = 0;

    bool cacheable() const noexcept { return kind != CanonicalKind::Uncached; }
    bool operator== (const CacheKey& o) const noexcept
    {
        return kind == o.kind && id == o.id && context == o.context;
    }
    bool operator!= (const CacheKey& o) const noexcept { return ! (*this == o); }
};

/** Fixed-capacity LRU cache of built `ChoiceList::Items` tables and their precomputed
    signatures (with `binding` cleared in the cached template; the caller stamps per-open
    `binding` and `current` when activating a session). Display-thread owned. */
class ChoiceListCache
{
public:
    static constexpr size_t kCapacity = 24;

    struct Stats
    {
        uint64_t hits = 0;
        uint64_t misses = 0;
        uint64_t evictions = 0;
        size_t entries = 0;
    };

    struct CachedTable
    {
        std::shared_ptr<const Items> items;
        uint32_t baseSignature = 0;
    };

    /** Look up a cached list table. Returns nullptr on miss or uncacheable key. */
    const CachedTable* find (const CacheKey& key) noexcept
    {
        if (! key.cacheable())
            return nullptr;
        for (auto& slot : slots_)
        {
            if (slot.used && slot.key == key)
            {
                slot.stamp = ++clock_;
                ++stats_.hits;
                return &slot.table;
            }
        }
        ++stats_.misses;
        return nullptr;
    }

    /** Insert or update a cached list table. Returns a pointer to the stored entry. */
    const CachedTable* put (const CacheKey& key, const Items& built)
    {
        if (! key.cacheable())
            return nullptr;
        size_t target = kCapacity;
        uint64_t oldest = UINT64_MAX;
        for (size_t i = 0; i < kCapacity; ++i)
        {
            if (slots_[i].used && slots_[i].key == key)
            {
                target = i;
                break;
            }
            if (! slots_[i].used && target == kCapacity)
            {
                target = i;
            }
        }
        if (target == kCapacity)
        {
            for (size_t i = 0; i < kCapacity; ++i)
            {
                if (slots_[i].stamp < oldest)
                {
                    oldest = slots_[i].stamp;
                    target = i;
                }
            }
            ++stats_.evictions;
        }
        else if (! slots_[target].used)
        {
            ++stats_.entries;
        }

        auto copy = std::make_shared<Items> (built);
        copy->binding = 0; // cached templates are binding-agnostic
        const uint32_t sig = copy->signature();
        slots_[target].used = true;
        slots_[target].key = key;
        slots_[target].stamp = ++clock_;
        slots_[target].table.items = std::move (copy);
        slots_[target].table.baseSignature = sig;
        return &slots_[target].table;
    }

    /** Copy a cached table into `dst` and apply the caller's per-open binding. */
    static void materialize (const CachedTable& entry, Items& dst, uint64_t binding = 0) noexcept
    {
        dst = *entry.items;
        dst.binding = binding;
    }

    /** Invalidate all entries of a given kind (e.g. when macro names change). */
    void invalidateKind (CanonicalKind kind) noexcept
    {
        for (auto& slot : slots_)
        {
            if (slot.used && slot.key.kind == kind)
            {
                slot.used = false;
                slot.table.items.reset();
                slot.table.baseSignature = 0;
                if (stats_.entries > 0)
                    --stats_.entries;
            }
        }
    }

    void clear() noexcept
    {
        for (auto& slot : slots_)
        {
            slot.used = false;
            slot.table.items.reset();
            slot.table.baseSignature = 0;
        }
        stats_.entries = 0;
    }

    Stats stats() const noexcept { return stats_; }

private:
    struct Slot
    {
        bool used = false;
        CacheKey key {};
        uint64_t stamp = 0;
        CachedTable table {};
    };

    std::array<Slot, kCapacity> slots_ {};
    uint64_t clock_ = 0;
    Stats stats_ {};
};

} // namespace synthyboy_mpc::nativeui::choicelist
