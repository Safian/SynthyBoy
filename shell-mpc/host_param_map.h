// SynthyBoy - MPC shell: bijection between legacy/tail VST2 host parameter indices and engine parameter table positions.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Host parameter indices 0 .. 4091 keep their legacy positions so saved MPC projects, Q-Link maps, and skin bindings never shift:
//   0 .. 2636   : legacy engine positions (the 9 inert sub.* slots that match osc4.* stand for those osc4.* engine parameters here)
//   2637 .. 2672: LFO cursors (4) + Spectrum placeholders (32)
//   2673 .. 2674: Pad Pressure, Pad Pressure Amount
//   2675        : Overlay Instance
//   2676 .. 2702: Play selectors (3) + Play proxies (24)
//   2703 .. 2718: Q 1 .. Q 16 proxies
//   2719 .. 4059: Native UI handle bank (1373 parameters; skin Parameter N ceiling is 4096; the nine-row list page appended Parameter 4052 .. 4059)
//   4060 ..     : Remaining appended engine parameters (osc4.* excluding the 9 reused slots, and osc1..3.lowest_only)
#pragma once

#include <array>
#include <cstring>

#include "native_ui_params.h"
#include "play_params.h"
#include "q_router.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace hostmap
{

constexpr int kLegacyEngineHostCount = 2637;
constexpr int kLegacyLiveCount = 4;            // 4 LFO cursors (32 Spectrum placeholders removed)
constexpr int kLegacyPadPressureCount = 2;
constexpr int kLegacyOverlayCount = 1;
constexpr int kLegacyLiveBase = kLegacyEngineHostCount;
constexpr int kLegacyPadPressureBase = kLegacyLiveBase + kLegacyLiveCount;
constexpr int kLegacyOverlayParamIndex = kLegacyPadPressureBase + kLegacyPadPressureCount;
constexpr int kLegacyPlayBase = kLegacyOverlayParamIndex + kLegacyOverlayCount;
constexpr int kLegacyQBase = kLegacyPlayBase + play::kParams;
constexpr int kLegacyNativeUiBase = kLegacyQBase + QRouter::kCount;
constexpr int kHostEngineTailBase = kLegacyNativeUiBase + nativeui::kCount;

static_assert (kLegacyPlayBase == 2644, "Play base must stay at host index 2644");
static_assert (kLegacyQBase == 2671, "Q proxy base must stay at host index 2671");
static_assert (kLegacyNativeUiBase == 2687, "Native UI base must stay at host index 2687");
static_assert (kHostEngineTailBase == 4060, "Appended engine tail starts immediately after nativeui block at 4060");

struct ReusedSlot
{
    int hostIndex;
    const char* inertSubKey;
    const char* engineKey;
};

// Inert v6 sub.* host slots (< 4096) that have an exact 1-to-1 osc4.* / osc4.lowest_only counterpart and stand for it on the host surface.
inline constexpr ReusedSlot kReusedSubSlots[] = {
    { 1558, "sub.on",           "osc4.on" },
    { 1562, "sub.level",        "osc4.level" },
    { 1563, "sub.pan",          "osc4.pan" },
    { 1564, "sub.destination",  "osc4.destination" },
    { 1565, "sub.mono",         "osc4.lowest_only" },
    { 1566, "sub.filter_blend", "osc4.filter_blend" },
    { 1567, "sub.bus1_send",    "osc4.bus1_send" },
    { 1568, "sub.bus2_send",    "osc4.bus2_send" },
    { 1596, "sub.env1",         "osc4.env1" },
};

inline constexpr int kMaxEngineTail = static_cast<int> (synthyboy::kMaxParams);

struct Table
{
    int engineCount = 0;
    int tailCount = 0;
    std::array<int, kLegacyEngineHostCount> legacyHostToEngine {};
    std::array<int, synthyboy::kMaxParams> engineToHost {};
    std::array<int, kMaxEngineTail> tailToEngine {};
    std::array<bool, kLegacyEngineHostCount> reusedHost {};
};

inline Table buildTable() noexcept
{
    Table t {};
    const synthyboy::ParamInfo* table = synthyboy::paramTable();
    const int count = static_cast<int> (synthyboy::paramCount());
    t.engineCount = count;
    t.engineToHost.fill (-1);
    t.tailToEngine.fill (-1);

    for (int i = 0; i < kLegacyEngineHostCount && i < count; ++i)
    {
        t.legacyHostToEngine[static_cast<size_t> (i)] = i;
        t.engineToHost[static_cast<size_t> (i)] = i;
    }

    for (const ReusedSlot& slot : kReusedSubSlots)
    {
        if (slot.hostIndex < 0 || slot.hostIndex >= kLegacyEngineHostCount || slot.hostIndex >= count)
            continue;
        if (table[slot.hostIndex].key == nullptr || std::strcmp (table[slot.hostIndex].key, slot.inertSubKey) != 0)
            continue;
        const int eng = synthyboy::findParamIndex (synthyboy::hashKey (slot.engineKey));
        if (eng < kLegacyEngineHostCount || eng >= count)
            continue;
        t.legacyHostToEngine[static_cast<size_t> (slot.hostIndex)] = eng;
        t.engineToHost[static_cast<size_t> (slot.hostIndex)] = -1; // replaced on the host surface by the osc4 parameter
        t.engineToHost[static_cast<size_t> (eng)] = slot.hostIndex;
        t.reusedHost[static_cast<size_t> (slot.hostIndex)] = true;
    }

    for (int e = kLegacyEngineHostCount; e < count; ++e)
    {
        if (t.engineToHost[static_cast<size_t> (e)] >= 0)
            continue;
        const int host = kHostEngineTailBase + t.tailCount;
        t.engineToHost[static_cast<size_t> (e)] = host;
        t.tailToEngine[static_cast<size_t> (t.tailCount)] = e;
        ++t.tailCount;
    }
    return t;
}

inline const Table& instance() noexcept
{
    static const Table kTable = buildTable();
    return kTable;
}

inline int hostToEngine (int hostIndex) noexcept
{
    const Table& t = instance();
    if (hostIndex >= 0 && hostIndex < kLegacyEngineHostCount)
        return hostIndex < t.engineCount ? t.legacyHostToEngine[static_cast<size_t> (hostIndex)] : -1;
    if (hostIndex >= kHostEngineTailBase && hostIndex < kHostEngineTailBase + t.tailCount)
        return t.tailToEngine[static_cast<size_t> (hostIndex - kHostEngineTailBase)];
    return -1;
}

inline int engineToHost (int engineIndex) noexcept
{
    const Table& t = instance();
    if (engineIndex < 0 || engineIndex >= t.engineCount)
        return -1;
    return t.engineToHost[static_cast<size_t> (engineIndex)];
}

inline bool isReusedSubHost (int hostIndex) noexcept
{
    if (hostIndex < 0 || hostIndex >= kLegacyEngineHostCount)
        return false;
    return instance().reusedHost[static_cast<size_t> (hostIndex)];
}

inline int hostEngineTailCount() noexcept { return instance().tailCount; }
inline int hostParamCount() noexcept { return kHostEngineTailBase + instance().tailCount; }

}} // namespace synthyboy_mpc::hostmap
