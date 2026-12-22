// The source name of an oscillator follows its table on every path that changes it, in both places that show it: the header of the Osc A..D page (the source cell of kOscAbcSettings) and the source dropdown of the
// Play page's oscillator panel (the Second field of kPlayOsc). Paths: a Q-Link turn (Q4 of the Basic group is the table), the touch list (the overlay's own write), host automation (a write to the engine parameter),
// the type and a preset (effSetProgram). The value of both cells is always 0, so the host re-reads their display text only when told the names changed (audioMasterUpdateDisplay): the plugin asks for that refresh
// when the page publishes another label (PluginInstance::pollLabelNotice, one helper for both) and writes the osc_source_label_* / play_osc_source_label_* lines of the status file.
// The display thread's settle wait is skipped by flushing with a later clock.
// Usage: osc_source_label_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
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
        ? synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kPlayOscSource)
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
        plugin->proxyFlushTick += 2;   // past the tick after the request: a waiting page switch refresh is sent
        plugin->flushProxyNames (&effect);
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

    // 1. the Q-Link: on Play compact Q4 is osc1.wavetable; on Osc A standalone Q1..Q4 are Detune/Blend/Phase/Rand (5685a4e30)
    if (play)
    {
        check (plugin->qBank.target (3) == wavetable, where + ": Q4 is osc1.wavetable (status q_knob_4: target " + std::to_string (plugin->qBank.target (3)) + ")");
        plugin->qReadyRevision.store (plugin->qBindingState.load(), std::memory_order_release);
        turnQ4 (+1);
        label = expectFollows ("Q-Link turn", label);
        turnQ4 (-1);
        label = expectFollows ("Q-Link turn back", label);
    }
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
    if (! play)
    {
        namespace nu = synthyboy_mpc::nativeui;
        const int type = synthyboy::findParamIndex (synthyboy::hashKey ("osc1.type"));
        const auto caption = [&] (int field) {
            char text[128] {};
            const int host = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + nu::kOscAbcSettings + field);
            pluginDispatcher (&effect, effGetParamName, host, 0, text, 0.0f);
            return std::string (text);
        };
        const auto select = [&] (int kind, float polarity, const char* name) {
            view.writeParam (type, synthyboy::toNormalised (synthyboy::paramTable()[type], static_cast<float> (kind)));
            tick();
            check (plugin->nativeUiValue (nu::kOscPositionPolarity) == polarity, "the position face follows the oscillator type");
            if (name)
                check (caption (n::AbcPosition) == name, std::string ("position name is ") + name);
        };
        select (synthyboy::kOscTypeSample, 1.0f, "SCAN");
        check (caption (n::AbcDensity) == "PHASE", "Sample shows PHASE on its centered dial");
        select (synthyboy::kOscTypeMultisample, 1.0f, "TIMBRE");
        check (caption (n::AbcDensity) == "RAND" && plugin->nativeOscSettings.at (n::abcSettingIndex (n::AbcDensity)).cell().target
               == synthyboy::findParamIndex (synthyboy::hashKey ("osc1.random_phase")), "Multisample retargets the centered dial to RAND");
        select (synthyboy::kOscTypeSpectral, 0.5f, "POSITION");
        select (synthyboy::kOscTypeGranular, 0.5f, "SCAN");
        select (synthyboy::kOscTypeSub, 0.0f, nullptr);
        select (synthyboy::kOscTypeWavetable, 0.5f, "FRAME");
    }
    else
    {
        namespace nu = synthyboy_mpc::nativeui;
        namespace po = nu::playoscui;
        const int base = PluginInstance::nativeUiBase();
        const int caption = synthyboy_mpc::hostmap::internalToHost (base + nu::kPlayOsc);
        const auto outputName = [&] {
            char text[128] {};
            pluginDispatcher (&effect, effGetParamDisplay, caption, 0, text, 0.0f);
            return std::string (text);
        };
        const int filter = synthyboy::findParamIndex (synthyboy::hashKey ("noise.filter"));
        const int pan = synthyboy::findParamIndex (synthyboy::hashKey ("noise.pan"));
        const float initialPan = view.param (pan);
        check (outputName() == "PAN", "Play oscillator dial shows PAN");
        view.writeParam (synthyboy::findParamIndex (synthyboy::hashKey ("noise.on")), 1.0f);
        view.setPlaySelection (0, po::kSources);
        tick();
        check (outputName() == "FILTER", "Play Noise dial shows FILTER");
        const int filterHost = synthyboy_mpc::hostmap::engineToHost (filter);
        pluginSetParameter (&effect, filterHost, 0.75f);
        tick();
        check (std::fabs (view.param (filter) - 50.0f) < 0.01f && view.param (pan) == initialPan,
               "Play Noise bipolar dial writes FILTER and leaves PAN alone");
        check (std::fabs (pluginGetParameter (&effect, filterHost) - 0.75f) < 0.001f, "Play Noise readback follows FILTER");
        const int oscPan = synthyboy::findParamIndex (synthyboy::hashKey ("osc1.pan"));
        const float initialOscPan = view.param (oscPan);
        pluginSetParameter (&effect, filterHost, 0.25f);
        view.setPlaySelection (0, 1);
        tick();
        check (outputName() == "PAN" && std::fabs (view.param (filter) + 50.0f) < 0.01f && view.param (oscPan) == initialOscPan,
               "switching to Osc A does not redirect a Noise FILTER write to PAN");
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
    synthyboy::Event sounded[2] {};
    bool stopped = false;
    check (plugin->eventInbox.drain (sounded, 2, stopped) == 2 && ! stopped && sounded[1].type == synthyboy::Event::NoteOn,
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

static bool writeMinimalWav (const std::filesystem::path& path)
{
    std::error_code ec;
    std::filesystem::create_directories (path.parent_path(), ec);
    std::ofstream out (path, std::ios::binary | std::ios::trunc);
    if (! out)
        return false;
    const uint32_t dataBytes = 64 * 2;
    const uint32_t riffBytes = 36 + dataBytes;
    auto u32 = [&] (uint32_t v) { out.write (reinterpret_cast<const char*> (&v), 4); };
    auto u16 = [&] (uint16_t v) { out.write (reinterpret_cast<const char*> (&v), 2); };
    out.write ("RIFF", 4); u32 (riffBytes); out.write ("WAVE", 4);
    out.write ("fmt ", 4); u32 (16); u16 (1); u16 (1); u32 (44100); u32 (88200); u16 (2); u16 (16);
    out.write ("data", 4); u32 (dataBytes);
    for (int i = 0; i < 64; ++i)
        u16 (static_cast<uint16_t> (i == 0 ? 12000 : 0));
    return out.good();
}

static void runNoiseSample()
{
    namespace ov = synthyboy_mpc::overlay;
    namespace n = synthyboy_mpc::nativeui::osc;
    namespace nb = synthyboy_mpc::nativeui::modboard;
    namespace hm = synthyboy_mpc::hostmap;
    namespace fs = std::filesystem;

    auto tmpl = (fs::temp_directory_path() / "synthyboy-noise-XXXXXX").string();
    const char* dir = ::mkdtemp (tmpl.data());
    check (dir != nullptr, "create a private noise sample fixture directory");
    if (dir == nullptr)
        return;
    const fs::path tmp = dir;
    std::error_code ec;
    const fs::path wav = tmp / "NoiseBank" / "ClickTest.wav";
    check (writeMinimalWav (wav), "noise sample test WAV written");

    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = hm::hostParamCount();
    plugin->audioMaster = countingMaster;
    plugin->hostKnows.store (true, std::memory_order_release);
    plugin->overlaySlot.store (0, std::memory_order_relaxed);
    plugin->overlayShownSlot = [] { return 0; };
    plugin->contentDirPath = tmp.string();
    plugin->contentStore = std::make_unique<synthyboy::UserContentStore> (tmp.string());
    plugin->engine->setContentStore (plugin->contentStore.get());

    const int sourceHost = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscAbcSettings + n::AbcSource);
    const int soundHost = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscAbcSettings + 8);
    const int listTitleHost = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::modBoardOffset (nb::ListTitle));
    const int listRow0Host = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::modBoardOffset (nb::ListRow));
    const int noiseType = static_cast<int> (synthyboy::findParamByKey ("noise.type") - synthyboy::paramTable());
    const int noiseSample = static_cast<int> (synthyboy::findParamByKey ("noise.sample") - synthyboy::paramTable());
    check (sourceHost >= 0 && soundHost >= 0 && listTitleHost >= 0 && listRow0Host >= 0,
           "noise sample host handles exist");

    auto& view = plugin->overlayView;
    ov::UiStack stack;
    stack.openFull (ov::OscPageUi::kElementPage);
    ov::OscPageUi page;
    page.setHostBackground (true);
    ov::page::Input pin;
    pin.instance = 5;   // Noise
    double now = 100.0;
    const auto tick = [&] {
        now += 100.0;
        page.update (view, stack, now, pin);
        plugin->nativeUiPoll (&effect);
        plugin->proxyFlushTick += 2;   // past the tick after the request: a waiting page switch refresh is sent
        plugin->flushProxyNames (&effect);
    };
    const auto displayOf = [&] (int host) {
        char buf[128] = {};
        pluginDispatcher (&effect, effGetParamDisplay, host, 0, buf, 0.0f);
        return std::string (buf);
    };

    const auto* noiseOn = synthyboy::findParamByKey ("noise.on");
    view.writeParam (static_cast<int> (noiseOn - synthyboy::paramTable()), 1.0f);

    // Generator mode keeps its noise.sample generator choices and keeps AbcSource inactive.
    view.writeParam (noiseSample, synthyboy::toNormalised (synthyboy::paramTable()[noiseSample], 3.0f));
    tick();
    tick();
    check (plugin->nativeOscSettings.layout() == n::SettingsNoise, "Noise generator mode uses SettingsNoise");
    check (std::lround (view.param (noiseSample)) == 3, "noise.sample keeps chosen generator before Sample switch");
    check (soundHost >= 0 && plugin->nativeOscSettings.at (8).cell().target == noiseSample,
           "Noise generator slot retains noise.sample binding");

    // Sample mode switches to SettingsNoiseSample, enables the shared source opener.
    view.writeParam (noiseType, 1.0f);
    tick();
    tick();
    check (plugin->nativeOscSettings.layout() == n::SettingsNoiseSample, "Noise Sample mode uses SettingsNoiseSample");
    check (displayOf (sourceHost) == "NO SAMPLE", "Noise Sample mode starts with NO SAMPLE label (" + displayOf (sourceHost) + ")");

    // Open the shared Sample selector via the native header opener and pick ClickTest.wav from PLUGIN CONTENT / NoiseBank.
    pluginSetParameter (&effect, sourceHost, 1.0f);
    tick();
    check (plugin->nativeModBoard.layout() == 2 && ! displayOf (listTitleHost).empty() && ! displayOf (listRow0Host).empty(),
           "tapping Noise Sample selector opens non-empty shared browser (" + displayOf (listTitleHost) + ")");

    auto& openGuard = synthyboy_mpc::nativeui::choicelist::ChoiceList::openGuardMs();
    const double guardMs = openGuard;
    openGuard = 0.0;
    for (const char* entry : { "PLUGIN CONTENT", "NoiseBank", "ClickTest.wav" })
    {
        int rowHost = -1;
        for (int row = 0; row < nb::kListRows; ++row)
        {
            const int host = hm::internalToHost (PluginInstance::nativeUiBase()
                + synthyboy_mpc::nativeui::modBoardOffset (nb::ListRow + row));
            if (displayOf (host) == entry)
            {
                rowHost = host;
                break;
            }
        }
        check (rowHost >= 0, std::string ("find the Noise browser row: ") + entry);
        if (rowHost < 0)
            break;
        pluginSetParameter (&effect, rowHost, 1.0f);
        tick();
        tick();
    }
    openGuard = guardMs;
    view.clearNativeScreenListRequested();
    page.ui().closeOwnedList (stack, view);
    tick();
    for (int wait = 0; wait < 20; ++wait)
    {
        if (const auto c = view.content(); c && ! c->samples.empty())
            break;
        std::this_thread::sleep_for (std::chrono::milliseconds (10));
        plugin->contentPoll();
    }
    tick();
    tick();
    const auto loadedContent = view.content();
    const bool boundToNoise = loadedContent != nullptr && std::any_of (loadedContent->samples.begin(), loadedContent->samples.end(),
                                           [] (const synthyboy::ContentSample& s) { return s.osc == synthyboy::kNoiseSampleOsc; });
    std::string loadMessage;
    view.contentLoad (&loadMessage);
    const auto prepared = plugin->engine->preparedOscContent();
    constexpr int noiseSlot = synthyboy::kNoiseSampleOsc - 1;
    using Kind = synthyboy::ContentSlotKind;
    check (prepared && synthyboy::contentSlotUsable (*prepared, Kind::sample, noiseSlot),
           "the decoded Noise sample is usable in the fifth slot");
    if (prepared)
    {
        check (! synthyboy::contentSlotUsable (*prepared, Kind::wavetable, noiseSlot)
               && ! synthyboy::contentSlotUsable (*prepared, Kind::multisample, noiseSlot),
               "the extra Noise slot is exclusive to samples");
        check (! synthyboy::contentSlotUsable (*prepared, Kind::sample, -1)
               && ! synthyboy::contentSlotUsable (*prepared, Kind::sample, noiseSlot + 1),
               "an invalid sample slot is rejected");
    }
    check (boundToNoise, "selecting a WAV in Noise Sample mode binds kNoiseSampleOsc (" + loadMessage + ")");
    check (displayOf (sourceHost) == "ClickTest", "Noise Sample header shows selected sample name (" + displayOf (sourceHost) + ")");
    check (std::lround (view.param (noiseSample)) == 3, "noise.sample generator choice is preserved after loading Noise Sample");

    view.writeParam (noiseType, 0.0f);
    tick();
    check (plugin->nativeOscSettings.layout() == n::SettingsNoise && std::lround (view.param (noiseSample)) == 3,
           "switching back to Noise generator keeps noise.sample untouched");
    view.writeParam (noiseType, 1.0f);
    tick();
    check (displayOf (sourceHost) == "ClickTest", "switching back to Sample restores selected sample name");

    fs::remove_all (tmp, ec);
}

