// SynthyBoy - MPC shell: the parameter ids inside the plugin and the host parameter list (the dense list the host sees).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Two index spaces. The INTERNAL id is what the plugin addresses a parameter by inside itself (the blocks below: the ONE place that defines their bases and the total; native_ui_params.h,
// play_params.h and q_router.h give the sizes of their blocks). The HOST index is the position on the host parameter list (host_list.inc: one line per parameter something uses, in host order): the
// skin (skin/*.json, Q-Links.json) binds `Parameter N` with N = the host index. internalToHost / hostToInternal translate at the VST boundary (the dispatcher, getParameter / setParameter and every
// call of the host); a parameter that is not on the list has no host index and is never told to the host. The internal blocks, in order:
//   kEngineHeadCount          : the engine parameters at their table positions (the 9 inert sub.* slots listed in kReusedSubSlots stand for osc4.* engine parameters)
//   kLiveBase                 : "LFO n Cursor" (kLiveCount placeholders, always 0)
//   kPadPressureBase          : Pad Pressure, Pad Pressure Amount
//   kOverlayIndex             : Overlay Instance
//   kPlayBase                 : Play selectors + Play proxies (play::kParams)
//   kQBase                    : Q 1 .. Q 16 proxies (QRouter::kCount)
//   kNativeUiBase             : the native UI handle bank (nativeui::kCount)
//   kEngineTailBase           : the engine parameters that have no position below (osc4.* except the reused slots, osc1..3.lowest_only)
#pragma once

#include <array>
#include <cstddef>
#include <cstring>

#include "native_ui_params.h"
#include "play_params.h"
#include "q_router.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace hostmap
{

constexpr int kEngineHeadCount = 2637;
constexpr int kLiveCount = 4;            // 4 LFO cursors (placeholders: they read 0)
constexpr int kLiveSteps = 32;           // the step size the host is told for them (1 / 32)
constexpr int kPadPressureCount = 2;
constexpr int kOverlayCount = 1;
constexpr int kLiveBase = kEngineHeadCount;
constexpr int kPadPressureBase = kLiveBase + kLiveCount;
constexpr int kOverlayIndex = kPadPressureBase + kPadPressureCount;
constexpr int kPlayBase = kOverlayIndex + kOverlayCount;
constexpr int kQBase = kPlayBase + play::kParams;
constexpr int kNativeUiBase = kQBase + QRouter::kCount;
constexpr int kEngineTailBase = kNativeUiBase + nativeui::kCount;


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
    std::array<int, kEngineHeadCount> internalToEngineTable {};
    std::array<int, synthyboy::kMaxParams> engineToInternal {};
    std::array<int, kMaxEngineTail> tailToEngine {};
    std::array<bool, kEngineHeadCount> reusedHost {};
};

