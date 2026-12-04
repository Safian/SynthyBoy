// Host <-> engine parameter index map verification (shell-mpc/host_param_map.h and PluginInstance VST2 indexing).
// Usage: host_index_map_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <set>
#include <string>

namespace hm = synthyboy_mpc::hostmap;

static int fails = 0;
static void check (bool ok, const std::string& what)
{
    if (! ok)
    {
        std::printf ("FAIL %s\n", what.c_str());
        ++fails;
    }
}

static VstIntPtr hostMaster (AEffect*, VstInt32 opcode, VstInt32, VstIntPtr, void*, float)
{
    return opcode == audioMasterVersion ? 2400 : 0;
}

static int overlayReports = 0;
static float overlayReported = -1.0f;
static VstIntPtr countingMaster (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float opt)
{
    if (opcode == audioMasterAutomate && index == hm::internalToHost (PluginInstance::overlayParamIndex()))
    {
        ++overlayReports;
        overlayReported = opt;
    }
    return opcode == audioMasterVersion ? 2400 : 0;
}

int main()
{
    // 1. The plugin's block bases are the constants of host_param_map.h (the one place of the INTERNAL layout).
    check (PluginInstance::overlayParamIndex() == hm::kOverlayIndex, "overlayParamIndex is the constant of the map");
    check (PluginInstance::playBase() == hm::kPlayBase, "playBase is the constant of the map");
    check (PluginInstance::qBase() == hm::kQBase, "qBase is the constant of the map");
    check (PluginInstance::nativeUiBase() == hm::kNativeUiBase, "nativeUiBase is the constant of the map");

    const size_t nEng = synthyboy::paramCount();
    const synthyboy::ParamInfo* table = synthyboy::paramTable();
    check (hm::internalCount() == hm::kEngineTailBase + static_cast<int> (nEng) - hm::kEngineHeadCount - static_cast<int> (std::size (hm::kReusedSubSlots)),
           "the internal ids: the blocks up to the tail base, then the engine parameters that have no position in the head block (the reused slots stand for 9 of them)");

    // 2. Every engine parameter of the head block (excluding the reused inert sub slots) has internal id == engine index.
    for (int i = 0; i < hm::kEngineHeadCount; ++i)
    {
        bool reused = false;
        for (const hm::ReusedSlot& s : hm::kReusedSubSlots)
            reused = reused || s.hostIndex == i;
        if (reused)
            continue;
        check (hm::internalToEngine (i) == i, "internalToEngine identity at " + std::to_string (i));
        check (hm::engineToInternal (i) == i, "engineToInternal identity at " + std::to_string (i));
    }

    // 3. Reused sub.* slots address matching osc4.* / osc4.lowest_only in both directions.
    for (const hm::ReusedSlot& s : hm::kReusedSubSlots)
    {
        const int eng = synthyboy::findParamIndex (synthyboy::hashKey (s.engineKey));
        check (eng >= hm::kEngineHeadCount, std::string ("reused target in new block: ") + s.engineKey);
        check (hm::internalToEngine (s.hostIndex) == eng, std::string ("internalToEngine resolves reused slot: ") + s.engineKey);
        check (hm::engineToInternal (eng) == s.hostIndex, std::string ("engineToInternal returns reused slot: ") + s.engineKey);
        check (std::strcmp (table[s.hostIndex].key, s.inertSubKey) == 0, "inert key at expected slot");
        check (hm::engineToInternal (s.hostIndex) == -1, "inert engine position has no reverse alias");
    }

    // 4. Every engine parameter has exactly one internal id (a bijection), the tail ones included.
    std::set<int> seen;
    for (int e = 0; e < static_cast<int> (nEng); ++e)
    {
        const int h = hm::engineToInternal (e);
        if (h < 0)
            continue;   // the inert sub.* positions of the reused slots
        check (h < hm::internalCount(), std::string ("internal id within internalCount for ") + table[e].key);
        check (hm::internalToEngine (h) == e, std::string ("bijective round-trip for ") + table[e].key);
        check (seen.insert (h).second, std::string ("unique internal id for ") + table[e].key);
    }
    for (int h = hm::kEngineHeadCount; h < hm::kEngineTailBase; ++h)
        check (hm::internalToEngine (h) == -1, "non-engine internal block index does not map to engine: " + std::to_string (h));

    const auto engOf = [] (const char* k) { return synthyboy::findParamIndex (synthyboy::hashKey (k)); };

    // 5. The host list (host_list.inc): the ONE literal is the total, a change of it moves the numbers after the change and is made on purpose (the skin binds `Parameter N` with N = the host index;
    //    a new parameter is appended at the end of the file). Every line resolved, no parameter twice, both directions agree.
    {
        check (hm::hostParamCount() == 1272, "total host parameter count is 1272 (the skin binds Parameter N)");
        check (hm::dense().unresolved == 0, "every line of host_list.inc names a parameter (and none twice)");
        check (hm::hostParamCount() == hm::kHostCount, "the tables hold every line");
        int perKind[6] = {};
        for (const hm::HostEntry& e : hm::hostlist::kEntries)
            ++perKind[static_cast<int> (e.kind)];
        check (perKind[static_cast<int> (hm::HostKind::Q)] == synthyboy_mpc::QRouter::kCount, "every Q proxy is on the host list");
        check (perKind[static_cast<int> (hm::HostKind::Play)] == synthyboy_mpc::play::kParams, "every Play selector and proxy is on the host list");
        check (perKind[static_cast<int> (hm::HostKind::Pad)] == synthyboy_mpc::kPadPressureParams && perKind[static_cast<int> (hm::HostKind::Overlay)] == 1, "the pad pressure and the overlay instance are on the host list");
        int rows = 0;
        for (int h = 0; h < hm::hostParamCount(); ++h)
        {
            const int internal = hm::hostToInternal (h);
            check (internal >= 0 && hm::internalToHost (internal) == h, "host index round trip at " + std::to_string (h));
            rows += internal >= 0;
        }
        check (rows == hm::hostParamCount(), "every host index has an internal id");
        check (hm::hostToInternal (-1) == -1 && hm::hostToInternal (hm::hostParamCount()) == -1, "a host index outside the list has no internal id");
        check (hm::internalToHost (-1) == -1 && hm::internalToHost (hm::kMaxInternal) == -1, "an internal id outside the table has no host index");
        // the parameters that are not on the list: an unused engine parameter, a dead native handle, a live cursor
        check (hm::engineToHost (engOf ("osc4.type")) == -1, "an engine parameter no skin or Q-Link binds is not on the host list");
        check (hm::internalToHost (hm::kLiveBase) == -1, "the LFO cursors are not on the host list");
        check (hm::engineToHost (engOf ("master.volume")) == 0, "the first host parameter is Master Volume");
    }

    // 6. Live PluginInstance VST2 dispatcher / getParameter / setParameter through host indices.
    {
        auto plugin = std::make_unique<PluginInstance>();
        AEffect effect {};
        effect.object = plugin.get();
        effect.numParams = hm::hostParamCount();
        plugin->audioMaster = hostMaster;
        plugin->hostKnows.store (true, std::memory_order_release);

        const auto nameAt = [&] (VstInt32 i) { char b[64] = {}; pluginDispatcher (&effect, effGetParamName, i, 0, b, 0.0f); return std::string (b); };
        // The host-visible list: the names of the first parameter of every block (a block that moved or lost a parameter shifts the names).
        check (nameAt (hm::internalToHost (hm::kPadPressureBase)) == "Pad Pressure" && nameAt (hm::internalToHost (hm::kPadPressureBase + 1)) == "Pad Pressure Amount", "the pad pressure parameters are on the list");
        check (nameAt (hm::internalToHost (hm::kOverlayIndex)) == "Overlay Instance", "the name at the overlay slot is Overlay Instance");
        check (nameAt (0) == std::string (table[0].name), "name at 0 is the first engine parameter");
        check (nameAt (hm::hostParamCount() - 1) != "", "the last host parameter has a name");
        check (nameAt (hm::hostParamCount()) == "" && pluginDispatcher (&effect, effCanBeAutomated, hm::hostParamCount(), 0, nullptr, 0.0f) == 0, "a host index beyond the list answers nothing");
        check (pluginGetParameter (&effect, hm::hostParamCount()) == 0.0f, "getParameter beyond the list reads 0");
        check (pluginDispatcher (&effect, effCanBeAutomated, 0, 0, nullptr, 0.0f) == 1, "an engine parameter on the list is automatable");

        // an engine parameter of the list that stands in a reused slot (osc4 is bound by the skin)
        for (const char* key : { "osc4.on", "osc4.level" })
        {
            const int host = hm::engineToHost (engOf (key));
            if (host < 0)
                continue;
            pluginSetParameter (&effect, host, 1.0f);
            check (plugin->paramMirror[engOf (key)].load (std::memory_order_relaxed) >= 0.5f, std::string ("setParameter updates ") + key);
            check (std::fabs (pluginGetParameter (&effect, host) - 1.0f) < 1e-6f, std::string ("getParameter reads ") + key);
        }
    }

    // 7. "Overlay Instance": the display thread's poll reports once per raised flag (a slot, uiFullOpen or the native mixer changing raise it), never without it.
    {
        auto plugin = std::make_unique<PluginInstance>();
        AEffect effect {};
        plugin->audioMaster = countingMaster;
        plugin->hostKnows.store (true, std::memory_order_release);
        const VstInt32 idx = PluginInstance::overlayParamIndex();
        plugin->overlayPoll (&effect, idx);
        check (overlayReports == 0, "overlayPoll: nothing reported while no flag is raised");
        plugin->uiFullOpen.store (true, std::memory_order_relaxed);
        plugin->overlayReportDue.store (true, std::memory_order_release);
        plugin->overlayPoll (&effect, idx);
        check (overlayReports == 1 && overlayReported == synthyboy_mpc::overlay::fullScreenParamValue(), "overlayPoll: a raised flag reports the full screen frame once");
        plugin->overlayPoll (&effect, idx);
        check (overlayReports == 1, "overlayPoll: the flag is consumed");
    }

    std::printf ("host_index_map_host: %d fail(s)\n", fails);
    return fails ? 1 : 0;
}
