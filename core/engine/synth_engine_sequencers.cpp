// SynthyBoy - engine: the arpeggiator and the clip player: their keys, steps and clocks.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/midi_events.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <type_traits>
#include "synth_engine.h"
#include "synthyboy/state.h"
#include "synthyboy/mixer_routing.h"
#include "osc/lib_osc.h"

#include <chrono>
#include "dsp/section_timing.h"
#include "dsp/peak.h"
#include "dsp/master_stage.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "synthyboy/fx_rack.h"
#include "osc/wavetable_bank.h"
#include "osc/wavetable_registry.h"

namespace synthyboy
{
namespace synth
{
/** The global swing (master.swing, master.swing_division): a time warp of the sequencers' clock. Steps are planned on a straight ("nominal") time; what lies at beat q of it sounds at
    q + d * tri (q), with tri the distance to the nearest even multiple of the division u and d = (swing - 50) / 50. Note starts, note ends and the clock of the arpeggiator follow it.
    d = 0 leaves the time as it is. */
struct SequencerSwing
{
    double d = 0.0, u = 0.25, samplesPerBeat = 1.0, clock = 0.0, beats = 0.0;   // the sample `clock` lies on the beat `beats`

    double phase (double beat) const noexcept
    {
        const double m = std::fmod (beat, 2.0 * u);
        return m < 0.0 ? m + 2.0 * u : m;
    }
    /** The nominal time of the sample that sounds now. */
    double nominal (double sample) const noexcept
    {
        if (d == 0.0)
            return sample;
        const double m = phase (beats + (sample - clock) / samplesPerBeat), peak = u * (1.0 + d);
        const double q = m < peak ? m / (1.0 + d) : u + (m - peak) / (1.0 - d);
        return sample + (q - m) * samplesPerBeat;
    }
    /** The sample at which the nominal time `at` sounds. */
    double sounding (double at) const noexcept
    {
        if (d == 0.0)
            return at;
        const double m = phase (beats + (at - clock) / samplesPerBeat);
        return at + d * (m < u ? m : 2.0 * u - m) * samplesPerBeat;
    }
};

namespace
{
using Swing = SequencerSwing;

Swing swingOf (const float* base, double samplesPerBeat, double clock, double beats) noexcept
{
    static const int amount = findParamIndex (hashKey ("master.swing")), division = findParamIndex (hashKey ("master.swing_division"));
    Swing s;
    s.d = (static_cast<double> (base[amount]) - 50.0) / 50.0;
    s.u = std::ldexp (2.0, -static_cast<int> (base[division] + 0.5f));   // 1/2 .. 1/128 note
    s.samplesPerBeat = samplesPerBeat;
    s.clock = clock;
    s.beats = beats;
    return s;
}

/** On the beats of the song. */
template <typename Globals>
Swing songSwing (const float* base, const Globals& g, double blockClock, double blockBeats) noexcept
{
    return swingOf (base, 60.0 / std::max (20.0, g.bpm) * std::max (8000.0, g.sampleRate), blockClock, blockBeats);
}

} // namespace

/** The swing of the arpeggiator. A division shorter than a step would leave every step where it is, so the pairs are at least two steps long. Steps on the song swing on its beats, steps that count from the
    key on their own: the first one is straight, the second one moves. Without the beat a step counts as a sixteenth. */
SequencerSwing SynthEngine::arpSwing() const noexcept
{
    const double step = arpSwingStepBeats();
    Swing s = arpFromKey || ! seqConfig.sync ? swingOf (base.data(), arpStepSamples() / step, arpAnchorSample, arpAnchorBeats)
                                                         : songSwing (base.data(), globals, seqBlockClock, seqBlockBeats);
    s.u = std::max (s.u, step);
    return s;
}

double SynthEngine::arpSwingStepBeats() const noexcept
{
    return ! seqConfig.sync ? 0.25 : seqConfig.stepBeats();
}

/** The next step that counts from the key, `steps` after the one that plays now. */
void SynthEngine::arpAdvanceFromKey (double steps) noexcept
{
    arpNextStepSample += steps * arpStepSamples();
    arpAnchorSample = arpNextStepSample;
    arpAnchorBeats += steps * arpSwingStepBeats();
}

double SynthEngine::clipGridNextSample() const noexcept
{
    const double quantizeBeats = static_cast<double> (clipQuantize.load (std::memory_order_relaxed));
    if (quantizeBeats <= 0.0)
        return songSwing (base.data(), globals, seqBlockClock, seqBlockBeats).nominal (seqSampleClock);
    // The source launches and releases a clip on the next point of its launch grid (default 1/16 note) of the host transport.
    const double sr = std::max (8000.0, globals.sampleRate);
    const double grid = std::max (1.0, quantizeBeats * (60.0 / std::max (20.0, globals.bpm)) * sr);
    const double phase = static_cast<double> (clipQuantizePhase.load (std::memory_order_relaxed)) * 0.001 * sr;
    // The grid is the one of the song (of the beat clock while the host stands still), as the swing is: `at` is the position in samples of the beats.
    const double at = seqBlockBeats * (60.0 / std::max (20.0, globals.bpm)) * sr + (seqSampleClock - seqBlockClock);
    return seqSampleClock + (phase + std::ceil ((at - phase) / grid - 1e-6) * grid - at);
}

uint32_t SynthEngine::nextSeqRng() noexcept
{
    uint32_t x = seqRngState;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    seqRngState = x != 0 ? x : 0x9E3779B9u;
    return seqRngState;
}

void SynthEngine::stopChannelSequencers (int channel) noexcept
{
    // AllNotesOff already handled the sounding voices. Forget the corresponding
    // held keys, scheduled launches and future NoteOffs without touching other channels.
    const auto onChannel = [channel] (const auto& held) { return held.channel == channel; };
    const int arpRemaining = static_cast<int> (std::remove_if (arpHeld, arpHeld + numArpHeld, onChannel) - arpHeld);
    if (arpRemaining != numArpHeld)
    {
        numArpHeld = arpRemaining;
        arpPublishHeld();
        if (numArpHeld == 0)
            arpStopRunning();
        else if (arpActive())
        {
            arpLastIdx = -1;
            arpBuildOrder (true);
        }
    }
    for (auto& note : arpActiveNotes.slots)
        if (note.active && note.channel == channel)
            note.active = false;
    for (auto& pending : arpPending.slots)
        if (pending.active && pending.channel == channel)
            pending.active = false;

    const bool topStopped = numExtHeld > 0 && extHeld[numExtHeld - 1].channel == channel;
    numExtHeld = static_cast<int> (std::remove_if (extHeld, extHeld + numExtHeld, onChannel) - extHeld);
    if (extStepRunning && extStepOwner.channel == channel)
        extStepRunning = false;
    if (extOffsetRunning && extOffsetOwner.channel == channel)
        extOffsetRunning = false;
    for (auto& pending : extPending.slots)
        if (pending.active && pending.channel == channel)
            pending.active = false;
    for (auto& note : extActiveNotes.slots)
        if (note.active && note.channel == channel)
            note.active = false;
    // the last key of the clip went with its channel: the one held before it plays again, as on its key up
    if (topStopped && numExtHeld > 0 && extClipActive() && globals.lfoContent->clip.spanMode != static_cast<int> (ContentClipSpan::poly))
    {
        const SeqHeldKey& top = extHeld[numExtHeld - 1];
        Event back;
        back.type = Event::NoteOn;
        back.key = static_cast<int16_t> (top.key);
        back.channel = static_cast<int16_t> (top.channel);
        back.value = top.velocity;
        extClipTriggerForKey (back);
    }
}

void SynthEngine::resetSequencers() noexcept
{
    numArpHeld = 0;
    extOrderCounter = 0;
    arpLastIdx = -1;
    arpStepIdx = arpCount = 0;
    arpPublishHeld();
    arpStopRunning();
    arpHasStarted = false;
    numExtHeld = 0;
    extStepIdx = 0;
    extPendDir = 1;
    extLastIdx = -1;
    extOffsetRunning = false;
    extStepRunning = false;
    seqSampleClock = seqBlockClock = seqBlockBeats = 0.0;
    arpNextStepSample = arpStartSample = arpAnchorSample = arpAnchorBeats = 0.0;
    arpFromKey = false;
    extNextStepSample = 0.0;
    seqRngState = 0x9E3779B9u;
    for (auto& a : arpActiveNotes.slots) a = {};
    for (auto& a : extActiveNotes.slots) a = {};
    for (auto& p : extPending.slots) p = {};
    for (auto& p : arpPending.slots) p = {};
    arpPending.limit = arpActiveNotes.limit = extActiveNotes.limit = extPending.limit = 0;
}

bool SynthEngine::arpActive() const noexcept
{
    return seqConfig.on;
}

bool SynthEngine::extClipActive() const noexcept
{
    return globals.lfoContent != nullptr && globals.lfoContent->clip.enabled;
}

double SynthEngine::arpStepSamples() const noexcept
{
    return std::max (16.0, seqConfig.stepSeconds (globals.bpm) * std::max (8000.0, globals.sampleRate));
}

float SynthEngine::nextSeqRandom() noexcept
{
    return static_cast<float> (nextSeqRng() & 0xFFFFFFu) * (1.0f / 16777216.0f);
}

void SynthEngine::arpStopAll() noexcept
{
    for (auto& pn : arpPending.slots) pn.active = false;
    arpPending.limit = 0;
    for (auto& an : arpActiveNotes.slots)
    {
        if (! an.active) continue;
        Event off;
        off.type = Event::NoteOff;
        off.channel = static_cast<int16_t> (an.channel);
        off.key = static_cast<int16_t> (an.key);
        off.noteId = an.noteId;
        noteOff (off, true);
        an.active = false;
    }
}

/** The held keys as the display reads them, in the order they were played. */
void SynthEngine::arpPublishHeld() noexcept
{
    for (int i = 0; i < numArpHeld; ++i)
        liveSeqHeld[i].store (static_cast<uint8_t> (std::clamp (arpHeld[i].key, 0, 127)), std::memory_order_relaxed);
    liveNumSeqHeld.store (numArpHeld, std::memory_order_release);
}

void SynthEngine::arpPublishStep (int step, int count) noexcept
{
    liveSeqStep.store (step, std::memory_order_relaxed);
    liveSeqCount.store (count, std::memory_order_relaxed);
}

/** The chord from the held keys. `shuffle` draws a new order for the modes RND ONCE and RND DRIFT; they also draw one when the number of notes changed, since the order counts through all of them. */
void SynthEngine::arpBuildOrder (bool shuffle) noexcept
{
    const int before = arpChordLen;
    arpChordLen = seq::buildChord (seqConfig, arpHeld, numArpHeld, arpChord);
    if (! shuffle && arpChordLen == before)
        return;
    for (int i = 0; i < arpChordLen; ++i)
        arpPerm[i] = i;
    if (seqConfig.mode == static_cast<int> (ContentArpMode::randOnce) || seqConfig.mode == static_cast<int> (ContentArpMode::randDrift))
        for (int i = arpChordLen - 1; i > 0; --i)
            std::swap (arpPerm[i], arpPerm[nextSeqRng() % static_cast<uint32_t> (i + 1)]);
}

void SynthEngine::arpStart() noexcept
{
    arpFromKey = ! seqConfig.songGrid() || seqConfig.start == seq::kStartKey || (! globals.playing && seqConfig.start == seq::kStartSong);
    arpAnchorSample = seqSampleClock;
    arpAnchorBeats = 0.0;
    const double arpTime = arpSwing().nominal (seqSampleClock);
    arpStepIdx = arpCount = 0;
    arpLastIdx = -1;
    arpRunning = true;
    arpNextStepSample = arpStartSample = arpTime;
    arpFirst = seqConfig.songGrid() && seqConfig.countsFromKey() && ! arpHasStarted;
    arpHasStarted = true;
    arpToRetrig = seqConfig.start == seq::kStartKey && seqConfig.cycleSteps() > 0.0;
    arpBuildOrder (true);
    arpOnSong = false;
    arpSyncToSong();
}

void SynthEngine::arpStopRunning() noexcept
{
    arpRunning = arpFirst = arpToRetrig = false;
    arpChordLen = 0;
    arpPublishStep (-1, -1);
}

constexpr double kSongEpsilon = 1.0e-6;   // beats: rounding of a step that sits on the end of the loop
constexpr double kNoStepBeats = 1.0e12;   // no step lies in the loop

/** Beats from the song position `from` to step `k`, which becomes the first step of the loop when the song goes back before it. */
double SynthEngine::arpBeatsToStep (double from, int64_t& k) const noexcept
{
    const double step = seqConfig.stepBeats();
    const double time = seqConfig.stepTime (k) * step;
    const bool looped = seqLoopEnd > seqLoopStart && from < seqLoopEnd;
    if (! looped || time < seqLoopEnd - kSongEpsilon)
        return time - from;
    k = seqConfig.firstStep (seqLoopStart / step);
    const double inLoop = seqConfig.stepTime (k) * step;
    return inLoop < seqLoopEnd - kSongEpsilon ? seqLoopEnd - from + inLoop - seqLoopStart : kNoStepBeats;
}

/** The step grid of START SONG: the steps sit on the bars of the song while the transport runs. Called at every block (the host moves the position) and when the first key is pressed. Without a running
    transport the steps count from the key. The host reports the position of the start of a block with a little jitter, moves it back a little when the tempo changes, and says only after the block
    with the end of the loop that the song went back. So the step that waits keeps its place and the position corrects its time; only a position a beat or more away is a jump, which finds its step anew.
    START GRID sits on the same grid, and on the beat clock of updateArp while the host stands still. `skip`: the next step lies at least this part of a step ahead. */
void SynthEngine::arpSyncToSong (double skip) noexcept
{
    if (arpFirst || arpToRetrig)
        return;
    if (! arpRunning || ! seqConfig.songGrid() || (! globals.playing && seqConfig.start == seq::kStartSong))
    {
        arpOnSong = false;
        return;
    }
    arpFromKey = false;
    const double arpTime = arpSwing().nominal (seqSampleClock);
    const double samplesPerBeat = 60.0 / std::max (20.0, globals.bpm) * std::max (8000.0, globals.sampleRate);
    double now = seqBlockBeats + (arpTime - seqBlockClock) / samplesPerBeat;
    if (seqLoopEnd > seqLoopStart && seqBlockBeats < seqLoopEnd && now >= seqLoopEnd)
        now -= seqLoopEnd - seqLoopStart;
    if (arpOnSong)
    {
        int64_t k = arpStepIdx;
        double beats = arpBeatsToStep (now, k);
        const double planned = (arpNextStepSample - arpTime) / samplesPerBeat;
        if (seqLoopEnd > seqLoopStart)   // the step may lie on the other side of the loop's end
            beats += std::clamp (std::round ((planned - beats) / (seqLoopEnd - seqLoopStart)), -1.0, 1.0) * (seqLoopEnd - seqLoopStart);
        if (std::abs (beats - planned) < 1.0)
        {
            for (int guard = 0; beats < 0.0 && guard < 256; ++guard)   // of the steps the position passed the last one plays now
            {
                int64_t next = k + 1;
                const double wait = arpBeatsToStep (seqConfig.stepTime (k) * seqConfig.stepBeats(), next);
                if (beats + wait > 0.0)
                    break;
                k = next;
                beats += wait;
            }
            arpStepIdx = k;
            arpNextStepSample = arpTime + std::max (0.0, beats) * samplesPerBeat;
            return;
        }
    }
    // a rounded position counts as on the grid at the start; after a jump back the step under the position may have played as the end of the loop
    const double at = now / seqConfig.stepBeats();
    arpStepIdx = seqConfig.firstStep (skip > 0.0 ? at + skip : arpOnSong && now < arpSongBeats ? at : at - 1.0e-3);
    const double beats = arpBeatsToStep (now, arpStepIdx);
    arpNextStepSample = arpTime + std::max (0.0, beats) * samplesPerBeat;
    arpOnSong = true;
}

/** Plays the step that is due and places the next one. */
void SynthEngine::arpPlayStep() noexcept
{
    const double arpTime = arpSwing().nominal (seqSampleClock);
    const int64_t k = arpStepIdx;
    arpTriggerStep();
    if (arpFirst)
    {
        arpFirst = arpOnSong = false;
        arpSyncToSong (0.01);   // a key that is a hair early for a grid line has played the step of that line
        return;
    }
    if (arpToRetrig)
    {
        const double samplesPerBeat = 60.0 / std::max (20.0, globals.bpm) * std::max (8000.0, globals.sampleRate);
        const double beats = seqBlockBeats + (arpTime - seqBlockClock) / samplesPerBeat;
        const int64_t cycle = static_cast<int64_t> (std::floor (beats / seqConfig.beatRetrig + 1.0e-6)) + 1;
        const double retrigger = arpTime + (static_cast<double> (cycle) * seqConfig.beatRetrig - beats) * samplesPerBeat;
        arpAdvanceFromKey (seqConfig.stepTime (k + 1) - seqConfig.stepTime (k));
        if (arpNextStepSample > retrigger - 1.0)
        {
            arpToRetrig = arpFromKey = false;
            arpOnSong = true;
            arpStepIdx = cycle * seq::Config::stepsOfCycle (seqConfig.cycleSteps());
            arpNextStepSample = retrigger;
        }
        return;
    }
    if (! arpOnSong)
    {
        arpAdvanceFromKey (seqConfig.stepTime (k + 1) - seqConfig.stepTime (k));
        return;
    }
    arpNextStepSample += arpBeatsToStep (seqConfig.stepTime (k) * seqConfig.stepBeats(), arpStepIdx) / seqConfig.stepBeats() * arpStepSamples();
}

/** The settings of this block: what a switched parameter changes in the running arpeggiator. */
void SynthEngine::updateArp (bool changed) noexcept
{
    arpSongBeats = seqBlockBeats;
    // the beat clock takes the position of the song while it plays and runs on from there while the host stands still
    seqBlockBeats = globals.playing ? globals.songBeats : seqBlockBeats + (seqSampleClock - seqBlockClock) * std::max (20.0, globals.bpm) / (60.0 * std::max (8000.0, globals.sampleRate));
    seqBlockClock = seqSampleClock;
    seqLoopStart = globals.playing ? tpLoopStart.load (std::memory_order_relaxed) : 0.0;
    seqLoopEnd = globals.playing ? tpLoopEnd.load (std::memory_order_relaxed) : 0.0;
    if (changed)
        arpApplySettings();
    arpSyncToSong();
}

/** After the modulation of the global parameters: the settings of the arpeggiator follow the routes that end on them. */
void SynthEngine::arpModulate() noexcept
{
    const int* params = seq::modulatedParams();
    bool moved = false;
    for (int i = 0; i < seq::kNumModulated; ++i)
    {
        const float d = gdelta[static_cast<size_t> (params[i])];
        moved |= d != seqModulation[i];
        seqModulation[i] = d;
    }
    if (moved)
        arpApplySettings();
}

/** Reads the settings from the parameters and their modulation, and brings the running arpeggiator in line with them. */
void SynthEngine::arpApplySettings() noexcept
{
    const seq::Config before = seqConfig;
    seqConfig = seq::configOf (base.data(), seqModulation);
    if (! seqConfig.on || ! seqConfig.hold)   // the keys that only HOLD keeps
    {
        const int kept = static_cast<int> (std::remove_if (arpHeld, arpHeld + numArpHeld, [] (const seq::Held& h) { return ! h.down; }) - arpHeld);
        if (kept != numArpHeld)
        {
            numArpHeld = kept;
            arpPublishHeld();
        }
    }
    if (! seqConfig.on || numArpHeld == 0)
    {
        if (arpRunning)
        {
            arpStopRunning();
            arpStopAll();
        }
    }
    else if (! arpRunning)
        arpStart();
    else
    {
        if (before.sync != seqConfig.sync || before.stepBeats() != seqConfig.stepBeats() || before.cycleSteps() != seqConfig.cycleSteps())
        {
            arpOnSong = arpToRetrig = false;   // the steps of the new rate have other numbers
            arpFromKey = true;                 // off the song the next one begins a pair
            arpAnchorSample = arpNextStepSample;
            arpAnchorBeats = 0.0;
        }
        const bool reordered = before.mode != seqConfig.mode || before.engine != seqConfig.engine;
        if (reordered || before.fold != seqConfig.fold || before.foldKey != seqConfig.foldKey)
            arpBuildOrder (reordered);
    }
}

/** Sounds a note now, or after `delaySamples`. The velocity ramp moves the velocity from the played one to its target. */
void SynthEngine::arpEmit (int key, int channel, float velocity, double delaySamples, double durSamples) noexcept
{
    const double arpTime = arpSwing().nominal (seqSampleClock);
    if (seqConfig.velRamp)
    {
        const double seconds = (arpTime - arpStartSample) / std::max (8000.0, globals.sampleRate);
        velocity = lerp (velocity, seqConfig.velTarget / 127.0f, seqConfig.velSeconds > 0.0f ? clamp01 (static_cast<float> (seconds / seqConfig.velSeconds)) : 1.0f);
    }
    if (velocity <= 0.0f)
        return;
    key = std::clamp (key, 0, 127);
    if (delaySamples < 1.0)
    {
        arpSound (key, channel, velocity, durSamples);
        return;
    }
    for (auto& slot : arpPending.slots)
        if (! slot.active)
        {
            arpPending.activate (slot, { key, channel, key, velocity, arpTime + delaySamples, durSamples, true, true });
            return;
        }
}

void SynthEngine::arpSound (int key, int channel, float velocity, double durSamples) noexcept
{
    const double arpTime = arpSwing().nominal (seqSampleClock);
    for (auto& slot : arpActiveNotes.slots)
        if (! slot.active)
        {
            Event on;
            on.type = Event::NoteOn;
            on.channel = static_cast<int16_t> (channel);
            on.key = static_cast<int16_t> (key);
            on.value = std::clamp (std::round (velocity * 127.0f), 1.0f, 127.0f) / 127.0f;   // a MIDI velocity, as from a keyboard: the zone of a multisample is chosen by it
            on.noteId = extNextNoteId++;
            noteOn (on);
            arpActiveNotes.activate (slot, { key, channel, key, on.noteId, arpTime + durSamples, true, true });
            return;
        }
}

void SynthEngine::arpTriggerStep() noexcept
{
    const double arpTime = arpSwing().nominal (seqSampleClock);
    const int64_t onGrid = arpStepIdx++;
    const double restartedAgo = seqConfig.restartedAgo (onGrid);
    if (restartedAgo >= 0.0)
    {
        arpCount = 0;
        if (seqConfig.stepped())
            arpStopAll();   // the pattern that starts again cuts what still sounds (m-1282)
    }
    const int64_t sinceKey = arpCount++;
    const int64_t count = seqConfig.countsFromKey() || (seqConfig.beatRetrig > 0.0 && ! seqConfig.stepped()) ? sinceKey : onGrid;
    if (numArpHeld <= 0 || arpChordLen <= 0)
        return;
    const double stepSamples = arpStepSamples(), gateSamples = stepSamples * static_cast<double> (seqConfig.gate) * 0.01;
    const double shortest = 0.001 * std::max (8000.0, globals.sampleRate);
    const int shown = static_cast<int> (count & 0x7FFFFFFF);
    if (seqConfig.velRetrig && restartedAgo >= 0.0)
        arpStartSample = arpTime - restartedAgo * 60.0 / std::max (20.0, globals.bpm) * std::max (8000.0, globals.sampleRate);
    if (seqConfig.stepped())
    {
        const int step = seqConfig.motion == seq::kRandom && seqConfig.engine == seq::kSeq
            ? static_cast<int> (nextSeqRng() % static_cast<uint32_t> (seqConfig.steps))
            : seq::patternStep (seqConfig.engine == seq::kSeq ? seqConfig.motion : static_cast<int> (seq::kForward), seqConfig.inCycle (count), seqConfig.steps);
        arpPublishStep (step, shown);
        if (globals.lfoContent == nullptr)
            return;
        const auto& steps = seqConfig.engine == seq::kSeq ? globals.lfoContent->seqSteps : globals.lfoContent->arpSteps;
        // The notes with a strum wait here: the ones that begin together and do play follow each other in the order of their keys, equal keys in the order of their rows in the pattern.
        struct Strummed { int key, channel, row; float velocity, offset; double each, dur; bool down; };
        std::array<Strummed, kMaxStrummed> strummed;
        int numStrummed = 0;
        double strumDraw = -2.0;   // one draw for all notes of the step
        for (int i = steps.first[step]; i < steps.first[step + 1]; ++i)
        {
            const ContentStepNote& n = steps.notes[static_cast<size_t> (i)];
            if (nextSeqRandom() >= n.chance * seqConfig.chance * 0.01f)
                continue;
            const double dur = std::max (shortest, gateSamples * static_cast<double> (n.length)), delay = stepSamples * static_cast<double> (n.offset);
            const bool strums = n.strum != 0.0f && seqConfig.engine != seq::kSeq;
            if (strums && strumDraw < -1.0)
                strumDraw = 2.0 * static_cast<double> (nextSeqRandom()) - 1.0;
            const auto play = [&] (int key, const seq::Held& held)
            {
                const float velocity = clamp01 (2.0f * n.velocity * held.velocity + n.random * (2.0f * nextSeqRandom() - 1.0f));
                if (strums && numStrummed < kMaxStrummed)
                    strummed[static_cast<size_t> (numStrummed++)] = { key, held.channel, n.note, velocity, n.offset,
                        std::max (0.0, std::abs (static_cast<double> (n.strum)) * stepSamples * (1.0 + static_cast<double> (n.strumRandom) * strumDraw)), dur, n.strum < 0.0f };
                else
                    arpEmit (key, held.channel, velocity, delay, dur);
            };
            if (seqConfig.engine == seq::kSeq)
                for (int h = 0; h < numArpHeld; ++h)
                    play (arpHeld[h].key + seqConfig.transpose + n.note, arpHeld[h]);
            else if (n.note == kStepAllKeys)
                for (int h = 0; h < arpChordLen; ++h)
                    play (arpChord[h].key + seqConfig.transpose, arpChord[h]);
            else if (n.note >= kStepFixedKey)
                play (n.note - kStepFixedKey + seqConfig.transpose, arpChord[0]);
            else
            {
                const int index = seq::chordIndex (n.note), keys = seqConfig.chordSteps ? arpChordLen : 1;
                for (int up = 0; up < keys; ++up)
                    play (seq::chordKey (seqConfig, arpChord, arpChordLen, index, up), arpChord[seq::chordPlace (arpChordLen, index, up)]);
            }
        }
        const Swing swing = arpSwing();
        for (int i = 0; i < numStrummed; ++i)
        {
            const Strummed& n = strummed[static_cast<size_t> (i)];
            int before = 0;
            for (int j = 0; j < numStrummed; ++j)
            {
                const Strummed& o = strummed[static_cast<size_t> (j)];
                if (o.offset == n.offset && (o.key != n.key ? (o.key < n.key) != n.down : o.row != n.row ? (o.row < n.row) != n.down : j < i))
                    ++before;
            }
            // the swing moves the beginning of the strum, not the time from key to key
            const double starts = swing.sounding (arpTime + stepSamples * static_cast<double> (n.offset));
            arpEmit (n.key, n.channel, n.velocity, swing.nominal (starts + n.each * before) - arpTime, n.dur);
        }
        return;
    }

    const int notes = arpChordLen;
    int idx = 0;
    if (seqConfig.mode == static_cast<int> (ContentArpMode::randNoDup))
    {
        if (notes > 1)
            idx = arpLastIdx < 0 || arpLastIdx >= notes ? static_cast<int> (nextSeqRng() % static_cast<uint32_t> (notes))
                                                        : (arpLastIdx + 1 + static_cast<int> (nextSeqRng() % static_cast<uint32_t> (notes - 1))) % notes;
        arpLastIdx = idx;
    }
    else if (seqConfig.mode == static_cast<int> (ContentArpMode::randOnce) || seqConfig.mode == static_cast<int> (ContentArpMode::randDrift))
    {
        if (seqConfig.mode == static_cast<int> (ContentArpMode::randDrift) && notes > 1 && count > 0 && count % notes == 0)
        {
            const int s = static_cast<int> (nextSeqRng() % static_cast<uint32_t> (notes - 1));
            std::swap (arpPerm[s], arpPerm[s + 1]);
        }
        idx = arpPerm[count % notes];
    }
    else
        idx = seq::orderAt (seqConfig.mode, count, notes);
    arpPublishStep (idx, shown);
    if (nextSeqRandom() * 100.0f < seqConfig.chance)
        arpEmit (arpChord[idx].key + seq::shiftAt (seqConfig, count, notes) + seqConfig.transpose, arpChord[idx].channel, arpChord[idx].velocity, 0.0, std::max (shortest, gateSamples));
}

void SynthEngine::arpKeyOn (const Event& e) noexcept
{
    const double arpTime = arpSwing().nominal (seqSampleClock);
    if (! seqConfig.inZone (e.key))
    {
        noteOn (e);
        return;
    }
    const bool anyDown = std::any_of (arpHeld, arpHeld + numArpHeld, [] (const seq::Held& h) { return h.down; });
    if (! anyDown)
        numArpHeld = 0;   // the first key of a new chord replaces the one that HOLD kept
    numArpHeld = static_cast<int> (std::remove_if (arpHeld, arpHeld + numArpHeld, [&] (const seq::Held& h) { return h.key == e.key && h.channel == e.channel; }) - arpHeld);
    if (numArpHeld < seq::kMaxHeld)
        arpHeld[numArpHeld++] = { e.key, e.channel, e.value, true };
    arpPublishHeld();
    if (! anyDown || ! arpRunning)
        arpStart();
    else if (seqConfig.retrig && arpTime > arpStartSample)   // the keys of a chord start it once
    {
        if (seqConfig.start == seq::kStartKey)
        {
            arpStart();
            return;
        }
        arpCount = 0;   // the order begins again, the steps stay on the grid
        arpLastIdx = -1;
        arpStartSample = arpTime;
        arpBuildOrder (true);
    }
    else
        arpBuildOrder (arpCount == 0);
}

void SynthEngine::arpKeyOff (const Event& e) noexcept
{
    seq::Held* const end = arpHeld + numArpHeld;
    seq::Held* const found = std::find_if (arpHeld, end, [&] (const seq::Held& h) { return h.key == e.key && h.channel == e.channel && h.down; });
    if (found == end)
    {
        noteOff (e);
        return;
    }
    if (seqConfig.on && seqConfig.hold)
    {
        found->down = false;
        return;
    }
    std::copy (found + 1, end, found);
    --numArpHeld;
    arpPublishHeld();
    if (numArpHeld == 0)
    {
        arpStopRunning();
        if (! seqConfig.on || ! seqConfig.stepped())
            arpStopAll();   // the notes of a pattern play to their end (m-1282)
    }
    else if (seqConfig.on)
        arpBuildOrder (false);
}

void SynthEngine::extClipStopAll (int filterKey, int filterChannel, double at) noexcept
{
    const double songTime = songSwing (base.data(), globals, seqBlockClock, seqBlockBeats).nominal (seqSampleClock);
    const bool later = at > songTime + 1e-6;   // released on the launch grid
    const bool offsetOwner = extOffsetRunning && (filterKey < 0 || (extOffsetOwner.key == filterKey && extOffsetOwner.channel == filterChannel));
    if (offsetOwner) extOffsetRunning = false;
    for (auto& an : extActiveNotes.slots)
    {
        if (! an.active) continue;
        if (filterKey >= 0 && (an.sourceKey != filterKey || an.channel != filterChannel)) continue;
        if (! an.gated && filterKey >= 0) continue; // OneShot plays out note durations on key release
        if (later)
        {
            an.offSample = std::min (an.offSample, at);
            continue;
        }
        Event off;
        off.type = Event::NoteOff;
        off.channel = static_cast<int16_t> (an.channel);
        off.key = static_cast<int16_t> (an.key);
        off.noteId = an.noteId;
        noteOff (off, true);
        an.active = false;
    }
    for (auto& pn : extPending.slots)
        if (pn.active && (filterKey < 0 || ((pn.gated || offsetOwner) && pn.sourceKey == filterKey && pn.channel == filterChannel)))
        {
            if (later && pn.onSample < at - 1e-6)
                pn.durSamples = std::min (pn.durSamples, at - pn.onSample);
            else
                pn.active = false;
        }
}

/** One window (one loop length) of the Offset span mode clip, starting at `windowStartSample`: every clip note at its beat minus the start offset, wrapped into the loop. */
void SynthEngine::extOffsetSchedule (double windowStartSample) noexcept
{
    const synth::CompiledClip& cl = globals.lfoContent->clip;
    const double sr = std::max (8000.0, globals.sampleRate);
    const double secPerBeat = 60.0 / std::max (20.0, globals.bpm);
    const double loop = std::max (0.25, cl.regionEndBeats);
    for (const auto& cn : cl.notes)
    {
        if (static_cast<double> (cn.beat) >= loop - 1.0e-6) continue; // a note at or beyond the region end is outside the loop
        double t = std::fmod (static_cast<double> (cn.beat) - extOffsetBeats, loop);
        if (t < 0.0) t += loop;
        const double onSample = windowStartSample + t * secPerBeat * sr;
        const double dur = std::max (16.0, static_cast<double> (cn.length) * secPerBeat * sr);
        for (auto& pn : extPending.slots)
        {
            if (! pn.active)
            {
                extPending.activate (pn, { std::clamp (cn.note, 0, 127), extOffsetOwner.channel, extOffsetOwner.key, cn.velocity, onSample, dur, false, true });
                break;
            }
        }
    }
    extOffsetNextWindow = windowStartSample + loop * secPerBeat * sr;
}

void SynthEngine::extStartNote (int note, int channel, int sourceKey, float velocity, double offSample, bool gated, bool stepped) noexcept
{
    for (auto& slot : extActiveNotes.slots)
    {
        if (slot.active)
            continue;
        Event on;
        on.type = Event::NoteOn;
        on.channel = static_cast<int16_t> (channel);
        on.key = static_cast<int16_t> (note);
        on.value = std::clamp (velocity, 1.0f / 127.0f, 1.0f);
        on.noteId = extNextNoteId++;
        noteOn (on);
        extActiveNotes.activate (slot, { note, channel, sourceKey, on.noteId, offSample, gated, true, stepped });
        return;
    }
}

/** One pass of the Static mode clip of a held key from `passStartSample`: the notes that begin before the region end, each at its beat and at its full length (also past the end).
    The clip repeats after the region length for as long as the key is held. */
void SynthEngine::extStaticSchedule (int heldIndex, double passStartSample) noexcept
{
    SeqHeldKey& held = extHeld[heldIndex];
    const synth::CompiledClip& cl = globals.lfoContent->clip;
    const double songTime = songSwing (base.data(), globals, seqBlockClock, seqBlockBeats).nominal (seqSampleClock);
    const double samplesPerBeat = std::max (8000.0, globals.sampleRate) * 60.0 / std::max (20.0, globals.bpm);
    const double loop = std::max (0.25, cl.regionEndBeats);
    const int shift = (held.key - cl.root) + cl.transpose;
    held.nextPass = passStartSample + loop * samplesPerBeat;
    for (const auto& cn : cl.notes)
    {
        if (static_cast<double> (cn.beat) >= loop - 1.0e-6) continue;
        const int key = std::clamp (cn.note + shift, 0, 127);
        const double onSample = passStartSample + static_cast<double> (cn.beat) * samplesPerBeat;
        const double dur = std::max (16.0, static_cast<double> (cn.length) * samplesPerBeat);
        if (onSample - songTime <= 1.0)
        {
            extStartNote (key, held.channel, held.key, cn.velocity, songTime + dur, cl.noteGate);
            continue;
        }
        for (auto& pn : extPending.slots)
        {
            if (! pn.active)
            {
                extPending.activate (pn, { key, held.channel, held.key, cn.velocity, onSample, dur, cl.noteGate, true });
                break;
            }
        }
    }
}

void SynthEngine::extClipTriggerForKey (const Event& e) noexcept
{
    const double songTime = songSwing (base.data(), globals, seqBlockClock, seqBlockBeats).nominal (seqSampleClock);
    if (! extClipActive()) return;
    const synth::CompiledClip& cl = globals.lfoContent->clip;
    if (cl.notes.empty()) return;
    const double sr = std::max (8000.0, globals.sampleRate);
    const double bpm = std::max (20.0, globals.bpm);
    const double secPerBeat = 60.0 / bpm;
    const int shift = (e.key - cl.root) + cl.transpose;
    const double launch = clipGridNextSample(); // the source launches a clip on the next point of its launch grid
    const bool poly = (cl.spanMode == static_cast<int> (ContentClipSpan::poly));
    const bool isOffset = (cl.spanMode == static_cast<int> (ContentClipSpan::offset));
    const bool stepped = (cl.playbackMode == static_cast<int> (ContentClipPlayback::pendulum)
                       || cl.playbackMode == static_cast<int> (ContentClipPlayback::random)
                       || cl.playbackMode == static_cast<int> (ContentClipPlayback::loop));
    if (! poly)
        for (int i = 0; i < numExtHeld; ++i)
            extHeld[i].nextPass = 0.0;
    if (! poly && ! isOffset && cl.noteGate)
        extClipStopAll (-1, -1, launch);

    if (stepped)
    {
        extStepOwner = e;
        extStepIdx = 0;
        extPendDir = 1;
        extLastIdx = -1;
        extStepRunning = true;
        const double stepSamples = std::max (16.0, cl.beatSync ? (cl.stepBeats * secPerBeat * sr) : (sr / std::max (0.1, cl.freeHz)));
        const ContentClipNote& cn = cl.notes[0];
        extStartNote (std::clamp (cn.note + shift, 0, 127), e.channel, e.key, cn.velocity, songTime + std::max (16.0, stepSamples * 0.9), cl.noteGate, true);
        extNextStepSample = songTime + stepSamples;
        return;
    }

    if (isOffset)
    {
        // The clip loops (region end) from the start offset of the key: a quarter beat per key above the offset root, wrapped into the loop; the clip notes sound at their own pitch
        extOffsetOwner = e;
        extOffsetBeats = static_cast<double> (e.key - 36) * 0.25;
        extOffsetRunning = true;
        extOffsetSchedule (launch);
        return;
    }

    if (cl.playbackMode == static_cast<int> (ContentClipPlayback::staticMode))
    {
        for (int i = 0; i < numExtHeld; ++i)
            if (extHeld[i].key == e.key && extHeld[i].channel == e.channel)
                extStaticSchedule (i, launch);
        return;
    }

    // OneShot (Mono or Poly): every note once, at its beat
    for (const auto& cn : cl.notes)
    {
        const double onOff = (launch - songTime) + static_cast<double> (cn.beat) * secPerBeat * sr;
        const double dur = std::max (16.0, static_cast<double> (cn.length) * secPerBeat * sr);
        if (onOff <= 1.0)
        {
            extStartNote (std::clamp (cn.note + shift, 0, 127), e.channel, e.key, cn.velocity, songTime + dur, cl.noteGate);
        }
        else
        {
            for (auto& pn : extPending.slots)
            {
                if (! pn.active)
                {
                    extPending.activate (pn, { std::clamp (cn.note + shift, 0, 127), e.channel, e.key, cn.velocity, songTime + onOff, dur, cl.noteGate, true });
                    break;
                }
            }
        }
    }
}

void SynthEngine::extClipKeyOn (const Event& e) noexcept
{
    int out = 0;
    for (int i = 0; i < numExtHeld; ++i)
        if (! (extHeld[i].key == e.key && extHeld[i].channel == e.channel))
            extHeld[out++] = extHeld[i];
    numExtHeld = out;
    if (numExtHeld < 64)
        extHeld[numExtHeld++] = { e.key, e.channel, e.value, ++extOrderCounter };
    extClipTriggerForKey (e);
}

void SynthEngine::extClipKeyOff (const Event& e) noexcept
{
    int found = -1;
    for (int i = 0; i < numExtHeld; ++i)
        if (extHeld[i].key == e.key && extHeld[i].channel == e.channel)
            found = i;
    if (found < 0)
    {
        if (! extClipActive() && numExtHeld == 0)
            extClipStopAll();
        return;
    }
    const double release = clipGridNextSample();
    const bool top = found == numExtHeld - 1;
    // a pass that begins before the release on the launch grid still plays up to it
    if (extHeld[found].nextPass > 0.0 && extHeld[found].nextPass < release - 1.0e-6 && extClipActive() && globals.lfoContent->clip.noteGate
        && globals.lfoContent->clip.playbackMode == static_cast<int> (ContentClipPlayback::staticMode))
        extStaticSchedule (found, extHeld[found].nextPass);
    for (int i = found; i + 1 < numExtHeld; ++i)
        extHeld[i] = extHeld[i + 1];
    --numExtHeld;
    const synth::CompiledClip* cl = globals.lfoContent != nullptr ? &globals.lfoContent->clip : nullptr;
    const bool poly = cl != nullptr && cl->spanMode == static_cast<int> (ContentClipSpan::poly);
    if (poly)
    {
        extClipStopAll (e.key, e.channel, release);
        return;
    }
    if (! top) return;
    extStepRunning = false;
    extClipStopAll (e.key, e.channel, release);
    if (numExtHeld > 0 && extClipActive())
    {
        Event back;
        back.type = Event::NoteOn;
        back.key = static_cast<int16_t> (extHeld[numExtHeld - 1].key);
        back.channel = static_cast<int16_t> (extHeld[numExtHeld - 1].channel);
        back.value = extHeld[numExtHeld - 1].velocity;
        extClipTriggerForKey (back);
    }
}

int SynthEngine::nextSequencerFrames (int pos, int maxFrames) const noexcept
{
    const Swing song = songSwing (base.data(), globals, seqBlockClock, seqBlockBeats);
    const Swing arp = arpSwing();
    const double songNow = song.nominal (seqSampleClock), arpNow = arp.nominal (seqSampleClock);
    double minSample = 1e30, minArp = 1e30;   // nominal times
    if (arpRunning && numArpHeld > 0 && arpNextStepSample > arpNow)
        minArp = std::min (minArp, arpNextStepSample);
    for (int i = 0; i < arpActiveNotes.limit; ++i)
    {
        const auto& an = arpActiveNotes.slots[i];
        if (an.active && an.gated && an.offSample > arpNow)
            minArp = std::min (minArp, an.offSample);
    }
    for (int i = 0; i < arpPending.limit; ++i)
        if (arpPending.slots[i].active)
            minArp = std::min (minArp, std::max (arpPending.slots[i].onSample, arpNow + 1.0));
    if (extStepRunning && numExtHeld > 0 && extNextStepSample > songNow)
        minSample = std::min (minSample, extNextStepSample);
    for (int i = 0; i < extActiveNotes.limit; ++i)
    {
        const auto& an = extActiveNotes.slots[i];
        if (an.active && an.offSample > songNow)
            minSample = std::min (minSample, an.offSample);
    }
    for (int i = 0; i < extPending.limit; ++i)
    {
        const auto& pn = extPending.slots[i];
        if (pn.active && pn.onSample > songNow)
            minSample = std::min (minSample, pn.onSample);
    }
    if (extOffsetRunning && extOffsetNextWindow > songNow)
        minSample = std::min (minSample, extOffsetNextWindow);
    for (int i = 0; i < numExtHeld; ++i)
        if (extHeld[i].nextPass > songNow)
            minSample = std::min (minSample, extHeld[i].nextPass);
    double next = 1e30;
    if (minSample < 1e29)
        next = song.sounding (minSample);
    if (minArp < 1e29)
        next = std::min (next, arp.sounding (minArp));
    const double frames = std::ceil (next - seqSampleClock - 1.0e-6);   // the tolerance of playSequencers: a rounded position is not a sample late
    return frames >= static_cast<double> (maxFrames - pos) ? maxFrames : pos + std::max (1, static_cast<int> (frames));
}

/** Starts and ends every note that is due at seqSampleClock, on the clocks of the swing. */
void SynthEngine::playSequencers() noexcept
{
    const double songTime = songSwing (base.data(), globals, seqBlockClock, seqBlockBeats).nominal (seqSampleClock);
    const double arpTime = arpSwing().nominal (seqSampleClock);
    arpActiveNotes.trim();
    for (int i = 0; i < arpActiveNotes.limit; ++i)
    {
        auto& an = arpActiveNotes.slots[i];
        if (an.active && an.gated && an.offSample <= arpTime + 1e-6)
        {
            Event off;
            off.type = Event::NoteOff;
            off.channel = static_cast<int16_t> (an.channel);
            off.key = static_cast<int16_t> (an.key);
            off.noteId = an.noteId;
            noteOff (off, true);
            an.active = false;
        }
    }
    arpPending.trim();
    for (int i = 0; i < arpPending.limit; ++i)
    {
        auto& pn = arpPending.slots[i];
        if (! pn.active || pn.onSample > arpTime + 1e-6)
            continue;
        pn.active = false;
        arpSound (pn.note, pn.channel, pn.velocity, pn.durSamples);
    }
    for (int guard = 0; arpRunning && arpNextStepSample <= arpTime + 1e-6 && guard < 16; ++guard)
        arpPlayStep();
    extActiveNotes.trim();
    for (int i = 0; i < extActiveNotes.limit; ++i)
    {
        auto& an = extActiveNotes.slots[i];
        if (an.active && an.offSample <= songTime + 1e-6)   // every note lasts its length; a gated one also ends with its key
        {
            Event off;
            off.type = Event::NoteOff;
            off.channel = static_cast<int16_t> (an.channel);
            off.key = static_cast<int16_t> (an.key);
            off.noteId = an.noteId;
            noteOff (off, true);
            an.active = false;
        }
    }
    if (extOffsetRunning && numExtHeld > 0 && extClipActive() && extOffsetNextWindow <= songTime + 1e-6)
        extOffsetSchedule (extOffsetNextWindow);
    if (numExtHeld > 0 && extClipActive() && globals.lfoContent->clip.playbackMode == static_cast<int> (ContentClipPlayback::staticMode)
        && globals.lfoContent->clip.spanMode != static_cast<int> (ContentClipSpan::offset))
        for (int i = 0; i < numExtHeld; ++i)
            if (extHeld[i].nextPass > 0.0 && extHeld[i].nextPass <= songTime + 1e-6)
                extStaticSchedule (i, extHeld[i].nextPass);
    extPending.trim();
    for (int i = 0; i < extPending.limit; ++i)
    {
        auto& pn = extPending.slots[i];
        if (pn.active && pn.onSample <= songTime + 1e-6)
        {
            pn.active = false;
            for (auto& slot : extActiveNotes.slots)
            {
                if (! slot.active)
                {
                    Event on;
                    on.type = Event::NoteOn;
                    on.channel = static_cast<int16_t> (pn.channel);
                    on.key = static_cast<int16_t> (pn.note);
                    on.value = std::clamp (pn.velocity, 1.0f / 127.0f, 1.0f);
                    on.noteId = extNextNoteId++;
                    noteOn (on);
                    extActiveNotes.activate (slot, { pn.note, pn.channel, pn.sourceKey, on.noteId, songTime + pn.durSamples, pn.gated, true });
                    break;
                }
            }
        }
    }
    if (extStepRunning && numExtHeld > 0 && extClipActive())
    {
        const synth::CompiledClip& cl = globals.lfoContent->clip;
        if (! cl.notes.empty())
        {
            const double sr = std::max (8000.0, globals.sampleRate);
            const double bpm = std::max (20.0, globals.bpm);
            const double stepSamples = std::max (16.0, cl.beatSync ? (cl.stepBeats * (60.0 / bpm) * sr) : (sr / std::max (0.1, cl.freeHz)));
            const int N = static_cast<int> (cl.notes.size());
            int guard = 0;
            while (extStepRunning && numExtHeld > 0 && extNextStepSample <= songTime + 1e-6 && guard++ < 16)
            {
                if (cl.playbackMode == static_cast<int> (ContentClipPlayback::pendulum) && N > 1)
                {
                    if (extStepIdx == N - 1 && extPendDir > 0) extPendDir = -1;
                    else if (extStepIdx == 0 && extPendDir < 0) extPendDir = 1;
                    else extStepIdx += extPendDir;
                }
                else if (cl.playbackMode == static_cast<int> (ContentClipPlayback::random))
                {
                    extStepIdx = N <= 1 ? 0 : static_cast<int> (nextSeqRng() % static_cast<uint32_t> (N));
                }
                else
                {
                    extStepIdx = (extStepIdx + 1) % N;
                }
                const ContentClipNote& cn = cl.notes[static_cast<size_t> (extStepIdx)];
                const int key = std::clamp (cn.note + (extStepOwner.key - cl.root) + cl.transpose, 0, 127);
                for (auto& slot : extActiveNotes.slots)
                {
                    if (! slot.active)
                    {
                        Event on;
                        on.type = Event::NoteOn;
                        on.channel = extStepOwner.channel;
                        on.key = static_cast<int16_t> (key);
                        on.value = std::clamp (cn.velocity, 1.0f / 127.0f, 1.0f);
                        on.noteId = extNextNoteId++;
                        noteOn (on);
                        extActiveNotes.activate (slot, { key, extStepOwner.channel, extStepOwner.key, on.noteId, songTime + stepSamples * 0.9, cl.noteGate, true, true });
                        break;
                    }
                }
                extNextStepSample += stepSamples;
            }
        }
    }
}
} // namespace synth
} // namespace synthyboy