static void runSourceDropdownOpenTransitions()
{
    namespace ov = synthyboy_mpc::overlay;
    namespace n = synthyboy_mpc::nativeui::osc;
    namespace nb = synthyboy_mpc::nativeui::modboard;
    namespace hm = synthyboy_mpc::hostmap;

    {
        const std::string cname = "popup";
        auto plugin = std::make_unique<PluginInstance>();
        AEffect effect {};
        effect.object = plugin.get();
        effect.numParams = hm::hostParamCount();
        plugin->audioMaster = countingMaster;
        plugin->hostKnows.store (true, std::memory_order_release);
        plugin->overlaySlot.store (0, std::memory_order_relaxed);
        plugin->overlayShownSlot = [] { return 0; };

        const int sourceHost = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscAbcSettings + n::AbcSource);
        const int listTitleHost = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::modBoardOffset (nb::ListTitle));
        const int osc3Type = static_cast<int> (synthyboy::findParamByKey ("osc3.type") - synthyboy::paramTable());

        auto& view = plugin->overlayView;
        ov::UiStack stack;
        stack.openFull (ov::OscPageUi::kElementPage);
        ov::OscPageUi page;
        page.setHostBackground (true);
        ov::page::Input pin;
        pin.instance = 1;   // start on Osc A
        double now = 100.0;

        const auto tick = [&] {
            now += 100.0;
            page.update (view, stack, now, pin);
            plugin->nativeOscSettingsPoll (&effect);
            plugin->choiceListPoll (&effect, now);
            plugin->nativeUiPoll (&effect);
            plugin->proxyFlushTick += 2;   // past the tick after the request: a waiting page switch refresh is sent
            plugin->flushProxyNames (&effect);
        };
        const auto displayOf = [&] (int host) {
            char buf[128] = {};
            pluginDispatcher (&effect, effGetParamDisplay, host, 0, buf, 0.0f);
            return std::string (buf);
        };
        const auto expectListFilled = [&] (const char* step) {
            check (plugin->nativeModBoard.layout() == 2,
                   cname + ", " + step + ": modBoard opens list layout");
            bool item = false;
            for (int row = 0; row < nb::kListRows; ++row)
            {
                const int host = hm::internalToHost (PluginInstance::nativeUiBase()
                    + synthyboy_mpc::nativeui::modBoardOffset (nb::ListRow + row));
                item |= ! displayOf (host).empty();
            }
            check (! displayOf (listTitleHost).empty() && item, cname + ", " + step + ": publishes a title and an item");
        };
        const auto closeList = [&] {
            view.clearNativeScreenListRequested();
            page.ui().closeOwnedList (stack, view);
            tick();
            check (plugin->nativeModBoard.layout() == 0, cname + ": list closes cleanly");
        };

        const auto* osc3On = synthyboy::findParamByKey ("osc3.on");
        view.writeParam (static_cast<int> (osc3On - synthyboy::paramTable()), 1.0f);
        view.writeParam (osc3Type, synthyboy::toNormalised (synthyboy::paramTable()[osc3Type], static_cast<float> (synthyboy::kOscTypeSample)));

        // A tab switch can expose the new binding before its first display-thread report.
        tick();
        pin.instance = 3;
        page.update (view, stack, now += 100.0, pin);
        pluginSetParameter (&effect, sourceHost, 0.0f);
        tick();
        expectListFilled ("Osc C first open after tab switch (0.0f gesture)");
        closeList();

        pin.instance = 1;
        page.update (view, stack, now += 100.0, pin);
        pluginSetParameter (&effect, sourceHost, 1.0f);
        tick();
        expectListFilled ("Osc A first open after returning from Osc C");
        closeList();
        pluginSetParameter (&effect, sourceHost, 0.0f);
        tick();
        expectListFilled ("Osc A source reopen on the opposite toggle state");
        closeList();
        pin.instance = 3;
        tick();

        // 2. Stale mode transition on Osc C (Sample -> Sub -> Wavetable) then immediate reopen
        view.writeParam (osc3Type, synthyboy::toNormalised (synthyboy::paramTable()[osc3Type], static_cast<float> (synthyboy::kOscTypeSub)));
        tick();
        pluginSetParameter (&effect, sourceHost, 1.0f);
        tick();
        expectListFilled ("Osc C Sub mode source reopen");
        closeList();

        view.writeParam (osc3Type, synthyboy::toNormalised (synthyboy::paramTable()[osc3Type], static_cast<float> (synthyboy::kOscTypeWavetable)));
        tick();

        const int voicesHost = hm::internalToHost (PluginInstance::nativeUiBase()
            + synthyboy_mpc::nativeui::kOscAbcSettings + n::AbcUnisonCount);
        const int voiceSlot = synthyboy_mpc::nativeui::choicelist::slotOfHandle (hm::hostToInternal (voicesHost));
        check (voiceSlot >= 0, cname + ": VOICES has a native list opener");
        if (voiceSlot >= 0)
        {
            const int voicesListHost = hm::internalToHost (synthyboy_mpc::nativeui::choicelist::slotParameter (voiceSlot));
            const int rowEight = hm::internalToHost (PluginInstance::nativeUiBase()
                + synthyboy_mpc::nativeui::modBoardOffset (nb::ListRow + 7));
            pluginSetParameter (&effect, voicesListHost, 1.0f);
            tick();
            expectListFilled ("Osc C VOICES list");
            check (displayOf (rowEight) == "8", cname + ": VOICES rows use unsigned integer labels");
            now += synthyboy_mpc::nativeui::choicelist::ChoiceList::openGuardMs();
            pluginSetParameter (&effect, rowEight, 1.0f);
            tick();
            check (displayOf (voicesHost) == "8", cname + ": selecting a VOICES row changes the count");
            plugin->choiceListClose();
            tick();
        }
        pluginSetParameter (&effect, sourceHost, 1.0f);
        tick();
        expectListFilled ("Osc C first open after a native VOICES edit");
        closeList();
    }
}

