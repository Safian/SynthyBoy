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
    check (static_cast<int> (nEng) == hm::kEngineCount, "the engine block of the internal ids is the table (synthyboy::kParamCount)");
    check (hm::kInternalCount == hm::kNativeUiBase + synthyboy_mpc::nativeui::kCount, "the internal ids end with the native UI bank");

    // 2. An engine parameter has internal id == table index, in both directions; every other id is not an engine parameter.
    for (int e = 0; e < static_cast<int> (nEng); ++e)
    {
        check (hm::engineToInternal (e) == e, std::string ("engineToInternal is the table index for ") + table[e].key);
        check (hm::internalToEngine (e) == e, std::string ("internalToEngine is the table index for ") + table[e].key);
    }
    check (hm::engineToInternal (-1) == -1 && hm::engineToInternal (hm::kEngineCount) == -1, "an index outside the table has no internal id");
    for (int h = hm::kEngineCount; h < hm::kInternalCount; ++h)
        check (hm::internalToEngine (h) == -1, "a shell block id does not map to an engine parameter: " + std::to_string (h));
    check (hm::internalToEngine (-1) == -1 && hm::internalToEngine (hm::kInternalCount) == -1, "an id outside the blocks is no engine parameter");

    const auto engOf = [] (const char* k) { return synthyboy::findParamIndex (synthyboy::hashKey (k)); };

    // 5. The host list (host_list.inc): the order and the total are guarded by host_list.lock (scripts/host-list-lock.py; a new parameter is appended at the end of the file). Every line resolved, no parameter twice, both directions agree.
    {
        check (hm::dense().unresolved == 0, "every line of host_list.inc names a parameter (and none twice)");
        {   // the presence gates of the text lines: every gate is on the host list, and each reads its own text line
            namespace nu = synthyboy_mpc::nativeui;
            std::set<int> lines;
            bool listed = true;
            for (int gate = 0; gate < nu::kTextGates; ++gate)
            {
                lines.insert (nu::textGateLine (gate));
                listed = listed && hm::internalToHost (hm::kNativeUiBase + nu::kTextGate + gate) >= 0;
            }
            check (listed && lines.size() == static_cast<size_t> (nu::kTextGates) && nu::textGateLine (2) == nu::nativetext::ModTitle && nu::textGateLine (3) == nu::nativetext::OscDetailGraph
                       && nu::textGateLine (4) == nu::nativetext::CurveUsed0 && nu::textGateLine (7) == nu::nativetext::CurveUsed3 && nu::textGateLine (8) == nu::nativetext::CurveUsedAmount0
                       && nu::textGateLine (11) == nu::nativetext::CurveUsedAmount3,
                   "the text presence gates are on the host list and each names its own text line");
        }
        check (hm::hostParamCount() == hm::kHostCount, "the tables hold every line");
        int perKind[7] = {};
        for (const hm::HostEntry& e : hm::hostlist::kEntries)
            ++perKind[static_cast<int> (e.kind)];
        check (perKind[static_cast<int> (hm::HostKind::Q)] == synthyboy_mpc::QRouter::kCount, "every Q proxy is on the host list");
        namespace pl = synthyboy_mpc::play;
        for (int i = 0; i < pl::kParams; ++i)
        {
            const int slot = i - pl::kSelectors;
            const int g = slot / pl::kSlots, s = slot % pl::kSlots;
            const bool exposed = i < pl::kSelectors || pl::kBindings[g][s].suffix != nullptr;
            check ((hm::internalToHost (hm::kPlayBase + i) >= 0) == exposed, "only selectors and visible ENV/LFO proxies have Play host addresses");
        }
        check (perKind[static_cast<int> (hm::HostKind::Pad)] == synthyboy_mpc::kPadPressureParams && perKind[static_cast<int> (hm::HostKind::Overlay)] == 1, "the pad pressure and the overlay instance are on the host list");
        check (perKind[static_cast<int> (hm::HostKind::Reserved)] == 1 && hm::hostToInternal (0) == hm::kReservedIndex, "host parameter 0 is the reserved boolean");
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
        check (hm::engineToHost (engOf ("master.volume")) == 1, "the first real host parameter is Master Volume (host index 1; 0 is the reserved boolean)");
    }

    // 6. Live PluginInstance VST2 dispatcher / getParameter / setParameter through host indices.
    {
        auto plugin = std::make_unique<PluginInstance>();
        AEffect effect {};
        effect.object = plugin.get();
        effect.numParams = hm::hostParamCount();
        plugin->audioMaster = hostMaster;
        plugin->hostKnows.store (true, std::memory_order_release);

        const auto owner = [&] (int host) {
            return pluginDispatcher (&effect, effVendorSpecific, synthyboy_mpc::kVendorBindingOwner, host, nullptr, 0.0f);
        };
        check (owner (-1) == 0 && owner (effect.numParams) == 0 && owner (0) == 0 && owner (1) == 0,
               "unrelated or invalid host indices have no editor binding");
        for (const auto& step : synthyboy_mpc::nativeui::voice::kStepKeys)
            for (const char* key : step)
                check (owner (hm::engineToHost (engOf (key))) == synthyboy_mpc::VoiceBinding,
                       std::string ("compiled Voice automation target: ") + key);
        for (const auto& row : synthyboy_mpc::overlay::FilterUi::kRows)
        {
            const int host = hm::engineToHost (engOf (row.key));
            if (host >= 0)
                check (owner (host) == synthyboy_mpc::FilterBinding, std::string ("compiled Filter target: ") + row.key);
        }

        const auto nameAt = [&] (VstInt32 i) { char b[64] = {}; pluginDispatcher (&effect, effGetParamName, i, 0, b, 0.0f); return std::string (b); };
        // The host-visible list: the names of the first parameter of every block (a block that moved or lost a parameter shifts the names).
        check (nameAt (hm::internalToHost (hm::kPadPressureBase)) == "Pad Pressure" && nameAt (hm::internalToHost (hm::kPadPressureBase + 1)) == "Pad Pressure Amount", "the pad pressure parameters are on the list");
        check (nameAt (hm::internalToHost (hm::kOverlayIndex)) == "Overlay Instance", "the name at the overlay slot is Overlay Instance");
        check (nameAt (0) == "Reserved" && nameAt (1) == std::string (table[0].name), "name at 0 is Reserved, at 1 the first engine parameter");
        check (nameAt (hm::hostParamCount() - 1) != "", "the last host parameter has a name");
        check (nameAt (hm::hostParamCount()) == "" && pluginDispatcher (&effect, effCanBeAutomated, hm::hostParamCount(), 0, nullptr, 0.0f) == 0, "a host index beyond the list answers nothing");
        check (pluginGetParameter (&effect, hm::hostParamCount()) == 0.0f, "getParameter beyond the list reads 0");
        check (pluginDispatcher (&effect, effCanBeAutomated, 1, 0, nullptr, 0.0f) == 1 && pluginDispatcher (&effect, effCanBeAutomated, 0, 0, nullptr, 0.0f) == 0, "an engine parameter on the list is automatable, the reserved one is not");

        // an engine parameter of the list (osc4 is bound by the skin)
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
