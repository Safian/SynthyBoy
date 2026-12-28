// SynthyBoy - core tests: the keys of block B22 (the pool of effect instances) and the type descriptor table
//.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <cmath>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "synthyboy/fx_rack.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/modulation.h"
#include "synthyboy/params.h"
#include "synthyboy/state.h"
#include "test_runner.h"

using namespace synthyboy;

namespace
{
int positionOf (const char* key)
{
    const ParamInfo* info = findParamByKey (key);
    return info != nullptr ? findParamIndex (info->id) : -1;
}
} // namespace

TEST (fxi_slot_keys_are_found_from_their_parameter)
{
    for (int s = 0; s < kNumFxInstances; ++s)
    {
        const FxInstanceKeys& k = fxInstanceKeys (s);
        int slot = -1, number = -2;
        CHECK (fxInstanceOfParam (static_cast<size_t> (k.type), slot, number) && slot == s && number == -1);
        for (int p = 0; p < kFxInstanceParams; ++p)
            CHECK (fxInstanceOfParam (static_cast<size_t> (k.p[p]), slot, number) && slot == s && number == p);
    }
    CHECK_EQ (fxInstanceKeys (-1).type, -1);
    CHECK_EQ (fxInstanceKeys (kNumFxInstances).p[0], -1);
    int slot = -1, number = -2;
    CHECK (! fxInstanceOfParam (static_cast<size_t> (positionOf ("master.volume")), slot, number));
}

TEST (fxi_defaults_are_neutral_and_the_names_generic)
{
    for (int s = 0; s < kNumFxInstances; ++s)
    {
        const FxInstanceKeys& k = fxInstanceKeys (s);
        const auto& type = paramTable()[k.type];
        CHECK_EQ (type.def, 0.0f);                               // no module
        CHECK_EQ (choiceCount (type), static_cast<size_t> (kNumFxInstanceTypes));
        CHECK_EQ (paramTable()[k.on].def, 0.0f);
        CHECK_EQ (paramTable()[k.rack].def, 0.0f);               // Main
        CHECK_EQ (choiceCount (paramTable()[k.rack]), static_cast<size_t> (kNumFxRacks)); // Main, the buses and the bands of the splitters
        CHECK_EQ (paramTable()[k.order].def, static_cast<float> (kFxOrderMax));
        CHECK_EQ (paramTable()[k.order].max, static_cast<float> (kFxOrderMax));
        for (int p = 0; p < kFxInstanceParams; ++p)
        {
            const auto& info = paramTable()[k.p[p]];
            CHECK_EQ (info.min, 0.0f);
            CHECK_EQ (info.max, 1.0f);
            CHECK_EQ (info.def, 0.0f);
            CHECK ((info.flags & kParamModulatable) != 0);       // modulatable when the source is (a source that is not leaves the destination unwired)
            char name[40];
            std::snprintf (name, sizeof name, "FX Slot %02d P%02d", s + 1, p + 1);
            CHECK (std::strcmp (info.name, name) == 0);
        }
    }
    // the type names are the ones of the modules
    CHECK (std::strcmp (choiceName (paramTable()[fxInstanceKeys (0).type], 0), "None") == 0);
    for (int t = 1; t < kNumFxInstanceTypes; ++t)
        CHECK (std::strcmp (choiceName (paramTable()[fxInstanceKeys (5).type], static_cast<size_t> (t)), fxTypeName (t)) == 0);
}

