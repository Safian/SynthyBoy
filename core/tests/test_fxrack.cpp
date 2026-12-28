// SynthyBoy - core tests: the rack lists of the effect chain and their edits (fx_rack.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/fx_rack.h"
#include "synthyboy/modulation.h"
#include "synthyboy/state.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
std::vector<FxRackItem> listOf (const ParamValues& v, int rack)
{
    return fxRacks (v.plain).rack[static_cast<size_t> (rack)];
}

std::vector<FxWrite> applyTo (ParamValues& v, const std::vector<FxWrite>& writes)
{
    fxApply (v.plain, writes);
    return writes;
}

/** Every slot with a type is in exactly one rack, every splitter that is on in exactly one, nothing else anywhere. */
bool consistent (const ParamValues& v)
{
    const FxRacks racks = fxRacks (v.plain);
    std::set<int> splitters, slots;
    for (int r = 0; r < kNumFxRacks; ++r)
        for (const FxRackItem& item : racks.rack[static_cast<size_t> (r)])
        {
            if (item.pool)
            {
                if (! slots.insert (item.index).second || static_cast<int> (std::lround (v.plain[fxInstanceKeys (item.index).type])) == kFxTypeNone)
                    return false;
            }
            else if (! splitters.insert (item.index).second || ! fxItemOn (v.plain, item))
                return false;
        }
    int used = 0;
    for (int s = 0; s < kNumFxInstances; ++s)
        used += static_cast<int> (std::lround (v.plain[fxInstanceKeys (s).type])) != kFxTypeNone ? 1 : 0;
    return static_cast<int> (slots.size()) == used;
}
} // namespace

TEST (fxrack_the_default_racks_are_empty_and_a_splitter_is_listed_while_it_is_on)
{
    ParamValues v = ParamValues::defaults();
    for (int r = 0; r < kNumFxRacks; ++r)
        CHECK (listOf (v, r).empty());
    CHECK_EQ (fxFirstFreeSlot (v.plain), 0);
    CHECK (consistent (v));
    CHECK (std::string (fxItemName (v.plain, { false, 0 })) == "Splitter L/H");
    CHECK_EQ (fxItemType (v.plain, { false, 0 }), static_cast<int> (kFxTypeNone));
    std::vector<FxWrite> w;
    CHECK (fxMove (v.plain, { false, 0 }, 7, 0, w)); // a splitter stays in the buses
    fxSetOn (v.plain, { false, 0 }, true, w);
    applyTo (v, w);
    CHECK (listOf (v, 2).size() == 1 && listOf (v, 2)[0] == (FxRackItem { false, 0 }));
    CHECK (consistent (v));
}

TEST (fxrack_add_fills_the_first_free_slot_at_the_end_of_the_rack_until_the_pool_is_full)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    const int first = fxAddModule (v.plain, kFxTypeDelay, 1, w);
    CHECK_EQ (first, 0);
    applyTo (v, w);
    CHECK_EQ (static_cast<int> (v.plain[fxInstanceKeys (0).type]), static_cast<int> (kFxTypeDelay));
    CHECK_EQ (v.plain[fxInstanceKeys (0).on], 1.0f);
    CHECK_EQ (v.plain[fxInstanceKeys (0).rack], 1.0f);
    float defaults[kFxInstanceParams];
    fxInstanceDefaults (kFxTypeDelay, defaults);
    for (int p = 0; p < kFxInstanceParams; ++p)
        CHECK_EQ (v.plain[fxInstanceKeys (0).p[p]], defaults[p]);
    CHECK_EQ (listOf (v, 1).size(), static_cast<size_t> (1));
    CHECK (listOf (v, 1)[0] == (FxRackItem { true, 0 }));

    // the second one in the same rack comes behind it, a third goes to Main
    w.clear();
    CHECK_EQ (fxAddModule (v.plain, kFxTypeChorus, 1, w), 1);
    applyTo (v, w);
    w.clear();
    CHECK_EQ (fxAddModule (v.plain, kFxTypeReverb, 0, w), 2);
    applyTo (v, w);
    CHECK (listOf (v, 1)[0] == (FxRackItem { true, 0 }) && listOf (v, 1)[1] == (FxRackItem { true, 1 }));
    CHECK (listOf (v, 0).back() == (FxRackItem { true, 2 }));
    CHECK (consistent (v));

    // fill the pool; one more is refused and writes nothing
    for (int i = 3; i < kNumFxInstances; ++i)
    {
        w.clear();
        CHECK_EQ (fxAddModule (v.plain, kFxTypeUtility, 2, w), i);
        applyTo (v, w);
    }
    CHECK_EQ (fxFirstFreeSlot (v.plain), -1);
    w.clear();
    CHECK_EQ (fxAddModule (v.plain, kFxTypeUtility, 0, w), -1);
    CHECK (w.empty());
    CHECK_EQ (listOf (v, 2).size(), static_cast<size_t> (kNumFxInstances - 3));
    for (size_t i = 1; i < listOf (v, 2).size(); ++i)   // in the order they were added
        CHECK_EQ (listOf (v, 2)[i].index, static_cast<int> (i) + 3);
    CHECK (consistent (v));

    // types that the pool does not have
    w.clear();
    CHECK_EQ (fxAddModule (ParamValues::defaults().plain, kFxTypeNone, 0, w), -1);
    CHECK_EQ (fxAddModule (ParamValues::defaults().plain, kNumFxInstanceTypes, 0, w), -1);
}

