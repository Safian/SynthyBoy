// SynthyBoy - engine: the wavetable synth engine behind IEngine, original code (docs/ARCHITECTURE.md 3).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <array>
#include <atomic>
#include <thread>
#include <memory>
#include <mutex>
#include <vector>

#include "dsp/master_gain_smoother.h"
#include "dsp/helper_thread.h"
#include "dsp/util.h"
#include "matrix/mod_matrix.h"
#include "osc/content_set.h"
#include "synthyboy/sequencer.h"
#include "synthyboy/content_state.h"
#include "synthyboy/engine.h"
#include "fx/fx_budget.h"
#include "fx/fx_chain.h"
#include "fx/fx_latency.h"
#include "voice/note_tuning.h"
#include "voice/voice.h"

namespace synthyboy
{
namespace synth
{
/** A bit of IEngine::setSavingsOff for the engine that engine.h does not list yet (it moves into Saving there): the racks report a settled period as one that may have changed the latency, so
    that the engine derives the latency plan every period, as it did before the latencies of the racks were compared (the bit identity test of test_latency_plan.cpp). */
constexpr uint32_t kSavingLatencyKey = 1u << 30;

/** The default of SynthEngine::setLowTierUnisonCap: the one place of the number. */
constexpr int kDefaultLowTierUnisonCap = 4;
/** The default of SynthEngine::setLowTierKillFade: a stolen voice (Kill mode) fades out in 3 ms at tier low instead of 50 ms, so it stops costing a full voice after a few control periods. */
constexpr float kDefaultLowTierKillSeconds = 0.003f;
/** The default of SynthEngine::setLowTierMorphSpread: keep the morph spread across the unison voices at tier low (two morph cycles instead of one shared one). */
constexpr bool kDefaultLowTierMorphSpread = true;
/** The ramp that fades the output of the old preset out before a new preset is applied (SynthEngine::beginPreset): 8 ms. A step to silence under about 5 ms is heard as a click, a ramp over more than about 10 ms is heard
    as a delay of the preset change; the test (test_preset_swap.cpp) bounds the largest sample step by the ramp length. */
constexpr float kPresetFadeSeconds = 0.008f;
/** An output peak at or below this (-120 dBFS, 36 dB under one 16 bit step) counts as silent: a preset change then needs no ramp. */
constexpr float kPresetSilentPeak = 1.0e-6f;
/** The notes and controllers that arrive between a preset change and its swap are kept (not lost) and played in the new preset; a ramp of 8 ms and one block hold a few of them, 64 is far above what a player or a
    sequencer sends in that time. A host stop cancels older events. If it fills, an ordinary event is dropped and a release replaces the old stream with an All Sound Off and that release. */
constexpr int kPresetDeferredEvents = 64;

/** The classification of the block snapshot (SynthEngine::snapshotBlock): true for a table position that only the effect racks read, so that a changed value does not make the voices drop what they
    derived. A position that has an effect prefix but is read by a voice is not effect only (paramHasEffectPrefix tells the prefix alone). For the tests. */
bool paramIsEffectOnly (size_t index) noexcept;
bool paramHasEffectPrefix (size_t index) noexcept;

struct SequencerSwing;

class SynthEngine final : public IEngine
{
public:
    SynthEngine();
    ~SynthEngine() override;