TEST (fxi_every_type_has_its_own_schema_keys)
{
    // all parameters of a type fit into a slot
    for (int t = 0; t < kNumFxInstanceTypes; ++t)
    {
        const FxTypeDescriptor& d = fxTypeDescriptor (t);
        if (t == 0)
            continue;
        CHECK (d.count > 0 && d.count <= kFxInstanceParams);
        std::set<std::string> seen;
        for (int k = 0; k < d.count; ++k)
        {
            const ParamInfo* source = fxInstanceSource (t, k);
            CHECK (source != nullptr);
            if (source == nullptr)
                continue;
            const std::string key = source->key;
            CHECK (seen.insert (key).second);
            CHECK (key.compare (0, std::strlen (d.prefix) + 1, std::string (d.prefix) + ".") == 0);
            CHECK_EQ (fxSchemaNumber (t, source->key), k);
        }
        for (int k = d.count; k < kFxInstanceParams; ++k)
            CHECK (fxInstanceSource (t, k) == nullptr);
    }

    // the splitters are not in the pool, an unknown type is "none"
    CHECK_EQ (fxTypeDescriptor (kNumFxInstanceTypes).count, 0);
    CHECK_EQ (fxTypeDescriptor (-3).count, 0);
}

TEST (fxi_normalisation_uses_the_parameter_info_of_the_source)
{
    for (int t = 1; t < kNumFxInstanceTypes; ++t)
    {
        float defaults[kFxInstanceParams];
        fxInstanceDefaults (t, defaults);
        const FxTypeDescriptor& d = fxTypeDescriptor (t);
        for (int k = 0; k < kFxInstanceParams; ++k)
        {
            if (k >= d.count)
            {
                CHECK_EQ (defaults[k], 0.0f);
                continue;
            }
            const ParamInfo& src = *fxInstanceSource (t, k);
            CHECK (defaults[k] >= 0.0f && defaults[k] <= 1.0f);
            // the default of the source comes back (a stepped parameter exactly, a continuous one to float precision)
            const float back = fxInstancePlain (t, k, defaults[k]);
            if (src.scale == Scale::stepped)
                CHECK_EQ (back, src.def);
            else
                CHECK (std::fabs (back - src.def) <= 1.0e-4f * std::max (1.0f, std::fabs (src.def)));
            // the whole range is reachable and monotonic
            CHECK_EQ (fxInstancePlain (t, k, 0.0f), src.min);
            CHECK_EQ (fxInstancePlain (t, k, 1.0f), src.max);
            CHECK (fxInstanceNormalise (t, k, src.max) == 1.0f && fxInstanceNormalise (t, k, src.min) == 0.0f);
        }
    }
    CHECK_EQ (fxInstancePlain (0, 0, 0.5f), 0.0f);
    CHECK_EQ (fxInstanceNormalise (3, kFxInstanceParams, 1.0f), 0.0f);
}

TEST (fxi_slots_survive_a_state_round_trip)
{
    ParamValues values = ParamValues::defaults();
    const FxInstanceKeys& k = fxInstanceKeys (3);
    values.plain[k.type] = static_cast<float> (kFxTypeReverb);
    values.plain[k.on] = 1.0f;
    values.plain[k.rack] = 2.0f;
    values.plain[k.order] = 321.0f;
    for (int p = 0; p < kFxInstanceParams; ++p)
        values.plain[k.p[p]] = 0.0123f * static_cast<float> (p + 1);
    values.plain[fxInstanceKeys (15).type] = static_cast<float> (kFxTypeConvolve);

    const std::string text = saveState (values);
    ParamValues loaded = ParamValues::defaults();
    const LoadResult result = loadState (text.data(), text.size(), loaded);
    CHECK (result.status == LoadStatus::ok);
    const ParamValues defaults = ParamValues::defaults();
    int differing = 0; // the document holds only the keys that differ from the default
    for (size_t i = 0; i < paramCount(); ++i)
    {
        if (values.plain[i] != defaults.plain[i]) ++differing;
        CHECK (std::fabs (loaded.plain[i] - values.plain[i]) <= 1.0e-6f);
    }
    CHECK_EQ (result.applied, differing);

    // a state without the keys leaves the pool empty
    ParamValues small0 = ParamValues::defaults();
    const std::string small = "{\"format\":\"synthyboy-state\",\"version\":1,\"params\":{\"master.volume\":-3}}";
    CHECK (loadState (small.data(), small.size(), small0).status == LoadStatus::ok);
    for (int s = 0; s < kNumFxInstances; ++s)
        CHECK_EQ (small0.plain[fxInstanceKeys (s).type], 0.0f);
}
