// SynthyBoy - core tests: the pool of effect instances in the state text (a document of the current version round trips).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <cstring>
#include <cmath>
#include <cstdlib>
#include <string>

#include "synthyboy/fx_types.h"
#include "synthyboy/params.h"
#include "synthyboy/state.h"
#include "test_runner.h"

using namespace synthyboy;

namespace
{
int indexOfKey (const char* key)
{
    const ParamInfo* p = findParamByKey (key);
    return p != nullptr ? findParamIndex (p->id) : -1;
}

/** The parameter number (0-based) of the key `name` in the slot of `type`. */
int numberOf (int type, const char* name)
{
    const FxTypeDescriptor& d = fxTypeDescriptor (type);
    for (int k = 0; k < d.count; ++k)
        if (std::strcmp (paramTable()[d.source[k]].key, name) == 0)
            return k;
    return -1;
}

std::string poolKey (int slot, int number)
{
    char key[24];
    std::snprintf (key, sizeof key, "fxi%02d.p%02d", slot + 1, number + 1);
    return key;
}

} // namespace

TEST (current_document_round_trips_with_the_pool)
{
    auto v = ParamValues::defaults();
    v.plain[indexOfKey ("fxi01.type")] = static_cast<float> (kFxTypeEq);
    v.plain[indexOfKey (poolKey (0, numberOf (kFxTypeEq, "eq.mid.gain")).c_str())] = 0.8f;
    v.plain[indexOfKey ("eq.mid2.mode")] = 1.0f;
    const std::string doc = saveState (v);
    CHECK (doc.find ("\"version\":" + std::to_string (kStateVersion)) != std::string::npos);
    auto loaded = ParamValues::defaults();
    CHECK (loadState (doc.data(), doc.size(), loaded).status == LoadStatus::ok);
    CHECK (saveState (loaded) == doc);
}
