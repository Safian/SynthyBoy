// The source name of an oscillator follows its table on every path that changes it, in both places that show it: the header of the Osc A..D page (the source cell of kOscAbcSettings) and the source dropdown of the
// Play page's oscillator panel (the Second field of kPlayOsc). Paths: a Q-Link turn (Q4 of the Basic group is the table), the touch list (the overlay's own write), host automation (a write to the engine parameter),
// the type and a preset (effSetProgram). The value of both cells is always 0, so the host re-reads their display text only when told the names changed (audioMasterUpdateDisplay): the plugin asks for that refresh
// when the page publishes another label (PluginInstance::pollLabelNotice, one helper for both) and writes the osc_source_label_* / play_osc_source_label_* lines of the status file.
// The display thread's settle wait is skipped by flushing with a later clock.
// Usage: osc_source_label_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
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

/** The two places: `play` false = the header of the Osc A page, true = the Play page's oscillator panel. */
static void runPlace (bool play)
{
    namespace ov = synthyboy_mpc::overlay;
    namespace n = synthyboy_mpc::nativeui::osc;
    const std::string where = play ? "Play panel" : "Osc header";
    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = synthyboy_mpc::hostmap::hostParamCount();
    const int voices = synthyboy_mpc::hostmap::internalToHost (
        PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscAbcSettings + n::AbcUnisonCount);
    if (! play)
    {
        VstParameterProperties props {};
        check (voices >= 0 && pluginDispatcher (&effect, effGetParameterProperties, voices, 0, &props, 0.0f) == 1
                && (props.flags & kVstParameterUsesIntegerMinMax) != 0 && (props.flags & kVstParameterUsesIntStep) != 0
                && props.minInteger == 1
                && props.maxInteger == 16 && props.stepInteger == 1 && props.stepFloat == 1.0f / 15.0f,
               "Unison Voices exposes its integer range and step before the OSC page opens");
    }
    plugin->audioMaster = countingMaster;
    plugin->hostKnows.store (true, std::memory_order_release);
    plugin->overlaySlot.store (0, std::memory_order_relaxed);
    plugin->overlayShownSlot = [] { return 0; };
    plugin->programs = synthyboy_mpc::loadPrograms (std::string (SYNTHYBOY_REPO_ROOT) + "/content/presets");

    auto& view = plugin->overlayView;
    ov::UiStack stack, playStack;   // the Osc page is open on its full page, the Play page is the main one
    stack.openFull (ov::OscPageUi::kElementPage);
    ov::OscPageUi page;
    page.setHostBackground (true);
    ov::page::Input pin;
    pin.instance = 1;   // Osc A
    ov::PlayView playView (1, -1.0);
    double now = 100.0;

    const int wavetable = static_cast<int> (synthyboy::findParamByKey ("osc1.wavetable") - synthyboy::paramTable());
    const int hostIndex = play
        ? synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kPlayOsc + 1 + synthyboy_mpc::nativeui::playoscui::Second)
        : synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscAbcSettings + n::AbcSource);
    check (hostIndex >= 0, where + ": the source cell has a host index");

    // one tick of the overlay thread (the page publishes) and one of the display thread (the poll), then the settle wait of the refresh
    const auto tick = [&] {
        now += 100.0;
        if (play)
        {
            ov::ViewInput in;
            in.instance = &view;
            in.io = &view;
            in.ui = &playStack;
            in.nowMs = now;
            playView.update (in);
            plugin->nativePlayOscPoll (&effect);
        }
        else
        {
            page.update (view, stack, now, pin);
            plugin->nativeOscSettingsPoll (&effect);
        }
        plugin->flushProxyNames (&effect, PluginInstance::steadyMs() + 100000);
    };
    // what the page itself shows as the source name
    const auto shownLabel = [&]() -> std::string {
        if (! play)
            return page.ui().nativeSourceLabel();
        const auto name = std::atomic_load (&plugin->nativePlayOscSourceName);
        return name ? *name : std::string();
    };
    const auto hostText = [&] {
        char buf[128] = {};
        pluginDispatcher (&effect, effGetParamDisplay, hostIndex, 0, buf, 0.0f);
        return std::string (buf);
    };
    const std::string key = play ? "play_osc_source_label" : "osc_source_label";
    const auto statusLabel = [&] {
        std::string s;
        view.diagnostics (s);
        const std::string tag = "\n" + key + ": ";
        const size_t at = s.find (tag);
        return at == std::string::npos ? std::string ("<none>") : s.substr (at + tag.size(), s.find ('\n', at + 1) - at - tag.size());
    };
    const auto expectFollows = [&](const char* path, const std::string& before) {
        const std::string p = where + ", " + path;
        updateDisplays = 0;
        tick();
        const std::string shown = shownLabel();
        check (! shown.empty() && shown != before, p + ": the page's source name is another one (" + before + " -> " + shown + ")");
        check (statusLabel() == shown, p + ": the status line " + key + " is the page's name (" + statusLabel() + " / " + shown + ")");
        check (hostText() == shown, p + ": the host's display text of the source cell is the page's name (" + hostText() + " / " + shown + ")");
        check (updateDisplays == 1, p + ": the host is told the names changed once (got " + std::to_string (updateDisplays) + ")");
        tick();
        check (updateDisplays == 1, p + ": no second refresh while the name stays");
        return shown;
    };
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
    const auto counted = [&] {
        const auto& notice = play ? plugin->playOscLabel : plugin->oscSourceLabelNotice;
        return notice.refreshes.load() + notice.discarded.load();
    };

    // the page is up on a wavetable oscillator: its first name is published and the start-up refresh is over
    tick();
    tick();
    if (! play)
    {
        pluginSetParameter (&effect, voices, 7.0f / 15.0f);
        tick();
        char readback[128] {};
        pluginDispatcher (&effect, effGetParamDisplay, voices, 0, readback, 0.0f);
        check (std::strcmp (readback, "8") == 0, "the voice count is reported as the integer set by the native field");
    }
    std::string label = shownLabel();
    check (! label.empty(), where + ": a source name for the wavetable oscillator");

    // 1. the Q-Link: Q4 of the Basic group is the table (status file: q_knob_4 target = the index of osc1.wavetable)
    check (plugin->qBank.target (3) == wavetable, where + ": Q4 is osc1.wavetable (status q_knob_4: target " + std::to_string (plugin->qBank.target (3)) + ")");
    plugin->qReadyRevision.store (plugin->qBindingState.load(), std::memory_order_release);
    turnQ4 (+1);
    label = expectFollows ("Q-Link turn", label);
    turnQ4 (-1);
    label = expectFollows ("Q-Link turn back", label);
    // 2. the touch list: the overlay writes the table itself
    view.writeParam (wavetable, 0.6f);
    label = expectFollows ("touch list", label);
    // 3. host automation: a write to the engine parameter
    setInternalParameter (&effect, wavetable, 0.15f);
    label = expectFollows ("host automation", label);
    // 4. the type: another type shows another source name (Sub: the waveform)
    {
        const int type = static_cast<int> (synthyboy::findParamByKey ("osc1.type") - synthyboy::paramTable());
        view.writeParam (type, synthyboy::toNormalised (synthyboy::paramTable()[type], static_cast<float> (synthyboy::kOscTypeSub)));
        label = expectFollows ("type knob", label);
        view.writeParam (type, 0.0f);
        label = expectFollows ("type back", label);
    }
    // 5. a preset: effSetProgram opens the program epoch, the host's own re-read covers the names (the request is discarded, m-121 / m-122); the page still publishes the new name in the same update
    //    as the new curve and the host reads it at once
    {
        const unsigned long before = counted();
        int pick = -1;
        for (size_t i = 0; i < plugin->programs.size() && pick < 0; ++i)
        {
            pluginDispatcher (&effect, effSetProgram, 0, static_cast<VstIntPtr> (i + 1), nullptr, 0.0f);
            tick();
            if (shownLabel() != label)
                pick = static_cast<int> (i);
        }
        check (pick >= 0, where + ": a preset with another oscillator A source name exists");
        const std::string shown = shownLabel();
        check (statusLabel() == shown && hostText() == shown, where + ", preset: the status line and the host's display text are the new preset's name (" + shown + ")");
        check (counted() > before, where + ", preset: the name change was asked for or discarded by the program epoch");
    }
}