    void prepare (double sampleRate, int maxBlockFrames, const Quality& quality) override;
    void setQuality (const Quality& newQuality) noexcept override;
    /** The unison voices per oscillator at tier low (a quality with oversampling 1 and no explicit Quality::economy), on top of the cap of the quality: the voice count is min (patch value, cap), the rest of the unison law
        (detune width, spread, blend, level normalisation) is that of a patch that asks for the cap. 0 = no such cap. Never touches a parameter value, never applies at
        medium / high or to an offline render (that runs on a twin at the high tier). Any thread, lock free; read at the start of every block. */
    void setLowTierUnisonCap (int voices) noexcept { lowUnisonCap.store (std::max (0, voices), std::memory_order_relaxed); }
    /** Pad pressure to Filter 1 cutoff modulation depth (0 = off, 1 = +36 semitones at full pressure). Any thread, lock free. */
    void setPadPressureToCutoff (float amount01) noexcept { padPressureToCutoff.store (std::clamp (amount01, 0.0f, 1.0f), std::memory_order_relaxed); }
    /** Tier low: true keeps the spectral morph spread across the unison voices (two morph cycles, as at medium / high), false shares one cycle between them (about half the
        morph build cost, the morph spread knob then does nothing at tier low). Any thread, lock free. */
    void setLowTierMorphSpread (bool keep) noexcept { lowKeepMorphSpread.store (keep, std::memory_order_relaxed); }
    /** Tier low: the fade of a stolen voice in seconds (0.05 = the 50 ms of medium / high). Any thread, lock free. */
    void setLowTierKillFade (float seconds) noexcept { lowKillSeconds.store (std::max (0.0005f, seconds), std::memory_order_relaxed); }
    /** Measurements only (setSavingsOff): the Saving bits that are switched off. Any thread, lock free; read at the start of every block. */
    void setSavingsOff (uint32_t off) noexcept { savingsOff.store (off, std::memory_order_relaxed); }
    /** Tests and measurements: how often the block snapshot rebuilt each consumer since the engine was made. Any thread, lock free. */
    struct SnapshotStats { uint32_t snapshots, matrixCompiles, tuningComputes, voiceEpochs; };
    SnapshotStats snapshotStats() const noexcept
    {
        return { statSnapshots.load (std::memory_order_relaxed), statMatrixCompiles.load (std::memory_order_relaxed), statTuningComputes.load (std::memory_order_relaxed),
                 statVoiceEpochs.load (std::memory_order_relaxed) };
    }
    /** Tests: the hand over of the decoded content to the audio thread (see announceContent). maxTries: the most attempts one block needed (never above kContentAnnounceTries), fallbacks: the blocks
        that kept the set they already had because a publication won every attempt, adoptions: the blocks that took a newer set. Any thread, lock free. */
    struct ContentStats { uint32_t maxTries, fallbacks, adoptions; };
    ContentStats contentStats() const noexcept
    {
        return { statContentMaxTries.load (std::memory_order_relaxed), statContentFallbacks.load (std::memory_order_relaxed), statContentAdoptions.load (std::memory_order_relaxed) };
    }
    /** Tests and measurements: how often the engine derived the latency plan of the racks (the delays that line the paths up) since it was made. Any thread, lock free. */
    uint32_t latencyPlanComputes() const noexcept { return statLatencyPlans.load (std::memory_order_relaxed); }
    /** Tests only: rack (0 Main, 1 Bus 1, 2 Bus 2) reports `samples` more latency, as if one of its modules changed it without a parameter changing. */
    void setRackLatencyOffsetForTest (int rack, int samples) noexcept { if (rack >= 0 && rack < 3) fx[rack].setLatencyOffsetForTest (samples); }
    static constexpr int contentAnnounceTries() noexcept { return kContentAnnounceTries; }
    /** Tests: `hook (arg)` runs on the audio thread between the pin and the check of every attempt of announceContent (where a publication can win), so that a test can publish exactly there. nullptr removes it. */
    void setContentAnnounceHookForTest (void (*hook) (void*), void* arg) noexcept
    {
        announceHookArg.store (arg, std::memory_order_relaxed);
        announceHook.store (hook, std::memory_order_release);
    }
    /** Tests: the set the audio thread reads now; call it only from the thread that calls process (). */
    const void* heldContentForTest() const noexcept { return contentHeld; }
    void reset() override;
    void setPresetParams (const ParamValues& values) noexcept override;
    void beginPreset() noexcept override;
    uint32_t presetSwaps() const noexcept override { return presetSwapCount.load (std::memory_order_acquire); }
    uint32_t presetEventsDropped() const noexcept { return presetDropped.load (std::memory_order_relaxed); }
    void setParam (uint32_t id, float plain) noexcept override;
    void setParamAt (int index, float plain) noexcept override;
    int applyDefaultParams() noexcept override;
    float getParam (uint32_t id) const noexcept override;
    void process (const Event* events, int numEvents, float* left, float* right, int numFrames) noexcept override;
    void setTransport (const TransportInfo& t) noexcept override;
    void advanceFreeRunLfos (int frames) noexcept override;
    void setReadoutTargets (const int* idx, int count) noexcept override;
    void readyContent() noexcept override;
    void readyContentFor (const float* plain, size_t count) noexcept override;
    bool contentReadyFor (const StateContent& content, const float* plain, size_t count) const noexcept override;
    std::shared_ptr<const ContentSet> prepareStateContent (const StateContent& content, const float* plain, size_t count, const IContentStore* store) override;
    bool contentPending() const noexcept override;
    double wavetableBuildMs() const noexcept override;
    double prepareDetailMs (int part) const noexcept override { return part == 0 ? prepareVoicesMs.load (std::memory_order_relaxed) : part == 1 ? prepareFxMs.load (std::memory_order_relaxed) : 0.0; }
    int activeVoices() const noexcept override { return activeCount.load (std::memory_order_relaxed); }
    bool voiceStats (VoiceStats& out) const noexcept override;
    bool fxBudgetStatus (FxBudgetStatus& out) const noexcept override;
    unsigned missingContent() const noexcept override { return missingMask.load (std::memory_order_relaxed); }
    int latencySamples() const noexcept override { return reportedLatency.load (std::memory_order_relaxed); }

    bool copyReadout (LiveValues& out) const noexcept override;
    uint32_t mixerRouteSnapshot() const noexcept override { return liveMixerRoute.load (std::memory_order_relaxed); }
    void requestMeters() noexcept override { meterHold.store (kMeterHoldBlocks, std::memory_order_relaxed); }
    void silence() noexcept override;
    bool takeClipFlag() noexcept override { return clipFlag.exchange (false, std::memory_order_relaxed); }
    // Both masks live in ONE atomic (mute bits 0..9, solo bits 16..25): a load that replaces them (setMixerMasks) is one store, so the audio thread can never run a block on a mix of the old
    // mute and the new solo mask (with two atomics that was one 32-frame block of a wrong mix at every load that changed both).
    static constexpr uint32_t kMixerMuteBits = 0x3ffu, kMixerSoloShift = 16u;
    bool mixerSolo (int strip) const noexcept override
    {
        return strip >= 0 && strip < 10 && (mixerMasks.load (std::memory_order_relaxed) & (1u << (strip + kMixerSoloShift))) != 0;
    }
    bool mixerMute (int strip) const noexcept override
    {
        return strip >= 0 && strip < 10 && (mixerMasks.load (std::memory_order_relaxed) & (1u << strip)) != 0;
    }
    void setMixerMasks (unsigned mute, unsigned solo) noexcept override
    {
        mixerMasks.store ((mute & kMixerMuteBits) | ((solo & kMixerMuteBits) << kMixerSoloShift), std::memory_order_release);
    }
    void setVoiceCountAlpha (float a) noexcept { voiceCountAlpha.store (std::clamp (a, 0.0f, 1.0f), std::memory_order_relaxed); }
    float voiceCountGain() const noexcept { return lastVoiceCountGain.load (std::memory_order_relaxed); }
    std::shared_ptr<const ContentSet> preparedOscContent() override;
    void setContent (const StateContent& content) override;
    void setPreparedContent (const StateContent& content, std::shared_ptr<const ContentSet> decoded) override;
    void setContentStore (const IContentStore* store) override;


private:
    bool storeParamAt (int i, float plain) noexcept;   // true when the stored bit pattern changed
    static constexpr int numChannels = 16;
    static constexpr int kSpareVoices = 4; // the spare voices of the Kill mode

