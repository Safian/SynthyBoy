// SynthyBoy - play one controller gesture through a licensed VST3 and an imported native preset.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <juce_audio_processors/juce_audio_processors.h>
#include "render_output.h"
#include "serum_fixtures.h"
#include "synthyboy/content_state.h"
#include "synthyboy/engine.h"
#include "synthyboy/midi_events.h"
#include "synthyboy/preset.h"
#include "synthyboy/user_content.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

using namespace synthyboy;

namespace
{
constexpr int rate = 48000, blockSize = 512, blocks = 150;
using Stereo = std::array<std::vector<float>, 2>;

juce::MemoryBlock readFile (const char* path)
{
    juce::MemoryBlock data;
    if (!juce::File (std::filesystem::absolute (path).string()).loadFileAsData (data) || !data.getSize())
        throw std::runtime_error ("cannot read " + std::string (path));
    return data;
}

void writeFixture (const char* path)
{
    using namespace sbserum;
    Preset patch;
    patch.set ("Global0", map ({ { "plainParams", plain ({ { "kParamMonoToggle", 1 }, { "kParamLegato", 1 } }) } }));
    const auto table = map ({ { "relativePathToWT", text ("S2 Tables/Default Shapes.wav") }, { "numChannels", num (1) },
                              { "numFrames", num (18432) }, { "sampleRate", num (44100) },
                              { "plainParams", plain ({ { "kParamInitialPhase", 0 }, { "kParamRandomPhase", 0 } }) } });
    patch.set ("Oscillator0", map ({ { "plainParams", plain ({ { "kParamVolume", 0.25 } }) }, { "WTOsc0", table } }));
    patch.set ("Env0", map ({ { "plainParams", plain ({}) } })); // a real file always carries the amplitude envelope: its defaults, not the engine's
    int slot = 0;
    for (int source : { 1, 18, 25 }) // wheel, channel pressure, macro 1
        patch.set ("ModSlot" + std::to_string (slot++),
                   map ({ { "source", nums ({ static_cast<double> (source), 0 }) }, { "destModuleID", num (0) }, { "destModuleParamID", num (0) },
                          { "destModuleTypeString", text ("Oscillator") }, { "destModuleParamName", text ("kParamVolume") },
                          { "plainParams", plain ({ { "kParamAmount", 30 } }) } }));
    const auto bytes = patch.file ("Controller probe");
    const auto out = std::filesystem::absolute (path);
    if (std::filesystem::exists (out) || !juce::File (out.string()).replaceWithData (bytes.data(), bytes.size()))
        throw std::runtime_error ("cannot create new fixture " + out.string());
}

void run (char** args)
{
    const std::string tier = args[5], gesture = args[6];
    const std::vector<std::string> gestures { "control", "wheel", "pressure", "bend", "sustain", "macro1", "legato" };
    if ((tier != "high" && tier != "low") || std::find (gestures.begin(), gestures.end(), gesture) == gestures.end())
        throw std::runtime_error ("unknown tier or gesture");
    juce::AudioPluginFormatManager manager;
   #if JUCE_MAJOR_VERSION >= 8
    manager.addFormat (std::make_unique<juce::VST3PluginFormat>());
   #else
    manager.addFormat (new juce::VST3PluginFormat());
   #endif
    juce::OwnedArray<juce::PluginDescription> found;
    manager.getFormats()[0]->findAllTypesForFile (found, std::filesystem::absolute (args[1]).string());
    auto description = std::find_if (found.begin(), found.end(), [] (auto* p) { return p->isInstrument; });
    if (description == found.end()) throw std::runtime_error ("VST3 instrument not found");
    juce::String error;
    auto source = manager.createPluginInstance (**description, rate, blockSize, error);
    if (!source) throw std::runtime_error (error.toStdString());
    auto state = readFile (args[2]);
    juce::MemoryBlock initial, loaded;
    source->getStateInformation (initial);
    source->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    source->getStateInformation (loaded);
    if (initial == loaded) throw std::runtime_error ("source state did not change");
    source->setNonRealtime (true);
    source->setPlayConfigDetails (0, 2, rate, blockSize);
    source->prepareToPlay (rate, blockSize);
    const int latency = source->getLatencySamples();
    if (latency < 0 || latency > rate) throw std::runtime_error ("invalid source latency");

    juce::AudioProcessorParameter* sourceMacro = nullptr;
    for (auto* p : source->getParameters())
        if (p->getName (64) == "Macro 1") sourceMacro = p;
    const auto* nativeMacro = findParamByKey ("macro.1");
    if (gesture == "macro1" && (!sourceMacro || !nativeMacro)) throw std::runtime_error ("Macro 1 is unavailable");
    const auto preset = readFile (args[3]);
    StateContent content;
    PresetMeta meta;
    auto values = ParamValues::defaults();
    if (loadPreset (static_cast<const char*> (preset.getData()), preset.getSize(), meta, values, content).status != LoadStatus::ok)
        throw std::runtime_error ("invalid native preset");
    UserContentStore store (args[4]);
    auto native = createEngine();
    native->prepare (rate, blockSize, qualityForTier (tier == "high" ? Tier::high : Tier::low));
    native->setContentStore (&store);
    for (size_t i = 0; i < paramCount(); ++i)
        native->setParam (paramTable()[i].id, values.plain[i]);
    native->setContent (content);
    native->readyContent();
    native->reset();

    Stereo reference, imported;
    for (int c = 0; c < 2; ++c)
    {
        reference[c].resize (blocks * blockSize);
        imported[c].resize (blocks * blockSize);
    }
    juce::AudioBuffer<float> refBlock (2, blockSize), nativeBlock (2, blockSize);
    for (int b = -8; b * blockSize < blocks * blockSize + latency; ++b)
    {
        juce::MidiBuffer midi;
        std::vector<Event> events;
        auto send = [&] (const juce::MidiMessage& msg)
        {
            Event ev;
            if (!translateMidiMessage (msg.getRawData(), msg.getRawDataSize(), 0, ev))
                throw std::runtime_error ("unsupported native MIDI event");
            midi.addEvent (msg, 0);
            events.push_back (ev);
        };
        if (b == 12) send (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)));
        if (b == 48 || b == 108)
        {
            const bool raised = b == 48;
            const int value = raised ? 127 : 0;
            if (gesture == "wheel") send (juce::MidiMessage::controllerEvent (1, 1, value));
            if (gesture == "pressure") send (juce::MidiMessage::channelPressureChange (1, value));
            if (gesture == "sustain") send (juce::MidiMessage::controllerEvent (1, 64, value));
            if (gesture == "bend") send (juce::MidiMessage::pitchWheel (1, raised ? 16383 : 8192));
            if (gesture == "macro1")
            {
                sourceMacro->setValueNotifyingHost (raised ? 1.0f : 0.0f);
                native->setParam (nativeMacro->id, raised ? 100.0f : 0.0f);
            }
        }
        if (gesture == "legato" && b == 72) send (juce::MidiMessage::noteOn (1, 67, static_cast<juce::uint8> (100)));
        if (b == 84) send (juce::MidiMessage::noteOff (1, 60));
        if (gesture == "legato" && b == 108) send (juce::MidiMessage::noteOff (1, 67));

