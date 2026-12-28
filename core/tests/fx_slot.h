// SynthyBoy - core tests: effect parameters by name on the effect pool. Each effect type has its own slot (slot number = type number), so the chain runs in type order.
// An effect name is "<prefix>.on", "<prefix>.rack" or a key of the effect schema ("delay.time"), values are plain values.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdio>
#include <cstring>
#include <string>

#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/params.h"

namespace sbtest
{
/** The effect type whose parameter `key` names; 0 for every other key. */
inline int effectTypeOf (const char* key)
{
    for (int t = 1; t < synthyboy::kNumFxInstanceTypes; ++t)
    {
        const char* prefix = synthyboy::fxTypeDescriptor (t).prefix;
        const size_t n = std::strlen (prefix);
        if (std::strncmp (key, prefix, n) != 0 || key[n] != '.')
            continue;
        const char* field = key + n + 1;
        return std::strcmp (field, "on") == 0 || std::strcmp (field, "rack") == 0 || synthyboy::fxSchemaNumber (t, key) >= 0 ? t : 0;
    }
    return 0;
}

/** The table key behind `key`: the slot key of an effect name, any other key as it is. */
inline std::string poolKey (const char* key)
{
    const int type = effectTypeOf (key);
    if (type == 0)
        return key;
    char out[16];
    const int number = synthyboy::fxSchemaNumber (type, key);
    if (number >= 0)
        std::snprintf (out, sizeof out, "fxi%02d.p%02d", type, number + 1);
    else
        std::snprintf (out, sizeof out, "fxi%02d.%s", type, std::strrchr (key, '.') + 1);
    return out;
}

/** The value of poolKey (key) for the plain value: a schema parameter is held normalised. */
inline float poolValue (const char* key, float plain)
{
    const int type = effectTypeOf (key);
    const int number = type != 0 ? synthyboy::fxSchemaNumber (type, key) : -1;
    return number >= 0 ? synthyboy::fxInstanceNormalise (type, number, plain) : plain;
}

/** `write (slot key, value)` for the type and every schema default of the slot of effect `type`. */
template <typename Write>
void writeEffectDefaults (int type, Write&& write)
{
    char key[16];
    std::snprintf (key, sizeof key, "fxi%02d.type", type);
    write (static_cast<const char*> (key), static_cast<float> (type));
    float defaults[synthyboy::kFxInstanceParams];
    synthyboy::fxInstanceDefaults (type, defaults);
    for (int q = 0; q < synthyboy::fxTypeDescriptor (type).count; ++q)
    {
        std::snprintf (key, sizeof key, "fxi%02d.p%02d", type, q + 1);
        write (static_cast<const char*> (key), defaults[q]);
    }
}

/** setParam for an effect name: the slot gets its type and defaults at the first write. False (nothing written) for every other key. */
inline bool setEffectKey (synthyboy::IEngine& e, const char* key, float plain)
{
    const int type = effectTypeOf (key);
    if (type == 0)
        return false;
    auto write = [&] (const char* k, float v)
    {
        if (const auto* info = synthyboy::findParamByKey (k))
            e.setParam (info->id, v);
    };
    char typeKey[16];
    std::snprintf (typeKey, sizeof typeKey, "fxi%02d.type", type);
    if (static_cast<int> (e.getParam (synthyboy::findParamByKey (typeKey)->id)) != type)
        writeEffectDefaults (type, write);
    write (poolKey (key).c_str(), poolValue (key, plain));
    return true;
}
} // namespace sbtest
