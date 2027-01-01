// SynthyBoy - engine: the effect racks (Main, Bus 1, Bus 2 and the bands of the splitters): the slots of the effect pool and the three splitters.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>
#include <atomic>
#include <mutex>
#include <memory>

#include "../matrix/mod_matrix.h"
#include "fx_module.h"
#include "synthyboy/fx/hyper_dimension.h"
#include "synthyboy/fx/splitter_lh.h"
#include "synthyboy/fx/splitter_lmh.h"
#include "synthyboy/fx/splitter_ms.h"
#include "synthyboy/fx/utility.h"
#include "bode.h"
#include "synthyboy/fx_rack.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/quality.h"
#include "fx_makeup.h"
#include "fx_latency.h"
#include "fx_distortion.h"

namespace synthyboy
{
namespace synth
{
/** What the chain itself reads (built once): positions in paramTable() of the splitters' keys, and the schema row of the FX filter's cutoff. */
struct FxIndex
{
    int on[kNumFxSplitters], rack[kNumFxSplitters], order[kNumFxSplitters], level[kNumFxSplitters]; // L/H, L/M/H, M/S
    int bandBypass[kNumFxRacks - kNumBusRacks]; // by band rack - kNumBusRacks
    int lhFreq, lmhFreqLow, lmhFreqHigh;
    int filterCutoff; // row of fxfilter.cutoff in the schema of the FX filter
};
const FxIndex& fxIndex() noexcept;

/** The slots (kNumFxInstances) of the effect instance pool. The module of a slot is created on the thread that sets the type (never the audio thread) and handed
    over with an atomic pointer; the modules the audio thread retires are collected on the next set. A slot belongs to the chain of its rack, but its state (the module, the
    crossfade) lives here so that a slot that moves from one rack to another keeps its tail. */
class FxPool
{
public:
    static constexpr int kSlots = kNumFxInstances;
    struct Slot
    {
        // message thread -> audio thread
        std::atomic<FxModule*> pending { nullptr };
        // audio thread -> message thread
        std::atomic<FxModule*> retired { nullptr };
        // audio thread only
        FxModule* cur = nullptr;      // the module of the slot's type
        int curType = 0;
        FxModule* running = nullptr;  // cur while the slot runs (on, type matches), else nullptr
        FxModule* from = nullptr;     // crossfade: the outgoing module (nullptr = dry), only meaningful while fading
        // Disabled Soft Saturation and Downsample slots still delay their dry signal. Keep its input history across on/off transitions.
        bool delayedDry = false;
        bool dryStarted = false;
        int dryPos = 0;
        float dryHistory[2][Distortion::kLatency] {};
        void clockDry (const float* l, const float* r, float* outL, float* outR, int n) noexcept
        {
            int first = 0;
            if (!dryStarted)
            {
                if (!l) return; // idle clock, with an empty delay
                // A fresh bypass passes the quiet leading signal without storing it. The threshold
                // is estimated at the pre-master rack level from independent stereo attacks.
                constexpr float startLevel = 1.85e-7f;
                while (first < n && std::max (std::abs (l[first]), std::abs (r[first])) < startLevel)
                {
                    if (outL)
                    {
                        outL[first] = l[first];
                        outR[first] = r[first];
                    }
                    ++first;
                }
                if (first == n) return;
                dryStarted = true;
            }
            // While the effect is on, only the last delay-length of input is needed for a later bypass.
            if (!outL) first = std::max (first, n - Distortion::kLatency);
            for (int i = first; i < n; ++i)
            {
                const float x = l ? l[i] : 0.0f, y = r ? r[i] : 0.0f;
                if (outL)
                {
                    outL[i] = dryHistory[0][dryPos];
                    outR[i] = dryHistory[1][dryPos];
                }
                dryHistory[0][dryPos] = x;
                dryHistory[1][dryPos] = y;
                if (++dryPos == Distortion::kLatency) dryPos = 0;
            }
        }
        FxModule* next = nullptr;     // audio thread: a finished module whose type the parameters of the running sound do not name yet (a preset change is staged); taken when they do
        bool fading = false;
        int fadePos = 0, fadeLen = 0;
        // builder side only (typeChanged, prepare: the message thread or the FX builder thread, never the audio thread), guarded by FxPool::typeMutex
        int typeSeen = 0;             // the type of the last module created
        bool handedOver = false;      // a module of typeSeen was handed to the audio thread (pending set); it stands for "pending != nullptr || cur != nullptr" without reading the audio thread's `cur`
    };
    ~FxPool();
    void prepare (double sampleRate, const int* types);
    /** The slot's type key was set (message thread or any non audio thread): creates the module of the new type (prepare ()d), frees what the audio thread retired. */
    void typeChanged (int slot, int type);
    void collect (int slot) noexcept;
    Slot& slot (int i) noexcept { return slots[static_cast<size_t> (i)]; }
    const Slot& slot (int i) const noexcept { return slots[static_cast<size_t> (i)]; }
    void resetAll() noexcept;
    void retire (Slot& s, FxModule* m) noexcept;
    /** True while a module that the message thread created waits to be taken over by the audio thread. */
    bool anyPending() const noexcept
    {
        for (const Slot& s : slots)
            if (s.pending.load (std::memory_order_relaxed) != nullptr)   // (the take-over itself acquires; a barrier per slot costs more than the rest of a quiet chain)
                return true;
        return false;
    }

private:
    std::array<Slot, kSlots> slots;
    double sr = 48000.0;
    std::atomic<bool> prepared { false };
    std::mutex typeMutex;   // typeChanged / prepare against each other (builder thread vs a re-prepare on the message thread); never taken on the audio thread
};

class FxChain
{
public:
    FxChain();
    ~FxChain();
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** Which rack this chain is: 0 Main, 1 Bus 1, 2 Bus 2 (the slots and splitters whose `rack` key names it, and the band racks of the splitters that sit in it). */
    void setRack (int id) noexcept { rackId = id; }
    void setPool (FxPool* p) noexcept { pool = p; }
    /** Reads the parameters (once per control period). `delta` is the global modulation in control units (may be zero). `inputsSame`: the parameters, the
        modulation and the mask are what the previous call saw; a chain with nothing on that has settled then does nothing (the call would redo the same bookkeeping). */
    void update (const float* base, const float* delta, const FxFrame& frame, uint32_t fxMask, bool inputsSame = false) noexcept;
    /** `t0`: the position of this call in the control period (the output trims and the EQ interpolate across the period). */
    void process (float* l, float* r, int n, int t0 = 0) noexcept;
    /** The silent rack rule (every tier; tier low only before): a rack whose input has been exactly zero and whose output has stayed below -120 dBFS
        for 20 s (longer than the longest gap between echoes) is not run: its output is its zero input, its free running phases keep their pace (idleRack), the rest of its
        state stays as it is. The first block with a non zero input wakes it. `on` = false (measurements, kSavingFxSilentRack): the rack runs on zeros for ever. */
    void setSilentSkip (bool on) noexcept
    {
        if (on != silentSkip)
            quietRun = 0;
        silentSkip = on;
    }
    /** True if the last process () call did not run the rack because of the silent rack rule; false after a call that ran it, for a chain with nothing on, and after
        reset (). Audio thread only (the engine publishes it for the display: LiveValues::fxAsleep). */
    bool asleep() const noexcept { return asleepNow; }
    /** Tests only: what a block skipped by the silent rack rule does to the state of the chain (n <= one control period), without the rule. */
    void idleForTest (int n) noexcept { idleRack (rackId, n, 0); }
    /** The FX budget (fx_budget.h): the pool slots (bit s) that are over budget are bypassed like an effect the mask switches off (the crossfade, the loudness left as a gain).
        Set by the engine before update () whenever FxBudget::evaluate found something new; read only for the UI. */
    void setOverBudget (uint32_t slots) noexcept { overSlots = slots; }
    /** True if the last update () did the work (it did not return early): latency and plan may have changed. A settled update (nothing in the derivation moved) reports true only when the latency of this
        chain's own rack, as the modules report it now, differs from the one of the update before: a module can change its latency with the content or the
        quality without a parameter changing, and the engine redoes the latency plan only for a chain that says so. */
    bool configuredNow() const noexcept { return configured; }
    /** Tests only: added to what rackLatency () says of this chain's own rack, as if a module changed its latency without a parameter changing. */
    void setLatencyOffsetForTest (int samples) noexcept { latencyOffsetForTest = samples; }
    /** Measurements and the bit identity test: false makes a settled update report true every period (the engine then derives the latency plan every period, as it did before the latencies were compared). */
    void setLatencyKey (bool on) noexcept { latencyKeyOn = on; }
    /** The latency of rack `rack` (0 .. 9) in samples of the chain rate: the sum of the effects that are on in it, in series; a splitter adds the slowest of its bands, a bypassed band has none. */
    int rackLatency (int rack) const noexcept;
    /** On a bus chain (rack 1 or 2) the gain of the bypassed effects is not applied inside the chain but by the engine at the bus (SynthEngine, `runBus`), which knows what else reaches the output
        from the same source: true when the bus rack holds a bypassed effect with a gain; `power` is the product of their power gains, `coherent` the product of their coherent amplitudes,
        `amplitude` the product of their gains (what the engine applies when nothing else shares the source). */
    bool busMakeup (float& power, float& coherent, float& amplitude) const noexcept;
    /** The chain of a bus defers its makeup gain to the engine. */
    void setBusDeferred (bool on) noexcept { busDeferred = on; }

private:
    struct Item { bool pool; int index; int key; bool bypass = false; }; // pool: a slot, else a splitter; bypass: the item is the makeup gain of a bypassed effect (fx_makeup.h), not the effect
    static constexpr int kMaxRackItems = kNumFxSplitters + FxPool::kSlots; // every splitter and every slot in one rack
    static constexpr int kBands = kNumFxRacks - kNumBusRacks;
    struct Plan { std::array<Item, kMaxRackItems> item; int count = 0; };
    void buildPlan() noexcept;
    void slotValues (int s, int typeKey, const float* base, const float* delta, float* values) const noexcept;
    void configureSlot (int s, const float* base, const float* delta, const FxFrame& frame, uint32_t fxMask) noexcept;
    void runRack (int rack, float* l, float* r, int n, int t0, int depth) noexcept;
    void runSplitter (int s, float* l, float* r, int n, int t0, int depth) noexcept;
    /** Silences the block and clears the crossover filters and the band delays of splitter s after a NaN or an infinity. */
    void resetSplitter (int s, float* l, float* r, int n) noexcept;
    void runSlot (int s, float* l, float* r, int n, int t0) noexcept;
    /** The gain that stands in for a bypassed effect (Quality::fxMakeup): ramped across the control period from the previous gain to the current one. */
    void runMakeup (float prev, float now, float* l, float* r, int n, int t0, makeup::ProgramMeter& meter) noexcept;
    /** One step of the smoothing of a makeup gain towards its target (immediately when `first` or `noSmoothing`). */
    void stepMakeup (float target, bool& seen, float& prev, float& now, const FxFrame& frame) const noexcept;
    mutable int smoothPeriod = -1;       // the smoothing constant of stepMakeup and what it was made for
    mutable double smoothRate = -1.0;
    mutable float smoothStep = 0.0f;
    uint32_t overSlots = 0;   // the FX budget (setOverBudget)

