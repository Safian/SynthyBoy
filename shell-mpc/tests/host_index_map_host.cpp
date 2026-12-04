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
    if (opcode == audioMasterAutomate && index == PluginInstance::overlayParamIndex())
    {
        ++overlayReports;
        overlayReported = opt;
    }
    return opcode == audioMasterVersion ? 2400 : 0;
}

int main()
{
    // 1. The plugin's block bases are the constants of host_param_map.h (the one place of the layout). The only literal is the total: the skin binds `Parameter N`
    //    by number (skin/TUI.json), so a change of the host parameter count moves every number after it and must be made on purpose.
    check (PluginInstance::overlayParamIndex() == hm::kLegacyOverlayParamIndex, "overlayParamIndex is the constant of the map");
    check (PluginInstance::playBase() == hm::kLegacyPlayBase, "playBase is the constant of the map");
    check (PluginInstance::qBase() == hm::kLegacyQBase, "qBase is the constant of the map");
    check (PluginInstance::nativeUiBase() == hm::kLegacyNativeUiBase, "nativeUiBase is the constant of the map");

    const size_t nEng = synthyboy::paramCount();
    const synthyboy::ParamInfo* table = synthyboy::paramTable();
    check (hm::hostParamCount() == hm::kHostEngineTailBase + static_cast<int> (nEng) - hm::kLegacyEngineHostCount - static_cast<int> (std::size (hm::kReusedSubSlots)),
           "the host list: the blocks up to the tail base, then the engine parameters that have no position in the legacy block (the reused slots stand for 9 of them)");
    check (hm::hostParamCount() == 4221, "total host param count is 4221 (the skin binds Parameter N)");

    // 2. Every engine parameter of the legacy block (excluding the reused inert sub slots) keeps host == engine index.
    for (int i = 0; i < hm::kLegacyEngineHostCount; ++i)
    {
        bool reused = false;
        for (const hm::ReusedSlot& s : hm::kReusedSubSlots)
            reused = reused || s.hostIndex == i;
        if (reused)
            continue;
        check (hm::hostToEngine (i) == i, "hostToEngine identity at " + std::to_string (i));
        check (hm::engineToHost (i) == i, "engineToHost identity at " + std::to_string (i));
    }

    // 3. Reused sub.* host slots address matching osc4.* / osc4.lowest_only (< 4096) in both directions.
    for (const hm::ReusedSlot& s : hm::kReusedSubSlots)
    {
        const int eng = synthyboy::findParamIndex (synthyboy::hashKey (s.engineKey));
        check (eng >= hm::kLegacyEngineHostCount, std::string ("reused target in new block: ") + s.engineKey);
        check (s.hostIndex < 4096, std::string ("reused host index below 4096: ") + s.engineKey);
        check (hm::hostToEngine (s.hostIndex) == eng, std::string ("hostToEngine resolves reused slot: ") + s.engineKey);
        check (hm::engineToHost (eng) == s.hostIndex, std::string ("engineToHost returns reused slot: ") + s.engineKey);
        check (std::strcmp (table[s.hostIndex].key, s.inertSubKey) == 0, "inert key at expected host slot");
        check (hm::engineToHost (s.hostIndex) == -1, "inert engine position has no reverse host alias");
    }

    // 4. Every osc4.* and osc1..4.lowest_only parameter is reachable and forms a bijection with host indices.
    std::set<int> seenHosts;
    for (int e = hm::kLegacyEngineHostCount; e < static_cast<int> (nEng); ++e)
    {
        const int h = hm::engineToHost (e);
        check (h >= 0 && (h < hm::kLegacyEngineHostCount || h >= hm::kHostEngineTailBase),
               std::string ("valid host index for ") + table[e].key);
        check (h < hm::hostParamCount(), std::string ("host index within hostParamCount for ") + table[e].key);
        check (hm::hostToEngine (h) == e, std::string ("bijective round-trip for ") + table[e].key);
        check (seenHosts.insert (h).second, std::string ("unique host index for ") + table[e].key);
    }

    const auto engOf = [] (const char* k) { return synthyboy::findParamIndex (synthyboy::hashKey (k)); };
    // the tail parameters (after the native UI bank) are reachable
    for (const char* tailKey : { "osc4.type", "osc4.wavetable", "osc1.lowest_only", "osc2.lowest_only", "osc3.lowest_only" })
    {
        const int e = engOf (tailKey);
        const int h = hm::engineToHost (e);
        check (h >= hm::kHostEngineTailBase && hm::hostToEngine (h) == e, std::string ("tail parameter reachable: ") + tailKey);
    }

    // 5. No skin / non-engine host block falls inside hostToEngine.
    for (int h = hm::kLegacyEngineHostCount; h < hm::kHostEngineTailBase; ++h)
        check (hm::hostToEngine (h) == -1, "non-engine host block index does not map to engine: " + std::to_string (h));

    // 6. Live PluginInstance VST2 dispatcher / getParameter / setParameter exercise reused and tail slots.
    {
        auto plugin = std::make_unique<PluginInstance>();
        AEffect effect {};
        effect.object = plugin.get();
        effect.numParams = hm::hostParamCount();
        plugin->audioMaster = hostMaster;
        plugin->hostKnows.store (true, std::memory_order_release);

        char nameBuf[64] = {};
        const int hOsc4On = hm::engineToHost (engOf ("osc4.on"));
        pluginDispatcher (&effect, effGetParamName, hOsc4On, 0, nameBuf, 0.0f);
        check (std::strcmp (nameBuf, "Osc 4 On") == 0, "effGetParamName of the osc4.on slot returns Osc 4 On");

        // The host-visible list: the name at the first index of every block (a block that moved or lost a parameter shifts the names).
        const auto nameAt = [&] (VstInt32 i) { char b[64] = {}; pluginDispatcher (&effect, effGetParamName, i, 0, b, 0.0f); return std::string (b); };
        check (nameAt (hm::kLegacyLiveBase) == "LFO 1 Cursor" && nameAt (hm::kLegacyLiveBase + hm::kLegacyLiveCount - 1) == "LFO 4 Cursor", "the names of the first block after the engine are the LFO cursors");
        check (nameAt (hm::kLegacyPadPressureBase) == "Pad Pressure" && nameAt (hm::kLegacyPadPressureBase + 1) == "Pad Pressure Amount", "the next block is the pad pressure parameters");
        check (nameAt (hm::kLegacyOverlayParamIndex) == "Overlay Instance", "the name at the overlay slot is Overlay Instance");
        const int cursor = hm::kLegacyLiveBase + 1;
        char disp[64] = {};
        pluginDispatcher (&effect, effGetParamDisplay, cursor, 0, disp, 0.0f);
        check (std::strcmp (disp, "idle") == 0 && pluginGetParameter (&effect, cursor) == 0.0f, "an LFO cursor slot reads 0 and shows idle");
        pluginSetParameter (&effect, cursor, 0.5f);
        check (pluginGetParameter (&effect, cursor) == 0.0f, "a write to an LFO cursor slot is ignored");
        check (pluginDispatcher (&effect, effCanBeAutomated, cursor, 0, nullptr, 0.0f) == 0, "an LFO cursor slot is not automatable");
        check (nameAt (0) == std::string (table[0].name), "name at 0 is the first engine parameter");
        check (nameAt (hm::hostParamCount() - 1) != "", "the last host parameter has a name");

        pluginSetParameter (&effect, hOsc4On, 1.0f);
        check (plugin->paramMirror[engOf ("osc4.on")].load (std::memory_order_relaxed) >= 0.5f, "setParameter(reused slot) updates osc4.on");
        check (std::fabs (pluginGetParameter (&effect, hOsc4On) - 1.0f) < 1e-6f, "getParameter(reused slot) reads osc4.on");

        const int hOsc1Low = hm::engineToHost (engOf ("osc1.lowest_only"));
        pluginSetParameter (&effect, hOsc1Low, 1.0f);
        check (plugin->paramMirror[engOf ("osc1.lowest_only")].load (std::memory_order_relaxed) >= 0.5f, "setParameter(tail) updates osc1.lowest_only");
        check (std::fabs (pluginGetParameter (&effect, hOsc1Low) - 1.0f) < 1e-6f, "getParameter(tail) reads osc1.lowest_only");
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
