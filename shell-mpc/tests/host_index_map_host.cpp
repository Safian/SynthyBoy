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
    // 1. Legacy block bases stay invariant.
    check (PluginInstance::overlayParamIndex() == 2643, "overlayParamIndex stays at 2643");
    check (PluginInstance::playBase() == 2644, "playBase stays at 2644");
    check (PluginInstance::qBase() == 2671, "qBase stays at 2671");
    check (PluginInstance::nativeUiBase() == 2687, "nativeUiBase stays at 2687");
    check (hm::kHostEngineTailBase == 4083, "engine tail starts at 4083");

    const size_t nEng = synthyboy::paramCount();
    const synthyboy::ParamInfo* table = synthyboy::paramTable();
    check (nEng == 2784, "engine paramCount is 2784");
    check (hm::hostParamCount() == 4221, "total host param count is 4221");

    // 2. Every legacy engine parameter (excluding the 9 reused inert sub slots) keeps host == engine index.
    for (int i = 0; i < hm::kLegacyEngineHostCount; ++i)
    {
        bool reused = false;
        for (const hm::ReusedSlot& s : hm::kReusedSubSlots)
            reused = reused || s.hostIndex == i;
        if (reused)
            continue;
        check (hm::hostToEngine (i) == i, "legacy hostToEngine identity at " + std::to_string (i));
        check (hm::engineToHost (i) == i, "legacy engineToHost identity at " + std::to_string (i));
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

    // Check explicit keys: osc4.on / destination / pan / level / lowest_only (< 4096) and tail keys (after the native UI bank).
    const auto engOf = [] (const char* k) { return synthyboy::findParamIndex (synthyboy::hashKey (k)); };
    check (hm::engineToHost (engOf ("osc4.on")) == 1558, "osc4.on -> host 1558");
    check (hm::engineToHost (engOf ("osc4.level")) == 1562, "osc4.level -> host 1562");
    check (hm::engineToHost (engOf ("osc4.pan")) == 1563, "osc4.pan -> host 1563");
    check (hm::engineToHost (engOf ("osc4.destination")) == 1564, "osc4.destination -> host 1564");
    check (hm::engineToHost (engOf ("osc4.lowest_only")) == 1565, "osc4.lowest_only -> host 1565");
    check (hm::engineToHost (engOf ("osc4.filter_blend")) == 1566, "osc4.filter_blend -> host 1566");
    check (hm::engineToHost (engOf ("osc4.bus1_send")) == 1567, "osc4.bus1_send -> host 1567");
    check (hm::engineToHost (engOf ("osc4.bus2_send")) == 1568, "osc4.bus2_send -> host 1568");
    check (hm::engineToHost (engOf ("osc4.env1")) == 1596, "osc4.env1 -> host 1596");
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
        pluginDispatcher (&effect, effGetParamName, 1558, 0, nameBuf, 0.0f);
        check (std::strcmp (nameBuf, "Osc 4 On") == 0, "effGetParamName(1558) returns Osc 4 On");

        // The host-visible list: the name at the first index of every block (a block that moved or lost a parameter shifts the names).
        const auto nameAt = [&] (VstInt32 i) { char b[64] = {}; pluginDispatcher (&effect, effGetParamName, i, 0, b, 0.0f); return std::string (b); };
        check (nameAt (2637) == "LFO 1 Cursor" && nameAt (2640) == "LFO 4 Cursor", "names at 2637 and 2640 are the LFO cursors");
        check (nameAt (2641) == "Pad Pressure" && nameAt (2642) == "Pad Pressure Amount", "names at 2641 and 2642 are the pad pressure parameters");
        check (nameAt (2643) == "Overlay Instance", "name at 2643 is Overlay Instance");
        char disp[64] = {};
        pluginDispatcher (&effect, effGetParamDisplay, 2638, 0, disp, 0.0f);
        check (std::strcmp (disp, "idle") == 0 && pluginGetParameter (&effect, 2638) == 0.0f, "an LFO cursor slot reads 0 and shows idle");
        pluginSetParameter (&effect, 2638, 0.5f);
        check (pluginGetParameter (&effect, 2638) == 0.0f, "a write to an LFO cursor slot is ignored");
        check (pluginDispatcher (&effect, effCanBeAutomated, 2638, 0, nullptr, 0.0f) == 0, "an LFO cursor slot is not automatable");
        check (nameAt (0) == std::string (table[0].name), "name at 0 is the first engine parameter");
        check (nameAt (hm::hostParamCount() - 1) != "", "the last host parameter has a name");

        pluginSetParameter (&effect, 1558, 1.0f);
        check (plugin->paramMirror[engOf ("osc4.on")].load (std::memory_order_relaxed) >= 0.5f, "setParameter(1558) updates osc4.on");
        check (std::fabs (pluginGetParameter (&effect, 1558) - 1.0f) < 1e-6f, "getParameter(1558) reads osc4.on");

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
