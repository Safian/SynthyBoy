// SynthyBoy - effect keys of the schema ("reverb.mix") on the pool slots, for the benches and the tests.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdio>
#include <cstring>
#include <string>

#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/params.h"

namespace synthyboy
{
namespace bench
{
/** The effect type a key ("reverb.mix", "reverb.on") names, 0 = none: the key is one of the parameter table. */
inline int fxTypeOfKey (const char* key) noexcept
{
    const char* dot = std::strchr (key, '.');
    if (dot == nullptr)
        return 0;
    for (int t = 1; t < kNumFxInstanceTypes; ++t)
    {
        const char* prefix = fxTypeDescriptor (t).prefix;
        if (std::strlen (prefix) != static_cast<size_t> (dot - key) || std::strncmp (key, prefix, static_cast<size_t> (dot - key)) != 0)
            continue;
        const bool own = std::strcmp (dot, ".on") == 0 || std::strcmp (dot, ".rack") == 0 || std::strcmp (dot, ".order") == 0;
        return own || fxSchemaNumber (t, key) >= 0 ? t : 0;
    }
    return 0;
}

/** The slot a type gets from the key helpers: one per type. */
inline int fxSlotOfType (int type) noexcept { return type - 1; }

/** The place in a rack of a freshly typed slot: filter, distortion, compressor, EQ, chorus, then the others by type. */
inline float fxDefaultOrder (int type) noexcept
{
    static constexpr int kPlace[] = { 0, 5, 3, 8, 2, 4, 1, 6, 7, 9, 10, 11, 12, 13 };
    return static_cast<float> (32 * kPlace[type]);
}

/** The parameter key of a slot: what an effect key stands for ("fxi05.p03"), any other key unchanged. */
inline std::string fxSlotKey (const char* key)
{
    const int type = fxTypeOfKey (key);
    if (type == 0)
        return key;
    const char* what = std::strchr (key, '.') + 1;
    const int number = fxSchemaNumber (type, key);
    char buf[32];
    if (number >= 0)
        std::snprintf (buf, sizeof buf, "fxi%02d.p%02d", fxSlotOfType (type) + 1, number + 1);
    else
        std::snprintf (buf, sizeof buf, "fxi%02d.%s", fxSlotOfType (type) + 1, what);
    return buf;
}

/** Writes an effect key into plain values indexed like paramTable(), typing its slot first (off, Main, the defaults of the type). False: not an effect key. */
inline bool setFx (float* plain, const char* key, float value)
{
    const int type = fxTypeOfKey (key);
    if (type == 0)
        return false;
    const FxInstanceKeys& k = fxInstanceKeys (fxSlotOfType (type));
    if (static_cast<int> (plain[k.type] + 0.5f) != type)
    {
        float defaults[kFxInstanceParams];
        fxInstanceDefaults (type, defaults);
        for (int i = 0; i < kFxInstanceParams; ++i)
            plain[k.p[i]] = defaults[i];
        plain[k.type] = static_cast<float> (type);
        plain[k.on] = plain[k.rack] = 0.0f;
        plain[k.order] = fxDefaultOrder (type);
    }
    const int number = fxSchemaNumber (type, key);
    if (number >= 0)
        plain[k.p[number]] = fxInstanceNormalise (type, number, value);
    else
        plain[findParamIndex (findParamByKey (fxSlotKey (key).c_str())->id)] = value;
    return true;
}

/** The same on an engine. */
inline bool setFx (IEngine& engine, const char* key, float value)
{
    const int type = fxTypeOfKey (key);
    if (type == 0)
        return false;
    const FxInstanceKeys& k = fxInstanceKeys (fxSlotOfType (type));
    const ParamInfo* table = paramTable();
    if (static_cast<int> (engine.getParam (table[k.type].id) + 0.5f) != type)
    {
        float defaults[kFxInstanceParams];
        fxInstanceDefaults (type, defaults);
        engine.setParam (table[k.type].id, static_cast<float> (type));
        for (int i = 0; i < kFxInstanceParams; ++i)
            engine.setParam (table[k.p[i]].id, defaults[i]);
        engine.setParam (table[k.on].id, 0.0f);
        engine.setParam (table[k.rack].id, 0.0f);
        engine.setParam (table[k.order].id, fxDefaultOrder (type));
    }
    const int number = fxSchemaNumber (type, key);
    engine.setParam (findParamByKey (fxSlotKey (key).c_str())->id, number >= 0 ? fxInstanceNormalise (type, number, value) : value);
    return true;
}
} // namespace bench
} // namespace synthyboy
