// a program change (effSetProgram) never builds content on the host's thread in real-time use. A preset whose content is not ready (a wavetable file that is not in memory) is applied in two steps: what the host
// and the project see at once (effGetProgram, effGetProgramName, effGetChunk, the parameter mirror), and the audible state (the engine's parameters and content, the output stage) when a job has built the content,
// all together; until then the previous preset sounds unchanged. A newer change replaces a pending one. Offline use (effVendorSpecific kVendorSynchronousLoads) and a preset whose content is ready stay synchronous.
// The plugin is used in process (VSTPluginMain), a gate in the job holds the swap so that the audio before it can be rendered. The tables are 256 frames, unique per case (a table that is cold in the registry).
// Usage: program_change_content_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

static int fails = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (! ok)
        ++fails;
}

static VstIntPtr master (AEffect*, VstInt32 opcode, VstInt32, VstIntPtr, void*, float)
{
    return opcode == audioMasterVersion ? 2400 : 0;
}

static double nowMs()
{
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** Holds a job between its decode and its swap; the test lets the serials go one by one. */
struct Gate
{
    std::mutex m;
    std::condition_variable cv;
    std::set<uint64_t> arrived, released;
    void hold (uint64_t serial)
    {
        std::unique_lock<std::mutex> lk (m);
        arrived.insert (serial);
        cv.notify_all();
        cv.wait (lk, [&] { return released.count (serial) != 0; });
    }
    bool waitArrived (uint64_t serial, int ms = 4000)
    {
        std::unique_lock<std::mutex> lk (m);
        return cv.wait_for (lk, std::chrono::milliseconds (ms), [&] { return arrived.count (serial) != 0; });
    }
    void release (uint64_t serial)
    {
        std::lock_guard<std::mutex> lk (m);
        released.insert (serial);
        cv.notify_all();
    }
};

/** A plugin in process, prepared for real-time use, with its own content store and its own programs. */
struct Rig
{
    std::unique_ptr<PluginInstance> owned = std::make_unique<PluginInstance>();
    AEffect effect {};
    AEffect* e = &effect;
    PluginInstance* inst = owned.get();
    Gate gate;
    std::string dir;
    std::unique_ptr<synthyboy::UserContentStore> store;
    bool closed = false;

    explicit Rig (const std::string& userDir, bool synchronous = false) : dir (userDir)
    {
        effect.magic = kEffectMagic;
        effect.dispatcher = pluginDispatcher;
        effect.processReplacing = pluginProcessReplacing;
        effect.setParameter = pluginSetParameter;
        effect.getParameter = pluginGetParameter;
        effect.numOutputs = 2;
        effect.object = inst;
        inst->audioMaster = master;
        inst->hostKnows.store (true, std::memory_order_release);
        e->dispatcher (e, effOpen, 0, 0, nullptr, 0.0f);
        if (synchronous)
            e->dispatcher (e, effVendorSpecific, synthyboy_mpc::kVendorSynchronousLoads, 1, nullptr, 0.0f);
        e->dispatcher (e, effSetSampleRate, 0, 0, nullptr, 44100.0f);
        e->dispatcher (e, effSetBlockSize, 0, 128, nullptr, 0.0f);
        e->dispatcher (e, effMainsChanged, 0, 1, nullptr, 0.0f);
        synthyboy::configureWavetableCache (dir + "/wtcache", true);
        store = std::make_unique<synthyboy::UserContentStore> (dir);
        inst->contentStore = std::make_unique<synthyboy::UserContentStore> (dir);
        inst->engine->setContentStore (inst->contentStore.get());
        inst->programs.clear();
        inst->programLoadGateForTest = [this] (uint64_t serial) { gate.hold (serial); };
    }
    ~Rig() { close(); }
    void close()
    {
        if (closed)
            return;
        closed = true;
        for (uint64_t s = 0; s < 64; ++s)
            gate.release (s);
        e->dispatcher (e, effMainsChanged, 0, 0, nullptr, 0.0f);
        owned.reset();   // the destructor waits for the jobs
    }
    /** A preset file: osc 1 plays the file table `seed` (256 frames, unique for the seed) when seed >= 0, else the saw. Returns the program number. */
    int addPreset (const std::string& name, int seed, unsigned mute = 0, unsigned solo = 0)
    {
        synthyboy::ParamValues values = synthyboy::ParamValues::defaults();
        synthyboy::StateContent content;
        if (seed >= 0)
        {
            std::vector<float> samples (static_cast<size_t> (256) * 2048);
            uint32_t rng = 0x9E3779B9u * static_cast<uint32_t> (seed + 1);
            for (int f = 0; f < 256; ++f)
            {
                float amp[8];
                for (float& a : amp)
                {
                    rng = rng * 1664525u + 1013904223u;
                    a = static_cast<float> (rng >> 9) / static_cast<float> (1u << 23);
                }
                for (int i = 0; i < 2048; ++i)
                {
                    double v = 0.0;
                    for (int h = 0; h < 8; ++h)
                        v += static_cast<double> (amp[h]) * std::sin (6.283185307179586 * (h + 1) * i / 2048.0 + f * 0.01 * (h + 1));
                    samples[static_cast<size_t> (f) * 2048 + static_cast<size_t> (i)] = static_cast<float> (v * 0.12);
                }
            }
            const std::vector<uint8_t> wav = synthyboy::encodeWav (samples.data(), nullptr, samples.size(), 44100, 16);
            synthyboy::ContentFileRef ref;
            if (! store->addFile (synthyboy::ContentKind::wavetable, name + ".wav", wav, ref))
                check (false, "the table file " + name + " is stored");
            if (! synthyboy::attachStoredWavetable (content, 1, ref, *store))
                check (false, "the table file " + name + " is attached");
            const synthyboy::ParamInfo* wt = synthyboy::findParamByKey ("osc1.wavetable");
            values.plain[wt - synthyboy::paramTable()] = static_cast<float> (synthyboy::kWavetablePresetTable);
        }
        else
        {
            const synthyboy::ParamInfo* cut = synthyboy::findParamByKey ("filter1.cutoff");
            values.plain[cut - synthyboy::paramTable()] = 900.0f;   // other than the file presets, so that the two states differ in the sound
        }
        values.mixerMute = mute;
        values.mixerSolo = solo;
        synthyboy::PresetMeta meta;
        meta.name = name;
        meta.category = "Test";
        meta.author = "test";
        const std::string text = synthyboy::savePreset (meta, values, content);
        const std::string path = dir + "/" + name + ".sbpreset";
        std::ofstream (path, std::ios::binary) << text;
        inst->programs.push_back ({ name, "Test", path });
        return static_cast<int> (inst->programs.size());
    }
    void setProgram (int n) { e->dispatcher (e, effSetProgram, 0, n, nullptr, 0.0f); }
    void note (int status, int d1, int d2)
    {
        VstMidiEvent m;
        std::memset (&m, 0, sizeof (m));
        m.type = kVstMidiType;
        m.byteSize = sizeof (VstMidiEvent);
        m.midiData[0] = static_cast<char> (status);
        m.midiData[1] = static_cast<char> (d1);
        m.midiData[2] = static_cast<char> (d2);
        VstEvents ev;
        std::memset (&ev, 0, sizeof (ev));
        ev.numEvents = 1;
        ev.events[0] = reinterpret_cast<VstEvent*> (&m);
        e->dispatcher (e, effProcessEvents, 0, 0, &ev, 0.0f);
    }
    /** `blocks` blocks of 128 frames, left then right of every block. */
    std::vector<float> render (int blocks)
    {
        std::vector<float> out;
        std::vector<float> l (128), r (128);
        float* outs[2] = { l.data(), r.data() };
        for (int b = 0; b < blocks; ++b)
        {
            e->processReplacing (e, nullptr, outs, 128);
            out.insert (out.end(), l.begin(), l.end());
            out.insert (out.end(), r.begin(), r.end());
        }
        return out;
    }
    bool waitApplied (unsigned count, int ms = 4000)
    {
        const double end = nowMs() + ms;
        while (nowMs() < end)
        {
            if (inst->programLoadsApplied.load() >= count)
                return true;
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        return false;
    }
    std::string programName()
    {
        char buf[128] = {};
        e->dispatcher (e, effGetProgramName, 0, 0, buf, 0.0f);
        return buf;
    }
};

static bool sameBits (const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
}
static bool silent (const std::vector<float>& a)
{
    for (float v : a)
        if (v != 0.0f)
            return false;
    return true;
}

static void testMidiDelivery (const std::string& root)
{
    fs::create_directories (root + "/midi-reserve");
    {
        Rig rig (root + "/midi-reserve");
        const auto stats = [&] {
            synthyboy::VoiceStats out;
            rig.inst->engine->voiceStats (out);
            return out;
        };
        rig.note (0x90, 60, 100);
        rig.note (0x91, 62, 100);
        rig.note (0x92, 63, 100);
        rig.note (0xb0, 64, 127);
        rig.render (2);
        // The release reserve starts at event 3840. All four releases must reach
        // the engine through VST, including zero-velocity NoteOn.
        for (int i = 0; i < 3840; ++i)
            rig.note (0xb0, 1, 0);
        rig.note (0xb0, 64, 0);
        rig.note (0xb1, 120, 0);
        rig.note (0xb2, 123, 0);
        rig.note (0x90, 60, 0);
        rig.render (4);
        const auto recovered = stats();
        check (! recovered.sustainPedal && recovered.noteOffs == 1 && recovered.heldKeys == 0,
               "MIDI reserve delivers pedal up, both stop messages and the zero-velocity NoteOn release");

        // Start a real sustained voice before overflowing the queue with a later
        // NoteOn in it. The dropped essential event must fence that earlier NoteOn.
        rig.note (0x90, 61, 100);
        rig.note (0xb0, 64, 127);
        rig.note (0x80, 61, 0);
        rig.render (2);
        rig.note (0x92, 63, 100);
        for (int i = 0; i < 3839; ++i)
            rig.note (0xb0, 1, 0);
        for (int i = 0; i < 256; ++i)
            rig.note (0x82, 30, 0);
        rig.note (0xb0, 64, 0);
        rig.render (25);
        const auto fenced = stats();
        check (! fenced.sustainPedal && fenced.noteOns == 4 && fenced.active == 0,
               "MIDI overflow clears the held pedal and fences the older queued NoteOn");
    }

    for (bool mains : { false, true })
    {
        const std::string dir = root + (mains ? "/midi-mains" : "/midi-stop");
        fs::create_directories (dir);
        Rig rig (dir);
        rig.note (0x90, 48, 100);
        if (mains)
        {
            rig.e->dispatcher (rig.e, effMainsChanged, 0, 0, nullptr, 0.0f);
            rig.e->dispatcher (rig.e, effMainsChanged, 0, 1, nullptr, 0.0f);
        }
        else
        {
            rig.e->dispatcher (rig.e, effStopProcess, 0, 0, nullptr, 0.0f);
            rig.e->dispatcher (rig.e, effStartProcess, 0, 0, nullptr, 0.0f);
        }
        rig.note (0x90, 60, 100);
        for (int i = 0; i < 1022; ++i)
            rig.note (0xb0, 1, 0);
        rig.note (0x80, 60, 0);
        rig.render (1);
        synthyboy::VoiceStats stats;
        rig.inst->engine->voiceStats (stats);
        check (stats.noteOns == 1 && stats.noteOffs == 1 && stats.heldKeys == 0,
               mains ? "mains cycle fences the old note and keeps the full new block"
                     : "stop/start fences the old note and keeps the full new block");
    }
}

static void testMixerDuringProgramLoad (const std::string& root)
{
    const std::string dir = root + "/mixer-load";
    fs::create_directories (dir);
    Rig rig (dir);
    const int base = rig.addPreset ("Mixer Base", -1, 8);
    const int next = rig.addPreset ("Mixer Pending", 121, 512, 1);
    const int muteMaster = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + nativeui::kMixerControl + nativeui::mixer::kMute + 9);
    const int soloOsc = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + nativeui::kMixerControl + nativeui::mixer::kSolo);
    rig.setProgram (base);
    rig.setProgram (next);
    const auto serial = rig.inst->programLoadSerial.load();
    check (rig.gate.waitArrived (serial), "mixer: the program load is held before the swap");
    check (rig.e->getParameter (rig.e, muteMaster) >= 0.5f && rig.e->getParameter (rig.e, soloOsc) >= 0.5f,
           "mixer: the host reads both desired masks while the load is pending");
    check (rig.inst->engine->mixerMute (3) && ! rig.inst->engine->mixerMute (9) && ! rig.inst->engine->mixerSolo (0),
           "mixer: the previous masks remain audible while the load is pending");
    check (buildStateChunk (rig.inst).find ("\"mixer\":{\"mute\":512,\"solo\":1}") != std::string::npos,
           "mixer: the pending preset's masks are saved");
    rig.e->setParameter (rig.e, muteMaster, 0.0f);
    const int muteOscB = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + nativeui::kMixerControl + nativeui::mixer::kMute + 1);
    rig.e->setParameter (rig.e, muteOscB, 1.0f);
    check (rig.e->getParameter (rig.e, muteMaster) < 0.5f && rig.e->getParameter (rig.e, soloOsc) >= 0.5f,
           "mixer: host edits read back during the load without touching the other mask");
    check (buildStateChunk (rig.inst).find ("\"mixer\":{\"mute\":2,\"solo\":1}") != std::string::npos,
           "mixer: both native host edits update the saved masks before the swap");
    rig.gate.release (serial);
    check (rig.waitApplied (1) && rig.inst->engine->mixerMute (1) && ! rig.inst->engine->mixerMute (3) &&
           ! rig.inst->engine->mixerMute (9) && rig.inst->engine->mixerSolo (0),
           "mixer: the swap applies the edits and the untouched desired mask");
}

