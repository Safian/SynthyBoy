// a program change (effSetProgram) must cause NO audioMasterUpdateDisplay: the host re-reads every parameter and the program name by itself after it (m-121, m-122), and our request would start a
// second re-read. Everything else keeps its refresh: a page / Q group switch after the program change, and an effSetChunk restore.
// A fake audioMaster counts the opcodes; the display thread's polls run in liveLoop's order (macroNamePoll, nativeUiPoll, qPoll) on this thread, the overlay's Q binding is simulated (setGroup + the ready revision).
// A page switch schedules a refresh on the next display tick. Exercise that boundary one tick at a time.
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
    long long touchedMs = 0;   // the latest touch the simulated overlay saw
    Rig()
    {
        effect.object = plugin.get();
        effect.numParams = synthyboy_mpc::hostmap::hostParamCount();
        plugin->audioMaster = countingMaster;
        plugin->hostKnows.store (true, std::memory_order_release);
        plugin->overlaySlot.store (0, std::memory_order_relaxed);   // an overlay is attached: the Q binding is bound by it (simulated by bind)
        plugin->overlayLastTouchMs = [this] { return touchedMs; };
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
    /** Simulate continued polling and catch any extra refreshes. */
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

static constexpr int kSettleRunMs = 400;   // a few display ticks: a page-switch refresh follows the tick that raised it

int main()
{
    synthyboy_mpc::ui::QGroup::setWideDevice (true);   // the sixteen-knob device shows the Q names all the time; the last case is the four-knob one
    // The actual Macros page publishes all hardware slots. Host parameter names must follow
    // names across both rows, including Q16 after a rename (the OLED itself is host-owned).
    {
        Rig r;
        using namespace synthyboy_mpc::overlay;
        MacroUi page;
        UiStack stack;
        stack.openFull (MacroUi::kElementPage);
        for (bool wide : { false, true })
        {
            synthyboy_mpc::ui::QGroup::setWideDevice (wide);
            page.forgetQGroup();
            page.update (r.plugin->overlayView, stack, 1.0, {});
            for (int m = 0; m < synthyboy::kNumMacros; ++m)
            {
                const auto key = "macro." + std::to_string (m + 1);
                const int real = synthyboy::findParamIndex (synthyboy::hashKey (key.c_str()));
                check (r.plugin->qBank.target (m) == real, "Macro Q slot " + std::to_string (m + 1));
                const auto name = "Gesture " + std::to_string (m + 1);
                r.plugin->overlayView.setMacroName (m, name, r.plugin->overlayView.stateGeneration());
            }
            r.plugin->macroNamePoll();
            for (int m = 0; m < synthyboy::kNumMacros; ++m)
            {
                char buf[64] = {};
                const int index = synthyboy_mpc::hostmap::internalToHost (PluginInstance::qBase() + m);
                pluginDispatcher (&r.effect, effGetParamName, index, 0, buf, 0);
                check (std::string (buf) == "Gesture " + std::to_string (m + 1), "Q proxy name " + std::to_string (m + 1) + " = " + buf);
            }
        }
        // A name tap on the last card opens context 16, not the LFO shape keyboard.
        const auto nameRect = MacroUi::nameRect (15);
        page.touch ({ TouchEvent::Down, nameRect.x + 8, nameRect.y + 8, 1000 }, stack, r.plugin->overlayView, 1);
        page.touch ({ TouchEvent::Up, nameRect.x + 8, nameRect.y + 8, 2000 }, stack, r.plugin->overlayView, 2);
        page.update (r.plugin->overlayView, stack, 3, {});
        check (r.plugin->nativeTextEntryContext.load() == 16, "Macro 16 opens its own keyboard context");
        namespace te = synthyboy_mpc::textentry;
        r.plugin->nativeTextKeys.post (te::kKeyClear, 1000);
        r.plugin->nativeTextKeys.post ('X' - 31, 1001);
        r.plugin->nativeTextKeys.post ('L' - 31, 1002);
        r.plugin->nativeTextKeys.post (te::kKeyOk, 1003);
        page.update (r.plugin->overlayView, stack, 4, {});
        r.plugin->macroNamePoll();
        page.update (r.plugin->overlayView, stack, 5, {});
        check (r.plugin->nativeTextEntryContext.load() == 0, "Macro 16 keyboard closes on OK");
        check (page.bank() == 3, "Macro 16 focuses the fourth bank");
        char lastName[64] = {};
        const int q16 = synthyboy_mpc::hostmap::internalToHost (PluginInstance::qBase() + 15);
        pluginDispatcher (&r.effect, effGetParamName, q16, 0, lastName, 0);
        check (std::string (lastName) == "XL", "Q16 reports the name entered on the keyboard");
        // A macro card's label is the result of the same matrix assignment query
        // used by its targets page, not a baked image or its parameter value.
        auto targetText = [&] (int macro)
        {
            char buf[64] = {};
            const int index = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() +
                synthyboy_mpc::nativeui::kMacroText + synthyboy::kNumMacros + macro);
            pluginDispatcher (&r.effect, effGetParamDisplay, index, 0, buf, 0);
            return std::string (buf);
        };
        auto& view = r.plugin->overlayView;
        const auto slot0 = synthyboy::modSlotParams (0);
        const auto slot1 = synthyboy::modSlotParams (1);
        for (int slot = 0; slot < synthyboy::kNumModSlots; ++slot)
            uibind::writePlain (view, synthyboy::modSlotParams (slot).source, 0);
        page.update (view, stack, 110, {});
        check (targetText (15) == "NO TARGET", "Macro 16 initially has no target");
        uibind::writePlain (view, slot0.source, uibind::macroSource (16));
        uibind::writePlain (view, slot0.destination, synthyboy::modDestinationChoiceOf (
            synthyboy::findParamIndex (synthyboy::hashKey ("filter1.cutoff"))));
        page.update (view, stack, 220, {});
        check (targetText (15) == "1 TARGET", "Macro 16 has one target");
        check (targetText (0) == "NO TARGET", "Macro 1 does not inherit Macro 16 target");
        uibind::writePlain (view, slot1.source, uibind::macroSource (16));
        uibind::writePlain (view, slot1.destination, synthyboy::modDestinationChoiceOf (
            synthyboy::findParamIndex (synthyboy::hashKey ("osc1.level"))));
        uibind::writePlain (view, slot1.bypass, 1);
        page.update (view, stack, 330, {});
        check (targetText (15) == "2 TARGETS", "Macro 16 counts both routes including bypass");
        uibind::writePlain (view, slot0.source, 0);
        uibind::writePlain (view, slot1.source, 0);
        page.update (view, stack, 440, {});
        check (targetText (15) == "NO TARGET", "Macro 16 clears its target indication");
        synthyboy_mpc::ui::QGroup::setWideDevice (true);
        updateDisplays = 0;
    }

    // The baseline: a Q group switch alone makes exactly one refresh on the following tick.
    int baseline = 0;
    {
        Rig r;
        r.plugin->programs.size() >= 3 ? void() : check (false, "the repository has at least three programs");
        r.bind (0);
        r.run (200);
        updateDisplays = 0;
        r.bind (16);                 // a page switch by the user
        r.tick();
        check (updateDisplays == 0 && r.plugin->proxyNamesRequestedAt >= 0, "a Q group switch defers its refresh through the first tick");
        r.tick();
        check (updateDisplays == 1, "the next display tick refreshes the Q group");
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

    // (f) effSetProgram between the request tick and the flush tick supersedes the pending Q group refresh.
    {
        Rig r;
        r.bind (0);
        r.run (200);
        r.run (kSettleRunMs);
        updateDisplays = 0;
        r.bind (16);
        r.tick();
        check (updateDisplays == 0 && r.plugin->proxyNamesRequestedAt >= 0 &&
               (r.plugin->proxyReasons & PluginInstance::kReasonQGroup) != 0, "(f) the page switch's Q group refresh is pending");
        r.setProgram (1);         // before the next tick can flush the request
        r.bind (16);
        r.run (kSettleRunMs);
        check (updateDisplays == 0, "(f) a Q group switch followed by effSetProgram before the next tick: no audioMasterUpdateDisplay (got " + std::to_string (updateDisplays) + ")");
        check (r.plugin->proxyNamesRequestedAt < 0, "(f) no request is left pending");   // (pageSwitchNamesPending alone is only the FX-tab-entered modifier of nativeUiPoll, no request)
    }

    // (g) the epoch of an instance the overlay does not show ends like the no-overlay case; one that is shown but not yet bound stays open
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

    // (h) a refresh makes the host read its whole parameter list and serve no touch meanwhile: one that brings no new name is not sent, and on a four-knob device one that brings only Q names waits
    for (const bool wide : { true, false })
    {
        synthyboy_mpc::ui::QGroup::setWideDevice (wide);
        const std::string device = wide ? "(h, 16 knobs) " : "(h, 4 knobs) ";
        Rig r;
        r.plugin->touchRestMs = 2000;
        r.bind (0);
        r.run (200);
        r.run (kSettleRunMs);
        updateDisplays = 0;
        r.plugin->requestNativeControlNames();
        r.run (kSettleRunMs);
        check (updateDisplays == 0, device + "the same names are not sent again (got " + std::to_string (updateDisplays) + ")");

        r.touchedMs = PluginInstance::steadyMs();
        r.bind (16);
        r.run (kSettleRunMs);
        check (updateDisplays == (wide ? 1 : 0), device + "a Q group switch under a finger (got " + std::to_string (updateDisplays) + ")");
        pluginSetParameter (&r.effect, synthyboy_mpc::hostmap::internalToHost (PluginInstance::qBase()), 0.25f);   // a knob turns: its name is on screen
        r.tick();
        check (updateDisplays == 1, device + "a turning knob brings the names at once (got " + std::to_string (updateDisplays) + ")");

        r.touchedMs = PluginInstance::steadyMs() - r.plugin->touchRestMs;
        r.bind (0);
        r.run (kSettleRunMs);
        r.touchedMs = 0;
        if (! wide)
            check (updateDisplays == 1, device + "the rest counts from the page switch too");
        r.run (static_cast<int> (r.plugin->touchRestMs));
        check (updateDisplays == 2, device + "a rested screen brings the names (got " + std::to_string (updateDisplays) + ")");
    }

    std::printf ("program_change_refresh_host: %d fail(s)\n", fails);
    return fails ? 1 : 0;
}