        refBlock.clear();
        source->processBlock (refBlock, midi);
        native->process (events.data(), static_cast<int> (events.size()), nativeBlock.getWritePointer (0), nativeBlock.getWritePointer (1), blockSize);
        for (int i = 0; i < blockSize; ++i)
        {
            const int frame = b * blockSize + i;
            for (int c = 0; c < 2; ++c)
            {
                if (frame >= latency && frame - latency < blocks * blockSize) reference[c][frame - latency] = refBlock.getSample (c, i);
                if (frame >= 0 && frame < blocks * blockSize) imported[c][frame] = nativeBlock.getSample (c, i);
            }
        }
    }
    for (const auto& pair : { std::make_pair ("source", &reference), std::make_pair ("native", &imported) })
    {
        for (const auto& channel : *pair.second)
            if (!std::all_of (channel.begin(), channel.end(), [] (float s) { return std::isfinite (s); }))
                throw std::runtime_error ("non-finite output");
        if (!presetrender::writeRenderFiles (args[7], pair.first, (*pair.second)[0], (*pair.second)[1], rate, { true, false }))
            throw std::runtime_error ("cannot write WAV");
    }
}
} // namespace

int main (int argc, char** argv)
{
    const bool fixture = argc == 3 && std::string (argv[1]) == "--fixture";
    if (!fixture && argc != 8)
    {
        std::fprintf (stderr, "usage: performance_probe VST3 SOURCE_STATE SBPRESET USER_DIR high|low control|wheel|pressure|bend|sustain|macro1|legato OUT_DIR\n");
        return 2;
    }
    try
    {
        if (fixture)
        {
            writeFixture (argv[2]);
            return 0;
        }
        juce::ScopedJuceInitialiser_GUI init;
        run (argv);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "performance_probe: %s\n", e.what());
        return 1;
    }
}