inline Table buildTable() noexcept
{
    Table t {};
    const synthyboy::ParamInfo* table = synthyboy::paramTable();
    const int count = static_cast<int> (synthyboy::paramCount());
    t.engineCount = count;
    t.engineToInternal.fill (-1);
    t.tailToEngine.fill (-1);

    for (int i = 0; i < kEngineHeadCount && i < count; ++i)
    {
        t.internalToEngineTable[static_cast<size_t> (i)] = i;
        t.engineToInternal[static_cast<size_t> (i)] = i;
    }

    for (const ReusedSlot& slot : kReusedSubSlots)
    {
        if (slot.hostIndex < 0 || slot.hostIndex >= kEngineHeadCount || slot.hostIndex >= count)
            continue;
        if (table[slot.hostIndex].key == nullptr || std::strcmp (table[slot.hostIndex].key, slot.inertSubKey) != 0)
            continue;
        const int eng = synthyboy::findParamIndex (synthyboy::hashKey (slot.engineKey));
        if (eng < kEngineHeadCount || eng >= count)
            continue;
        t.internalToEngineTable[static_cast<size_t> (slot.hostIndex)] = eng;
        t.engineToInternal[static_cast<size_t> (slot.hostIndex)] = -1; // replaced on the host surface by the osc4 parameter
        t.engineToInternal[static_cast<size_t> (eng)] = slot.hostIndex;
        t.reusedHost[static_cast<size_t> (slot.hostIndex)] = true;
    }

    for (int e = kEngineHeadCount; e < count; ++e)
    {
        if (t.engineToInternal[static_cast<size_t> (e)] >= 0)
            continue;
        const int host = kEngineTailBase + t.tailCount;
        t.engineToInternal[static_cast<size_t> (e)] = host;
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

inline int internalToEngine (int hostIndex) noexcept
{
    const Table& t = instance();
    if (hostIndex >= 0 && hostIndex < kEngineHeadCount)
        return hostIndex < t.engineCount ? t.internalToEngineTable[static_cast<size_t> (hostIndex)] : -1;
    if (hostIndex >= kEngineTailBase && hostIndex < kEngineTailBase + t.tailCount)
        return t.tailToEngine[static_cast<size_t> (hostIndex - kEngineTailBase)];
    return -1;
}

inline int engineToInternal (int engineIndex) noexcept
{
    const Table& t = instance();
    if (engineIndex < 0 || engineIndex >= t.engineCount)
        return -1;
    return t.engineToInternal[static_cast<size_t> (engineIndex)];
}

inline int internalCount() noexcept { return kEngineTailBase + instance().tailCount; }

// ---- the host list ----
enum class HostKind { Engine, Native, Play, Q, Pad, Overlay };
struct HostEntry
{
    HostKind kind;
    const char* key;   // Engine: the engine key
    int value;         // Native: the offset inside the native UI bank; Play, Q, Pad: the index inside the block
};

namespace hostlist
{
using namespace nativeui;
#define HOST_ENGINE(k) { HostKind::Engine, k, 0 },
#define HOST_NATIVE(offset) { HostKind::Native, nullptr, (offset) },
#define HOST_PLAY(i) { HostKind::Play, nullptr, (i) },
#define HOST_Q(i) { HostKind::Q, nullptr, (i) },
#define HOST_PAD(i) { HostKind::Pad, nullptr, (i) },
#define HOST_OVERLAY() { HostKind::Overlay, nullptr, 0 },
inline constexpr HostEntry kEntries[] = {
#include "host_list.inc"
};
#undef HOST_ENGINE
#undef HOST_NATIVE
#undef HOST_PLAY
#undef HOST_Q
#undef HOST_PAD
#undef HOST_OVERLAY
}

constexpr int kHostCount = static_cast<int> (sizeof (hostlist::kEntries) / sizeof (hostlist::kEntries[0]));
constexpr int kMaxInternal = kEngineTailBase + kMaxEngineTail;

struct Dense
{
    std::array<int, kHostCount> hostToInternal {};
    std::array<int, kMaxInternal> internalToHost {};
    int count = 0;     // the entries that resolved (== kHostCount unless the engine table lacks a key: then the table is broken and `unresolved` says how many)
    int unresolved = 0;
};

inline Dense buildDense() noexcept
{
    Dense d {};
    d.internalToHost.fill (-1);
    const Table& t = instance();
    for (const HostEntry& e : hostlist::kEntries)
    {
        int internal = -1;
        switch (e.kind)
        {
            case HostKind::Engine:
            {
                const int eng = synthyboy::findParamIndex (synthyboy::hashKey (e.key));
                internal = eng >= 0 ? t.engineToInternal[static_cast<size_t> (eng)] : -1;
                break;
            }
            case HostKind::Native:  internal = kNativeUiBase + e.value; break;
            case HostKind::Play:    internal = kPlayBase + e.value; break;
            case HostKind::Q:       internal = kQBase + e.value; break;
            case HostKind::Pad:     internal = kPadPressureBase + e.value; break;
            case HostKind::Overlay: internal = kOverlayIndex; break;
        }
        if (internal < 0 || internal >= kMaxInternal || d.internalToHost[static_cast<size_t> (internal)] >= 0)
        {
            ++d.unresolved;   // an unknown engine key, an id out of range or a second line for the same parameter
            continue;
        }
        d.hostToInternal[static_cast<size_t> (d.count)] = internal;
        d.internalToHost[static_cast<size_t> (internal)] = d.count;
        ++d.count;
    }
    return d;
}

/** The translation tables, built once (the first call; the plugin makes it while it is created, so the audio thread never builds them). */
inline const Dense& dense() noexcept
{
    static const Dense kDense = buildDense();
    return kDense;
}

/** The number of parameters the host sees. */
inline int hostParamCount() noexcept { return dense().count; }

/** The internal id of host parameter `hostIndex`, -1 when the host index is not on the list. O(1). */
inline int hostToInternal (int hostIndex) noexcept
{
    const Dense& d = dense();
    return hostIndex >= 0 && hostIndex < d.count ? d.hostToInternal[static_cast<size_t> (hostIndex)] : -1;
}

/** The host index of internal parameter `internal`, -1 when the host does not see it (nothing may be told to the host about it). O(1). */
inline int internalToHost (int internal) noexcept
{
    return internal >= 0 && internal < kMaxInternal ? dense().internalToHost[static_cast<size_t> (internal)] : -1;
}

/** The host index of engine parameter `engineIndex`, -1 when the host does not see it. */
inline int engineToHost (int engineIndex) noexcept { return internalToHost (engineToInternal (engineIndex)); }

}} // namespace synthyboy_mpc::hostmap