    // Per-call state stays on the audio thread's stack. Control periods can cross block boundaries.
    struct EventCursor
    {
        const Event* events;
        int numEvents;
        int next = 0;
    };
    struct BlockSnapshot
    {
        const ParamIndex& pi;
        bool holdState, snapMasterMute, eventGrid;
    };
    BlockSnapshot snapshotBlock (EventCursor& input, int numFrames) noexcept;
    void beginControlPeriod (const ParamIndex& pi) noexcept;
    int dispatchEvents (const BlockSnapshot& block, EventCursor& input, int pos, int numFrames) noexcept;
    void renderChunk (const BlockSnapshot& block, int pos, int end, float* left, float* right, bool& blockClipped) noexcept;
    void finishBlock (EventCursor input, bool blockClipped) noexcept;
    int countSounding() noexcept;
    void updateVoiceCountGain (const ParamIndex& pi, int soundingBefore, int stepSamples) noexcept;

    void handleEvent (const Event& e) noexcept;
    void noteOn (const Event& e) noexcept;
    void noteOff (const Event& e, bool ownVoiceOnly = false) noexcept;
    // the arpeggiator / step sequencer (sequencer.h) and the clip player (content.clip) on the note path
    double clipGridNextSample() const noexcept;
    bool arpActive() const noexcept;
    bool extClipActive() const noexcept;
    void arpKeyOn (const Event& e) noexcept;
    void arpKeyOff (const Event& e) noexcept;
    void arpStopAll() noexcept;
    void arpTriggerStep() noexcept;
    static constexpr int kMaxStrummed = 64;   // keys of one step that a strum spreads
    void arpEmit (int key, int channel, float velocity, double delaySamples, double durSamples) noexcept;
    void arpSound (int key, int channel, float velocity, double durSamples) noexcept;
    void arpBuildOrder (bool shuffle) noexcept;
    void arpStart() noexcept;
    SequencerSwing arpSwing() const noexcept;
    double arpSwingStepBeats() const noexcept;
    void arpAdvanceFromKey (double steps) noexcept;
    void arpStopRunning() noexcept;
    double arpBeatsToStep (double from, int64_t& k) const noexcept;
    void arpSyncToSong (double skip = 0.0) noexcept;
    void arpPlayStep() noexcept;
    void updateArp (bool changed) noexcept;
    void arpModulate() noexcept;
    void arpApplySettings() noexcept;
    void arpPublishHeld() noexcept;
    void arpPublishStep (int step, int count) noexcept;
    double arpStepSamples() const noexcept;
    float nextSeqRandom() noexcept;
    void extClipKeyOn (const Event& e) noexcept;
    void extClipKeyOff (const Event& e) noexcept;
    void extClipStopAll (int filterKey = -1, int filterChannel = -1, double at = 0.0) noexcept;   // at: the song time the notes end at, past: now
    void extClipTriggerForKey (const Event& e) noexcept;
    void extOffsetSchedule (double windowStartSample) noexcept;
    void extStaticSchedule (int heldIndex, double passStartSample) noexcept;
    void extStartNote (int note, int channel, int sourceKey, float velocity, double offSample, bool gated, bool stepped = false) noexcept;
    int nextSequencerFrames (int pos, int maxFrames) const noexcept;
    void playSequencers() noexcept;
    void stopChannelSequencers (int channel) noexcept;
    void resetSequencers() noexcept;
    uint32_t nextSeqRng() noexcept;
    void setSustain (int channel, bool down) noexcept;
    struct Pressed { int playedKey = 0, key = 0, channel = 0; float velocity = 0.0f; int32_t noteId = -1; uint32_t order = 0; };
    void startNote (const Pressed& n, bool fromRecall, const Voice* releasing) noexcept;
    void removePressed (int playedKey, int channel) noexcept;
    bool hasVoice (const Pressed& n) const noexcept;
    /** The velocity the global modulation sources read: that of the most recently pressed key that is still held, the one of the last note once all keys are up (the source plug-in). */
    float modVelocity() const noexcept;
    void updateClockRateMod() noexcept;
    float clockParam (int idx, float delta) const noexcept;   // a knob of a shared clock with the modulation of the native mode
    float lfoClockHz (int l) const noexcept;                  // the rate of the shared clock of an LFO / of a random LFO
    float rlfoClockHz (int r) const noexcept;
    int polyphonyLimit() const noexcept;
    Voice* freeVoice() noexcept;
    Voice* pickVictim (bool includeKilling) noexcept;
    void applyAxes (int channel, int axis, float value) noexcept;
    int killExcess() noexcept;
    /** Gives a voice up in Kill mode: the 50 ms fade, or at tier low (economy control) the ghost ramp. killExcess () and allocateVoice () use it. */
    void killOverflowVoice (Voice& v) noexcept;
    /** oscN.lowest_only: the lowest tuned key note of the sounding voices (globals.lowestNote), read by the voices when they tick. */
    void updateLowestNote() noexcept;
    void writeReadout() noexcept;
    void controlTick() noexcept;
    Voice* allocateVoice (bool legato) noexcept;
    void applyPhaseOptions (Voice& v, const uint32_t (*prev)[Voice::kPhaseCount], bool prevHeld, bool prevSounding) noexcept;
    float readParam (uint32_t id) const noexcept;
    void rebuildContent(); // called under contentWriterMutex
    void publishContent (std::shared_ptr<const ContentSet> set);
    void publishStats() noexcept;
    void publishMissing() noexcept;
    unsigned contentAskedFor() const noexcept;
    template <class F> void forEachActive (F&& f) noexcept;
    static_assert (kMaxVoices + kSpareVoices <= 64, "the active voices are bits of a 64 bit mask");
    const ContentSet* announceContent() noexcept;
    unsigned wavetableMaskOfParams() const noexcept;   // bit (1 << choice) for every built-in table the current values of those keys name
    unsigned spectralOscMask() const noexcept;         // bit (1 << o) for osc 1..4 currently set to kOscTypeSpectral
    unsigned spectralOscMaskOf (const float* plain, size_t count) const noexcept;   // the same for the plain values of a state that is not applied yet
    unsigned morphSpectrumMaskOfParams (const float* plain = nullptr, size_t count = 0) const noexcept;
    void ensureUserSpectraIfNeeded (const std::shared_ptr<const ContentSet>& set) const noexcept;
    /** An oscillator takes the table: the background builder makes its spectrum, which spares every note the transform of its frame (frameSpectrum () of osc/morph.cpp). Any thread, lock free. */
    void requestSpectrumOf (int osc, int choice, const Wavetable* table) const noexcept;
    void clearLatencyDelays() noexcept;
    void ghostKill (Voice& v) noexcept;
    void addGhosts (int n) noexcept;
    void startFxWorker();
    void stopFxWorker() noexcept;
    struct PendingVoiceBatch;
    uint32_t computeVoiceResourceMask() const noexcept;
    void ensureVoiceResourcesSync (uint32_t mask);   // prepare () only: before the audio thread runs
    PendingVoiceBatch* buildVoiceResourceBatch (uint32_t mask);
    void drainVoicePendingBatches() noexcept;
    void adoptVoiceBatch (PendingVoiceBatch& batch) noexcept;
    void clearVoiceResourceBatches() noexcept;
    void serviceVoiceResourceRequests() noexcept;
    void makeupOfBus (int b, int n, float& prev, float& now) noexcept;
    void applyPresetBoundary() noexcept;