TEST (fxrack_remove_gives_the_slot_back_at_its_defaults)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    fxAddModule (v.plain, kFxTypeBode, 2, w);
    applyTo (v, w);
    v.plain[fxInstanceKeys (0).p[3]] = 0.77f;
    w.clear();
    CHECK (fxRemoveSlot (v.plain, 0, w));
    applyTo (v, w);
    const ParamValues defaults = ParamValues::defaults();
    for (int i = fxInstanceKeys (0).type; i <= fxInstanceKeys (0).p[kFxInstanceParams - 1]; ++i)
        CHECK_EQ (v.plain[i], defaults.plain[i]);
    CHECK (listOf (v, 2).empty());
    w.clear();
    CHECK (! fxRemoveSlot (v.plain, 0, w)); // already empty
    CHECK (! fxRemoveSlot (v.plain, 16, w));
}

TEST (fxrack_pool_lifecycle_clears_only_routes_to_the_released_or_reused_slot)
{
    ParamValues v = ParamValues::defaults();
    const ParamValues defaults = ParamValues::defaults();
    std::vector<FxWrite> w;
    CHECK_EQ (fxAddModule (v.plain, kFxTypeDelay, 1, w), 0);
    applyTo (v, w); w.clear();
    CHECK_EQ (fxAddModule (v.plain, kFxTypeChorus, 2, w), 1);
    applyTo (v, w); w.clear();
    const auto setRoute = [&] (int row, int slot, int param)
    {
        const auto route = modSlotParams (row);
        for (int p : route.indices())
            v.plain[p] = paramTable()[p].max;
        v.plain[route.destination] = static_cast<float> (modDestinationChoiceOf (fxInstanceKeys (slot).p[param]));
        CHECK (v.plain[route.destination] > 0.0f);
    };
    const auto checkCleared = [&] (int row)
    {
        for (int p : modSlotParams (row).indices())
            CHECK_EQ (v.plain[p], defaults.plain[p]);
    };
    setRoute (0, 0, 0);
    setRoute (63, 0, kFxInstanceParams - 1); // also bypassed/unused generic parameter
    setRoute (1, 1, 0);
    const auto other = modSlotParams (1);
    const float otherTarget = v.plain[other.destination];
    fxSetOn (v.plain, { true, 0 }, false, w);
    applyTo (v, w); w.clear();
    CHECK (v.plain[modSlotParams (0).destination] > 0.0f);
    CHECK (fxMove (v.plain, { true, 0 }, 0, 0, w));
    applyTo (v, w); w.clear();
    CHECK (v.plain[modSlotParams (0).destination] > 0.0f);
    CHECK (fxRemoveSlot (v.plain, 0, w));
    applyTo (v, w); w.clear();
    checkCleared (0); checkCleared (63);
    CHECK_EQ (v.plain[other.destination], otherTarget);
    CHECK_EQ (v.plain[other.source], paramTable()[other.source].max);

    // Empty slot may already have a stale route loaded from state.
    setRoute (2, 0, 2);
    CHECK_EQ (fxAddModule (v.plain, kFxTypeReverb, 1, w), 0);
    applyTo (v, w); w.clear();
    checkCleared (2);
    CHECK_EQ (v.plain[other.destination], otherTarget);
    setRoute (3, 0, 3);
    CHECK_EQ (fxClearRack (v.plain, 1, w), 1);
    applyTo (v, w); w.clear();
    checkCleared (3);
    setRoute (4, 0, 4);
    CHECK_EQ (fxDuplicate (v.plain, { true, 1 }, w), 0);
    applyTo (v, w);
    checkCleared (4);
    CHECK_EQ (v.plain[other.destination], otherTarget);
}