static void runOscHardwareInput()
{
    namespace ov = synthyboy_mpc::overlay;
    namespace n = synthyboy_mpc::nativeui::oscdetail;
    namespace hm = synthyboy_mpc::hostmap;
    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = hm::hostParamCount();
    plugin->audioMaster = [](AEffect*, VstInt32 opcode, VstInt32, VstIntPtr, void*, float) -> VstIntPtr {
        static VstTimeInfo playing {};
        playing.flags = kVstTransportPlaying;
        return opcode == audioMasterGetTime ? reinterpret_cast<VstIntPtr> (&playing) : 0;
    };
    const int snap = static_cast<int> (synthyboy::findParamByKey ("osc1.transpose_snap") - synthyboy::paramTable());
    const int toggle = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscDetail + n::kValue + n::kSetupHardwareSlot);
    check (toggle >= 0, "the native OSC hardware input toggle has a host handle");
    auto& view = plugin->overlayView;
    view.writeParam (snap, synthyboy::toNormalised (synthyboy::paramTable()[snap], 4096.0f));
    ov::UiStack stack;
    stack.openFull (ov::OscPageUi::kElementPage);
    ov::OscPageUi page;
    page.setHostBackground (true);
    ov::page::Input pin;
    pin.instance = 1;
    double now = 0.0;
    const auto tick = [&] {
        page.update (view, stack, now += 20.0, pin);
        plugin->nativeOscDetailPoll (&effect);
    };
    const auto send = [&](int note, int velocity, bool live = true) {
        VstMidiEvent input {};
        input.type = kVstMidiType;
        input.byteSize = sizeof input;
        input.flags = live ? kVstMidiEventIsRealtime : 0;
        input.midiData[0] = static_cast<char> (0x90);
        input.midiData[1] = static_cast<char> (note);
        input.midiData[2] = static_cast<char> (velocity);
        VstEvents events {};
        events.numEvents = 1;
        events.events[0] = reinterpret_cast<VstEvent*> (&input);
        pluginDispatcher (&effect, effProcessEvents, 0, 0, &events, 0.0f);
    };

    tick();
    stack.openDetail (ov::OscUi::kPageSetup);
    tick();
    send (60, 100);
    tick();
    check (view.param (snap) == 4096.0f, "a live note leaves Transpose Snap alone while its hardware switch is off");

    pluginSetParameter (&effect, toggle, 1.0f);
    tick();
    check (pluginGetParameter (&effect, toggle) == 1.0f, "the hardware switch reports armed");
    send (60, 100);
    tick();
    check (view.param (snap) == 4097.0f, "MIDI note C turns on pitch class C and keeps Snap Note");
    synthyboy::Event sounded {};
    check (plugin->eventInbox.pop (sounded) && plugin->eventInbox.pop (sounded) && sounded.type == synthyboy::Event::NoteOn,
           "the armed note still reaches the instrument");
    send (72, 0);
    send (61, 100, false);
    tick();
    check (view.param (snap) == 4097.0f, "a note-off and a playing sequence note leave the mask unchanged");
    send (72, 100);
    send (64, 100);
    send (76, 100);
    tick();
    check (view.param (snap) == 4096.0f, "a higher C turns C off and two batched E notes cancel");

    const auto ticket = plugin->oscSnapInput.ticket();
    stack.back();
    tick();
    plugin->oscSnapInput.noteOn (ticket, 62);
    send (62, 100);
    stack.openDetail (ov::OscUi::kPageSetup);
    tick();
    check (pluginGetParameter (&effect, toggle) == 0.0f && view.param (snap) == 4096.0f,
           "leaving Setup disarms the switch and drops MIDI events from the old session");
}

int main()
{
    runPlace (false);
    runPlace (true);
    runOscHardwareInput();
    if (fails == 0)
        std::printf ("osc_source_label_host: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