    // Constructor and prepare() own these tables and settings while rendering is stopped.
    const int fxReverbForceIndex;
    const int fxOversampleIndex;
    const int noSmoothingIndex;

    int fxiTypeIndex[kNumFxInstances] = {};
    enum HookBits : uint8_t { kHookWt = 1, kHookOscType = 2, kHookMorphType = 4, kHookFxType = 8, kHookFilterModel = 16, kHookFilterStyle = 32 };
    std::array<uint8_t, kMaxParams> paramHook {};
    int wtParamIdx[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };   // table positions of osc1..4.wavetable and osc1..4.spec.flt_table: the keys that name a built-in table (set once in the constructor)
    int oscTypeParamIdx[4] = { -1, -1, -1, -1 };              // table positions of osc1..4.type
    int morphTypeParamIdx[4] = { -1, -1, -1, -1 };    // table positions of osc1..4.morph.type (set once in the constructor)
    int filterModelParamIdx[2] = { -1, -1 };
    int filterStyleParamIdx[2] = { -1, -1 };
    int userSpecSlot[4] = { -1, -1, -1, -1 };         // background builder slots for userTable[0..3] spectra
    bool lazyBank = false;                              // prepare () took a share of the background builder (stopped in the destructor)
    /** Per parameter table entry, the bits of the block snapshot classes (kParamSlot ...): which consumers of `base` a changed value can reach. Built in prepare (). */
    std::vector<uint8_t> paramClass;
    bool realtimeFlag = false;
    int preparedMaxUnison = kMaxUnisonVoices;
    double sampleRate = 0.0;
    bool prepared = false;
    std::atomic<double> prepareVoicesMs { 0.0 }, prepareFxMs { 0.0 };   // what the last prepare () spent on the voice pool and on the effects (the start-up record of the shell)

    // Parameter writers and host to audio. Keep generation and frequently written controls isolated.
    std::array<std::atomic<float>, kMaxParams> params;
    // One bit per parameter. Writers publish the value before the bit and the bit before paramGen.
    alignas(64) std::array<std::atomic<uint32_t>, (kMaxParams + 31) / 32> paramWrites {};
    std::atomic<int> voiceCap { 8 }, unisonCap { kMaxUnisonVoices };
    std::atomic<int> lowUnisonCap { kDefaultLowTierUnisonCap };
    std::atomic<float> padPressureToCutoff { 0.0f };
    std::atomic<float> lowKillSeconds { kDefaultLowTierKillSeconds };
    std::atomic<bool> lowKeepMorphSpread { kDefaultLowTierMorphSpread };
    std::atomic<uint32_t> savingsOff { 0 };
    std::atomic<int> qualityTier { 2 };
    std::atomic<bool> tierLowCap { false };  // the quality is a plain tier low (Quality::economy negative, oversampling 1): setLowTierUnisonCap applies; a quality with explicit economy groups carries its own cap in maxUnison
    std::atomic<bool> spectralStartOn { false }; // spectralStartOf (quality): copied to the Spectral scratch at a control period start
    std::atomic<uint32_t> economyMask { 0 }; // the economy groups in force (Quality::economy, EconomyFlags); read at the start of every block
    // transport (set from any thread by the shell between blocks; read by the audio thread)
    std::atomic<double> tpBpm { 120.0 }, tpPos { 0.0 }, tpLoopStart { 0.0 }, tpLoopEnd { 0.0 };
    std::atomic<bool> tpPlaying { false };
    std::atomic<int> switchKeyAtomic[4];
    std::atomic<int> fxBudgetPct { 0 };
    std::atomic<int> maxGrains { 0 };   // Quality::maxGrains
    /** Quality::maxGrains shared among the clouds of the notes that play now (TickGlobals::grainsPerCloud). */
    void shareGrains() noexcept;
    std::atomic<float> voiceCountAlpha { kVoiceCountAlphaDefault };
    // ---- the preset change (beginPreset): setPresetParams counts a stage, beginPreset counts a request and publishes the stage count it covers; the audio thread keeps the parameters and the content of the block before until the swap
    std::atomic<uint32_t> presetStaged { 0 };      // setPresetParams calls
    std::atomic<uint32_t> presetRequest { 0 };     // beginPreset calls
    std::atomic<uint32_t> presetTarget { 0 };      // beginPreset: the stage count that request covers
    alignas(64) std::atomic<uint32_t> fxMask { kFxAll };
    alignas(64) std::atomic<bool> fxMakeup { true };
    alignas(64) std::atomic<uint32_t> mixerMasks { 0u };   // mute bits 0..9, solo bits 16..25 (kMixerSoloShift)
    alignas(64) std::atomic<uint32_t> paramGen { 1 };