TEST (fxrack_duplicate_copies_a_slot_behind_the_original)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    fxAddModule (v.plain, kFxTypeReverb, 1, w);
    applyTo (v, w);
    w.clear();
    fxAddModule (v.plain, kFxTypeEq, 1, w);
    applyTo (v, w);
    v.plain[fxInstanceKeys (0).p[2]] = 0.77f;
    w.clear();
    CHECK_EQ (fxDuplicate (v.plain, { true, 0 }, w), 2);
    applyTo (v, w);
    CHECK (listOf (v, 1).size() == 3 && listOf (v, 1)[1] == (FxRackItem { true, 2 }));
    for (int p = 0; p < kFxInstanceParams; ++p)
        CHECK_EQ (v.plain[fxInstanceKeys (2).p[p]], v.plain[fxInstanceKeys (0).p[p]]);
    // a splitter cannot be duplicated, nor can an empty slot
    w.clear();
    CHECK_EQ (fxDuplicate (v.plain, { false, 0 }, w), -1);
    CHECK_EQ (fxDuplicate (v.plain, { true, 9 }, w), -1);
    CHECK (w.empty());
    CHECK (consistent (v));
}

TEST (fxrack_move_reorders_within_a_rack_and_between_racks)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    for (const int type : { kFxTypeDelay, kFxTypeChorus, kFxTypeReverb })
    {
        w.clear();
        fxAddModule (v.plain, type, 0, w);
        applyTo (v, w);
    }
    w.clear();
    CHECK (fxMove (v.plain, { true, 2 }, 0, 0, w));
    applyTo (v, w);
    CHECK (listOf (v, 0) == (std::vector<FxRackItem> { { true, 2 }, { true, 0 }, { true, 1 } }));
    // a splitter between two slots
    w.clear();
    CHECK (fxMove (v.plain, { false, 1 }, 0, 2, w));
    fxSetOn (v.plain, { false, 1 }, true, w);
    applyTo (v, w);
    CHECK (listOf (v, 0) == (std::vector<FxRackItem> { { true, 2 }, { true, 0 }, { false, 1 }, { true, 1 } }));
    // a slot into a band of it and into a bus
    w.clear();
    CHECK (fxMove (v.plain, { true, 1 }, 6, 0, w));
    applyTo (v, w);
    CHECK_EQ (fxItemRack (v.plain, { true, 1 }), 6);
    w.clear();
    CHECK (fxMove (v.plain, { true, 0 }, 1, 0, w));
    applyTo (v, w);
    CHECK (listOf (v, 1) == (std::vector<FxRackItem> { { true, 0 } }));
    // a move to where it is changes nothing
    w.clear();
    CHECK (! fxMove (v.plain, { true, 0 }, 1, 0, w));
    CHECK (w.empty());
    CHECK (consistent (v));
}

