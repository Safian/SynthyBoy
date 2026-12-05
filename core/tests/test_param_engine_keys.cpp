// SynthyBoy - core tests: every key of the parameter table through the engine, the modulation slot layout and the choice lists that
// must agree with each other (the table itself is checked by test_params.cpp).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <cstdio>
#include <string>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/modulation.h"
#include "synthyboy/params.h"
#include "test_engines.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
const ParamInfo& byKey (const char* key)
{
    const ParamInfo* p = findParamByKey (key);
    static const ParamInfo none {};
    return p != nullptr ? *p : none;
}

std::vector<std::string> namesOf (const char* key)
{
    std::vector<std::string> out;
    const auto& p = byKey (key);
    for (size_t i = 0; i < choiceCount (p); ++i)
        out.push_back (choiceName (p, i));
    return out;
}
} // namespace

TEST (every_key_is_stored_and_read_back_by_the_engine_and_audio_stays_finite)
{
    for (const auto& c : sbtest::engineCases())
    {
        sbtest::state().context = c.name;
        auto e = sbtest::makeEngine (c);
        CHECK (e != nullptr);
        if (e == nullptr)
            continue;

        // the engine claims only keys whose capability bits it reports (it acts on a subset of what its bits allow, engine_support.cpp, never on more)
        const auto* t = paramTable();
        for (size_t i = 0; i < paramCount(); ++i)
            CHECK (! e->supportsParam (t[i].id) || (capsCover (e->capabilities(), requiredCaps (i)) && capsCover2 (e->capabilities2(), requiredCaps2 (i))));

        // every key at random values (also the extremes, and the sources / destinations of a matrix slot): no crash, finite audio
        sbtest::Rng rng (0x4e57ull);
        for (int round = 0; round < 3; ++round)
        {
            for (size_t i = 0; i < paramCount(); ++i)
            {
                const float u = round == 0 ? 1.0f : (round == 1 ? 0.0f : static_cast<float> (rng.uniform()));
                e->setParam (t[i].id, fromNormalised (t[i], u));
                CHECK_EQ (e->getParam (t[i].id), constrainValue (t[i], fromNormalised (t[i], u))); // stored and read back
            }
            for (int k = 0; k < kNumModSlots; ++k)
            {
                const auto s = modSlotParams (k);
                e->setParam (t[s.source].id, static_cast<float> (29 + k % 10));
                e->setParam (t[s.destination].id, static_cast<float> (270 + k % 183));
            }
            const auto out = sbtest::render (*e, { sbtest::noteOn (0, 60, 0.9f), sbtest::noteOn (100, 64, 0.9f) }, 4800, 256);
            CHECK (sbtest::allFinite (out.left) && sbtest::allFinite (out.right));
        }
        sbtest::state().context = "";
    }
}

TEST (mod_slot_params_are_the_seven_keys_and_the_four_aux_keys_of_the_slot)
{
    for (int slot = 0; slot < kNumModSlots; ++slot)
    {
        const auto p = modSlotParams (slot);
        const int seven[] = { p.source, p.destination, p.amount, p.power, p.bipolar, p.stereo, p.bypass };
        for (int i : seven)
            CHECK (i >= 0 && i < static_cast<int> (paramCount()));
        // the aux keys of a slot are four consecutive table positions, slot after slot
        CHECK_EQ (p.auxInv, p.auxSource + 1);
        CHECK_EQ (p.auxPower, p.auxSource + 2);
        CHECK_EQ (p.auxOutput, p.auxSource + 3);
        if (slot > 0)
            CHECK_EQ (p.auxSource, modSlotParams (slot - 1).auxSource + 4);
        const std::string key = std::string ("mod") + (slot < 9 ? "0" : "") + std::to_string (slot + 1) + ".aux_source";
        CHECK_EQ (p.auxSource, findParamIndex (hashKey (key.c_str())));
    }
    const auto bad = modSlotParams (kNumModSlots);
    CHECK (bad.source == -1 && bad.auxSource == -1 && bad.auxOutput == -1);
    CHECK_EQ (modSlotParams (-1).auxInv, -1);
}

TEST (choice_lists_that_mirror_each_other_agree)
{
    // the second warp list of an oscillator is the first one's list
    for (const char* osc : { "osc1", "osc2", "osc3", "osc4" })
    {
        const auto a = namesOf ((std::string (osc) + ".warp.type").c_str());
        CHECK_EQ (a.size(), static_cast<size_t> (kNumWarpTypes));
        CHECK (namesOf ((std::string (osc) + ".warp2.type").c_str()) == a);
    }
    // the sixteen effect order slots list the effect types in the same order
    const auto first = namesOf ("fx.order.1");
    CHECK_EQ (first.size(), static_cast<size_t> (kNumFxSlots));
    for (int i = 1; i <= kNumFxSlots; ++i)
    {
        const std::string key = "fx.order." + std::to_string (i);
        CHECK (namesOf (key.c_str()) == first);
        CHECK_EQ (static_cast<int> (byKey (key.c_str()).max), kNumFxSlots - 1);
    }
    // the filter models and styles are one list on every filter
    CHECK (namesOf ("filter1.model") == namesOf ("filter2.model") && namesOf ("filter1.model") == namesOf ("fxfilter.model"));
    CHECK (namesOf ("filter1.style") == namesOf ("filter2.style") && namesOf ("filter1.style") == namesOf ("fxfilter.style"));
    // the source and destination choices of every matrix slot are one list
    for (int slot = 2; slot <= kNumModSlots; ++slot)
    {
        const std::string n = std::string (slot < 10 ? "0" : "") + std::to_string (slot);
        CHECK (namesOf (("mod" + n + ".source").c_str()) == namesOf ("mod01.source"));
        CHECK (namesOf (("mod" + n + ".aux_source").c_str()) == namesOf ("mod01.source"));
        CHECK (namesOf (("mod" + n + ".destination").c_str()) == namesOf ("mod01.destination"));
    }
}