static void testWholeStateSnapshot (const std::string& root)
{
    const std::string dir = root + "/state-snapshot";
    fs::create_directories (dir);
    Rig rig (dir);
    const auto* cutoff = synthyboy::findParamByKey ("filter1.cutoff");
    const auto slot = static_cast<size_t> (cutoff - synthyboy::paramTable());
    const auto source = [&] (float value, const char* name, unsigned mute, unsigned solo) {
        auto params = synthyboy::ParamValues::defaults();
        params.plain[slot] = value;
        params.mixerMute = mute;
        params.mixerSolo = solo;
        synthyboy::StateContent content;
        content.macroNames[0] = name;
        return synthyboy::saveState (params, content);
    };
    const auto a = source (900.0f, "State A", 8, 2);
    const auto b = source (1200.0f, "State B", 4, 1);
    const auto load = [&] (const std::string& text) {
        rig.e->dispatcher (rig.e, effSetChunk, 1, static_cast<VstIntPtr> (text.size()), const_cast<char*> (text.data()), 0.0f);
    };
    load (a);
    Gate afterRead;
    std::string saved;
    std::thread saver ([&] { saved = captureStateChunk (rig.inst, [&] { afterRead.hold (0); }); });
    check (afterRead.waitArrived (0), "state snapshot: save is paused after reading its parameters and masks");
    const bool couldLoad = rig.inst->contentMutex.try_lock();
    if (couldLoad)
        rig.inst->contentMutex.unlock();
    check (! couldLoad, "state snapshot: a concurrent load cannot replace content after the save read other fields");
    std::thread loader ([&] { load (b); });
    afterRead.release (0);
    saver.join();
    loader.join();
    const auto matches = [&] (const std::string& text, float value, const char* macro, unsigned mute, unsigned solo) {
        auto params = synthyboy::ParamValues::defaults();
        synthyboy::StateContent content;
        const auto parsed = synthyboy::loadStateWithContent (text.data(), text.size(), params, content);
        return parsed.status == synthyboy::LoadStatus::ok && params.plain[slot] == value &&
            content.macroNames[0] == macro && params.mixerMute == mute && params.mixerSolo == solo;
    };
    check (matches (saved, 900.0f, "State A", 8, 2) && matches (buildStateChunk (rig.inst), 1200.0f, "State B", 4, 1),
           "state snapshot: each save's parameters, macro name and mixer belong to the same load");
}