    // Content publishers retain ownership. The audio thread pins the current and previous sets.
    alignas(64) std::mutex contentWriterMutex; // serializes setContent and setContentStore through the asset build
    StateContent contentState;
    const IContentStore* contentStore = nullptr;
    std::mutex contentMutex; // serializes access to the prepared asset snapshots
    std::vector<std::shared_ptr<const ContentSet>> contentOwned;
    // A user table can outlive its set while a built-in loads. Only the publisher owns and releases these extra references.
    std::shared_ptr<const Wavetable> fallbackOwner[4];
    std::atomic<const Wavetable*> fallbackTable[4] = { { nullptr }, { nullptr }, { nullptr }, { nullptr } };
    ContentHub contentHub;
    NoteTuning noteTuning;
    // The hand over to the audio thread is wait free. The audio thread pins what it reads in one of two hazard slots (`contentHold`) and always keeps the set it read last pinned; it never frees a set.
    // A block makes at most kContentAnnounceTries attempts to pin the newest set (read current, pin it in the other slot, read current again); when every attempt lost against a publication it
    // keeps the set it already pinned (valid by construction). The publisher frees a set only when it is neither the current one nor in either slot.
    static constexpr int kContentAnnounceTries = 3;
    alignas(64) std::atomic<const ContentSet*> contentCurrent { nullptr };
    alignas(64) std::atomic<const ContentSet*> contentHold[2] = { { nullptr }, { nullptr } };
    std::atomic<void (*) (void*)> announceHook { nullptr };
    std::atomic<void*> announceHookArg { nullptr };

    // The resource worker builds live FX and voice batches. Audio adopts and retires them.
    FxPool fxPool;                 // the slots of the effect instance pool
    // The FX type parameters: setParam may be called by the host on its audio thread, and a new module is built with new / prepare (allocation). In a live (realtime) run setParam only records the wanted type here
    // and a small worker thread builds the module and hands it to the pool (FxPool::typeChanged, the same code as before); the sound is the same, the module is there a few milliseconds later. An offline run (tests,
    // renders: quality.realtime false) builds it at once on the calling thread, as it always did.
    std::atomic<int> fxWant[kNumFxInstances];
    std::atomic<bool> fxWorkDue { false }, fxWorkerStop { false };
    std::thread fxWorker;
    WakeSignal fxWake;             // wakes fxWorker: a type key was set, or stop
    std::atomic<PendingVoiceBatch*> voicePendingHead { nullptr };
    std::atomic<PendingVoiceBatch*> voiceRetiredHead { nullptr };
    std::atomic<uint32_t> voiceResWantMask { 0 };
    std::atomic<uint32_t> voiceResBuiltMask { 0 };
    uint32_t voiceResWorkerMask = 0; // the thread that builds (fxWorker, else the thread of setParam), and prepare()

    // Display to audio requests. The audio thread decrements the demand counters.
    std::atomic<int> pendingTargets[LiveValues::kMaxTargets];
    std::atomic<int> pendingCount { 0 };
    // the level meters of the mixer (LiveValues::stripPeak, audio thread only until writeReadout publishes them): per strip (A, B, C, D, Noise, Filter 1, Filter 2, Bus 1, Bus 2, Master) the peak of this block and the
    // shown level (the peak with a slow release); stripMixL/R collect actual stereo voice samples for one control period.
    // the source strips (0 .. 6) are measured while meterHold > 0: requestMeters () sets it, every measured block takes one off (a request that arrives meanwhile is not overwritten: compare and exchange)
    static constexpr int kMeterHoldBlocks = 256;
    alignas(64) std::atomic<int> meterHold { 0 };
    // The display readout and the voice statistics (writeReadout, publishStats) are written while somebody asks: copyReadout, voiceStats and setReadoutTargets set readoutDemand (as
    // requestMeters sets meterHold), every block that writes takes one off, and a block with none left does not write. A display that polls (about 30 times a second) keeps it going: the
    // readout is written every block, as it was. After blocks without a write the meters start from nothing (the memory of a peak from before the pause is not shown).
    static constexpr int kReadoutDemandBlocks = 256;
    alignas(64) mutable std::atomic<int> readoutDemand { kReadoutDemandBlocks };

