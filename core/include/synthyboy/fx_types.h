// SynthyBoy - core: the effect types of the instance pool and the descriptor table.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// The effects are a pool of 24 slots fxi01 .. fxi24. A slot has a type (fxiNN.type), on / rack / order and kFxInstanceParams normalised parameters
// fxiNN.p01 .. p27. What parameter k means is row k of the schema of the type (core/src/fx_schema.cpp): range, curve, unit, default, label and choice
// names. The UI and the engine both use this schema. The three splitters are fixed modules with parameters of their own (splitter_*.*).
#pragma once

#include <cstddef>

#include "params.h"

namespace synthyboy
{
/** Number of slots of the pool (fxi01 .. fxi24). */
constexpr int kNumFxInstances = 24;
/** Parameters per slot (fxiNN.p01 .. p27): as many as the largest type has, the compressor. */
constexpr int kFxInstanceParams = 27;

/** The choice fxiNN.type: 0 = none, then the effect types (the splitters are not in the pool). */
enum FxInstanceType : int
{
    kFxTypeNone = 0,
    kFxTypeChorus,
    kFxTypeCompressor,
    kFxTypeDelay,
    kFxTypeDistortion,
    kFxTypeEq,
    kFxTypeFilter,
    kFxTypeFlanger,
    kFxTypePhaser,
    kFxTypeReverb,
    kFxTypeHyperDimension,
    kFxTypeUtility,
    kFxTypeBode,
    kFxTypeConvolve,
    kNumFxInstanceTypes // 14
};

/** The items of one rack (slots and splitters) are processed by their order value (fxiNN.order, splitter_*.order: 0 .. kFxOrderMax), a splitter before a slot
    on a tie, slots by number. An edit renumbers a rack in steps of kFxOrderStep. */
constexpr int kFxOrderStep = 32;
constexpr int kFxOrderMax = 1023;

/** The parameters of an effect type. */
struct FxSchema
{
    const ParamInfo* rows;
    int count; // <= kFxInstanceParams
};
/** Schema of a type 1 .. kNumFxInstanceTypes - 1 (type 0 and out-of-range: empty). */
const FxSchema& fxSchema (int type) noexcept;
/** The number of the parameter with this key ("reverb.mix") in the schema of the type, or -1. */
int fxSchemaNumber (int type, const char* key) noexcept;

struct FxTypeDescriptor
{
    const char* name;      // "Chorus"
    const char* shortName; // "Chor"
    const char* prefix;    // "chorus": the prefix of the schema keys
    int count;             // parameters of the type (<= kFxInstanceParams)
};

/** Descriptor of a type 1 .. kNumFxInstanceTypes - 1 (type 0 and out-of-range: a descriptor with count 0 and name "None"). */
const FxTypeDescriptor& fxTypeDescriptor (int type) noexcept;

/** The table indices of the keys of one slot. */
struct FxInstanceKeys
{
    int type, on, rack, order;
    int p[kFxInstanceParams];
};
/** Keys of slot 0 .. kNumFxInstances - 1 (all -1 for an out-of-range slot). */
const FxInstanceKeys& fxInstanceKeys (int slot) noexcept;

/** The slot and the parameter number (0-based; -1 for type / on / rack / order) of a table index, or false if the key is not one of a slot. */
bool fxInstanceOfParam (size_t paramIndex, int& slot, int& number) noexcept;

/** Schema row of parameter `number` of a type; nullptr beyond the type's count. */
const ParamInfo* fxInstanceSource (int type, int number) noexcept;

/** The normalised value of a plain value of the schema row, and back (the conversion the engine and the UI both use: ParamInfo semantics). */
float fxInstanceNormalise (int type, int number, float plain) noexcept;
float fxInstancePlain (int type, int number, float normalised) noexcept;

/** Writes the normalised defaults of a type (the defaults of its schema rows) into out[kFxInstanceParams]; unused entries 0. */
void fxInstanceDefaults (int type, float* out) noexcept;

/** The type picker names: type t as in fxiNN.type (0 = "None"). */
const char* fxTypeName (int type) noexcept;
} // namespace synthyboy
