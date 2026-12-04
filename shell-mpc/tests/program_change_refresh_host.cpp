// T-219: a program change (effSetProgram) must cause NO audioMasterUpdateDisplay: the host re-reads every parameter and the program name by itself after it (m-121, m-122), and our request would start a
// second re-read. Everything else keeps its refresh: a page / Q group switch after the program change, and an effSetChunk restore.
// A fake audioMaster counts the opcodes; the display thread's polls run in liveLoop's order (macroNamePoll, nativeUiPoll, qPoll) on this thread, the overlay's Q binding is simulated (setGroup + the ready revision).
// The settle waits are real time (kPageSwitchSettleMs), so the test takes about 45 s.
// Usage: program_change_refresh_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>

static int fails = 0;
static void check (bool ok, const std::string& what)
{
    if (! ok)
    {
        std::printf ("FAIL %s\n", what.c_str());
        ++fails;
    }
}

static int updateDisplays = 0;
static int qValueReports = 0;
static VstIntPtr countingMaster (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float)
{
    if (opcode == audioMasterUpdateDisplay)
        ++updateDisplays;
    if (const int internal = synthyboy_mpc::hostmap::hostToInternal (index);
        opcode == audioMasterAutomate && internal >= PluginInstance::qBase() && internal < PluginInstance::qBase() + synthyboy_mpc::QRouter::kCount)   // the host index of a Q proxy
        ++qValueReports;
    return opcode == audioMasterVersion ? 2400 : 0;
}

struct Rig
{
    std::unique_ptr<PluginInstance> plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    int shownSlot = 0;   // the slot the simulated overlay shows
    Rig()
    {
        effect.object = plugin.get();
        effect.numParams = synthyboy_mpc::hostmap::hostParamCount();
        plugin->audioMaster = countingMaster;
        plugin->hostKnows.store (true, std::memory_order_release);
        plugin->overlaySlot.store (0, std::memory_order_relaxed);   // an overlay is attached: the Q binding is bound by it (simulated by bind)
        plugin->overlayShownSlot = [this] { return shownSlot; };    // and it shows this instance (slot 0) unless a case says otherwise
        plugin->programs = synthyboy_mpc::loadPrograms (std::string (SYNTHYBOY_REPO_ROOT) + "/content/presets");
    }
    /** The overlay thread: sets the Q group of its page and marks the binding of the current revision ready (the host side of IInstance::setQGroup / finishQBindingUpdate). */
    void bind (int firstTarget)
    {
        int targets[16];
        for (int i = 0; i < 16; ++i)
            targets[i] = firstTarget + i;
        plugin->qBank.setGroup (targets, 16);
        if ((plugin->qBindingState.load() & PluginInstance::kQRestoreCountMask) == 0)
            plugin->qReadyRevision.store (plugin->qBindingState.load(), std::memory_order_release);
    }
    void tick()
    {
        plugin->programEpochBegin();
        plugin->macroNamePoll();
        plugin->nativeUiPoll (&effect);
        plugin->qPoll (&effect);
    }
    /** The display thread for `ms` of real time (the settle waits are wall-clock). */
    void run (int ms)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (ms);
        while (std::chrono::steady_clock::now() < end)
        {
            tick();
            std::this_thread::sleep_for (std::chrono::milliseconds (20));
        }
    }
    void setProgram (int n) { pluginDispatcher (&effect, effSetProgram, 0, n, nullptr, 0.0f); }
    std::string programName()
    {
        char buf[64] = {};
        pluginDispatcher (&effect, effGetProgramName, 0, 0, buf, 0.0f);
        return buf;
    }
};

static constexpr int kSettleRunMs = static_cast<int> (PluginInstance::kPageSwitchSettleMs) + 400;   // past the trailing-edge settle wait of a page switch

