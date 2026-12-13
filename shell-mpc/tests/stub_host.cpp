// SynthyBoy - shell-mpc acceptance: a minimal VST2 stub host (state round trip with a `content` section, two-thread parameter writes while processing).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Usage: stub_host <plugin library>. Links the core only to build a state document that has content. Run the ThreadSanitizer build of it too.
#include "../host_param_map.h"
#include "mpc_vst2_abi.h"
#include "synthyboy/content_state.h"
#include "synthyboy/state.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <thread>
#include <vector>

static std::atomic<VstInt32> watchedIndex { -1 };   // a host parameter whose automation (the plugin telling the host a new value) is counted and the last value kept
static std::atomic<int> watchedCount { 0 };
static std::atomic<float> watchedValue { -1.0f };

static VstIntPtr hostCallback (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float opt)
{
    if (opcode == audioMasterAutomate && index == watchedIndex.load())
    {
        watchedValue.store (opt);
        watchedCount.fetch_add (1);
    }
    return opcode == audioMasterVersion ? 2400 : 0;
}

static int fails = 0;
static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++fails;
}

static std::string getChunk (AEffect* e)
{
    void* data = nullptr;
    const VstIntPtr n = e->dispatcher (e, effGetChunk, 0, 0, &data, 0.0f);
    return (data != nullptr && n > 0) ? std::string (static_cast<const char*> (data), static_cast<size_t> (n)) : std::string();
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::fprintf (stderr, "usage: stub_host <plugin>\n"); return 2; }
    void* lib = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
    if (lib == nullptr) { std::fprintf (stderr, "dlopen: %s\n", dlerror()); return 2; }
    using MainProc = AEffect* (*) (audioMasterCallback);
    auto entry = reinterpret_cast<MainProc> (dlsym (lib, "VSTPluginMain"));
    if (entry == nullptr) { std::fprintf (stderr, "no VSTPluginMain\n"); return 2; }
    AEffect* e = entry (hostCallback);
    if (e == nullptr || e->magic != kEffectMagic) { std::fprintf (stderr, "bad AEffect\n"); return 2; }

    e->dispatcher (e, effOpen, 0, 0, nullptr, 0.0f);
    e->dispatcher (e, effSetSampleRate, 0, 0, nullptr, 44100.0f);
    e->dispatcher (e, effSetBlockSize, 0, 128, nullptr, 0.0f);
    e->dispatcher (e, effMainsChanged, 0, 1, nullptr, 0.0f);

    // 1. state round trip with a content section (a custom LFO shape and a velocity curve: no file references, so no content store is needed)
    synthyboy::ParamValues values = synthyboy::ParamValues::defaults();
    synthyboy::StateContent content;
    synthyboy::ContentLfoShape shape;
    shape.lfo = 2; shape.name = "AcceptShape"; shape.smooth = true;
    shape.points = { { 0.0f, 0.0f }, { 0.25f, 1.0f }, { 0.6f, 0.3f }, { 1.0f, 0.0f } };
    content.lfoShapes.push_back (shape);
    content.velocityCurve = { { 0.0f, 0.0f }, { 0.5f, 0.8f }, { 1.0f, 1.0f } };
    const std::string doc = synthyboy::saveState (values, content);
    check (doc.find ("AcceptShape") != std::string::npos, "the test document has a content section");

    e->dispatcher (e, effSetChunk, 0, static_cast<VstIntPtr> (doc.size()), const_cast<char*> (doc.data()), 0.0f);
    const std::string a = getChunk (e);
    check (a.find ("AcceptShape") != std::string::npos, "content survives effSetChunk -> effGetChunk");
    check (a.find ("lfo_shapes") != std::string::npos, "the saved chunk has the lfo_shapes part");
    e->dispatcher (e, effSetChunk, 0, static_cast<VstIntPtr> (a.size()), const_cast<char*> (a.data()), 0.0f);
    const std::string b = getChunk (e);
    check (! a.empty() && a == b, "chunk with content is byte-identical after a second round trip");

    // 2. sample rate / block size change must re-prepare without crashing and still render
    e->dispatcher (e, effMainsChanged, 0, 0, nullptr, 0.0f);
    e->dispatcher (e, effSetSampleRate, 0, 0, nullptr, 48000.0f);
    e->dispatcher (e, effSetBlockSize, 0, 256, nullptr, 0.0f);
    e->dispatcher (e, effMainsChanged, 0, 1, nullptr, 0.0f);

    // 3. two writer threads (the MPC writes parameters from the audio thread and from the UI thread) while the audio thread processes
    std::vector<float> left (256), right (256);
    float* outs[2] = { left.data(), right.data() };
    std::atomic<bool> run { true };
    // The writers hit the engine parameters on the host list, the display and play parameters and the Q proxies as the MPC does; the native UI handle bank (the Mixer SOLO / MUTE handles among them) is
    // left out on purpose: random writes to the Mixer MUTE / SOLO handles would mute the sound of section 4 (they are part of the state now, section 5 tests them).
    std::vector<VstInt32> writable;
    for (VstInt32 h = 0; h < e->numParams; ++h)
        if (synthyboy_mpc::hostmap::hostToInternal (h) < synthyboy_mpc::hostmap::kNativeUiBase)
            writable.push_back (h);
    const unsigned n = static_cast<unsigned> (writable.size());
    auto writer = [&] (unsigned seed)
    {
        unsigned s = seed;
        while (run.load())
        {
            s = s * 1664525u + 1013904223u;
            const VstInt32 index = writable[(s >> 8) % n];
            e->setParameter (e, index, static_cast<float> ((s >> 4) & 0xffff) / 65535.0f);
            (void) e->getParameter (e, index);
        }
    };
    std::thread t1 (writer, 1u), t2 (writer, 2u);
    bool finite = true;
    for (int block = 0; block < 400; ++block)
    {
        e->processReplacing (e, nullptr, outs, 256);
        for (int i = 0; i < 256; ++i) finite = finite && left[i] == left[i] && right[i] == right[i];
        if (block % 50 == 0) (void) getChunk (e);
    }
    run.store (false);
    t1.join(); t2.join();
    check (finite, "audio stayed finite while two threads wrote parameters");
    e->processReplacing (e, nullptr, outs, 0);
    check (true, "a zero-frame process call returned");

    // 4. event flood: two note-ons, far more controller events than any buffer holds, then the two note-offs, all for one block.
    //    Whatever is dropped, the note-offs must arrive: afterwards the instrument has to go quiet.
    {
        const std::string init = synthyboy::saveState (synthyboy::ParamValues::defaults());
        e->dispatcher (e, effSetChunk, 0, static_cast<VstIntPtr> (init.size()), const_cast<char*> (init.data()), 0.0f);
        const int flood = 4000, after = 300, total = 2 + flood + 2 + after;
        std::vector<VstMidiEvent> midi (static_cast<size_t> (total));
        std::vector<char> block (sizeof (VstEvents) + sizeof (VstEvent*) * static_cast<size_t> (total));
        auto* list = reinterpret_cast<VstEvents*> (block.data());
        list->numEvents = total; list->reserved = 0;
        auto put = [&] (int i, int status, int d1, int d2, int frame)
        {
            VstMidiEvent& m = midi[static_cast<size_t> (i)];
            std::memset (&m, 0, sizeof (m));
            m.type = kVstMidiType; m.byteSize = sizeof (VstMidiEvent); m.deltaFrames = frame;
            m.midiData[0] = static_cast<char> (status); m.midiData[1] = static_cast<char> (d1); m.midiData[2] = static_cast<char> (d2);
            list->events[i] = reinterpret_cast<VstEvent*> (&m);
        };
        put (0, 0x90, 60, 100, 0); put (1, 0x90, 64, 100, 0);
        for (int i = 0; i < flood; ++i) put (2 + i, 0xB0, 1, i % 128, 10 + (i * 200) / flood);
        put (2 + flood, 0x80, 60, 0, 250); put (3 + flood, 0x80, 64, 0, 250);
        for (int i = 0; i < after; ++i) put (4 + flood + i, 0xB0, 1, i % 128, 252); // controllers after the note-offs must not push them out
        e->dispatcher (e, effProcessEvents, 0, 0, list, 0.0f);
        double tailPeak = 0.0; bool sounded = false;
        const int blocks = (48000 * 4) / 256;
        for (int b2 = 0; b2 < blocks; ++b2)
        {
            e->processReplacing (e, nullptr, outs, 256);
            for (int i = 0; i < 256; ++i)
            {
                const double v = left[i] < 0 ? -left[i] : left[i];
                if (v > 1e-4) sounded = true;
                if (b2 >= blocks - 40 && v > tailPeak) tailPeak = v;
            }
        }
        check (sounded, "event flood: the notes sounded");
        check (tailPeak < 1e-4, "event flood: both note-offs arrived (quiet 4 s later)");
    }

    // 5. the Mixer MUTE / SOLO handles are part of the state: a load clears them, a saved chunk brings them back
    {
        const VstInt32 muteMaster = synthyboy_mpc::hostmap::internalToHost (synthyboy_mpc::hostmap::kNativeUiBase + synthyboy_mpc::nativeui::kMixerControl + synthyboy_mpc::nativeui::mixer::kMute + 9);
        const VstInt32 soloOsc4 = synthyboy_mpc::hostmap::internalToHost (synthyboy_mpc::hostmap::kNativeUiBase + synthyboy_mpc::nativeui::kMixerControl + synthyboy_mpc::nativeui::mixer::kSolo + 3);
        const std::string init = synthyboy::saveState (synthyboy::ParamValues::defaults());
        auto load = [&] (const std::string& chunk) { e->dispatcher (e, effSetChunk, 0, static_cast<VstIntPtr> (chunk.size()), const_cast<char*> (chunk.data()), 0.0f); };
        // one note held for 40 blocks, then released; the peak of the output
        auto notePeak = [&]
        {
            for (int b2 = 0; b2 < 4; ++b2) e->processReplacing (e, nullptr, outs, 256);   // the master mute is a short ramp: let it settle before the note
            VstMidiEvent on {};
            on.type = kVstMidiType; on.byteSize = sizeof (VstMidiEvent);
            on.midiData[0] = static_cast<char> (0x90); on.midiData[1] = 60; on.midiData[2] = 100;
            std::vector<char> blk (sizeof (VstEvents) + sizeof (VstEvent*));
            auto* list = reinterpret_cast<VstEvents*> (blk.data());
            list->numEvents = 1; list->reserved = 0; list->events[0] = reinterpret_cast<VstEvent*> (&on);
            e->dispatcher (e, effProcessEvents, 0, 0, list, 0.0f);
            double peak = 0.0;
            for (int b2 = 0; b2 < 40; ++b2)
            {
                e->processReplacing (e, nullptr, outs, 256);
                for (int i = 0; i < 256; ++i) peak = std::max (peak, static_cast<double> (std::fabs (left[i])));
            }
            VstMidiEvent off = on; off.midiData[0] = static_cast<char> (0x80);
            list->events[0] = reinterpret_cast<VstEvent*> (&off);
            e->dispatcher (e, effProcessEvents, 0, 0, list, 0.0f);
            for (int b2 = 0; b2 < 400; ++b2) e->processReplacing (e, nullptr, outs, 256);   // the release dies
            return peak;
        };
        load (init);
        check (notePeak() > 1e-3, "mixer: the default sound is audible");
        // no wait for the restore window (2 s after a chunk load): the user's tap right after a load is a real edit
        e->setParameter (e, muteMaster, 1.0f);
        check (e->getParameter (e, muteMaster) >= 0.5f, "mixer: the Master MUTE handle reads back as set");
        check (notePeak() < 1e-6, "mixer: a muted Master is silent");
        const std::string muted = getChunk (e);
        check (muted.find ("\"mixer\":{\"mute\":512,\"solo\":0}") != std::string::npos, "mixer: the saved chunk carries the mute mask");
        load (init);
        check (e->getParameter (e, muteMaster) < 0.5f, "mixer: loading a state without the block clears the mute");
        check (notePeak() > 1e-3, "mixer: the sound is back after the load");
        check (getChunk (e).find ("\"mixer\"") == std::string::npos, "mixer: a clean state saves no mixer block");
        load (muted);
        check (e->getParameter (e, muteMaster) >= 0.5f, "mixer: a chunk with a mute restores it");
        check (notePeak() < 1e-6, "mixer: the restored mute is silent");
        check (getChunk (e) == muted, "mixer: the chunk with a mute is byte-identical after the reload");
        // the restore window is open right after a load: the host's echo of the saved value changes nothing, the user's opposite tap is applied
        e->setParameter (e, muteMaster, 1.0f);
        check (e->getParameter (e, muteMaster) >= 0.5f, "mixer: an echo of the saved mute in the restore window changes nothing");
        e->setParameter (e, muteMaster, 0.0f);
        check (e->getParameter (e, muteMaster) < 0.5f, "mixer: a real un-mute tap inside the restore window is applied");
        check (getChunk (e).find ("\"mixer\"") == std::string::npos, "mixer: the tap in the window reached the saved state");
        load (init);
        // Solo handle, right after a load; the saved chunk carries it; a new load clears it
        e->setParameter (e, soloOsc4, 1.0f);
        check (e->getParameter (e, soloOsc4) >= 0.5f, "mixer: the Osc 4 SOLO handle reads back as set");
        const std::string soloed = getChunk (e);
        check (soloed.find ("\"mixer\":{\"mute\":0,\"solo\":8}") != std::string::npos, "mixer: the saved chunk carries the solo mask");
        load (init);
        check (e->getParameter (e, soloOsc4) < 0.5f, "mixer: loading a state without the block clears the solo");
        load (soloed);
        check (e->getParameter (e, soloOsc4) >= 0.5f, "mixer: a chunk with a solo restores it");
        // the Init program (0) replaces the masks: the first effSetProgram after a chunk is the protected re-selection of the saved program (it only disarms the protection), the second one loads
        load (muted);
        check (e->getParameter (e, muteMaster) >= 0.5f, "mixer: the mute is back before the Init program");
        e->dispatcher (e, effSetProgram, 0, 0, nullptr, 0.0f);
        e->dispatcher (e, effSetProgram, 0, 0, nullptr, 0.0f);
        check (e->getParameter (e, muteMaster) < 0.5f, "mixer: the Init program clears the mute");
        check (getChunk (e).find ("\"mixer\"") == std::string::npos, "mixer: the Init program saves no mixer block");
        // the host is told the handle values after a load (display thread: within a moment), so its toggle Button is not stale
        watchedCount.store (0); watchedValue.store (-1.0f); watchedIndex.store (muteMaster);
        load (muted);
        // A notification from the preceding Init can still be queued. Wait for the loaded mute value.
        for (int w = 0; w < 100 && watchedValue.load() < 0.5f; ++w) std::this_thread::sleep_for (std::chrono::milliseconds (20));
        check (watchedCount.load() > 0 && watchedValue.load() >= 0.5f, "mixer: the host is told the Master MUTE handle value after a load");
        watchedIndex.store (-1);
        load (init);
    }

    e->dispatcher (e, effMainsChanged, 0, 0, nullptr, 0.0f);
    e->dispatcher (e, effClose, 0, 0, nullptr, 0.0f);
    std::printf ("stub_host: %s\n", fails == 0 ? "OK" : "FAILED");
    return fails == 0 ? 0 : 1;
}
