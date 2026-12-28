// SynthyBoy - render_package: plays notes on a built plugin library and writes what comes out.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Usage: render_package <plugin library in a package folder> <job file>
// One job per line: OUT<TAB>STATE<TAB>SECONDS<TAB>NOTES
//   OUT      float32 stereo at 44100 Hz, interleaved
//   STATE    a state document (JSON file) or #N, the factory program N
//   NOTES    START:KEY:VELOCITY:LENGTH in seconds, separated by commas
// The host clock runs at 120 BPM from bar 1. Each job has its own instance. Prints one line per job: OUT, the slowest block in ms, the mean load of one core in %, the program name.
// Built and run by tools/sound-check/sound-check.py.
#include "mpc_vst2_abi.h"
#include "../../shell-mpc/vendor_calls.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace
{
constexpr double kRate = 44100.0;
constexpr int kBlock = 128;
VstTimeInfo clockInfo {};

VstIntPtr hostCallback (AEffect*, VstInt32 opcode, VstInt32, VstIntPtr, void*, float)
{
    if (opcode == audioMasterVersion) return 2400;
    if (opcode == audioMasterGetTime) return reinterpret_cast<VstIntPtr> (&clockInfo);
    return 0;
}

struct Event { long frame; int status, key, velocity; };

std::vector<Event> parseNotes (const std::string& text)
{
    std::vector<Event> events;
    std::istringstream in (text);
    for (std::string item; std::getline (in, item, ',');)
    {
        double start = 0, length = 0; int key = 0, velocity = 0;
        if (std::sscanf (item.c_str(), "%lf:%d:%d:%lf", &start, &key, &velocity, &length) != 4) { std::fprintf (stderr, "bad note '%s'\n", item.c_str()); std::exit (2); }
        events.push_back ({ static_cast<long> (start * kRate), 0x90, key, velocity });
        events.push_back ({ static_cast<long> ((start + length) * kRate), 0x80, key, 0 });
    }
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.frame < b.frame; });
    return events;
}