    double sr = 48000.0;
    bool active = false;
    bool configured = true;
    bool latencyKeyOn = true;
    bool latencyKeyValid = false;
    int latencyOffsetForTest = 0;
    int latencyKey = 0;             // rackLatency (rackId) at the end of the last update that ran
    bool refreshLatencyKey() noexcept;   // stores the latencies of the rack; true when they differ from the stored ones (or none were stored)
    bool silentSkip = true;         // setSilentSkip ()
    bool asleepNow = false;         // asleep ()
    bool busDeferred = false;
    int quietRun = 0, holdSamples = 0;   // samples of silence in and out so far, and how many are needed
    /** The rack clock (FxModule::rackAwakeSamples): for the item at each place of the main rack, how long the units behind it have had signal above kRackRestLevel, from the blocks before. */
    int lastAboveRest (const float* l, const float* r, int n) const noexcept;
    int awakeBehind[kMaxRackItems] = {};
    void idleRack (int rack, int n, int depth) noexcept;
    int idleSettled = 0;            // consecutive updates with the same inputs that ended with nothing on
    /** What the derivation of update () reads besides the parameters. */
    struct DerivedKey
    {
        uint32_t mask = 0, overSlots = 0;
        int period = 0;
        bool makeup = false, noSmoothing = false;
        double rate = 0.0;
        bool operator== (const DerivedKey& o) const noexcept
        {
            return mask == o.mask && overSlots == o.overSlots && period == o.period && makeup == o.makeup && noSmoothing == o.noSmoothing && rate == o.rate;
        }
    };
    DerivedKey derivedKey;
    bool derivedKeyValid = false;
    bool derivedBusy = true;        // the state the derivation keeps moving (a bypassed effect, a pool slot, a splitter) at the end of the last full pass
    int derivedSettled = 0;         // consecutive full passes on the same inputs and the same key with nothing moving: from 2 the derivation is not redone
    int period = kControlPeriod;
    int rackId = 0;
    // the splitters
    bool splitOn[kNumFxSplitters] = {};      // on, allowed by the mask and in this chain
    bool splitPrevOn[kNumFxSplitters] = {};
    bool splitFadeOut[kNumFxSplitters] = {};
    int splitFadePos[kNumFxSplitters] = {}, splitFadeLen[kNumFxSplitters] = {}, splitFadeRack[kNumFxSplitters] = {};
    int splitRack[kNumFxSplitters] = {}, splitOrder[kNumFxSplitters] = {};
    float levelGain[kNumFxSplitters] = {}, levelGainPrev[kNumFxSplitters] = {};
    float levelDbKey[kNumFxSplitters] = {}, levelGainKey[kNumFxSplitters] = {};  // dbToGain of the level key for the dB value it was made for (the exact bits)
    bool levelKeyValid[kNumFxSplitters] = {};
    bool bandBypass[kBands] = {}, prevBandBypass[kBands] = {};   // a bypassed band passes dry, the effects in it are skipped
    // the slots that are on in the preset but bypassed by the quality mask, and the gain that stands in for them
    float slotMakeupPow[FxPool::kSlots] = {}, slotMakeupCoh[FxPool::kSlots] = {};
    bool slotBypassed[FxPool::kSlots] = {}, slotMakeupSeen[FxPool::kSlots] = {};
    float slotMakeupNow[FxPool::kSlots] = {}, slotMakeupPrev[FxPool::kSlots] = {};
    makeup::ProgramMeter slotMeter[FxPool::kSlots]; // the program at the place of each bypassed effect (the input of the gain)
    FxPool* pool = nullptr;
    bool slotOn[FxPool::kSlots] = {};
    int slotRack[FxPool::kSlots] = {}, slotOrder[FxPool::kSlots] = {}, slotType[FxPool::kSlots] = {};
    bool slotMine[FxPool::kSlots] = {};
    std::array<Plan, kNumFxRacks> plan;
    std::array<Plan, kNumFxRacks> pendingPlan;
    bool planValid[kNumFxRacks] = {};
    int reorderState[kNumFxRacks] = {}, reorderPos[kNumFxRacks] = {}, reorderLen[kNumFxRacks] = {};
    fx::SplitterLH splitLh;
    fx::SplitterLMH splitLmh;
    fx::SplitterMS splitMs;
    IntDelay dlLh[2], dlLmh[3], dlMs[2];
    float scratchA[2][kControlPeriod] = {}, scratchB[2][kControlPeriod] = {};
    int maxBlock = 512;
};
} // namespace synth
} // namespace synthyboy