static void testInstrumentImport (const std::string& root)
{
    const std::string userDir = root + "/instrument-user";
    const std::string banks = root + "/Banks";
    const std::string pianoA = banks + "/A/Piano";
    const std::string pianoB = banks + "/B/Piano";
    fs::create_directories (pianoA + "/Samples");
    fs::create_directories (pianoB + "/Samples");
    fs::create_directories (userDir);

    std::string sfz;
    for (int i = 0; i < synthyboy::kMaxContentInstrumentZones; ++i)
        sfz += "// <region> sample=unused.wav\n";
    sfz += "<control> default_path=Samples/\n<region> sample=tone.wav\n";
    for (const auto& bank : { pianoA, pianoB })
    {
        const double period = bank == pianoA ? 96.0 : 53.0;
        std::vector<float> signal (4096);
        for (size_t i = 0; i < signal.size(); ++i)
            signal[i] = static_cast<float> (0.25 * std::sin (6.283185307179586 * i / period));
        const auto wav = synthyboy::encodeWav (signal.data(), nullptr, signal.size(), 44100, 16);
        std::ofstream (bank + "/A.sfz") << sfz;
        std::ofstream (bank + "/Samples/tone.wav", std::ios::binary).write (reinterpret_cast<const char*> (wav.data()), wav.size());
    }
    const auto setChunk = [] (Rig& rig, std::string chunk)
    {
        rig.e->dispatcher (rig.e, effSetChunk, 1, static_cast<VstIntPtr> (chunk.size()), chunk.data(), 0.0f);
    };
    const auto getChunk = [] (Rig& rig)
    {
        void* data = nullptr;
        const auto size = rig.e->dispatcher (rig.e, effGetChunk, 1, 0, &data, 0.0f);
        return data && size > 0 ? std::string (static_cast<const char*> (data), static_cast<size_t> (size)) : std::string();
    };

    auto values = synthyboy::ParamValues::defaults();
    const auto* type = synthyboy::findParamByKey ("osc1.type");
    values.plain[type - synthyboy::paramTable()] = synthyboy::kOscTypeMultisample;
    synthyboy::StateContent initial;
    initial.macroNames[0] = "Private Curve";
    synthyboy::ContentLfoShape shape;
    shape.lfo = 1;
    shape.name = "CustomSFZShape";
    shape.points = { { 0.0f, 0.0f }, { 0.375f, 0.75f }, { 1.0f, 0.0f } };
    initial.lfoShapes.push_back (shape);

    Rig loading (userDir, true);
    setChunk (loading, synthyboy::saveState (values, initial));
    const auto import = [&] (const std::string& path)
    {
        loading.inst->requestContentLoad (1, 2, path);
        const double end = nowMs() + 4000;
        while (loading.inst->contentLoadState (nullptr) == 1 && nowMs() < end)
        {
            loading.inst->contentPoll();
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        return loading.inst->contentLoadState (nullptr);
    };
    {
        // The display thread must not sleep out its idle period between the request, the job and the result.
        const auto woken = [&] (int ms) { return loading.inst->displayWake.wait (std::chrono::steady_clock::now() + std::chrono::milliseconds (ms)); };
        while (woken (0)) {}
        loading.inst->requestContentLoad (1, 2, pianoA + "/A.sfz");
        check (woken (0), "a content request wakes the display thread");
        loading.inst->contentPoll();
        while (woken (0)) {}
        check (loading.inst->contentJobDone.load() || woken (4000), "the finished content job wakes the display thread");
        for (int i = 0; i < 4000 && loading.inst->contentLoadState (nullptr) == 1; ++i)
        {
            loading.inst->contentPoll();
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
    }
    check (import (pianoA + "/A.sfz") == 2, "MULTI imports the first SFZ bank");
    const auto chunkA = getChunk (loading);
    check (import (pianoB + "/A.sfz") == 2, "MULTI imports an identically named SFZ from a second bank");
    const auto chunkB = getChunk (loading);

    auto savedValues = synthyboy::ParamValues::defaults();
    synthyboy::StateContent saved;
    const auto result = synthyboy::loadStateWithContent (chunkB.data(), chunkB.size(), savedValues, saved);
    auto savedWithoutInstrument = saved;
    savedWithoutInstrument.instruments.clear();
    check (result.status == synthyboy::LoadStatus::ok && savedWithoutInstrument == initial,
        "the saved MULTI chunk retains the original macro name and custom LFO");
    check (saved.instruments.size() == 1 && saved.instruments[0].zones == 1
        && saved.instruments[0].ref.pack == synthyboy::kPackInstruments,
        "SFZ comments add no zones and the project refers to the managed instrument");

    std::ofstream (pianoB + "/Broken.sfz") << "<region> sample=missing.wav\n";
    check (import (pianoB + "/Broken.sfz") == 3 && getChunk (loading) == chunkB,
        "a failed replacement keeps the complete previous chunk");
    loading.note (0x90, 60, 100);
    const auto beforeReopen = loading.render (20);
    fs::remove_all (banks);

    Rig restoredFirst (userDir, true), restoredSecond (userDir, true);
    setChunk (restoredFirst, chunkA);
    setChunk (restoredSecond, chunkB);
    restoredFirst.note (0x90, 60, 100);
    restoredSecond.note (0x90, 60, 100);
    const auto firstAudio = restoredFirst.render (20);
    const auto secondAudio = restoredSecond.render (20);
    check (! silent (firstAudio) && ! silent (secondAudio) && ! sameBits (firstAudio, secondAudio),
        "the saved colliding names restore different instruments after source banks are removed");
    check (sameBits (beforeReopen, secondAudio), "a new instance plays the exact saved instrument");
    auto restoredValues = synthyboy::ParamValues::defaults();
    synthyboy::StateContent restoredContent;
    const auto restoredChunk = getChunk (restoredSecond);
    const auto restored = synthyboy::loadStateWithContent (restoredChunk.data(), restoredChunk.size(), restoredValues, restoredContent);
    check (restored.status == synthyboy::LoadStatus::ok && restoredContent == saved,
        "instrument, macro name and custom LFO survive the fresh instance round trip");
}

static void testLoadBurst (const std::string& root)
{
    const std::string dir = root + "/burst";
    fs::create_directories (dir);
    Rig r (dir);
    auto request = [&] (const char* name, int seed) {
        r.setProgram (r.addPreset (name, seed));
        return r.inst->programLoadSerial.load();
    };
    const auto first = request ("BurstA", 125);
    check (r.gate.waitArrived (first), "burst: first helper held");
    const auto second = request ("BurstB", 126);
    check (r.gate.waitArrived (second), "burst: second helper held independently");
    request ("BurstC", 127);
    const auto latest = request ("BurstD", 128);
    check (r.inst->programLoadsSkipped == 1 && r.inst->programLoadsDecoded == 2, "burst: a single waiting slot replaces the third request before decode");
    r.gate.release (second);
    check (r.gate.waitArrived (latest), "burst: newest decode proceeds while the first is still held");
    r.gate.release (latest);
    check (r.waitApplied (1) && r.inst->programLoadsDecoded == 3 && r.programName() == "BurstD", "burst: only the newest selection is applied");
    r.gate.release (first);
    r.close();  // drain the outstanding helper before releasing the content store
}

static void testLoadFailures (const std::string& root)
{
    using Failure = PluginInstance::LoadFailure;
    const auto dir = root + "/load-errors";
    fs::create_directories (dir);
    Rig r (dir);
    const int base = r.addPreset ("Original", -1);
    const int cold = r.addPreset ("Retry", 129);
    r.setProgram (base);
    auto previous = r.inst->engine->preparedOscContent();
    std::atomic<Failure> inject { Failure::decode };
    r.inst->programLoadFaultForTest = [&] (Failure stage) { if (inject.load() == stage) throw std::bad_alloc(); };
    r.setProgram (cold);
    const double end = nowMs() + 4000;
    while (nowMs() < end && r.inst->programLoadPending.load())
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    std::string message;
    check (r.inst->programLoadsFailed == 1 && r.inst->programLoadsApplied == 0 && ! r.inst->programLoadPending &&
           r.inst->contentLoadState (&message) == 3 && ! message.empty() && r.inst->engine->preparedOscContent() == previous,
           "decode failure keeps the audible content and reports the error");
    check (r.programName() == "Retry" && buildStateChunk (r.inst).find ("Retry") != std::string::npos, "decode failure retains the requested name and save state");
    inject = Failure::engine;
    r.setProgram (cold);
    const auto serial = r.inst->programLoadSerial.load();
    check (r.gate.waitArrived (serial), "retry can decode after a failure");
    r.gate.release (serial);
    const double until = nowMs() + 4000;
    while (nowMs() < until && r.inst->programLoadPending.load())
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    check (r.inst->programLoadFailure == Failure::engine && r.inst->programLoadsPartial == 1 && r.inst->programLoadsApplied == 0 &&
           r.inst->engine->preparedOscContent() == previous && r.programName() == "Retry" && buildStateChunk (r.inst).find ("Retry") != std::string::npos,
           "engine failure closes the stage and reports a partial swap without counting success");
    r.inst->synchronousLoads.store (true);
    inject = Failure::overlay;
    r.setProgram (cold);
    const auto audio = r.inst->engine->preparedOscContent();
    check (r.inst->programLoadFailure == Failure::overlay && r.inst->programLoadsPartial == 2 && audio &&
           synthyboy::contentSlotUsable (*audio, synthyboy::ContentSlotKind::wavetable, 0) && r.programName() == "Retry" &&
           buildStateChunk (r.inst).find ("Retry") != std::string::npos, "overlay failure leaves the audible and saved program intact");
    inject = Failure::none;
    r.setProgram (base);
    check (r.inst->programLoadFailure == Failure::none && r.inst->contentLoadState (nullptr) != 3 && r.programName() == "Original" &&
           ! synthyboy::contentSlotUsable (*r.inst->engine->preparedOscContent(), synthyboy::ContentSlotKind::wavetable, 0),
           "successful load clears the error and installs the next sound");
    r.close();
}

int main()
{
    char tmpl[] = "/tmp/sbpcc-XXXXXX";
    const char* made = mkdtemp (tmpl);
    if (made == nullptr)
        return 2;
    const std::string root = made;
    testMidiDelivery (root);
    testMixerDuringProgramLoad (root);
    testLoadBurst (root);
    testLoadFailures (root);
    testWholeStateSnapshot (root);
    testInstrumentImport (root);
    constexpr int kLead = 40, kTail = 40;   // blocks before the change and after the swap

    // the same voice state in two rigs is the base of (b) and (c): one note, the same blocks, the same preset
    // control: two rigs that do the same things sound the same (without it (b) and (c) could not compare across instances)
    {
        fs::create_directories (root + "/ctl1");
        fs::create_directories (root + "/ctl2");
        Rig a (root + "/ctl1"), b (root + "/ctl2");
        const int pa = a.addPreset ("Ctl", -1), pb = b.addPreset ("Ctl", -1);
        a.setProgram (pa);
        b.setProgram (pb);
        a.note (0x90, 60, 100);
        b.note (0x90, 60, 100);
        check (sameBits (a.render (kLead), b.render (kLead)) && ! silent (a.render (4)), "control: two instances with the same preset and note render bit-identical audio");
    }

    // (a) the call does not wait for the build; the synchronous load of an equally cold table does
    double syncMs = 0.0, callMs = 0.0;
    {
        fs::create_directories (root + "/a1");
        Rig sync (root + "/a1", true);
        const int p = sync.addPreset ("TableA", 101);
        const double t0 = nowMs();
        sync.setProgram (p);
        syncMs = nowMs() - t0;
        check (sync.inst->engine->preparedOscContent() && synthyboy::contentSlotUsable (*sync.inst->engine->preparedOscContent(), synthyboy::ContentSlotKind::wavetable, 0), "(e) offline: the table is in the engine when effSetProgram returns");
        check (sync.inst->programLoadsApplied.load() == 0 && ! sync.inst->programLoadPending.load(), "(e) offline: no job was started");
    }
    {
        fs::create_directories (root + "/a2");
        Rig r (root + "/a2");
        const int base = r.addPreset ("Base", -1);
        const int p = r.addPreset ("TableB", 102);
        r.setProgram (base);
        r.note (0x90, 60, 100);
        const std::vector<float> beforeCall = r.render (kLead);
        (void) beforeCall;
        const double t0 = nowMs();
        r.setProgram (p);
        callMs = nowMs() - t0;
        check (r.gate.waitArrived (r.inst->programLoadSerial.load()), "(a) the job reached its swap");
        check (r.inst->programLoadPending.load(), "(a) the load is pending while the content is being built");
        check (r.programName() == r.inst->programs[static_cast<size_t> (p) - 1].name, "(a) effGetProgramName answers the new program at once");
        check (r.e->dispatcher (r.e, effGetProgram, 0, 0, nullptr, 0.0f) == p, "(a) effGetProgram answers the new program at once");
        std::printf ("INFO  synchronous load of a cold 256-frame table %.2f ms, the background call %.3f ms\n", syncMs, callMs);
        check (callMs * 10.0 < syncMs, "(a) the call returns in under a tenth of the time the build takes on the caller (call " + std::to_string (callMs) + " ms, build " + std::to_string (syncMs) + " ms)");
        r.gate.release (r.inst->programLoadSerial.load());
        check (r.waitApplied (1), "(a) the swap happens when the gate lets the job go");
    }

    // (b) the audio before the swap is the previous preset's, bit for bit; (c) after the swap it is the synchronous load of the new preset from the same voice state
    {
        fs::create_directories (root + "/b1");
        fs::create_directories (root + "/b2");
        fs::create_directories (root + "/b3");
        Rig held (root + "/b1");     // the previous preset keeps playing: no program change at all
        Rig bg (root + "/b2");       // the change in the background
        Rig ref (root + "/b3", true); // the change synchronously
        const int h0 = held.addPreset ("Base", -1);
        const int g0 = bg.addPreset ("Base", -1), g1 = bg.addPreset ("TableC", 103);
        const int r0 = ref.addPreset ("Base", -1), r1 = ref.addPreset ("TableC", 103);
        held.setProgram (h0);
        bg.setProgram (g0);
        ref.setProgram (r0);
        held.note (0x90, 60, 100);
        bg.note (0x90, 60, 100);
        ref.note (0x90, 60, 100);
        const std::vector<float> h1 = held.render (kLead), g = bg.render (kLead), r = ref.render (kLead);
        check (sameBits (h1, g) && sameBits (h1, r), "(b) setup: the three instances sound alike before the change");
        bg.setProgram (g1);
        check (bg.gate.waitArrived (bg.inst->programLoadSerial.load()), "(b) the job reached its swap");
        const std::vector<float> heldMid = held.render (kTail), bgMid = bg.render (kTail), refMid = ref.render (kTail);   // the reference loads the new preset synchronously at the point where the swap will be
        check (! silent (bgMid), "(b) the old preset is still sounding while the content is built");
        check (sameBits (heldMid, bgMid) && sameBits (heldMid, refMid), "(b) the audio between the call and the swap is bit-identical to the previous preset's");
        bg.gate.release (bg.inst->programLoadSerial.load());
        check (bg.waitApplied (1), "(c) the swap happened");
        ref.setProgram (r1);
        const std::vector<float> bgAfter = bg.render (kTail), refAfter = ref.render (kTail), heldAfter = held.render (kTail);
        check (! sameBits (bgAfter, heldAfter), "(c) the new preset is what plays after the swap (it differs from the previous preset continued)");
        check (sameBits (bgAfter, refAfter), "(c) after the swap the audio is bit-identical to a synchronous load of the new preset from the same voice state");
        check (bg.inst->contentPublishSeq.load() > 0 && bg.inst->engine->preparedOscContent() && synthyboy::contentSlotUsable (*bg.inst->engine->preparedOscContent(), synthyboy::ContentSlotKind::wavetable, 0), "(c) the engine holds the new preset's table");
        bg.close();
        held.close();
        ref.close();
    }

    // (d) two changes in a row: the first one's content is never applied, the final state is the second one's
    {
        fs::create_directories (root + "/d1");
        fs::create_directories (root + "/d2");
        Rig bg (root + "/d1");
        Rig ref (root + "/d2", true);
        const int g0 = bg.addPreset ("Base", -1), g1 = bg.addPreset ("TableD1", 104), g2 = bg.addPreset ("TableD2", 105);
        const int r0 = ref.addPreset ("Base", -1), r2 = ref.addPreset ("TableD2", 105);
        bg.setProgram (g0);
        ref.setProgram (r0);
        bg.note (0x90, 60, 100);
        ref.note (0x90, 60, 100);
        check (sameBits (bg.render (kLead), ref.render (kLead)), "(d) setup: both instances sound alike before the changes");
        bg.setProgram (g1);
        const uint64_t first = bg.inst->programLoadSerial.load();
        check (bg.gate.waitArrived (first), "(d) the first job already started before the newer request");
        bg.setProgram (g2);
        const uint64_t second = bg.inst->programLoadSerial.load();
        check (second != first, "(d) the second change moved the serial");
        check (bg.gate.waitArrived (first) && bg.gate.waitArrived (second), "(d) both jobs have built their content");
        check (bg.e->dispatcher (bg.e, effGetProgram, 0, 0, nullptr, 0.0f) == g2, "(d) effGetProgram answers the second program");
        bg.gate.release (second);
        check (bg.waitApplied (1), "(d) the second change is applied");
        bg.gate.release (first);   // the stale job comes last: it must change nothing
        const double end = nowMs() + 4000;
        while (nowMs() < end && bg.inst->programLoadsDropped.load() < 1)
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        check (bg.inst->programLoadsDropped.load() == 1 && bg.inst->programLoadsApplied.load() == 1, "(d) the first change was dropped, not applied (applied " + std::to_string (bg.inst->programLoadsApplied.load()) + ", dropped " + std::to_string (bg.inst->programLoadsDropped.load()) + ")");
        ref.setProgram (r2);
        bg.note (0x90, 64, 100);    // a preset change ends the sounding notes: the new preset is heard on a note sent after the change, also when it arrives before the swap
        ref.note (0x90, 64, 100);
        const std::vector<float> bgFinal = bg.render (kTail), refFinal = ref.render (kTail);
        check (sameBits (bgFinal, refFinal), "(d) the final audio is the second preset's, as a synchronous load of it");
        check (! silent (std::vector<float> (refFinal.end() - 256, refFinal.end())), "(d) a note sent right after the change sounds in the new preset");
        {
            fs::create_directories (root + "/d3");
            Rig other (root + "/d3", true);   // the first preset alone, loaded synchronously at the same point: its sound is not the second's
            const int o0 = other.addPreset ("Base", -1), o1 = other.addPreset ("TableD1", 104);
            other.setProgram (o0);
            other.note (0x90, 60, 100);
            (void) other.render (kLead);
            other.setProgram (o1);
            other.note (0x90, 64, 100);
            check (! sameBits (other.render (kTail), refFinal), "(d) setup: the first preset sounds different from the second (so a late apply of the first would show)");
        }
        bg.close();
        ref.close();
    }

    // a preset whose content is ready stays synchronous: the same program again (its table is in memory) is applied before the call returns
    {
        fs::create_directories (root + "/s1");
        Rig r (root + "/s1");
        const int p = r.addPreset ("TableS", 106);
        r.setProgram (p);
        check (r.gate.waitArrived (r.inst->programLoadSerial.load()), "ready: the first load of a cold table is a job");
        r.gate.release (r.inst->programLoadSerial.load());
        check (r.waitApplied (1), "ready: the job applied it");
        r.setProgram (p);
        check (r.inst->programLoadsApplied.load() == 1 && ! r.inst->programLoadPending.load(), "ready: the same table again (resident) is applied before the call returns, no second job");
        const int saw = r.addPreset ("Saw", -1);
        r.setProgram (saw);
        check (r.inst->programLoadsApplied.load() == 1 && ! r.inst->programLoadPending.load(), "ready: a preset without file content is applied before the call returns");
    }

    std::error_code ec;
    fs::remove_all (root, ec);
    std::printf ("%s\n", fails == 0 ? "program_change_content_host: all passed" : "program_change_content_host: FAILED");
    return fails == 0 ? 0 : 1;
}