static void runDetailTogglesRoleAndState()
{
    namespace ov = synthyboy_mpc::overlay;
    namespace n = synthyboy_mpc::nativeui::oscdetail;
    namespace hm = synthyboy_mpc::hostmap;
    namespace spec = synthyboy_mpc::overlay::oscspec;

    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = hm::hostParamCount();
    plugin->audioMaster = countingMaster;

    auto& view = plugin->overlayView;
    ov::UiStack stack;
    stack.openFull (ov::OscPageUi::kElementPage);
    ov::OscPageUi page;
    page.setHostBackground (true);
    ov::page::Input pin;
    pin.instance = 1;
    double now = 100.0;
    const auto tick = [&] {
        now += 100.0;
        page.update (view, stack, now, pin);
        plugin->nativeOscDetailPoll (&effect);
    };
    const auto textOf = [&] (VstInt32 opcode, int host) {
        char buf[128] = {};
        pluginDispatcher (&effect, opcode, host, 0, buf, 0.0f);
        return std::string (buf);
    };
    const auto checkToggle = [&] (int field, const char* expectedRole, const char* key) {
        const int host = hm::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kOscDetail + n::kValue + field);
        check (host >= 0 && plugin->oscDetailCell (n::kValue + field).kind == n::Toggle,
               std::string (expectedRole) + ": published as Toggle");
        check (textOf (effGetParamName, host) == expectedRole,
               std::string (expectedRole) + ": role name published (" + textOf (effGetParamName, host) + ")");
        const float before = view.param (static_cast<int> (synthyboy::findParamByKey (key) - synthyboy::paramTable()));
        check (textOf (effGetParamDisplay, host) == (before > 0.5f ? "On" : "Off"),
               std::string (expectedRole) + ": initial state matches On/Off (" + textOf (effGetParamDisplay, host) + ")");
        pluginSetParameter (&effect, host, before > 0.5f ? 0.0f : 1.0f);
        tick();
        check (textOf (effGetParamDisplay, host) == (before > 0.5f ? "Off" : "On"),
               std::string (expectedRole) + ": toggling updates On/Off state (" + textOf (effGetParamDisplay, host) + ")");
    };

    namespace ui = synthyboy_mpc::nativeui;
    const auto host = [] (int offset) { return hm::internalToHost (PluginInstance::nativeUiBase() + offset); };
    const int pitchPanel = host (ui::kOscSetupPitchPanel);
    const int modeCaption = host (ui::kOscDetailModeCaption);
    const int loadAction = host (ui::kOscRootLoad);
    const int loadVisible = host (ui::kOscRootLoadView);
    tick();
    check (pluginGetParameter (&effect, pitchPanel) == 0.0f, "Setup Pitch panel stays hidden on the root tab");
    stack.openDetail (ov::OscUi::kPageSetup);
    tick();
    check (pluginGetParameter (&effect, pitchPanel) == 1.0f, "one Setup Pitch panel opens on a wavetable");
    stack.back();
    const int osc1Type = static_cast<int> (synthyboy::findParamByKey ("osc1.type") - synthyboy::paramTable());
    view.writeParam (osc1Type, synthyboy::toNormalised (synthyboy::paramTable()[osc1Type], static_cast<float> (synthyboy::kOscTypeSample)));
    tick();
    const auto sampleLoadA = plugin->nativeOscDetail.at (n::kRootLoad).cell();
    check (pluginGetParameter (&effect, loadVisible) == 1.0f
        && textOf (effGetParamName, loadAction) == "LOAD SAMPLE" && sampleLoadA.target >= 0,
        "the shared LOAD action binds to the empty Sample oscillator");
    stack.openDetail (ov::OscUi::kPageSetup);
    tick();
    check (pluginGetParameter (&effect, pitchPanel) == 0.0f, "Sample key tracking does not show the fixed-pitch panel");
    const int pitchTrack = static_cast<int> (synthyboy::findParamByKey ("osc1.pitch_track") - synthyboy::paramTable());
    view.writeParam (pitchTrack, 0.0f);
    tick();
    check (pluginGetParameter (&effect, pitchPanel) == 1.0f, "the same Setup Pitch panel opens on a Sample oscillator with fixed pitch");
    stack.back();
    tick();
    stack.openDetail (spec::kSampleSlice);
    tick();
    check (pluginGetParameter (&effect, modeCaption) == 1.0f
        && plugin->nativeOscDetail.at (n::slot (0, 1)).cell().kind == n::RadioSliceMode,
        "Sample SLICE publishes MODE as the first cell of the SLICE group");
    const int sliceMode = static_cast<int> (synthyboy::findParamByKey ("osc1.sample.slice_mode") - synthyboy::paramTable());
    view.writeParam (sliceMode, 0.5f);
    tick();
    const auto radioCaption = [&] (int field) { return textOf (effGetParamName, host (ui::kOscDetail + n::kValue + field)); };
    check (radioCaption (n::slot (0, 2)) == "RANGE" && radioCaption (n::slot (4, 1)) == "PLAY",
           "Sample Slice supplies the two shared radio captions");
    checkToggle (n::slot (1, 2), "REVERSE", "osc1.sample.scan_reverse");
    checkToggle (n::slot (4, 2), "LOCK", "osc1.sample.scan_lock_tempo");
    checkToggle (n::slot (5, 2), "TO BPM", "osc1.sample.scan_to_bpm");

    view.writeParam (osc1Type, synthyboy::toNormalised (synthyboy::paramTable()[osc1Type], static_cast<float> (synthyboy::kOscTypeGranular)));
    stack.back();
    tick();
    stack.openDetail (spec::kGrain);
    tick();
    check (pluginGetParameter (&effect, modeCaption) == 1.0f, "the shared MODE caption is visible in Granular ENGINE");
    check (radioCaption (n::slot (0, 2)) == "PATTERN" && radioCaption (n::slot (4, 1)) == "MODE",
           "Granular replaces both Sample Slice radio captions");
    checkToggle (n::slot (2, 2), "JUMP", "osc1.gran.jump_start");
    checkToggle (n::slot (3, 2), "REVERSE", "osc1.gran.reverse_grains");
    checkToggle (n::gridSlot (3, 0), "MANUAL", "osc1.gran.manual");
    checkToggle (n::gridSlot (3, 1), "KEY TRACK", "osc1.gran.scan_keytrack");
}

int main()
{
    runPlace (false);
    runPlace (true);
    runOscHardwareInput();
    runNoiseSample();
    runSourceDropdownOpenTransitions();
    runDetailTogglesRoleAndState();
    if (fails == 0)
        std::printf ("osc_source_label_host: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