    // Audio to host and display. Only published values can be read concurrently.
    alignas(64) std::atomic<int> liveNumTargets { 0 };
    std::atomic<int> activeCount { 0 };
    std::atomic<int> stIntegers[8] = {};   // active, released, sustaining, heldKeys, lowestHeld, highestHeld, orphans, pedal
    std::atomic<unsigned> stCounters[4] = {};
    std::atomic<bool> clipFlag { false };
    static_assert (std::atomic<bool>::is_always_lock_free);
    std::atomic<unsigned> missingMask { 0 };
    std::atomic<uint32_t> statLatencyPlans { 0 };
    std::atomic<uint32_t> statContentMaxTries { 0 }, statContentFallbacks { 0 }, statContentAdoptions { 0 };
    std::atomic<uint32_t> statSnapshots { 0 }, statMatrixCompiles { 0 }, statTuningComputes { 0 }, statVoiceEpochs { 0 };
    std::atomic<int> budgetStatus[3] = {};     // admitted, requested (centi), over slots: for fxBudgetStatus ()
    std::atomic<int> reportedLatency { 0 };
    std::atomic<float> lastVoiceCountGain { 1.0f };
    std::atomic<uint32_t> presetSwapCount { 0 };   // swaps done (audio thread writes)
    std::atomic<uint32_t> presetDropped { 0 };
    std::atomic<float> liveSampleHead[4];         // the read head of the sample oscillators (the voice that is heard), -1 = none
    std::atomic<float> liveVoicePos[4][LiveValues::kReadVoices];   // the read positions of the newest voices (newest first), -1 = none
    std::atomic<int> liveNumGrains[4];
    std::atomic<float> liveGrainPos[4][LiveValues::kReadGrains], liveGrainLife[4][LiveValues::kReadGrains];
    std::atomic<float> liveVoiceStep[LiveValues::kReadVoices];
    std::atomic<int> liveSeqStep { -1 }, liveSeqCount { -1 }, liveNumSeqHeld { 0 };
    std::atomic<uint8_t> liveSeqHeld[LiveValues::kMaxSeqHeld] = {};
    std::atomic<float> liveFilterVoiceCutoff[2][LiveValues::kReadVoices];
    std::atomic<uint64_t> liveModActivity { 0 };
    std::atomic<float> liveEnvVoiceStage[LiveValues::kNumEnvs][LiveValues::kReadVoices], liveEnvVoiceFrac[LiveValues::kNumEnvs][LiveValues::kReadVoices];   // the fine stage and fraction of every envelope in the newest voices (newest first)
    std::atomic<float> liveLfoVoicePhase[LiveValues::kNumLfos][LiveValues::kReadVoices];   // the cycle position of every LFO in the newest voices (newest first)
    std::atomic<int> liveNumLfoVoices { 0 };
    std::atomic<float> liveNoisePos;
    std::atomic<int> multiZone[4], multiKey[4];   // the zone and key of the last multisample note (read-out)
    std::atomic<uint32_t> blockCounter { 0 };
    // the live read-out (written at the end of a block, read by the display)
    std::atomic<float> liveNewestVoiceAge {-1.0f};
    std::atomic<float> liveSource[LiveValues::kMaxSources], liveLfo[LiveValues::kNumLfos], liveEnvStage[LiveValues::kNumEnvs], liveEnvPos[LiveValues::kNumEnvs], liveEnvFine[LiveValues::kNumEnvs], liveEnvFineFrac[LiveValues::kNumEnvs], liveTarget[LiveValues::kMaxTargets], liveStripPeak[LiveValues::kMaxStrips];
    std::atomic<float> liveStereoMeter[6][LiveValues::kMaxStrips] {};
    std::atomic<float> liveMasterPeakL { 0.0f }, liveMasterPeakR { 0.0f };
    std::atomic<uint32_t> liveMixerRoute { 0u };
    std::atomic<uint32_t> liveFxAsleep { 0u };   // LiveValues::fxAsleep: written by the audio thread when a bit changes (process), read by copyReadout

    // Audio only during playback. Block snapshots, held content and preset transitions.
    alignas(64) const ContentSet* contentHeld = nullptr; // audio thread only: the set this engine reads (pinned in contentHold[contentHeldSlot])
    int contentHeldSlot = 0;                 // audio thread only
    int switchKeySnap[4] = { -1, -1, -1, -1 };
    const Wavetable* wtHeld[4] = { nullptr, nullptr, nullptr, nullptr };   // audio thread: the table each oscillator plays now (a built-in one: the new one when it is ready, else the one it had; the preset table: the user table of the content)
    int tableSwitchHold = 0;   // audio thread: samples until the crossfade of the last table switch is over in every voice; until then wtHeld and the content set stay (one switch at a time)
    std::vector<float> base;       // snapshot of all parameters for the block
    // The audio thread rebuilds the parameter snapshot, matrix and tuning table when the parameter or content generation changes.
    alignas(64) uint32_t snapGen = 0;
    uint64_t snapContentGen = 0;
    bool snapValid = false;
    uint32_t baseEpoch = 0;        // counts the rebuilds of the snapshot that a voice can see (a changed parameter a voice reads, new content); a voice keeps what it derived from the parameters while it is the same
    uint32_t snapEpoch = 0;        // counts every rebuild of the snapshot (any changed parameter or content): the FX budget is evaluated again when it moved
    uint32_t lastControlSnapEpoch = 0xFFFFFFFFu;
    bool prevGTouched = false;
    const VoiceContent* snapContentPtr = nullptr;   // the content the matrix was compiled with
    bool blockDirty = true;        // the snapshot of this block differs from the one of the previous block
    uint32_t presetSeen = 0;                       // audio thread: the request count the last decision saw
    uint32_t presetTargetSeen = 0;                 // audio thread: the stage count of the request the last decision saw
    uint32_t presetApplied = 0;                    // audio thread: the stage count of the last swap (the parameters of the stages up to it are in the snapshot)
    bool presetFading = false;                     // audio thread: the old output is on its way down
    int presetFadeLeft = 0, presetFadeTotal = 1;   // samples
    bool snapMasterGain = true;                   // audio thread: the master gain takes its target at once at the next control period
    float lastOutputPeak = 0.0f;                   // audio thread: the peak of the last block
    ContentHub::Snapshot lastContentSnap;          // audio thread: the content the snapshot of the last normal block read (read again while the swap waits)
    Event presetDeferred[kPresetDeferredEvents];   // audio thread: the events of the swap window
    int presetDeferredCount = 0;

    // Audio only. Voices, note state and control-rate modulation.
    /** Bit i: voices[i] is active (each voice keeps its bit, Voice::attachPool). forEachActive (f) calls f (i) for the active voices in ascending index, the
        order of the loops over the pool it replaces (with kSavingVoiceControl: those loops). */
    uint64_t activeMask = 0;
    // voice diagnostics (voiceStats): the counters are written by the audio thread, the snapshot at the end of every block
    unsigned cntNoteOns = 0, cntNoteOffs = 0, cntUnmatched = 0, cntStolen = 0;
    uint32_t chokeLatest[4][256] = {}, chokeCounter[4] = {};
    uint64_t globalModActivity = 0, idleModActivity = 0;
    int activeTargets[LiveValues::kMaxTargets] = {}, activeTargetCount = 0;
    std::unique_ptr<spectral::Scratch> spectralScratch;