TEST (fxrack_random_edits_always_give_the_lists_that_were_asked_for)
{
    sbtest::Rng rng (2026);
    ParamValues v = ParamValues::defaults();
    // the model: the three lists kept by hand, the edits applied to them and compared with what the keys say
    std::array<std::vector<FxRackItem>, kNumFxRacks> model;
    for (int step = 0; step < 4000; ++step)
    {
        std::vector<FxWrite> w;
        const int op = static_cast<int> (rng.u32() % 10);
        std::vector<FxRackItem> all;
        for (const auto& list : model)
            all.insert (all.end(), list.begin(), list.end());
        const FxRackItem item = all.empty() ? FxRackItem { true, 0 } : all[rng.u32() % all.size()];
        if (op <= 1 || all.empty())
        {
            const int rack = static_cast<int> (rng.u32() % 3);
            const int slot = fxAddModule (v.plain, 1 + static_cast<int> (rng.u32() % 13), rack, w);
            if (slot >= 0)
                model[static_cast<size_t> (rack)].push_back ({ true, slot });
        }
        else if (op == 2 && item.pool)
        {
            if (fxRemoveSlot (v.plain, item.index, w))
                for (auto& list : model)
                    list.erase (std::remove (list.begin(), list.end(), item), list.end());
        }
        else if (op == 3)
        {
            const int slot = fxDuplicate (v.plain, item, w);
            if (slot >= 0)
                for (auto& list : model)
                {
                    const auto at = std::find (list.begin(), list.end(), item);
                    if (at != list.end())
                    {
                        list.insert (at + 1, FxRackItem { true, slot });
                        break;
                    }
                }
        }
        else
        {
            const int rack = static_cast<int> (rng.u32() % 3);
            // the model: remove, then insert at the index of the list without the item
            auto without = model[static_cast<size_t> (rack)];
            without.erase (std::remove (without.begin(), without.end(), item), without.end());
            const int index = static_cast<int> (rng.u32() % (without.size() + 1));
            if (fxMove (v.plain, item, rack, index, w) || true)
            {
                for (auto& list : model)
                    list.erase (std::remove (list.begin(), list.end(), item), list.end());
                model[static_cast<size_t> (rack)].insert (model[static_cast<size_t> (rack)].begin() + index, item);
            }
        }
        applyTo (v, w);
        for (int r = 0; r < kNumFxRacks; ++r)
            if (listOf (v, r) != model[static_cast<size_t> (r)])
            {
                CHECK (false);
                std::printf ("    step %d op %d: rack %d differs (%zu items, the model has %zu)\n", step, op, r, listOf (v, r).size(),
                             model[static_cast<size_t> (r)].size());
                return;
            }
        if (! consistent (v))
        {
            CHECK (false);
            std::printf ("    step %d: the racks are not consistent\n", step);
            return;
        }
        for (const auto& wr : w)
            CHECK (wr.param >= 0 && wr.param < static_cast<int> (paramCount()) && wr.value >= paramTable()[wr.param].min && wr.value <= paramTable()[wr.param].max);
    }
    CHECK (true);
}

TEST (fxrack_init_slot_keeps_type_power_rack_and_order)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    fxAddModule (v.plain, kFxTypeEq, 1, w);
    applyTo (v, w);
    const float order = v.plain[fxInstanceKeys (0).order];
    for (int p = 0; p < kFxInstanceParams; ++p)
        v.plain[fxInstanceKeys (0).p[p]] = 0.5f;
    w.clear();
    CHECK (fxInitSlot (v.plain, 0, w));
    applyTo (v, w);
    float defaults[kFxInstanceParams];
    fxInstanceDefaults (kFxTypeEq, defaults);
    for (int p = 0; p < kFxInstanceParams; ++p)
        CHECK_EQ (v.plain[fxInstanceKeys (0).p[p]], defaults[p]);
    CHECK_EQ (static_cast<int> (v.plain[fxInstanceKeys (0).type]), static_cast<int> (kFxTypeEq));
    CHECK_EQ (v.plain[fxInstanceKeys (0).on], 1.0f);
    CHECK_EQ (v.plain[fxInstanceKeys (0).rack], 1.0f);
    CHECK_EQ (v.plain[fxInstanceKeys (0).order], order);
    w.clear();
    CHECK (! fxInitSlot (v.plain, 5, w)); // an empty slot has nothing to init
}

