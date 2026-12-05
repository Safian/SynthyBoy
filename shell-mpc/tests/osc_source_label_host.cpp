// The header name of the Osc A..D source cell follows the oscillator's table on every path that changes it: a Q-Link turn (Q4 of the Basic group is the table), the touch list (the overlay's own write), host
// automation (a write to the engine parameter) and a preset (effSetProgram). The cell's value is always 0, so the host re-reads its display text only when told the names changed (audioMasterUpdateDisplay);
// the plugin asks for that refresh when the page publishes another label (PluginInstance::oscSourceLabelPoll) and writes the osc_source_label_* lines of the status file.
// The display thread's settle wait is skipped by flushing with a later clock.
// Usage: osc_source_label_host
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
static VstIntPtr countingMaster (AEffect*, VstInt32 opcode, VstInt32, VstIntPtr, void*, float)
{
    if (opcode == audioMasterUpdateDisplay)
        ++updateDisplays;
    return opcode == audioMasterVersion ? 2400 : 0;
}

int main()
{
    namespace ov = synthyboy_mpc::overlay;
    namespace n = synthyboy_mpc::nativeui::osc;
    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = synthyboy_mpc::hostmap::hostParamCount();
    plugin->audioMaster = countingMaster;
    plugin->hostKnows.store (true, std::memory_order_release);
    plugin->overlaySlot.store (0, std::memory_order_relaxed);
    plugin->overlayShownSlot = [] { return 0; };
    plugin->programs = synthyboy_mpc::loadPrograms (std::string (SYNTHYBOY_REPO_ROOT) + "/content/presets");

    auto& view = plugin->overlayView;
    ov::OscPageUi page;
    page.setHostBackground (true);
    ov::UiStack stack;
    stack.openFull (ov::OscPageUi::kElementPage);
    ov::page::Input pin;
    pin.instance = 1;   // Osc A
    double now = 100.0;

    const int wavetable = static_cast<int> (synthyboy::findParamByKey ("osc1.wavetable") - synthyboy::paramTable());
    const int hostIndex = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscAbcSettings + n::AbcSource);
    check (hostIndex >= 0, "the source cell of the Osc A..D settings has a host index");

    // a hardware turn of Q4: the host is told the value of the target, then writes it one 1/128 increment at a time (the status file: q_step_travel 6/128 per step of a stepped target)
    const auto turnQ4 = [&](int direction) {
        std::this_thread::sleep_for (std::chrono::milliseconds (150));   // past the settle window of the router after a step (QRouter::kStepCooldownMs)
        plugin->qPoll (&effect);
        float v = plugin->qBank.value (3);
        for (int i = 0; i < 8; ++i)
        {
            v = std::min (1.0f, std::max (0.0f, v + static_cast<float> (direction) / 128.0f));
            setInternalParameter (&effect, PluginInstance::qBase() + 3, v);
        }
    };

    // one tick of the overlay thread (the page publishes) and one of the display thread (the poll), then the settle wait of the refresh
    const auto tick = [&] {
        now += 100.0;
        page.update (view, stack, now, pin);
        plugin->nativeOscSettingsPoll (&effect);
        plugin->flushProxyNames (&effect, PluginInstance::steadyMs() + 100000);
    };
    const auto hostText = [&] {
        char buf[128] = {};
        pluginDispatcher (&effect, effGetParamDisplay, hostIndex, 0, buf, 0.0f);
        return std::string (buf);
    };
    const auto status = [&] {
        std::string out;
        view.diagnostics (out);
        return out;
    };
    const auto statusLabel = [&] {
        const std::string s = status();
        const size_t at = s.find ("osc_source_label: ");
        return at == std::string::npos ? std::string ("<none>") : s.substr (at + 18, s.find ('\n', at) - at - 18);
    };
    /** After the write: the page's cell, the status line and the host's display text say the same new name, and the host was told the names changed exactly once. */
    const auto expectFollows = [&] (const char* path, const std::string& before) {
        updateDisplays = 0;
        tick();
        const std::string shown = std::string (page.ui().nativeSourceLabel());
        check (! shown.empty() && shown != before, std::string (path) + ": the page's source name is another one (" + before + " -> " + shown + ")");
        check (statusLabel() == shown, std::string (path) + ": the status line osc_source_label is the page's name (" + statusLabel() + " / " + shown + ")");
        check (hostText() == shown, std::string (path) + ": the host's display text of the source cell is the page's name (" + hostText() + " / " + shown + ")");
        check (updateDisplays == 1, std::string (path) + ": the host is told the names changed once (got " + std::to_string (updateDisplays) + ")");
        tick();
        check (updateDisplays == 1, std::string (path) + ": no second refresh while the name stays");
        return shown;
    };

    // the page is up on a wavetable oscillator: its first name is published and the start-up refresh is over
    tick();
    tick();
    check (std::string (page.ui().nativeSourceLabel()).size() > 0, "the page shows a source name for the wavetable oscillator");
    std::string label = std::string (page.ui().nativeSourceLabel());

    // 1. the Q-Link: Q4 of the Basic group is the table (status file: q_knob_4 target = the index of osc1.wavetable)
    {
        check (plugin->qBank.target (3) == wavetable, "Q4 of the Basic group is osc1.wavetable (status q_knob_4: target " + std::to_string (plugin->qBank.target (3)) + ")");
        plugin->qReadyRevision.store (plugin->qBindingState.load(), std::memory_order_release);
        turnQ4 (+1);
        label = expectFollows ("Q-Link turn", label);
        turnQ4 (-1);
        label = expectFollows ("Q-Link turn back", label);
    }
    // 2. the touch list: the overlay writes the table itself
    {
        view.writeParam (wavetable, 0.6f);
        label = expectFollows ("touch list", label);
    }
    // 3. host automation: a write to the engine parameter
    {
        setInternalParameter (&effect, wavetable, 0.15f);
        label = expectFollows ("host automation", label);
    }
    // 4. the type: another type shows another source name (Sub: the waveform)
    {
        const int type = static_cast<int> (synthyboy::findParamByKey ("osc1.type") - synthyboy::paramTable());
        view.writeParam (type, synthyboy::toNormalised (synthyboy::paramTable()[type], static_cast<float> (synthyboy::kOscTypeSub)));
        label = expectFollows ("type knob", label);
        view.writeParam (type, 0.0f);
        label = expectFollows ("type back", label);
    }
    // 5. a preset: effSetProgram opens the program epoch, the host's own re-read covers the names (the request is discarded, m-121 / m-122); the page still publishes the new name in the same update as the
    //    new curve and the host reads it from the status (display text) at once
    {
        int pick = -1;
        for (size_t i = 0; i < plugin->programs.size() && pick < 0; ++i)
        {
            pluginDispatcher (&effect, effSetProgram, 0, static_cast<VstIntPtr> (i + 1), nullptr, 0.0f);
            tick();
            if (std::string (page.ui().nativeSourceLabel()) != label)
                pick = static_cast<int> (i);
        }
        check (pick >= 0, "a preset with another oscillator A source name exists");
        const std::string shown = std::string (page.ui().nativeSourceLabel());
        check (statusLabel() == shown && hostText() == shown, "preset: the status line and the host's display text are the new preset's name (" + shown + ")");
        check (plugin->oscSourceLabelRefreshes.load() + plugin->oscSourceLabelDiscarded.load() >= 6, "preset: every name change was counted, asked for or discarded by the program epoch");
    }

    if (fails == 0)
        std::printf ("osc_source_label_host: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