    std::vector<std::unique_ptr<Voice>> voices;
    VoiceReadout voiceReadout[kMaxVoices + kSpareVoices] = {};
    AudioCutoffState voiceAudioCut[kMaxVoices + kSpareVoices] = {};   // per voice pool slot, outside the Voice (sizeof (Voice) is guarded)
    float heldSrc[kNumSourceIds] = {};   // the source values of the voice the global modulation read last
    bool heldSrcValid = false;
    std::vector<float> gdelta, gdeltaR;     // modulation of the global parameters
    std::vector<int> gtouched;
    int gnumTouched = 0;
    std::vector<float> pdelta;              // modulation of the voice parameters by the sources an idle engine has (macros, wheels ...): the readout without a voice
    std::vector<int> ptouched;
    int pnumTouched = 0;
    ModMatrix matrix;
    MorphCache morphCache;
    std::unique_ptr<MorphScratch> engineMorphScratch;
    shapes::ShapeData engineShapeScratch;
    TickGlobals globals;
    LfoCore monoCore[10];
    float tunedNotes[128] = {};
    Pressed pressed[64];
    int numPressed = 0;
    float effBend[numChannels] = {}, effWheel[numChannels] = {};
    float macroOverride[kNumMacros] = {};
    bool macroOverridden[kNumMacros] = {};
    int lastXyzMode = 0;
    int blockFramesLeft = 0;   // frames from the start of the chunk being processed to the end of the host block (the rest of the block of a note on)
    bool sustainDown[numChannels] = {};
    float bendSemis[numChannels] = {}, modWheel[numChannels] = {}, aftertouch[numChannels] = {};
    float cc1ModWheel[numChannels] = {};
    float lfoPhase[10] = {}, rlfoValue[10] = {}, rlfoValueY[10] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f }, rlfoUnits[10] = {};   // rlfoUnits: system units the global attractor clock has run
    float lfoRateMod[10] = {};   // the modulation of the rate of the shared LFO clocks in the rate dial units (updateClockRateMod)
    float lfoClockMod[10][2] = {}, rlfoClockMod[10][3] = {};   // valid with clockModulated: the control sums on key transpose and key tune; of a random LFO on rate, key transpose and key tune
    bool clockModulated = false;
    RandomLfo rlfo[10];
    double rlfoCycles[10] = {};        // the cycles the clock of each random LFO has run (Free-run: the steps of every voice fall on it)
    void readRandomLfo (int r, float cycles) noexcept;   // advances the shared random LFO and publishes its values
    float sharedLfoValue (int l, const float* src, bool yOutput = false) noexcept;   // 0 .. 1: the shared clock of LFO l through its shape, as a voice computes it
    bool rlfoRuns (int r) const noexcept;   // the random LFOs 5 .. 10 run only while a slot or a point reads one
    float wheelOf (int channel) const noexcept;                // the wheel of one channel -1 .. 1: its bend over the range that made it
    /** The sources that have a value without a voice (sharedSourceMask ()), into the table `src`; `random`: the random LFOs too. */
    void putSharedSources (float* src, int activeVoices, bool random) const noexcept;
    float wheelSource() const noexcept;                        // the pitch wheel source 0 .. 1: the bend over the range that made it
    SlotState globalSlotState[kNumModSlots] = {};   // slew and delay of the routes with a global destination
    float globalModAge = 0.0f;                      // seconds since the newest note, for their delay
    std::atomic<float> clipQuantize { 0.0f }, clipQuantizePhase { 0.0f };   // the launch grid of content.clip: beats (0 = off) and ms
    uint32_t noteCounter = 0, voiceCtlCounter = 0;
    int controlPos = 0;
    float lastNoteSemis = 60.0f;
    bool haveLastNote = false;
    float lastVelocity = 0.0f;

    // Audio only. Clip and arpeggiator clocks.
    // the arpeggiator / step sequencer (audio thread only, no heap allocation)
    struct SeqHeldKey { int key = 0, channel = 0; float velocity = 0.0f; uint32_t order = 0; double nextPass = 0.0; };   // nextPass: when the Static clip of a held key repeats, 0 = it does not
    struct SeqActiveNote { int key = 0, channel = 0, sourceKey = -1; int32_t noteId = -1; double offSample = 0.0; bool gated = true; bool active = false; bool stepped = false; };
    seq::Config seqConfig;
    float seqModulation[seq::kNumModulated] = {};   // what the matrix adds to seq::modulatedParams()
    seq::Held arpHeld[seq::kMaxHeld] = {};
    int numArpHeld = 0;
    uint32_t extOrderCounter = 0;
    // Bound the sample scheduler's scans without moving notes or changing first-free order.
    // Cancellations may leave holes. Only an inactive suffix can be discarded.
    template <class Note, int Capacity>
    struct SeqSlots
    {
        Note slots[Capacity] = {};
        int limit = 0;
        void activate (Note& slot, const Note& note) noexcept
        {
            slot = note;
            const int end = static_cast<int> (&slot - slots) + 1;
            if (end > limit)
                limit = end;
        }
        void trim() noexcept
        {
            while (limit > 0 && ! slots[limit - 1].active)
                --limit;
        }
    };
    SeqSlots<SeqActiveNote, 64> arpActiveNotes;
    seq::Held arpChord[seq::kMaxChord] = {};
    int arpChordLen = 0, arpPerm[seq::kMaxChord] = {}, arpLastIdx = -1;
    int64_t arpStepIdx = 0;   // the step that plays next: its number on the grid
    int64_t arpCount = 0;     // the steps played since the start
    double arpStartSample = 0.0;   // the last start, or beat retrigger with velRetrig: the velocity ramp counts from here
    bool arpFirst = false;         // the first step plays with its key, off the grid: only that of the first chord since the reset
    bool arpHasStarted = false;    // a chord has played since the reset: the next ones wait for the grid
    bool arpToRetrig = false;      // the steps count from the key up to the next beat retrigger
    double seqSampleClock = 0.0, seqBlockClock = 0.0, seqBlockBeats = 0.0, arpNextStepSample = 0.0;
    double seqLoopStart = 0.0, seqLoopEnd = 0.0;   // the loop of the song in beats; end not above start: none
    double arpSongBeats = 0.0;                     // the position of the song at the block before
    bool arpOnSong = false;                        // the next step was placed from the position of the song
    bool arpFromKey = false;                       // the steps count from the key: the swing runs on their beats, not on the song's
    double arpAnchorSample = 0.0, arpAnchorBeats = 0.0;   // the next of these steps: its time without swing and its beats since the key
    bool arpRunning = false;
    uint32_t seqRngState = 0x9E3779B9u;

