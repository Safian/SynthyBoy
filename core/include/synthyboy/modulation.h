// SynthyBoy - core: modulation matrix vocabulary (sources, destinations), see docs/ARCHITECTURE.md 3.5.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A route is described by thirteen ordinary parameters: modNN.source / destination / amount / power / bipolar / stereo / bypass, the second source
// modNN.aux_source / aux_inv / aux_power and the time modNN.rise / fall / delay. The source is a stepped choice over the table below (0 = none), the destination a stepped choice over
// every parameter flagged kParamModulatable in table order (0 = none).
#pragma once

#include <array>
#include <cstddef>

#include "params.h"

namespace synthyboy
{
/** Number of slots of the modulation matrix (mod01 .. mod64). */
constexpr int kNumModSlots = 64;

namespace synth
{
/** A fixed edge list shared by the audio compiler and the target picker. Each route
    adds up to two source edges and one destination edge through its amount node. */
class ModRouteGraph
{
public:
    static int ownerOf (int param) noexcept;
    bool allows (int slot, int source, int owner, int aux = 0) const noexcept;
    bool connect (int slot, int source, int owner, int aux = 0) noexcept;

private:
    static constexpr int kMaxEdges = 3 * kNumModSlots;
    int from[kMaxEdges], to[kMaxEdges];
    int n = 0;
    void add (int a, int b) noexcept;
    bool reaches (int start, int target) const noexcept;
};
}

struct ModSourceInfo
{
    const char* key;  // "lfo3"
    const char* name; // "LFO 3"
    bool bipolar;     // the source swings around zero (LFOs, pitch wheel, ...) rather than 0..1
    bool signedReadout = false;  // LiveValues::source stores this source in -1..1
};

/** Number of modulation sources (without "none"). */
constexpr int kNumModSources = 89;
/** Size of the destination choice (modNN.destination): the number of parameters flagged kParamModulatable, in table order (choice value k = the k-th such key; 0 = none). Checked against the table by test_params.cpp. */
constexpr int kNumModDestinations = 1272;

/** Source k (0-based) has the choice value k + 1; the order is the one of the sources in docs/params.json. */
const ModSourceInfo* modSourceTable() noexcept;
size_t modSourceCount() noexcept;

/** Number of parameters flagged kParamModulatable; the destination choice has this many entries plus "none". */
size_t modDestinationCount() noexcept;
/** Destination choice value 1 .. modDestinationCount() -> index into paramTable(), or -1 (also for 0 = none). */
int modDestinationParamIndex (size_t choiceValue) noexcept;
/** Index into paramTable() -> destination choice value (1-based), 0 if the parameter is not modulatable. */
size_t modDestinationChoiceOf (size_t paramIndex) noexcept;

/** Parameter indices of the parameters of slot 0 .. kNumModSlots - 1 (looked up by key), -1 if out of range. */
struct ModSlotParams
{
    int source, destination, amount, power, bipolar, stereo, bypass;
    int auxSource, auxInv, auxPower;
    int rise, fall, delay; // slew limiter and delay of the route

    /** All fields in reset order: disarm the source before changing the destination. */
    std::array<int, 13> indices() const noexcept
    {
        return { source, destination, amount, power, bipolar, stereo, bypass,
                 auxSource, auxInv, auxPower, rise, fall, delay };
    }
};
ModSlotParams modSlotParams (int slot) noexcept;
} // namespace synthyboy
