// SynthyBoy - core: the effect types of the instance pool and the descriptor table.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/fx_types.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace synthyboy
{
namespace
{
struct TypeInfo
{
    const char* name;
    const char* shortName;
    const char* prefix;
};

// index = FxInstanceType
constexpr TypeInfo kTypes[kNumFxInstanceTypes] = {
    { "None", "None", "" },
    { "Chorus", "Chor", "chorus" },
    { "Compressor", "Comp", "compressor" },
    { "Delay", "Delay", "delay" },
    { "Distortion", "Dist", "distortion" },
    { "EQ", "EQ", "eq" },
    { "FX Filter", "Filt", "fxfilter" },
    { "Flanger", "Flg", "flanger" },
    { "Phaser", "Phs", "phaser" },
    { "Reverb", "Rev", "reverb" },
    { "Hyper/Dimension", "HypD", "hyperdim" },
    { "Utility", "Util", "utility" },
    { "Bode", "Bode", "bode" },
    { "Convolve", "Conv", "convolve" },
};

struct Tables
{
    FxTypeDescriptor types[kNumFxInstanceTypes];
    FxInstanceKeys slots[kNumFxInstances];
    FxInstanceKeys none;
    struct Owner { int8_t slot = -1, number = -1; };
    Owner ofParam[kParamCount];

    Tables()
    {
        for (int t = 0; t < kNumFxInstanceTypes; ++t)
            types[t] = { kTypes[t].name, kTypes[t].shortName, kTypes[t].prefix, fxSchema (t).count };

        for (int s = 0; s < kNumFxInstances; ++s)
        {
            FxInstanceKeys& k = slots[s];
            char key[32];
            const auto find = [&] (const char* field)
            {
                std::snprintf (key, sizeof key, "fxi%02d.%s", s + 1, field);
                const ParamInfo* info = findParamByKey (key);
                return info != nullptr ? findParamIndex (info->id) : -1;
            };
            k.type = find ("type");
            k.on = find ("on");
            k.rack = find ("rack");
            k.order = find ("order");
            for (int p = 0; p < kFxInstanceParams; ++p)
            {
                char field[8];
                std::snprintf (field, sizeof field, "p%02d", p + 1);
                k.p[p] = find (field);
            }
            const auto own = [&] (int index, int number)
            {
                if (index >= 0)
                    ofParam[index] = { static_cast<int8_t> (s), static_cast<int8_t> (number) };
            };
            for (const int index : { k.type, k.on, k.rack, k.order })
                own (index, -1);
            for (int p = 0; p < kFxInstanceParams; ++p)
                own (k.p[p], p);
        }
        none.type = none.on = none.rack = none.order = -1;
        for (int& p : none.p)
            p = -1;
    }
};

const Tables& tables() noexcept
{
    static const Tables t;
    return t;
}
} // namespace

const FxTypeDescriptor& fxTypeDescriptor (int type) noexcept
{
    const Tables& t = tables();
    return t.types[type >= 0 && type < kNumFxInstanceTypes ? type : 0];
}

const FxInstanceKeys& fxInstanceKeys (int slot) noexcept
{
    const Tables& t = tables();
    return slot >= 0 && slot < kNumFxInstances ? t.slots[slot] : t.none;
}

bool fxInstanceOfParam (size_t paramIndex, int& slot, int& number) noexcept
{
    if (paramIndex >= kParamCount || tables().ofParam[paramIndex].slot < 0)
        return false;
    slot = tables().ofParam[paramIndex].slot;
    number = tables().ofParam[paramIndex].number;
    return true;
}

int fxSchemaNumber (int type, const char* key) noexcept
{
    const FxSchema& s = fxSchema (type);
    for (int i = 0; i < s.count; ++i)
        if (std::strcmp (s.rows[i].key, key) == 0)
            return i;
    return -1;
}

const ParamInfo* fxInstanceSource (int type, int number) noexcept
{
    const FxSchema& s = fxSchema (type);
    return number >= 0 && number < s.count ? &s.rows[number] : nullptr;
}

float fxInstanceNormalise (int type, int number, float plain) noexcept
{
    const ParamInfo* src = fxInstanceSource (type, number);
    return src != nullptr ? toNormalised (*src, plain) : 0.0f;
}

float fxInstancePlain (int type, int number, float normalised) noexcept
{
    const ParamInfo* src = fxInstanceSource (type, number);
    return src != nullptr ? fromNormalised (*src, normalised) : 0.0f;
}

void fxInstanceDefaults (int type, float* out) noexcept
{
    if (out == nullptr)
        return;
    for (int k = 0; k < kFxInstanceParams; ++k)
    {
        const ParamInfo* src = fxInstanceSource (type, k);
        out[k] = src != nullptr ? toNormalised (*src, src->def) : 0.0f;
    }
}

const char* fxTypeName (int type) noexcept
{
    return fxTypeDescriptor (type).name;
}
} // namespace synthyboy