TEST (fxrack_set_on_writes_the_power_of_a_slot)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    fxAddModule (v.plain, kFxTypeFlanger, 0, w);
    applyTo (v, w);
    w.clear();
    fxSetOn (v.plain, { true, 0 }, false, w);
    applyTo (v, w);
    CHECK (! fxItemOn (v.plain, { true, 0 }));
    w.clear();
    fxSetOn (v.plain, { true, 0 }, false, w);
    CHECK (w.empty()); // no write for no change
}

// ---- cut / copy / paste / clear a bus (classic wavetable synth manual p.158) ----------------------------------------------------------------------

namespace
{
/** Main: a chorus slot (power off), a reverb slot with a long decay and a distortion slot; Bus 1: one delay slot. */
ParamValues rackWithModules()
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    const int chorus = fxAddModule (v.plain, kFxTypeChorus, 0, w);
    applyTo (v, w);
    w.clear();
    const int reverb = fxAddModule (v.plain, kFxTypeReverb, 0, w);
    applyTo (v, w);
    w.clear();
    fxSetOn (v.plain, { true, chorus }, false, w);
    applyTo (v, w);
    w.clear();
    v.plain[fxInstanceKeys (reverb).p[2]] = 0.77f;
    const int dist = fxAddModule (v.plain, kFxTypeDistortion, 0, w);
    applyTo (v, w);
    w.clear();
    CHECK (chorus >= 0 && reverb >= 0 && dist >= 0);
    const int delay = fxAddModule (v.plain, kFxTypeDelay, 1, w);
    applyTo (v, w);
    CHECK (delay >= 0);
    return v;
}

int poolModules (const ParamValues& v, int rack)
{
    int n = 0;
    for (const FxRackItem& item : listOf (v, rack))
        n += item.pool ? 1 : 0;
    return n;
}
} // namespace

TEST (fxrack_copy_paste_moves_the_modules_of_a_bus_to_another_bus_with_their_settings)
{
    ParamValues v = rackWithModules();
    const FxRackClip clip = fxCopyRack (v.plain, 0);
    // the slots of Main in order
    CHECK_EQ (clip.entries.size(), size_t { 3 });
    CHECK_EQ (clip.entries[0].type, kFxTypeChorus);
    CHECK (! clip.entries[0].on);
    CHECK_EQ (clip.entries[1].type, kFxTypeReverb);
    CHECK_NEAR (clip.entries[1].p[2], 0.77f, 1.0e-6f);
    CHECK_EQ (clip.entries[2].type, kFxTypeDistortion);
    const int before = poolModules (v, 0);

    std::vector<FxWrite> w;
    const int pasted = fxPasteRack (v.plain, clip, 2, w);
    CHECK_EQ (pasted, 3);
    applyTo (v, w);
    CHECK (consistent (v));
    CHECK_EQ (poolModules (v, 0), before);   // a copy leaves the source
    CHECK_EQ (poolModules (v, 2), 3);
    const auto bus2 = listOf (v, 2);
    std::vector<FxRackItem> slots;
    for (const FxRackItem& item : bus2) if (item.pool) slots.push_back (item);
    CHECK_EQ (slots.size(), size_t { 3 });
    CHECK_EQ (fxItemType (v.plain, slots[0]), kFxTypeChorus);
    CHECK (! fxItemOn (v.plain, slots[0]));
    CHECK_EQ (fxItemType (v.plain, slots[1]), kFxTypeReverb);
    CHECK_NEAR (v.plain[fxInstanceKeys (slots[1].index).p[2]], 0.77f, 1.0e-6f);
    CHECK_EQ (fxItemType (v.plain, slots[2]), kFxTypeDistortion);
    // a paste behind what is there: the pasted modules come after the old ones
    w.clear();
    CHECK_EQ (fxPasteRack (v.plain, clip, 2, w), 3);
    applyTo (v, w);
    CHECK (consistent (v));
    CHECK_EQ (poolModules (v, 2), 6);
}