    // extended ContentClip runtime state (audio thread only)
    SeqHeldKey extHeld[64] = {};
    int numExtHeld = 0;
    SeqSlots<SeqActiveNote, 128> extActiveNotes;
    int32_t extNextNoteId = 10000;
    double extNextStepSample = 0.0;
    int extStepIdx = 0, extPendDir = 1, extLastIdx = -1;
    bool extStepRunning = false;
    Event extStepOwner {};
    // Offset span mode: the clip loops from the offset of the played key; one window of the loop is scheduled at a time
    bool extOffsetRunning = false;
    Event extOffsetOwner {};
    double extOffsetBeats = 0.0, extOffsetNextWindow = 0.0;
    struct ExtPendingNote { int note = 0, channel = 0, sourceKey = -1; float velocity = 0.0f; double onSample = 0.0, durSamples = 0.0; bool gated = true; bool active = false; };
    SeqSlots<ExtPendingNote, 512> extPending;
    SeqSlots<ExtPendingNote, 64> arpPending;                // the notes of a step that come after its start
    uint64_t sustainPendingMask = 0;

    // Audio only. FX racks, latency, mixer and output ramps.
    bool mixCached = false, latCached = false;
    uint32_t lastFxMask = 0;
    // the FX cost budget (fx/fx_budget.h): evaluated when the snapshot of the parameters, the mask or the budget changed, never per block
    int lastFxBudgetPct = -1;
    uint32_t budgetEpoch = 0xFFFFFFFFu;
    synth::FxBudgetResult fxBudget;
    FxChain fx[3];                 // the racks Main, Bus 1, Bus 2
    IntDelay dlVoices, dlBusOut[2], dlBusIn[2], dlMainOut, dlDirect;  // latency compensation
    // Tier low: a stolen voice stops at once and its last output is ramped to zero on the buses it fed (a few ms), by the engine, so the voice costs nothing after the steal
    struct Ghost
    {
        float v[4][2] = {};
        int age = 0, total = 0;
        bool used = false;
    };
    Ghost ghosts[16];
    float mixL[4][kControlPeriod] = {}, mixR[4][kControlPeriod] = {}; // Main, Bus 1, Bus 2, Direct of the current period
    // the voice count gain (updateVoiceCountGain): the last results of its libm calls with the bit patterns of their arguments
    uint32_t vcgKeyNeff = 0, vcgKeyAlpha = 0, vcgKeyDb = 0;
    float vcgT = 1.0f, vcgTargetDb = 0.0f, vcgDbGain = 1.0f;
    bool vcgTargetOk = false, vcgGainOk = false;
    // the makeup of the bypassed effects of a bus: the powers of Main, of the bus input and their cross term, smoothed over 100 ms, and the gain
    double busStat[3][3] = {};
    double busMkAlpha32 = 0.0;
    float busMkSmooth32 = 0.0f;
    float busMkNow[3] = { 1.0f, 1.0f, 1.0f }, busMkPrev[3] = { 1.0f, 1.0f, 1.0f };
    bool busMkSeen[3] = {};
    float busGain[3] = { 1.0f, 1.0f, 1.0f }, busGainPrev[3] = { 1.0f, 1.0f, 1.0f }, directGain = 1.0f, directGainPrev = 1.0f;
    float voiceCountGainCur = 1.0f;
    float voiceCountGainPrev = 1.0f;
    float voiceCountGainDb = 0.0f;
    int soundingAtPeriodStart = 0;
    int vcgRampStart = 0, vcgRampLen = kControlPeriod;
    int busDest[2] = {}, mainBypass = 0;
    float masterMuteGain = 1.0f;                           // audio thread: the gain of the master mute, ramped over one control chunk
    MasterGainSmoother masterGainSmoother;
    float routeCos = 1.0f, routeSin = 0.0f;

    // Audio only. Meter accumulation and display history.
    alignas(64) bool sourceMeters = false;   // this block measures the source strips (audio thread)
    float stripBlockPeak[LiveValues::kMaxStrips] = {}, stripShown[LiveValues::kMaxStrips] = {};
    float stripMixL[7][kControlPeriod] = {}, stripMixR[7][kControlPeriod] = {};
    // Channel-major [L/R][strip]; all mutable state is audio-thread-owned until atomically published.
    float stereoBlock[2][LiveValues::kMaxStrips] = {}, stereoShown[2][LiveValues::kMaxStrips] = {};
    float stereoHold[2][LiveValues::kMaxStrips] = {};
    int stereoHoldFrames[2][LiveValues::kMaxStrips] = {}, stereoClipFrames[2][LiveValues::kMaxStrips] = {};
    uint32_t mixerRouteEpoch = 0; // the base epoch associated with the previous effective closure
    uint32_t fxAsleepShown = 0;                  // the audio thread's copy of it
    float masterBlockPeakL = 0.0f, masterBlockPeakR = 0.0f;
    float masterShownL = 0.0f, masterShownR = 0.0f;
    int lastBlockFrames = 0;   // the frames of the block that writeReadout publishes
    alignas(64) bool readoutIdle = false;  // the last block did not write the readout
    int cachedReadoutFrames = -1;
    float cachedReadoutRelease = 0.0f;
    int prevPublishedVoices = LiveValues::kReadVoices; // high-water mark so unused voice readout slots are cleared only when count drops
    bool prevGrainsNonZero = true;
};
template <class F> inline void SynthEngine::forEachActive (F&& f) noexcept
{
    if (globals.referenceControl)
    {
        for (size_t i = 0; i < voices.size(); ++i)
            if (voices[i]->isActive())
                f (static_cast<int> (i));
        return;
    }
    // a snapshot of the set: what f (i) does to voice i (a tick that ends it) does not change the other voices, so the set is the one the loop over the pool visits
    for (uint64_t m = activeMask; m != 0; m &= m - 1)
        f (__builtin_ctzll (m));
}

} // namespace synth
} // namespace synthyboy