int main()
{
    // The baseline: a Q group switch alone makes exactly one refresh after the settle wait (this is "today's" refresh the later steps compare with).
    int baseline = 0;
    {
        Rig r;
        r.plugin->programs.size() >= 3 ? void() : check (false, "the repository has at least three programs");
        r.bind (0);
        r.run (200);
        updateDisplays = 0;
        r.bind (16);                 // a page switch by the user
        r.run (kSettleRunMs);
        baseline = updateDisplays;
        check (baseline == 1, "a Q group switch alone makes exactly one audioMasterUpdateDisplay (got " + std::to_string (baseline) + ")");
    }

    // (a) one program change, (b) a second right after it, (c) a page switch after them, (e) the Q values reported
    {
        Rig r;
        r.bind (0);
        r.run (200);
        r.run (kSettleRunMs);   // the start-up group request of the instance is over
        updateDisplays = 0;
        qValueReports = 0;

        r.setProgram (1);
        check (r.programName() == r.plugin->programs[0].name, "effGetProgramName returns the new name at once after effSetProgram");
        check (r.plugin->programEpochOpen(), "the program epoch is open after effSetProgram");
        r.plugin->macroNamesDue.store (true, std::memory_order_release);   // what applyState raises when the preset brings other macro names
        r.tick();
        r.plugin->requestNativeControlNames();   // what the native banks the new state rebinds ask for (nativeEnvPoll, nativeFxChainPoll ...)
        r.bind (0);                               // the overlay binds the Q group of the new state (the clear of the load was consumed by the tick above, this is the republish)
        r.run (kSettleRunMs);
        check (updateDisplays == 0, "(a) one effSetProgram, every settle wait passed: no audioMasterUpdateDisplay (got " + std::to_string (updateDisplays) + ")");
        check (! r.plugin->programEpochOpen(), "(a) the program epoch is closed once the Q binding is ready and polled");
        check (qValueReports >= synthyboy_mpc::QRouter::kCount, "(e) the 16 Q proxy values are still reported after the program change (got " + std::to_string (qValueReports) + ")");
        check (r.plugin->proxyNamesRequestedAt < 0, "(a) no refresh request is left pending");

        r.setProgram (2);
        check (r.programName() == r.plugin->programs[1].name, "(b) the second program's name at once");
        r.setProgram (0);
        r.run (50);
        r.bind (0);
        r.run (kSettleRunMs);
        check (updateDisplays == 0, "(b) two program changes in a row: still no audioMasterUpdateDisplay (got " + std::to_string (updateDisplays) + ")");

        // (c) a page switch after the program change: exactly the refresh it produces without one
        updateDisplays = 0;
        r.bind (16);
        r.run (kSettleRunMs);
        check (updateDisplays == baseline, "(c) a Q group switch after a program change makes the same refresh as without one (got " + std::to_string (updateDisplays) + ")");
    }

    // (d) an effSetChunk restore keeps its refresh
    {
        Rig r;
        r.bind (0);
        r.run (200);
        r.run (kSettleRunMs);
        r.setProgram (1);
        r.bind (0);
        r.run (200);
        void* chunk = nullptr;
        const VstIntPtr size = pluginDispatcher (&r.effect, effGetChunk, 0, 0, &chunk, 0.0f);
        check (size > 0 && chunk != nullptr, "(d) the instance gives a chunk");
        std::string copy (static_cast<const char*> (chunk), static_cast<size_t> (size));
        r.run (kSettleRunMs);
        updateDisplays = 0;
        pluginDispatcher (&r.effect, effSetChunk, 0, static_cast<VstIntPtr> (copy.size()), &copy[0], 0.0f);
        r.bind (0);
        r.run (kSettleRunMs);
        check (updateDisplays == 1, "(d) an effSetChunk restore makes its audioMasterUpdateDisplay (got " + std::to_string (updateDisplays) + ")");

        // a chunk restore right after a program change (the epoch still open) keeps its refresh too
        r.setProgram (2);
        updateDisplays = 0;
        pluginDispatcher (&r.effect, effSetChunk, 0, static_cast<VstIntPtr> (copy.size()), &copy[0], 0.0f);
        r.bind (0);
        r.run (kSettleRunMs);
        check (updateDisplays == 1, "(d) an effSetChunk right after effSetProgram keeps its refresh (got " + std::to_string (updateDisplays) + ")");
    }

    // (f) T-260: a Q group switch still waiting for its settle wait when effSetProgram comes is dropped (the host's re-read covers it)
    {
        Rig r;
        r.bind (0);
        r.run (200);
        r.run (kSettleRunMs);
        updateDisplays = 0;
        r.bind (16);              // a page switch by the user ...
        r.run (300);              // ... seen by the display thread, its refresh waits for the settle wait
        check (r.plugin->proxyNamesRequestedAt >= 0, "(f) the page switch's refresh request is pending");
        r.setProgram (1);         // ... and a program change before that wait ends
        r.bind (16);
        r.run (kSettleRunMs);
        check (updateDisplays == 0, "(f) a Q group switch followed by effSetProgram before the settle wait ends: no audioMasterUpdateDisplay (got " + std::to_string (updateDisplays) + ")");
        check (r.plugin->proxyNamesRequestedAt < 0, "(f) no request is left pending");   // (pageSwitchNamesPending alone is only the FX-tab-entered modifier of nativeUiPoll, no request)
    }

    // (g) T-261: the epoch of an instance the overlay does not show ends like the no-overlay case; one that is shown but not yet bound stays open
    {
        Rig r;
        r.bind (0);
        r.run (200);
        r.run (kSettleRunMs);
        updateDisplays = 0;
        r.shownSlot = 0;
        r.setProgram (1);         // shown, the overlay has not bound the new state yet
        for (int i = 0; i < 5; ++i)
            r.tick();
        check (r.plugin->programEpochOpen(), "(g) a shown instance whose Q binding is not ready keeps the epoch open");
        r.bind (0);               // bound now: closes after the second tick
        r.tick();
        r.tick();
        check (! r.plugin->programEpochOpen(), "(g) the shown instance's epoch closes after its Q binding is ready");

        r.shownSlot = 1;          // another instance is shown: this one is not rebound
        r.setProgram (2);
        r.tick();
        r.tick();
        r.tick();
        check (! r.plugin->programEpochOpen(), "(g) an instance the overlay does not show: the epoch is closed after the second tick");
        r.run (kSettleRunMs);
        check (updateDisplays == 0, "(g) ... and its program change made no audioMasterUpdateDisplay (got " + std::to_string (updateDisplays) + ")");
        r.shownSlot = 0;          // the instance is selected later: the overlay binds it, the request it raises is not the load's
        r.bind (16);
        r.run (kSettleRunMs);
        check (updateDisplays == 1, "(g) the refresh request raised when the instance is selected later reaches the host (got " + std::to_string (updateDisplays) + ")");
    }

    std::printf ("program_change_refresh_host: %d fail(s)\n", fails);
    return fails ? 1 : 0;
}