TEST (fxrack_cut_and_clear_remove_the_modules_of_the_bus)
{
    ParamValues v = rackWithModules();
    std::vector<FxWrite> w;
    const FxRackClip clip = fxCopyRack (v.plain, 0);
    CHECK_EQ (clip.entries.size(), size_t { 3 });
    CHECK_EQ (fxClearRack (v.plain, 0, w), 3);
    applyTo (v, w);
    CHECK (consistent (v));
    CHECK_EQ (poolModules (v, 0), 0);
    CHECK (fxCopyRack (v.plain, 0).empty());
    CHECK_EQ (poolModules (v, 1), 1);   // the other buses are not touched
    w.clear();
    CHECK_EQ (fxClearRack (v.plain, 0, w), 0);   // nothing left: nothing to write
    CHECK (w.empty());
    // the clipboard of the cut goes to Bus 2 (cut + paste = move the whole bus)
    w.clear();
    CHECK_EQ (fxPasteRack (v.plain, clip, 2, w), 3);
    applyTo (v, w);
    CHECK (consistent (v));
    CHECK_EQ (poolModules (v, 2), 3);
}

TEST (fxrack_paste_stops_when_the_pool_is_full_and_ignores_the_splitter_racks)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    for (int i = 0; i < kNumFxInstances - 2; ++i)
    {
        w.clear();
        CHECK (fxAddModule (v.plain, kFxTypeEq, 1, w) >= 0);
        applyTo (v, w);
    }
    const FxRackClip clip = fxCopyRack (v.plain, 1);
    CHECK_EQ (clip.entries.size(), static_cast<size_t> (kNumFxInstances - 2));
    w.clear();
    CHECK_EQ (fxPasteRack (v.plain, clip, 0, w), 2);   // two free slots: the rest is left out
    applyTo (v, w);
    CHECK (consistent (v));
    CHECK_EQ (fxFirstFreeSlot (v.plain), -1);
    w.clear();
    CHECK_EQ (fxPasteRack (v.plain, clip, 0, w), 0);
    CHECK (w.empty());
    // the racks of the splitter bands are not buses
    CHECK (fxCopyRack (v.plain, 5).empty());
    CHECK_EQ (fxClearRack (v.plain, 5, w), 0);
    CHECK_EQ (fxPasteRack (v.plain, clip, 5, w), 0);
}

// Every slot in one rack, all on, moved while they run: the engine's lists hold them all and each one is heard.
TEST (fxrack_engine_runs_every_slot_in_one_rack)
{
    ParamValues v = ParamValues::defaults();
    std::vector<FxWrite> w;
    for (int i = 0; i < kNumFxInstances; ++i)
    {
        w.clear();
        CHECK_EQ (fxAddModule (v.plain, kFxTypeUtility, 0, w), i);
        fxApply (v.plain, w);
    }
    auto e = createEngine();
    e->prepare (48000.0, 64, qualityForTier (Tier::high));
    for (size_t i = 0; i < kParamCount; ++i)
        e->setParam (paramTable()[i].id, v.plain[i]);
    const Event on = sbtest::noteOn (0, 60);
    std::vector<float> l (4800), r (4800);
    const auto level = [&] (const Event* events, int count)
    {
        double sum = 0.0;
        for (size_t at = 0; at + 64 <= l.size(); at += 64)
            e->process (at == 0 ? events : nullptr, at == 0 ? count : 0, l.data() + at, r.data() + at, 64);
        for (size_t i = l.size() / 2; i < l.size(); ++i)
            sum += static_cast<double> (l[i]) * l[i];
        return sum;
    };
    CHECK (level (&on, 1) > 1.0e-4);
    e->setParam (paramTable()[fxInstanceKeys (kNumFxInstances - 1).order].id, 0.0f); // the last one to the front
    const double open = level (nullptr, 0);
    CHECK (open > 1.0e-4);
    int number = -1; // its Level closed: only the slow tail of the filters behind it is left
    number = fxSchemaNumber (kFxTypeUtility, "utility.level");
    CHECK (number >= 0);
    e->setParam (paramTable()[fxInstanceKeys (kNumFxInstances - 1).p[number]].id, 0.0f);
    level (nullptr, 0);
    CHECK (level (nullptr, 0) < 1.0e-3 * open);
}