bool render (AEffect* (*entry) (audioMasterCallback), const std::string& out, const std::string& state, double seconds, const std::string& notes)
{
    clockInfo = {};
    clockInfo.sampleRate = kRate; clockInfo.tempo = 120.0; clockInfo.timeSigNumerator = clockInfo.timeSigDenominator = 4;
    clockInfo.flags = kVstPpqPosValid | kVstTempoValid | kVstBarsValid | kVstTimeSigValid;
    AEffect* e = entry (hostCallback);
    if (e == nullptr || e->magic != kEffectMagic) { std::fprintf (stderr, "no effect\n"); return false; }
    e->dispatcher (e, effOpen, 0, 0, nullptr, 0.0f);
    e->dispatcher (e, effVendorSpecific, synthyboy_mpc::kVendorSynchronousLoads, 1, nullptr, 0.0f);
    e->dispatcher (e, effSetSampleRate, 0, 0, nullptr, static_cast<float> (kRate));
    e->dispatcher (e, effSetBlockSize, 0, kBlock, nullptr, 0.0f);
    e->dispatcher (e, effMainsChanged, 0, 1, nullptr, 0.0f);
    if (state[0] == '#')
        e->dispatcher (e, effSetProgram, 0, std::atoi (state.c_str() + 1), nullptr, 0.0f);
    else
    {
        std::ifstream f (state, std::ios::binary);
        std::vector<char> bytes ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        if (bytes.empty()) { std::fprintf (stderr, "no state %s\n", state.c_str()); return false; }
        e->dispatcher (e, effSetChunk, 0, static_cast<VstIntPtr> (bytes.size()), bytes.data(), 0.0f);
    }
    std::vector<std::vector<float>> buffers (static_cast<size_t> (std::max (2, e->numOutputs + e->numInputs)), std::vector<float> (kBlock));
    std::vector<float*> outs, ins;
    for (int i = 0; i < e->numOutputs; ++i) outs.push_back (buffers[static_cast<size_t> (i)].data());
    for (int i = 0; i < e->numInputs; ++i) ins.push_back (buffers[static_cast<size_t> (e->numOutputs + i)].data());
    const auto events = parseNotes (notes);
    const long settle = static_cast<long> (0.5 * kRate), total = settle + static_cast<long> (seconds * kRate);   // half a second of rest in real time with the transport stopped: the worker threads finish the impulses
    std::ofstream file (out, std::ios::binary);
    size_t next = 0; double slowest = 0, spent = 0;
    for (long at = -settle; at < total - settle; at += kBlock)
    {
        VstMidiEvent midi[64] {};
        struct { VstInt32 numEvents; VstIntPtr reserved; VstEvent* events[64]; } list {};
        while (next < events.size() && events[next].frame < at + kBlock && list.numEvents < 64)
        {
            auto& m = midi[list.numEvents];
            m.type = kVstMidiType; m.byteSize = sizeof (VstMidiEvent); m.deltaFrames = static_cast<VstInt32> (std::max (0L, events[next].frame - at));
            m.midiData[0] = static_cast<char> (events[next].status); m.midiData[1] = static_cast<char> (events[next].key); m.midiData[2] = static_cast<char> (events[next].velocity);
            list.events[list.numEvents++] = reinterpret_cast<VstEvent*> (&m);
            ++next;
        }
        clockInfo.samplePos = static_cast<double> (std::max (0L, at)); clockInfo.ppqPos = clockInfo.samplePos / kRate * 2.0; clockInfo.barStartPos = 4.0 * static_cast<long> (clockInfo.ppqPos / 4.0);
        if (at >= 0) clockInfo.flags |= kVstTransportPlaying;
        else std::this_thread::sleep_for (std::chrono::duration<double> (kBlock / kRate));
        const auto t0 = std::chrono::steady_clock::now();
        if (list.numEvents > 0) e->dispatcher (e, effProcessEvents, 0, 0, &list, 0.0f);
        e->processReplacing (e, ins.data(), outs.data(), kBlock);
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        slowest = std::max (slowest, ms); spent += ms;
        if (at < 0) continue;
        float frame[2 * kBlock];
        for (int i = 0; i < kBlock; ++i) { frame[2 * i] = outs[0][i]; frame[2 * i + 1] = outs[e->numOutputs > 1 ? 1 : 0][i]; }
        file.write (reinterpret_cast<const char*> (frame), sizeof frame);
    }
    char program[256] {};
    e->dispatcher (e, effGetProgramName, 0, 0, program, 0.0f);
    e->dispatcher (e, effMainsChanged, 0, 0, nullptr, 0.0f);
    e->dispatcher (e, effClose, 0, 0, nullptr, 0.0f);
    std::printf ("%s\t%.2f\t%.1f\t%s\n", out.c_str(), slowest, spent / (1000.0 * static_cast<double> (total) / kRate) * 100.0, program);
    return true;
}
}

int main (int argc, char** argv)
{
    if (argc != 3) { std::fprintf (stderr, "usage: render_package <plugin library> <job file>\n"); return 2; }
    void* lib = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL);
    if (lib == nullptr) { std::fprintf (stderr, "dlopen: %s\n", dlerror()); return 1; }
    const auto entry = reinterpret_cast<AEffect* (*) (audioMasterCallback)> (dlsym (lib, "VSTPluginMain"));
    if (entry == nullptr) { std::fprintf (stderr, "no VSTPluginMain\n"); return 1; }
    std::ifstream jobs (argv[2]);
    for (std::string line; std::getline (jobs, line);)
    {
        std::vector<std::string> f;
        std::istringstream in (line);
        for (std::string cell; std::getline (in, cell, '\t');) f.push_back (cell);
        if (f.size() != 4 || ! render (entry, f[0], f[1], std::atof (f[2].c_str()), f[3])) { std::fprintf (stderr, "job failed: %s\n", line.c_str()); return 1; }
    }
    return 0;
}
