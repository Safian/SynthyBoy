// SynthyBoy - MPC VST2 shell (headless).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include <functional>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <dirent.h>
#include <sys/stat.h>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <future>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "../core/engine/osc/content_set.h"
#include "../core/engine/osc/wavetable_registry.h"
#include "synthyboy/content_store.h"
#include "list_container.h"
#include "list_end.h"
#include "synthyboy/engine.h"
#include "synthyboy/events.h"
#include "synthyboy/helper_thread_hook.h"
#include "synthyboy/midi_events.h"
#include "synthyboy/mixer_routing.h"
#include "synthyboy/params.h"
#include "synthyboy/quality.h"
#include "synthyboy/state.h"
#include "synthyboy/user_content.h"
#include "synthyboy/wavetable_catalogue.h"
#include "synthyboy/wavetable_file.h"

#include "mpc_vst2_abi.h"
#include "thread_policy.h"
#include "vendor_calls.h"
#if defined(__linux__)
#include "overlay/cpu_plan_linux.h"   // the plan of the cores (standalone; also used by the engine helper threads below)
#endif
#include "device_profile.h"
#include "output_peak.h"
#include "startup_timing.h"
#if MPCKIT_DEV_LOG
#include "performance_debug.h"
#endif
#include "kit/log.h"
#include "kit/display_thread.h"   // the LFO display thread of the build without the overlay uses it too
#include "host_strings.h"
#include "denormal_scope.h"
#include "event_inbox.h"
#include "external_matrix.h"
#include "local_mod_bus.h"
#include "clip_bridge.h"
#include "output_stage.h"
#include "safe_file.h"
#include "plugin_paths.h"
#include "poll_guard.h"
#include "program_list.h"
#include "native_ui_params.h"
#include "native_osc_settings_bank.h"
#include "native_env_bank.h"
#include "warp_choice_groups.h"
#include "filter_style_groups.h"

#ifndef SYNTHYBOY_VST2_VERSION
#error "SYNTHYBOY_VST2_VERSION must come from the build"
#endif

#include <chrono>
#include <cstdio>
#include <thread>
#include "thread_policy.h"
#include "synthyboy/readout.h"

// Pad pressure to Filter 1 cutoff. Two automatable parameters "Pad Pressure" and "Pad Pressure Amount"
// after the four LFO cursors (host_param_map.h), saved in the state chunk (pad_pressure.h). The engine does the work (setPadPressureToCutoff).
#include "pad_pressure.h"

// Make-up gain of the output stage in dB: synthyboy::kMakeupGainDb (core/include/synthyboy/output_stage.h, the one value of every shell) . The look-ahead peak limiter behind it is the plugin setting LIMIT (the environment variable SYNTHYBOY_MPC_OUTPUT_LIMITER forces it for tests).

// Live pictures on a free display plane (docs/MPC.md "Overlay and display", docs/dsp-knowledge/mpc-display.md). The overlay is always part of the plugin. The module itself is shell-mpc/overlay/; the shell only tells it when an
// instance exists (attach / detach) and answers its two questions (a parameter value, the live cutoff and resonance of filter 1). Needs a skin made with the overlay layout.
namespace nativeui = synthyboy_mpc::nativeui;
#include "kit/q_targets.h"
#include "kit/synthyboy_adapter.h"
#include "native_filter_controls.h"
#include "overlay/pages.h"
#include "ui/theme_loader.h"
#include "ui/voice_grid.h"
#include "overlay/service.h"
#include <exception>
#include "play_log.h"
#include "play_params.h"
#include "tab_view.h"
#include "state_chunk.h"
#include "q_router.h"
#include "macro_names.h"
#include "native_text_entry.h"
#include "content_undo_ring.h"
#include "content_undo_curves.h"
#include "filter_curve_edits.h"
#include "q_step_rule.h"
#include "host_param_map.h"
#include "choice_list_slots.h"

namespace
{
using synthyboy_mpc::stepCountOf;   // the rule of the relative Q proxies: q_step_rule.h
} // namespace
#include "synthyboy/readout.h"

/** The most a preset file may have (a preset is a few KB; the content folder is on user writable media). */
static constexpr size_t kMaxPresetFileBytes = 4u * 1024u * 1024u;

// ---------------------------------------------------------------------------
// VSTPluginMain forward declaration (used for dladdr content path)
// ---------------------------------------------------------------------------

extern "C" AEffect* VSTPluginMain(audioMasterCallback audioMaster);

// ---------------------------------------------------------------------------
// Plugin instance state
// ---------------------------------------------------------------------------

// A block can hold 1024 host events and a separate All Sound Off at its front.
struct EventBuffer
{
    static constexpr size_t kHostCapacity = 1024;
    synthyboy::Event slots[kHostCapacity + 1];
    size_t count = 0;
};

/** Generator and field of an oscillator/noise parameter (the same source order as the Mixer). */
static int mixerGeneratorField (const char* key, const char*& field) noexcept
{
    field = nullptr;
    if (std::strncmp (key, "osc", 3) == 0 && key[3] >= '1' && key[3] <= '4' && key[4] == '.')
    {
        field = key + 5;
        return key[3] - '1';
    }
    if (std::strncmp (key, "noise.", 6) == 0)
    {
        field = key + 6;
        return 4;
    }
    return -1;
}

static bool mixerGeneratorLevelField (const char* field) noexcept
{
    if (field == nullptr)
        return false;
    for (const char* name : { "level", "pan", "bus1_send", "bus2_send" })
        if (std::strcmp (field, name) == 0)
            return true;
    return false;
}

struct PluginInstance;
static void writeRealParam (PluginInstance* inst, size_t index, float parameter);
static std::string buildStateChunk (PluginInstance* inst);   // the chunk effGetChunk returns (the debug dump of play_log.h writes it too)

struct PluginInstance
{
#if MPCKIT_DEV_LOG
    inline static std::atomic<unsigned> nextLogId { 1 };
    const unsigned logId = nextLogId.fetch_add (1, std::memory_order_relaxed);
#endif
    // Core
    std::unique_ptr<synthyboy::IEngine> engine;
    synthyboy::StateContent content;
    int localModNode=0;
    synthyboy_mpc::ExternalMatrixBridge externalMatrix{"/run/paramBridge.sock",synthyboy_mpc::LocalModBus::rpc};
    synthyboy_mpc::ClipShapeImport clipShapeImport;
#if MPCKIT_DEV_LOG
    synthyboy_mpc::PerformanceDebug performanceDebug;
#endif
    EventBuffer events;                                         // the events of the block being rendered (audio thread only)
    synthyboy_mpc::PlaybackInbox<synthyboy::Event> eventInbox;     // effProcessEvents pushes here (any thread), processReplacing takes them over at the start of its block

    // Transport
    double sampleRate = 44100.0;
    int lastPreparedSampleRate = 0;
    int lastPreparedBlockSize = 0;
    int maxBlockSize = 128;
    bool mainsOn = false;
    bool prepared = false; // true after the first successful prepare

    // Programs
    std::vector<synthyboy_mpc::ProgramEntry> programs;   // built once at start, never changed afterwards: no lock; program 0 is Init, program i the preset programs[i - 1]. currentProgram is always a preset or Init.
    int numPrograms() const noexcept { return static_cast<int> (programs.size()) + 1; }
    std::atomic<int> currentProgram {0};
    std::atomic<uint64_t> stateGeneration { 0 };
    // The "chunk wins" protection: the MPC saves the program number in the project
    // and may select that program again right after restoring the chunk; that selection
    // must not overwrite the restored (possibly edited) state.
    // Host order: loads program 0, restores the chunk (which arms protection), then
    // may re-select the saved program number. Disarmed by any effSetProgram or
    // parameter write; armed by effSetChunk when the chunk contains a valid program index.
    std::atomic<int> protectedProgram {-1};

    // "no program" state = the loaded chunk names a program this package does not have;
    // the sound is the chunk's, the host is given index 0, the saved name is shown
    // and saved again. Written by effSetProgram / effSetChunk and read by the program name calls and the chunk, which the host may make from different threads:
    // programMutex guards both, and is never taken by the audio thread (processReplacing, setParameter and getParameter do not look at them).
    mutable std::mutex programMutex;
    bool noProgram = false;
    std::string noProgramName;
    void setNoProgram (bool on, const std::string& name)
    {
        std::lock_guard<std::mutex> g (programMutex);
        noProgram = on;
        noProgramName = on ? name : std::string();
    }
    // The program name the host reads never carries a "modified" mark (removed by design; docs/dsp-knowledge/skin-host-behaviour.md, the program-change path). The host drops its own "*" when it is told to read the program name again
    // (audioMasterUpdateDisplay): programNameRefreshDue is set by a chunk restore (and the edges of a native list), and the display thread tells the host once. effSetProgram does not set it: the host
    // reads the whole parameter set and the program name again by itself after it (m-121, m-122), see the program epoch below.
    std::atomic<bool> programNameRefreshDue { false };

    // The program epoch: from effSetProgram's load until the overlay has bound the Q group of the new state and the display thread has polled everything that binding published, every request for the
    // host metadata refresh (audioMasterUpdateDisplay) that the display thread raises is the load's own effect, and the host re-reads all of it by itself after effSetProgram: such a request is discarded
    // (requestProxyNames, log "refreshSuppressed"). programLoadGen is raised by the load (QBindingRestore with programLoad, after the Q binding went unready and before the group is cleared), programLoadClosedGen by the
    // display thread (programEpochPoll) or by a chunk restore, whose refresh stays. Open = closed < gen. Nothing is raised or waited for by time.
    std::atomic<uint64_t> programLoadGen { 0 }, programLoadClosedGen { 0 };
    std::atomic<long long> programReturnMs { -1 };   // steadyMs() at the end of the latest effSetProgram (developer log only)
    uint64_t programEpochReadyGen = 0;               // display thread only: the epoch whose Q binding was seen ready at the end of the previous tick
    uint64_t programLoadDroppedGen = 0;              // display thread only: the epoch whose pending requests were dropped
    /** The slot whose instance the overlay shows (the test replaces it: there is no overlay thread in a host test). */
    std::function<int()> overlayShownSlot = [] { return synthyboy_mpc::overlay::Service::instance().shownSlot(); };
    bool programEpochOpen() const noexcept { return programLoadClosedGen.load (std::memory_order_acquire) < programLoadGen.load (std::memory_order_acquire); }
    void programEpochClose() noexcept
    {
        const uint64_t gen = programLoadGen.load (std::memory_order_acquire);
        uint64_t closed = programLoadClosedGen.load (std::memory_order_relaxed);
        while (closed < gen && ! programLoadClosedGen.compare_exchange_weak (closed, gen, std::memory_order_release, std::memory_order_relaxed))
        {}
    }

    // Chunk buffers: owned by the plugin instance, reused across effGetChunk calls. The host reads the chunk AFTER the call returned, and may ask from two threads (an autosave worker and the UI): every call fills
    // the next of kChunkBuffers buffers under chunkMutex, so the pointer one call returned stays valid while the next three calls are made. Never touched by the audio thread.
    static constexpr size_t kChunkBuffers = 4;
    std::mutex chunkMutex;
    std::vector<char> chunkBuffers[kChunkBuffers];
    size_t chunkNext = 0;

    // User content store (for resolving content references)
    std::unique_ptr<synthyboy::UserContentStore> contentStore;

    // Thread-safe parameter mirror (single source of truth for all threads)
    std::atomic<float> paramMirror[synthyboy::kMaxParams];
    std::atomic<float> paramUndo[synthyboy::kMaxParams];   // the value a parameter had before the host's last change of it (NaN: none): see writeRealParam

    // The host and the save see the desired masks; the old masks stay audible
    // while content is prepared. One word orders edits against both transitions.
    static constexpr int kMixerBits = synthyboy::kMixerStripCount;
    static constexpr int kMixerPairBits = 2 * kMixerBits;
    static constexpr uint32_t kMixerMask = (1u << kMixerBits) - 1u;
    static constexpr uint32_t kMixerPairMask = (1u << kMixerPairBits) - 1u;
    static constexpr uint64_t kMixerPending = 1ull << (2 * kMixerPairBits);
    static_assert (2 * kMixerPairBits < 64 && std::atomic<uint64_t>::is_always_lock_free, "lock-free mixer state");
    std::atomic<uint64_t> mixerState { 0 };

    static uint32_t mixerDesired (uint64_t state) noexcept { return static_cast<uint32_t> (state) & kMixerPairMask; }
    static uint32_t mixerAudible (uint64_t state) noexcept { return static_cast<uint32_t> (state >> kMixerPairBits) & kMixerPairMask; }

    bool mixerBit (int strip, bool solo) const noexcept
    {
        if (strip < 0 || strip >= kMixerBits)
            return false;
        return (mixerDesired (mixerState.load()) & (1u << (strip + (solo ? kMixerBits : 0)))) != 0;
    }

    /** Recheck the live generator power at the host write boundary, not the last painted skin or Q bank.
        Filter and FX bypass are signal-routing states, not disabled controls. */
    bool mixerStripEditable (int strip) const noexcept
    {
        const auto& p = synthyboy::MixerRouteParams::get();
        const int power = strip >= 0 && strip < 4 ? p.oscOn[strip] : strip == 4 ? p.noiseOn : -1;
        return power < 0 || paramMirror[power].load (std::memory_order_relaxed) >= 0.5f;
    }

    bool mixerParamEditable (int param, bool destinationOnly = false) const noexcept
    {
        if (param < 0 || static_cast<size_t> (param) >= synthyboy::paramCount())
            return true;
        const char* field = nullptr;
        const int strip = mixerGeneratorField (synthyboy::paramTable()[param].key, field);
        const bool destination = field != nullptr && std::strcmp (field, "destination") == 0;
        return strip < 0 || (! destination && (destinationOnly || ! mixerGeneratorLevelField (field)))
            || mixerStripEditable (strip);
    }

    bool mixerHostParamEditable (int param) const noexcept
    {
        return ! nativeMixerActive.load (std::memory_order_relaxed) || mixerParamEditable (param);
    }

    bool mixerDestinationEditable (int handle) const noexcept
    {
        // Direct destination lists are UI gestures even when their popup hides the Mixer markers.
        return mixerParamEditable (synthyboy_mpc::hostmap::internalToEngine (handle), true);
    }

    void captureMixer (synthyboy::ParamValues& values) const noexcept
    {
        const uint32_t bits = mixerDesired (mixerState.load());
        values.mixerMute = bits & kMixerMask;
        values.mixerSolo = bits >> kMixerBits;
    }

    void syncAudibleMixer() noexcept
    {
        if (! engine)
            return;
        uint32_t bits;
        do
        {
            bits = mixerAudible (mixerState.load());
            engine->setMixerMasks (bits & kMixerMask, bits >> kMixerBits);
        } while (mixerAudible (mixerState.load()) != bits);
    }

    void stageMixer (const synthyboy::ParamValues& values) noexcept
    {
        const uint32_t desired = (values.mixerMute & kMixerMask) | ((values.mixerSolo & kMixerMask) << kMixerBits);
        uint64_t previous = mixerState.load();
        while (! mixerState.compare_exchange_weak (previous,
            kMixerPending | (static_cast<uint64_t> (mixerAudible (previous)) << kMixerPairBits) | desired))
        {}
    }

    void publishMixer() noexcept
    {
        uint64_t previous = mixerState.load();
        uint64_t desired;
        do { desired = mixerDesired (previous); }
        while (! mixerState.compare_exchange_weak (previous, (desired << kMixerPairBits) | desired));
        syncAudibleMixer();
    }

    void setMixerBit (int strip, bool solo, bool enabled) noexcept
    {
        if (strip < 0 || strip >= kMixerBits)
            return;
        const uint64_t bit = 1u << (strip + (solo ? kMixerBits : 0));
        uint64_t previous = mixerState.load();
        uint64_t mask;
        do { mask = (previous & kMixerPending) ? bit : (bit << kMixerPairBits) | bit; }
        while (! mixerState.compare_exchange_weak (previous, enabled ? previous | mask : previous & ~mask));
        if ((previous & kMixerPending) == 0)
            syncAudibleMixer();
    }

    // Output stage: the make-up gain of the MPC shell (synthyboy::kMakeupGainDb, applied once in the constructor) and the look-ahead peak limiter behind it (the setting LIMIT, below).
    // Only the audio thread calls process(); prepare() runs with the engine's prepare (effMainsChanged, the host is not processing then).
    synthyboy_mpc::OutputStage outputStage;
    std::atomic<unsigned> soundOffRequests { 0 };
    // The output limiter is a shell setting saved as "mpcOutputLimiter". Its native Master handle reflects the actual stage state.
    // SYNTHYBOY_MPC_OUTPUT_LIMITER forces the stage state for tests (output_stage.h).
    std::atomic<bool> outputLimiter { synthyboy_mpc::kOutputLimiterDefaultOn };
    void applyOutputLimiter() noexcept
    {
        const int forced = synthyboy_mpc::outputLimiterForced();
        outputStage.setLimiter (forced >= 0 ? forced == 1 : outputLimiter.load (std::memory_order_relaxed));
        latencyDirty.store (true, std::memory_order_release);   // the look-ahead is part of the reported latency only while the limiter is on
    }
    void setOutputLimiter (bool on) noexcept
    {
        outputLimiter.store (on, std::memory_order_relaxed);
        applyOutputLimiter();
    }
    std::atomic<float> tierTrimDb { 0.0f };
    float tierGainDbNow() const noexcept
    {
        const bool isLow = synthyboy_mpc::profileInForce().profile == synthyboy_mpc::profileLow();
        const float trim = isLow ? tierTrimDb.load (std::memory_order_relaxed) : 0.0f;
        return synthyboy::kMakeupGainDb + trim;
    }
    void applyTierTrim() noexcept { outputStage.setGainDb (tierGainDbNow()); }
    // The trim of a preset load: staged here, taken at the engine's preset swap (renderAudioBlock), when the old output has faded to silence, so that the new preset's first note does not ride a ramp of the old trim.
    std::atomic<float> stagedGainDb { 0.0f };
    std::atomic<bool> gainStaged { false };
    uint32_t presetSwapsSeen = 0;   // audio thread
    void stageTierTrim() noexcept
    {
        stagedGainDb.store (tierGainDbNow(), std::memory_order_relaxed);
        gainStaged.store (true, std::memory_order_release);
    }
    // The latency the host is told (AEffect::initialDelay): the engine's (Bode's frequency shifter) plus the output limiter's look-ahead while it is on, in samples at the prepared
    // rate. Any thread may mark it stale (the switch, the audio thread when the engine's latency moved); the next dispatcher call that is not effProcessEvents (so never on the
    // audio thread) writes the field and sends audioMasterIOChanged (reportLatency in dispatch).
    std::atomic<bool> latencyDirty { false };
    std::atomic<int> latencyReported { 0 };
    int latencyNow() const noexcept { return (engine ? engine->latencySamples() : 0) + outputStage.latencySamples(); }

    // ---- the life of the instance towards the host ----
    // closing: effClose has begun. From that moment no thread of this instance calls the host (the gate below answers 0 at once), every loop of ours stops at its next look, and nothing new is started.
    // hostKnows: the host has called the dispatcher at least once, so it holds the AEffect pointer: a callback for an effect the host has not registered yet (before VSTPluginMain returned and the host
    // stored the pointer) never happens - the display thread waits for this flag before its first callback and keeps every report due.
    std::atomic<bool> closing { false };
    std::atomic<bool> hostKnows { false };

    /** The callback into the host, behind the two flags: what the display thread (and anyone) calls is `audioMaster (e, opcode, ...)` as before, but while the instance is closing or the host does not know it yet the call
        is not made and answers 0. The identification call of VSTPluginMain (audioMasterVersion) is made on the host's own thread before the pointer is returned: the only one that passes before hostKnows. */
    struct HostGate
    {
        audioMasterCallback raw = nullptr;
        const std::atomic<bool>* closingFlag = nullptr;
        const std::atomic<bool>* knowsFlag = nullptr;
        HostGate& operator= (audioMasterCallback cb) noexcept { raw = cb; return *this; }
        explicit operator bool() const noexcept { return raw != nullptr; }
        VstIntPtr operator() (AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt) const
        {
            if (raw == nullptr)
                return 0;
            if (opcode != audioMasterVersion && (closingFlag->load (std::memory_order_acquire) || ! knowsFlag->load (std::memory_order_acquire)))
                return 0;
            return raw (e, opcode, index, value, ptr, opt);
        }
    };
    HostGate audioMaster { nullptr, &closing, &hostKnows };   // the host's callback (transport queries, automation reports)
    synthyboy::TransportInfo transport { 120.0, 0.0, false };

    // What the overlay thread may ask of this instance: lock free reads of the parameter mirror and of the engine's readout.
    struct OverlayView final : synthyboy_mpc::overlay::IInstanceView
    {
        explicit OverlayView (PluginInstance& owner) : inst (owner) {}
        float param (int tableIndex) const noexcept override { return static_cast<unsigned> (tableIndex) < synthyboy::kMaxParams ? inst.paramMirror[tableIndex].load (std::memory_order_relaxed) : 0.0f; }
        uint64_t stateGeneration() const noexcept override { return inst.stateGeneration.load (std::memory_order_acquire); }
        bool live (synthyboy::LiveValues& out) const noexcept override
        {
            return inst.engine && inst.engine->copyReadout (out) && out.block != 0; // block 0: the engine wrote no values yet
        }
        bool takeClipFlag() noexcept override
        {
            return inst.engine ? inst.engine->takeClipFlag() : false;
        }
        bool fxBudgetStatus (synthyboy::FxBudgetStatus& out) const noexcept override { return inst.engine && inst.engine->fxBudgetStatus (out); }
        void requestMeters() noexcept override { if (inst.engine) inst.engine->requestMeters(); }
        bool nativeMixerCellsAvailable() const noexcept override { return true; }
        void setNativeMixerStereoMeter (int strip, const float* fields) noexcept override
        {
            if (strip < 0 || strip >= nativeui::kMixerStrips || fields == nullptr) return;
            for (int field = 0; field < nativeui::kMixerStereoFields; ++field)
                inst.nativeStereoMeters[field * nativeui::kMixerStrips + strip].store (
                    nativeui::meterValue (fields[field]), std::memory_order_relaxed);
            inst.nativeMetersDue.store (true, std::memory_order_release);
        }
        void setNativeMixerActive (bool active) noexcept override
        {
            if (inst.nativeMixerActive.exchange (active, std::memory_order_relaxed) != active)
                inst.markOverlayReportDue();
        }
        void setNativeEnvEditor (bool active, const nativeui::FxCell* fields) noexcept override { inst.nativeEnvEditor.publish (active ? 1 : 0, fields); }
        void suspendNativeEnvEditor() noexcept override { inst.nativeEnvEditor.suspend(); }
        void setNativeEnvTagCount (int shown) noexcept override
        {
            if (inst.nativeEnvTagCount.load (std::memory_order_relaxed) != shown)
                inst.nativeEnvTagCount.store (shown, std::memory_order_relaxed);
        }
        void setNativeEnvTargetCount (int count) noexcept override
        {
            if (inst.nativeEnvTargetCount.load (std::memory_order_relaxed) != count)
                inst.nativeEnvTargetCount.store (count, std::memory_order_relaxed);
        }
        bool takeNativeEnvField (int field, const nativeui::FxCell& expected, float& value) noexcept override
        {
            return inst.nativeEnvEditor.take (field, expected, value);
        }
        bool nativeLfoControls() const noexcept override { return true; }
        bool nativeLfoShapeEditor() const noexcept override { return true; }
        void setNativeLfoEditor (const nativeui::lfoeditor::State& state) noexcept override { inst.nativeLfoEditor.publish (state); }
        bool takeNativeLfoEditor (const nativeui::lfoeditor::State& state, int field, float& value) noexcept override
        {
            const bool taken = inst.nativeLfoEditor.take (state, field, value);
            if (taken && nativeui::lfoeditor::kFields[field].type == nativeui::lfoeditor::kAction)
                inst.nativeLfoEditorAcks[field] = true;
            return taken;
        }
        bool nativeLfoShapeDetails() const noexcept override { return true; }
        void setNativeLfoDetail (const nativeui::lfodetail::State& state) noexcept override { inst.nativeLfoDetail.publish (state); }
        bool takeNativeLfoDetail (const nativeui::lfodetail::State& state, int field, float& value) noexcept override
        {
            namespace n = nativeui::lfodetail;
            const bool taken = inst.nativeLfoDetail.take (state, field, value);
            if (taken && field != n::Target && field != n::Amount)
                inst.nativeLfoDetailAcks[field] = true;
            return taken;
        }
        bool nativeLfoPick() const noexcept override { return true; }
        void setNativeLfoPick (const nativeui::lfopick::State& state) noexcept override { inst.nativeLfoPick.publish (state); }
        bool takeNativeLfoPick (const nativeui::lfopick::State& state, int field, float& value) noexcept override
        {
            const bool taken = inst.nativeLfoPick.take (state, field, value);
            if (taken)
                inst.nativeLfoPickAcks[field] = true;
            return taken;
        }
        bool nativePlayEnvLfoControls() const noexcept override { return true; }
        uint64_t nativePlayEnvLfoRevision() const noexcept override { return inst.playEnvLfoRevision.load (std::memory_order_acquire); }
        void setNativePlayEnvLfo (const nativeui::playenvlfo::State& state) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.playPresentationMutex);
            if (state.context.view != nativeui::playenvlfo::Hidden && (state.context.preset != stateGeneration() || state.context.selection != nativePlayEnvLfoRevision()))
                return;
            inst.nativePlayEnvLfo.publish (state);
        }
        void suspendNativePlayEnvLfo() noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.playPresentationMutex);
            inst.nativePlayEnvLfo.suspend();
        }
        bool takeNativePlayEnvLfo (const nativeui::playenvlfo::State& state, int field, float& value) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.playPresentationMutex);
            return inst.nativePlayEnvLfo.take (state, field, value);
        }
        /** The list panel covers the page's left marker, and the page then leaves its tab and withdraws its state. The list of an LFO field (choiceItems, and the check before a row is applied)
            and the write of the chosen row need that state: a withdrawal that comes while a list is open or was just requested is held (nativeLfoPoll withdraws it after the list closed). */
        void setNativeLfoState (const nativeui::lfo::ViewState& state) noexcept override
        {
            if (state.layout == 0 && inst.choiceListHeld())
            {
                inst.nativeLfoRetireDue.store (true, std::memory_order_release);
                return;
            }
            inst.nativeLfoRetireDue.store (false, std::memory_order_release);
            inst.nativeLfo.publish (state);
        }
        bool takeNativeLfo (const nativeui::lfo::ViewState& wanted, int field, float& value) noexcept override
        {
            return inst.nativeLfo.take (wanted, field, value);
        }
        // The overlay thread publishes the FX banks; prepareFxPresentation() (program / chunk restore) publishes them from another thread: one writer at a time.
        void setNativeFxCells (int layout, const nativeui::FxCell* cells) noexcept override
        {
            std::lock_guard<std::recursive_mutex> guard (inst.fxPresentationMutex);
            inst.nativeFxCells.publish (layout, cells, ! inst.fxPublishReadOnly);
        }
        bool takeNativeFxCell (int slot, const nativeui::FxCell& expected, float& value) noexcept override
        {
            return inst.nativeFxCells.take (slot, expected, value);
        }
        void setNativeFxChoices (const nativeui::ChoiceSlot* choices, int count) noexcept override
        {
            std::lock_guard<std::recursive_mutex> guard (inst.fxPresentationMutex);
            inst.nativeFxChoices.publish (choices, count, ! inst.fxPublishReadOnly);
        }
        bool takeNativeFxChoice (int index, const nativeui::ChoiceSlot& expected, float& value) noexcept override
        {
            return inst.nativeFxChoices.take (index, expected, value);
        }
        void setNativeFxHeader (const nativeui::fxheader::State& state) noexcept override
        {
            std::lock_guard<std::recursive_mutex> guard (inst.fxPresentationMutex);
            inst.nativeFxHeader.publish (state, inst.stateGeneration.load (std::memory_order_acquire), ! inst.fxPublishReadOnly);
        }
        bool takeNativeFxHeader (int field, const nativeui::fxheader::State& state, float& value) noexcept override
        {
            return inst.nativeFxHeader.take (field, state, value);
        }
        void setNativeFxChain (const nativeui::fxchain::State& state) noexcept override
        {
            std::lock_guard<std::recursive_mutex> guard (inst.fxPresentationMutex);
            inst.nativeFxChain.publish (state, inst.stateGeneration.load (std::memory_order_acquire), ! inst.fxPublishReadOnly);
        }
        bool takeNativeFxChain (int field, const nativeui::fxchain::State& state, float& value) noexcept override
        {
            return inst.nativeFxChain.take (field, state, value);
        }
        void setNativeFxCpu (uint32_t bits) noexcept override
        {
            inst.nativeFxCpu.publish (bits);
        }
        void setNativeOscWaveViewShown (bool shown) noexcept override
        {
            inst.nativeOscWaveViewShown.store (shown, std::memory_order_release);
        }
        void setNativeFxBands (const nativeui::fxbands::State& state) noexcept override
        {
            std::lock_guard<std::recursive_mutex> guard (inst.fxPresentationMutex);
            inst.nativeFxBands.publish (state, inst.stateGeneration.load (std::memory_order_acquire), ! inst.fxPublishReadOnly);
        }
        bool takeNativeFxBands (int handle, const nativeui::fxbands::State& state, float& value) noexcept override
        {
            return inst.nativeFxBands.take (handle, state, value);
        }
        /** The FX tab was left (page-load pattern rule 6): every FX bank keeps its display values and labels readable, nothing is written until the next publish. */
        void suspendNativeFx() noexcept override
        {
            std::lock_guard<std::recursive_mutex> guard (inst.fxPresentationMutex);
            inst.nativeFxCells.suspend();
            inst.nativeFxChoices.suspend();
            inst.nativeFxHeader.suspend();
            inst.nativeFxChain.suspend();
            inst.nativeFxBands.suspend();
        }
        void setNativeFilterControls (int view, const nativeui::FxCell* cells, const float* fields, const int* indicators) noexcept override
        {
            if (view == 0 && inst.choiceListHeld())
            {
                inst.nativeFilterRetireDue.store (true, std::memory_order_release);
                return;
            }
            inst.nativeFilterRetireDue.store (false, std::memory_order_release);
            for (int i = 0; i < nativeui::kFilterCurveStateValues; ++i)
                inst.nativeFilterCurve[i].store (fields != nullptr ? fields[i] : 0.0f, std::memory_order_relaxed);
            for (int i = 0; i < nativeui::kFilterIndicators; ++i)
                inst.nativeFilterIndicators[i].store (indicators != nullptr ? indicators[i] : 0, std::memory_order_relaxed);
            inst.nativeFilter.publish (view, cells);
        }
        bool takeNativeFilterSlot (int slot, const nativeui::FxCell& expected, float& value) noexcept override
        {
            return inst.nativeFilter.take (slot, expected, value);
        }
        bool nativePzToolbarSupported() const noexcept override { return true; }
        void setNativePzToolbar (int filter, int availability) noexcept override
        {
            const auto preset = inst.stateGeneration.load (std::memory_order_acquire);
            if (preset != inst.nativePzToolbarPreset.load (std::memory_order_relaxed))
                inst.nativePzActions.invalidate();
            nativeui::FxCell bindings[nativeui::kPzActionSlots] {};
            if (filter >= 1 && filter <= 2)
                for (int action = nativeui::pz::Back; action <= nativeui::pz::Apply; ++action)
                    bindings[2 * (action - 1) + filter - 1] = {filter, action, nativeui::kFxToggle};
            inst.nativePzActions.publish (filter, bindings);
            inst.nativePzToolbarPreset.store (preset, std::memory_order_release);
            inst.nativePzPresentation.store (filter | (availability << 2), std::memory_order_release);
        }
        bool takeNativePzAction (int filter, int& action) noexcept override
        {
            if (inst.nativePzToolbarPreset.load (std::memory_order_acquire) != inst.stateGeneration.load (std::memory_order_acquire))
                return false;
            for (int command = nativeui::pz::Back; command <= nativeui::pz::Apply; ++command)
            {
                const int slot = 2 * (command - 1) + filter - 1;
                float value;
                if (inst.nativePzActions.take (slot, {filter, command, nativeui::kFxToggle}, value))
                {
                    inst.nativePzAcks[slot] = true;
                    action = command;
                    return true;
                }
            }
            return false;
        }
        void setNativeOscState (const nativeui::osc::ViewState& state) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            if (state.source != 0 && state.preset != stateGeneration())
                return;
            inst.nativeOsc.publish (state);
        }
        bool takeNativeOsc (const nativeui::osc::ViewState& state, int field, int& choice) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            return inst.nativeOsc.take (state, field, choice);
        }
        bool nativeOscSettingsSupported() const noexcept override { return true; }
        void setNativeOscSettings (int source, int view, const nativeui::FxCell* fields) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            inst.nativeOscSettings.publish (source, view, fields);
        }
        bool takeNativeOscSetting (int field, const nativeui::FxCell& expected, float& value) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            if (! inst.nativeOscSettings.take (field, expected, value))
                return false;
            if (nativeui::osc::settingsAction (expected.kind))
                inst.nativeOscSettingAcks[field] = true;
            return true;
        }
        void setNativeOscAbcState (int warpMask, const char* label) override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            inst.publishOscAbcState (warpMask, label);
        }
        bool nativeOscDetailSupported() const noexcept override { return true; }
        void setNativeOscDetail (const nativeui::oscdetail::State& state) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            if (state.frame != nativeui::oscdetail::Hidden && state.preset != stateGeneration())
                return;
            inst.nativeOscDetail.publish (state);
        }
        void setNativeOscDetailMenu (int menu) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            inst.nativeOscDetail.setMenu (menu);
        }
        bool takeNativeOscDetail (const nativeui::oscdetail::State& state, int field, float& value) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            if (! inst.nativeOscDetail.take (state, field, value))
                return false;
            if (field >= nativeui::oscdetail::kCells || state.fields[field].kind == nativeui::oscdetail::Action)
                inst.nativeOscDetailAcks[field] = true;
            return true;
        }
        void suspendNativeOsc() noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            inst.nativeOsc.suspend();
            inst.nativeOscSettings.suspend();
            inst.nativeOscDetail.suspend();
            inst.oscSnapInput.bind (-1);
        }
        void suspendNativeOscRoot (const nativeui::osc::ViewState& view, nativeui::osc::SettingsView settingsView,
                                   const nativeui::FxCell* settingsFields, int warpMask, const char* sourceLabel,
                                   const nativeui::oscdetail::State& detail) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.oscPresentationMutex);
            if (view.preset != stateGeneration())
                return;
            const bool sourceChanged = inst.nativeOscSettings.source() != view.source;
            inst.nativeOsc.publish (view, false);
            inst.nativeOscSettings.publish (view.source, settingsView, settingsFields, false);
            if (settingsView >= nativeui::osc::SettingsWavetable || settingsView == nativeui::osc::SettingsNoiseSample)
                inst.publishOscAbcState (warpMask, sourceLabel);
            inst.nativeOscDetail.publish (detail, false);
            if (sourceChanged)
            {
                inst.preparedOscTabDue.store (true, std::memory_order_release);
                inst.preparedOscSettingsDue.store (true, std::memory_order_release);
                inst.preparedOscDetailDue.store (true, std::memory_order_release);
            }
        }
        void setNativeMasterView (nativeui::master::View view) noexcept override
        {
            publishMasterView (view, view);
        }
        void leaveNativeMasterView (nativeui::master::View returnPanel) noexcept override
        {
            // The host owns tab visibility. Keep its next panel ready while disarming hidden inputs.
            publishMasterView (nativeui::master::Hidden, returnPanel);
        }
        void publishMasterView (nativeui::master::View view, nativeui::master::View skinPanel) noexcept
        {
            const auto preset = inst.stateGeneration.load (std::memory_order_acquire);
            if (view != nativeui::master::Tuning || preset != inst.nativeMasterViewPreset.load (std::memory_order_relaxed))
                inst.scaleInput.store (ScaleInputHidden);
            if (view == nativeui::master::Tuning)
            {
                int hidden = ScaleInputHidden;
                inst.scaleInput.compare_exchange_strong (hidden, ScaleInputOff);
            }
            inst.nativeMasterViewPreset.store (preset, std::memory_order_release);
            inst.nativeMasterSkinPanel.store (skinPanel, std::memory_order_relaxed);
            inst.nativeMasterView.store (view, std::memory_order_relaxed);
            if (view != nativeui::master::Main)
                inst.nativeMasterClearPending.store (false, std::memory_order_relaxed);
        }
        bool masterScaleInputActive() const noexcept override { return inst.scaleInput.load() >= ScaleInputArmed; }
        int takeMasterScaleRoot() noexcept override
        {
            int root = inst.scaleInput.load();
            if (root >= 0 && inst.nativeMasterViewPreset.load() == inst.stateGeneration.load()
                && inst.scaleInput.compare_exchange_strong (root, ScaleInputArmed))
                return root;
            return -1;
        }
        bool takeNativeMasterClipClear() noexcept override
        {
            return inst.nativeMasterClearPending.exchange (false, std::memory_order_relaxed);
        }
        void setNativeMasterOutput (const nativeui::master::OutputReadout& state) noexcept override
        {
            namespace m = nativeui::master;
            auto* const value = inst.nativeMasterValues;
            const int polyphony = std::clamp (state.polyphony, 1, m::kVoiceCountLimit);
            const int voices = std::clamp (state.activeVoices, 0, m::kVoiceCountLimit);
            inst.nativeMasterPolyphony.store (polyphony, std::memory_order_relaxed);
            value[m::PeakL].store (nativeui::meterValue (state.peakL), std::memory_order_relaxed);
            value[m::PeakR].store (nativeui::meterValue (state.peakR), std::memory_order_relaxed);
            value[m::HoldL].store (nativeui::meterValue (state.holdL), std::memory_order_relaxed);
            value[m::HoldR].store (nativeui::meterValue (state.holdR), std::memory_order_relaxed);
            value[m::VoiceRatio].store (nativeui::meterValue (static_cast<float> (voices) / polyphony), std::memory_order_relaxed);
            value[m::VoiceCount].store (static_cast<float> (voices) / m::kVoiceCountLimit, std::memory_order_relaxed);
            value[m::Clip].store (state.clipped ? 1.0f : 0.0f, std::memory_order_relaxed);
        }
        bool nativeMacroTargetsSupported() const noexcept override { return true; }
        void publishNativeMacroTargets (bool visible) noexcept override
        {
            const auto preset = stateGeneration();
            if (inst.nativeMacroTargetPreset.load (std::memory_order_relaxed) != preset)
                inst.nativeMacroTargets.invalidate();
            nativeui::FxCell cells[nativeui::kMacroTargetCount];
            for (int i = 0; i < nativeui::kMacroTargetCount; ++i)
                cells[i] = { i, i, nativeui::kFxDial };
            inst.nativeMacroTargets.publish (visible ? 1 : 0, cells);
            inst.nativeMacroTargetPreset.store (preset, std::memory_order_release);
        }
        int takeNativeMacroTarget() noexcept override
        {
            if (inst.nativeMacroTargetPreset.load (std::memory_order_acquire) != stateGeneration())
                return -1;
            for (int i = 0; i < nativeui::kMacroTargetCount; ++i)
            {
                float value;
                if (inst.nativeMacroTargets.take (i, { i, i, nativeui::kFxDial }, value))
                {
                    inst.nativeMacroTargetAck = i;
                    return i;
                }
            }
            return -1;
        }
        bool nativeModTargetsSupported() const noexcept override { return true; }
        void publishNativeModTargets (const nativeui::targets::State& state) noexcept override
        {
            inst.nativeModTargets.publish (state);
        }
        void hideNativeModTargets (const void* presenter) noexcept override { inst.nativeModTargets.hide (presenter); }
        bool takeNativeModTarget (const nativeui::targets::State& state, int slot, float& value) noexcept override
        {
            if (! inst.nativeModTargets.take (state, slot, value))
                return false;
            inst.nativeModTargetAcks[slot] = true;
            if (slot == nativeui::targets::Page && value < 0.5f)
                inst.nativeModTargetAcks[nativeui::targets::kPrevPage] = true;   // the Previous handle was pressed: its value returns to 0
            return true;
        }
        void setNativeModMatrix (int view, const nativeui::FxCell* fields, const int* rows) noexcept override
        {
            for (int row = 0; row < nativeui::mod::kRows; ++row)
                inst.nativeModRows[row].store (rows != nullptr ? rows[row] : 0, std::memory_order_relaxed);
            inst.nativeMod.publish (view, fields);
        }
        bool takeNativeModField (int field, const nativeui::FxCell& expected, float& value) noexcept override
        {
            return inst.nativeMod.take (field, expected, value);
        }
        void suspendNativeMod() noexcept override
        {
            inst.nativeMod.suspend();
            inst.nativeModNavigation.suspend();
            inst.nativeModDetailNavigation.suspend();
            inst.nativeMod.renewInputRevisions();
            inst.nativeModNavigation.renewInputRevisions();
            inst.nativeModDetailNavigation.renewInputRevisions();
        }
        void setNativeModLive (const bool* on) noexcept override
        {
            for (int row = 0; row < nativeui::mod::kRows; ++row)
                inst.nativeModLive[row].store (on != nullptr && on[row] ? 1 : 0, std::memory_order_relaxed);
        }
        void setNativeModNavigation (int mode, int source, int destination, const nativeui::FxCell* fields) noexcept override
        {
            inst.nativeModSourceGroup.store (source, std::memory_order_relaxed);
            inst.nativeModDestinationGroup.store (destination, std::memory_order_relaxed);
            inst.nativeModNavigation.publish (mode, fields);
        }
        bool takeNativeModNavigation (int field, const nativeui::FxCell& expected, float& value) noexcept override
        {
            return inst.nativeModNavigation.take (field, expected, value);
        }
        void setNativeModDetailNavigation (const nativeui::FxCell* fields) noexcept override
        {
            inst.nativeModDetailNavigation.publish (fields != nullptr ? 1 : 0, fields);
        }
        bool takeNativeModDetailNavigation (int field, const nativeui::FxCell& expected, float& value) noexcept override
        {
            return inst.nativeModDetailNavigation.take (field, expected, value);
        }
        void setNativeModBoard (int gate, const nativeui::FxCell* fields) noexcept override
        {
            const std::lock_guard<std::mutex> owner (inst.choiceListMutex);
            if (inst.choiceListOpen.load (std::memory_order_relaxed))
                return;   // a native choice list owns the cells (choiceListPoll); the page publishes again after it closed
            const auto preset = stateGeneration();
            const bool newPreset = inst.nativeModBoardPreset.load (std::memory_order_relaxed) != preset;
            if (gate == 0 && inst.nativeModBoard.layout() == 0 && ! newPreset)
                return;
            if (newPreset)
                inst.nativeModBoard.invalidate();
            const bool layoutChanged = inst.nativeModBoard.layout() != gate;
            inst.nativeModBoard.publish (gate, fields);
            inst.nativeModBoardPreset.store (preset, std::memory_order_release);
            inst.nativeModBoardDue.store (true, std::memory_order_release);
            if (layoutChanged)
                inst.displayWake.wake();
        }
        bool takeNativeModBoard (int field, const nativeui::FxCell& expected, float& value) noexcept override
        {
            const std::lock_guard<std::mutex> owner (inst.choiceListMutex);
            return ! inst.choiceListOpen.load (std::memory_order_relaxed)
                && inst.nativeModBoardPreset.load (std::memory_order_acquire) == stateGeneration()
                && inst.nativeModBoard.take (field, expected, value);
        }
        void setNativeText (int line, const char* text) noexcept override { inst.nativeText.set (line, text); }
        void setNativeMacroText (int line, const char* text) noexcept override { inst.nativeMacroText.set (line, text); }
        void setNativeMacroSubpage (bool open) noexcept override { inst.nativeMacroSubpage.store (open ? 1.0f : 0.0f, std::memory_order_relaxed); }
        void setNativeTextEntry (int context, const char* title, const char* text) noexcept override
        {
            inst.nativeTextEntryContext.store (context, std::memory_order_relaxed);
            inst.nativeTextEntryLines.set (0, context != 0 ? title : "");
            inst.nativeTextEntryLines.set (1, context != 0 ? text : "");
        }
        int takeNativeTextKey() noexcept override { return inst.nativeTextKeys.take(); }
        int takePlayListRequest() noexcept override { return inst.playListPort.take (nativeui::choicelist::ChoiceList::PlayNone); }
        bool nativeChoiceListOpen() const noexcept override { return inst.choiceListOpen.load (std::memory_order_acquire); }
        /** The choice list lines of the overlay status file: read them after one tap (the writes seen, the request taken, what choiceItems said, why the list closed, the LFO page state). */
        void diagnostics (std::string& out) const override
        {
            const char* const* const reasons = synthyboy_mpc::listcontainer::kReasonNames;
            char title[sizeof inst.choiceDiagTitle];
            {
                const std::lock_guard<std::mutex> diag (inst.choiceDiagMutex);
                std::memcpy (title, inst.choiceDiagTitle, sizeof title);
            }
            title[sizeof title - 1] = '\0';
            const int items = inst.choiceDiagItems.load (std::memory_order_acquire);
            const int reason = std::clamp (inst.choiceDiagCloseReason.load (std::memory_order_acquire), 0, 6);
            char line[512];
            std::snprintf (line, sizeof line,
                           "choice_list_requests: %lu\nchoice_list_last_write: slot %d\nchoice_list_taken: %lu\nchoice_list_last_request: slot %d handle %d\n"
                           "choice_list_last_items: %s count %d title %s\nchoice_list_last_close_reason: %s\nchoice_list_open: %d\nlfo_publication: %llx\n",
                           inst.choiceDiagWrites.load (std::memory_order_relaxed), inst.choiceDiagWriteSlot.load (std::memory_order_relaxed),
                           inst.choiceDiagTaken.load (std::memory_order_relaxed), inst.choiceDiagSlot.load (std::memory_order_relaxed), inst.choiceDiagHandle.load (std::memory_order_relaxed),
                           items < 0 ? "never" : items != 0 ? "true" : "false", inst.choiceDiagCount.load (std::memory_order_relaxed), title,
                           reasons[reason], inst.choiceListOpen.load (std::memory_order_acquire) ? 1 : 0,
                           static_cast<unsigned long long> (inst.nativeLfo.publication()));
            out += line;
            std::snprintf (line, sizeof line, "list: %s\nlist_opened_ms: %lld\nlist_closed_ms: %lld\n",
                           inst.listUp.load (std::memory_order_acquire) ? "open" : "closed",
                           inst.listOpenedMs.load (std::memory_order_acquire), inst.listClosedMs.load (std::memory_order_acquire));
            out += line;
            const auto label = std::atomic_load (&inst.nativeOscSourceLabel);
            inst.oscSourceLabelNotice.describe (out, "osc_source_label", label ? label->c_str() : "");
            const auto playName = std::atomic_load (&inst.nativePlayOscSourceName);
            inst.playOscLabel.describe (out, "play_osc_source_label", playName ? playName->c_str() : "");
        }
        bool nativeScreenListOpen() const noexcept override
        {
            return (! inst.choiceListOpen.load (std::memory_order_acquire) && inst.nativeModBoard.layout() == 2)
                || inst.screenListRequested.load (std::memory_order_acquire)
                || (inst.choiceListKeepsEditor.load (std::memory_order_acquire) && inst.choiceListHeld());
        }
        bool nativeScreenListRequested() const noexcept override { return inst.screenListRequested.load (std::memory_order_acquire); }
        void clearNativeScreenListRequested() noexcept override { inst.screenListRequested.store (false, std::memory_order_release); }
        void nativeScreenShown (int view) noexcept override
        {
            inst.nativeScreen.store (view, std::memory_order_release);
            inst.nativeOverlayReporting.store (true, std::memory_order_release);
        }
        void clearNativeTextKeys() noexcept override { inst.nativeTextKeys.clear(); }
        void setNativeListText (const nativeui::nativetext::ListPage* page) noexcept override
        {
            const std::lock_guard<std::mutex> owner (inst.choiceListMutex);
            if (inst.choiceListOpen.load (std::memory_order_relaxed))
                return;   // a native choice list owns the names
            if (page != nullptr)
                inst.nativeListText.set (*page);
            else
                inst.nativeListText.clear();
            inst.nativeModBoardDue.store (true, std::memory_order_release);
        }
        void setNativeListState (const nativeui::liststate::State& state) noexcept override
        {
            const std::lock_guard<std::mutex> owner (inst.choiceListMutex);
            if (inst.choiceListOpen.load (std::memory_order_relaxed))
                return;   // a native choice list owns the flags (ChoiceList::publishSession)
            inst.publishListState (state);
        }
        void setNativeNoteMask (bool shown, const nativeui::FxCell* fields) noexcept override
        {
            const auto preset = stateGeneration();
            const bool newPreset = inst.nativeNoteMaskPreset.load (std::memory_order_relaxed) != preset;
            if (! shown && inst.nativeNoteMask.layout() == 0 && ! newPreset)
                return;
            if (newPreset)
                inst.nativeNoteMask.invalidate();
            inst.nativeNoteMask.publish (shown ? 1 : 0, fields);
            inst.nativeNoteMaskPreset.store (preset, std::memory_order_release);
            inst.nativeNoteMaskDue.store (true, std::memory_order_release);
        }
        void bindOscSnapInput (int target) noexcept override { inst.oscSnapInput.bind (target); }
        void armOscSnapInput (int target, bool armed) noexcept override { inst.oscSnapInput.arm (target, armed); }
        uint16_t takeOscSnapInput (int target) noexcept override { return inst.oscSnapInput.take (target); }
        bool takeNativeNoteMask (int field, const nativeui::FxCell& expected, float& value) noexcept override
        {
            return inst.nativeNoteMaskPreset.load (std::memory_order_acquire) == stateGeneration()
                && inst.nativeNoteMask.take (field, expected, value);
        }
        bool nativeVoiceSequenceControls() const noexcept override { return true; }
        void setNativeVoiceState (const nativeui::voice::ViewState& state) noexcept override { inst.nativeVoice.publish (state); }
        bool takeNativeVoice (const nativeui::voice::ViewState& state, int field, float& value) noexcept override
        {
            return inst.nativeVoice.take (state, field, value);
        }
        double bpm() const noexcept override { return inst.overlayBpm.load (std::memory_order_relaxed); }
        bool tablesLoading() const noexcept override { return (inst.engine && inst.engine->contentPending()) || inst.wtLoading.load (std::memory_order_relaxed); }   // a built-in table in the making, or a wavetable file the display thread is loading
        bool nativePlayOscControls() const noexcept override { return true; }
        uint64_t playOscSelectionRevision() const noexcept override { return inst.playOscSelectionRev.load (std::memory_order_acquire); }
        void setNativePlayOsc (const nativeui::playoscui::State& state, const char* sourceName) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.playPresentationMutex);
            if (state.source != 0 && (state.preset != stateGeneration() || state.selection != playOscSelectionRevision()))
                return;
            inst.nativePlayOsc.publish (state);
            if (state.source == 0)
                return;   // Hidden controls have no new caption to publish.
            const auto old = std::atomic_load (&inst.nativePlayOscSourceName);
            if ((old == nullptr || *old != sourceName) && (old != nullptr || sourceName[0] != '\0'))
            {
                std::atomic_store (&inst.nativePlayOscSourceName, sourceName[0] != '\0'
                                   ? std::make_shared<const std::string> (sourceName) : std::shared_ptr<const std::string> {});
                inst.playOscLabel.note();
            }
        }
        void suspendNativePlayOsc() noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.playPresentationMutex);
            inst.nativePlayOsc.suspend();
        }
        bool takeNativePlayOsc (const nativeui::playoscui::State& state, int field, float& value) noexcept override
        {
            std::lock_guard<std::mutex> guard (inst.playPresentationMutex);
            return inst.nativePlayOsc.take (state, field, value);
        }
        int playSelection (int group) const noexcept override { return group >= 0 && group < synthyboy_mpc::play::kGroups ? inst.playSel[group].load (std::memory_order_relaxed) : 1; }
        void setQGroup (const int* targets, int n) noexcept override { inst.qBank.setGroup (targets, n); }
        uint64_t qBindingRevision() const noexcept override { return inst.qBindingState.load (std::memory_order_acquire); }
        void finishQBindingUpdate (uint64_t revision) noexcept override
        {
            if ((revision & kQRestoreCountMask) != 0)
                return;
            auto ready = inst.qReadyRevision.load (std::memory_order_relaxed);
            while (ready != revision && revision == qBindingRevision()
                   && ! inst.qReadyRevision.compare_exchange_weak (ready, revision, std::memory_order_release, std::memory_order_relaxed))
            {}
        }
        void writeParam (int tableIndex, float normalised) noexcept override { inst.uiWrite (tableIndex, normalised); }
        void beginParamEdit (int tableIndex) noexcept override { inst.uiBeginEdit (tableIndex); }
        void endParamEdit (int tableIndex) noexcept override { inst.uiEndEdit (tableIndex); }
        int lastPlayed (int which) const noexcept override { return which == 1 ? inst.lastNoteOnKey.load (std::memory_order_relaxed) : (which == 0 ? inst.lastNoteOnVelocity.load (std::memory_order_relaxed) : -1); }
        int tabView (int what) const noexcept override { return what >= 0 && what < synthyboy_mpc::tabview::kFields ? inst.tabViewState[what].load (std::memory_order_relaxed) : 0; }
        void setTabView (int what, int value) noexcept override
        {
            if (what < 0 || what >= synthyboy_mpc::tabview::kFields)
                return;
            const int next = std::clamp (value, 0, synthyboy_mpc::tabview::kMax[what]);
            if (inst.tabViewState[what].exchange (next, std::memory_order_relaxed) != next && what == kTabViewRnd)
                inst.playEnvLfoRevision.fetch_add (1, std::memory_order_release);
        }
        void setPlaySelection (int group, int instance) noexcept override { if (group >= 0 && group < synthyboy_mpc::play::kGroups) inst.playSetSelector (group, instance); }
        int playLastSelector() const noexcept override { return inst.playLastSel.load (std::memory_order_relaxed); }
        void setUiFullOpen (bool open) noexcept override
        {
            if (inst.uiFullOpen.exchange (open, std::memory_order_relaxed) != open)
                inst.markOverlayReportDue();   // the display thread reports the frame at once
        }
        void requestExternalCatalog(int track,const std::string& target) override {inst.externalMatrix.request(track,target);inst.displayWake.wake();}
        std::shared_ptr<const synthyboy_mpc::BridgeCatalog> externalCatalog() const override {return inst.externalMatrix.catalog();}
        void setExternalTarget(const synthyboy::ContentExternalTarget& target,unsigned project) override
        {inst.externalMatrix.edit({target,project,inst.stateGeneration.load(std::memory_order_acquire)});inst.displayWake.wake();}
        bool modSlotResetPending (int slot) const override
        { return inst.externalMatrix.resetPending(slot,stateGeneration()); }
        void resetModSlotContent (int slot) override
        {
            synthyboy::ContentExternalTarget empty;
            empty.slot = slot;
            inst.externalMatrix.edit({empty,0,stateGeneration(),true});
            inst.displayWake.wake();
        }
        synthyboy::ContentExternalTarget externalTarget (int slot) const override
        {
            return inst.externalMatrix.pendingTarget(slot,stateGeneration(),[&] { return IInstanceView::externalTarget(slot); });
        }
        bool externalModActive (int slot) const noexcept override { return inst.externalMatrix.modActive (slot); }
        bool externalArmed(int slot) const noexcept override {return !inst.externalMatrix.slotPending(slot,stateGeneration())&&inst.externalMatrix.armed(slot);}
        synthyboy_mpc::ExternalBlock externalBlocked(int slot) const noexcept override {return inst.externalMatrix.blocked(slot);}
        uint64_t requestClipShape() override {return inst.clipShapeImport.request();}
        uint64_t previewClipWrite(std::vector<synthyboy::ContentClipNote> notes) override {return inst.clipShapeImport.preview(std::move(notes));}
        uint64_t confirmClipWrite(uint64_t ticket) override {return inst.clipShapeImport.write(ticket);}
        void cancelClipPreview() override {inst.clipShapeImport.cancelPreview();}
        std::shared_ptr<const synthyboy_mpc::ClipShapeResult> clipShapeResult() override {return inst.clipShapeImport.result();}
        std::shared_ptr<const synthyboy::StateContent> content() const override { const auto p = std::atomic_load (&inst.overlayContent); return p ? p->state : nullptr; }
        synthyboy_mpc::overlay::OscContentSnapshot oscContent() const override
        {
            const auto p = std::atomic_load (&inst.overlayContent);
            return p ? *p : synthyboy_mpc::overlay::OscContentSnapshot {};
        }
        const synthyboy::IContentStore* contentStore() const noexcept override { return inst.contentStore.get(); }
        void contentRoots (std::vector<ContentRoot>& out) const override { inst.contentRootsOf (out); }
        void requestContent (int osc, int kind, const std::string& path) override { inst.requestContentLoad (osc, kind, path); }
        int contentLoad (std::string* message) const override { return inst.contentLoadState (message); }
        void wavetableSources (synthyboy::CatalogueSources& out) const override { inst.wavetableSourcesOf (out); }
        void requestWavetable (int osc, const synthyboy::ContentFileRef& ref) override { inst.requestWavetableLoad (osc, ref); }
        void cancelWavetable (int osc) override { inst.cancelWavetableLoad (osc); }
        int takeWavetableSteps (int osc) noexcept override { return osc >= 1 && osc <= 4 ? inst.wtStepMail[osc - 1].exchange (0, std::memory_order_relaxed) : 0; }
        void setLfoShape (int lfo, const synthyboy::ContentLfoShape& shape, bool final = true) override { inst.requestLfoShape (lfo, shape, final); }
        void setScalarCurve (int which, const std::vector<synthyboy::ContentPoint>& points, bool final = true) override { inst.requestScalarCurve (which, points, final); }
        void setFilterCurve (int filter, const std::vector<synthyboy::ContentFilterCurvePoint>& points, uint64_t generation, bool final = true) override
        {
            if (filter >= 1 && filter <= 2 && final)
                inst.filterCurveFinalDue[filter - 1].store (true, std::memory_order_release);
            inst.filterCurveEdits.post (filter, points, generation);
        }
        void setMacroName (int macro, const std::string& name, uint64_t generation) override
        {
            inst.macroNameQueue.post (macro, name, generation);
        }
        bool outputLimiter (bool& on) const noexcept override
        {
            on = inst.outputStage.limiter();   // what the stage runs (the setting, or the state the environment forces)
            return true;
        }
        void setOutputLimiter (bool on) noexcept override
        {
            inst.setOutputLimiter (on);
        }
        bool padPressure (bool& on, float& percent) const noexcept override
        {
            on = inst.padPressure.load (std::memory_order_relaxed);
            percent = inst.padPressureAmount.load (std::memory_order_relaxed);
            return true;
        }
        void setPadPressure (bool on, float percent) noexcept override
        {
            inst.padPressure.store (on, std::memory_order_relaxed);
            inst.padPressureAmount.store (std::min (std::max (percent, 0.0f), 100.0f), std::memory_order_relaxed);
            inst.updateEnginePadPressure();
        }
        unsigned missingContent() const noexcept override { return inst.engine != nullptr ? inst.engine->missingContent() : 0u; }
        void voiceStatus (std::string& out) const override
        {
            synthyboy::VoiceStats s;
            if (inst.engine == nullptr || ! inst.engine->voiceStats (s))
                return;
            char b[480];
            std::snprintf (b, sizeof b, "voices_active: %d\nvoices_released: %d\nvoices_sustaining: %d\nheld_keys: %d\nheld_lowest: %d\nheld_highest: %d\norphan_voices: %d\nnote_ons: %u\nnote_offs: %u\nnote_offs_unmatched: %u\nvoices_stolen: %u\nsustain_pedal: %d\nsound_off_requests: %u\nmissing_content: %u\n",
                           s.active, s.released, s.sustaining, s.heldKeys, s.lowestHeld, s.highestHeld, s.orphans, s.noteOns, s.noteOffs, s.unmatchedNoteOffs, s.stolen, s.sustainPedal ? 1 : 0,
                           inst.soundOffRequests.load (std::memory_order_relaxed), inst.engine->missingContent());
            out += b;
        }
        void setQVirtual (int id, float normalised) noexcept override { inst.qBank.setVirtual (id, normalised); }
        bool takeQVirtual (int id, float& normalised) noexcept override { return inst.qBindingsReady() && inst.qBank.takeVirtual (id, normalised); }
        unsigned long qWriteCount() const noexcept override { return inst.qBank.writeCount(); }
        void qStatus (std::string& out) const override { inst.qBank.describe (out); }
        double sampleRate() const noexcept override { return inst.overlayRate.load (std::memory_order_relaxed); }
        void requestOverlayReport() noexcept override
        {
            inst.markOverlayReportDue();
        }
        PluginInstance& inst;
    };
    OverlayView overlayView { *this };
    std::atomic<double> overlayRate { 44100.0 };   // sampleRate for the overlay thread (sampleRate itself is the host thread's)
    std::atomic<double> overlayBpm { 120.0 };      // the host's tempo for the overlay thread (the synced LFO rates)
    std::shared_ptr<const synthyboy_mpc::overlay::OscContentSnapshot> overlayContent;   // a copy of `content` for the overlay thread (std::atomic_load / atomic_store): custom LFO shapes, user wavetables
    std::atomic<uint64_t> contentPublishSeq { 0 };   // moves with every publication of the content to the overlay: a program load that is still being prepared sees that another writer changed the content meanwhile
    void publishOverlayContent()
    {
        contentPublishSeq.fetch_add (1, std::memory_order_acq_rel);
        const synthyboy_mpc::overlay::OscContentSnapshot snapshot { std::make_shared<const synthyboy::StateContent> (content),
                                                                  engine ? engine->preparedOscContent() : nullptr };
        std::atomic_store (&overlayContent, std::make_shared<const synthyboy_mpc::overlay::OscContentSnapshot> (snapshot));
#if MPCKIT_DEV_LOG
        performanceDebug.setContentBytes(snapshot.prepared?snapshot.prepared->bytes:0);
#endif
        for (int o = 0; o < 4; ++o)   // the Q knob of a table stepper reads these (qWrite): a file table is loaded for the oscillator
        {
            bool has = false;
            for (const synthyboy::ContentWavetable& w : content.wavetables)
                has = has || w.osc == o + 1;
            wtFileLoaded[o].store (has, std::memory_order_relaxed);
        }
    }

    // Manual OSC loads prepare a new immutable asset set outside the display and audio threads.
    std::mutex contentMutex;
    mutable std::mutex contentReqMutex;
    struct ContentRequest
    {
        int osc = 0, kind = 0;   // 0 wavetable, 1 sample, 2 instrument
        uint64_t serial = 0, generation = 0;
        std::string path;
        synthyboy::ContentFileRef ref;
    };
    struct ContentResult
    {
        synthyboy::StateContent next;
        std::shared_ptr<const synthyboy::synth::ContentSet> decoded;
        std::vector<std::string> roots;
        std::vector<std::pair<int, float>> writes;   // normalized parameter edits for the display thread
        std::string error;
    };
    uint64_t contentSerial = 0;
    std::array<ContentRequest, synthyboy::kNoiseSampleOsc> queuedContent {};
    std::array<uint64_t, synthyboy::kNoiseSampleOsc> latestContent {};
    ContentRequest activeContent;
    std::shared_ptr<const synthyboy_mpc::overlay::OscContentSnapshot> contentBaseline;
    std::future<ContentResult> contentJob;   // display thread only; drained before the instance can be reaped

    // ---- a program change whose content is not ready (docs/dsp-knowledge/testing.md "Compiled content publication") ----
    // effSetProgram would decode the content (a wavetable file, samples, an instrument, spectra, built-in tables that are not built yet) on the host's thread: 330 .. 1213 ms on the Key 61 (m-120, m-121).
    // Then it applies everything the host and the project can see at once (the parameter mirror, the content of the state, the program number and name: effGetProgram, effGetProgramName, effGetChunk
    // answer the new program), and gives the audible part (the engine's parameters and content, the output limiter and trim) to a job that builds the content on its own thread and applies the whole
    // audible state together when it is ready; the previous preset keeps sounding unchanged until then. A newer load or a chunk load moves programLoadSerial under contentMutex, and a job whose serial is
    // no longer the latest drops its result. Offline tools ask for the synchronous load with synchronousLoads (effVendorSpecific, kVendorSynchronousLoads).
    std::atomic<uint64_t> programLoadSerial { 0 };            // the latest state change of any kind; written under contentMutex
    std::atomic<bool> localModTransition { false };
    std::atomic<bool> programLoadPending { false };           // a program load is waiting for its content
    std::atomic<bool> synchronousLoads { false };             // offline use: effSetProgram applies everything before it returns
    std::atomic<unsigned> programLoadsApplied { 0 }, programLoadsDropped { 0 };   // diagnostics, the tests
    std::function<void (uint64_t)> programLoadGateForTest;    // tests only: called by a job with its serial after the content is built and before it takes the state lock
    std::mutex programLoadJobsMutex;
    std::vector<std::future<void>> programLoadJobs;           // the jobs that were started: finished ones are dropped at the next start, all are waited for before the instance goes
    std::string contentLoadMessage, contentDirPath;
    std::atomic<int> contentLoadStatus { 0 };                 // 0 none, 1 loading, 2 done, 3 failed
    std::atomic<long long> contentLoadFailedMs { 0 };
    std::set<std::string> contentPackRoots;
    std::atomic<bool> wtLoading { false };                     // a wavetable file is waiting to be loaded or is being loaded: the amber bar of the pages
    std::atomic<int> wtStepMail[4] {};                         // the Q knob of an oscillator whose table is a file: steps (-1 / +1, summed) the overlay turns into "the previous / next file of the category"
    std::atomic<bool> wtFileLoaded[4] {};                      // the content has a wavetable file for oscillator 1 .. 4 (set by publishOverlayContent)
    static int keyIndex (const char* key) noexcept { const synthyboy::ParamInfo* p = synthyboy::findParamByKey (key); return p != nullptr ? static_cast<int> (p - synthyboy::paramTable()) : -1; }
    const int voiceControlPower = keyIndex ("voicectl.on");
    bool voiceControlEnabled() const noexcept { return voiceControlPower >= 0 && paramMirror[voiceControlPower].load (std::memory_order_relaxed) >= 0.5f; }
    bool voiceControlEditBlocked (int t) const noexcept
    {
        return t >= 0 && t < static_cast<int> (synthyboy::paramCount()) && t != voiceControlPower
            && std::strncmp (synthyboy::paramTable()[t].key, "voicectl.", 9) == 0 && ! voiceControlEnabled();
    }
    int wtParam[4] = { keyIndex ("osc1.wavetable"), keyIndex ("osc2.wavetable"), keyIndex ("osc3.wavetable"), keyIndex ("osc4.wavetable") };
    /** The Q knob's write of a table index. A stepped Q knob on oscN.wavetable while the oscillator plays a FILE table (the parameter is "Preset table" and the content has the file) does not move the parameter
        to the neighbouring built-in table: it leaves one step for the overlay, which loads the previous / next file of the category (wavetable_catalogue.h). Atomics only (the host's thread or the audio thread). */
    void qWrite (int t, float normalised) noexcept
    {
        if (voiceControlEditBlocked (t)) return;
        if (! mixerHostParamEditable (t))
            return; // the current skin/Q group will be refreshed; a queued turn must not edit a powered-off source
        for (int o = 0; o < 4; ++o)
            if (t == wtParam[o] && t >= 0 && wtFileLoaded[o].load (std::memory_order_relaxed))
            {
                const synthyboy::ParamInfo& info = synthyboy::paramTable()[t];
                const float plain = synthyboy::constrainValue (info, synthyboy::fromNormalised (info, normalised));
                const float old = paramMirror[t].load (std::memory_order_relaxed);
                if (static_cast<int> (std::lround (old)) == synthyboy::kWavetablePresetTable)
                {
                    if (plain != old)
                        wtStepMail[o].fetch_add (plain > old ? 1 : -1, std::memory_order_relaxed);
                    return;
                }
            }
        writeRealParam (this, static_cast<size_t> (t), normalised);
    }

    /** The places the browser starts from: the SD card of the MPC, the plugin's own content folder, every USB drive that is mounted under /media (the internal partitions are not offered). Only those that exist. */
    void contentRootsOf (std::vector<synthyboy_mpc::overlay::IInstanceView::ContentRoot>& out) const
    {
        out.clear();
        auto isDir = [] (const std::string& path) { struct stat st; return ::stat (path.c_str(), &st) == 0 && S_ISDIR (st.st_mode); };
        auto add = [&] (const char* label, const std::string& path) { if (! path.empty() && isDir (path)) out.push_back ({ label, path }); };
        add ("SD CARD", "/sdcard");
        add ("PLUGIN CONTENT", contentDirPath);
        if (DIR* d = ::opendir ("/media"))
        {
            while (const dirent* e = ::readdir (d))
            {
                const std::string n = e->d_name;
                if (n.empty() || n[0] == '.' || n == "EFI" || n.compare (0, 5, "acvs-") == 0 || n.compare (0, 5, "az01-") == 0)
                    continue;
                {
                    std::string label = "USB ";
                    for (char ch : n)
                        label += static_cast<char> (std::toupper (static_cast<unsigned char> (ch)));   // one way of writing the names of the roots: SD CARD, USB PENDRIVE, PLUGIN CONTENT
                    add (label.c_str(), "/media/" + n);
                }
            }
            ::closedir (d);
        }
    }
    void requestContentLoad (int osc, int kind, const std::string& path)
    {
        queueContent ({ osc, kind, 0, 0, path, {} });
    }
    void queueContent (ContentRequest request)
    {
        std::lock_guard<std::mutex> g (contentReqMutex);
        if (request.osc < 1 || request.osc > synthyboy::kNoiseSampleOsc
            || (request.osc == synthyboy::kNoiseSampleOsc && request.kind != 1))
            return;
        request.serial = ++contentSerial;
        request.generation = stateGeneration.load (std::memory_order_acquire);
        latestContent[request.osc - 1] = request.serial;
        if (request.kind == 0)
            wtLoading.store (true, std::memory_order_relaxed);
        queuedContent[request.osc - 1] = std::move (request);
        contentLoadStatus.store (1, std::memory_order_relaxed);
    }
    /** Where the wavetable catalogue looks: the installed packs (Content/packs) and the roots that may hold SynthyBoy/Wavetables (the SD card, the USB drives, the plugin's Content folder). */
    void wavetableSourcesOf (synthyboy::CatalogueSources& out) const
    {
        out = synthyboy::CatalogueSources {};
        if (! contentDirPath.empty())
            out.packDirs.push_back (contentDirPath + "/packs");
        std::vector<synthyboy_mpc::overlay::IInstanceView::ContentRoot> roots;
        contentRootsOf (roots);
        for (const auto& r : roots)
            out.userRoots.push_back (r.path);
    }
    /** A built-in table replaces a file table that was asked for but not applied yet: the queued request of `osc` is dropped and a decode in flight is superseded (its serial is no longer the latest, so
        contentPoll discards the result). A queued sample or instrument request is kept (it already superseded the decode). */
    void cancelWavetableLoad (int osc)
    {
        std::lock_guard<std::mutex> g (contentReqMutex);
        if (osc < 1 || osc > 4)
            return;
        const int slot = osc - 1;
        if (queuedContent[slot].serial && queuedContent[slot].kind == 0)
            queuedContent[slot] = {};
        if (! queuedContent[slot].serial && activeContent.serial && activeContent.osc == osc && activeContent.kind == 0)
            latestContent[slot] = ++contentSerial;
        const auto pending = [this] (const ContentRequest& q) { return q.serial != 0 && q.serial == latestContent[q.osc - 1]; };
        const auto waitingTable = [&] (const ContentRequest& q) { return pending (q) && q.kind == 0; };
        wtLoading.store (waitingTable (activeContent) || std::any_of (queuedContent.begin(), queuedContent.end(), waitingTable), std::memory_order_relaxed);
        if (! pending (activeContent) && std::none_of (queuedContent.begin(), queuedContent.end(), pending) && contentLoadStatus.load (std::memory_order_relaxed) == 1)
            contentLoadStatus.store (0, std::memory_order_relaxed);
    }
    void requestWavetableLoad (int osc, const synthyboy::ContentFileRef& ref)
    {
        queueContent ({ osc, 0, 0, 0, {}, ref });
    }
    /** The drives (and the SD card) are pack roots of the content store for the files of SynthyBoy/Wavetables: a reference "SynthyBoy/Wavetables" + "Bass/x.wav" is read from whichever root has it. Added once each, under
        contentMutex (the store is read under it). The plugin's own Content folder is the store's first root already. */
    void ensureUserWavetableRoots()
    {
        if (! contentStore)
            return;
        std::vector<synthyboy_mpc::overlay::IInstanceView::ContentRoot> roots;
        contentRootsOf (roots);
        std::lock_guard<std::mutex> g (contentMutex);
        for (const auto& r : roots)
            if (r.path != contentDirPath && contentPackRoots.insert (r.path).second)
                contentStore->addPackRoot (r.path);
    }
    /** State loading: a content section that names a file of the user folders needs the roots before the engine reads it. Not under contentMutex. */
    void ensureUserWavetableRootsFor (const synthyboy::StateContent& c)
    {
        for (const synthyboy::ContentWavetable& w : c.wavetables)
            if (w.ref.pack == synthyboy::kUserWavetablePack)
            {
                ensureUserWavetableRoots();
                return;
            }
    }
    int contentLoadState (std::string* message) const
    {
        int s = contentLoadStatus.load (std::memory_order_relaxed);
        if (s == 3 && steadyMs() - contentLoadFailedMs.load (std::memory_order_relaxed) > 4000)
            s = 0;   // a failure is said for four seconds
        if (message != nullptr && s == 3)
        {
            std::lock_guard<std::mutex> g (contentReqMutex);
            *message = contentLoadMessage;
        }
        return s;
    }
    // ---- Unified MPC Undo History ring for StateContent curves/shapes (kContentUndoRev, 0..255) ----
    // The ring (content_undo_ring.h) holds only the four curve members (content_undo_curves.h); changed under `contentMutex`; its rev () is read by getParameter without it.
    synthyboy_mpc::ContentUndoRing<synthyboy_mpc::ContentCurves> contentUndo;
    std::atomic<int> contentUndoWanted { -1 };   // the undo step the host asked for through setParameter (-1 none): applied by contentUndoPoll () on the display thread, so the host's thread neither locks nor allocates

    /** Display thread: moves the curves to the undo step the host asked for. */
    void contentUndoPoll()
    {
        const int targetRev = contentUndoWanted.exchange (-1, std::memory_order_acq_rel);
        if (targetRev < 0 || ! engine)
            return;
        std::lock_guard<std::mutex> guard (contentMutex);
        if (targetRev == contentUndo.rev())
            return;
        synthyboy_mpc::ContentCurves curves;
        if (contentUndo.moveTo (targetRev, curves))
        {
            synthyboy_mpc::applyCurves (content, curves);
            engine->setContent (content);
            publishOverlayContent();
        }
    }
    std::atomic<bool> filterCurveFinalDue[2] {};

    void notifyContentUndoHost (AEffect* e, int rev)
    {
        if (! e || ! audioMaster || rev < 0)
            return;
        const int hostIdx = synthyboy_mpc::hostmap::internalToHost (nativeUiBase() + nativeui::kContentUndoRev);
        if (hostIdx < 0)
            return;
        const float norm = static_cast<float> (rev) / 255.0f;
        MPCKIT_LOG ("host-edit", info, "notifyContentUndoHost instance=%u rev=%d norm=%.6f", logId, rev, static_cast<double> (norm));
        audioMaster (e, audioMasterBeginEdit, hostIdx, 0, nullptr, 0.0f);
        audioMaster (e, audioMasterAutomate, hostIdx, 0, nullptr, norm);
        audioMaster (e, audioMasterEndEdit, hostIdx, 0, nullptr, 0.0f);
    }

    // ---- the drawn shapes of the LFOs the overlay LFO page writes (overlay/lfo_ui.h): the overlay thread posts the shape (the latest per LFO wins), the display thread puts it into the content (under `contentMutex`
    // like every change of `content`), gives it to the engine and to the overlay's copy. A shape the content validation would refuse (it would make saveState drop the whole section) is not applied.
    std::mutex lfoShapeMutex;
    synthyboy::ContentLfoShape lfoShapeReq[synthyboy::kMaxContentLfoShapes];
    bool lfoShapeDue[synthyboy::kMaxContentLfoShapes] = {};
    bool lfoShapeFinal[synthyboy::kMaxContentLfoShapes] = {};
    void requestLfoShape (int lfo, const synthyboy::ContentLfoShape& shape, bool final = true)
    {
        if (lfo < 1 || lfo > synthyboy::kMaxContentLfoShapes)
            return;
        std::lock_guard<std::mutex> g (lfoShapeMutex);
        lfoShapeReq[lfo - 1] = shape;
        lfoShapeReq[lfo - 1].lfo = lfo;
        lfoShapeDue[lfo - 1] = true;
        lfoShapeFinal[lfo - 1] = lfoShapeFinal[lfo - 1] || final;
    }
    void lfoShapePoll (AEffect* e)
    {
        synthyboy::ContentLfoShape take[synthyboy::kMaxContentLfoShapes];
        bool have[synthyboy::kMaxContentLfoShapes] = {};
        bool any = false;
        bool anyFinal = false;
        {
            std::lock_guard<std::mutex> g (lfoShapeMutex);
            for (int i = 0; i < synthyboy::kMaxContentLfoShapes; ++i)
                if (lfoShapeDue[i])
                {
                    take[i] = lfoShapeReq[i];
                    have[i] = any = true;
                    anyFinal = anyFinal || lfoShapeFinal[i];
                    lfoShapeDue[i] = false;
                    lfoShapeFinal[i] = false;
                }
        }
        if (! any || ! engine)
            return;
        int commitRev = -1;
        {
            std::lock_guard<std::mutex> g (contentMutex);
            synthyboy::StateContent next = content;
            for (int i = 0; i < synthyboy::kMaxContentLfoShapes; ++i)
            {
                if (! have[i])
                    continue;
                bool replaced = false;
                for (synthyboy::ContentLfoShape& s : next.lfoShapes)
                    if (s.lfo == i + 1)
                    {
                        s = take[i];
                        replaced = true;
                    }
                if (! replaced)
                    next.lfoShapes.push_back (take[i]);
            }
            if (! synthyboy::validateContent (next))
                return;
            contentUndo.seed (synthyboy_mpc::curvesOf (content));
            if (anyFinal)
                commitRev = contentUndo.commit (synthyboy_mpc::curvesOf (next));
            content = std::move (next);
            engine->setContent (content);
            publishOverlayContent();
        }
        notifyContentUndoHost (e, commitRev);
    }
    // ---- the NOTE / VELO curves the overlay curve editor writes (overlay/scalar_curve_ui.h): the same hand-over as the LFO shapes (the overlay thread posts, the latest per source wins; the display thread puts the points into the
    // content under `contentMutex`, gives it to the engine and to the overlay's copy; a curve the content validation would refuse is not applied and the old one stays).
    std::mutex scalarCurveMutex;
    std::vector<synthyboy::ContentPoint> scalarCurveReq[2];
    bool scalarCurveDue[2] = {};
    bool scalarCurveFinal[2] = {};
    void requestScalarCurve (int which, const std::vector<synthyboy::ContentPoint>& points, bool final = true)
    {
        if (which < 0 || which > 1)
            return;
        std::lock_guard<std::mutex> g (scalarCurveMutex);
        scalarCurveReq[which] = points;
        scalarCurveDue[which] = true;
        scalarCurveFinal[which] = scalarCurveFinal[which] || final;
    }
    void scalarCurvePoll (AEffect* e)
    {
        std::vector<synthyboy::ContentPoint> take[2];
        bool have[2] = {};
        bool anyFinal = false;
        {
            std::lock_guard<std::mutex> g (scalarCurveMutex);
            for (int i = 0; i < 2; ++i)
                if (scalarCurveDue[i])
                {
                    take[i] = std::move (scalarCurveReq[i]);
                    have[i] = true;
                    anyFinal = anyFinal || scalarCurveFinal[i];
                    scalarCurveDue[i] = false;
                    scalarCurveFinal[i] = false;
                }
        }
        if ((! have[0] && ! have[1]) || ! engine)
            return;
        int commitRev = -1;
        {
            std::lock_guard<std::mutex> g (contentMutex);
            synthyboy::StateContent next = content;
            if (have[0]) next.velocityCurve = std::move (take[0]);
            if (have[1]) next.noteCurve = std::move (take[1]);
            if (! synthyboy::validateContent (next))
                return;
            contentUndo.seed (synthyboy_mpc::curvesOf (content));
            if (anyFinal)
                commitRev = contentUndo.commit (synthyboy_mpc::curvesOf (next));
            content = std::move (next);
            engine->setContent (content);
            publishOverlayContent();
        }
        notifyContentUndoHost (e, commitRev);
    }
    synthyboy_mpc::FilterCurveEdits filterCurveEdits;
    void filterCurvePoll (AEffect* e)
    {
        synthyboy_mpc::FilterCurveEdits::Batch batch;
        if (! engine || ! filterCurveEdits.take (batch))
            return;
        const bool anyFinal = filterCurveFinalDue[0].exchange (false, std::memory_order_acq_rel)
                           || filterCurveFinalDue[1].exchange (false, std::memory_order_acq_rel);
        int commitRev = -1;
        {
            std::lock_guard<std::mutex> guard (contentMutex);
            const uint64_t generation = stateGeneration.load (std::memory_order_relaxed);
            const auto editable = [&] (int filter)
            {
                const auto* model = synthyboy::findParamByKey (filter == 2 ? "filter2.model" : "filter1.model");
                const auto* power = synthyboy::findParamByKey (filter == 2 ? "filter2.on" : "filter1.on");
                return model != nullptr && power != nullptr
                    && overlayView.param (model - synthyboy::paramTable()) == synthyboy_mpc::overlay::FilterUi::kModelPz
                    && overlayView.param (power - synthyboy::paramTable()) >= 0.5f;
            };
            synthyboy::StateContent next = content;
            if (! synthyboy_mpc::FilterCurveEdits::apply (next, std::move (batch), generation, editable)
                || ! synthyboy::validateContent (next))
                return;
            contentUndo.seed (synthyboy_mpc::curvesOf (content));
            if (anyFinal)
                commitRev = contentUndo.commit (synthyboy_mpc::curvesOf (next));
            content = std::move (next);
            engine->setContent (content);
            publishOverlayContent();
        }
        notifyContentUndoHost (e, commitRev);
    }

    // ---- the names of the macros: the Macros page posts a rename, the display thread puts it into the content (under `contentMutex`, the engine does not need it), publishes the overlay's
    // copy and tells the host the names of the Q proxies changed (audioMasterUpdateDisplay). A load of a chunk (or any load that is not an effSetProgram) that brings other names sets macroNamesDue in applyState: the host is told too.
    // After effSetProgram the request is discarded (program epoch): the host reads the names again by itself.
    synthyboy_mpc::MacroNameQueue macroNameQueue;
    std::atomic<bool> macroNamesDue { false };
    struct ExternalSlewState
    {
        int source=0;
        uint64_t generation=0;
        float value=0;
        std::chrono::steady_clock::time_point at{};
    };
    std::array<ExternalSlewState,synthyboy::kNumModSlots> externalSlewState{};
    void externalMatrixPoll()
    {
        // Content edits are processed even when the external bridge has never been enabled.
        // Lock order: contentMutex, then the edit queue; overlay queries never acquire contentMutex.
        const uint64_t generation=stateGeneration.load(std::memory_order_acquire);
        externalMatrix.syncGeneration(generation);
        const auto edits=externalMatrix.pendingEdits(generation);
        if(!edits.empty())
        {
            std::lock_guard<std::mutex> lock(contentMutex);
            if(generation!=stateGeneration.load(std::memory_order_acquire))return;
            bool changed=false, curvesChanged=false;
            for(const auto& e:edits)
            {
                const int slot=e.target.slot;
                externalSlewState[slot]={};
                const auto applied=synthyboy_mpc::ModSlotEdits::apply(content,e);
                changed |= applied.target || applied.curves;
                curvesChanged |= applied.curves;
                if(e.target.valid())externalMatrix.arm(e);
                else externalMatrix.disarm(slot);
            }
            if(curvesChanged&&engine&&!programLoadPending.load(std::memory_order_acquire))
                engine->setContent(content);
            if(changed)publishOverlayContent();
            requestNativeControlNames();
        }
        externalMatrix.acknowledgeEdits(edits,generation);
        if(!externalMatrix.enabled()||programLoadPending.load(std::memory_order_acquire))return;
        auto snapshot=std::atomic_load(&overlayContent);
        synthyboy::LiveValues live; bool have=false;
        externalMatrix.poll(generation,snapshot?snapshot->state.get():nullptr,[&](int slot,float& value,bool& sourceBi,float& amount,bool& routeBi){
            if(generation!=stateGeneration.load(std::memory_order_acquire))return false;
            const auto sp=synthyboy::modSlotParams(slot);
            const auto plain=[&](int p){return p>=0?paramMirror[p].load(std::memory_order_relaxed):0.0f;};
            const int src=static_cast<int>(plain(sp.source));
            if(src<1||src>static_cast<int>(synthyboy::modSourceCount())||plain(sp.destination)!=0||!synthyboy_mpc::externalSourceSupported(src)){externalMatrix.disarm(slot);return false;}
            if(plain(sp.bypass)>=0.5f)return false;
            if(!have){if(!engine||!engine->copyReadout(live)||!live.block)return false;have=true;}
            const auto raw=live.source[src-1];if(!std::isfinite(raw))return false;
            value=synthyboy_mpc::externalUnit(raw,synthyboy_mpc::externalReadoutBipolar(src));
            auto& slew=externalSlewState[slot];
            const auto now=std::chrono::steady_clock::now();
            if(slew.source==src&&slew.generation==generation&&slew.at.time_since_epoch().count()!=0)
                value=synthyboy_mpc::externalSlew(slew.value,value,plain(sp.rise),plain(sp.fall),std::chrono::duration<float>(now-slew.at).count());
            slew={src,generation,value,now};
            value=synthyboy_mpc::externalShape(value,plain(sp.power));
            sourceBi=false;routeBi=plain(sp.bipolar)>=0.5f;
            const int aux=static_cast<int>(plain(sp.auxSource));
            float factor=std::clamp(plain(sp.auxOutput)/100.0f,0.0f,2.0f);
            if(aux!=0)
            {
                if(!synthyboy_mpc::externalSourceSupported(aux)||!std::isfinite(live.source[aux-1]))return false;
                factor=synthyboy_mpc::externalAux(synthyboy_mpc::externalUnit(live.source[aux-1],synthyboy_mpc::externalReadoutBipolar(aux)),plain(sp.auxPower),plain(sp.auxInv)>=0.5f,factor);
            }
            const bool gate=synthyboy_mpc::externalDelayOpen(live.newestVoiceAgeSeconds,plain(sp.delay),plain(sp.delayBeats),plain(sp.delaySync)>=0.5f,overlayBpm.load(std::memory_order_relaxed));
            amount=gate?std::clamp(plain(sp.amount)/100.0f,-1.0f,1.0f)*factor:0.0f;return true;
        });

    }

    void macroNamePoll()
    {
        std::string names[synthyboy::kNumMacros];
        bool have[synthyboy::kNumMacros] = {};
        uint64_t generations[synthyboy::kNumMacros] = {};
        if (macroNameQueue.take (names, have, generations))
        {
            std::lock_guard<std::mutex> g (contentMutex);
            const uint64_t generation = stateGeneration.load (std::memory_order_relaxed);
            bool changed = false;
            for (int m = 0; m < synthyboy::kNumMacros; ++m)
            {
                if (! have[m] || generations[m] != generation)
                    continue;
                const std::string clean = synthyboy::sanitizeMacroName (names[m], m);
                if (clean != content.macroNames[m])
                {
                    content.macroNames[m] = clean;
                    changed = true;
                }
            }
            if (changed)
            {
                publishOverlayContent();
                macroNamesDue.store (true, std::memory_order_release);
            }
        }
        if (macroNamesDue.exchange (false, std::memory_order_acq_rel))
            requestProxyNames (kReasonMacroNames);
    }
    void contentPoll()
    {
        if (contentJob.valid() && contentJob.wait_for (std::chrono::seconds (0)) != std::future_status::ready)
            return;
        std::lock_guard<std::mutex> requests (contentReqMutex);
        if (! contentJob.valid() && std::none_of (queuedContent.begin(), queuedContent.end(), [] (const auto& q) { return q.serial != 0; }))
            return;
        std::unique_lock<std::mutex> state (contentMutex, std::try_to_lock);
        if (! state.owns_lock())
            return;
        const auto generation = stateGeneration.load (std::memory_order_acquire);
        const auto baseline = std::atomic_load (&overlayContent);
        int status = 0;
        if (contentJob.valid())
        {
            ContentResult result;
            try { result = contentJob.get(); }
            catch (...) { result.error = "could not prepare content"; }
            const int slot = activeContent.osc - 1;
            if (activeContent.generation == generation && activeContent.serial == latestContent[slot] && ! closing.load())
            {
                if (contentBaseline != baseline)
                    queuedContent[slot] = activeContent;   // an independent content edit landed while the file was decoding
                else if (result.decoded)
                {
                    for (const auto& root : result.roots)
                        if (contentPackRoots.insert (root).second)
                            contentStore->addPackRoot (root);
                    content = std::move (result.next);
                    engine->setPreparedContent (content, std::move (result.decoded));
                    publishOverlayContent();
                    for (const auto& write : result.writes)
                        uiWrite (write.first, write.second);
                    status = 2;
                }
                else
                {
                    contentLoadMessage = std::move (result.error);
                    contentLoadFailedMs.store (steadyMs(), std::memory_order_relaxed);
                    status = 3;
                }
            }
            activeContent = {};
            contentBaseline.reset();
        }
        ContentRequest* oldest = nullptr;
        for (auto& q : queuedContent)
        {
            if (q.generation != generation || closing.load())
                q = {};
            if (q.serial && (! oldest || q.serial < oldest->serial))
                oldest = &q;
        }
        if (oldest)
        {
            activeContent = std::move (*oldest);
            *oldest = {};
            contentBaseline = std::atomic_load (&overlayContent);
            try
            {
                if (! contentStore || ! engine)
                    throw std::runtime_error ("no content store");
                contentJob = std::async (std::launch::async, [this, request = activeContent, store = *contentStore, next = content] () mutable
                {
                    synthyboy_mpc::useNormalScheduling (0, "sb-content");
                    ContentResult result;
                    result.next = std::move (next);
                    const bool ok = request.kind == 0 ? prepareWavetable (request, store, result) : prepareSample (request, store, result);
                    if (ok && ! synthyboy::validateContent (result.next))
                        result.error = request.kind == 0 ? synthyboy::wavetableRefusalText ("the name cannot be kept in the state")
                                                         : "the selected file cannot be saved in the project";
                    else if (ok && ! closing.load())
                    {
                        auto decoded = synthyboy::synth::ContentSet::build (result.next, &store);
                        const int slot = request.osc - 1;
                        const bool valid = decoded && (request.kind == 0 ? decoded->userTable[slot] != nullptr :
                            request.kind == 1 ? decoded->sample[slot].valid :
                            decoded->instrument[slot] && decoded->instrument[slot]->numMissing() == 0);
                        if (valid)
                            result.decoded = std::move (decoded);
                        else
                            result.error = "could not decode the selected file";
                    }
                    return result;
                });
                status = 1;
            }
            catch (...)
            {
                activeContent = {};
                contentBaseline.reset();
                contentLoadMessage = "could not start content loading";
                contentLoadFailedMs.store (steadyMs(), std::memory_order_relaxed);
                status = 3;
            }
        }
        const auto waitingTable = [] (const auto& q) { return q.serial && q.kind == 0; };
        wtLoading.store (waitingTable (activeContent) || std::any_of (queuedContent.begin(), queuedContent.end(), waitingTable), std::memory_order_relaxed);
        contentLoadStatus.store (status, std::memory_order_relaxed);
    }
    bool prepareWavetable (const ContentRequest& request, synthyboy::UserContentStore& store, ContentResult& result)
    {
        auto ref = request.ref;
        auto& why = result.error;
        std::vector<synthyboy_mpc::overlay::IInstanceView::ContentRoot> roots;
        contentRootsOf (roots);
        for (const auto& root : roots)
            if (root.path != contentDirPath)
            {
                store.addPackRoot (root.path);
                result.roots.push_back (root.path);
            }
        int frames = 0;
        std::string reason;
        if (! synthyboy::prepareWavetableRef (store, ref, frames, reason))
        {
            why = synthyboy::wavetableRefusalText (reason);
            return false;
        }
        auto& next = result.next;
        synthyboy::attachWavetable (next, request.osc, ref, std::string(), frames);
        if (wtParam[request.osc - 1] >= 0)
        {
            const synthyboy::ParamInfo& p = synthyboy::paramTable()[wtParam[request.osc - 1]];
            result.writes.emplace_back (wtParam[request.osc - 1], synthyboy::toNormalised (p, synthyboy::constrainValue (p, static_cast<float> (synthyboy::kWavetablePresetTable))));
        }
        return true;
    }
    /** A content file read whole (a sample, an SFZ): a regular file of 1 .. `limit` bytes, read in blocks that stop when the instance is closing (effClose does not wait for a 200 MB sample on a slow stick). */
    bool readWholeFile (const std::string& path, std::vector<uint8_t>& bytes, size_t limit) const
    {
        return synthyboy_mpc::safefile::readWholeBounded (path.c_str(), bytes, limit, &closing);
    }
    static std::string baseName (const std::string& path) { const size_t s = path.rfind ('/'); return s == std::string::npos ? path : path.substr (s + 1); }
    static std::string dirName (const std::string& path) { const size_t s = path.rfind ('/'); return s == std::string::npos ? std::string() : path.substr (0, s); }
    /** A sample WAV or a MULTI instrument is imported into the user store. The engine gets the new content after successful preparation;
        the saved chunk refers to the managed copy, independent of the source drive. */
    bool prepareSample (const ContentRequest& request, synthyboy::UserContentStore& store, ContentResult& result)
    {
        const auto& path = request.path;
        const int osc = request.osc, kind = request.kind;
        auto& why = result.error;
        if (kind != 1 && kind != 2)
        {
            why = "unknown content type";
            return false;
        }
        const std::string name = baseName (path);
        std::string lower = name;
        for (char& c : lower)
            c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
        const bool sfz = lower.size() > 4 && lower.compare (lower.size() - 4, 4, ".sfz") == 0;
        std::vector<uint8_t> bytes;
        if (! readWholeFile (path, bytes, sfz ? 4u * 1024u * 1024u : synthyboy::kMaxContentFileBytes))
        {
            why = "cannot read the file";
            return false;
        }
        auto& next = result.next;
        synthyboy::ContentFileRef ref;
        int rootNote = -1;
        synthyboy::SampleLoopSettings loop;
        if (kind == 2 && sfz)
        {
            const std::string sfzText (bytes.begin(), bytes.end());
            const auto instrument = synthyboy::multisample::parseSfz (sfzText);
            if (instrument.regions.empty() || instrument.regions.size() > synthyboy::kMaxContentInstrumentZones)
            {
                why = "the SFZ has no supported regions or has too many";
                return false;
            }
            std::set<std::string> paths;
            for (const auto& region : instrument.regions)
                paths.insert (region.sample);
            const synthyboy::DirectoryContentStore source (path.find ('/') == std::string::npos ? "." : dirName (path));
            const auto readSample = [&] (const std::string& sample, std::vector<uint8_t>& out)
            {
                synthyboy::ContentFileRef sampleRef;
                sampleRef.file = sample;
                return ! closing.load (std::memory_order_relaxed) && source.readFile (sampleRef, out);
            };
            if (! store.addInstrument (name, sfzText, { paths.begin(), paths.end() }, readSample, ref))
            {
                why = "could not store the SFZ and its samples";
                return false;
            }
            synthyboy::attachInstrument (next, osc, ref, static_cast<int> (instrument.regions.size()));
        }
        else
        {
            synthyboy::SampleFacts facts;
            if (! synthyboy::probeSampleWav (bytes, name, facts))
            {
                why = "not a WAV file the engine can read";
                return false;
            }
            rootNote = facts.rootNote;
            loop = synthyboy::sampleLoopSettings (facts);
            if (kind == 1)
            {
                if (! store.addFile (synthyboy::ContentKind::sample, name, bytes, ref))
                {
                    why = "could not store the sample";
                    return false;
                }
                synthyboy::attachSample (next, osc, ref, facts.sampleRate, static_cast<int> (std::min<int64_t> (facts.frames, 2000000000)), facts.channels);
            }
            else
            {
                const int key = rootNote >= 0 ? rootNote : 60;
                const std::string stem = synthyboy::sanitizeFileStem (synthyboy::fileStemOf (name));
                const std::string text = "<region> sample=" + stem + ".wav lokey=0 hikey=127 pitch_keycenter=" + std::to_string (key) + " loop_mode=no_loop\n";
                const auto readSample = [&] (const std::string&, std::vector<uint8_t>& out)
                {
                    out = std::move (bytes);
                    return true;
                };
                if (! store.addInstrument (stem, text, { stem + ".wav" }, readSample, ref))
                {
                    why = "could not store the instrument";
                    return false;
                }
                synthyboy::attachInstrument (next, osc, ref, 1);
            }
        }
        if (rootNote >= 0 && kind == 1 && osc <= 4)
            if (const synthyboy::ParamInfo* p = synthyboy::findParamByKey (("osc" + std::to_string (osc) + ".sample.root").c_str()))
                result.writes.emplace_back (static_cast<int> (p - synthyboy::paramTable()), synthyboy::toNormalised (*p, synthyboy::constrainValue (*p, static_cast<float> (rootNote))));
        if (loop.valid && kind == 1 && osc <= 4)
        {
            // the loop of the WAV 'smpl' chunk becomes the oscillator's loop settings, once, at load time (the same path as the root note)
            const std::string o = "osc" + std::to_string (osc);
            const std::pair<const char*, float> writes[3] = { { ".sample.loop_mode", static_cast<float> (loop.mode) }, { ".sample.loop_start", loop.startPercent }, { ".sample.loop_end", loop.endPercent } };
            for (const auto& w : writes)
                if (const synthyboy::ParamInfo* p = synthyboy::findParamByKey ((o + w.first).c_str()))
                    result.writes.emplace_back (static_cast<int> (p - synthyboy::paramTable()), synthyboy::toNormalised (*p, synthyboy::constrainValue (*p, w.second)));
        }
        return true;
    }
    bool overlayAttached = false;

    // ---- the Play page (play_params.h): three selectors (saved in the chunk) and 24 proxy parameters (the real parameter of the selected instance) ----
    std::atomic<int> playSel[synthyboy_mpc::play::kGroups] { { 1 }, { 1 }, { 1 } };
    std::atomic<uint64_t> playOscSelectionRev {};
    /** The chunk-only view state of the merged tabs (tab_view.h "mpcTabView": rnd, waveView): no host parameter. effSetChunk restores it (a chunk without it gives 0), effSetProgram leaves it. */
    std::atomic<int> tabViewState[synthyboy_mpc::tabview::kFields] { { 0 }, { 0 } };
    /** The key and the velocity of the last note-on the plugin received (effProcessEvents): the live x marker of the NOTE / VELO curve editors of the Filter page (IInstanceView::lastPlayed). One atomic per source, written with a
        relaxed store on the thread the host delivers the events on (no lock, no allocation) and read by the overlay thread; -1 until a note was played. Not state: a project reload leaves them. */
    std::atomic<int> lastNoteOnKey { -1 }, lastNoteOnVelocity { -1 };
    std::atomic<bool> playGroupDue[synthyboy_mpc::play::kGroups] { { false }, { false }, { false } };   // a selector changed (host, chunk): the display thread reports the group's proxies once
    static constexpr unsigned kPlayReportWordBits = 32;
    static_assert (std::atomic<uint32_t>::is_always_lock_free, "Play reports are marked from the audio thread");
    std::atomic<uint32_t> playRealDue[(synthyboy::kMaxParams + kPlayReportWordBits - 1) / kPlayReportWordBits] {};
    std::atomic<float> playLast[synthyboy_mpc::play::kProxies] {};                                      // the value of every proxy as the host last heard it (a host write or a report)
    int playLastTarget[synthyboy_mpc::play::kProxies] {};                                               // display thread only
    bool playLastValid = false;                                                                         // display thread only

    // The restore window: from a successful effSetChunk until the first host write to a real parameter that is not an echo, a program that is really loaded (the protected re-selection of the saved program does not end it), or kRestoreWindowMs. The host may
    // write every parameter back after it restored the chunk (values the plugin reported when the project was saved): in the window a write to a real parameter that equals what the plugin reports
    // is an echo (changes nothing, disarms nothing, even when the float round trip differs in the last bit), and a write to a selector or a Play proxy is ignored (the chunk is the authority for
    // the selectors, and a proxy write could only land on an instance other than the one it was saved for).
    static constexpr long long kRestoreWindowMs = 2000;
    static constexpr float kEchoTolerance = 1.0e-6f;
    std::atomic<long long> restoreSinceMs { -1 };
    static long long steadyMs() noexcept { return std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void restoreOpen() noexcept { restoreSinceMs.store (steadyMs(), std::memory_order_relaxed); }
    void restoreClose() noexcept { restoreSinceMs.store (-1, std::memory_order_relaxed); }
    bool restoreActive() noexcept
    {
        const long long since = restoreSinceMs.load (std::memory_order_relaxed);
        if (since < 0)
            return false;
        if (steadyMs() - since > kRestoreWindowMs)
        {
            restoreClose();
            return false;
        }
        return true;
    }


    // ---- the writes of the overlay pages (overlay/osc_ui.h): the same write as the host's own, then the display thread tells the host (audioMasterAutomate), so automation recording and the host's
    // own widgets follow. The overlay thread sets the dirty bit, the display thread reports it (one value per parameter, the latest).
    std::atomic<int> playLastSel { 0 };                          // 0 none, 1 envelope, 2 LFO: which of the two Play selectors was set last (the modulation source the UI calls "selected")
    std::atomic<uint64_t> uiDirty[synthyboy::kMaxParams / 64] {};
    std::atomic<uint64_t> uiBeginDirty[synthyboy::kMaxParams / 64] {};
    std::atomic<uint64_t> uiEndDirty[synthyboy::kMaxParams / 64] {};
    std::atomic<uint64_t> uiEditing[synthyboy::kMaxParams / 64] {};
    void uiBeginEdit (int tableIndex) noexcept
    {
        if (tableIndex < 0 || tableIndex >= static_cast<int> (synthyboy::paramCount()))
            return;
        const uint64_t mask = uint64_t { 1 } << (tableIndex & 63);
        uiBeginDirty[tableIndex >> 6].fetch_or (mask, std::memory_order_release);
        displayWake.wake();
        uiEditing[tableIndex >> 6].fetch_or (mask, std::memory_order_release);
    }
    void uiEndEdit (int tableIndex) noexcept
    {
        if (tableIndex < 0 || tableIndex >= static_cast<int> (synthyboy::paramCount()))
            return;
        const uint64_t mask = uint64_t { 1 } << (tableIndex & 63);
        uiEndDirty[tableIndex >> 6].fetch_or (mask, std::memory_order_release);
        displayWake.wake();
        uiEditing[tableIndex >> 6].fetch_and (~mask, std::memory_order_release);
    }
    void uiWrite (int tableIndex, float normalised) noexcept
    {
        if (tableIndex < 0 || tableIndex >= static_cast<int> (synthyboy::paramCount()))
            return;
        writeRealParam (this, static_cast<size_t> (tableIndex), normalised);
        uiDirty[tableIndex >> 6].fetch_or (uint64_t { 1 } << (tableIndex & 63), std::memory_order_release);
        displayWake.wake();
    }
    void uiPoll (AEffect* e)
    {
        if (! audioMaster)
            return;
        uint64_t begunHere[synthyboy::kMaxParams / 64] {};
        for (size_t w = 0; w < synthyboy::kMaxParams / 64; ++w)
        {
            if (uiBeginDirty[w].load (std::memory_order_relaxed) == 0)
                continue;
            uint64_t bits = uiBeginDirty[w].exchange (0, std::memory_order_acq_rel);
            begunHere[w] = bits;
            while (bits != 0)
            {
                const int b = __builtin_ctzll (bits);
                bits &= bits - 1;
                const int hostIdx = synthyboy_mpc::hostmap::engineToHost (static_cast<int> (w) * 64 + b);
                if (hostIdx >= 0)
                    audioMaster (e, audioMasterBeginEdit, hostIdx, 0, nullptr, 0.0f);
            }
        }
        for (size_t w = 0; w < synthyboy::kMaxParams / 64; ++w)
        {
            if (uiDirty[w].load (std::memory_order_relaxed) == 0)
                continue;
            uint64_t bits = uiDirty[w].exchange (0, std::memory_order_acq_rel);
            const uint64_t editing = uiEditing[w].load (std::memory_order_acquire) | begunHere[w];
            while (bits != 0)
            {
                const int b = __builtin_ctzll (bits);
                bits &= bits - 1;
                const int idx = static_cast<int> (w) * 64 + b;
                const int hostIdx = synthyboy_mpc::hostmap::engineToHost (idx);
                if (hostIdx >= 0)
                {
                    const bool wrap = (editing & (uint64_t { 1 } << b)) == 0;
                    if (wrap)
                        audioMaster (e, audioMasterBeginEdit, hostIdx, 0, nullptr, 0.0f);
                    audioMaster (e, audioMasterAutomate, hostIdx, 0, nullptr, qReadNorm (idx));
                    if (wrap)
                        audioMaster (e, audioMasterEndEdit, hostIdx, 0, nullptr, 0.0f);
                }
            }
        }
        for (size_t w = 0; w < synthyboy::kMaxParams / 64; ++w)
        {
            if (uiEndDirty[w].load (std::memory_order_relaxed) == 0)
                continue;
            uint64_t bits = uiEndDirty[w].exchange (0, std::memory_order_acq_rel);
            while (bits != 0)
            {
                const int b = __builtin_ctzll (bits);
                bits &= bits - 1;
                const int hostIdx = synthyboy_mpc::hostmap::engineToHost (static_cast<int> (w) * 64 + b);
                if (hostIdx >= 0)
                    audioMaster (e, audioMasterEndEdit, hostIdx, 0, nullptr, 0.0f);
            }
        }
    }

    // ---- the Q proxies (q_router.h): "Q 1" .. "Q 4" after the last Play proxy; what the four knobs of the plugin's own full-screen pages are mapped to ----
    /** The sixteen proxies: the kit's bank over SynthyBoy's parameter table (kit/q_targets.h). It reads the values through the overlay view (the parameter mirror). */
    mpckit::QProxyBank qBank { mpckit::synthyboy_adapter::Params::get() };
    // Keep the revision and in-flight restore count in one atomic snapshot.
    // A completed restore cannot rearm Q while another restore is still loading.
    static constexpr uint64_t kQRestoreCountMask = 0xffffffffu;
    static constexpr uint64_t kQRevisionStep = kQRestoreCountMask + 1;
    std::atomic<uint64_t> qBindingState { 0 }, qReadyRevision { 0 };

    struct QBindingRestore
    {
        explicit QBindingRestore (PluginInstance& instance, bool programLoad = false) noexcept : inst (instance)
        {
            inst.qBindingState.fetch_add (kQRevisionStep + 1, std::memory_order_acq_rel);
            if (programLoad)
                inst.programLoadGen.fetch_add (1, std::memory_order_acq_rel);   // before the group is cleared: the request its republish raises is this load's
            inst.qBank.setGroup (nullptr, 0);
        }

        QBindingRestore (const QBindingRestore&) = delete;
        QBindingRestore& operator= (const QBindingRestore&) = delete;

        ~QBindingRestore() { inst.qBindingState.fetch_add (kQRevisionStep - 1, std::memory_order_release); }
        PluginInstance& inst;
    };

    bool qBindingsReady() const noexcept
    {
        const auto ready = qReadyRevision.load (std::memory_order_acquire);
        return qBindingState.load (std::memory_order_acquire) == ready;
    }
    static constexpr VstInt32 qBase() noexcept { return playBase() + synthyboy_mpc::play::kParams; }
    static bool isQParam (VstInt32 index) noexcept { return index >= qBase() && index < qBase() + synthyboy_mpc::QRouter::kCount; }
    static constexpr VstInt32 nativeUiBase() noexcept { return qBase() + synthyboy_mpc::QRouter::kCount; }
    static bool isNativeUiParam (VstInt32 index) noexcept { return index >= nativeUiBase() && index < nativeUiBase() + nativeui::kCount; }
    std::atomic<float> nativeStereoMeters[nativeui::kMixerStereoFields * nativeui::kMixerStrips] {};
    std::atomic<bool> nativeMetersDue { false }, nativeModBoardDue { false };
    std::atomic<bool> mixerVisualsDue { true };   // cold state or a host write: report current visuals even while the Mixer is hidden
    std::atomic<bool> mixerHandlesDue { false };   // the masks were replaced (a state load): the display thread tells the host the 19 exported control values (nativeMixerPoll)
    float nativeUiReported[nativeui::kCount] {};   // display thread only
    std::atomic<bool> nativeMixerActive { false };   // the native Mixer strips are on screen
    int nativeVoiceDisplayedRow = -1;   // display thread only
    /** A Q group change by the user (a page or sub-tab switch) asks for the plugin-wide metadata re-read (audioMasterUpdateDisplay: the host asks the name, label, display and properties of every one of its
        parameters on its main thread). It is sent by the display tick AFTER the one that raised the request, so the page's controls are published to the host first; no timer is involved, and requests
        raised in the same tick are one refresh. A program change does not use this path: it asks for no refresh at all. */
    bool pageSwitchNamesPending = false;
    unsigned long long proxyFlushTick = 0;          // display thread only: the number of display ticks (qPoll) so far
    unsigned long long proxyNamesRequestTick = 0;   // display thread only: the tick number at the latest request
    long long proxyNamesRequestedAt = -1;   // display thread only: the first request of the pending refresh (-1 = none pending)
    std::array<std::atomic<int>, nativeui::kMixerStrips> nativeMixerSoloVisual {};
    std::array<std::atomic<int>, nativeui::kMixerStrips> nativeMixerMuteVisual {};
    nativeui::FxCellBank nativeFxCells;
    nativeui::FxChoiceBank nativeFxChoices;
    nativeui::fxheader::Bank nativeFxHeader;
    nativeui::fxchain::Bank nativeFxChain;
    nativeui::fxbands::Bank nativeFxBands;
    nativeui::lfo::Bank nativeLfo;
    uint64_t nativeLfoAnnounced = 0;
    nativeui::lfoeditor::Bank nativeLfoEditor;
    std::array<bool, nativeui::lfoeditor::kCount> nativeLfoEditorAcks {};   // display thread only
    nativeui::lfodetail::Bank nativeLfoDetail;
    std::array<bool, nativeui::lfodetail::kCount> nativeLfoDetailAcks {};   // display thread only
    static_assert (nativeui::kLfoDetailHandles == nativeui::lfodetail::kHandles);
    static_assert (nativeui::kMacroTextLines == nativeui::nativetext::kMacroLines);
    nativeui::lfopick::Bank nativeLfoPick;
    std::array<bool, nativeui::lfopick::kCount> nativeLfoPickAcks {};   // display thread only
    // Program/chunk restoration can run concurrently with the overlay. Both writers
    // publish complete banks here. Host parameter reads and audio callbacks never lock.
    std::mutex playPresentationMutex;
    std::atomic<bool> preparedOscDue { false }, preparedEnvLfoDue { false };
    bool fxPublishReadOnly = false;   // guarded by fxPresentationMutex: prepareFxPresentation() publishes the FX banks with interactive = false
    std::recursive_mutex fxPresentationMutex;   // one writer at a time into the FX banks: the overlay thread and prepareFxPresentation()
    std::atomic<bool> preparedFxDue { false };
    nativeui::playenvlfo::Bank nativePlayEnvLfo;
    std::atomic<uint64_t> playEnvLfoRevision { 0 };
    static_assert (nativeui::kPlayEnvLfoHandles == nativeui::playenvlfo::kOriginalHandles);
    static_assert (nativeui::kPlayOscHandles == nativeui::playoscui::kHandles);
    nativeui::playoscui::Bank nativePlayOsc;
    std::shared_ptr<const std::string> nativePlayOscSourceName;
    /** A display text the host reads for a handle whose value never changes (the source name of an action cell): the host re-reads such a text only when told the names changed (audioMasterUpdateDisplay).
        The overlay thread notes every new text here, the display thread asks for that refresh (pollLabelNotice). The counters are the status file lines <name>_changes, _refreshes and _discarded (the
        program epoch discards a request: the host's own re-read covers it). */
    struct LabelNotice
    {
        std::atomic<bool> changed { false };
        std::atomic<unsigned long> changes { 0 }, refreshes { 0 }, discarded { 0 };
        void note() noexcept
        {
            changes.fetch_add (1, std::memory_order_relaxed);
            changed.store (true, std::memory_order_release);
        }
        void describe (std::string& out, const char* name, const char* text) const
        {
            char line[512];
            std::snprintf (line, sizeof line, "%s: %s\n%s_changes: %lu\n%s_refreshes: %lu\n%s_discarded: %lu\n", name, text, name, changes.load (std::memory_order_relaxed), name,
                           refreshes.load (std::memory_order_relaxed), name, discarded.load (std::memory_order_relaxed));
            out += line;
        }
    };
    LabelNotice playOscLabel, oscSourceLabelNotice;
    void pollLabelNotice (LabelNotice& notice)
    {
        if (! notice.changed.exchange (false, std::memory_order_acq_rel))
            return;
        (requestNativeControlNames() ? notice.refreshes : notice.discarded).fetch_add (1, std::memory_order_relaxed);
    }
    nativeui::FilterCellBank nativeFilter;
    nativeui::NativeCellBank<nativeui::kPzActionSlots> nativePzActions;
    std::atomic<uint64_t> nativePzToolbarPreset {};
    std::atomic<int> nativePzPresentation {0};
    std::array<bool, nativeui::kPzActionSlots> nativePzAcks {};
    std::mutex oscPresentationMutex;
    std::atomic<bool> preparedOscTabDue { false }, preparedOscSettingsDue { false }, preparedOscDetailDue { false };
    nativeui::osc::Bank nativeOsc;
    nativeui::osc::SettingsBank nativeOscSettings;
    nativeui::oscdetail::Bank nativeOscDetail;
    std::array<bool, nativeui::oscdetail::kBindings> nativeOscDetailAcks {};
    std::atomic<int> nativeOscWarpMask { 0 };
    std::shared_ptr<const std::string> nativeOscSourceLabel;
    std::array<bool, nativeui::osc::kSettingsAll> nativeOscSettingAcks {};   // display thread only

    void publishOscAbcState (int warpMask, const char* label)
    {
        nativeOscWarpMask.store (warpMask, std::memory_order_relaxed);
        const char* safeLabel = label != nullptr ? label : "";
        const auto old = std::atomic_load (&nativeOscSourceLabel);
        if ((! old && safeLabel[0] == '\0') || (old && *old == safeLabel))
            return;
        std::atomic_store (&nativeOscSourceLabel, std::make_shared<const std::string> (safeLabel));
        oscSourceLabelNotice.note();   // a new header name (a Q-Link turn, the touch list, a preset, automation: every path ends in the page publishing it)
    }
    std::atomic<int> nativeMasterView { 0 };
    std::atomic<int> nativeMasterSkinPanel { nativeui::master::Main };
    // One atomic mailbox per instrument. A new capture replaces the previous pending root.
    enum { ScaleInputHidden = -3, ScaleInputOff = -2, ScaleInputArmed = -1 };
    std::atomic<int> scaleInput { ScaleInputHidden };
    nativeui::oscdetail::SnapInput oscSnapInput;
    // MIDI delivery may use multiple threads. Preserve releases for notes played before arming.
    enum { Released, Sounding, Captured };
    std::array<std::atomic<uint8_t>, 16 * 128> scaleInputKeys {};
    std::atomic<uint64_t> nativeMasterViewPreset {};
    std::atomic<float> nativeMasterValues[nativeui::master::ClearClip] {};
    std::atomic<int> nativeMasterPolyphony { 16 };
    int nativeMasterReportedPolyphony = 0;  // display thread only
    std::atomic<bool> nativeMasterClearPending { false }, nativeMasterClearAck { false };
    std::array<std::atomic<int>, nativeui::mod::kRows> nativeModRows {};
    std::atomic<bool> nativeOscWaveViewShown { false };   // kOscWaveViewShown, written by OscPageUi, read-only for the host
    nativeui::fxcpu::Flags nativeFxCpu;  // exact 0/1 FX CPU marker flags (kFxCpu + 0 .. 9), written by FxUi, read-only for the host
    std::array<std::atomic<int>, nativeui::mod::kRows> nativeModLive {};   // 0/1 per matrix row (kModLive + 0 .. 6), written by ModUi, read-only for the host
    nativeui::NativeCellBank<nativeui::kMacroTargetCount> nativeMacroTargets;
    std::atomic<uint64_t> nativeMacroTargetPreset {};
    int nativeMacroTargetAck = -1;
    nativeui::targets::Bank nativeModTargets;
    std::array<bool, nativeui::targets::kHandles> nativeModTargetAcks {};
    nativeui::NativeCellBank<nativeui::mod::kFields> nativeMod;
    nativeui::NativeCellBank<nativeui::mod::kNavigation> nativeModNavigation;
    nativeui::NativeCellBank<nativeui::moddetail::kHandles> nativeModDetailNavigation;
    nativeui::NativeCellBank<nativeui::modboard::kHandles> nativeModBoard;
    std::atomic<uint64_t> nativeModBoardPreset { 0 };
    nativeui::nativetext::Lines nativeText;           // the text lines of the Mod page (read-only native Labels)
    nativeui::nativetext::MacroLines nativeMacroText;   // the text lines of the Macros tab: the names and target counts of the cards
    std::atomic<int> nativeTextEntryContext { 0 };   // the native text keyboard: 0 closed, else textentry::kCtx* (the overlay thread writes, the display thread reports)
    nativeui::nativetext::BasicLines<2> nativeTextEntryLines;   // line 0 the title (the display string of the context), line 1 the text with its caret (the display string of the text)
    synthyboy_mpc::textentry::KeyPort nativeTextKeys;   // the key codes the host wrote (debounced), taken by the overlay page
    nativeui::choicelist::ChoiceList playListPort;   // the "Play List" codes the host wrote (debounced), taken by the Play page (native_choice_list.h)
    // ---- the native choice lists (native_choice_list.h): an opener's slot the host wrote (any host thread posts) is taken by choiceListPoll on the display thread, which fills the list cells
    // (nativeModBoard layout 2 and nativeListText) and applies a row through ChoiceList. While a list is open the overlay pages' modboard calls are ignored: choiceListMutex makes the driver and the overlay
    // thread one owner at a time (neither is the audio thread; nobody calls the host under it).
    std::mutex choiceListMutex;
    std::atomic<bool> choiceListOpen { false };   // "Choice List Open": written under choiceListMutex by the display thread, read anywhere
    std::atomic<long long> choiceListRequestedAtMs { -1000000 };   // the last opener write of the host (steadyMs): the list is about to open
    // ---- diagnostics of the choice lists (the overlay status file, diagnostics () below): atomics written by the host write path and the display thread, never allocating
    using ChoiceCloseReason = synthyboy_mpc::listcontainer::CloseReason;
    static constexpr ChoiceCloseReason kCloseNone = synthyboy_mpc::listcontainer::kCloseNone, kClosePreset = synthyboy_mpc::listcontainer::kClosePreset,
                                       kCloseScreen = synthyboy_mpc::listcontainer::kCloseScreen, kCloseApply = synthyboy_mpc::listcontainer::kCloseApply,
                                       kClosePlugin = synthyboy_mpc::listcontainer::kClosePlugin;
    std::atomic<unsigned long> choiceDiagWrites { 0 };      // the ListOpen writes of 1 the host made (before the debounce)
    std::atomic<int> choiceDiagWriteSlot { -1 };            // the slot of the last of them
    std::atomic<unsigned long> choiceDiagTaken { 0 };       // the requests the display thread took (after the debounce)
    std::atomic<int> choiceDiagSlot { -1 }, choiceDiagHandle { -1 };   // the last request taken
    std::atomic<int> choiceDiagItems { -1 }, choiceDiagCount { 0 };    // choiceItems of that request: -1 never, 0 false, 1 true; its row count
    std::atomic<int> choiceDiagCloseReason { kCloseNone };
    std::mutex choiceDiagMutex;
    char choiceDiagTitle[32] = {};                           // the title of the last choiceItems (the mutex)
    std::atomic<bool> choiceListKeepsEditor { false };   // the editor consumes a leaf while the host popup covers the page
    std::atomic<bool> nativeLfoRetireDue { false };   // the LFO page withdrew its state while a list was up or requested: nativeLfoPoll withdraws it once none is
    std::atomic<bool> nativeFilterRetireDue { false };   // the Filter page withdrew its state while a list was up or requested: nativeFilterPoll withdraws it once none is
    /** A choice list is open, or its opener was written a moment ago (the display thread has not taken it yet): the state of the page that is covered by the panel must stay. */
    bool choiceListHeld() const noexcept
    {
        return choiceListOpen.load (std::memory_order_acquire) || steadyMs() - choiceListRequestedAtMs.load (std::memory_order_acquire) < 1500;
    }
    std::atomic<bool> screenListRequested { false };   // set on host write to a screen-owned list opener until view consumes/closes it
    // ---- the list panel: the list is a part of the page (skin `nativeListPanel`, gated on "Choice List Open")
    nativeui::nativetext::BasicLines<1> nativeListTitle;   // "List Title": its display string is the title of the open list
    unsigned long long listEndSeen = 0;                    // display thread only: the count of listend::count() already handled (a leaf row of a view-owned list, "List Close", the tab change)
    std::atomic<bool> listUp { false };                    // the list state the status lines show
    std::atomic<long long> listOpenedMs { -1 }, listClosedMs { -1 };   // steadyMs() of the last open and the last close
    /** A list is open: a choice list session, or a list a view published (modboard layout 2). The value of "Choice List Open". */
    bool listIsUp() const noexcept { return choiceListOpen.load (std::memory_order_acquire) || nativeModBoard.layout() == 2 || screenListRequested.load (std::memory_order_acquire); }
    /** The stamp of the status lines: the edges of listIsUp (display thread, from the report of "Choice List Open"). */
    void listNote (bool up) noexcept
    {
        if (listUp.exchange (up, std::memory_order_acq_rel) != up)
            (up ? listOpenedMs : listClosedMs).store (steadyMs(), std::memory_order_release);
    }
    /** The title of the open list into "List Title": the top level title of a choice list session, the page title of a view-owned list while it is not on a deeper level (the group name shows in `Title Deeper`). */
    void listUpdateTitle() noexcept
    {
        char title[nativeui::nativetext::kRowLen] {};
        if (choiceListOpen.load (std::memory_order_acquire))
        {
            const std::lock_guard<std::mutex> owner (choiceListMutex);
            std::snprintf (title, sizeof title, "%s", std::as_const (*choiceSession).items().title);
        }
        else if (! nativeListText.copy (-1, title, sizeof title) || ((nativeListStateBits.load (std::memory_order_acquire) >> nativeui::liststate::kDeeperLevel) & 1u) != 0u)
            return;   // no list, or a deeper level: the title stays
        nativeListTitle.set (0, title);
    }
    std::atomic<bool> nativeOverlayReporting { false };
    std::atomic<int> nativeScreen { -1 };         // the overlay view of this instance's page on screen (IInstance::nativeScreenShown): -1 none identified / hidden, -2 another instance's page
    std::unique_ptr<nativeui::choicelist::ChoiceList> choiceSession = std::make_unique<nativeui::choicelist::ChoiceList>();
    mutable std::array<nativeui::FxCell, nativeui::oscdetail::kMenus> oscDetailListHeld {};   // display thread only: see oscDetailListCell
    mutable std::array<nativeui::FxCell, nativeui::oscdetail::kCells> oscDetailValueHeld {};   // the same for the value cells of the grid (the Setup choices)
    std::unique_ptr<nativeui::choicelist::Items> choiceCheck = std::make_unique<nativeui::choicelist::Items>();          // display thread only: the rows again when a row is applied
    bool nativeListWasUp = false;            // display thread only: a list was shown at the last poll (the edges schedule the host's program-name refresh)
    double nativeListRefreshAtMs = -1.0;     // display thread only: when to ask the host to read the program name again (-1: nothing due)
    uint64_t choiceListPreset = 0;   // display thread only: the state generation the open list was built for
    bool choiceListFromMixer = false; // display thread only: the origin survives a popup covering the native markers
    int choiceListScreen = -1;       // display thread only: the overlay view it was opened on (-1: not known)
    synthyboy_mpc::listcontainer::SessionWatch choiceListWatch;   // display thread only: what the list container watches of the open session (the popup: its page markers)
    bool choiceItems (int hostIndex, nativeui::choicelist::Items& items, int& current, bool fromMixer = false) const;
    bool buildWarpItems (int paramIndex, nativeui::choicelist::Items& items, int& current) const;
    static bool isWarpTypeParam (int paramIndex) noexcept;
    void applyChoiceSelection (AEffect* e, int handle, float chosen, bool fromMixer = false);
    void choiceListPoll (AEffect* e, double nowMsOverride = -1.0);
    void choiceListPublish() noexcept;
    /** Stores the 0/1 flags of the open list page (nativeui::liststate + kListCurrent) and marks the cells due when they changed; the caller holds choiceListMutex. */
    void publishListState (const nativeui::liststate::State& state) noexcept
    {
        uint32_t bits = 0;
        if (state.active)
        {
            for (int r = 0; r < nativeui::modboard::kListRows; ++r)
            {
                if (state.rowOpensLevel[r])
                    bits |= (1u << nativeui::liststate::arrowBit (r));
                if (state.rowCurrent[r])
                    bits |= (1u << nativeui::liststate::currentBit (r));
            }
            if (state.deeperLevel)
                bits |= (1u << nativeui::liststate::kDeeperLevel);
            if (state.hasPrev)
                bits |= (1u << nativeui::liststate::kHasPrev);
            if (state.hasNext)
                bits |= (1u << nativeui::liststate::kHasNext);
        }
        if (nativeListStateBits.exchange (bits, std::memory_order_release) != bits)
            nativeModBoardDue.store (true, std::memory_order_release);
    }
    void choiceListClose (int reason = kClosePlugin) noexcept;
    std::atomic<float> nativeMacroSubpage { 0.0f };   // exactly 0 on the cards page of the Macros tab, exactly 1 while its targets / list / keyboard page is open (the gate of the native base page)
    nativeui::nativetext::ListText nativeListText;    // the rows of the lists of the oscillator pages (the modulation picker's cells)
    std::atomic<uint32_t> nativeListStateBits { 0 };  // 0/1 flags of the open list page (nativeui::liststate): row arrows, current flags, deeper level, has prev, has next
    nativeui::NativeCellBank<nativeui::kNoteMaskHandles> nativeNoteMask;   // the twelve notes of the transpose snap and the gate
    std::atomic<uint64_t> nativeNoteMaskPreset { 0 };
    std::atomic<bool> nativeNoteMaskDue { false };
    std::atomic<int> nativeModSourceGroup { 0 }, nativeModDestinationGroup { 0 };
    std::array<int, nativeui::mod::kNavigation> nativeModReportedChoices {};   // display thread only
    std::shared_ptr<const synthyboy_mpc::overlay::OscContentSnapshot> nativeModReportedContent;   // display thread only
    nativeui::env::Bank nativeEnvEditor;
    std::atomic<int> nativeEnvTargetCount { 0 };
    int nativeEnvTargetCountReported = -1;
    std::atomic<int> nativeEnvTagCount { 0 };   // the tags the Env tab shows (0..3), read-only gate of the tag Labels
    int nativeEnvTagCountReported = -1;
    nativeui::voice::Bank nativeVoice;
    uint64_t nativeOscAnnounced = 0;
    std::atomic<float> nativeFilterCurve[nativeui::kFilterCurveStateValues] {};
    std::atomic<int> nativeFilterIndicators[nativeui::kFilterIndicators] {};
    static_assert (nativeui::kFilterIndicatorBase - nativeui::kFilterValueBase == nativeui::FilterSlots);
    static_assert (nativeui::kOscBase - nativeui::kFilterIndicatorBase == nativeui::kFilterIndicators);

    static const synthyboy::ParamInfo* nativeLfoInfo (int field) noexcept
    {
        namespace n = nativeui::lfo;
        static constexpr const char* keys[n::kCount] {
            "lfo1.shape", "rlfo1.style", "lfo1.smooth", "lfo1.smooth_time", nullptr, nullptr,
            "lfo1.rate", "lfo1.division", "lfo1.fade_in", "lfo1.sync", "lfo1.sync_type", "rlfo1.sync_type",
            "lfo1.phase", "lfo1.delay", "lfo1.host", "lfo1.direction", "lfo1.swing", "lfo1.stereo",
            "lfo1.mono", "rlfo1.stereo", "lfo1.keytrack_transpose", "lfo1.keytrack_tune"
        };
        // the keys are looked up once per process: the callers ask per field on every publish and on every host query
        struct Table { const synthyboy::ParamInfo* info[n::kCount]; };
        static const Table table = []() noexcept
        {
            Table t {};
            for (int f = 0; f < n::kCount; ++f)
                t.info[f] = keys[f] == nullptr ? nullptr : synthyboy::findParamByKey (keys[f]);
            return t;
        }();
        return field >= 0 && field < n::kCount ? table.info[field] : nullptr;
    }

    float nativeFilterValue (int slot) const noexcept
    {
        const auto cell = nativeFilter.at (slot).cell();
        if (cell.target < 0 || slot == nativeui::FilterAction)
            return 0.0f;
        if (slot >= nativeui::FilterPoint && slot < nativeui::FilterLegato)
            return nativeFilterCurve[slot - nativeui::FilterPoint].load (std::memory_order_relaxed);
        return qReadNorm (cell.target);
    }

    float nativeModNavigationValue (int field) const noexcept
    {
        namespace n = nativeui::mod;
        if (field == n::Mode)
            return static_cast<float> (nativeModNavigation.layout()) / n::kLastMode;
        if (field == n::SourceGroup)
            return static_cast<float> (nativeModSourceGroup.load (std::memory_order_relaxed)) / n::kLastSourceGroup;
        if (field == n::DestinationGroup)
            return static_cast<float> (nativeModDestinationGroup.load (std::memory_order_relaxed)) / n::kLastDestinationGroup;
        return 0.0f;
    }

    bool externalDestinationLabel(int parameter,char* out,size_t cap) const
    {
        if(parameter<0||parameter>=static_cast<int>(synthyboy::paramCount())||paramMirror[parameter].load(std::memory_order_relaxed)!=0)return false;
        try
        {
            for(int slot=0;slot<synthyboy::kNumModSlots;++slot)
                if(synthyboy::modSlotParams(slot).destination==parameter)
                {
                    const auto t=overlayView.externalTarget(slot);
                    if(!t.valid())return false;
                    const auto block=overlayView.externalBlocked(slot);
                    const char* status=overlayView.externalArmed(slot)?"":block==synthyboy_mpc::ExternalBlock::Cycle?" CYCLE":block==synthyboy_mpc::ExternalBlock::Busy?" BUSY":" OFF";
                    if(t.target=="local")std::snprintf(out,cap,"EXT%s SB #%d %s",status,t.track-128,t.parameterName.c_str());
                    else std::snprintf(out,cap,"EXT%s %d %s",status,t.track,t.parameterName.c_str());
                    return true;
                }
        }
        catch(...) {return false;}
        return false;
    }

    int nativeModDisplayChoice (int field, nativeui::FxCell cell) const noexcept
    {
        namespace n = nativeui::mod;
        if (field < n::kHeaderNavigation || cell.target < 0
            || (field - n::kHeaderNavigation) % n::kRowNavigation == n::OpenMore)
            return 0;
        const int value=static_cast<int>(paramMirror[cell.target].load(std::memory_order_relaxed));
        if(value==0&&(field-n::kHeaderNavigation)%n::kRowNavigation==n::OpenDestination)
        {char label[96]{};if(externalDestinationLabel(cell.target,label,sizeof label)){uint32_t h=2166136261u;for(const unsigned char* c=reinterpret_cast<const unsigned char*>(label);*c;++c)h=(h^*c)*16777619u;return -1-static_cast<int>(h&0x3fffffffu);}}
        return value;
    }

    float nativeVoiceValue (int field, nativeui::FxCell cell) const noexcept
    {
        namespace n = nativeui::voice;
        const int target = cell.target;
        if (target < 0)
            return 0.0f;
        if (field == n::kValue)
            return qReadNorm (target);
        const int last = field == n::kRow ? n::kRows - 1 : n::kSteps - 1;
        return static_cast<float> (target) / last;
    }

    static int nativeOscSettingField (int offset) noexcept
    {
        if (nativeui::isOscAbcSettingOffset (offset))
            return nativeui::osc::kSettings + offset - nativeui::kOscAbcSettings;
        return offset >= nativeui::kOscSettings && offset < nativeui::kOscRoutingBySource ? offset - nativeui::kOscSettings : -1;
    }

    float nativeOscSettingValue (nativeui::FxCell cell) const noexcept
    {
        const auto plain = cell.target >= 0 ? paramMirror[cell.target].load (std::memory_order_relaxed) : 0.0f;
        return synthyboy_mpc::overlay::OscUi::nativeSettingsValue (cell, plain);
    }

    static constexpr int kUnmappedPlayEnvLfoField = -2;

    static constexpr int nativePlayEnvLfoField (int offset) noexcept
    {
        if (offset == nativeui::kPlayLfoStandardSync)
            return nativeui::playenvlfo::StandardSync;
        if (offset == nativeui::kPlayLfoRetrig)
            return nativeui::playenvlfo::Retrig;
        // The first handle (-1) is the view. Appended or reserved VST handles
        // do not belong to this panel, even when no earlier handler consumed them.
        if (offset < nativeui::kPlayEnvLfo || offset >= nativeui::kPlayOsc)
            return kUnmappedPlayEnvLfoField;
        return offset - nativeui::kPlayEnvLfo - 1;
    }

    float nativePlayEnvLfoValue (int field) const noexcept
    {
        namespace n = nativeui::playenvlfo;
        if (field == n::Choose)
            return nativePlayEnvLfo.selection();
        const int target = nativePlayEnvLfo.at (field).cell().target;
        if (field == n::StandardSync && target >= 0)
        {
            const int sync = static_cast<int> (std::lround (paramMirror[target].load (std::memory_order_relaxed)));
            return static_cast<float> (synthyboy_mpc::ui::lfo::syncModeOf (sync)) / 2.0f;
        }
        return target >= 0 ? qReadNorm (target) : 0.0f;
    }

    float nativePlayOscValue (int field, nativeui::FxCell cell) const noexcept
    {
        if (cell.target < 0)
            return 0.0f;
        const float plain = paramMirror[cell.target].load (std::memory_order_relaxed);
        if (field == nativeui::playoscui::Route)
            return plain / nativeui::osc::kLastRoute;
        return synthyboy_mpc::overlay::OscUi::nativeSettingsValue (cell, plain);
    }

    static int oscDetailField (int handle) noexcept
    {
        namespace n = nativeui::oscdetail;
        if (handle >= n::kNavigation) return n::kBack + handle - n::kNavigation;
        if (handle >= n::kKind) return handle - n::kKind;
        return handle - n::kValue;
    }

    float oscDetailPresentationValue (int offset) const noexcept
    {
        namespace n = nativeui::oscdetail;
        if (offset == nativeui::kOscRootLoadView)
            return nativeOscDetail.at (n::kRootLoad).cell().target >= 0 ? 1.0f : 0.0f;
        const int view = nativeOscDetail.layout();
        const auto kindAt = [this] (int field) { return n::kind (nativeOscDetail.at (field).cell().kind); };
        if (offset == nativeui::kOscSetupPitchPanel && view == n::Setup)
        {
            // Wave pitch mode or the non-wave pitch controls in the same card.
            const int mode = kindAt (0);
            return mode == n::Choice || (mode == n::Empty && kindAt (8) == n::Number && kindAt (2) == n::Toggle) ? 1.0f : 0.0f;
        }
        if (offset == nativeui::kOscDetailModeCaption && (view == n::Graph || view == n::GraphWithLoad))
        {
            const int kind = nativeOscDetail.at (n::slot (0, 1)).cell().kind;
            return kind == n::RadioDensityMode ? 1.0f : 0.0f;
        }
        return 0.0f;
    }

    nativeui::FxCell oscDetailCell (int handle) const noexcept
    {
        namespace n = nativeui::oscdetail;
        return handle >= n::kMenusBase ? nativeOscDetail.domain (n::kFirstMenuKind + handle - n::kMenusBase).cell()
                                        : nativeOscDetail.at (oscDetailField (handle)).cell();
    }

    /** The cell a list of an oscillator detail menu is bound to. The host hides the page markers while its list is up and the overlay then replaces the published detail page, so the cell seen at the opening stays the binding of the open list (display thread only: the opening, the recheck and the apply). */
    nativeui::FxCell oscDetailListCell (int handle) const noexcept
    {
        namespace n = nativeui::oscdetail;
        const auto live = oscDetailCell (handle);
        if (handle < n::kValue || (handle >= n::kKind && handle < n::kMenusBase))
            return live;
        auto& held = handle < n::kMenusBase ? oscDetailValueHeld[handle - n::kValue] : oscDetailListHeld[handle - n::kMenusBase];
        if (live.target >= 0)
            held = live;
        return live.target < 0 && choiceListOpen.load (std::memory_order_acquire) ? held : live;
    }

    float oscDetailValue (int handle, nativeui::FxCell cell) const noexcept
    {
        namespace n = nativeui::oscdetail;
        if (handle >= n::kKind && handle < n::kNavigation)
            return static_cast<float> (n::kind (cell.kind)) / n::kVisualKinds;
        if (cell.target < 0 || (handle >= n::kNavigation && handle < n::kMenusBase) || cell.kind == n::Action)
            return 0.0f;
        if (cell.kind == n::SnapHardware)
            return oscSnapInput.armed (cell.target) ? 1.0f : 0.0f;
        const float plain = paramMirror[cell.target].load (std::memory_order_relaxed);
        if (cell.kind == n::Semitone)
            return (synthyboy_mpc::overlay::OscUi::semOf (static_cast<int> (std::lround (plain))) + 11.0f) / 22.0f;
        if (cell.kind == n::Snap)
            return (static_cast<int> (std::lround (plain)) & 4096) != 0 ? 1.0f : 0.0f;
        if (cell.kind == n::SnapRoot)
            return static_cast<float> (std::clamp (cell.source, 0, 11)) / 11.0f;
        if (cell.kind == n::SnapScale)
            return static_cast<float> (std::clamp (cell.source, 0, n::snap::kScales - 1)) / static_cast<float> (n::snap::kScales - 1);
        if (cell.kind == n::RadioPitchMode)
        {
            // The retired Step mode has no button. Its saved engine value stays intact until edited.
            const int mode = static_cast<int> (std::lround (plain));
            return static_cast<float> (n::pitchRadioIndex (mode)) / 2.0f;
        }
        return qReadNorm (cell.target);
    }

    float nativeModTargetValue (int field, nativeui::FxCell cell) const noexcept
    {
        namespace n = nativeui::targets;
        if (field == n::kView)
            return static_cast<float> (nativeModTargets.layout()) / n::kLastFrame;
        if (field == n::kPageGate)
        {
            const auto page = nativeModTargets.at (n::Page).cell();
            if (page.target < 0)
                return 0.0f;
            return page.source == 0 ? 1.0f : page.source == page.target - 1 ? 1.0f / 3.0f : 2.0f / 3.0f;
        }
        if (field == n::kPrevPage)
            return 0.0f;
        if (field >= n::kRowGate && field < n::kHandles)
        {
            const auto amount = nativeModTargets.at (n::field (field - n::kRowGate, n::Amount)).cell();
            return amount.target < 0 ? 0.0f : nativeModTargets.mode() == n::Targets ? 1.0f : 0.5f;
        }
        if (field < n::FirstRow || cell.target < 0)
            return 0.0f;
        switch ((field - n::FirstRow) % n::RowFields)
        {
            case n::Amount:
            case n::Polarity: return qReadNorm (cell.target);
            case n::Active: return 1.0f - qReadNorm (cell.target);
            default: return 0.0f;
        }
    }

    /** The filter routing (0 Parallel, 1 F1 to F2, 2 F2 to F1): the current choice of the Filter chain menu. */
    int filterRoutingChoice() const noexcept
    {
        static const int index = [] {
            const auto* route = synthyboy::findParamByKey ("filter.routing");
            return route != nullptr ? static_cast<int> (route - synthyboy::paramTable()) : -1;
        }();
        return index < 0 ? 0 : std::clamp (static_cast<int> (paramMirror[index].load (std::memory_order_relaxed) + 0.5f), 0, nativeui::kFilterChainLastChoice);
    }

    /** The note `bit` of the mask of the transpose snap (0 / 1), read from the engine parameter the cells are bound to. */
    float nativeNoteMaskValue (int bit) const noexcept
    {
        const int target = nativeNoteMask.at (bit).cell().target;
        if (target < 0 || target >= static_cast<int> (synthyboy::paramCount()))
            return 0.0f;
        const int mask = static_cast<int> (std::lround (synthyboy::fromNormalised (synthyboy::paramTable()[target], qReadNorm (target)))) & 4095;
        return ((mask >> bit) & 1) != 0 ? 1.0f : 0.0f;
    }

    float nativeUiValue (int offset) const noexcept
    {
        if (nativeui::isNativeTextOffset (offset))
            return nativeText.value (nativeui::nativeTextLine (offset));
        if (nativeui::isMacroTextOffset (offset))
            return nativeMacroText.value (offset - nativeui::kMacroText);
        if (offset == nativeui::kMacroSubpage)
            return nativeMacroSubpage.load (std::memory_order_relaxed);
        if (nativeui::isTextGateOffset (offset))
            return nativeText.value (nativeui::textGateLine (offset - nativeui::kTextGate)) > 0.0f ? 1.0f : 0.0f;
        if (offset == nativeui::kTextEditContext)
            return synthyboy_mpc::textentry::valueOfContext (nativeTextEntryContext.load (std::memory_order_relaxed), nativeui::kTextEditContexts);
        if (offset == nativeui::kTextEditKey || offset == nativeui::kPlayList || nativeui::isChoiceListOffset (offset))
            return 0.0f;
        if (offset == nativeui::kChoiceListOpen)
            return synthyboy_mpc::listcontainer::ListContainer::current().gateValue (choiceListOpen.load (std::memory_order_acquire), nativeModBoard.layout() == 2);   // Show the panel only once the owner publishes rows. The controller tracks pending openers separately.
        if (offset == nativeui::kListClose)
            return 0.0f;
        if (offset == nativeui::kListTitle)
            return nativeListTitle.value (0);
        if (offset == nativeui::kTextEditText)
            return nativeTextEntryLines.value (1);
        if (nativeui::isNoteMaskOffset (offset))
        {
            const int field = offset - nativeui::kNoteMask;
            return field == nativeui::kNoteMaskHandles - 1 ? (nativeNoteMask.layout() != 0 ? 1.0f : 0.0f) : nativeNoteMaskValue (field);
        }
        if (nativeui::isLfoPickOffset (offset))
        {
            namespace n = nativeui::lfopick;
            const int handle = offset - nativeui::kLfoPick;
            return handle == n::kViewHandle ? static_cast<float> (nativeLfoPick.view()) / n::LastView
                                            : nativeLfoPick.value (n::handleField (handle));
        }
        if (nativeui::isFxBandsOffset (offset))
            return nativeFxBands.value (offset - nativeui::kFxBandLanes);
        if (offset == nativeui::kLfoTargetsAction)
            return 0.0f;
        if (offset == nativeui::kFxEditorPower)
            return nativeFxHeader.state().on() ? 1.0f : 0.0f;
        if (nativeui::isFilterChainMenu (offset))
            return static_cast<float> (filterRoutingChoice()) / nativeui::kFilterChainLastChoice;
        if (nativeui::isMixerStereoOffset (offset))
            return nativeStereoMeters[offset - nativeui::kMixerStereoBase].load (std::memory_order_relaxed);
        if (nativeui::isModLiveOffset (offset))
            return nativeModLive[offset - nativeui::kModLive].load (std::memory_order_relaxed) != 0 ? 1.0f : 0.0f;
        if (nativeui::isFxCpuOffset (offset))
            return nativeFxCpu.value (offset - nativeui::kFxCpu);
        if (offset == nativeui::kOscWaveView)
            return tabViewState[synthyboy_mpc::overlay::IInstanceView::kTabViewWaveView].load (std::memory_order_relaxed) > 0 ? 1.0f : 0.0f;
        if (offset == nativeui::kOscWaveViewShown)
            return nativeOscWaveViewShown.load (std::memory_order_acquire) ? 1.0f : 0.0f;
        if (offset == nativeui::kContentUndoRev)
        {
            const int wanted = contentUndoWanted.load (std::memory_order_acquire);   // a step that is asked for and not applied yet is what the host reads back
            return static_cast<float> (wanted >= 0 ? wanted : contentUndo.rev()) / 255.0f;
        }
        if (nativeui::isModDetailControlOffset (offset))
        {
            const int field = offset - nativeui::kModDetailControl;
            if (field == nativeui::moddetail::Confirm)
            {
                return (nativeModDetailNavigation.layout()
                        && nativeModDetailNavigation.at (nativeui::moddetail::Confirm).cell().source > 0) ? 1.0f : 0.0f;
            }
            return 0.0f;
        }
        if (nativeui::isModBoardControlOffset (offset))
        {
            const int field = nativeui::modBoardField (offset);
            if (field == nativeui::modboard::Gate)
                return nativeModBoard.layout() == 1 ? 1.0f : 0.0f;
            if (field == nativeui::modboard::ListGate)
                return nativeModBoard.layout() == 2 ? 1.0f : 0.0f;
            if (field >= nativeui::modboard::ListRowGate)
                return nativeModBoard.layout() == 2 && nativeModBoard.at (field).cell().target >= 0 ? 1.0f : 0.0f;
            return 0.0f;
        }
        if (const int bit = nativeui::listFlagBit (offset); bit >= 0)
            return (nativeListStateBits.load (std::memory_order_acquire) & (1u << bit)) != 0 ? 1.0f : 0.0f;
        if (nativeui::isMixerSoloVisualOffset (offset))
        {
            const int strip = offset - nativeui::kMixerSoloVisual;
            return static_cast<float> (std::clamp (nativeMixerSoloVisual[strip].load (std::memory_order_acquire),
                                                   0, nativeui::mixer::kLastVisualState))
                / nativeui::mixer::kLastVisualState;
        }
        if (nativeui::isMixerMuteVisualOffset (offset))
        {
            const int strip = offset - nativeui::kMixerMuteVisual;
            return static_cast<float> (std::clamp (nativeMixerMuteVisual[strip].load (std::memory_order_acquire),
                                                   0, nativeui::mixer::kLastVisualState))
                / nativeui::mixer::kLastVisualState;
        }
        if (nativeui::isMixerControlOffset (offset))
        {
            const int idx = offset - nativeui::kMixerControl;
            if (idx < nativeui::mixer::kMute)
            {
                const int strip = idx - nativeui::mixer::kSolo;
                return mixerBit (strip, true) ? 1.0f : 0.0f;
            }
            else
            {
                const int strip = idx - nativeui::mixer::kMute;
                return mixerBit (strip, false) ? 1.0f : 0.0f;
            }
        }
        if (nativeui::isMacroTargetOffset (offset))
            return 0.0f;
        if (nativeui::isOscWarpEnabledOffset (offset))
        {
            const int bit = offset == nativeui::kOscWarp1Enabled ? 1 : 2;
            return nativeOscSettings.layout() >= nativeui::osc::SettingsWavetable
                && (nativeOscWarpMask.load (std::memory_order_relaxed) & bit) != 0 ? 1.0f : 0.0f;
        }
        if (offset == nativeui::kModSourceAddPosition)
        {
            const auto add = nativeModTargets.at (nativeui::targets::Add).cell();
            return add.target < 0 ? 0.0f : static_cast<float> (add.source) / nativeui::targets::kAddInToolbar;
        }
        if (nativeui::isModTargetsOffset (offset))
        {
            const int field = offset - nativeui::kModTargets;
            return nativeModTargetValue (field, nativeModTargets.at (field).cell());
        }
        if (nativeui::isOscDetailPresentationOffset (offset))
            return oscDetailPresentationValue (offset);
        if (offset == nativeui::kFilterDualAvailable)
            return nativeFilterIndicators[0].load (std::memory_order_relaxed) >= nativeui::kFilterDualAvailableBit ? 1.0f : 0.0f;
        if (nativeui::isPzToolbarOffset (offset))
        {
            const int state = nativePzPresentation.load (std::memory_order_acquire);
            return offset == nativeui::kPzSource ? static_cast<float> (state & 3) / 2.0f
                 : offset == nativeui::kPzAvailability ? static_cast<float> (state >> 2) / 3.0f : 0.0f;
        }
        if (offset == nativeui::kMasterScaleInput)
            return scaleInput.load() >= ScaleInputArmed ? 1.0f : 0.0f;
        if (nativeui::isOscDetailOffset (offset))
        {
            namespace n = nativeui::oscdetail;
            const int handle = offset - nativeui::kOscDetail;
            return handle == n::kView ? static_cast<float> (nativeOscDetail.layout()) / n::LastFrame
                                     : oscDetailValue (handle, oscDetailCell (handle));
        }
        if (offset >= nativeui::kPlayOsc && offset < nativeui::kPlayLfoStandardSync)
        {
            namespace n = nativeui::playoscui;
            const int handle = offset - nativeui::kPlayOsc;
            const int view = nativePlayOsc.view();
            if (handle == 0)
                return static_cast<float> (n::Bank::frame (view)) / n::kLastView;
            if ((handle - 1) / n::kFields + 1 != n::Bank::source (view))
                return 0.0f;
            const int field = (handle - 1) % n::kFields;
            return nativePlayOscValue (field, nativePlayOsc.at (field).cell());
        }
        if (offset >= nativeui::kPlayEnvLfo)
        {
            const int field = nativePlayEnvLfoField (offset);
            if (field == kUnmappedPlayEnvLfoField)
                return 0.0f;
            return field < 0 ? static_cast<float> (nativePlayEnvLfo.layout()) / nativeui::playenvlfo::LastView
                             : nativePlayEnvLfoValue (field);
        }
        if (offset >= nativeui::kLfoDetail)
        {
            namespace n = nativeui::lfodetail;
            const int handle = offset - nativeui::kLfoDetail;
            const auto display = nativeLfoDetail.display();
            switch (handle)
            {
                case n::kViewHandle: return static_cast<float> (display.view) / n::LastView;
                case n::kPointState: return static_cast<float> (display.point) / n::LastPointState;
                case n::kHeaderBack: return display.headerBack ? 1.0f : 0.0f;
                case n::kVisibleRows: return static_cast<float> (display.rows) / n::kRows;
                default: return nativeLfoDetail.value (n::handleField (handle));
            }
        }
        if (offset >= nativeui::kFxChain)
            return nativeFxChain.value (offset - nativeui::kFxChain);
        if (offset >= nativeui::kLfoEditor)
        {
            namespace n = nativeui::lfoeditor;
            const int field = offset - nativeui::kLfoEditor;
            if (field == n::kView)
                return nativeLfoEditor.display().shown ? 1.0f : 0.0f;
            if (field == n::kScale)
                return nativeLfoEditor.display().scale ? 1.0f : 0.0f;
            if (field >= n::kAvailability)
                return nativeLfoEditor.at (n::kOptional[field - n::kAvailability]).cell().target >= 0 ? 1.0f : 0.0f;
            return nativeLfoEditor.value (field - n::kValues);
        }
        if (const int field = nativeOscSettingField (offset); field >= 0)
            return nativeOscSettingValue (nativeOscSettings.at (field).cell());
        if (offset >= nativeui::kOscAbcTitle && offset < nativeui::kFxHeader)
            return offset == nativeui::kOscAbcTitle ? nativeOsc.snapshot().abcTitleValue() : 0.0f;
        if (offset >= nativeui::kFxHeader)
        {
            namespace h = nativeui::fxheader;
            const int field = offset - nativeui::kFxHeader;   // ONE retargeted header: the handle IS the field
            if (field >= h::kFields)
                return 0.0f;
            if (h::State::isChoiceField (field))
                return nativeFxChoiceValue (field);
            return nativeFxHeader.value (field);
        }
        if (offset >= nativeui::kOscRoutingBySource)
            return nativeOsc.snapshot().routingValue (offset - nativeui::kOscRoutingBySource + 1);
        if (offset == nativeui::kOscSettingsView)
            return static_cast<float> (nativeOscSettings.layout()) / nativeui::osc::kLastSettings;
        if (offset >= nativeui::kMasterOutput)
        {
            namespace m = nativeui::master;
            const int field = offset - nativeui::kMasterOutput;
            if (field == m::Limiter)
                return outputStage.limiter() ? 1.0f : 0.0f;
            return field == m::ClearClip ? 0.0f : nativeMasterValues[field].load (std::memory_order_relaxed);
        }
        if (offset >= nativeui::kOscPower)
            return nativeOsc.snapshot().powerValue (offset - nativeui::kOscPower + 1);
        if (offset >= nativeui::kVoiceSequence)
        {
            const int field = offset - nativeui::kVoiceSequence;
            return nativeVoiceValue (field, nativeVoice.displayCell (field));
        }
        if (offset >= nativeui::kModNavigation)
            return nativeModNavigationValue (offset - nativeui::kModNavigation);
        if (offset == nativeui::kPlayLfoStandard)
            return playLfoIsStandard() ? 1.0f : 0.0f;
        if (offset == nativeui::kEnvView)
            return static_cast<float> (nativeEnvEditor.layout());
        if (offset >= nativeui::kEnvFields)
            return nativeEnvValue (offset - nativeui::kEnvFields, nativeEnvEditor.at (offset - nativeui::kEnvFields).cell().target);
        if (offset >= nativeui::kModFields)
        {
            const int real = nativeMod.at (offset - nativeui::kModFields).cell().target;
            return real >= 0 ? qReadNorm (real) : 0.0f;
        }
        if (offset >= nativeui::kModRows)
            return static_cast<float> (nativeModRows[offset - nativeui::kModRows].load (std::memory_order_relaxed)) / nativeui::mod::kLastSlot;
        if (offset == nativeui::kModView)
            return static_cast<float> (nativeMod.layout()) / nativeui::mod::kLastView;
        if (offset == nativeui::kMasterView)
            return static_cast<float> (nativeMasterSkinPanel.load (std::memory_order_relaxed)) / nativeui::master::kLastFrame;
        if (offset >= nativeui::kOscBase)
            return nativeOsc.snapshot().value (offset - nativeui::kOscBase);
        if (offset == nativeui::kFilterBase)
            return static_cast<float> (nativeFilter.layout()) / nativeui::kFilterLastViewFrame;
        if (offset >= nativeui::kFilterIndicatorBase)
            return static_cast<float> (nativeFilterIndicators[offset - nativeui::kFilterIndicatorBase].load (std::memory_order_relaxed) & nativeui::kFilterIndicatorLastFrame) / nativeui::kFilterIndicatorLastFrame;
        if (offset >= nativeui::kFilterValueBase)
            return nativeFilterValue (offset - nativeui::kFilterValueBase);
        if (offset >= nativeui::kLfoBase)
            return nativeLfo.value (offset - nativeui::kLfoBase);
        if (offset >= nativeui::kFxValueBase)
        {
            if (offset == nativeui::kFxLayout)
                return static_cast<float> (nativeFxCells.layout()) / nativeui::kFxLayoutLast;
            if (offset >= nativeui::kFxKindBase && offset < nativeui::kFxLayout)
                return static_cast<float> (nativeui::fxSlotKind (nativeFxCells.at (offset - nativeui::kFxKindBase).cell().kind)) / nativeui::kFxSlotKindLast;
            if (offset == nativeui::kFilterStyleMode)
                return nativeFilterStyleMode();
            const auto menu = nativeFilterMenu (offset);
            if (menu.slot >= 0)
                return nativeFxValue (menu.cell());
            return nativeFxValue (nativeFxEndpoint (offset).cell());
        }
        return 0.0f;
    }

    float nativeEnvValue (int field, int target) const noexcept
    {
        namespace n = nativeui::env;
        if (field == n::TagCount)   // read-only gate: shown tags / 3 (no cell behind it)
            return static_cast<float> (std::min (nativeEnvTagCount.load (std::memory_order_relaxed), 3)) / 3.0f;
        if (target < 0 || field == n::Targets || field == n::Fit)   // the two header buttons are actions: every press is a new write
            return 0.0f;
        return qReadNorm (target);
    }

    /** Filter MODEL and STYLE each use one handle; the STYLE cell carries its current model. */
    nativeui::FilterCellBank::Snapshot nativeFilterMenu (int offset) const noexcept
    {
        if (offset == nativeui::kFilterStyleMenu)
            return nativeFilter.at (nativeui::FilterStyle);
        if (offset == nativeui::kFxDomainBase + nativeui::kFxModel)
            return nativeFilter.at (nativeui::FilterModel);
        return {};
    }

    float nativeFilterStyleMode() const noexcept
    {
        const auto cell = nativeFilter.at (nativeui::FilterStyle).cell();
        const int model = nativeui::fxStyleModel (cell.kind);
        if (cell.target < 0 || model < 0)
            return 0.0f;
        return synthyboy::filters::filterModelStyleCount (model) > 1 ? 1.0f : 0.5f;
    }

    /** The unified control slot (Parameter kFxValueBase + 0..9) of the effect panel; the domain handles belong to the Filter tab alone (nativeFilterMenu). */
    nativeui::FxCellBank::Snapshot nativeFxEndpoint (int offset) const noexcept
    {
        if (offset >= nativeui::kFxValueBase && offset < nativeui::kFxValueBase + nativeui::kFxSlotCount)
        {
            const auto snapshot = nativeFxCells.at (offset - nativeui::kFxValueBase);
            if (nativeui::fxCellProxy (snapshot.cell().kind))
                return snapshot;
        }
        return {};
    }

    /** The value of the panel choice slot behind the header field Choice0..3: the engine value of its parameter, the band (Compressor BAND) as band / 2. */
    float nativeFxChoiceValue (int field) const noexcept
    {
        const int index = (field - nativeui::fxheader::Choice0) / 4;
        const auto cell = nativeFxChoices.at (index).cell();
        if (cell.target == nativeui::FxChoiceBank::kBandSentinel)
            return static_cast<float> (std::clamp (nativeFxHeader.state().band, 0, 2)) / 2.0f;
        return nativeFxValue (cell);
    }

    /** The display text of a bound FX cell (a choice reads as its name, a style as the name of the filter model's style, anything else through the engine's own formatter). */
    void fxCellDisplay (const nativeui::FxCell& cell, char* buf, size_t cap) const
    {
        buf[0] = '\0';
        if (cell.target < 0 || cell.source < 0)
            return;
        const auto& source = synthyboy::paramTable()[cell.source];
        const float plain = synthyboy::fromNormalised (source, qReadNorm (cell.target));
        const int model = nativeui::fxStyleModel (cell.kind);
        const int choice = static_cast<int> (std::lround (plain));
        if (model >= 0)
        {
            const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (model, synthyboy::filters::filterModelStyleNames (model));
            const int n = synthyboy::filters::filterModelStyleCount (model);
            synthyboy_mpc::putBounded (buf, cap, n > 0 && names != nullptr ? names[std::clamp (choice, 0, n - 1)] : "");
        }
        else if (source.choices != nullptr && choice >= 0 && choice < source.numChoices)
            synthyboy_mpc::putBounded (buf, cap, synthyboy_mpc::ui::shownChoice (source.key, choice, source.choices[choice]));
        else
            synthyboy_mpc::overlay::uibind::formatValue (source, plain, buf, cap);
    }

    float nativeFxValue (const nativeui::FxCell& cell) const noexcept
    {
        return cell.target >= 0 ? nativeui::fxUiValue (cell, qReadNorm (cell.target)) : 0.0f;
    }

    void reportNativeValue (AEffect* e, int offset, float value, bool force = false)
    {
        if (value == nativeUiReported[offset] && ! force)
            return;
        nativeUiReported[offset] = value;
        if (const int hostIdx = synthyboy_mpc::hostmap::internalToHost (nativeUiBase() + offset); hostIdx >= 0)   // a handle no skin binds is not on the host list: the host is told nothing
            audioMaster (e, audioMasterAutomate, hostIdx, 0, nullptr, value);
    }

    void nativeLfoEditorPoll (AEffect* e)
    {
        namespace n = nativeui::lfoeditor;
        constexpr int base = nativeui::kLfoEditor;
        const bool shown = nativeLfoEditor.display().shown;
        if (! shown && nativeUiReported[base + n::kView] == 0.0f)
            return;
        for (int field = 0; field < n::kCount; ++field)
        {
            const auto link = nativeLfoEditor.at (field);
            const bool moved = nativeLfoEditor.needsReport (link);
            const bool acknowledged = std::exchange (nativeLfoEditorAcks[field], false);
            reportNativeValue (e, base + n::kValues + field, nativeLfoEditor.value (field),
                               shown && (moved || acknowledged));
            if (moved)
                nativeLfoEditor.report (link);
        }
        for (int field = n::kAvailability; field <= n::kScale; ++field)
            reportNativeValue (e, base + field, nativeUiValue (base + field));
        reportNativeValue (e, base + n::kView, shown ? 1.0f : 0.0f);
    }

    void nativeLfoPickPoll (AEffect* e)
    {
        namespace n = nativeui::lfopick;
        constexpr int base = nativeui::kLfoPick;
        const auto view = nativeLfoPick.view();
        if (view == n::Hidden && nativeUiReported[base + n::kViewHandle] == 0.0f)
            return;
        for (int field = 0; field < n::kCount; ++field)
        {
            const auto link = nativeLfoPick.at (field);
            const bool moved = nativeLfoPick.needsReport (link);
            const bool acknowledged = std::exchange (nativeLfoPickAcks[field], false);
            if (moved)
                nativeLfoPick.report (link);
            reportNativeValue (e, base + n::fieldHandle (field), nativeLfoPick.value (field),
                               view != n::Hidden && (moved || acknowledged));
        }
        reportNativeValue (e, base + n::kViewHandle, static_cast<float> (view) / n::LastView);
    }

    void nativeLfoDetailPoll (AEffect* e)
    {
        namespace n = nativeui::lfodetail;
        constexpr int base = nativeui::kLfoDetail;
        const auto display = nativeLfoDetail.display();
        if (display.view == n::Hidden && nativeUiReported[base + n::kViewHandle] == 0.0f)
            return;
        for (int field = 0; field < n::kCount; ++field)
        {
            const auto link = nativeLfoDetail.at (field);
            const bool moved = nativeLfoDetail.needsReport (link);
            const bool acknowledged = std::exchange (nativeLfoDetailAcks[field], false);
            if (moved)
                nativeLfoDetail.report (link);
            reportNativeValue (e, base + n::fieldHandle (field), nativeLfoDetail.value (field),
                               display.view != n::Hidden && (moved || acknowledged));
        }
        reportNativeValue (e, base + n::kPointState, static_cast<float> (display.point) / n::LastPointState);
        reportNativeValue (e, base + n::kHeaderBack, display.headerBack ? 1.0f : 0.0f);
        reportNativeValue (e, base + n::kVisibleRows, static_cast<float> (display.rows) / n::kRows);
        reportNativeValue (e, base + n::kViewHandle, static_cast<float> (display.view) / n::LastView);
    }

    /** Cold pre-population of the FX tab (page-load pattern rule 7): a private FxUi builds the Main rack (its first effect selected, or the empty chain with its + tile) and publishes it through the
        view hooks, then every FX bank is suspended: the values, kinds, texts and icons are readable for the first visit, no write is armed and no gesture or Q group is claimed. A live FX tab is left alone. */
    void prepareFxPresentation()
    {
        namespace ov = synthyboy_mpc::overlay;
        std::lock_guard<std::recursive_mutex> guard (fxPresentationMutex);
        if (! nativeFxChain.suspended() && nativeFxChain.value (nativeui::fxchain::View) > 0.0f)
            return;
        auto fx = std::make_unique<ov::FxUi>();
        synthyboy::LiveValues liveValues;
        ov::page::Input in;
        in.live = overlayView.live (liveValues) ? &liveValues : nullptr;
        fxPublishReadOnly = true;
        fx->prepareSnapshot (overlayView, in);
        fxPublishReadOnly = false;
        overlayView.suspendNativeFx();
        preparedFxDue.store (true, std::memory_order_release);
    }

    /** Cold pre-population of the Mod tab (page-load pattern rule 7): a private ModUi publishes the matrix/navigation banks, which are then suspended. A live Mod tab is left alone. */
    void prepareModPresentation()
    {
        namespace ov = synthyboy_mpc::overlay;
        if (nativeMod.layout() > 0 && ! nativeMod.suspended())
            return;
        auto mod = std::make_unique<ov::ModUi>();
        mod->prepareSnapshot (overlayView);
    }

    /** The engine parameters the constructor wrote with a side effect (IEngine::applyDefaultParams); the host test reads it. */
    int defaultParamWrites = 0;
    /** How many times preparePlayPresentation () has run (the host tests). */
    std::atomic<unsigned> playPresentationRuns { 0 };
    /** A program or state load, and the constructor, ask for the Play presentation: it builds five UI models, which the host's thread (effSetProgram, effSetChunk, VSTPluginMain) must not pay for. The display thread
        builds it at its next tick ("Play presentation", before the polls that report it; the wake makes that tick follow at once). Offline use (synchronousLoads) builds it before the call returns, as it applies
        everything else. */
    std::atomic<bool> playPresentationDue { false };
    void requestPlayPresentation()
    {
        if (synchronousLoads.load (std::memory_order_relaxed))
        {
            preparePlayPresentation();
            return;
        }
        playPresentationDue.store (true, std::memory_order_release);
        displayWake.wake();
    }
    /** The display thread, every tick, before the polls that report the presentation. */
    void playPresentationPoll()
    {
        if (playPresentationDue.exchange (false, std::memory_order_acq_rel))
            preparePlayPresentation();
    }

    void preparePlayPresentation()
    {
        namespace ov = synthyboy_mpc::overlay;
        playPresentationRuns.fetch_add (1u, std::memory_order_relaxed);
        prepareFxPresentation();
        prepareModPresentation();
        // Private models build the exact same compact bindings as Play without touching
        // the displayed page, its Q group, pending gestures or the audio engine.
        auto osc = std::make_unique<ov::OscUi>();
        std::string sourceName;
        const auto oscState = osc->prepareCompactPresentation (overlayView, sourceName);
        auto lfo = std::make_unique<ov::LfoUi>();
        lfo->prepareCompactPresentation (overlayView);
        const auto envLfo = ov::PlayEnvLfo::compactPresentation (overlayView, *lfo);
        {
            std::lock_guard<std::mutex> guard (playPresentationMutex);
            if (oscState.preset == overlayView.stateGeneration() && oscState.selection == overlayView.playOscSelectionRevision()
                && envLfo.context.preset == oscState.preset && envLfo.context.selection == overlayView.nativePlayEnvLfoRevision())
            {
                nativePlayOsc.publish (oscState, false);
                nativePlayEnvLfo.publish (envLfo, false);
                std::atomic_store (&nativePlayOscSourceName, std::make_shared<const std::string> (std::move (sourceName)));
                preparedOscDue.store (true, std::memory_order_release);
                preparedEnvLfoDue.store (true, std::memory_order_release);
            }
        }
        // Seed the standalone Osc A read-only presentation without claiming gestures or Q groups.
        const uint64_t oscPreset = overlayView.stateGeneration();
        auto standaloneOsc = std::make_unique<ov::OscUi>();
        const auto oscRoot = standaloneOsc->prepareStandaloneRoot (overlayView, synthyboy_mpc::playosc::kA, oscPreset);
        const bool oscPowered = ov::OscPageUi::isInstanceOn (overlayView, synthyboy_mpc::playosc::kA);
        const nativeui::osc::ViewState oscView {
            synthyboy_mpc::playosc::kA, oscPowered, oscPreset,
            ov::OscPageUi::currentDestination (overlayView, synthyboy_mpc::playosc::kA), oscPowered
        };
        std::lock_guard<std::mutex> oscGuard (oscPresentationMutex);
        if (oscPreset != overlayView.stateGeneration())
            return;
        if (nativeOsc.snapshot().source() != 0 && ! nativeOsc.suspended() && nativeOsc.preset() == oscPreset)
            return;
        nativeOsc.publish (oscView, false);
        nativeOscSettings.publish (synthyboy_mpc::playosc::kA, oscRoot.settingsView, oscRoot.settingsFields.data(), false);
        if (oscRoot.settingsView >= nativeui::osc::SettingsWavetable)
            publishOscAbcState (oscRoot.warpMask, oscRoot.sourceLabel.c_str());
        nativeOscDetail.publish (oscRoot.detail, false);
        preparedOscTabDue.store (true, std::memory_order_release);
        preparedOscSettingsDue.store (true, std::memory_order_release);
        preparedOscDetailDue.store (true, std::memory_order_release);
    }

    void nativePlayOscPoll (AEffect* e)
    {
        constexpr int base = nativeui::kPlayOsc;
        nativePlayOsc.poll (nativeUiReported[base], [&] (int field, nativeui::FxCell cell) {
            return nativePlayOscValue (field, cell);
        }, [&] (int handle, float value, bool force) {
            reportNativeValue (e, base + handle, value, force);
        }, preparedOscDue.exchange (false, std::memory_order_acq_rel));
        pollLabelNotice (playOscLabel);
    }

    void nativePlayEnvLfoPoll (AEffect* e)
    {
        namespace n = nativeui::playenvlfo;
        constexpr int base = nativeui::kPlayEnvLfo;
        const float view = nativeUiValue (base);
        if ((! preparedEnvLfoDue.exchange (false, std::memory_order_acq_rel) && nativePlayEnvLfo.suspended()) || (view == 0.0f && nativeUiReported[base] == 0.0f))
            return;
        for (int field = 0; field < n::Count; ++field)
        {
            const auto link = nativePlayEnvLfo.at (field);
            const bool moved = nativePlayEnvLfo.report (link);
            const int offset = field == n::StandardSync ? nativeui::kPlayLfoStandardSync
                             : field == n::Retrig       ? nativeui::kPlayLfoRetrig
                                                        : base + 1 + field;
            reportNativeValue (e, offset, nativePlayEnvLfoValue (field), moved && view != 0.0f);
        }
        reportNativeValue (e, base, view);
    }

    void nativeLfoPoll (AEffect* e)
    {
        namespace n = nativeui::lfo;
        if (nativeLfoRetireDue.load (std::memory_order_acquire) && ! choiceListHeld())
        {
            nativeLfoRetireDue.store (false, std::memory_order_release);
            nativeLfo.retire();
        }
        const uint64_t active = nativeLfo.publication();
        if (active == 0 && nativeLfoAnnounced == 0)
            return;
        const bool moved = active != nativeLfoAnnounced;
        std::array<float, n::kCount> values {};
        if (active != 0)
            for (int field = 0; field < n::kCount; ++field)
                values[field] = nativeLfo.value (field);
        if (nativeLfo.publication() != active)
            return;
        const int layout = static_cast<int> (std::lround (values[n::kLayout] * n::kLayoutLast));
        const bool syncChanged = values[n::kSync] != nativeUiReported[nativeui::kLfoBase + n::kSync];
        for (int field = 0; field < n::kCount; ++field)
        {
            // These cells are visible in every standard layout, even when their writes are disarmed.
            // Report the stored values so a disabled cell never inherits another LFO's display.
            const bool readOnly = layout >= 1 && layout <= 3 && (field == n::kRise || field == n::kHost || field == n::kMono);
            if (field != n::kLayout && field != n::kAction && field != n::kView && ((active & n::bit (field)) != 0 || readOnly))
                reportNativeValue (e, nativeui::kLfoBase + field, values[field], moved || (field == n::kDivision && syncChanged));
        }
        reportNativeValue (e, nativeui::kLfoBase + n::kLayout, values[n::kLayout]);
        nativeLfo.report (active);
        nativeLfoAnnounced = active;
    }

    void nativeFilterPoll (AEffect* e)
    {
        for (int slot = 0; slot < nativeui::kPzActionSlots; ++slot)
        {
            const auto link = nativePzActions.at (slot);
            reportNativeValue (e, nativeui::pzActionOffset (slot), 0.0f, nativePzAcks[slot]
                               || (link.cell().target >= 0 && nativePzActions.needsReport (link)));
            nativePzActions.report (link);
            nativePzAcks[slot] = false;
        }
        reportNativeValue (e, nativeui::kPzAvailability, nativeUiValue (nativeui::kPzAvailability));
        reportNativeValue (e, nativeui::kPzSource, nativeUiValue (nativeui::kPzSource));
        if (nativeFilterRetireDue.load (std::memory_order_acquire) && ! choiceListHeld())
        {
            nativeFilterRetireDue.store (false, std::memory_order_release);
            for (int i = 0; i < nativeui::kFilterCurveStateValues; ++i)
                nativeFilterCurve[i].store (0.0f, std::memory_order_relaxed);
            for (int i = 0; i < nativeui::kFilterIndicators; ++i)
                nativeFilterIndicators[i].store (0, std::memory_order_relaxed);
            nativeFilter.publish (0, nullptr);
        }
        const float view = nativeUiValue (nativeui::kFilterBase);
        if (view == 0.0f && nativeUiReported[nativeui::kFilterBase] == 0.0f)
            return;
        for (int i = 0; i < nativeui::kFilterChainRoutes; ++i)
            reportNativeValue (e, nativeui::kFilterChainMenu + i, nativeUiValue (nativeui::kFilterChainMenu + i));
        for (int slot = 0; slot < nativeui::FilterSlots; ++slot)
        {
            const auto link = nativeFilter.at (slot);
            const bool moved = nativeFilter.needsReport (link);
            reportNativeValue (e, nativeui::kFilterValueBase + slot, nativeFilterValue (slot), moved);
            const auto cell = link.cell();
            if (slot == nativeui::FilterModel || slot == nativeui::FilterStyle)
            {
                const int offset = slot == nativeui::FilterStyle ? nativeui::kFilterStyleMenu : nativeui::kFxDomainBase + nativeui::kFxModel;
                reportNativeValue (e, offset, nativeFxValue (cell), moved);
            }
            if (moved)
                nativeFilter.report (link);
        }
        reportNativeValue (e, nativeui::kFilterStyleMode, nativeFilterStyleMode());
        for (int offset = nativeui::kFilterIndicatorBase; offset < nativeui::kOscBase; ++offset)
            reportNativeValue (e, offset, nativeUiValue (offset));
        reportNativeValue (e, nativeui::kFilterDualAvailable, nativeUiValue (nativeui::kFilterDualAvailable));
        reportNativeValue (e, nativeui::kFilterBase, view);
    }

    void nativeOscPoll (AEffect* e)
    {
        namespace n = nativeui::osc;
        if (! preparedOscTabDue.exchange (false, std::memory_order_acq_rel) && nativeOsc.suspended())
            return;
        const auto state = nativeOsc.snapshot();
        if (state.bindingRevision() == nativeOscAnnounced && state.source() == 0)
            return;
        const bool moved = state.bindingRevision() != nativeOscAnnounced;
        for (int source = 1; source <= n::kLastSource; ++source)
        {
            const bool activeSource = state.displaysSource (source);
            reportNativeValue (e, nativeui::kOscPower + source - 1, state.powerValue (source), moved && activeSource);
            reportNativeValue (e, nativeui::kOscRoutingBySource + source - 1, state.routingValue (source), moved && activeSource);
        }
        reportNativeValue (e, nativeui::kOscAbcTitle, state.abcTitleValue(), moved && n::isAbcSource (state.source()));
        if (state.source() != 0)
        {
            if (state.visibility() == n::kRootOn)
                reportNativeValue (e, nativeui::kOscBase + n::kRouting, state.value (n::kRouting), moved);
            reportNativeValue (e, nativeui::kOscBase + n::kSource, state.value (n::kSource), moved);
        }
        reportNativeValue (e, nativeui::kOscBase + n::kVisibility, state.value (n::kVisibility));
        nativeOsc.report (state);
        nativeOscAnnounced = state.bindingRevision();
    }

    void nativeMasterPoll (AEffect* e)
    {
        namespace m = nativeui::master;
        constexpr int base = nativeui::kMasterOutput;
        const float view = nativeUiValue (nativeui::kMasterView);
        if (nativeMasterView.load (std::memory_order_relaxed) == m::Main)
        {
            const int polyphony = nativeMasterPolyphony.load (std::memory_order_relaxed);
            for (int field = 0; field < m::ClearClip; ++field)
                reportNativeValue (e, base + field, nativeUiValue (base + field),
                                   field == m::VoiceCount && polyphony != nativeMasterReportedPolyphony);
            nativeMasterReportedPolyphony = polyphony;
        }
        if (nativeMasterClearAck.exchange (false, std::memory_order_relaxed))
            reportNativeValue (e, base + m::ClearClip, 0.0f, true);
        reportNativeValue (e, nativeui::kMasterScaleInput, nativeUiValue (nativeui::kMasterScaleInput));
        reportNativeValue (e, nativeui::kMasterView, view);
    }

    void nativeOscDetailPoll (AEffect* e)
    {
        namespace n = nativeui::oscdetail;
        constexpr int base = nativeui::kOscDetail;
        if (! preparedOscDetailDue.exchange (false, std::memory_order_acq_rel) && nativeOscDetail.suspended())
            return;
        const float view = nativeUiValue (base);
        if (view == 0.0f && nativeUiReported[base] == 0.0f)
            return;
        for (int field = 0; field < n::kBindings; ++field)
        {
            const auto snapshot = nativeOscDetail.at (field);
            const bool rebound = nativeOscDetail.needsReport (snapshot);
            const auto cell = snapshot.cell();
            const bool rootLoad = field >= n::kRootLoad;
            const int handle = field < n::kCells ? n::kValue + field : n::kNavigation + field - n::kBack;
            const int offset = rootLoad ? nativeui::kOscRootLoad : base + handle;
            reportNativeValue (e, offset, rootLoad ? 0.0f : oscDetailValue (handle, cell),
                               (rebound && cell.target >= 0) || nativeOscDetailAcks[field]);
            if (field < n::kCells)
            {
                reportNativeValue (e, base + n::kKind + field, oscDetailValue (n::kKind + field, cell));
                if (cell.kind >= n::kFirstMenuKind)
                {
                    const int menuIndex = cell.kind - n::kFirstMenuKind;
                    const int menuHandle = n::kMenusBase + menuIndex;
                    reportNativeValue (e, nativeui::oscDetailMenuOffset (menuIndex), oscDetailValue (menuHandle, cell), rebound);
                }
            }
            if (rebound)
                nativeOscDetail.report (snapshot);
            nativeOscDetailAcks[field] = false;
        }
        for (const int offset : { nativeui::kOscSetupPitchPanel, nativeui::kOscDetailModeCaption, nativeui::kOscRootLoadView })
            reportNativeValue (e, offset, oscDetailPresentationValue (offset));
        reportNativeValue (e, base, view);
    }

    void nativeOscSettingsPoll (AEffect* e)
    {
        if (! preparedOscSettingsDue.exchange (false, std::memory_order_acq_rel) && nativeOscSettings.suspended())
            return;
        const float view = nativeUiValue (nativeui::kOscSettingsView);
        if (view == 0.0f && nativeUiReported[nativeui::kOscSettingsView] == 0.0f)
            return;
        pollLabelNotice (oscSourceLabelNotice);
        for (int field = 0; field < nativeui::osc::kSettingsAll; ++field)
        {
            const auto snapshot = nativeOscSettings.at (field);
            const bool moved = nativeOscSettings.needsReport (snapshot);
            const int offset = field < nativeui::osc::kSettings ? nativeui::kOscSettings + field
                : nativeui::kOscAbcSettings + field - nativeui::osc::kSettings;
            reportNativeValue (e, offset, nativeOscSettingValue (snapshot.cell()), moved || nativeOscSettingAcks[field]);
            nativeOscSettings.report (snapshot);
            nativeOscSettingAcks[field] = false;
        }
        reportNativeValue (e, nativeui::kOscWarp1Enabled, nativeUiValue (nativeui::kOscWarp1Enabled));
        reportNativeValue (e, nativeui::kOscWarp2Enabled, nativeUiValue (nativeui::kOscWarp2Enabled));
        reportNativeValue (e, nativeui::kOscSettingsView, view);
    }

    /** The five FX banks report in the order the page-load pattern asks (rule 8): the values, kinds, texts and icons first, the layout / view / source gates last, so the host
        never shows a gate before what it opens. A suspended bank (the tab was left) reports nothing; `due` lets prepareFxPresentation() publish it once. */
    bool nativeFxHeaderPoll (AEffect* e, bool due)
    {
        if (! due && nativeFxHeader.suspended())
            return false;
        constexpr int base = nativeui::kFxHeader;
        nativeFxHeader.poll ([&] (int field, float value, bool force)
        {
            reportNativeValue (e, base + field, value, force);
        });
        reportNativeValue (e, nativeui::kFxEditorPower, nativeFxHeader.state().on() ? 1.0f : 0.0f);
        return nativeFxHeader.takeLabelsChanged();
    }

    bool nativeFxChoicesPoll (AEffect* e, bool due)
    {
        if (! due && nativeFxChoices.suspended())
            return false;
        namespace h = nativeui::fxheader;
        bool rebound = false;
        for (int index = 0; index < nativeui::kFxChoices; ++index)
        {
            const auto link = nativeFxChoices.at (index);
            const bool moved = nativeFxChoices.needsReport (link);
            const int field = h::choiceField (index);
            reportNativeValue (e, nativeui::kFxHeader + field, link.cell().target != -1 ? nativeFxChoiceValue (field) : 0.0f, moved);
            if (moved)
            {
                nativeFxChoices.report (link);
                rebound = true;
            }
        }
        return rebound;
    }

    bool nativeFxChainPoll (AEffect* e, bool due)
    {
        if (! due && nativeFxChain.suspended())
            return false;
        namespace c = nativeui::fxchain;
        bool labelChanged = false;
        nativeFxChain.poll ([&] (int field, float value, bool force)
        {
            reportNativeValue (e, nativeui::kFxChain + field, value, force);
            labelChanged |= force && field >= c::Select && field < c::Icon;
        });
        return labelChanged;
    }

    bool nativeFxBandsPoll (AEffect* e, bool due)
    {
        if (! due && nativeFxBands.suspended())
            return false;
        return nativeFxBands.poll ([&] (int handle, float value, bool force)
        {
            reportNativeValue (e, nativeui::kFxBandLanes + handle, value, force);
        });
    }

    /** The ten unified control slots (value + kind); the panel layout gate kFxLayout follows after the header (nativeUiPoll). */
    bool nativeFxCellsPoll (AEffect* e, bool due)
    {
        if (! due && nativeFxCells.suspended())
            return false;
        bool rebound = false;
        for (int slot = 0; slot < nativeui::kFxSlotCount; ++slot)
        {
            const auto snapshot = nativeFxCells.at (slot);
            const auto cell = snapshot.cell();
            const bool moved = nativeFxCells.needsReport (snapshot);
            if (cell.target >= 0 && nativeui::fxCellProxy (cell.kind))
                reportNativeValue (e, nativeui::kFxValueBase + slot, nativeFxValue (cell), moved);
            reportNativeValue (e, nativeui::kFxKindBase + slot, static_cast<float> (nativeui::fxSlotKind (cell.kind)) / nativeui::kFxSlotKindLast);
            if (moved)
            {
                nativeFxCells.report (snapshot);
                rebound |= cell.target >= 0;
            }
        }
        return rebound;
    }

    void refreshNativeMixerVisuals (bool useLive = true) noexcept
    {
        if (engine == nullptr)
            return;
        const uint32_t bits = mixerDesired (mixerState.load());
        const auto route = synthyboy::computeMixerRouteState (bits >> kMixerBits, bits & kMixerMask, [this] (int idx) noexcept {
            return static_cast<unsigned> (idx) < synthyboy::kMaxParams
                ? paramMirror[idx].load (std::memory_order_relaxed) : 0.0f;
        }, synthyboy::kMixerRouteUnavailable, useLive ? engine->mixerRouteSnapshot() : 0u);
        for (int s = 0; s < nativeui::kMixerStrips; ++s)
        {
            nativeMixerSoloVisual[s].store (route.soloVisual[s], std::memory_order_release);
            nativeMixerMuteVisual[s].store (route.muteVisual[s], std::memory_order_release);
        }
    }

    void nativeMixerPoll (AEffect* e)
    {
        if (nativeMetersDue.load (std::memory_order_acquire) && nativeMetersDue.exchange (false, std::memory_order_acq_rel))
        {
            // Leaving the mixer also writes a final zero, after its input gate is disabled.
            for (int i = 0; i < nativeui::kMixerStereoFields * nativeui::kMixerStrips; ++i)
                reportNativeValue (e, nativeui::kMixerStereoBase + i, nativeStereoMeters[i].load (std::memory_order_relaxed));
        }
        if (mixerHandlesDue.load (std::memory_order_acquire) && mixerHandlesDue.exchange (false, std::memory_order_acq_rel))
        {
            // the host's toggle Buttons hold the values they last knew: after a load that replaced the masks the host must get the desired values (forced: what we reported before is not what
            // the host holds after the user's own taps), otherwise the next tap would flip a stale state and do nothing
            for (int s = 0; s < nativeui::kMixerStrips; ++s)
            {
                if (s < nativeui::kMixerStrips - 1) // MAIN has FX enable, not a Solo control.
                    reportNativeValue (e, nativeui::kMixerControl + nativeui::mixer::kSolo + s, nativeUiValue (nativeui::kMixerControl + nativeui::mixer::kSolo + s), true);
                reportNativeValue (e, nativeui::kMixerControl + nativeui::mixer::kMute + s, nativeUiValue (nativeui::kMixerControl + nativeui::mixer::kMute + s), true);
            }
        }
        const bool enabled = nativeMixerActive.load (std::memory_order_relaxed);
        const bool changed = mixerVisualsDue.exchange (false, std::memory_order_acq_rel);
        if (! enabled && ! changed)
            return; // the read-only cache survives exit; only the meters are cleared
        refreshNativeMixerVisuals (enabled);
        for (int s = 0; s < nativeui::kMixerStrips; ++s)
        {
            reportNativeValue (e, nativeui::kMixerSoloVisual + s, nativeUiValue (nativeui::kMixerSoloVisual + s));
            reportNativeValue (e, nativeui::kMixerMuteVisual + s, nativeUiValue (nativeui::kMixerMuteVisual + s));
        }
    }

    bool fxCardChangedThisPoll = false; // display thread, consumed by the following Q poll
    bool fxQNamesDue = false;

    void nativeUiPoll (AEffect* e)
    {
        // FX: values, kinds, texts and icons of every bank first, then the header (Source, Layout last) and the chain view (page-load pattern rule 8).
        const bool fxDue = preparedFxDue.exchange (false, std::memory_order_acq_rel);
        const float previousFxSource = nativeUiReported[nativeui::kFxHeader];
        bool fxLabelsChanged = nativeFxChoicesPoll (e, fxDue);
        fxLabelsChanged |= nativeFxCellsPoll (e, fxDue);
        fxLabelsChanged |= nativeFxBandsPoll (e, fxDue);
        fxLabelsChanged |= nativeFxChainPoll (e, fxDue);
        fxLabelsChanged |= nativeFxHeaderPoll (e, fxDue);
        nativeFxCpu.poll ([&] (int handle, float value) { reportNativeValue (e, nativeui::kFxCpu + handle, value); });
        reportNativeValue (e, nativeui::kOscWaveView, nativeUiValue (nativeui::kOscWaveView));
        reportNativeValue (e, nativeui::kOscWaveViewShown, nativeUiValue (nativeui::kOscWaveViewShown));
        if (fxDue || ! nativeFxCells.suspended())
            reportNativeValue (e, nativeui::kFxLayout, nativeUiValue (nativeui::kFxLayout));   // the panel gate after every value and text it opens
        const float currentFxSource = nativeUiReported[nativeui::kFxHeader];
        fxCardChangedThisPoll = previousFxSource > 0.0f && currentFxSource > 0.0f && previousFxSource != currentFxSource;
        if (previousFxSource <= 0.0f && currentFxSource > 0.0f)
            pageSwitchNamesPending = true;   // the FX tab was entered: the Q-Link names follow the trailing edge of the page switch
        nativeLfoPoll (e);
        nativeLfoEditorPoll (e);
        nativeLfoDetailPoll (e);
        nativeLfoPickPoll (e);
        nativePlayEnvLfoPoll (e);
        nativePlayOscPoll (e);
        nativeFilterPoll (e);
        nativeOscPoll (e);
        nativeOscSettingsPoll (e);
        nativeOscDetailPoll (e);
        nativeMasterPoll (e);
        nativeMixerPoll (e);
        if (nativeMacroTargets.layout() || nativeMacroTargetAck >= 0)
        {
            for (int i = 0; i < nativeui::kMacroTargetCount; ++i)
            {
                const auto link = nativeMacroTargets.at (i);
                reportNativeValue (e, nativeui::kMacroTarget + i, 0.0f,
                                   i == nativeMacroTargetAck || nativeMacroTargets.needsReport (link));
                nativeMacroTargets.report (link);
            }
            nativeMacroTargetAck = -1;
        }
        nativeModTargetsPoll (e);
        nativeModPoll (e);
        nativeModNavigationPoll (e);
        if (nativeModDetailNavigation.layout())
        {
            for (int i = 0; i < nativeui::moddetail::kHandles; ++i)
            {
                const auto link = nativeModDetailNavigation.at (i);
                const float val = (i == nativeui::moddetail::Confirm)
                    ? (link.cell().source > 0 ? 1.0f : 0.0f) : 0.0f;
                reportNativeValue (e, nativeui::kModDetailControl + i, val,
                                   nativeModDetailNavigation.needsReport (link));
                nativeModDetailNavigation.report (link);
            }
        }
        if (nativeModBoardDue.load (std::memory_order_acquire) && nativeModBoardDue.exchange (false, std::memory_order_acq_rel))
        {
            for (int i = 0; i < nativeui::liststate::kHandles; ++i)   // the row arrows, back arrow and pager flags before the cells and the list gate (CLAUDE.md page-load item 8)
                reportNativeValue (e, nativeui::kListState + i, nativeUiValue (nativeui::kListState + i));
            for (int i = 0; i < nativeui::modboard::kBaseRows; ++i)   // exact 0/1 current-choice flags per list row (appended after kChoiceListTail)
                reportNativeValue (e, nativeui::kListCurrent + i, nativeUiValue (nativeui::kListCurrent + i));
            for (int i = 0; i < nativeui::liststate::kMoreHandles; ++i)   // the current flags and arrows of rows 8 and 9 (appended after kListCurrent)
                reportNativeValue (e, nativeui::kListMore + i, nativeUiValue (nativeui::kListMore + i));
            for (int i = 0; i < nativeui::liststate::kLateHandles; ++i)   // the current flag and the arrow of row 10 (appended after the cells of rows 8 .. 10)
                reportNativeValue (e, nativeui::kListLate + i, nativeUiValue (nativeui::kListLate + i));
            for (int i = 0; i < nativeui::modboard::kHandles; ++i)
            {
                const auto link = nativeModBoard.at (i);
                const float val = nativeUiValue (nativeui::modBoardOffset (i));
                reportNativeValue (e, nativeui::modBoardOffset (i), val,
                                   nativeModBoard.needsReport (link));
                nativeModBoard.report (link);
            }
        }
        if (synthyboy_mpc::listcontainer::ListContainer::current().bindsPanelHandles())
        {
            listUpdateTitle();
            reportNativeValue (e, nativeui::kListTitle, nativeUiValue (nativeui::kListTitle));   // the title before the gate: the panel shows its title when it appears
        }
        listNote (listIsUp());
        reportNativeValue (e, nativeui::kChoiceListOpen, nativeUiValue (nativeui::kChoiceListOpen));   // after the rows, their gates and names of the list (choiceListPoll): the panel shows a filled list; the 0 of a list that ended is reported here, on the display thread, not from inside the host's own setParameter (Open MPC wrapper/popup.h)
        for (int line = 0; line < nativeui::nativetext::kLines; ++line)
            reportNativeValue (e, nativeui::nativeTextHandle (line), nativeText.value (line));
        for (int line = 0; line < nativeui::nativetext::kMacroLines; ++line)
            reportNativeValue (e, nativeui::kMacroText + line, nativeMacroText.value (line));
        reportNativeValue (e, nativeui::kMacroSubpage, nativeMacroSubpage.load (std::memory_order_relaxed));
        for (int gate = 0; gate < nativeui::kTextGates; ++gate)
            reportNativeValue (e, nativeui::kTextGate + gate, nativeUiValue (nativeui::kTextGate + gate));
        reportNativeValue (e, nativeui::kTextEditContext, nativeUiValue (nativeui::kTextEditContext));
        reportNativeValue (e, nativeui::kTextEditText, nativeUiValue (nativeui::kTextEditText));
        if (nativeNoteMask.layout() != 0 || nativeNoteMaskDue.exchange (false, std::memory_order_acq_rel))
        {
            for (int i = 0; i < nativeui::kNoteMaskHandles; ++i)
            {
                const auto link = nativeNoteMask.at (i);
                reportNativeValue (e, nativeui::kNoteMask + i, nativeUiValue (nativeui::kNoteMask + i), nativeNoteMask.needsReport (link));
                nativeNoteMask.report (link);
            }
        }
        nativeVoicePoll (e);
        nativeEnvPoll (e);
        const bool refreshFxLabels = ! fxCardChangedThisPoll
            && (currentFxSource > 0.0f || nativeFxChain.value (nativeui::fxchain::View) > 0.0f);
        if (fxLabelsChanged && refreshFxLabels)
            requestNativeControlNames();
    }

    void nativeEnvPoll (AEffect* e)
    {
        const float view = nativeUiValue (nativeui::kEnvView);
        if (view == 0.0f && nativeUiReported[nativeui::kEnvView] == 0.0f)
            return;
        bool changed = false;
        for (int field = 0; field < nativeui::env::kFields; ++field)
        {
            const auto snapshot = nativeEnvEditor.at (field);
            const int target = snapshot.cell().target;
            bool report = nativeEnvEditor.needsReport (snapshot);
            if (field == nativeui::env::TagCount)
            {
                const int shown = nativeEnvTagCount.load (std::memory_order_relaxed);
                report |= shown != nativeEnvTagCountReported;
                nativeEnvTagCountReported = shown;
            }
            if (field == nativeui::env::Targets && target >= 0)
            {
                const int count = nativeEnvTargetCount.load (std::memory_order_relaxed);
                report |= count != nativeEnvTargetCountReported;
                nativeEnvTargetCountReported = count;
            }
            reportNativeValue (e, nativeui::kEnvFields + field, nativeEnvValue (field, target), report);
            nativeEnvEditor.report (snapshot);
            changed |= report && target >= 0;
        }
        reportNativeValue (e, nativeui::kEnvView, view);
        if (changed)
            requestNativeControlNames();
    }

    void nativeModTargetsPoll (AEffect* e)
    {
        namespace n = nativeui::targets;
        constexpr int base = nativeui::kModTargets;
        const auto view = nativeUiValue (base + n::kView);
        if (view == 0.0f && nativeUiReported[base + n::kView] == 0.0f)
            return;
        bool names = false;
        for (int field = 0; field < n::kFields; ++field)
        {
            const auto link = nativeModTargets.at (field);
            const auto cell = link.cell();
            const bool rebound = nativeModTargets.needsReport (link);
            reportNativeValue (e, base + field, nativeModTargetValue (field, cell),
                               nativeModTargetAcks[field] || (rebound && cell.target >= 0));
            nativeModTargetAcks[field] = false;
            names |= rebound && cell.target >= 0;
            nativeModTargets.report (link);
        }
        for (int field = n::kPageGate; field < n::kHandles; ++field)
        {
            reportNativeValue (e, base + field, nativeUiValue (base + field), field == n::kPrevPage && nativeModTargetAcks[field]);
            nativeModTargetAcks[field] = false;
        }
        reportNativeValue (e, nativeui::kModSourceAddPosition, nativeUiValue (nativeui::kModSourceAddPosition));
        reportNativeValue (e, base + n::kView, view);
        if (names)
            requestNativeControlNames();
    }

    void nativeModPoll (AEffect* e)
    {
        const float view = nativeUiValue (nativeui::kModView);
        if (view == 0.0f && nativeUiReported[nativeui::kModView] == 0.0f)
            return;
        for (int field = 0; field < nativeui::mod::kFields; ++field)
        {
            const auto snapshot = nativeMod.at (field);
            const int real = snapshot.cell().target;
            const int offset = nativeui::kModFields + field;
            reportNativeValue (e, offset, real >= 0 ? qReadNorm (real) : 0.0f, nativeMod.needsReport (snapshot));
            nativeMod.report (snapshot);
        }
        for (int row = 0; row < nativeui::mod::kRows; ++row)
            reportNativeValue (e, nativeui::kModLive + row, nativeUiValue (nativeui::kModLive + row));
        for (int row = nativeui::kModRows; row < nativeui::kModFields; ++row)
            reportNativeValue (e, row, nativeUiValue (row));
        reportNativeValue (e, nativeui::kModView, view);
    }

    void nativeVoicePoll (AEffect* e)
    {
        namespace v = nativeui::voice;
        if (! nativeVoice.layout())
        {
            nativeVoiceDisplayedRow = -1;
            return;
        }
        const auto row = nativeVoice.at (v::kRow);
        const bool entering = nativeVoiceDisplayedRow < 0;
        for (int field = 0; field < v::kCount; ++field)
        {
            const auto snapshot = field == v::kRow ? row : nativeVoice.at (field);
            if (snapshot.cell().target < 0)
                continue;
            // Equal normalized values can have different text (MID, 0 c, 0%).
            const bool formatChanged = field == v::kValue && snapshot.cell().source / v::kSteps != nativeVoiceDisplayedRow;
            reportNativeValue (e, nativeui::kVoiceSequence + field, nativeVoiceValue (field, snapshot.cell()), entering || formatChanged);
            if (field == v::kValue)
                nativeVoiceDisplayedRow = snapshot.cell().source / v::kSteps;
            if (nativeVoice.needsReport (snapshot))
                nativeVoice.report (snapshot);
        }
    }

    void nativeModNavigationPoll (AEffect* e)
    {
        namespace n = nativeui::mod;
        const int base = nativeui::kModNavigation;
        const float mode = nativeModNavigationValue (n::Mode);
        if (mode == 0.0f && nativeUiReported[base + n::Mode] == 0.0f)
            return;
        const auto content = std::atomic_load (&overlayContent);
        nativeModReportedContent = content;
        for (int field = n::SourceGroup; field < n::kNavigation; ++field)
        {
            const auto snapshot = nativeModNavigation.at (field);
            const int choice = nativeModDisplayChoice (field, snapshot.cell());
            const bool moved = nativeModNavigation.needsReport (snapshot) || choice != nativeModReportedChoices[field];
            nativeModReportedChoices[field] = choice;
            reportNativeValue (e, base + field, nativeModNavigationValue (field), moved);
            nativeModNavigation.report (snapshot);
        }
        const auto snapshot = nativeModNavigation.at (n::Mode);
        reportNativeValue (e, base + n::Mode, mode);
        nativeModNavigation.report (snapshot);
    }

    /** The normalised value of a real parameter (table index) as the host reads it. */
    float qReadNorm (int tableIndex) const noexcept { return qBank.readNorm (tableIndex); }
    /** The display thread, every tick: the host is told the Q values after a group change or a change of a target, and the real parameter a Q write changed. */
    void qPoll (AEffect* e)
    {
        if (! audioMaster)
            return;
        if (programNameRefreshDue.exchange (false, std::memory_order_acq_rel))
        {
            if (requestProxyNames (kReasonProgramName))   // the same notification refreshes the restored program name and Q labels
                pageSwitchNamesPending = true;
        }
        const VstInt32 base = qBase();
        const bool switchedFxCard = std::exchange (fxCardChangedThisPoll, false);
        if (! switchedFxCard && std::exchange (fxQNamesDue, false))
            requestNativeControlNames();
        qBank.poll ([&] (int q, float v) { audioMaster (e, audioMasterAutomate, synthyboy_mpc::hostmap::internalToHost (base + q), 0, nullptr, v); },
                    [&] (int real) {
                        if (const int hostIdx = synthyboy_mpc::hostmap::engineToHost (real); hostIdx >= 0)
                            audioMaster (e, audioMasterAutomate, hostIdx, 0, nullptr, qReadNorm (real));
                    },
                    [&] {
                        if (switchedFxCard)
                            fxQNamesDue = true;
                        else if (requestProxyNames (kReasonQGroup))
                            pageSwitchNamesPending = true;
                    });
        ++proxyFlushTick;
        flushProxyNames (e);
        programEpochPoll();
    }
    /** The first feature of the display tick: a program change drops the refresh request that was still waiting (a page switch up to the settle wait earlier): the host re-reads everything after
        effSetProgram, so sending it would only start a second read. Only the display thread's own pending state; programNameRefreshDue / macroNamesDue are consumed (and discarded) by the polls while the epoch is open. */
    void programEpochBegin() noexcept
    {
        const uint64_t gen = programLoadGen.load (std::memory_order_acquire);
        if (gen == programLoadDroppedGen)
            return;
        programLoadDroppedGen = gen;
        if (proxyNamesRequestedAt >= 0)
            MPCKIT_LOG ("perf", info, "refreshSuppressed reason=%s pending", reasonNames (proxyReasons).c_str());
        proxyNamesRequestedAt = -1;
        proxyReasons = 0;
        pageSwitchNamesPending = false;
        fxQNamesDue = false;
    }
    /** The end of the display tick (after every poll that raises a request): the program epoch ends when the overlay has bound the Q group of the loaded state and one whole tick after it
        has seen that, because the polls before qPoll of this tick may have run before the overlay published what it bound. An instance the overlay does not show (another slot, nothing on screen, no overlay)
        is not rebound by it, and the host's re-read follows effSetProgram whether it is shown or not: its epoch ends like the no-overlay case, so a request raised when it is selected later reaches the host. */
    void programEpochPoll() noexcept
    {
        const uint64_t gen = programLoadGen.load (std::memory_order_acquire);
        if (programLoadClosedGen.load (std::memory_order_acquire) >= gen)
            return;
        const int slot = overlaySlot.load (std::memory_order_relaxed);
        if (slot >= 0 && overlayShownSlot() == slot && ! qBindingsReady())
        {
            programEpochReadyGen = 0;
            return;
        }
        if (programEpochReadyGen == gen)
            programEpochClose();
        else
            programEpochReadyGen = gen;
    }
    /** The names, units and value texts of the Q proxies or native controls are other now (a page or sub-tab switch, a Q group change by the user, a macro rename, a chunk restore). The host keeps what it read for good unless it is told
        (docs/dsp-knowledge/skin-host-behaviour.md): audioMasterUpdateDisplay makes it read them again, audioMasterIOChanged does not. The one place that calls it. A program change (effSetProgram) never gets here: the host
        re-reads everything after it by itself and a second read only delays the name (m-121, m-122). */
    void qNotifyGroup (AEffect* e, [[maybe_unused]] int reasons)
    {
        const long long t0 = steadyMs();
        audioMaster (e, audioMasterUpdateDisplay, 0, 0, nullptr, 0.0f);
        [[maybe_unused]] const long long dt = steadyMs() - t0;
        [[maybe_unused]] const long long progAt = programReturnMs.load (std::memory_order_relaxed);
        MPCKIT_LOG ("perf", info, "audioMasterUpdateDisplay reason=%s sinceProgram=%lldms dt=%lldms", reasonNames (reasons).c_str(), progAt >= 0 ? t0 - progAt : -1LL, dt);
    }

    static constexpr int kReasonProgramName = 1, kReasonMacroNames = 2, kReasonQGroup = 4, kReasonNativeControl = 8;
    static std::string reasonNames (int reasons)
    {
        static const char* const names[4] = { "programName", "macroNames", "qGroup", "nativeControl" };
        std::string out;
        for (int b = 0; b < 4; ++b)
            if (reasons & (1 << b))
                out += (out.empty() ? "" : "+") + std::string (names[b]);
        return out;
    }
    int proxyReasons = 0;   // display thread only: the reasons of the pending refresh (developer log)

    // Allow one primary-frame update before asking the MPC to rebuild parameter menus,
    // and coalesce rapid page/control bursts onto the trailing-edge settle window.
    bool requestNativeControlNames()
    {
        if (! requestProxyNames (kReasonNativeControl))
            return false;
        pageSwitchNamesPending = true;
        return true;
    }

    /** False = discarded: the load of an effSetProgram raised it (program epoch), and the host reads the same after it by itself. */
    bool requestProxyNames (int reason)
    {
        if (programEpochOpen())
        {
            MPCKIT_LOG ("perf", info, "refreshSuppressed reason=%s", reasonNames (reason).c_str());
            return false;
        }
        proxyReasons |= reason;
        proxyNamesRequestTick = proxyFlushTick;
        displayWake.wake();   // the refresh follows in the next display tick at once, not at the end of its idle wait
        if (proxyNamesRequestedAt < 0)
            proxyNamesRequestedAt = steadyMs();
        return true;
    }

    void flushProxyNames (AEffect* e)
    {
        if (proxyNamesRequestedAt < 0)
            return;
        // A full metadata refresh rebuilds the MPC menus and postpones the primary-plane redraw: a page switch is refreshed by the display tick after the one that raised it (the new controls were published
        // before), never by a timer. A program change does not get here (program epoch).
        if (pageSwitchNamesPending && proxyFlushTick <= proxyNamesRequestTick + 1)
            return;
        pageSwitchNamesPending = false;
        proxyNamesRequestedAt = -1;
        const int reasons = std::exchange (proxyReasons, 0);
        qNotifyGroup (e, reasons);
    }

    static constexpr VstInt32 playBase() noexcept { return reservedParamIndex() + 1; }   // "Play Osc"; "Play Env" and "Play LFO" follow, then the proxies
    static bool isPlayParam (VstInt32 index) noexcept { return index >= playBase() && index < playBase() + synthyboy_mpc::play::kParams; }
    static bool isPlaySelector (VstInt32 index) noexcept { return index >= playBase() && index < playBase() + synthyboy_mpc::play::kSelectors; }
    static int playProxyOf (VstInt32 index) noexcept { return index - playBase() - synthyboy_mpc::play::kSelectors; }   // 0 .. 23
    static int playGroupOfProxy (int proxy) noexcept { return proxy / synthyboy_mpc::play::kSlots; }
    static int playSlotOfProxy (int proxy) noexcept { return proxy % synthyboy_mpc::play::kSlots; }
    enum class PlayProxyAccess { Read, Write };
    /** Real parameter of the selected instance. The native oscillator dials are read-only while their source is off. */
    int playRealOf (int proxy, PlayProxyAccess access = PlayProxyAccess::Read) const noexcept
    {
        namespace pl = synthyboy_mpc::play;
        const int g = playGroupOfProxy (proxy);
        const int instance = playSel[g].load (std::memory_order_relaxed);
        const int slot = playSlotOfProxy (proxy);
        if (access == PlayProxyAccess::Write && g == 0 && (slot == pl::kOscPanSlot || slot == pl::kOscLevelSlot))
        {
            const int power = pl::oscPowerIndex (instance);
            if (power < 0 || paramMirror[power].load (std::memory_order_relaxed) < 0.5f)
                return -1;
        }
        if (access == PlayProxyAccess::Write && g == 2 && slot == pl::kLfoSmoothTimeSlot)
        {
            const int enabled = pl::realIndex (g, instance, pl::kLfoSmoothOnSlot);
            if (enabled < 0 || paramMirror[enabled].load (std::memory_order_relaxed) < 0.5f)
                return -1;
        }
        if (g == 1)
        {
            const int beats = pl::envBeatsIndex (instance, slot);
            const int units = pl::envUnitsIndex (instance);
            if (beats >= 0 && units >= 0 && paramMirror[units].load (std::memory_order_relaxed) >= 0.5f)
                return beats;
        }
        return pl::realIndex (g, instance, slot);
    }
    bool playLfoIsStandard() const noexcept
    {
        return tabViewState[synthyboy_mpc::overlay::IInstanceView::kTabViewRnd].load (std::memory_order_relaxed) == 0;
    }
    bool playProxyBlockedByRandomLfo (int proxy) const noexcept
    {
        namespace pl = synthyboy_mpc::play;
        const int slot = playSlotOfProxy (proxy);
        return playGroupOfProxy (proxy) == 2 && ! playLfoIsStandard()
            && (slot == pl::kLfoRiseSlot || slot == pl::kLfoSmoothTimeSlot || slot == pl::kLfoSmoothOnSlot);
    }
    float playTargetValue (int real) const noexcept
    {
        if (real < 0)
            return 0.0f;
        return synthyboy::toNormalised (synthyboy::paramTable()[real], paramMirror[real].load (std::memory_order_relaxed));
    }
    float playProxyValue (int proxy) const noexcept { return playTargetValue (playRealOf (proxy)); }
    void playMarkRealDue (unsigned real) noexcept
    {
        playRealDue[real / kPlayReportWordBits].fetch_or (uint32_t { 1 } << (real % kPlayReportWordBits), std::memory_order_release);
    }
    /** Sets a selector (any thread; the value is limited to the instances the engine has) and has the display thread report the group. */
    void playSetSelector (int group, int instance) noexcept
    {
        instance = std::min (std::max (instance, 1), synthyboy_mpc::play::kInstances[group]);
        if (group == 1 || group == 2)
            playLastSel.store (group, std::memory_order_relaxed);
        if (playSel[group].exchange (instance, std::memory_order_acq_rel) != instance)
        {
            if (group == 0)
                playOscSelectionRev.fetch_add (1, std::memory_order_release);
            else
                playEnvLfoRevision.fetch_add (1, std::memory_order_release);
            playGroupDue[group].store (true, std::memory_order_release);
        }
    }
    /** The Play oscillator selector (re)initialisation rule: show the FIRST oscillator that is ON, in the selector's order (Osc A, B, C, D, Noise), never an offline one. Called when the instance starts,
        after a preset load and after a state restore that does not carry saved selectors, NOT while the player works (switching the shown oscillator off does not move the selector). When none is on the selector stays as it is. */
    void playSelectFirstActiveOsc() noexcept
    {
        namespace pl = synthyboy_mpc::play;
        for (int instance = 1; instance <= synthyboy_mpc::playosc::kInstances; ++instance)
        {
            const int power = pl::oscPowerIndex (instance);
            if (power >= 0 && paramMirror[power].load (std::memory_order_relaxed) >= 0.5f)
            {
                playSetSelector (0, instance);
                return;
            }
        }
    }
    /** The display thread, every tick: the proxies follow their real parameters (a preset, the parameter's own tab, automation, a selector change) and the host is told. A selector change
        re-reports ALL proxies of its group (and the selector) once; a proxy the host wrote makes the real parameter reported too. A value is reported only when it differs from what the host last
        heard (so the host's own writes and its echoes are not reported back: no feedback). */
    void playPoll (AEffect* e, VstInt32 firstParam)
    {
        namespace pl = synthyboy_mpc::play;
        if (! audioMaster)
            return;
        const VstInt32 base = firstParam;
        if (! playLastValid)
        {
            for (int p = 0; p < pl::kProxies; ++p)
            {
                playLastTarget[p] = playRealOf (p);
                playLast[p].store (playTargetValue (playLastTarget[p]), std::memory_order_relaxed);
            }
            // RND can be restored before the first poll. A cached zero
            // would suppress its first announcement to the compact skin.
            nativeUiReported[nativeui::kPlayLfoStandard] = -1.0f;
            playLastValid = true;
        }
        for (int g = 0; g < pl::kGroups; ++g)
            if (playGroupDue[g].exchange (false, std::memory_order_acq_rel))
            {
                audioMaster (e, audioMasterAutomate, synthyboy_mpc::hostmap::internalToHost (base + g), 0, nullptr, pl::selectorNormalised (g, playSel[g].load (std::memory_order_relaxed)));
                for (int s = 0; s < pl::kSlots; ++s)
                {
                    const int p = g * pl::kSlots + s;
                    playLastTarget[p] = playRealOf (p);
                    const float v = playTargetValue (playLastTarget[p]);
                    playLast[p].store (v, std::memory_order_relaxed);
                    audioMaster (e, audioMasterAutomate, synthyboy_mpc::hostmap::internalToHost (base + pl::kSelectors + p), 0, nullptr, v);
                }
            }
        bool targetChanged = false;
        for (int p = 0; p < pl::kProxies; ++p)
        {
            const int real = playRealOf (p);
            const float v = playTargetValue (real);
            const bool retargeted = playLastTarget[p] != real;
            if (retargeted || std::fabs (v - playLast[p].load (std::memory_order_relaxed)) > 1.0e-6f)
            {
                playLastTarget[p] = real;
                playLast[p].store (v, std::memory_order_relaxed);
                audioMaster (e, audioMasterAutomate, synthyboy_mpc::hostmap::internalToHost (base + pl::kSelectors + p), 0, nullptr, v);
                targetChanged |= retargeted;
            }
        }
        (void) targetChanged;

        reportNativeValue (e, nativeui::kPlayLfoStandard, nativeUiValue (nativeui::kPlayLfoStandard));

        // Retargeting a proxy between writes can leave several real parameters to report.
        for (size_t word = 0; word < std::size (playRealDue); ++word)
        {
            if (playRealDue[word].load (std::memory_order_relaxed) == 0)
                continue;
            uint32_t pending = playRealDue[word].exchange (0, std::memory_order_acquire);
            for (int written = static_cast<int> (word * kPlayReportWordBits); pending != 0; ++written, pending >>= 1)
                if ((pending & 1u) != 0)
                    if (const int hostIdx = synthyboy_mpc::hostmap::engineToHost (written); hostIdx >= 0)
                        audioMaster (e, audioMasterAutomate, hostIdx, 0, nullptr, playTargetValue (written));
        }
    }

    // The display-only parameter "Overlay Instance" (the last parameter of the list; not automatable, not in the chunk): the skin shows it as a film strip colour, so the overlay knows
    // WHICH instance's page is on screen (overlay/instance_slots.h). The value is the frame of this instance's slot / 32; the host reads it with getParameter and redraws the picture
    // when the display thread reports it (audioMasterAutomate): once after creation, when the value changes and whenever the overlay thread asks (requestOverlayReport).
    std::atomic<int> overlaySlot { -1 };                       // the slot the overlay service gave this instance (-1: none, the instance never shows the overlay)
    std::atomic<float> reservedValue { 0.0f };   // what getParameter says for "Reserved"
    std::atomic<float> overlayValue { synthyboy_mpc::overlay::instanceParamValue (-1) };   // what getParameter says: the frame of the slot
    std::atomic<bool> uiFullOpen { false };                    // a overlay full screen page is open for this instance: the frame the skin hides the host widgets of the Play page at
    std::atomic<bool> overlayReportDue { false };              // set by any thread; the display thread makes the host call
    /** The display thread's wake-up (kit/display_thread.h): a publish from any thread, the audio thread included (one atomic exchange and at most one write () to a pipe), makes the next tick run within kMinTickGap
        instead of at the end of the 100 ms idle period. The thread of liveLoop uses it as its signal. */
    mpckit::WakeSignal displayWake;
    void markOverlayReportDue() noexcept
    {
        overlayReportDue.store (true, std::memory_order_release);
        displayWake.wake();
    }

    /** The value for the real slot. Display thread and startOverlay. */
    float overlayWantedValue()
    {
        const bool hideHostCells = uiFullOpen.load (std::memory_order_relaxed) && ! nativeMixerActive.load (std::memory_order_relaxed);
        const float real = hideHostCells ? synthyboy_mpc::overlay::fullScreenParamValue() : synthyboy_mpc::overlay::instanceParamValue (overlaySlot.load (std::memory_order_relaxed));
        return real;
    }
    /** The display thread, every tick: a due report is made with the value the slot wants now. Every change of what the value depends on (the slot in startOverlay, uiFullOpen, nativeMixerActive)
        raises overlayReportDue. The value is read AFTER the flag is taken, so a slot that startOverlay stored before it set the flag is never missed. */
    void overlayPoll (AEffect* e, int paramIndex)
    {
        if (! overlayReportDue.exchange (false, std::memory_order_acq_rel))
            return;
        overlayValue.store (overlayWantedValue(), std::memory_order_relaxed);
        if (audioMaster)
            audioMaster (e, audioMasterAutomate, synthyboy_mpc::hostmap::internalToHost (paramIndex), 0, nullptr, overlayValue.load (std::memory_order_relaxed));
    }

    /** The knobs the views show live (the filters' cutoff and resonance, the oscillators' frame and warp): the audio thread takes the list over at the end of its next block. Building the list constructs every
        page once (24 scenes): the display thread does it at its start, not the host's thread in VSTPluginMain. */
    void publishReadoutTargets()
    {
        if (! engine)
            return;
        synthyboy_mpc::StartupDetailScope t (synthyboy_mpc::StartupTimes::kOverlayReadout);
        std::vector<int> idx;
        synthyboy_mpc::overlay::SynthyBoyPageFactory::targetsOfAllPages (idx);
        engine->setReadoutTargets (idx.data(), static_cast<int> (idx.size()));
    }

    void startOverlay()
    {
        if (overlayAttached)
            return;
        if (engine)
        {
            publishOverlayContent();
        }
        // the plugin's tabs (overlay_layout.h) and the maker of their views, and the line of the status file only SynthyBoy knows (the quality profile of the device); the first instance of the process decides (service.h)
        static synthyboy_mpc::overlay::SynthyBoyPageFactory pageFactory;
        synthyboy_mpc::overlay::Service::instance().setStatus ([] { std::string status = "quality_profile: " + synthyboy_mpc::describeProfile (synthyboy_mpc::profileInForce().profile) + " (" + synthyboy_mpc::profileInForce().source + ")\n" + synthyboy_mpc::noteDiagnostics().formatLine();
#if MPCKIT_DEV_LOG
            struct stat flag{};
            synthyboy_mpc::PerformanceDebug::enable(::stat(mpckit::tmpFile("perf-debug").c_str(),&flag)==0);
            status += synthyboy_mpc::PerformanceDebug::report(synthyboy::sectionName);
#endif
            return status; });
        const int slot = synthyboy_mpc::overlay::Service::instance().attach (&overlayView, &mpckit::synthyboy_adapter::PageSet::get(), &pageFactory);   // the slot stays this instance's until effClose; -1: more than 16 instances
        overlaySlot.store (slot, std::memory_order_relaxed);
        overlayValue.store (synthyboy_mpc::overlay::instanceParamValue (slot), std::memory_order_relaxed);
        markOverlayReportDue();   // the first report: the display thread makes it
        overlayAttached = true;
    }
    /** Set when the overlay thread did not let go of this instance's view in time (Service::detach): the instance must then never be freed. */
    std::atomic<bool> overlayStuck { false };
    void stopOverlay() noexcept
    {
        if (! overlayAttached)
            return;
        overlayAttached = false;
        try
        {
            if (! synthyboy_mpc::overlay::Service::instance().detach (&overlayView))
                overlayStuck.store (true, std::memory_order_release);
        }
        catch (...) { overlayStuck.store (true, std::memory_order_release); }
    }

    std::atomic<bool> liveStop { false };
    std::thread liveThread;
    /** What the display thread tells whoever waits for it at effClose (shared, so that it outlives the instance when the thread is abandoned). */
    struct LiveSync { std::mutex m; std::condition_variable cv; bool done = false; };
    std::shared_ptr<LiveSync> liveSync = std::make_shared<LiveSync>();
    /** 0 the instance is deleted by effClose; 1 effClose gave up waiting for the display thread and left the instance to it (reapAfterThread); 2 the display thread has ended and found it so. */
    std::atomic<int> reapState { 0 };
    static constexpr int kLiveJoinMs = 1500;   // how long effClose waits for the display thread (a host call, a sample read: both stop at the closing flag)
    /** The last display parameter, "Overlay Instance" (only in a build with the overlay). */
    static bool isOverlayParam (VstInt32 index) noexcept { return index == overlayParamIndex(); }
    /** "Reserved", the host parameter 0: a boolean the MPC host writes (1.0 on every prepare and stop, then the value it read); nothing reads it. */
    static bool isReservedParam (VstInt32 index) noexcept { return index == reservedParamIndex(); }
    static constexpr VstInt32 reservedParamIndex() noexcept { return overlayParamIndex() + 1; }
    /** Parameter order of the shell (the bases: shell-mpc/host_param_map.h): the engine parameters (internal id == table index), "Pad Pressure", "Pad Pressure Amount",
        "Overlay Instance", Play, Q, native UI handles. */
    static constexpr VstInt32 overlayParamIndex() noexcept
    {
        return static_cast<VstInt32> (synthyboy_mpc::hostmap::kEngineCount)
             + synthyboy_mpc::kPadPressureParams
            ;
    }

    /** The display thread's whole life (called by startLive's thread). The thread is the kit's (kit/display_thread.h): SynthyBoy REGISTERS its features below, in the
        order they run each tick, and the class does the rest - every feature inside a PollGuard (poll_guard.h: an exception is caught, counted, written to the status file and, five times in a row, switches that feature
        off - it never leaves the thread: std::terminate would end the MPC application), the grid of ticks (100 ms) and the scheduling of the
        thread (normal policy, nice 0, all CPUs: not lower than normal, this thread holds host locks while it is inside audioMasterAutomate, and a starved holder would make the host's own threads wait for it). */
    void liveLoop (AEffect* e)
    {
        mpckit::DisplayThread display (this, "sb-display", &displayWake);
#if defined(__linux__)
        unsigned cpuPlanSeen = 0;   // applied on the passes of run () only: run () resets the affinity first (useNormalScheduling), so a call here would mark the plan seen and be undone
        display.addUnguarded ([&] { synthyboy_mpc::overlay::Service::applyCpusToThisThread (cpuPlanSeen); });
#endif
        bool readoutPublished = false;
        display.add ("overlay report", [&] { overlayPoll (e, PluginInstance::overlayParamIndex()); });   // "Overlay Instance": the first parameter of the overlay block (after the LFO cursors and the pad pressure parameters)
        display.add ("program epoch", [&] { programEpochBegin(); });                                         // first: drops what a program change makes redundant before any poll raises a request
        display.add ("Play presentation", [&] { playPresentationPoll(); });                                  // the models a program / state load asked for, built here and not on the host's thread: before the polls that report them
        display.add ("Play proxies", [&] { playPoll (e, PluginInstance::playBase()); });                     // the Play page: the selectors and the proxies after it
        display.add ("choice list", [&] { choiceListPoll (e); });                                              // the native choice lists (native_choice_list.h): before the report of the cells it fills
        display.add ("Native UI", [&] { nativeUiPoll (e); });
        display.add ("macro name", [&] { macroNamePoll(); });
        display.add ("Q proxies", [&] { qPoll (e); });                                                          // the Q proxies after them
        display.add ("page writes", [&] { uiPoll (e); });
#if defined(__linux__)
        display.add ("external matrix", [&] { externalMatrixPoll(); });
#endif                                                      // what the plugin-drawn pages wrote
        display.add ("content loading", [&] { contentPoll(); });                                          // a sample or an instrument the browser asked for
        display.add ("LFO shape", [&] { lfoShapePoll (e); });                                                 // a drawn LFO shape the LFO page wrote
        display.add ("Scalar curve", [&] { scalarCurvePoll (e); });                                                                  // a NOTE / VELO curve the curve editor wrote
        display.add ("PZ filter curve", [&] { filterCurvePoll (e); });
        display.add ("content undo", [&] { contentUndoPoll(); });                                              // an undo step the host asked for through setParameter
        display.addUnguarded ([&]
        {
            if (! readoutPublished)   // once, after the first report of the overlay slot above (see publishReadoutTargets)
            {
                readoutPublished = true;
                try { publishReadoutTargets(); } catch (...) {}
            }
            if (engine)
                synthyboy_mpc::startupTimes().setWavetableMs (engine->wavetableBuildMs());   // the background builder goes on after prepare: the status shows its running total
        });
        display.run ([this] { return liveStop.load (std::memory_order_relaxed) || closing.load (std::memory_order_acquire); },
                     [this] { return hostKnows.load (std::memory_order_acquire); });   // not ready: the host has not called us yet, so it may not hold this effect's pointer: no callback before it does, and no report is taken out of its flag meanwhile
    }

    void startLive (AEffect* e)
    {
        std::shared_ptr<LiveSync> sync = liveSync;
        liveThread = std::thread ([this, e, sync]
        {
            try { liveLoop (e); }
            catch (...) { synthyboy_mpc::PollStatus::report ("display thread", this, 1, true, "an exception reached the top of the thread"); }
            if (contentJob.valid()) contentJob.wait();
            {
                std::lock_guard<std::mutex> g (sync->m);
                sync->done = true;
            }
            sync->cv.notify_all();
            reapAfterThread();   // the last thing this thread does: when effClose gave up waiting, the instance is deleted here
        });
    }

    /** The display thread has ended. When effClose stopped waiting for it (reapState 1) nobody else will free the instance: this thread does, and touches nothing of it afterwards. */
    void reapAfterThread() noexcept
    {
        if (reapState.exchange (2) == 1)
        {
            if (overlayStuck.load (std::memory_order_acquire))
                return;   // the overlay thread may still use the view: the instance stays
            delete this;
        }
    }


    std::atomic<bool> padPressure { synthyboy_mpc::kPadPressureDefaultOn };
    std::atomic<float> padPressureAmount { synthyboy_mpc::kPadPressureDefaultPercent }; // percent, 0 .. 100

    /** Hands the settings to the engine (any thread; a no-op for an engine that has no pad pressure layer). */
    void updateEnginePadPressure() noexcept
    {
        if (engine)
            synthyboy::setPadPressureToCutoff (*engine, synthyboy_mpc::padPressureDepth (padPressure.load (std::memory_order_relaxed), padPressureAmount.load (std::memory_order_relaxed)));
    }

    /** Index of "Pad Pressure": after the engine positions (hostmap::kEngineCount). */
    static constexpr int padPressureBase() noexcept
    {
        return synthyboy_mpc::hostmap::kEngineCount;
    }
    static bool isPadPressureParam (VstInt32 index) noexcept
    {
        return index >= padPressureBase() && index < padPressureBase() + synthyboy_mpc::kPadPressureParams;
    }



    PluginInstance()
    {
        synthyboy_mpc::PlayLog::refresh();   // the debug log of the host's calls (play_log.h) is on from the first call when its switch file is there
        qBank.bind (&overlayView);   // the proxies read the values of the targets through the overlay view (the parameter mirror)
        outputStage.prepare (sampleRate > 0.0 ? sampleRate : 44100.0);
        applyTierTrim();
        outputStage.reset();
        applyOutputLimiter();
        engine = synthyboy::createEngine();
        updateEnginePadPressure();
        synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kEngineCreate);
        MPCKIT_LOG ("startup", info, "engine created at %.2f ms", mpckit::devlog::logger().elapsedMs());

        // Build content store path: Content/ next to the plugin binary.
        // UserContentStore keeps its files under <user directory>/content.
        Dl_info info;
        std::string pluginFolder;
        if (dladdr (reinterpret_cast<const void*>(&VSTPluginMain), &info) && info.dli_fname)
            pluginFolder = synthyboy_mpc::pluginFolderFor (info.dli_fname);

        std::string contentDir;
        if (!pluginFolder.empty())
        {
            contentDir = synthyboy_mpc::contentDirFor (pluginFolder);
            contentDirPath = contentDir;
            const std::string wtCacheDir = synthyboy_mpc::wavetableCacheDirFor (pluginFolder);
            if (! wtCacheDir.empty())
            {
                synthyboy::synth::WavetableRegistry::instance().setCacheDirectory (wtCacheDir);
                synthyboy::synth::WavetableRegistry::instance().setAsyncCacheWrites (true);   // a table that was built is written to the cache by a worker thread, never by the thread that wanted the table (a 3.1 MB write on the Key 61's flash took part of effSetProgram's 514 ms, m-120)
            }
            // A content directory that is missing or cannot be used must not keep the plugin from loading: it then runs without a store.
            try
            {
                contentStore = std::make_unique<synthyboy::UserContentStore> (contentDir);
                contentStore->addPackRoot (contentDir + "/packs"); // installed content packs: <user directory>/packs/<pack>/<file>
            }
            catch (...) { contentStore.reset(); }
            if (engine && contentStore)
                engine->setContentStore (contentStore.get());
        }
        synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kContentStore);

        // Scan factory presets (never on the audio thread).
        {
            MPCKIT_SCOPE ("startup", "scan factory presets");
            if (!contentDir.empty())
            {
                // the preset index when it is valid and current (one small file, program_list.h), else the scan; user presets outside this folder are not in the index
                std::string source;
                programs = synthyboy_mpc::loadPrograms (contentDir + "/presets", &source);
                MPCKIT_LOG ("startup", info, "%zu programs from %s", programs.size(), source.c_str());
            }
        }
        synthyboy_mpc::startupTimes().setProgramCount (numPrograms());
        synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kScanPresets);

        // Apply default values to engine and mirror
        if (engine)
        {
            const auto* table = synthyboy::paramTable();
            size_t count = synthyboy::paramCount();
            defaultParamWrites = engine->applyDefaultParams();   // the engine holds the defaults from its constructor: only the writes that have a side effect are repeated
            for (size_t i = 0; i < count; ++i)
            {
                paramMirror[i].store(table[i].def, std::memory_order_relaxed);
                paramUndo[i].store (std::nanf (""), std::memory_order_relaxed);
            }
        }
        refreshNativeMixerVisuals (false); // seed the native read-only bank before first exposure
        playSelectFirstActiveOsc();
        requestPlayPresentation();
        synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kDefaultParams);
        localModNode=synthyboy_mpc::LocalModBus::attach(
            [this](int i){return synthyboy::toNormalised(synthyboy::paramTable()[i],paramMirror[i].load(std::memory_order_relaxed));},
            [this](int i,float v,uint64_t g){
                // State capture takes contentMutex before the registry lock. Never wait in reverse order.
                std::unique_lock<std::mutex> stateLock(contentMutex,std::try_to_lock);
                if(!stateLock.owns_lock()||closing.load(std::memory_order_acquire)||programLoadPending.load(std::memory_order_acquire)||stateGeneration.load(std::memory_order_acquire)!=g)return false;
                uiWrite(i,v);return true;
            },
            [this]{return closing.load(std::memory_order_acquire)||localModTransition.load(std::memory_order_acquire)||programLoadPending.load(std::memory_order_acquire)?UINT64_MAX:stateGeneration.load(std::memory_order_acquire);},
            [this]{const int p=currentProgram.load(std::memory_order_relaxed);return p>0&&p<numPrograms()?programs[p-1].name:std::string("Init");},
            [this](uint64_t g,const std::function<bool()>& write){
                std::unique_lock<std::mutex> sourceLock(contentMutex,std::try_to_lock);
                if(!sourceLock.owns_lock()||closing.load(std::memory_order_acquire)||programLoadPending.load(std::memory_order_acquire)||stateGeneration.load(std::memory_order_acquire)!=g)return false;
                return write();
            });
        externalMatrix.setLocalSource(localModNode);
    }

    /** The end of this instance's life (effClose calls it, the destructor again, harmlessly), in the order that keeps everything alive for whoever still uses it:
          0. `closing` is set first: from here no thread of this instance calls the host (the HostGate answers 0), every loop stops at its next look, a sample being read stops at its next block;
          1. the display thread is told to stop and WAITED FOR for at most kLiveJoinMs. It is the only thread of ours that calls the host (audioMasterAutomate) or touches the instance besides the host's own
             threads. When it does not end in time (it is inside a host call that does not return, or a disk read of a slow medium) it is DETACHED and the instance is left to it: this function returns
             false, effClose does not delete the instance, and the thread deletes it itself as the last thing it does (reapAfterThread). Nothing is joined without a limit and nothing is used after it was freed;
             the host is never held up for longer than the limit;
          2. the overlay forgets the instance: its slot is freed and the overlay thread no longer holds the view (Service::detach waits for the controller's lock for a limited time; when the overlay thread
             does not let go, the view could still be used: the instance is then kept alive for good, a few megabytes lost instead of a crash);
          3. only then the callback statistics stop and the members are destroyed (the destructor's own order).
        Returns true when the caller may delete the instance now. */
    bool shutdown() noexcept
    {
        closing.store (true, std::memory_order_release);
        clipShapeImport.invalidate();
        synthyboy_mpc::LocalModBus::detach(localModNode);
        externalMatrix.invalidate();
        bool deletable = true;
        liveStop.store (true, std::memory_order_relaxed);
        if (liveThread.joinable())
        {
            std::unique_lock<std::mutex> lk (liveSync->m);
            const bool ended = liveSync->cv.wait_for (lk, std::chrono::milliseconds (kLiveJoinMs), [this] { return liveSync->done; });
            lk.unlock();
            int expected = 0;
            if (ended || ! reapState.compare_exchange_strong (expected, 1))
                liveThread.join();   // it has ended (or ends this very moment: it has set `done` or finished already)
            else
            {
                liveThread.detach();   // the thread frees the instance when it ends
                deletable = false;
            }
        }
        stopOverlay();
        if (overlayStuck.load (std::memory_order_acquire))
            deletable = false;
        return deletable;
    }

    /** True when a program load of this state should not decode its content on the calling (host) thread: real-time use, an engine and a store to decode with, and content the engine says is not ready. */
    bool backgroundLoadWanted (const synthyboy::ParamValues& values, const synthyboy::StateContent& c) const
    {
        return engine && contentStore && mainsOn && ! synchronousLoads.load (std::memory_order_relaxed)
            && ! engine->contentReadyFor (c, values.plain, synthyboy::paramCount());
    }
    /** The end of a background program load, on the job's thread: the whole audible state at once, or nothing when a newer state change came meanwhile. */
    void finishProgramLoad (uint64_t serial, const synthyboy::ParamValues& values, const synthyboy::StateContent& loaded, uint64_t publishSeqAtCall, std::shared_ptr<const synthyboy::synth::ContentSet> decoded)
    {
        std::lock_guard<std::mutex> g (contentMutex);
        if (serial != programLoadSerial.load (std::memory_order_acquire) || closing.load (std::memory_order_acquire) || ! engine)
        {
            programLoadsDropped.fetch_add (1, std::memory_order_relaxed);   // a newer program or chunk was applied, or the instance is closing: this state is never applied late
            return;
        }
        synthyboy::ParamValues applied = values;
        const size_t count = synthyboy::paramCount();
        for (size_t i = 0; i < count; ++i)   // a write of the host or of the overlay during the wait is in the mirror: it wins over the preset's value
        {
            const float m = paramMirror[i].load (std::memory_order_relaxed);
            if (! std::isnan (m))
                applied.plain[i] = m;
        }
        captureMixer (applied);
        engine->setPresetParams (applied);
        try
        {
            if (decoded && contentPublishSeq.load (std::memory_order_acquire) == publishSeqAtCall)
                engine->setPreparedContent (loaded, std::move (decoded));
            else
                engine->setContent (content);   // another writer changed the content during the wait (a drawn curve, an undo step): the current content, built here (not the host's thread)
            engine->readyContent();
            publishOverlayContent();
            applyOutputLimiter();
            stageTierTrim();
            publishMixer();
        }
        catch (...)
        {
            // The content could not be built (out of memory). The parameters are staged already, so the request below still follows:
            // a stage without its request would keep the audio thread on the old snapshot. The engine keeps the content it has.
        }
        engine->beginPreset();   // last: the audio thread fades the old preset out, then takes the state and the trim
        synthyboy_mpc::noteDiagnostics().setTierTrimDb (tierTrimDb.load (std::memory_order_relaxed));
        programLoadPending.store (false, std::memory_order_release);
        programLoadsApplied.fetch_add (1, std::memory_order_relaxed);
    }
    /** Starts the job of a background program load (the host side of the state is applied already). */
    void startProgramLoad (uint64_t serial, uint64_t publishSeqAtCall, const synthyboy::ParamValues& values, const synthyboy::StateContent& c)
    {
        auto job = [this, serial, publishSeqAtCall, vals = std::make_shared<synthyboy::ParamValues> (values), loaded = c, store = *contentStore] () mutable
        {
            synthyboy_mpc::useNormalScheduling (0, "sb-load");
            const long long t0 = synthyboy_mpc::StartupTimes::nowNs();
            std::shared_ptr<const synthyboy::synth::ContentSet> decoded;
            try { decoded = engine->prepareStateContent (loaded, vals->plain, synthyboy::paramCount(), &store); }
            catch (...) {}
            const double builtMs = static_cast<double> (synthyboy_mpc::StartupTimes::nowNs() - t0) / 1.0e6;
            (void) builtMs;   // the log line below is compiled out in a release build
            if (programLoadGateForTest)
                programLoadGateForTest (serial);
            finishProgramLoad (serial, *vals, loaded, publishSeqAtCall, std::move (decoded));
            MPCKIT_LOG ("perf", info, "program load serial=%llu content built in %.2fms, applied %u dropped %u", static_cast<unsigned long long> (serial), builtMs,
                        programLoadsApplied.load (std::memory_order_relaxed), programLoadsDropped.load (std::memory_order_relaxed));
        };
        std::future<void> started;
        try { started = std::async (std::launch::async, job); }
        catch (...) { job(); return; }   // no thread to be had: the load runs here, as it always did
        std::lock_guard<std::mutex> g (programLoadJobsMutex);
        programLoadJobs.erase (std::remove_if (programLoadJobs.begin(), programLoadJobs.end(),
                                               [] (std::future<void>& f) { return f.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }), programLoadJobs.end());
        programLoadJobs.push_back (std::move (started));
    }
    void drainProgramLoads() noexcept
    {
        std::vector<std::future<void>> jobs;
        {
            std::lock_guard<std::mutex> g (programLoadJobsMutex);
            jobs = std::move (programLoadJobs);
        }
        for (std::future<void>& j : jobs)
            if (j.valid())
                j.wait();
    }

    ~PluginInstance()
    {
        (void) shutdown();
        drainProgramLoads();
        if (contentJob.valid()) contentJob.wait();
        if (engine)
            engine->setContentStore(nullptr);
    }
};

static_assert (PluginInstance::nativeUiBase() + nativeui::kCount == synthyboy_mpc::hostmap::kInternalCount, "the native UI bank is the last internal block");

// ---------------------------------------------------------------------------
// Helper: get instance from AEffect
// ---------------------------------------------------------------------------

/** The rule of usesFormattedNativeValue () by the parameter's key (run once per parameter, when the table of usesFormattedNativeValue () is built). */
static bool formattedNativeValueByKey (const synthyboy::ParamInfo& info) noexcept
{
    const char* key = info.key;
    // Mixer native labels read direct engine parameters. Include the same units
    // and PAN names as the overlay; effGetParamLabel is empty for these handles.
    if (std::strcmp (key, "master.volume") == 0 || std::strcmp (key, "bus1.level") == 0
        || std::strcmp (key, "bus2.level") == 0)
        return true;
    const char* sourceField = nullptr;
    mixerGeneratorField (key, sourceField);
    if (mixerGeneratorLevelField (sourceField))
        return true;
    if (std::strncmp (key, "filter", 6) != 0 || (key[6] != '1' && key[6] != '2') || key[7] != '.')
        return false;
    for (const char* name : { "cutoff", "resonance", "drive", "mix", "keytrack", "var", "comb_offset", "blend",
                              "formant.x", "formant.y", "formant.transpose", "formant.resonance", "formant.spread",
                              "bus1_send", "bus2_send", "level", "pan" })
        if (std::strcmp (key + 8, name) == 0)
            return true;
    return false;
}

/** True for the direct native controls of the Mixer (levels, pan, bus sends) and the Filter pages (cutoff, resonance, drive, mix, keytrack, var, comb offset, blend and the formant fields).
    `info` is an entry of paramTable (); the answer comes from a table by position that is built once per process (the host asks per parameter in effGetParamDisplay and effGetParamLabel). */
static bool usesFormattedNativeValue (const synthyboy::ParamInfo& info) noexcept
{
    static const std::vector<unsigned char> table = []
    {
        const synthyboy::ParamInfo* all = synthyboy::paramTable();
        std::vector<unsigned char> t (synthyboy::paramCount());
        for (size_t i = 0; i < t.size(); ++i)
            t[i] = formattedNativeValueByKey (all[i]) ? 1 : 0;
        return t;
    }();
    const ptrdiff_t i = &info - synthyboy::paramTable();
    return i >= 0 && static_cast<size_t> (i) < table.size() ? table[static_cast<size_t> (i)] != 0 : formattedNativeValueByKey (info);
}

/** The four parameters the STYLE display of a filter needs, looked up once per process. */
struct FilterStyleParams
{
    const synthyboy::ParamInfo* style[2] {};
    const synthyboy::ParamInfo* model[2] {};
};
static const FilterStyleParams& filterStyleParams() noexcept
{
    static const FilterStyleParams p = []() noexcept
    {
        FilterStyleParams f;
        f.style[0] = synthyboy::findParamByKey ("filter1.style");
        f.style[1] = synthyboy::findParamByKey ("filter2.style");
        f.model[0] = synthyboy::findParamByKey ("filter1.model");
        f.model[1] = synthyboy::findParamByKey ("filter2.model");
        return f;
    }();
    return p;
}

static PluginInstance* getInstance(AEffect* e) noexcept
{
    return static_cast<PluginInstance*>(e->object);
}


// ---------------------------------------------------------------------------
// Helper: current program name (handles the "no program" state)
// ---------------------------------------------------------------------------

static std::string currentProgramName (PluginInstance* inst)
{
    {
        std::lock_guard<std::mutex> g (inst->programMutex);
        if (inst->noProgram)
            return inst->noProgramName.empty() ? "Init" : inst->noProgramName;
    }
    int prog = static_cast<int> (inst->currentProgram.load (std::memory_order_relaxed));
    if (prog >= 1 && prog < inst->numPrograms())
        return inst->programs[static_cast<size_t> (prog - 1)].name;
    return "Init";
}

/** The chunk of effGetChunk. */
template <class AfterRead>
static std::string captureStateChunk (PluginInstance* inst, AfterRead afterRead)
{
    // A whole-state load uses the same lock as this read of the mirror and content.
    std::lock_guard<std::mutex> contentGuard (inst->contentMutex);
    synthyboy::ParamValues values = synthyboy::ParamValues::defaults();
    for (size_t i = 0; i < synthyboy::paramCount(); ++i)
        values.plain[i] = inst->paramMirror[i].load (std::memory_order_relaxed);
    inst->captureMixer (values);
    afterRead();
    // A save immediately after deleting/assigning a route must include pending metadata and curve resets.
    const auto edits = inst->externalMatrix.pendingEdits(inst->stateGeneration.load(std::memory_order_acquire));
    std::string state;
    if(edits.empty())
        state=synthyboy::saveState(values,inst->content);
    else
    {
        auto content=inst->content;
        for(const auto& edit:edits)synthyboy_mpc::ModSlotEdits::apply(content,edit);
        state=synthyboy::saveState(values,content);
    }
    // the shell's members in the order of state_chunk.h (program head, state, Play selectors, tab views, limiter, pad pressure last), written in one pass
    synthyboy_mpc::ChunkMembers m;
    m.program = static_cast<int> (inst->currentProgram.load (std::memory_order_relaxed));
    m.programName = currentProgramName (inst);
    m.localModIdentity=synthyboy_mpc::LocalModBus::identity(inst->localModNode);
    for (int g = 0; g < synthyboy_mpc::play::kGroups; ++g)
        m.playSel[g] = inst->playSel[g].load (std::memory_order_relaxed);
    for (int f = 0; f < synthyboy_mpc::tabview::kFields; ++f)
        m.tabView[f] = inst->tabViewState[f].load (std::memory_order_relaxed);
    m.outputLimiter = inst->outputLimiter.load (std::memory_order_relaxed);
    m.padPressure = inst->padPressure.load (std::memory_order_relaxed);
    m.padPressureAmount = inst->padPressureAmount.load (std::memory_order_relaxed);
    return synthyboy_mpc::composeStateChunk (state, m);
}

static std::string buildStateChunk (PluginInstance* inst)
{
    return captureStateChunk (inst, [] {});
}

// ---------------------------------------------------------------------------
// Apply a complete state to the engine and mirror
// ---------------------------------------------------------------------------

/** Applies a complete state. `audible` true: all of it, the engine's side included (the synchronous load: effSetChunk, an offline effSetProgram, and a program whose content is ready). `audible` false: everything the
    host and the project can see (the parameter mirror, the content of the state, the names), but nothing that reaches the engine or the overlay's copy of the content: a background program load applies that later
    (PluginInstance::finishProgramLoad). Returns the serial of this state change and the content publication counter after it (a background load needs both); every call moves the serial, which drops a program load
    that is still waiting for its content. */
template <class CommitShellState>
static std::pair<uint64_t, uint64_t> applyStateImpl (PluginInstance* inst, const synthyboy::ParamValues& values, synthyboy::StateContent&& content,
                                                      bool audible, CommitShellState commitShellState)
{
    inst->externalMatrix.invalidate();
    inst->clipShapeImport.invalidate();
    inst->ensureUserWavetableRootsFor (content);   // a file of the user wavetable folders: the drives are pack roots before the engine reads the reference (the lock below is not held yet)
    std::lock_guard<std::mutex> contentGuard (inst->contentMutex);
    struct LocalTransition { std::atomic<bool>& flag; explicit LocalTransition(std::atomic<bool>& f):flag(f){flag.store(true,std::memory_order_release);} ~LocalTransition(){flag.store(false,std::memory_order_release);} } transition(inst->localModTransition);
    const uint64_t serial = inst->programLoadSerial.fetch_add (1, std::memory_order_acq_rel) + 1;
    inst->programLoadPending.store (! audible, std::memory_order_release);
    const size_t count = synthyboy::paramCount();
    if (audible && inst->engine)
        inst->engine->readyContentFor (values.plain, count);   // not the audio thread: the tables the state names are built BEFORE its parameters are set, so index and table take effect together
    for (size_t i = 0; i < count; ++i)
    {
        inst->paramMirror[i].store(values.plain[i], std::memory_order_relaxed);
        inst->paramUndo[i].store (std::nanf (""), std::memory_order_relaxed);   // a whole new state: no "value before the last change" any more
    }
    inst->stageMixer (values);   // a preset / chunk without a mixer block clears the desired masks
    inst->refreshNativeMixerVisuals (false);
    inst->mixerVisualsDue.store (true, std::memory_order_release);
    inst->mixerHandlesDue.store (true, std::memory_order_release);   // the host's Mute / Solo handles follow the new masks
    bool namesChanged = false;
    for (int m = 0; m < synthyboy::kNumMacros; ++m)
        namesChanged = namesChanged || inst->content.macroNames[m] != content.macroNames[m];
    inst->content = std::move(content);
    inst->contentUndo.reset (synthyboy_mpc::curvesOf (inst->content));
    commitShellState();
    if (audible && inst->engine)
    {
        auto applied = values;
        inst->captureMixer (applied);
        inst->engine->setPresetParams (applied);
        try
        {
            inst->engine->setContent(inst->content);
            inst->engine->readyContent();   // not the audio thread: the built-in tables the state names are there before the next block (a table another thread is still making is waited for)
            inst->publishMixer();
        }
        catch (...)
        {
            // As in finishProgramLoad: the request must follow the stage also when the content could not be built.
        }
        inst->engine->beginPreset();    // the whole audible state is applied: the audio thread fades the old output out and swaps (IEngine::beginPreset)
    }
    else if (audible)
        inst->publishMixer();
    inst->scaleInput.store (PluginInstance::ScaleInputHidden);
    inst->oscSnapInput.bind (-1);
    if (audible)
        inst->publishOverlayContent();
    if (namesChanged)
        inst->macroNamesDue.store (true, std::memory_order_release);   // the display thread tells the host the names of the Q proxies are other now
    inst->externalMatrix.invalidate();
    inst->stateGeneration.fetch_add (1, std::memory_order_release);
    inst->clipShapeImport.invalidate();
    return { serial, inst->contentPublishSeq.load (std::memory_order_acquire) };
}

/** The state of effSetProgram, with the output stage settings of its preset. When the engine says the content is not ready and the use is real-time, the content is built on a job's thread and the audible part
    (the engine's parameters and content, the output limiter and trim) follows when it is ready; the previous preset sounds unchanged until then. Otherwise everything is applied before the call returns, as ever. */
static void applyProgramState (PluginInstance* inst, const synthyboy::ParamValues& values, synthyboy::StateContent&& content,
                               int program, bool limiterOn, float trimDb)
{
    const bool audible = ! inst->backgroundLoadWanted (values, content);
    synthyboy::StateContent loadingContent;
    if (! audible)
        loadingContent = content;
    const auto mark = applyStateImpl (inst, values, std::move (content), audible, [&] {
        inst->currentProgram.store (program, std::memory_order_relaxed);
        inst->setNoProgram (false, std::string());
        inst->playSelectFirstActiveOsc();
        inst->outputLimiter.store (limiterOn, std::memory_order_relaxed);
        inst->tierTrimDb.store (trimDb, std::memory_order_relaxed);
        if (audible)
        {
            inst->stageTierTrim();
            inst->applyOutputLimiter();
            synthyboy_mpc::noteDiagnostics().setTierTrimDb (trimDb);
        }
    });
    if (! audible)
        inst->startProgramLoad (mark.first, mark.second, values, loadingContent);
}

/** effGetParameterProperties of a parameter of the engine's table (also what a Play proxy reports for the instance that is selected). */
static void fillParameterProperties (const synthyboy::ParamInfo& info, VstParameterProperties* props)
{
    std::memset(props, 0, sizeof(*props));
    synthyboy_mpc::putBounded (props->label, sizeof(props->label), synthyboy::unitLabel(info.unit));
    props->stepFloat = info.interval > 0 ? info.interval : (info.max - info.min) / 1000.0f;
    props->smallStepFloat = info.interval > 0 ? info.interval : (info.max - info.min) / 10000.0f;
    props->largeStepFloat = info.interval > 0 ? info.interval : (info.max - info.min) / 100.0f;
    props->flags = kVstParameterCanRamp;
    bool integerRange = (info.flags & synthyboy::kParamStepped) != 0;
    // Master NumericOverlay needs plain integer bounds. These stepped values
    // use a linear engine scale and each already constrains writes to integers.
    if (info.interval == 1.0f && std::strncmp (info.key, "master.", 7) == 0)
        integerRange = true;
    if (integerRange)
    {
        props->flags |= kVstParameterUsesIntegerMinMax;
        props->minInteger = static_cast<VstInt32>(info.min);
        props->maxInteger = static_cast<VstInt32>(info.max);
        props->stepInteger = info.interval > 0 ? static_cast<VstInt32>(info.interval) : 1;
    }
}

// ---------------------------------------------------------------------------
// Dispatcher
// ---------------------------------------------------------------------------

/** The host display text of engine parameter `index` at the plain value `plain` (effGetParamDisplay of a parameter of the engine's table; the native choice lists name their rows with it, so a row
    reads exactly as the control does once it is chosen). */
static void engineParamDisplay (PluginInstance* inst, int index, float plain, char* buf, size_t kCap)
{
    const synthyboy::ParamInfo* info = synthyboy::paramTable() + index;
    static const auto* firstStep = synthyboy::findParamByKey ("voicectl.s1.pan");
    static const auto* lastStep = synthyboy::findParamByKey ("voicectl.s8.mod2");
    if (firstStep && lastStep && info >= firstStep && info <= lastStep)
    {
        const int row = static_cast<int> (info - firstStep) % synthyboy_mpc::ui::voicegrid::kNumRows;
        synthyboy_mpc::ui::voicegrid::formatValue (row, plain * 0.01f, buf, kCap);
        return;
    }
    // Passive native Filter selectors read the engine handle without an
    // editable proxy. STYLE still uses that filter's current model names.
    const FilterStyleParams& fs = filterStyleParams();
    const bool filter1Style = info == fs.style[0];
    const bool filter2Style = info == fs.style[1];
    if (filter1Style || filter2Style)
    {
        const auto* modelInfo = fs.model[filter1Style ? 0 : 1];
        const int model = modelInfo != nullptr ? static_cast<int> (std::lround (
            inst->paramMirror[modelInfo - synthyboy::paramTable()].load (std::memory_order_relaxed))) : 0;
        const int count = synthyboy::filters::filterModelStyleCount (model);
        const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (model, synthyboy::filters::filterModelStyleNames (model));
        synthyboy_mpc::putBounded (buf, kCap, count > 0 && names != nullptr
            ? names[std::clamp (static_cast<int> (std::lround (plain)), 0, count - 1)] : "");
        return;
    }
    // The native Mixer and passive Filter dials read the raw engine handle: the display carries its unit, like the active native dials
    // (the host label of these parameters is empty, see effGetParamLabel).
    if (usesFormattedNativeValue (*info))
    {
        synthyboy_mpc::overlay::uibind::formatValue (*info, plain, buf, kCap);
        return;
    }
    synthyboy::valueToText (*info, plain, buf, kCap);
}

static VstIntPtr dispatch(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt);

// The entry the host calls. The plugin runs inside the MPC's own process (no sandbox) and the VST2 interface is a C ABI:
// no exception may leave it. Whatever fails inside (allocation, file access, a parser) ends the call with 0.
static VstIntPtr pluginDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index,
                                   VstIntPtr value, void* ptr, float opt)
{
    if (e != nullptr)
        if (PluginInstance* inst = getInstance (e))
        {
            if (opcode != effClose && inst->closing.load (std::memory_order_acquire))
                return 0;   // effClose has begun: nothing else is served
            if (! inst->hostKnows.load (std::memory_order_relaxed))
                inst->hostKnows.store (true, std::memory_order_release);   // the host holds the AEffect pointer now: the display thread may call it back
        }
    synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kFirstCall);   // the host's first call of this plugin (once; a relaxed load afterwards)
    // What the host waits for while it opens the plugin: the time of every call it makes of us up to the first audio block, the longest of each kind kept (status file host_call_max_ms_*).
    // Not the per-block audio calls; after the first audio block a call costs one relaxed load here.
    int slot = -1;
    const bool timed = synthyboy_mpc::startupTimes().recordingCalls();
    switch (timed ? opcode : effProcessEvents)
    {
        case effOpen: slot = synthyboy_mpc::StartupTimes::kCallOpen; break;
        case effSetProgram: slot = synthyboy_mpc::StartupTimes::kCallSetProgram; break;
        case effGetProgramName: slot = synthyboy_mpc::StartupTimes::kCallGetProgramName; break;
        case effGetProgramNameIndexed: slot = synthyboy_mpc::StartupTimes::kCallGetProgramNameIndexed; break;
        case effGetChunk: slot = synthyboy_mpc::StartupTimes::kCallGetChunk; break;
        case effSetChunk: slot = synthyboy_mpc::StartupTimes::kCallSetChunk; break;
        case effMainsChanged: slot = synthyboy_mpc::StartupTimes::kCallMains; break;
        case effSetSampleRate: slot = synthyboy_mpc::StartupTimes::kCallSampleRate; break;
        case effSetBlockSize: slot = synthyboy_mpc::StartupTimes::kCallBlockSize; break;
        case effGetParamName: case effGetParamLabel: case effGetParamDisplay: case effGetParameterProperties: case effCanBeAutomated: slot = synthyboy_mpc::StartupTimes::kCallParamInfo; break;
        case effProcessEvents: break;   // every block, on the audio thread: not timed here
        default: slot = synthyboy_mpc::StartupTimes::kCallOther; break;
    }
    const int64_t t0 = slot >= 0 ? synthyboy_mpc::StartupTimes::nowNs() : 0;
    VstIntPtr result = 0;
    // The host addresses parameters by its own (dense) list; inside the plugin they have their internal ids (host_param_map.h). A host index that is not on the list has no answer.
    switch (opcode)
    {
        case effGetParamName: case effGetParamLabel: case effGetParamDisplay: case effCanBeAutomated: case effGetParameterProperties: case effString2Parameter:
            index = synthyboy_mpc::hostmap::hostToInternal (index);
            if (index < 0)
                return 0;
            break;
        default: break;
    }
    try { result = dispatch(e, opcode, index, value, ptr, opt); }
    catch (...) { result = 0; }
    if (opcode == effSetProgram || opcode == effSetChunk || opcode == effSetProgramName)
        if (PluginInstance* inst = getInstance (e))
            inst->displayWake.wake();   // a program or state change: the display thread reports what it makes due (names, selectors, the epoch) at once
    if (slot >= 0)
    {
        const auto ns = synthyboy_mpc::StartupTimes::nowNs() - t0;
        synthyboy_mpc::startupTimes().callDone (static_cast<synthyboy_mpc::StartupTimes::Call> (slot), ns);
    }
    return result;
}

static VstIntPtr dispatch(AEffect* e, VstInt32 opcode, VstInt32 index,
                          VstIntPtr value, void* ptr, float opt)
{
    if (opcode == effGetVstVersion)
        return 2400;

    PluginInstance* inst = getInstance(e);
    if (!inst && opcode != effOpen && opcode != effClose)
        return 0;
    // a latency change (the LIMIT switch, a chunk, Bode's latency) is told here: never on the audio thread (effProcessEvents), never while closing
    if (inst && opcode != effProcessEvents && opcode != effClose && inst->latencyDirty.load (std::memory_order_acquire) && inst->latencyDirty.exchange (false, std::memory_order_acq_rel))
    {
        const int lat = inst->latencyNow();
        if (lat != inst->latencyReported.load (std::memory_order_relaxed))
        {
            e->initialDelay = static_cast<VstInt32> (lat);
            inst->latencyReported.store (lat, std::memory_order_relaxed);
            inst->audioMaster (e, audioMasterIOChanged, 0, 0, nullptr, 0.0f);
        }
    }

    switch (opcode)
    {
    case effOpen:
    {
        // effOpen can be called multiple times; the MPC calls it twice during load
        // We don't reallocate: the instance already exists
        return 1;
    }

    case effClose:
    {
        // Free both the instance and the AEffect struct
        if (inst)
        {
            synthyboy_mpc::PlayLog::line ("effClose: instance %p", static_cast<void*> (inst));
            const bool deletable = inst->shutdown(); // the display thread has ended (no host callback after this) or was given up on after its limit, the overlay has forgotten the instance and its slot
            e->object = nullptr;
            if (deletable)
                delete inst;   // else a thread or the overlay still holds it: it frees itself (display thread) or stays (overlay stuck); see PluginInstance::shutdown
            else
                return 1;      // the display thread that was given up on still holds this AEffect and may hand it to the host callback: it stays allocated with the instance
        }
        delete e;
        return 1;
    }

    case effSetProgram:
    {
        if (!inst) return 0;
        // VST2: value is the program index, index is unused
        int prog = static_cast<int>(value);
        synthyboy_mpc::PlayLog::line ("effSetProgram %d (protected %d, window %d)", prog, inst->protectedProgram.load (std::memory_order_relaxed), inst->restoreSinceMs.load (std::memory_order_relaxed) >= 0 ? 1 : 0);
        synthyboy_mpc::startupTimes().noteProgramCall (synthyboy_mpc::StartupTimes::kPcSetProgram, prog);
        int numProgs = inst->numPrograms();
        // Out of range: do nothing
        if (prog < 0 || prog >= numProgs) return 1;

        // A protected reselect updates the current program without changing its sound.
        // Decide under the state lock so a concurrent restore cannot replace the state between those operations.
        {
            std::lock_guard<std::mutex> contentGuard (inst->contentMutex);
            if (inst->protectedProgram.exchange (-1, std::memory_order_relaxed) == prog)
            {
                inst->currentProgram.store (prog, std::memory_order_relaxed);
                inst->setNoProgram (false, std::string());
                return 1;
            }
        }

        inst->restoreClose();   // a program that is really loaded ends the restore window (the protected re-selection of the saved program does not: the host may write the parameters back after it)
#if MPCKIT_DEV_LOG
        const long long t0 = synthyboy_mpc::StartupTimes::nowNs();
        long long tReadNs = t0, tLoadNs = t0, tApplyNs = t0;
#endif
        if (prog == 0)
        {
            // Program 0: Init (default values, empty content)
            const PluginInstance::QBindingRestore qBindingRestore (*inst, true);
            applyProgramState (inst, synthyboy::ParamValues::defaults (), synthyboy::StateContent {}, prog, synthyboy_mpc::kOutputLimiterDefaultOn, 0.0f);   // the default sound: no limiter, no trim
#if MPCKIT_DEV_LOG
            tReadNs = tLoadNs = tApplyNs = synthyboy_mpc::StartupTimes::nowNs();
#endif
        }
        else
        {
            // Program >= 1: load preset file
            const auto& entry = inst->programs[static_cast<size_t> (prog - 1)];
            std::string data;
            if (! synthyboy_mpc::safefile::readWholeBounded (entry.path.c_str(), data, kMaxPresetFileBytes))
                return 1; // file cannot be read, is not a regular file or is larger than a preset can be (4 MB; a preset is a few KB)
#if MPCKIT_DEV_LOG
            tReadNs = synthyboy_mpc::StartupTimes::nowNs();
#endif

            synthyboy::PresetMeta meta;
            synthyboy::StateContent content;
            synthyboy::ParamValues values = synthyboy::ParamValues::defaults();
            synthyboy::LoadResult result = synthyboy::loadPreset (data.data(), data.size(), meta, values, content);
            if (result.status != synthyboy::LoadStatus::ok && result.status != synthyboy::LoadStatus::newer_version)
                return 1; // load failed
#if MPCKIT_DEV_LOG
            tLoadNs = synthyboy_mpc::StartupTimes::nowNs();
#endif

            // the preset says whether its sound needs the output limiter (the member "outputLimiter"; without it the default: off). The project's chunk then carries it.
            bool limiterOn = synthyboy_mpc::kOutputLimiterDefaultOn;
            synthyboy_mpc::outputLimiterFromPreset (data.data(), data.size(), limiterOn);
            float trimDb = 0.0f;
            synthyboy_mpc::tierTrimDbFromPreset (data.data(), data.size(), trimDb);

            const PluginInstance::QBindingRestore qBindingRestore (*inst, true);
            applyProgramState (inst, values, std::move(content), prog, limiterOn, trimDb);   // the content is built on a job's thread when it is not ready: everything the host sees is applied here, the audible part follows
#if MPCKIT_DEV_LOG
            tApplyNs = synthyboy_mpc::StartupTimes::nowNs();
#endif
        }

        inst->requestPlayPresentation();
        // No audioMasterUpdateDisplay, deferred or not: the host re-reads every parameter and the program name by itself after effSetProgram (m-121, m-122), and a second read of ours
        // only delays the new name. What the load raises for the display thread is discarded there (program epoch, requestProxyNames).
#if MPCKIT_DEV_LOG
        const long long tEndNs = synthyboy_mpc::StartupTimes::nowNs();
#endif
        inst->programReturnMs.store (PluginInstance::steadyMs(), std::memory_order_relaxed);
        MPCKIT_LOG ("perf", info, "effSetProgram prog=%d total=%.2fms read=%.2fms parse=%.2fms apply=%.2fms",
                    prog,
                    static_cast<double> (tEndNs - t0) / 1.0e6,
                    static_cast<double> (tReadNs - t0) / 1.0e6,
                    static_cast<double> (tLoadNs - tReadNs) / 1.0e6,
                    static_cast<double> (tApplyNs - tLoadNs) / 1.0e6);
        return 1;
    }

    case effGetProgram:
    {
        if (!inst) return 0;
        synthyboy_mpc::startupTimes().noteProgramCall (synthyboy_mpc::StartupTimes::kPcGetProgram, 0);
        return inst->currentProgram.load (std::memory_order_relaxed);
    }

    case effSetProgramName:
    {
        // Not supported for our fixed program list
        return 0;
    }

    case effGetProgramName:
    {
        if (!inst) return 0;
        char* name = static_cast<char*>(ptr);
        if (!name) return 0;
        synthyboy_mpc::startupTimes().noteProgramCall (synthyboy_mpc::StartupTimes::kPcGetProgramName, 0);
        std::string progName = currentProgramName (inst);
        synthyboy_mpc::putBounded (name, kVstMaxProgNameLen + 1, synthyboy_mpc::truncateUtf8 (progName, synthyboy_mpc::kProgramNameMax).c_str());
        return 1;
    }

    case effGetProgramNameIndexed:
    {
        char* name = static_cast<char*>(ptr);
        if (inst)
            synthyboy_mpc::startupTimes().noteProgramCall (synthyboy_mpc::StartupTimes::kPcGetProgramNameIndexed, static_cast<int> (value));
        if (!inst || !name || index < 0) return 0;
        // value = the VST2 category (-1: no category); the list is flat, the category is ignored. The buffer is char[kVstMaxProgNameLen + 1]: the name is cut to what fits.
        if (index >= inst->numPrograms()) return 0;
        const std::string listName = index == 0 ? std::string ("Init") : inst->programs[static_cast<size_t> (index - 1)].name;
        synthyboy_mpc::putBounded (name, kVstMaxProgNameLen + 1, synthyboy_mpc::truncateUtf8 (listName, synthyboy_mpc::kProgramNameMax).c_str());
        return 1;
    }

    case effGetNumProgramCategories_Deprecated:
    {
        // VST2 program categories: the list is flat, no categories.
        if (!inst) return 0;
        synthyboy_mpc::startupTimes().noteProgramCall (synthyboy_mpc::StartupTimes::kPcNumCategories, static_cast<int> (value));
        return 0;
    }

    case effGetParamName:
    case effGetParamLabel:
    case effGetParamDisplay:
    {
        if (!inst) return 0;
        char* buf = static_cast<char*>(ptr);
        if (!buf || index < 0) return 0;
        constexpr size_t kCap = synthyboy_mpc::kParamStrBytes;   // the bytes this plugin writes into the host's buffer, NUL included (host_strings.h): nothing else of the buffer is touched

        if (PluginInstance::isNativeUiParam (index))
        {
            // Inactive native controls have no label or display value. The host
            // may supply an uninitialised buffer while enumerating a saved track.
            buf[0] = '\0';
            const int offset = index - PluginInstance::nativeUiBase();
            if (nativeui::isNativeTextOffset (offset))
            {
                const int line = nativeui::nativeTextLine (offset);
                if (opcode == effGetParamName)
                    std::snprintf (buf, kCap, "Mod Text %d", line + 1);
                else if (opcode == effGetParamDisplay)
                    inst->nativeText.copy (line, buf, kCap);
                return 1;
            }
            if (nativeui::isMacroTextOffset (offset) || offset == nativeui::kMacroSubpage)
            {
                const int line = offset - nativeui::kMacroText;
                if (opcode == effGetParamName)
                    std::snprintf (buf, kCap, offset == nativeui::kMacroSubpage ? "Macro Subpage" : "Macro Text %d", line + 1);
                else if (opcode == effGetParamDisplay && offset != nativeui::kMacroSubpage)
                    inst->nativeMacroText.copy (line, buf, kCap);
                return 1;
            }
            if (nativeui::isTextGateOffset (offset))
            {
                if (opcode == effGetParamName)
                    std::snprintf (buf, kCap, "Text Present %d", offset - nativeui::kTextGate + 1);
                else if (opcode == effGetParamDisplay)
                    buf[0] = '\0';
                return 1;
            }
            if (nativeui::isTextEditOffset (offset))
            {
                static constexpr const char* const names[] { "TextEdit Context", "TextEdit Key", "TextEdit Text" };
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, names[offset - nativeui::kTextEdit]);
                else if (opcode == effGetParamDisplay)
                {
                    buf[0] = '\0';
                    if (offset == nativeui::kTextEditContext)
                        inst->nativeTextEntryLines.copy (0, buf, kCap);
                    else if (offset == nativeui::kTextEditText)
                    {
                        char line[nativeui::nativetext::kLineLen];
                        inst->nativeTextEntryLines.copy (1, line, sizeof line);
                        // the end of a text that does not fit the host's buffer (the caret is part of the line)
                        const std::string full (line);
                        const size_t room = kCap - 1;
                        if (full.size() <= room)
                            synthyboy_mpc::putBounded (buf, kCap, full.c_str());
                        else
                            synthyboy_mpc::putBounded (buf, kCap, ("..." + full.substr (full.size() - (room - 3))).c_str());
                    }
                }
                return 1;
            }
            if (offset == nativeui::kPlayList)
            {
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, "Play List");
                return 1;   // the display stays empty
            }
            if (offset == nativeui::kListClose || offset == nativeui::kListTitle)
            {
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, offset == nativeui::kListClose ? "List Close" : "List Title");
                else if (opcode == effGetParamDisplay)
                {
                    buf[0] = '\0';
                    if (offset == nativeui::kListTitle)
                        inst->nativeListTitle.copy (0, buf, kCap);   // the title of the open list (listUpdateTitle)
                }
                return 1;
            }
            if (offset == nativeui::kChoiceListOpen || nativeui::isChoiceListOffset (offset))
            {
                if (opcode == effGetParamName)
                {
                    if (offset == nativeui::kChoiceListOpen)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::listcontainer::ListContainer::current().gateName());   // the panel: its gate; the popup: the title bar of the host popup
                    else
                        std::snprintf (buf, kCap, "Choice List %d", nativeui::choiceListSlotOfOffset (offset));
                }
                return 1;   // the display stays empty
            }
            if (const int field = nativeui::listFlagBit (offset); field >= 0)
            {
                namespace ls = nativeui::liststate;
                namespace nb = nativeui::modboard;
                if (opcode == effGetParamName)
                {
                    if (field < ls::kDeeperLevel)
                        std::snprintf (buf, kCap, "List Row Arrow %d", field + 1);
                    else if (field == ls::kDeeperLevel)
                        synthyboy_mpc::putBounded (buf, kCap, "List Deeper Level");
                    else if (field == ls::kHasPrev || field == ls::kHasNext)
                        synthyboy_mpc::putBounded (buf, kCap, field == ls::kHasPrev ? "List Has Previous" : "List Has Next");
                    else if (field < ls::kMoreBits)
                        std::snprintf (buf, kCap, "List Row Current %d", field - ls::kHandles + 1);
                    else if (field < ls::kMoreBits + nb::kMidRows)
                        std::snprintf (buf, kCap, "List Row Current %d", nb::kBaseRows + field - ls::kMoreBits + 1);
                    else if (field < ls::kLateBits)
                        std::snprintf (buf, kCap, "List Row Arrow %d", nb::kBaseRows + field - ls::kMoreBits - nb::kMidRows + 1);
                    else
                        std::snprintf (buf, kCap, (field - ls::kLateBits) % 2 == 0 ? "List Row Current %d" : "List Row Arrow %d", nb::kNineRows + (field - ls::kLateBits) / 2 + 1);
                }
                else if (opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, inst->nativeUiValue (offset) > 0.0f ? "On" : "Off");
                else
                    buf[0] = '\0';
                return 1;
            }
            if (nativeui::isNoteMaskOffset (offset))
            {
                const int field = offset - nativeui::kNoteMask;
                static constexpr const char* const notes[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                if (opcode == effGetParamName)
                    std::snprintf (buf, kCap, field < 12 ? "Snap Note %s" : "Snap Notes", field < 12 ? notes[field] : "");
                else if (opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, inst->nativeUiValue (offset) > 0.0f ? "On" : "Off");
                return 1;
            }
            if (nativeui::isFxBandsOffset (offset))
            {
                namespace b = nativeui::fxbands;
                const int handle = offset - nativeui::kFxBandLanes;
                const int lane = handle / b::kLaneHandles + 1, field = handle % b::kLaneHandles;
                if (opcode == effGetParamName)
                {
                    constexpr const char* fixed[] { "State", "Range", "Info", "Count", "Open", "Add", "Add Available" };
                    if (field < b::Select)
                        std::snprintf (buf, kCap, "FX Band %d %s", lane, fixed[field]);
                    else if (field < b::Power)
                        std::snprintf (buf, kCap, "FX Band %d Select %d", lane, field - b::Select + 1);
                    else
                        std::snprintf (buf, kCap, "FX Band %d Power %d", lane, field - b::Power + 1);
                }
                else if (opcode == effGetParamDisplay)
                    inst->nativeFxBands.text (handle, buf, kCap);
                return 1;
            }
            if (offset == nativeui::kLfoTargetsAction)
            {
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, "LFO Targets");
                return 1;
            }
            if (nativeui::isLfoPickOffset (offset))
            {
                namespace n = nativeui::lfopick;
                const int handle = offset - nativeui::kLfoPick;
                const int field = n::handleField (handle);
                if (opcode == effGetParamName)
                {
                    if (handle == n::kViewHandle)
                        synthyboy_mpc::putBounded (buf, kCap, "LFO Choice View");
                    else if (field >= 0)
                        synthyboy_mpc::putBounded (buf, kCap, n::kNames[field]);
                    else
                        synthyboy_mpc::putBounded (buf, kCap, "LFO Reserved");
                }
                else if (opcode == effGetParamDisplay && field == n::Source)
                {
                    const auto point = inst->nativeLfoDetail.display().point;
                    if (point == nativeui::lfodetail::MixedSources)
                        synthyboy_mpc::putBounded (buf, kCap, "MIXED");
                    else
                    {
                        namespace ub = synthyboy_mpc::overlay::uibind;
                        const int source = static_cast<int> (n::rangeOf (ub::lfoPickLast (field)).decode (inst->nativeLfoPick.value (field)));
                        const auto snapshot = std::atomic_load (&inst->overlayContent);
                        synthyboy_mpc::overlay::MacroNames macros;
                        macros.load (snapshot ? snapshot->state.get() : nullptr);
                        const synthyboy_mpc::overlay::NamesScope scope (macros);
                        synthyboy_mpc::putBounded (buf, kCap, source > 0 ? ub::sourceName (source) : "NONE");
                    }
                }
                return 1;
            }
            if (offset == nativeui::kFxEditorPower)
            {
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, "FX Editor Power");
                else if (opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, inst->nativeUiValue (offset) > 0.0f ? "On" : "Off");
                return 1;
            }
            if (offset == nativeui::kContentUndoRev)
            {
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, "Curve Edit");
                else if (opcode == effGetParamDisplay)
                    std::snprintf (buf, kCap, "Step %d", inst->contentUndo.rev());
                return 1;
            }
            if (nativeui::isFilterChainMenu (offset))
            {
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, "Filter chain");
                else if (opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, nativeui::kFilterChainNames[static_cast<size_t> (inst->filterRoutingChoice())]);
                return 1;
            }
            if (nativeui::isModDetailControlOffset (offset))
            {
                const int field = offset - nativeui::kModDetailControl;
                if (opcode == effGetParamName)
                {
                    synthyboy_mpc::putBounded (buf, kCap, field >= 0 && field < nativeui::moddetail::kHandles
                                               ? nativeui::moddetail::kNavigationNames[field] : "");
                    return 1;
                }
                if (opcode == effGetParamDisplay)
                {
                    if (field == nativeui::moddetail::Delete)
                    {
                        const bool armed = inst->nativeModDetailNavigation.layout()
                            && inst->nativeModDetailNavigation.at (nativeui::moddetail::Confirm).cell().source > 0;
                        synthyboy_mpc::putBounded (buf, kCap, armed ? "CONFIRM?" : "DELETE");
                        return 1;
                    }
                    if (field == nativeui::moddetail::Confirm)
                    {
                        const bool armed = inst->nativeModDetailNavigation.layout()
                            && inst->nativeModDetailNavigation.at (nativeui::moddetail::Confirm).cell().source > 0;
                        synthyboy_mpc::putBounded (buf, kCap, armed ? "CONFIRM?" : "");
                        return 1;
                    }
                    buf[0] = '\0';
                    return 1;
                }
                if (opcode == effGetParamLabel)
                {
                    buf[0] = '\0';
                    return 1;
                }
                return 1;
            }
            if (nativeui::isMixerStereoOffset (offset))
            {
                constexpr const char* fields[] { "Peak L", "Peak R", "Hold L", "Hold R", "Clip L", "Clip R" };
                const int at = offset - nativeui::kMixerStereoBase;
                if (opcode == effGetParamName)
                    std::snprintf (buf, kCap, "Mixer %s %d", fields[at / nativeui::kMixerStrips], at % nativeui::kMixerStrips + 1);
                else if (opcode == effGetParamDisplay)
                    std::snprintf (buf, kCap, "%.3f", inst->nativeUiValue (offset));
                else buf[0] = '\0';
                return 1;
            }
            if (nativeui::isModBoardControlOffset (offset))
            {
                const int field = nativeui::modBoardField (offset);
                if (opcode == effGetParamName)
                {
                    synthyboy_mpc::putBounded (buf, kCap, nativeui::modboard::fieldName (field));
                    return 1;
                }
                if (opcode == effGetParamDisplay && inst->nativeModBoard.layout() == 2)
                {
                    namespace nb = nativeui::modboard;
                    buf[0] = '\0';
                    if (field == nb::ListTitle || (field >= nb::ListRow && field < nb::ListBack))
                        inst->nativeListText.copy (field == nb::ListTitle ? -1 : field - nb::ListRow, buf, kCap);
                    return 1;
                }
                buf[0] = '\0';
                return 1;
            }
            if (nativeui::isMixerControlOffset (offset))
            {
                const int idx = offset - nativeui::kMixerControl;
                const char* const stripNames[] = { "Osc A", "Osc B", "Osc C", "Osc D", "Noise", "Filter 1", "Filter 2", "Bus 1", "Bus 2", "Master" };
                if (idx < nativeui::mixer::kMute)
                {
                    const int strip = idx - nativeui::mixer::kSolo;
                    if (opcode == effGetParamName)
                        std::snprintf (buf, kCap, "Mixer Solo %s", strip >= 0 && strip < 10 ? stripNames[strip] : "");
                    else
                        std::snprintf (buf, kCap, "%s", inst->mixerBit (strip, true) ? "ON" : "OFF");
                }
                else
                {
                    const int strip = idx - nativeui::mixer::kMute;
                    if (opcode == effGetParamName)
                        std::snprintf (buf, kCap, "Mixer Mute %s", strip >= 0 && strip < 10 ? stripNames[strip] : "");
                    else
                        std::snprintf (buf, kCap, "%s", inst->mixerBit (strip, false) ? "ON" : "OFF");
                }
                return 1;
            }
            if (nativeui::isMixerSoloVisualOffset (offset) || nativeui::isMixerMuteVisualOffset (offset))
            {
                const char* const stripNames[] = { "Osc A", "Osc B", "Osc C", "Osc D", "Noise", "Filter 1", "Filter 2", "Bus 1", "Bus 2", "Master" };
                const char* const stateNames[] = { "OFF", "ON", "DIM", "DISABLED", "PRESSED" };
                const bool isSolo = nativeui::isMixerSoloVisualOffset (offset);
                const int strip = offset - (isSolo ? nativeui::kMixerSoloVisual : nativeui::kMixerMuteVisual);
                const int v = isSolo ? inst->nativeMixerSoloVisual[strip].load (std::memory_order_acquire)
                                     : inst->nativeMixerMuteVisual[strip].load (std::memory_order_acquire);
                if (opcode == effGetParamName)
                    std::snprintf (buf, kCap, "%s %s",
                                   isSolo ? (strip == 9 ? "Mixer FX Visual" : "Mixer Solo Visual") : "Mixer Mute Visual",
                                   strip >= 0 && strip < nativeui::kMixerStrips ? stripNames[strip] : "");
                else
                    synthyboy_mpc::putBounded (buf, kCap, stateNames[std::clamp (v, 0, nativeui::mixer::kLastVisualState)]);
                return 1;
            }
            if (nativeui::isMacroTargetOffset (offset))
            {
                if (opcode == effGetParamName)
                    std::snprintf (buf, kCap, "Macro %d Targets", offset - nativeui::kMacroTarget + 1);
                else
                    buf[0] = '\0';
                return 1;
            }
            if (offset == nativeui::kModSourceAddPosition)
            {
                synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? "Add Source Position" : "");
                return 1;
            }
            if (nativeui::isModTargetsOffset (offset))
            {
                namespace n = nativeui::targets;
                const int field = offset - nativeui::kModTargets;
                const auto cell = inst->nativeModTargets.at (field).cell();
                const int part = field >= n::FirstRow && field < n::kFields ? (field - n::FirstRow) % n::RowFields : -1;
                buf[0] = '\0';
                if (opcode == effGetParamName)
                {
                    const char* name = "Target Row Visibility";
                    if (part == n::Amount && cell.target >= 0 && inst->nativeModTargets.mode() == n::Targets)
                    {
                        const int param = synthyboy::modDestinationParamIndex (static_cast<size_t> (cell.source));
                        name = param >= 0 ? synthyboy::paramTable()[param].name : "";
                    }
                    else if (part == n::Amount && cell.target >= 0)   // a modulations page: the row is named after the source (it was drawn by the overlay)
                        name = synthyboy_mpc::overlay::uibind::sourceName (cell.source);
                    else if (part >= 0)
                    {
                        constexpr const char* fields[] {"Amount", "Polarity", "Active", "Remove"};
                        name = fields[part];
                    }
                    else if (field <= n::Page)
                    {
                        constexpr const char* header[] {"Back", "ADD TARGET", "Target Page"};
                        name = field == n::Add && inst->nativeModTargets.mode() == n::Modulations ? "ADD SOURCE" : header[field];
                    }
                    else if (field == n::kView)
                        name = "Target Editor View";
                    else if (field == n::kPageGate)
                        name = "Target Page Arrows";
                    else if (field == n::kPrevPage)
                        name = "Previous Target Page";
                    synthyboy_mpc::putBounded (buf, kCap, name);
                }
                else if (opcode == effGetParamDisplay && cell.target >= 0)
                {
                    if (field == n::Page)
                        std::snprintf (buf, kCap, "%d / %d", cell.source + 1, cell.target);
                    else if (part == n::Amount)
                        synthyboy_mpc::overlay::uibind::formatModAmount (inst->paramMirror[cell.target].load (std::memory_order_relaxed), buf, kCap);
                    else if (part == n::Polarity || part == n::Active)
                    {
                        const bool on = inst->nativeModTargetValue (field, cell) > 0.5f;
                        synthyboy_mpc::putBounded (buf, kCap, part == n::Polarity ? (on ? "BI" : "UNI") : (on ? "ON" : "OFF"));
                    }
                }
                else if (opcode == effGetParamLabel && part == n::Amount)
                    synthyboy_mpc::putBounded (buf, kCap, "%");
                return 1;
            }
            if (nativeui::isOscDetailPresentationOffset (offset))
            {
                namespace n = nativeui::oscdetail;
                const char* title = offset == nativeui::kOscRootLoadView ? "OSC Root Load Visible"
                    : offset == nativeui::kOscSetupPitchPanel ? "OSC Setup Pitch Panel"
                    : offset == nativeui::kOscDetailModeCaption ? "OSC Detail Mode Caption"
                    : inst->nativeOscDetail.name (n::kRootLoad);
                synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? (title ? title : "OSC Root Load") : "");
                return 1;
            }
            if (offset == nativeui::kFilterDualAvailable || nativeui::isPzToolbarOffset (offset))
            {
                const int slot = nativeui::pzActionSlot (offset);
                constexpr const char* actions[] { "Back", "Reset", "Delete Point", "Apply" };
                char name[32] {};
                if (slot >= 0)
                    std::snprintf (name, sizeof name, "F%d PZ Curve %s", slot % 2 + 1, actions[slot / 2]);
                else
                    synthyboy_mpc::putBounded (name, sizeof name, offset == nativeui::kPzSource ? "PZ Curve Source"
                        : offset == nativeui::kPzAvailability ? "PZ Curve Tools" : "Filter Dual Available");
                synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? name : "");
                return 1;
            }
            if (offset == nativeui::kMasterScaleInput)
            {
                synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? "Scale Root Input"
                    : opcode == effGetParamDisplay ? (inst->scaleInput.load() >= PluginInstance::ScaleInputArmed ? "Select root" : "Play") : "");
                return 1;
            }
            if (nativeui::isOscDetailOffset (offset))
            {
                namespace n = nativeui::oscdetail;
                const int handle = nativeui::oscDetailHandle (offset);
                const auto cell = inst->oscDetailCell (handle);
                const bool parameterValue = cell.target >= 0 && cell.kind != n::Action
                    && ((handle >= n::kValue && handle < n::kKind) || handle >= n::kMenusBase);
                buf[0] = '\0';
                if (opcode == effGetParamName)
                {
                    const char* name = "OSC Detail View";
                    if (handle == n::kValue + n::kSetupHardwareSlot)
                        name = "From Akai Hardware";
                    else if (handle == n::kKind + n::kSetupHardwareSlot)
                        name = "OSC Snap Hardware Gate";
                    else if (handle >= n::kMenusBase)
                        name = parameterValue ? synthyboy::paramTable()[cell.target].name : "OSC Detail Menu";
                    else if (handle != n::kView)
                        name = inst->nativeOscDetail.name (PluginInstance::oscDetailField (handle));
                    synthyboy_mpc::putBounded (buf, kCap, name != nullptr ? name : "");
                }
                else if (parameterValue)
                {
                    const auto& info = synthyboy::paramTable()[cell.target];
                    const float plain = inst->paramMirror[cell.target].load (std::memory_order_relaxed);
                    if (opcode == effGetParamLabel && cell.kind != n::Snap && cell.kind != n::Semitone && cell.kind != n::SnapRoot && cell.kind != n::SnapScale)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (info.unit));
                    else if (opcode == effGetParamDisplay)
                    {
                        if (cell.kind == n::Semitone)
                            std::snprintf (buf, kCap, "%+d", synthyboy_mpc::overlay::OscUi::semOf (static_cast<int> (std::lround (plain))));
                        else if (cell.kind == n::Phase)
                            std::snprintf (buf, kCap, "%.0f\xc2\xb0", static_cast<double> (plain) * 3.6);
                        else if (cell.kind == n::Snap || cell.kind == n::SnapHardware)
                            synthyboy_mpc::putBounded (buf, kCap, inst->oscDetailValue (handle, cell) > 0.5f ? "On" : "Off");
                        else if (cell.kind == n::SnapRoot)
                            synthyboy_mpc::putBounded (buf, kCap, n::snap::kRootNames[std::clamp (cell.source, 0, 11)]);
                        else if (cell.kind == n::SnapScale)
                            synthyboy_mpc::putBounded (buf, kCap, n::snap::kScaleNames[std::clamp (cell.source, 0, n::snap::kScales - 1)]);
                        else if (info.numChoices > 0 && info.choices != nullptr)
                        {
                            const int plainChoice = std::clamp (static_cast<int> (std::lround (plain - info.min)), 0, info.numChoices - 1);
                            const int choice = cell.kind == n::RadioPitchMode ? n::pitchRadioIndex (plainChoice) : plainChoice;
                            synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::ui::shownChoice (info.key, choice, info.choices[choice]));
                        }
                        else
                            synthyboy_mpc::overlay::uibind::formatValue (info, plain, buf, kCap);
                    }
                }
                return 1;
            }
            if (offset == nativeui::kOscSettingsView || nativeui::isOscWarpEnabledOffset (offset))
            {
                const char* name = offset == nativeui::kOscSettingsView ? "Osc Settings View"
                    : offset == nativeui::kOscWarp1Enabled ? "Osc Warp 1 Enabled" : "Osc Warp 2 Enabled";
                synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? name : "");
                return 1;
            }
            if (offset >= nativeui::kOscAbcTitle && offset < nativeui::kFxHeader)
            {
                if (offset == nativeui::kOscAbcTitle && opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, "Osc ABC Title");
                else if (offset == nativeui::kOscAbcTitle && opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, inst->nativeOsc.snapshot().abcTitle());
                else
                    buf[0] = '\0';
                return 1;
            }
            if (const int field = PluginInstance::nativeOscSettingField (offset); field >= 0)
            {
                namespace n = nativeui::osc;
                const auto cell = inst->nativeOscSettings.at (field).cell();
                buf[0] = '\0';
                if (opcode == effGetParamName)
                {
                    if (field == n::kSettings + n::AbcUnisonCount)
                        synthyboy_mpc::putBounded (buf, kCap, "VOICES");
                    else if (cell.target >= 0 && cell.kind != n::SettingsAction)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy::paramTable()[cell.target].name);
                    else if (field == n::kSettings + 1)
                        synthyboy_mpc::putBounded (buf, kCap, "SOURCE");
                    else if (field < n::kSettings)
                        std::snprintf (buf, kCap, "Osc Setting %d", field + 1);
                    else
                        std::snprintf (buf, kCap, "Osc ABC Setting %d", 1 + (field - n::kSettings));
                }
                else if (cell.target >= 0 && cell.kind != n::SettingsAction)
                {
                    const auto& info = synthyboy::paramTable()[cell.target];
                    if (cell.kind == n::SettingsSource && opcode == effGetParamDisplay)
                    {
                        const auto label = std::atomic_load (&inst->nativeOscSourceLabel);
                        synthyboy_mpc::putBounded (buf, kCap, label ? label->c_str() : "");
                    }
                    else if (opcode == effGetParamLabel)
                    {
                        if (cell.kind == n::SettingsPhase)
                            synthyboy_mpc::putBounded (buf, kCap, "\xc2\xb0");
                        else if (cell.kind != n::SettingsSource && cell.kind != n::SettingsOctave
                                 && field != n::kSettings + n::AbcUnisonCount)
                            synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (info.unit));
                    }
                    else
                    {
                        const float plain = inst->paramMirror[cell.target].load (std::memory_order_relaxed);
                        if (cell.kind == n::SettingsPhase)
                            std::snprintf (buf, kCap, "%.0f\xc2\xb0", static_cast<double> (plain) * 3.6);
                        else if (cell.kind == n::SettingsOctave)
                            std::snprintf (buf, kCap, "%+d", static_cast<int> (std::lround (inst->nativeOscSettingValue (cell) * 8)) - 4);
                        else if (field == n::kSettings + n::AbcUnisonCount)
                            std::snprintf (buf, kCap, "%d", static_cast<int> (std::lround (plain)));
                        else
                            synthyboy_mpc::overlay::uibind::formatValue (info, plain, buf, kCap);
                    }
                }
                return 1;
            }
            if (offset >= nativeui::kPlayOsc && offset < nativeui::kPlayLfoStandardSync)
            {
                namespace n = nativeui::playoscui;
                namespace osc = nativeui::osc;
                const int handle = offset - nativeui::kPlayOsc;
                if (handle == 0)
                {
                    if (opcode == effGetParamName)
                        synthyboy_mpc::putBounded (buf, kCap, "Compact OSC View");
                    return 1;
                }
                const int source = (handle - 1) / n::kFields + 1;
                const int field = (handle - 1) % n::kFields;
                const bool noise = source == n::kSources;
                constexpr const char* names[] { "Power", "Destination", "", "", "Pan", "Level" };
                if (opcode == effGetParamName)
                {
                    const char* name = field == n::First ? (noise ? "Sound" : "Type")
                                     : field == n::Second ? (noise ? "Filter" : "Source")
                                     : names[field];
                    std::snprintf (buf, kCap, "Play %s %s", osc::kSourceNames[source - 1], name);
                }
                else if (source == n::Bank::source (inst->nativePlayOsc.view()))
                {
                    const auto cell = inst->nativePlayOsc.at (field).cell();
                    if (cell.target >= 0 && ! osc::settingsAction (cell.kind))
                    {
                        const auto& info = synthyboy::paramTable()[cell.target];
                        if (opcode == effGetParamDisplay)
                            synthyboy_mpc::overlay::uibind::formatValue (info, inst->paramMirror[cell.target].load (std::memory_order_relaxed), buf, kCap);
                        else
                            synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (info.unit));
                    }
                    else if (opcode == effGetParamDisplay && field == n::Second && ! noise)
                    {
                        const auto name = std::atomic_load (&inst->nativePlayOscSourceName);
                        synthyboy_mpc::putBounded (buf, kCap, name != nullptr ? name->c_str() : "");
                    }
                }
                return 1;
            }
            if (offset >= nativeui::kPlayEnvLfo)
            {
                namespace n = nativeui::playenvlfo;
                const int field = PluginInstance::nativePlayEnvLfoField (offset);
                if (field == PluginInstance::kUnmappedPlayEnvLfoField)
                {
                    buf[0] = '\0';
                    return 0;
                }
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, field < 0 ? "Play Env LFO View" : n::kNames[field]);
                else if (field == n::Choose && opcode == effGetParamDisplay)
                {
                    const int source = inst->nativePlayEnvLfo.source();
                    if (source > 0)
                        std::snprintf (buf, kCap, "%s %d", source > n::kStandardLfos ? "RND" : "LFO",
                                       source > n::kStandardLfos ? source - n::kStandardLfos : source);
                }
                else if ((field >= 0 && field < n::Choose) || field == n::StandardSync || field == n::Retrig)
                {
                    const int target = inst->nativePlayEnvLfo.at (field).cell().target;
                    if (target >= 0)
                    {
                        const auto& info = synthyboy::paramTable()[target];
                        const float plain = inst->paramMirror[target].load (std::memory_order_relaxed);
                        if (opcode == effGetParamLabel)
                            synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (info.unit));
                        else if (field == n::StandardSync)
                        {
                            constexpr const char* modes[] { "HZ", "BPM", "KEY" };
                            synthyboy_mpc::putBounded (buf, kCap, modes[static_cast<int> (synthyboy_mpc::ui::lfo::syncModeOf (static_cast<int> (std::lround (plain))))]);
                        }
                        else if (field == n::Shape && std::lround (plain) == synthyboy_mpc::ui::lfo::kShapeCustom)
                            synthyboy_mpc::putBounded (buf, kCap, "Drawn");
                        else
                            synthyboy::valueToText (info, plain, buf, kCap);
                    }
                }
                return 1;
            }
            if (offset >= nativeui::kLfoDetail)
            {
                namespace n = nativeui::lfodetail;
                const int handle = offset - nativeui::kLfoDetail;
                const int field = n::handleField (handle);
                if (opcode == effGetParamName)
                {
                    if (field >= n::Header)
                    {
                        char label[n::kLabelSize];
                        inst->nativeLfoDetail.label (field, label, sizeof label);
                        const bool back = field == n::Header && inst->nativeLfoDetail.display().headerBack;
                        constexpr char backPrefix[] = "<  ";
                        const size_t prefixLength = back ? sizeof backPrefix - 1 : 0;
                        if (back)
                            synthyboy_mpc::putBounded (buf, kCap, backPrefix);
                        synthyboy_mpc::putBounded (buf + prefixLength, kCap - prefixLength, label);
                    }
                    else if (field >= 0)
                        synthyboy_mpc::putBounded (buf, kCap, n::kPointNames[field]);
                    else
                    {
                        const char* title = handle == n::kViewHandle ? "LFO Shape Detail View"
                                          : handle == n::kPointState ? "LFO Point Mod State"
                                          : handle == n::kHeaderBack ? "LFO Menu Header Back" : "LFO Menu Visible Rows";
                        synthyboy_mpc::putBounded (buf, kCap, title);
                    }
                }
                else if (opcode == effGetParamDisplay && field == n::Amount)
                {
                    const auto display = inst->nativeLfoDetail.display();
                    if (display.point == n::Assigned)
                        std::snprintf (buf, kCap, "%+.0f%%", n::rangeOf (field).decode (inst->nativeLfoDetail.value (field)));
                    else
                        synthyboy_mpc::putBounded (buf, kCap, "-");
                }
                else if (opcode == effGetParamDisplay && field == n::Target)
                {
                    const auto target = static_cast<int> (n::rangeOf (field).decode (inst->nativeLfoDetail.value (field)));
                    synthyboy_mpc::putBounded (buf, kCap, n::kPointTargets[target]);
                }
                return 1;
            }
            if (offset >= nativeui::kFxChain)
            {
                namespace c = nativeui::fxchain;
                namespace fx = synthyboy_mpc::ui::fxl;
                constexpr const char* splitterNames[] { "L/H", "L/M/H", "M/S" };
                const int field = offset - nativeui::kFxChain;
                if (opcode == effGetParamName)
                {
                    if (field == c::View)
                        synthyboy_mpc::putBounded (buf, kCap, "FX Chain View");
                    else if (field == c::Count)
                        synthyboy_mpc::putBounded (buf, kCap, "FX Chain Visible Count");
                    else if (field < c::Power)
                        std::snprintf (buf, kCap, "FX Select %d", field - c::Select + 1);
                    else if (field < c::Icon)
                        std::snprintf (buf, kCap, "FX Chain Power %d", field - c::Power + 1);
                    else if (field < c::Selected)
                        std::snprintf (buf, kCap, "FX Chain Icon %d", field - c::Icon + 1);
                    else if (field < c::Menu)
                        std::snprintf (buf, kCap, "FX Chain Selected %d", field - c::Selected + 1);
                    else
                        synthyboy_mpc::putBounded (buf, kCap, field == c::Menu ? "FX Add Effect" : "FX Chain Reserved");
                }
                else if (opcode == effGetParamDisplay && field >= c::Select && field < c::Icon)
                {
                    const auto card = inst->nativeFxChain.card (field < c::Power ? field - c::Select : field - c::Power);
                    if (card.kind > 0)
                    {
                        const char* name = card.kind < fx::kKindSplitterLh ? synthyboy::fxTypeDescriptor (card.kind).shortName
                                                                         : splitterNames[card.kind - fx::kKindSplitterLh];
                        synthyboy_mpc::putBounded (buf, kCap, field < c::Power ? name : fx::rackName (card.rack));
                    }
                }
                return 1;
            }
            if (offset >= nativeui::kLfoEditor)
            {
                namespace n = nativeui::lfoeditor;
                const int handle = offset - nativeui::kLfoEditor;
                const auto state = inst->nativeLfoEditor.display();
                if (handle >= n::kValues && handle < n::kAvailability)
                {
                    const int field = handle - n::kValues;
                    const auto& info = n::kFields[field];
                    if (opcode == effGetParamName)
                        synthyboy_mpc::putBounded (buf, kCap, field == n::kCurve && state.scale ? "SCALE" : info.name);
                    else if (opcode == effGetParamDisplay)
                    {
                        const auto range = n::rangeOf (field, state.points, state.scale);
                        const double value = range.decode (inst->nativeLfoEditor.value (field));
                        if (info.type == n::kToggle)
                            synthyboy_mpc::putBounded (buf, kCap, value > 0.5 ? "On" : "Off");
                        else if (field == n::kMode)
                        {
                            const auto* mode = synthyboy::findParamByKey ("lfo1.sync_type");
                            if (mode != nullptr)
                                synthyboy_mpc::overlay::uibind::formatValue (*mode, static_cast<float> (value), buf, kCap);
                        }
                        else if (field == n::kPoint && state.selected == 0)
                            synthyboy_mpc::putBounded (buf, kCap, "-");
                        else if (field == n::kPoint && state.selected > 1)
                            std::snprintf (buf, kCap, "%d SEL", state.selected);
                        else if (range.units == 100)
                            std::snprintf (buf, kCap, "%.2f", value);
                        else if (field == n::kPhase)
                            std::snprintf (buf, kCap, "%.0f\xc2\xb0", value);
                        else if (info.type == n::kNumber)
                            std::snprintf (buf, kCap, field == n::kCurve || field == n::kBend ? "%+.0f" : "%.0f", value);
                    }
                }
                else if (opcode == effGetParamName)
                {
                    if (handle >= n::kAvailability && handle < n::kScale)
                        std::snprintf (buf, kCap, "%s Available", n::kFields[n::kOptional[handle - n::kAvailability]].name);
                    else
                        synthyboy_mpc::putBounded (buf, kCap, handle == n::kView ? "LFO Shape Editor View" : "LFO Point Scale View");
                }
                return 1;
            }
            if (offset >= nativeui::kFxHeader)
            {
                // ONE retargeted header (page-load pattern rule 2): the handle offset is the field.
                namespace h = nativeui::fxheader;
                constexpr const char* fieldNames[h::kFields] {
                    "FX Header Source", "FX Header Layout", "FX Power", "FX Rack", "FX Panel Tab", "FX Remove", "FX Move Left",
                    "FX Choice 1", "FX Move Right", "FX Can Move Left", "FX Can Move Right", "FX Choice 2", "FX Active Rack",
                    "FX In Band", "FX Exit Band", "FX Choice 3", "FX Tab Count", "FX Tab 1", "FX Tab 2", "FX Choice 4",
                    "FX Tab 3", "FX Title", "FX Notice", "FX Has Notice", "FX Band Path", "FX Has Selection",
                    "FX Choice Gate 1", "FX Choice Gate 2", "FX Choice Gate 3", "FX Choice Gate 4" };
                const int field = offset - nativeui::kFxHeader;
                buf[0] = '\0';
                if (field >= h::kFields)
                {
                    if (opcode == effGetParamName)
                        synthyboy_mpc::putBounded (buf, kCap, "FX Header Reserved");
                    return 1;
                }
                const auto state = inst->nativeFxHeader.state();
                if (opcode == effGetParamName)
                {
                    if (h::State::isTextField (field))
                    {
                        // the host text of the Label: the same text as name and as display string (the skin binds either)
                        char full[128];
                        inst->nativeFxHeader.label (field, full, sizeof full);
                        synthyboy_mpc::putBounded (buf, kCap, full);
                    }
                    else if (h::State::isChoiceField (field))
                    {
                        const int index = (field - h::Choice0) / 4;
                        char label[sizeof (nativeui::ChoiceSlot::label)];
                        inst->nativeFxChoices.label (index, label, sizeof label);
                        synthyboy_mpc::putBounded (buf, kCap, label[0] != '\0' ? label : fieldNames[field]);
                    }
                    else
                        synthyboy_mpc::putBounded (buf, kCap, fieldNames[field]);
                }
                else if (opcode == effGetParamDisplay)
                {
                    if (field == h::Rack)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::ui::fxl::rackName (state.rack));
                    else if (field == h::ActiveRack)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::ui::fxl::rackName (std::clamp (state.activeRack, 0, 2)));
                    else if (field == h::Power)
                        synthyboy_mpc::putBounded (buf, kCap, inst->nativeUiValue (offset) > 0.5f ? "On" : "Off");
                    else if (field == h::Page)
                    {
                        const auto panels = synthyboy_mpc::ui::fxl::panelsOf (state.kind);
                        synthyboy_mpc::putBounded (buf, kCap, panels.names[std::clamp (state.tabIndex(), 0, panels.count - 1)]);
                    }
                    else if (h::State::isTextField (field))
                        inst->nativeFxHeader.label (field, buf, kCap);
                    else if (h::State::isChoiceField (field))
                    {
                        const int index = (field - h::Choice0) / 4;
                        const auto cell = inst->nativeFxChoices.at (index).cell();
                        if (cell.target == nativeui::FxChoiceBank::kBandSentinel)
                        {
                            constexpr const char* bands[] { "LOW", "MID", "HIGH" };
                            synthyboy_mpc::putBounded (buf, kCap, bands[std::clamp (state.band, 0, 2)]);
                        }
                        else
                            inst->fxCellDisplay (cell, buf, kCap);
                    }
                }
                return 1;
            }
            if (offset >= nativeui::kOscRoutingBySource)
            {
                namespace n = nativeui::osc;
                const int field = offset - nativeui::kOscRoutingBySource;
                const auto state = inst->nativeOsc.snapshot();
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, n::kRoutingNames[field]);
                else if (opcode == effGetParamDisplay && state.displaysSource (field + 1))
                    synthyboy_mpc::putBounded (buf, kCap, n::kDestinationNames[state.destination()]);
                return 1;
            }
            if (offset >= nativeui::kMasterOutput)
            {
                namespace m = nativeui::master;
                constexpr const char* names[] { "Master Peak L", "Master Peak R", "Master Hold L", "Master Hold R",
                    "Master Voice Meter", "Master Voice Count", "Master Output Limiter", "Master Clip", "Master Clear Clip" };
                const int field = offset - nativeui::kMasterOutput;
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, names[field]);
                else if (opcode == effGetParamDisplay && field == m::VoiceCount)
                {
                    const int voices = static_cast<int> (std::lround (inst->nativeUiValue (offset) * m::kVoiceCountLimit));
                    std::snprintf (buf, kCap, "%d / %d VOICES", voices, inst->nativeMasterPolyphony.load (std::memory_order_relaxed));
                }
                else if (opcode == effGetParamDisplay && field == m::Limiter)
                    synthyboy_mpc::putBounded (buf, kCap, inst->outputStage.limiter() ? "On" : "Off");
                return 1;
            }
            if (offset >= nativeui::kOscPower)
            {
                const int field = offset - nativeui::kOscPower;
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, nativeui::osc::kPowerNames[field]);
                else if (opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, inst->nativeOsc.snapshot().powerValue (field + 1) > 0.0f ? "On" : "Off");
                return 1;
            }
            if (offset >= nativeui::kVoiceSequence)
            {
                namespace n = nativeui::voice;
                const int field = offset - nativeui::kVoiceSequence;
                const auto cell = inst->nativeVoice.displayCell (field);
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, n::kNames[field]);
                else if (cell.target >= 0 && opcode == effGetParamDisplay)
                {
                    if (field == n::kRow)
                        synthyboy_mpc::putBounded (buf, kCap, n::kRowNames[cell.target]);
                    else if (field == n::kStep)
                        std::snprintf (buf, kCap, "STEP %d", cell.target + 1);
                    else
                        synthyboy_mpc::ui::voicegrid::formatValue (cell.source / n::kSteps, inst->paramMirror[cell.target].load (std::memory_order_relaxed) * 0.01f, buf, kCap);
                }
                else if (cell.target >= 0 && field == n::kValue && opcode == effGetParamLabel)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (synthyboy::paramTable()[cell.target].unit));
                return 1;
            }
            if (offset >= nativeui::kModNavigation)
            {
                namespace n = nativeui::mod;
                const int field = offset - nativeui::kModNavigation;
                buf[0] = '\0';
                if (opcode == effGetParamName)
                {
                    if (field < n::kHeaderNavigation)
                        std::snprintf (buf, kCap, "Mod Navigation %s", n::kNavigationNames[field]);
                    else
                    {
                        const int rowField = field - n::kHeaderNavigation;
                        std::snprintf (buf, kCap, "Mod Row %d %s", rowField / n::kRowNavigation + 1, n::kRowNavigationNames[rowField % n::kRowNavigation]);
                    }
                }
                else if (opcode == effGetParamDisplay && field >= n::kHeaderNavigation)
                {
                    const int action = (field - n::kHeaderNavigation) % n::kRowNavigation;
                    const int choice = inst->nativeModDisplayChoice (field, inst->nativeModNavigation.at (field).cell());
                    if (action == n::OpenSource)
                    {
                        const auto snapshot = std::atomic_load (&inst->overlayContent);
                        synthyboy_mpc::overlay::MacroNames names;
                        names.load (snapshot ? snapshot->state.get() : nullptr);
                        const synthyboy_mpc::overlay::NamesScope scope (names);
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::overlay::ModUi::sourceName (choice));
                    }
                    else if (action == n::OpenDestination)
                    { if(!inst->externalDestinationLabel(inst->nativeModNavigation.at(field).cell().target,buf,kCap))
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::overlay::ModUi::destName (choice)); }
                }
                return 1;
            }
            if (offset == nativeui::kPlayLfoStandard)
            {
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, "Play LFO Standard");
                else if (opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, inst->playLfoIsStandard() ? "Standard" : "Random");
                return 1;
            }
            if (offset >= nativeui::kEnvView)
            {
                namespace n = nativeui::env;
                const int field = offset - nativeui::kEnvFields;
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, field >= 0 ? n::kNames[field] : "Env Editor View");
                else if (opcode == effGetParamDisplay && field == n::Targets && inst->nativeEnvEditor.at (field).cell().target >= 0)
                    std::snprintf (buf, kCap, "%d", inst->nativeEnvTargetCount.load (std::memory_order_relaxed));
                else if (opcode == effGetParamDisplay && field == n::TagCount)
                    std::snprintf (buf, kCap, "%d", std::min (inst->nativeEnvTagCount.load (std::memory_order_relaxed), 3));
                else if (field >= 0 && field < n::TagCount)
                {
                    const int target = inst->nativeEnvEditor.at (field).cell().target;
                    if (target >= 0)
                    {
                        const auto& pi = synthyboy::paramTable()[target];
                        if (opcode == effGetParamLabel)
                            synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (pi.unit));
                        else
                            synthyboy_mpc::overlay::uibind::formatValue (pi, inst->paramMirror[target].load (std::memory_order_relaxed), buf, kCap);
                    }
                }
                return 1;
            }
            if (offset >= nativeui::kModView)
            {
                namespace n = nativeui::mod;
                const int field = offset - nativeui::kModFields;
                buf[0] = '\0';
                if (opcode == effGetParamName)
                {
                    if (field >= n::kDetail)
                        std::snprintf (buf, kCap, "Mod Detail %s", n::kDetailNames[field - n::kDetail]);
                    else if (field >= 0)
                        std::snprintf (buf, kCap, "Mod Row %d %s", field / n::kRowFields + 1, n::kRowNames[field % n::kRowFields]);
                    else if (offset >= nativeui::kModRows)
                        std::snprintf (buf, kCap, "Mod Row %d Slot", offset - nativeui::kModRows + 1);
                    else
                        synthyboy_mpc::putBounded (buf, kCap, "Mod Matrix View");
                }
                else if (const int target = inst->nativeMod.at (field).cell().target; target >= 0)
                {
                    const auto& pi = synthyboy::paramTable()[target];
                    if (opcode == effGetParamLabel)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (pi.unit));
                    else if (field == n::kDetail + n::DetailAmount || (field >= 0 && field < n::kDetail && field % n::kRowFields == n::Amount))
                        synthyboy_mpc::overlay::uibind::formatModAmount (inst->paramMirror[target].load (std::memory_order_relaxed), buf, kCap);
                    else
                        synthyboy_mpc::overlay::uibind::formatValue (pi, inst->paramMirror[target].load (std::memory_order_relaxed), buf, kCap);
                }
                return 1;
            }
            if (offset == nativeui::kMasterView)
            {
                synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? "Master Editor View" : "");
                return 1;
            }
            if (offset >= nativeui::kOscBase)
            {
                namespace n = nativeui::osc;
                const int field = offset - nativeui::kOscBase;
                const auto state = inst->nativeOsc.snapshot();
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, n::kNames[field]);
                else if (opcode == effGetParamDisplay && state.source() > 0)
                {
                    if (field == n::kSource)
                        synthyboy_mpc::putBounded (buf, kCap, n::kSourceNames[state.source() - 1]);
                    else if (field == n::kRouting && state.visibility() == n::kRootOn)
                        synthyboy_mpc::putBounded (buf, kCap, n::kDestinationNames[state.destination()]);
                }
                return 1;
            }
            if (offset >= nativeui::kFilterBase)
            {
                const int slot = offset - nativeui::kFilterValueBase;
                const auto cell = inst->nativeFilter.at (slot).cell();
                const auto* source = cell.target >= 0 && (slot < nativeui::FilterPoint || slot == nativeui::FilterLegato)
                                   ? synthyboy::paramTable() + cell.source : nullptr;
                buf[0] = '\0';
                if (opcode == effGetParamName)
                {
                    if (offset == nativeui::kFilterBase)
                        synthyboy_mpc::putBounded (buf, kCap, "Filter Native View");
                    else if (offset >= nativeui::kFilterIndicatorBase)
                        std::snprintf (buf, kCap, "Filter Indicator %d", offset - nativeui::kFilterIndicatorBase + 1);
                    else
                        synthyboy_mpc::putBounded (buf, kCap, nativeui::kFilterNames[slot]);
                }
                else if (opcode == effGetParamLabel && source != nullptr)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (source->unit));
                else if (opcode == effGetParamDisplay && source != nullptr)
                {
                    const float plain = synthyboy::fromNormalised (*source, inst->nativeFilterValue (slot));
                    if (slot == nativeui::FilterStyle)
                    {
                        const auto modelCell = inst->nativeFilter.at (nativeui::FilterModel).cell();
                        const int model = modelCell.target >= 0 ? static_cast<int> (std::lround (
                            inst->paramMirror[modelCell.target].load (std::memory_order_relaxed))) : 0;
                        const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (model, synthyboy::filters::filterModelStyleNames (model));
                        const int n = synthyboy::filters::filterModelStyleCount (model);
                        if (n > 0 && names != nullptr)
                            synthyboy_mpc::putBounded (buf, kCap, names[std::clamp (static_cast<int> (std::lround (plain)), 0, n - 1)]);
                    }
                    else
                        synthyboy_mpc::overlay::uibind::formatValue (*source, plain, buf, kCap);
                }
                else if (opcode == effGetParamLabel && slot == nativeui::FilterY)
                    synthyboy_mpc::putBounded (buf, kCap, "%");
                else if (opcode == effGetParamDisplay && cell.target >= 0 && slot >= nativeui::FilterPoint && slot < nativeui::FilterLegato)
                {
                    const float plain = inst->nativeFilterCurve[nativeui::kFilterCurveFields + slot - nativeui::FilterPoint].load (std::memory_order_relaxed);
                    std::snprintf (buf, kCap, slot == nativeui::FilterCurve ? "%.2f" : (slot == nativeui::FilterY ? "%.0f%%" : "%.0f"), static_cast<double> (plain));
                }
                return 1;
            }
            if (offset >= nativeui::kLfoBase)
            {
                namespace n = nativeui::lfo;
                const int field = offset - nativeui::kLfoBase;
                const auto* info = PluginInstance::nativeLfoInfo (field);
                const float value = inst->nativeLfo.value (field);
                buf[0] = '\0';
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, n::kNames[field]);
                else if (opcode == effGetParamLabel && info != nullptr)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (info->unit));
                else if (opcode == effGetParamDisplay)
                {
                    if (info != nullptr)
                    {
                        const float plain = synthyboy::fromNormalised (*info, value);
                        if (info->choices != nullptr && info->numChoices > 0)
                        {
                            const int choice = std::clamp (static_cast<int> (std::lround (plain - info->min)), 0, info->numChoices - 1);
                            const char* name = field == n::kShape && choice == n::kShapeLast ? "Drawn" : info->choices[choice];
                            if (field == n::kDivision)
                                std::snprintf (buf, kCap, "%s%s", name, n::divisionVariantSuffix (inst->nativeLfo.value (n::kSync), choice));
                            else
                                synthyboy_mpc::putBounded (buf, kCap, name);
                        }
                        else
                            synthyboy::valueToText (*info, plain, buf, kCap);
                    }
                    else if (field == n::kLayout)
                        std::snprintf (buf, kCap, "%d", static_cast<int> (std::lround (value * n::kLayoutLast)));
                }
                return 1;
            }
            if (offset >= nativeui::kFxValueBase)
            {
                if (offset == nativeui::kFilterStyleMode)
                {
                    if (opcode == effGetParamName)
                        synthyboy_mpc::putBounded (buf, kCap, "Filter Style Mode");
                    else
                        buf[0] = '\0';
                    return 1;
                }
                const auto menu = inst->nativeFilterMenu (offset);
                const auto cell = menu.slot >= 0 ? menu.cell() : inst->nativeFxEndpoint (offset).cell();
                if (cell.target >= 0)
                {
                    const auto& source = synthyboy::paramTable()[cell.source];
                    if (opcode == effGetParamLabel)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (source.unit));
                    else if (opcode == effGetParamDisplay)
                        inst->fxCellDisplay (cell, buf, kCap);
                    else
                    {
                        namespace fxl = synthyboy_mpc::ui::fxl;
                        for (int kind = 1; kind < fxl::kNumKinds; ++kind)
                        {
                            const auto& layout = fxl::layoutOf (kind);
                            for (int row = 0; row < layout.numRows; ++row)
                                for (const auto& entry : layout.row[row].cell)
                                    for (const auto& option : entry.alt)
                                        if (option.key != nullptr && std::strcmp (option.key, source.key) == 0)
                                        {
                                            fxl::controlName (option, source, layout.name, buf, kCap);
                                            return 1;
                                        }
                        }
                        // a control that only a panel places (no Q row names it) has the label of its panel cell
                        if (const char* panelName = fxl::panelNameOf (source.key))
                            synthyboy_mpc::putBounded (buf, kCap, panelName);
                        else
                            synthyboy_mpc::shortName (source.name, buf, kCap, synthyboy_mpc::kParamNameChars);
                    }
                }
                else if (opcode == effGetParamName)
                {
                    if (offset < nativeui::kFxKindBase)
                        std::snprintf (buf, kCap, "FX Cell %d", offset - nativeui::kFxValueBase + 1);
                    else if (offset < nativeui::kFxLayout)
                        std::snprintf (buf, kCap, "FX Cell Kind %d", offset - nativeui::kFxKindBase + 1);
                    else if (offset == nativeui::kFxLayout)
                        synthyboy_mpc::putBounded (buf, kCap, "FX Cell Layout");
                    else
                        std::snprintf (buf, kCap, "FX Domain %d", offset - nativeui::kFxDomainBase);
                }
                else
                    buf[0] = '\0';
                return 1;
            }
        }
        if (PluginInstance::isReservedParam (index))
        {
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, "Reserved");
            else if (opcode == effGetParamLabel)
                buf[0] = '\0';
            else
                synthyboy_mpc::putBounded (buf, kCap, inst->reservedValue.load (std::memory_order_relaxed) >= 0.5f ? "On" : "Off");
            return 1;
        }
        if (PluginInstance::isOverlayParam (index))
        {
            const int frame = static_cast<int> (inst->overlayValue.load (std::memory_order_relaxed) * static_cast<float> (synthyboy_mpc::overlay::layout::kInstanceSteps) + 0.5f);
            const int slot = synthyboy_mpc::overlay::slotOfInstanceFrame (frame);
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, "Overlay Instance");
            else if (opcode == effGetParamLabel)
                buf[0] = '\0';
            else if (inst->overlayStuck.load (std::memory_order_relaxed))
                synthyboy_mpc::putBounded (buf, kCap, "error: stuck");
            else if (inst->overlayAttached && inst->overlaySlot.load (std::memory_order_relaxed) < 0)
                synthyboy_mpc::putBounded (buf, kCap, "error: unavailable");
            else if (slot == synthyboy_mpc::overlay::kSlotUnknown)
                synthyboy_mpc::putBounded (buf, kCap, "blank");
            else if (slot == synthyboy_mpc::overlay::kSlotNone)
                synthyboy_mpc::putBounded (buf, kCap, "none");
            else
                std::snprintf (buf, kCap, "slot %d", slot);
                        return 1;
        }
        if (PluginInstance::isQParam (index))
        {
            // the proxy reports the CURRENT target: its name (a transpose that is split in two knobs says Oct / Sem), its unit and its value text; "Q n" while it has none (or a virtual one): the kit's bank
            // (kit/q_targets.h) answers; a macro keeps the name it has been given ("Filter Sweep"), which only SynthyBoy knows
            const int q = index - PluginInstance::qBase();
            const int real = inst->qBank.target (q);
            const int vid = real < 0 ? inst->qBank.router().virtualId (q) : -1;
            if (vid >= 1 && vid <= 3 && inst->nativePlayEnvLfo.layout() != nativeui::playenvlfo::Hidden)
            {
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, vid == 1 ? "Play Osc" : (vid == 2 ? "Play Env" : "Play LFO"));
                else if (opcode == effGetParamLabel)
                    buf[0] = '\0';
                else if (vid == 1 || vid == 2)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::play::selectorText (vid - 1, inst->playSel[vid - 1].load (std::memory_order_relaxed)).c_str());
                else
                {
                    const int src = inst->nativePlayEnvLfo.source();
                    if (src > 0)
                        std::snprintf (buf, kCap, "%s %d", src > nativeui::playenvlfo::kStandardLfos ? "RND" : "LFO",
                                       src > nativeui::playenvlfo::kStandardLfos ? src - nativeui::playenvlfo::kStandardLfos : src);
                    else
                        buf[0] = '\0';
                }
                return 1;
            }
            if (opcode == effGetParamName)
            {
                if (real < 0 || ! synthyboy_mpc::macroParamName (inst->overlayView.content(), real, buf, kCap))
                    inst->qBank.proxyName (q, buf, kCap);   // the target's name, shortened by the same word list as the parameter table's names so that name and suffix fit the bound together
            }
            else if (opcode == effGetParamLabel)
                inst->qBank.proxyLabel (q, buf, kCap);
            else
                inst->qBank.proxyDisplay (q, buf, kCap);
                        return 1;
        }
        if (PluginInstance::isPlayParam (index))
        {
            namespace pl = synthyboy_mpc::play;
            if (PluginInstance::isPlaySelector (index))
            {
                const int g = index - PluginInstance::playBase();
                if (opcode == effGetParamName)
                    synthyboy_mpc::putBounded (buf, kCap, pl::selectorName (g));
                else if (opcode == effGetParamLabel)
                    buf[0] = '\0';
                else
                    synthyboy_mpc::putBounded (buf, kCap, pl::selectorText (g, inst->playSel[g].load (std::memory_order_relaxed)).c_str());
                                return 1;
            }
            const int p = PluginInstance::playProxyOf (index);
            const int real = inst->playRealOf (p);
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, pl::slots (PluginInstance::playGroupOfProxy (p))[PluginInstance::playSlotOfProxy (p)].proxyName);
            else if (real < 0)
                buf[0] = '\0';
            else if (opcode == effGetParamLabel)
                synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (synthyboy::paramTable()[real].unit));
            else
                synthyboy::valueToText (synthyboy::paramTable()[real], inst->paramMirror[real].load (std::memory_order_relaxed), buf, kCap);
                        return 1;
        }
        if (PluginInstance::isPadPressureParam (index))
        {
            const bool amount = index == PluginInstance::padPressureBase() + 1;
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, amount ? "Pad Pressure Amount" : "Pad Pressure");
            else if (opcode == effGetParamLabel)
                synthyboy_mpc::putBounded (buf, kCap, amount ? "%" : "");
            else if (amount)
                std::snprintf (buf, kCap, "%d", static_cast<int> (inst->padPressureAmount.load (std::memory_order_relaxed) + 0.5f));
            else
                synthyboy_mpc::putBounded (buf, kCap, inst->padPressure.load (std::memory_order_relaxed) ? "On" : "Off");
                        return 1;
        }
        const int engIdx = synthyboy_mpc::hostmap::internalToEngine (index);
        if (engIdx < 0) return 0;

        const synthyboy::ParamInfo* info = synthyboy::paramTable() + engIdx;

        if (opcode == effGetParamName)
        {
            synthyboy_mpc::shortName (info->name, buf, kCap, synthyboy_mpc::kParamNameChars);   // 38 of the names are longer than the bound: the word list shortens them
        }
        else if (opcode == effGetParamLabel)
        {
            const char* unit = synthyboy::unitLabel(info->unit);
            if (usesFormattedNativeValue (*info))
                unit = "";   // the display text carries the unit
            synthyboy_mpc::putBounded (buf, kCap, unit);
        }
        else // effGetParamDisplay
            engineParamDisplay (inst, engIdx, inst->paramMirror[engIdx].load (std::memory_order_relaxed), buf, kCap);
        return 1;
    }

    case effSetSampleRate:
    {
        if (!inst) return 0;
        if (std::isfinite(opt) && opt > 0.0f)
        {
            inst->sampleRate = opt;
            // the look-ahead of the output limiter at this rate: the host reads initialDelay after effSetSampleRate (it must not rely on it)
            e->initialDelay = static_cast<VstInt32> ((inst->engine ? inst->engine->latencySamples() : 0) + (inst->outputStage.limiter() ? synthyboy::OutputStage::lookaheadFor (opt) : 0));
            inst->latencyReported.store (e->initialDelay, std::memory_order_relaxed);
            inst->overlayRate.store (opt, std::memory_order_relaxed);
        }
        // Only store the rate; prepare is called in effMainsChanged
        return 1;
    }

    case effSetBlockSize:
    {
        if (!inst) return 0;
        inst->maxBlockSize = static_cast<int>(value);
        // Only store the block size; prepare is called in effMainsChanged
        return 1;
    }

    case effMainsChanged:
    {
        if (!inst) return 0;
        inst->mainsOn = (value != 0);
        if (value == 0)
        {
            inst->soundOffRequests.fetch_add (1u, std::memory_order_relaxed);
            inst->eventInbox.stop();
        }
        if (inst->mainsOn)
            synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kResume);
        // Prepare when mains go on if sample rate or block size changed since last prepare
        if (inst->mainsOn && inst->engine)
        {
            double safeSr = (std::isfinite(inst->sampleRate) && inst->sampleRate > 0.0) ? inst->sampleRate : 44100.0;
            int sr = static_cast<int>(safeSr);
            int bs = inst->maxBlockSize > 0 ? inst->maxBlockSize : 128;
            if (!inst->prepared || sr != inst->lastPreparedSampleRate || bs != inst->lastPreparedBlockSize)
            {
                // The quality profile of this device (device_profile.h: a table by device name with overrides, "low" everywhere until the devices are measured), fixed for the life of the process.
                synthyboy::Quality quality = synthyboy_mpc::fixedProfileQuality (synthyboy_mpc::profileInForce().profile);
                quality.realtime = true; // live: audio thread never waits for helper thread
                quality.lazyTables = true; // the 64 frame built-in tables nothing names are built by a low priority thread, not before the host's resume call returns
                inst->engine->prepare(safeSr, bs, quality);
                inst->outputStage.prepare (safeSr);
                inst->prepared = true;
                inst->lastPreparedSampleRate = sr;
                inst->lastPreparedBlockSize = bs;
                synthyboy_mpc::startupTimes().setWavetableMs (inst->engine->wavetableBuildMs());
                synthyboy_mpc::startupTimes().setPrepareParts (inst->engine->prepareDetailMs (0), inst->engine->prepareDetailMs (1));
                MPCKIT_LOG ("startup", info, "engine prepared (sr %d, block %d)", sr, bs);
            }
            else
            {
                // Resume without re-prepare: reset transient state of output stage
                inst->outputStage.reset();
            }
        }
        if (inst->mainsOn)
            synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kPrepared);
        return 1;
    }

    case effProcessEvents:
    {
        if (!inst) return 0;
        VstEvents* events = static_cast<VstEvents*>(ptr);
        if (!events) return 0;

        int transportPlaying = -1;
        for (VstInt32 i = 0; i < events->numEvents; ++i)
        {
            VstEvent* ev = events->events[i];
            if (!ev || ev->type != kVstMidiType)
                continue;

            VstMidiEvent* midiEv = reinterpret_cast<VstMidiEvent*>(ev);
            const uint8_t* data = reinterpret_cast<const uint8_t*>(midiEv->midiData);
            int numBytes = 3;
            if (data[0] == 0xF0) // SysEx: only first byte
                numBytes = 1;
            else if (data[0] == 0xF7) // SysEx
                numBytes = 1;

            // Clamp negative deltaFrames to 0
            int32_t deltaFrames = midiEv->deltaFrames;
            if (deltaFrames < 0)
                deltaFrames = 0;

            const uint8_t status = data[0] & 0xF0;
            if (status == 0x90 || status == 0x80)
            {
                const int hostVel = numBytes >= 3 ? (data[2] & 0x7F) : 0;
                const bool isNoteOn = (status == 0x90 && hostVel > 0);
                const int note = data[1] & 127;
                auto& key = inst->scaleInputKeys[(data[0] & 15) * 128 + note];
                if (!isNoteOn && key.exchange (PluginInstance::Released) == PluginInstance::Captured)
                    continue;
                if (isNoteOn)
                {
                    int mode = inst->scaleInput.load();
                    const auto snapTicket = inst->oscSnapInput.ticket();
                    if (mode >= PluginInstance::ScaleInputArmed || snapTicket != 0)
                    {
                        const bool live = (midiEv->flags & kVstMidiEventIsRealtime) != 0;
                        if (!live && transportPlaying < 0)
                        {
                            auto* time = inst->audioMaster ? reinterpret_cast<VstTimeInfo*> (
                                inst->audioMaster (e, audioMasterGetTime, 0, kVstTransportPlaying, nullptr, 0)) : nullptr;
                            transportPlaying = !time || (time->flags & kVstTransportPlaying) != 0;
                        }
                        if (live || transportPlaying == 0)
                        {
                            inst->oscSnapInput.noteOn (snapTicket, note);
                            while (mode >= PluginInstance::ScaleInputArmed
                                   && !inst->scaleInput.compare_exchange_weak (mode, note % 12)) {}
                            if (mode >= PluginInstance::ScaleInputArmed)
                            {
                                MPCKIT_LOG ("key_mode", info, "selected root=%d midi_note=%d channel=%d velocity=%d live_flag=%d",
                                            note % 12, note, (data[0] & 15) + 1, hostVel, live ? 1 : 0);
                                uint8_t released = PluginInstance::Released;
                                key.compare_exchange_strong (released, PluginInstance::Captured);
                                continue;
                            }
                        }
                    }
                    key.store (PluginInstance::Sounding);
                }
                if (isNoteOn)
                {
                    synthyboy_mpc::noteDiagnostics().noteOn (hostVel);
                    inst->lastNoteOnKey.store (data[1] & 0x7F, std::memory_order_relaxed);   // the live marker of the NOTE / VELO editors: two relaxed stores, nothing else
                    inst->lastNoteOnVelocity.store (hostVel, std::memory_order_relaxed);
                }
            }

            synthyboy::Event event;
            if (synthyboy::translateMidiMessage(data, numBytes, deltaFrames, event))
            {
                inst->eventInbox.push (event, synthyboy::isMidiReleaseOrStop (event));
            }
        }
        return 1;
    }

    case effCanBeAutomated:
    {
        if (PluginInstance::isNativeUiParam (index) && (index - PluginInstance::nativeUiBase()) == nativeui::kContentUndoRev)
            return 1;
        if (PluginInstance::isReservedParam (index))
            return 0;
        if (PluginInstance::isOverlayParam (index) || PluginInstance::isPlayParam (index) || PluginInstance::isQParam (index) || PluginInstance::isNativeUiParam (index))
            return 0;
        // All parameters are automatable
        return 1;
    }

    case effGetChunk:
    {
        if (!inst) return 0;
        // index: 0 = bank, 1 = program
        std::string chunk = buildStateChunk (inst);
        if (synthyboy_mpc::PlayLog::enabled())
        {
            synthyboy_mpc::PlayLog::line ("effGetChunk size=%zu hash=%08x", chunk.size(), synthyboy_mpc::PlayLog::hash (chunk.data(), chunk.size()));
            synthyboy_mpc::PlayLog::offerChunk (true, chunk.data(), chunk.size());   // written by the display thread, not here
        }
        // Reuse the plugin-owned chunk buffer (VST2: host does not free chunk memory)
        std::lock_guard<std::mutex> chunkGuard (inst->chunkMutex);
        std::vector<char>& buffer = inst->chunkBuffers[inst->chunkNext++ % PluginInstance::kChunkBuffers];
        buffer.assign (chunk.begin(), chunk.end());
        if (ptr)
            *static_cast<void**>(ptr) = buffer.data();
        return static_cast<VstInt32>(chunk.size());
    }

    case effSetChunk:
    {
        if (!inst) return 0;
        // index: 0 = bank, 1 = program
        const void* chunk = ptr;
        VstInt32 size = value;
        MPCKIT_LOG ("host-edit", info, "effSetChunk instance=%u index=%d bytes=%d",
                    inst->logId, static_cast<int> (index), static_cast<int> (size));
        if (synthyboy_mpc::PlayLog::enabled())
        {
            synthyboy_mpc::PlayLog::line ("effSetChunk size=%d hash=%08x index=%d", static_cast<int> (size), size > 0 && chunk ? synthyboy_mpc::PlayLog::hash (chunk, static_cast<size_t> (size)) : 0u, static_cast<int> (index));
            if (size > 0 && chunk)
                synthyboy_mpc::PlayLog::offerChunk (false, chunk, static_cast<size_t> (size));   // written by the display thread, not here
        }

        if (size > 0 && chunk)
        {
            synthyboy::ParamValues newValues = synthyboy::ParamValues::defaults();
            synthyboy::StateContent newContent;
            synthyboy::LoadResult result = synthyboy::loadStateWithContent(chunk, static_cast<size_t>(size), newValues, newContent);

            if (result.status == synthyboy::LoadStatus::ok || result.status == synthyboy::LoadStatus::newer_version)
            {
                // An instance key belongs to a project/bank, not a copied preset.
                if(index==0)synthyboy_mpc::LocalModBus::restoreIdentity(inst->localModNode,synthyboy_mpc::localModIdentityFromChunk(chunk,static_cast<size_t>(size)));
                // Try to extract program number from chunk
                int idx = synthyboy_mpc::programFromChunk(chunk, static_cast<size_t>(size));
                MPCKIT_LOG ("host-edit", info, "effSetChunk decoded instance=%u program=%d notePoints=%zu velocityPoints=%zu",
                            inst->logId, idx, newContent.noteCurve.size(), newContent.velocityCurve.size());

                inst->programEpochClose();   // a chunk restore keeps its refresh: nothing measured says the host re-reads after it
                const PluginInstance::QBindingRestore qBindingRestore (*inst);
                (void) applyStateImpl (inst, newValues, std::move (newContent), true, [&] {
                    inst->restoreOpen();   // the restore window: the host's write-back of the saved parameter values is an echo (PluginInstance::restoreActive)
                    {
                        // the selectors of the project; a chunk without them leaves them as they are. The display thread tells the host (the proxies' values follow the instances)
                        int sel[3] = { inst->playSel[0].load (std::memory_order_relaxed), inst->playSel[1].load (std::memory_order_relaxed), inst->playSel[2].load (std::memory_order_relaxed) };
                        if (synthyboy_mpc::play::playFromChunk (chunk, static_cast<size_t>(size), sel))
                            for (int g = 0; g < 3; ++g)
                                inst->playSetSelector (g, sel[g]);
                        else
                            inst->playSelectFirstActiveOsc();   // a plain state chunk without saved selectors shows its first active oscillator
                    }
                    {
                        // the view state of the merged tabs: a project reload restores it exactly; a chunk without it gives the defaults. A program change (effSetProgram) leaves it: the selector shows the selected item even when the new preset does not use it
                        int tv[synthyboy_mpc::tabview::kFields] = { 0, 0 };
                        synthyboy_mpc::tabview::tabViewFromChunk (chunk, static_cast<size_t>(size), tv);
                        for (int f = 0; f < synthyboy_mpc::tabview::kFields; ++f)
                            inst->tabViewState[f].store (tv[f], std::memory_order_relaxed);
                    }
                    {
                        // the output limiter setting rides in the chunk; a chunk without it leaves the setting as it is (the default, kOutputLimiterDefaultOn: off);
                        // applyOutputLimiter marks the reported latency stale, the next dispatcher call tells the host
                        bool limiterOn = inst->outputLimiter.load (std::memory_order_relaxed);
                        if (synthyboy_mpc::outputLimiterFromChunk (chunk, static_cast<size_t>(size), limiterOn))
                        {
                            inst->setOutputLimiter (limiterOn);
                        }
                    }
                    {
                        // the player's pad setting rides in the chunk; a chunk without it leaves the setting as it is
                        bool on = inst->padPressure.load (std::memory_order_relaxed);
                        float percent = inst->padPressureAmount.load (std::memory_order_relaxed);
                        if (synthyboy_mpc::padPressureFromChunk (chunk, static_cast<size_t>(size), on, percent))
                        {
                            inst->padPressure.store (on, std::memory_order_relaxed);
                            inst->padPressureAmount.store (percent, std::memory_order_relaxed);
                            inst->updateEnginePadPressure();
                        }
                    }

                    inst->programNameRefreshDue.store (true, std::memory_order_release);   // the host marks the program as changed after a chunk restore: it reads the name again
                    if (idx == -1)
                    {
                        // Plain state document without a program number: leave currentProgram / noProgram / noProgramName as they are
                        inst->protectedProgram.store (-1, std::memory_order_relaxed);
                    }
                    else
                    {
                        // Has a program number: try to read the name
                        std::string name;
                        bool hasName = synthyboy_mpc::programNameFromChunk(chunk, static_cast<size_t>(size), name);
                        int r = synthyboy_mpc::resolveProgram (inst->programs, idx, hasName, name);

                        if (r >= 0)
                        {
                            inst->currentProgram.store (r, std::memory_order_relaxed);
                            inst->setNoProgram (false, std::string());
                            inst->protectedProgram.store (r, std::memory_order_relaxed);
                        }
                        else
                        {
                            // Program not found: no-program state
                            inst->currentProgram.store (0, std::memory_order_relaxed);
                            inst->setNoProgram (true, hasName ? name : std::string());
                            inst->protectedProgram.store (-1, std::memory_order_relaxed);
                        }
                    }
                });
                inst->requestPlayPresentation();
            }
            else
            {
                // Load failed: disarm protection
                inst->protectedProgram.store (-1, std::memory_order_relaxed);
            }
        }
        return 1;
    }

    case effGetPlugCategory:
    {
        return kPlugCategSynth;
    }

    case effGetParameterProperties:
    {
        if (!inst) return 0;
        VstParameterProperties* props = static_cast<VstParameterProperties*>(ptr);
        if (!props || index < 0) return 0;

        const int nativeOffset = index - PluginInstance::nativeUiBase();
        if (nativeui::isNativeTextOffset (nativeOffset) || nativeui::isMacroTextOffset (nativeOffset) || nativeOffset == nativeui::kMacroSubpage || nativeui::isTextEditOffset (nativeOffset) || nativeui::isTextGateOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            return 1;
        }
        if (nativeOffset == nativeui::kPlayList)   // the code of the Play list a skin radio Button opens (native_choice_list.h): a stepped integer 0 .. 14
        {
            static_assert (nativeui::kPlayListLastCode == synthyboy_mpc::nativeui::choicelist::ChoiceList::kLastPlayCode, "the Play List handle's range is the list codes");
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = nativeui::kPlayListLastCode;
            props->stepInteger = props->largeStepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            return 1;
        }
        if (nativeOffset == nativeui::kChoiceListOpen || nativeOffset == nativeui::kListClose)   // the panel gate (IndexedEnabling/1/2) and the closer: integers 0 .. 1 (no replacementStrings in the skin: the host would quantise the gate to the steps of its names)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = nativeOffset == nativeui::kChoiceListOpen ? synthyboy_mpc::listcontainer::ListContainer::current().gateMaxInteger() : 1;   // the popup gate has three steps (as many as its replacementStrings: the host closes its popup at a tap beside it only for a handle that has them, measured on the XL)
            props->stepInteger = props->largeStepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            return 1;
        }
        if (nativeOffset == nativeui::kListTitle)
        {
            std::memset (props, 0, sizeof (*props));
            return 1;
        }
        if (nativeui::isChoiceListOffset (nativeOffset)
            || nativeui::listFlagBit (nativeOffset) >= 0)   // the gate of the list overlay, the openers (native_choice_list.h) and the list state flags: integers 0 .. 1
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = props->stepInteger = props->largeStepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            return 1;
        }
        if (nativeui::isNoteMaskOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax | kVstParameterIsSwitch;
            props->maxInteger = props->stepInteger = 1;
            return 1;
        }
        if (nativeui::isLfoPickOffset (nativeOffset))
        {
            namespace n = nativeui::lfopick;
            const int handle = nativeOffset - nativeui::kLfoPick;
            const int field = n::handleField (handle);
            const int last = handle == n::kViewHandle ? static_cast<int> (n::LastView) : synthyboy_mpc::overlay::uibind::lfoPickLast (field);
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = std::max (1, last);
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            return 1;
        }
        if (nativeui::isFxBandsOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = nativeui::fxbands::maxOf ((nativeOffset - nativeui::kFxBandLanes) % nativeui::fxbands::kLaneHandles);
            if (props->maxInteger == 1)
                props->flags |= kVstParameterIsSwitch;
            props->stepInteger = 1;
            return 1;
        }
        if (nativeOffset == nativeui::kFxEditorPower || nativeOffset == nativeui::kLfoTargetsAction)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax | kVstParameterIsSwitch;
            props->maxInteger = props->stepInteger = 1;
            return 1;
        }
        if (nativeOffset == nativeui::kContentUndoRev)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->minInteger = 0;
            props->maxInteger = 255;
            props->stepInteger = 1;
            return 1;
        }
        if (nativeui::isFilterChainMenu (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = nativeui::kFilterChainLastChoice;
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            return 1;
        }
        if (nativeui::isMixerStereoOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            return 1;
        }
        if (nativeui::isModBoardControlOffset (nativeOffset))
        {
            const int field = nativeui::modBoardField (nativeOffset);
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = field == nativeui::modboard::Source
                ? static_cast<int> (synthyboy::paramTable()[synthyboy::modSlotParams (0).source].max) : 1;
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f / props->maxInteger;
            return 1;
        }
        if (nativeui::isMixerControlOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterIsSwitch | kVstParameterUsesIntegerMinMax;
            props->maxInteger = 1;
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            return 1;
        }
        if (nativeui::isMixerSoloVisualOffset (nativeOffset)
            || nativeui::isMixerMuteVisualOffset (nativeOffset))
        {
            const int maxInt = nativeui::mixer::kLastVisualState;
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = maxInt;
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f / static_cast<float> (maxInt);
            return 1;
        }
        if (nativeui::isMacroTargetOffset (nativeOffset)
            || nativeui::isModDetailControlOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = 1;
            props->stepInteger = 1;
            return 1;
        }
        if (nativeOffset == nativeui::kModSourceAddPosition)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = nativeui::targets::kAddInToolbar;
            props->stepInteger = 1;
            return 1;
        }
        if (nativeui::isModTargetsOffset (nativeOffset))
        {
            namespace n = nativeui::targets;
            const int field = nativeOffset - nativeui::kModTargets;
            const auto cell = inst->nativeModTargets.at (field).cell();
            std::memset (props, 0, sizeof (*props));
            if (field >= n::FirstRow && field < n::kFields && (field - n::FirstRow) % n::RowFields == n::Amount)
            {
                if (cell.target >= 0)
                    fillParameterProperties (synthyboy::paramTable()[cell.target], props);
            }
            else
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                props->maxInteger = field == n::kView ? n::kLastFrame : field == n::Page || field == n::kPageGate ? 3
                    : field == n::kPrevPage ? 1 : field >= n::kRowGate ? 2 : 1;
                props->stepInteger = 1;
            }
            return 1;
        }
        if (nativeui::isOscDetailPresentationOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->minInteger = 0;
            props->maxInteger = 1;
            props->stepInteger = 1;
            return 1;
        }
        if (nativeOffset == nativeui::kFilterDualAvailable || nativeui::isPzToolbarOffset (nativeOffset))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->minInteger = 0;
            props->maxInteger = nativeOffset == nativeui::kPzSource ? 2 : nativeOffset == nativeui::kPzAvailability ? 3 : 1;
            props->stepInteger = 1;
            return 1;
        }
        if (nativeOffset == nativeui::kMasterScaleInput)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->minInteger = 0;
            props->maxInteger = 1;
            props->stepInteger = 1;
            return 1;
        }
        if (nativeui::isOscDetailOffset (nativeOffset))
        {
            namespace n = nativeui::oscdetail;
            const int handle = nativeui::oscDetailHandle (nativeOffset);
            const auto cell = inst->oscDetailCell (handle);
            std::memset (props, 0, sizeof (*props));
            if (((handle >= n::kValue && handle < n::kKind) || handle >= n::kMenusBase) && cell.target >= 0
                && cell.kind != n::Action && cell.kind != n::Semitone && cell.kind != n::Snap && cell.kind != n::SnapHardware && cell.kind != n::Phase
                && cell.kind != n::SnapRoot && cell.kind != n::SnapScale)
            {
                fillParameterProperties (synthyboy::paramTable()[cell.target], props);
                if (cell.kind == n::RadioPitchMode)
                    props->maxInteger = 2;
            }
            else
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                props->minInteger = handle >= n::kValue && handle < n::kKind && cell.kind == n::Semitone ? -11 : 0;
                props->maxInteger = handle == n::kView ? static_cast<int> (n::LastFrame)
                                  : handle >= n::kKind && handle < n::kNavigation ? n::kVisualKinds
                                  : cell.kind == n::Semitone ? 11 : cell.kind == n::Phase ? 360
                                  : cell.kind == n::SnapRoot ? 11 : cell.kind == n::SnapScale ? (n::snap::kScales - 1) : 1;
                props->stepInteger = 1;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index))
        {
            namespace n = nativeui::osc;
            const int offset = index - PluginInstance::nativeUiBase();
            if (offset >= nativeui::kOscAbcTitle && offset < nativeui::kFxHeader)
            {
                std::memset (props, 0, sizeof (*props));
                return 1;
            }
            const int field = PluginInstance::nativeOscSettingField (offset);
            if (offset == nativeui::kOscSettingsView || nativeui::isOscWarpEnabledOffset (offset) || field >= 0)
            {
                const auto cell = inst->nativeOscSettings.at (field).cell();
                std::memset (props, 0, sizeof (*props));
                if (field == n::kSettings + n::AbcUnisonCount)
                {
                    // The host can cache the voice field's range before any oscillator publishes its bindings.
                    const auto& info = *synthyboy::findParamByKey ("osc1.unison.voices");
                    std::memset (props, 0, sizeof (*props));
                    props->flags = kVstParameterUsesIntegerMinMax | kVstParameterUsesIntStep;
                    props->minInteger = static_cast<int> (info.min);
                    props->maxInteger = static_cast<int> (info.max);
                    props->stepInteger = props->largeStepInteger = 1;
                    props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f / (info.max - info.min);
                    return 1;
                }
                if (field == n::kNoiseEnvelope)
                {
                    // The host can cache this range before the Noise page publishes its cells, and a radio group of five buttons writes k / 4: the range and the step are those of the parameter.
                    const auto& info = *synthyboy::findParamByKey ("noise.env");
                    const int last = static_cast<int> (info.max - info.min);
                    std::memset (props, 0, sizeof (*props));   // the form of the other native radio cells (Play LFO sync, LFO pick): integer flag, range and step, no float step
                    props->flags = kVstParameterUsesIntegerMinMax;
                    props->minInteger = 0;
                    props->maxInteger = last;
                    props->stepInteger = 1;
                    return 1;
                }
                if (field < 0)
                    props->maxInteger = offset == nativeui::kOscSettingsView ? n::kLastSettings : 1;
                else if (cell.target < 0)
                    return 1;
                else if (n::settingsAction (cell.kind))
                    props->maxInteger = 1;
                else if (cell.kind == n::SettingsType)
                    props->maxInteger = 4;
                else if (cell.kind == n::SettingsOctave)
                {
                    props->minInteger = -4;
                    props->maxInteger = 4;
                }
                else
                {
                    const auto& info = synthyboy::paramTable()[cell.target];
                    fillParameterProperties (info, props);
                    if (cell.kind != n::SettingsNumber)
                        return 1;
                    props->minInteger = static_cast<int> (info.min);
                    props->maxInteger = static_cast<int> (info.max);
                }
                props->flags |= kVstParameterUsesIntegerMinMax;
                props->stepInteger = 1;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
                return 1;
            }
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kPlayOsc
            && index < PluginInstance::nativeUiBase() + nativeui::kPlayLfoStandardSync)
        {
            namespace n = nativeui::playoscui;
            const int handle = index - PluginInstance::nativeUiBase() - nativeui::kPlayOsc;
            std::memset (props, 0, sizeof (*props));
            if (handle == 0)
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                props->maxInteger = n::kLastView;
                props->stepInteger = 1;
                return 1;
            }
            const int source = (handle - 1) / n::kFields + 1;
            const int field = (handle - 1) % n::kFields;
            const bool noise = source == n::kSources;
            if ((field == n::Second && noise) || field == n::Pan || field == n::Level)
            {
                if (source == n::Bank::source (inst->nativePlayOsc.view()))
                    if (const auto cell = inst->nativePlayOsc.at (field).cell(); cell.target >= 0)
                        fillParameterProperties (synthyboy::paramTable()[cell.target], props);
                return 1;
            }
            props->flags = kVstParameterUsesIntegerMinMax;
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            props->minInteger = 0;
            props->maxInteger = field == n::First ? (noise ? 8 : static_cast<int> (std::size (nativeui::osc::kTypeChoices)) - 1)
                              : field == n::Second ? 3
                              : field == n::Route ? nativeui::osc::kLastRoute : 1;
            if (field == n::Power)
                props->flags |= kVstParameterIsSwitch;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kPlayEnvLfo)
        {
            namespace n = nativeui::playenvlfo;
            const int field = PluginInstance::nativePlayEnvLfoField (index - PluginInstance::nativeUiBase());
            if (field == PluginInstance::kUnmappedPlayEnvLfoField)
            {
                std::memset (props, 0, sizeof (*props));
                return 0;
            }
            const int target = inst->nativePlayEnvLfo.at (field).cell().target;
            if (((field >= 0 && field < n::Choose) || field == n::Retrig) && target >= 0)
                fillParameterProperties (synthyboy::paramTable()[target], props);
            else
            {
                std::memset (props, 0, sizeof (*props));
                props->flags = kVstParameterUsesIntegerMinMax;
                props->maxInteger = field < 0 ? static_cast<int> (n::LastView) : field == n::Choose ? n::kLastChoice
                                                                   : field == n::StandardSync ? 2 : 1;
                props->stepInteger = 1;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kLfoDetail)
        {
            namespace n = nativeui::lfodetail;
            const int handle = index - PluginInstance::nativeUiBase() - nativeui::kLfoDetail;
            const int field = n::handleField (handle);
            const auto range = n::rangeOf (field);
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->minInteger = range.min;
            props->maxInteger = handle == n::kViewHandle ? static_cast<int> (n::LastView)
                              : handle == n::kPointState ? static_cast<int> (n::LastPointState)
                              : handle == n::kVisibleRows ? n::kRows : range.max;
            if (props->maxInteger == 1)
                props->flags |= kVstParameterIsSwitch;
            props->stepInteger = 1;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kFxChain)
        {
            namespace c = nativeui::fxchain;
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kFxChain;
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = field == c::View ? c::kModes - 1 : field == c::Count ? c::kVisibleSlots
                              : field >= c::Icon && field < c::Selected ? c::kIconLastFrame
                              : field == c::Menu ? c::kTypes : 1;
            if (props->maxInteger == 1)
                props->flags |= kVstParameterIsSwitch;
            props->stepInteger = 1;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kLfoEditor)
        {
            namespace n = nativeui::lfoeditor;
            const int handle = index - PluginInstance::nativeUiBase() - nativeui::kLfoEditor;
            const int field = handle >= n::kValues && handle < n::kAvailability ? handle - n::kValues : -1;
            const auto state = inst->nativeLfoEditor.display();
            const auto range = n::rangeOf (field, state.points, state.scale);
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            if (field < 0 || n::kFields[field].type == n::kToggle || n::kFields[field].type == n::kAction)
                props->flags |= kVstParameterIsSwitch;
            props->minInteger = range.min;
            props->maxInteger = range.max;
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f / range.units;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kFxHeader)
        {
            namespace h = nativeui::fxheader;
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kFxHeader;   // ONE retargeted header: the handle is the field
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->stepInteger = 1;
            if (field == h::Source)
                props->maxInteger = h::kItems;
            else if (field == h::Layout)
                props->maxInteger = h::kLastLayout;
            else if (field == h::Rack)
                props->maxInteger = inst->nativeFxHeader.state().rackCount() - 1;
            else if (field == h::Page)
            {
                props->maxInteger = 2;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 0.5f;
            }
            else if (field == h::ActiveRack)
            {
                props->maxInteger = 2;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 0.5f;
            }
            else if (field == h::TabCount)
                props->maxInteger = h::State::kTabCountTop;
            else if (h::State::isChoiceField (field))
            {
                const auto cell = inst->nativeFxChoices.at ((field - h::Choice0) / 4).cell();
                if (cell.target == nativeui::FxChoiceBank::kBandSentinel)
                    props->maxInteger = 2;
                else if (cell.source >= 0)
                {
                    const auto& source = synthyboy::paramTable()[cell.source];
                    const int model = nativeui::fxStyleModel (cell.kind);
                    props->minInteger = static_cast<int> (source.min);
                    props->maxInteger = model >= 0 ? synthyboy::filters::filterModelStyleCount (model) - 1 : static_cast<int> (source.max);
                }
                else
                    props->maxInteger = 1;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            }
            else
            {
                props->flags |= kVstParameterIsSwitch;
                props->maxInteger = 1;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kOscRoutingBySource)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = nativeui::osc::kLastRoute;
            props->stepInteger = 1;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kMasterOutput)
        {
            namespace m = nativeui::master;
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kMasterOutput;
            std::memset (props, 0, sizeof (*props));
            if (field == m::VoiceCount || field >= m::Limiter)
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                if (field >= m::Limiter)
                    props->flags |= kVstParameterIsSwitch;
                props->minInteger = 0;
                props->maxInteger = field == m::VoiceCount ? m::kVoiceCountLimit : 1;
                props->stepInteger = 1;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kOscPower)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = props->stepInteger = 1;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kVoiceSequence)
        {
            namespace n = nativeui::voice;
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kVoiceSequence;
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->minInteger = field == n::kValue ? -100 : 0;
            props->maxInteger = field == n::kValue ? 100 : field == n::kRow ? n::kRows - 1 : n::kSteps - 1;
            props->stepInteger = 1;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kModNavigation)
        {
            namespace n = nativeui::mod;
            static constexpr int limits[] { n::kLastMode, n::kLastSourceGroup, n::kLastDestinationGroup };
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kModNavigation;
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = field < n::Add ? limits[field] : 1;
            props->stepInteger = 1;
            return 1;
        }
        if (index == PluginInstance::nativeUiBase() + nativeui::kPlayLfoStandard)
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = props->stepInteger = 1;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kEnvView)
        {
            namespace n = nativeui::env;
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kEnvFields;
            const int target = inst->nativeEnvEditor.at (field).cell().target;
            if (field >= 0 && field < n::TagCount && target >= 0)
                fillParameterProperties (synthyboy::paramTable()[target], props);
            else
                std::memset (props, 0, sizeof (*props));
            if (field == -1 || field >= n::Beats)
            {
                props->flags |= kVstParameterUsesIntegerMinMax;
                props->maxInteger = field == n::TagCount ? 3 : 1;
                props->stepInteger = 1;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kModView)
        {
            const int offset = index - PluginInstance::nativeUiBase();
            const int target = inst->nativeMod.at (offset - nativeui::kModFields).cell().target;
            if (target >= 0)
                fillParameterProperties (synthyboy::paramTable()[target], props);
            else
                std::memset (props, 0, sizeof (*props));
            if (offset < nativeui::kModFields)
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                props->maxInteger = offset == nativeui::kModView ? nativeui::mod::kLastView : nativeui::mod::kLastSlot;
                props->stepInteger = 1;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kOscBase)
        {
            namespace n = nativeui::osc;
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kOscBase;
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterUsesIntegerMinMax;
            props->maxInteger = field == n::kSource ? n::kLastSource - 1 : field == n::kRouting ? n::kLastRoute
                              : field == n::kVisibility ? n::kRootOn : nativeui::master::kLastFrame;
            props->stepInteger = 1;
            props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kFilterBase)
        {
            const int offset = index - PluginInstance::nativeUiBase();
            const int slot = offset - nativeui::kFilterValueBase;
            const auto cell = inst->nativeFilter.at (slot).cell();
            const auto* source = cell.target >= 0 && (slot < nativeui::FilterPoint || slot == nativeui::FilterLegato)
                               ? synthyboy::paramTable() + cell.source : nullptr;
            if (source != nullptr)
                fillParameterProperties (*source, props);
            else
                std::memset (props, 0, sizeof (*props));
            if (slot >= nativeui::FilterPoint && slot <= nativeui::FilterGridY)
            {
                const auto domain = synthyboy_mpc::ui::scurve::kNumericDomains[slot - nativeui::FilterPoint];
                // The MPC's NumericOverlay uses the step flags and both integer step fields.
                // Its plain bounds are separate from stepFloat, which is on the VST 0..1 scale.
                props->flags = kVstParameterUsesIntegerMinMax
                    | (domain.step == 1.0f ? kVstParameterUsesIntStep : kVstParameterUsesFloatStep);
                props->minInteger = domain.min;
                props->maxInteger = domain.max;
                props->stepInteger = props->largeStepInteger = 1;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = domain.step / (domain.max - domain.min);
                return 1;
            }
            const int last = offset == nativeui::kFilterBase ? nativeui::kFilterLastViewFrame
                           : slot == nativeui::FilterAction ? nativeui::FilterLastAction
                           : offset >= nativeui::kFilterIndicatorBase ? nativeui::kFilterIndicatorLastFrame : -1;
            if (last > 0)
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                props->maxInteger = last;
                props->stepInteger = 1;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kLfoBase)
        {
            namespace n = nativeui::lfo;
            const int field = index - PluginInstance::nativeUiBase() - nativeui::kLfoBase;
            const auto* info = PluginInstance::nativeLfoInfo (field);
            if (info != nullptr)
                fillParameterProperties (*info, props);
            else
                std::memset (props, 0, sizeof (*props));
            const int last = field == n::kAction ? n::kActionLast
                           : field == n::kLayout ? n::kLayoutLast
                           : field == n::kTiming ? 4 : field == n::kView ? 1 : -1;
            if (last > 0 || field == n::kTranspose || field == n::kTune)
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                props->minInteger = info != nullptr ? static_cast<int> (info->min) : 0;
                props->maxInteger = info != nullptr ? static_cast<int> (info->max) : last;
                props->stepInteger = 1;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            }
            return 1;
        }
        if (PluginInstance::isNativeUiParam (index) && index >= PluginInstance::nativeUiBase() + nativeui::kFxValueBase)
        {
            const int offset = index - PluginInstance::nativeUiBase();
            const int domain = offset - nativeui::kFxDomainBase;
            const auto cell = inst->nativeFxEndpoint (offset).cell();
            const auto* source = cell.source >= 0 ? synthyboy::paramTable() + cell.source : nativeui::fxDomainSource (domain);
            if (source != nullptr)
                fillParameterProperties (*source, props);
            else
                std::memset (props, 0, sizeof (*props));
            const int model = offset == nativeui::kFilterStyleMenu
                ? nativeui::fxStyleModel (inst->nativeFilter.at (nativeui::FilterStyle).cell().kind)
                : nativeui::fxStyleModel (nativeui::kFxFirstDomain + domain);
            if (domain >= 0 || cell.kind == nativeui::kFxToggle || (offset >= nativeui::kFxKindBase && offset <= nativeui::kFxLayout))
            {
                props->flags = kVstParameterUsesIntegerMinMax;
                props->minInteger = source != nullptr ? static_cast<int> (source->min) : 0;
                props->maxInteger = offset == nativeui::kFilterStyleMode ? 2
                                  : model >= 0 ? synthyboy::filters::filterModelStyleCount (model) - 1
                                  : source != nullptr ? static_cast<int> (source->max)
                                  : offset == nativeui::kFxLayout ? nativeui::kFxLayoutLast : nativeui::kFxSlotKindLast;
                props->stepInteger = 1;
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
            }
            return 1;
        }
        if (PluginInstance::isReservedParam (index))
        {
            std::memset (props, 0, sizeof (*props));
            props->flags = kVstParameterIsSwitch;
            props->stepFloat = 1.0f;
            props->smallStepFloat = 1.0f;
            props->largeStepFloat = 1.0f;
            return 1;
        }
        if (PluginInstance::isOverlayParam (index))
        {
            std::memset(props, 0, sizeof(*props));
            props->stepFloat = 1.0f / static_cast<float> (synthyboy_mpc::overlay::layout::kInstanceSteps);
            props->smallStepFloat = props->stepFloat;
            props->largeStepFloat = props->stepFloat;
            return 1;
        }
        if (PluginInstance::isQParam (index))
        {
            // a Q proxy has the properties of its target; with none a plain 0 .. 1 knob
            const int real = inst->qBank.target (index - PluginInstance::qBase());
            if (real >= 0)
            {
                fillParameterProperties (synthyboy::paramTable()[real], props);
                if (stepCountOf (synthyboy::paramTable()[real]) >= 2)
                {
                    // a stepped target (a toggle, a list, an integer stepper) is driven by the router in steps of its own (6 increments each, q_router.h), so the host must see a plain knob: with the target's integer range
                    // (stepInteger / UsesIntegerMinMax) the host quantised its increments itself (a list of 5 jumped four entries for six increments, a list of 20 did not move for fourteen single increments; Key 61)
                    props->flags = kVstParameterCanRamp;
                    props->minInteger = props->maxInteger = props->stepInteger = 0;
                    props->stepFloat = props->smallStepFloat = 1.0f / 128.0f;
                    props->largeStepFloat = 1.0f / 16.0f;
                }
                return 1;
            }
            std::memset (props, 0, sizeof (*props));
            props->stepFloat = 0.01f;
            props->smallStepFloat = 0.001f;
            props->largeStepFloat = 0.1f;
            return 1;
        }
        if (PluginInstance::isPlayParam (index))
        {
            std::memset (props, 0, sizeof (*props));
            if (PluginInstance::isPlaySelector (index))
            {
                const int g = index - PluginInstance::playBase();
                const int n = synthyboy_mpc::play::kInstances[g];
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f / static_cast<float> (n - 1);
                props->flags = kVstParameterUsesIntegerMinMax;
                props->minInteger = 0;   // like every stepped parameter of the engine: 0 .. n - 1 (the host's radio buttons and menus count from 0; the display text says "Osc 1" for 0)
                props->maxInteger = n - 1;
                props->stepInteger = 1;
                return 1;
            }
            const int real = inst->playRealOf (PluginInstance::playProxyOf (index));
            if (real < 0)
                return 0;
            fillParameterProperties (synthyboy::paramTable()[real], props);
            return 1;
        }
        if (PluginInstance::isPadPressureParam (index))
        {
            std::memset (props, 0, sizeof (*props));
            if (index == PluginInstance::padPressureBase())
            {
                synthyboy_mpc::putBounded (props->label, sizeof (props->label), "");
                props->stepFloat = props->smallStepFloat = props->largeStepFloat = 1.0f;
                props->flags = kVstParameterIsSwitch | kVstParameterUsesIntegerMinMax;
                props->minInteger = 0;
                props->maxInteger = 1;
                props->stepInteger = 1;
            }
            else
            {
                synthyboy_mpc::putBounded (props->label, sizeof (props->label), "%");
                props->stepFloat = 0.01f;
                props->smallStepFloat = 0.01f;
                props->largeStepFloat = 0.1f;
                props->flags = kVstParameterCanRamp | kVstParameterUsesIntegerMinMax;
                props->minInteger = 0;
                props->maxInteger = 100;
                props->stepInteger = 1;
                props->largeStepInteger = 10;
            }
            return 1;
        }
        const int engIdx = synthyboy_mpc::hostmap::internalToEngine (index);
        if (engIdx < 0) return 0;

        const synthyboy::ParamInfo* info = synthyboy::paramTable() + engIdx;
        fillParameterProperties (*info, props);
        return 1;
    }

    case effGetEffectName:
    {
        char* name = static_cast<char*>(ptr);
        if (name)
        {
            synthyboy_mpc::putBounded (name, kVstMaxEffectNameLen + 1, "SynthyBoy");
        }
        return 1;
    }

    case effGetVendorString:
    {
        char* vendor = static_cast<char*>(ptr);
        if (vendor)
        {
            synthyboy_mpc::putBounded (vendor, kVstMaxVendorStrLen + 1, "Safian");
        }
        return 1;
    }

    case effGetProductString:
    {
        char* product = static_cast<char*>(ptr);
        if (product)
        {
            synthyboy_mpc::putBounded (product, kVstMaxProductStrLen + 1, "SynthyBoy");
        }
        return 1;
    }

    case effGetVendorVersion:
    {
        return SYNTHYBOY_VST2_VERSION; // 0.1.0 build 1 -> 101
    }

    case effCanDo:
    {
        const char* s = static_cast<const char*>(ptr);
        if (!s) return 0;

        // The MPC checks these
        if (std::strcmp(s, "receiveVstMidiEvent") == 0) return 1;
        if (std::strcmp(s, "sendVstMidiEvent") == 0) return -1;
        if (std::strcmp(s, "receiveVstEvents") == 0) return 1;
        if (std::strcmp(s, "sendVstEvents") == 0) return -1;
        if (std::strcmp(s, "offline") == 0) return -1;
        if (std::strcmp(s, "audioInput") == 0) return -1;
        // MPE: the engine supports MPE and the shell forwards the channel
        // (translateMidiMessage preserves channel in Event), but VST2 has no
        // per-note-expression mechanism so MPE is limited to channel-based
        // pitch bend / pressure only.
        if (std::strcmp(s, "MPE") == 0) return 1;
        // bypass: not implemented
        if (std::strcmp(s, "bypass") == 0) return 0;
        // pluginCloaking: not implemented
        if (std::strcmp(s, "pluginCloaking") == 0) return 0;

        return 0; // don't know for others
    }

    case effConnectInput_Deprecated:
    case effConnectOutput_Deprecated:
    {
        // Deprecated, but handle gracefully
        return 1;
    }

    case effGetInputProperties:
    case effGetOutputProperties:
    {
        // No inputs, 2 outputs
        VstPinProperties* props = static_cast<VstPinProperties*>(ptr);
        if (!props) return 0;

        std::memset(props, 0, sizeof(*props));
        synthyboy_mpc::putBounded (props->label, sizeof(props->label), "Out");
        props->flags = kVstPinIsActive;

        if (opcode == effGetOutputProperties)
        {
            props->flags |= kVstPinIsStereo;
        }

        return 1;
    }

    case effGetSpeakerArrangement:
    {
        // The MPC passes in/out pointers; we fill them
        VstSpeakerArrangement** inArr = reinterpret_cast<VstSpeakerArrangement**>(ptr);
        VstSpeakerArrangement** outArr = reinterpret_cast<VstSpeakerArrangement**>(value);

        // two const objects, made once (the initialisation of a function-local static is thread safe), never written again: the host's threads may all ask
        static const VstSpeakerArrangement emptyArr = [] { VstSpeakerArrangement a; std::memset (&a, 0, sizeof a); a.type = kSpeakerArrEmpty; a.numChannels = 0; return a; }();
        static const VstSpeakerArrangement stereoArr = []
        {
            VstSpeakerArrangement a;
            std::memset (&a, 0, sizeof a);
            a.type = kSpeakerArrStereo;
            a.numChannels = 2;
            for (int i = 0; i < 2; ++i)
                a.speakers[i].type = i;
            return a;
        }();
        if (inArr)
            *inArr = const_cast<VstSpeakerArrangement*> (&emptyArr);
        if (outArr)
            *outArr = const_cast<VstSpeakerArrangement*> (&stereoArr);
        return 1;
    }

    case effSetSpeakerArrangement:
    {
        // The MPC calls this with arrangement info; we accept it
        return 1;
    }

    case effIdle_Deprecated:
    {
        // No idle processing needed
        return 0;
    }

    case effStartProcess:
    {
        if (inst) inst->outputStage.reset();
        return 1;
    }

    case effStopProcess:
    {
        if (inst)
        {
            inst->soundOffRequests.fetch_add (1u, std::memory_order_relaxed);
            inst->eventInbox.stop();   // the audio thread discards queued events from before the host stopped
        }
        return 1;
    }

    case effVendorSpecific:
    {
        // The one vendor call: offline tools (the preset and chunk dump, the load and render tools) ask for synchronous program loads: effSetProgram then applies the whole state, the content
        // included, before it returns, so the state and the audio right after it never depend on a job's timing. index = kVendorSynchronousLoads, value = 0 / 1. The MPC never sends it.
        if (inst && index == synthyboy_mpc::kVendorSynchronousLoads)
        {
            inst->synchronousLoads.store (value != 0, std::memory_order_relaxed);
            return 1;
        }
        return 0;
    }

    default:
        return 0;
    }
}


// ---------------------------------------------------------------------------
// Parameter access (normalized 0..1)
// ---------------------------------------------------------------------------

/** The host's write of a parameter of the engine's table (normalised value): mirror, protection, engine. Also the write a Play proxy makes for the instance it stands for. */
static void writeRealParam (PluginInstance* inst, size_t index, float parameter)
{
    const synthyboy::ParamInfo* info = synthyboy::paramTable() + index;
    float plain = synthyboy::fromNormalised(*info, parameter);
    plain = synthyboy::constrainValue(*info, plain);

    // Avoid redundant engine updates (e.g. parameter 0 toggle at every prepare)
    float oldPlain = inst->paramMirror[index].load(std::memory_order_relaxed);
    {
        // The MPC sets parameter 0 to 1.0 and then back to the value it had READ: the normalised round trip of a plain value is not exact (-12 dB comes back as -11.9999981), so the value written
        // back is the one the parameter had before the toggle: take that one exactly (it equals what the host read), the saved state stays exactly what it was.
        const float undo = inst->paramUndo[index].load (std::memory_order_relaxed);
        if (std::isfinite (undo) && undo != oldPlain && synthyboy::toNormalised (*info, undo) == parameter)
            plain = undo;
    }
    if (plain == oldPlain || synthyboy::toNormalised (*info, oldPlain) == parameter)
        return;
    inst->paramUndo[index].store (oldPlain, std::memory_order_relaxed);

    inst->paramMirror[index].store(plain, std::memory_order_relaxed);
    if (static_cast<int> (index) == inst->voiceControlPower && plain < 0.5f)
        inst->nativeVoice.cancelEdits();
    inst->mixerVisualsDue.store (true, std::memory_order_release);
    if(std::strncmp(info->key,"mod",3)==0)inst->externalMatrix.invalidateIfEnabled();

    // Disarm protection: any parameter write from the host disarms it
    inst->protectedProgram.store (-1, std::memory_order_relaxed);

    // Call engine directly (IEngine::setParamAt is lock-free, any thread; the index is the table position, so no search by id)
    if (inst->engine)
    {
        inst->engine->setParamAt (static_cast<int> (index), plain);
        // two writers of one parameter (the host's thread, the overlay's touch, the display thread, a state) can interleave the mirror and the engine: the last store of the mirror wins in both places
        for (int again = 0; again < 2; ++again)
        {
            const float mirrored = inst->paramMirror[index].load(std::memory_order_relaxed);
            if (mirrored == plain)
                break;
            plain = mirrored;
            inst->engine->setParamAt (static_cast<int> (index), plain);
        }
    }
}

/** True while applyChoiceSelection () forwards a host-list row to pluginSetParameter () on this thread (the FX banks keep such a choice across the tab being left). */
static thread_local bool applyingListChoice = false;

/** The write of internal parameter `index` (the host's own writes arrive through pluginSetParameter, which translates its host index). */
static void setInternalParameter(AEffect* e, VstInt32 index, float parameter)
{
    PluginInstance* inst = getInstance(e);
    if (!inst || index < 0)
        return;
    if (PluginInstance::isReservedParam (index))
    {
        inst->reservedValue.store (parameter >= 0.5f ? 1.0f : 0.0f, std::memory_order_relaxed);   // harmless: nothing reads it
        return;
    }
    inst->displayWake.wake();   // what the host writes (a page's handle, a Q proxy, a selector) is reported back by the display thread: at once, not at the end of its idle period

    // The Mixer Mute / Solo handles in the restore window behave like the engine parameters: a write that equals the desired mixer bit is the host's echo of the saved value (ignored), a
    // different value is the user's own tap: it is applied below and ends the window.
    if (PluginInstance::isNativeUiParam (index) && inst->engine != nullptr && inst->restoreActive())
    {
        const int offset = index - PluginInstance::nativeUiBase();
        if (nativeui::isMixerControlOffset (offset))
        {
            const int idx = offset - nativeui::kMixerControl;
            const bool current = idx < nativeui::mixer::kMute ? inst->mixerBit (idx - nativeui::mixer::kSolo, true)
                                                               : inst->mixerBit (idx - nativeui::mixer::kMute, false);
            if (! std::isfinite (parameter) || (parameter >= 0.5f) == current)
                return;
            const int strip = idx < nativeui::mixer::kMute ? idx - nativeui::mixer::kSolo : idx - nativeui::mixer::kMute;
            if (inst->nativeMixerActive.load (std::memory_order_relaxed) && ! inst->mixerStripEditable (strip))
            {
                inst->mixerHandlesDue.store (true, std::memory_order_release);
                return;
            }
            inst->restoreClose();
        }
    }
    {
        // the restore window (PluginInstance::restoreActive) and the log of play_log.h
        const bool restoring = inst->restoreActive();
        const bool logging = synthyboy_mpc::PlayLog::enabled();
        if (PluginInstance::isNativeUiParam (index))
        {
            if (! restoring)
            {
                const int offset = index - PluginInstance::nativeUiBase();
                if (nativeui::isNativeTextOffset (offset) || nativeui::isMacroTextOffset (offset) || offset == nativeui::kMacroSubpage)
                    return;
                if (offset == nativeui::kTextEditKey)   // a key of the native keyboard: the codes of one tap come twice, the port debounces them
                {
                    inst->nativeTextKeys.post (synthyboy_mpc::textentry::keyOfValue (parameter, nativeui::kTextEditKeys));
                    return;
                }
                if (offset == nativeui::kPlayList)   // a radio Button of the Play page opens one of its lists: the codes of one tap come twice, ChoiceList debounces them; never stored
                {
                    const int code = synthyboy_mpc::nativeui::choicelist::ChoiceList::playCodeOfValue (parameter);
                    if (code != 0)
                        inst->screenListRequested.store (true, std::memory_order_release);
                    inst->playListPort.postPlay (code);
                    return;
                }
                if (nativeui::isChoiceListOffset (offset))   // an opener of a choice list: one tap comes as 1.0 (twice, ChoiceList debounces it) and 0.0 at the end of the gesture; never stored
                {
                    if (parameter > 0.5f)
                    {
                        const int slot = nativeui::choiceListSlotOfOffset (offset);
                        const int handle = nativeui::choicelist::slotHandle (slot);
                        if (handle < 0)
                            return;
                        inst->choiceDiagWrites.fetch_add (1, std::memory_order_relaxed);
                        inst->choiceDiagWriteSlot.store (slot, std::memory_order_relaxed);
                        const bool setup = offset >= nativeui::kChoiceListSetup
                            && offset < nativeui::kChoiceListSetup + nativeui::kChoiceListSetupSlots;
                        const bool keepsEditor = setup || offset >= nativeui::kChoiceListFilterCurve || nativeui::isLfoPickOffset (handle - inst->nativeUiBase());
                        inst->choiceListKeepsEditor.store (keepsEditor, std::memory_order_release);
                        inst->choiceListRequestedAtMs.store (PluginInstance::steadyMs(), std::memory_order_release);
                        inst->choiceSession->post (slot, 0, nativeui::choicelist::kSlots, inst->nativeMixerActive.load (std::memory_order_relaxed) ? 1u : 0u);
                    }
                    return;
                }
                if (offset == nativeui::kChoiceListOpen)   // the plugin's gate
                    return;
                if (offset == nativeui::kListClose)   // the scrim beside the drawer: the open list ends (the display thread and the overlay controller take it)
                {
                    if (parameter > 0.5f)
                        synthyboy_mpc::listend::request();
                    return;
                }
                if (offset == nativeui::kListTitle)
                    return;
                if (nativeui::isTextEditOffset (offset) || nativeui::isTextGateOffset (offset))   // the context, the text and the presence gates are the plugin's to write
                    return;
                if (nativeui::isNoteMaskOffset (offset))
                {
                    const int field = offset - nativeui::kNoteMask;
                    if (field < nativeui::kNoteMaskHandles - 1)   // the gate is read-only
                        inst->nativeNoteMask.post (inst->nativeNoteMask.at (field), parameter);
                    return;
                }
                if (nativeui::isLfoPickOffset (offset))
                {
                    const int field = nativeui::lfopick::handleField (offset - nativeui::kLfoPick);
                    // An explicit NONE leaf must clear a mixed-source selection, although its published index is already zero.
                    const bool explicitNone = applyingListChoice && field == nativeui::lfopick::Source && parameter == 0.0f;
                    if (field >= 0 && std::isfinite (parameter) && (explicitNone || std::fabs (parameter - inst->nativeLfoPick.value (field)) > 1.0e-6f))
                        inst->nativeLfoPick.post (inst->nativeLfoPick.at (field), parameter);
                    return;
                }
                if (nativeui::isFxBandsOffset (offset))
                {
                    if (std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
                        inst->nativeFxBands.post (offset - nativeui::kFxBandLanes, parameter, inst->stateGeneration.load (std::memory_order_acquire));
                    return;
                }
                if (offset == nativeui::kLfoTargetsAction)
                {
                    namespace n = nativeui::lfo;
                    if (parameter > 0.5f && parameter <= 1.0f)
                        inst->nativeLfo.post (n::kAction, static_cast<float> (n::kTargets) / n::kActionLast);
                    return;
                }
                if (offset == nativeui::kFxEditorPower || nativeui::isFxCpuOffset (offset) || offset == nativeui::kOscWaveViewShown)   // the plugin's facts, read-only for the host
                    return;
                if (offset == nativeui::kOscWaveView)
                {
                    if (std::isfinite (parameter))
                        inst->tabViewState[synthyboy_mpc::overlay::IInstanceView::kTabViewWaveView].store (parameter > 0.5f ? 1 : 0, std::memory_order_relaxed);
                    return;
                }
                if (offset == nativeui::kContentUndoRev)
                {
                    if (! std::isfinite (parameter) || ! inst->engine)
                        return;
                    const int targetRev = std::clamp (static_cast<int> (std::lround (parameter * 255.0f)), 0, 255);
                    const int curRev = inst->contentUndo.rev();
                    MPCKIT_LOG ("host-edit", info, "setParameter contentUndoRev instance=%u targetRev=%d curRev=%d norm=%.6f",
                                inst->logId, targetRev, curRev, static_cast<double> (parameter));
                    if (targetRev == curRev && inst->contentUndoWanted.load (std::memory_order_acquire) < 0)
                        return;
                    inst->contentUndoWanted.store (targetRev, std::memory_order_release);   // applied by contentUndoPoll () on the display thread
                    return;
                }
                if (nativeui::isFilterChainMenu (offset))
                {
                    if (! std::isfinite (parameter) || parameter < 0.0f || parameter > 1.0f || inst->nativeFilter.layout() == 0)
                        return;
                    const int choice = static_cast<int> (std::lround (parameter * nativeui::kFilterChainLastChoice));
                    const auto* route = synthyboy::findParamByKey ("filter.routing");
                    if (route != nullptr)
                        inst->uiWrite (static_cast<int> (route - synthyboy::paramTable()), static_cast<float> (choice) / nativeui::kFilterChainLastChoice);
                    return;
                }
                if (nativeui::isMixerStereoOffset (offset)) return;
                if (nativeui::isModDetailControlOffset (offset))
                {
                    const int field = offset - nativeui::kModDetailControl;
                    if (field == nativeui::moddetail::Confirm)
                        return;
                    if (parameter >= 0.5f)
                    {
                        if (field == nativeui::moddetail::Source || field == nativeui::moddetail::Target
                            || field == nativeui::moddetail::AuxSource)
                            inst->screenListRequested.store (true, std::memory_order_release);
                        const auto link = inst->nativeModDetailNavigation.at (field);
                        inst->nativeModDetailNavigation.post (link, parameter);
                    }
                    return;
                }
                if (nativeui::listFlagBit (offset) >= 0)
                    return;   // read-only 0/1 facts of the open list page (nativeui::liststate)
                if (nativeui::isModBoardControlOffset (offset))
                {
                    const int field = nativeui::modBoardField (offset);
                    if (field >= nativeui::modboard::ListGate || field == nativeui::modboard::Gate)
                        return;
                    if (field >= nativeui::modboard::ListRow && parameter < 0.5f)
                        return;
                    if (field == nativeui::modboard::Group && parameter >= 0.5f)
                        inst->screenListRequested.store (true, std::memory_order_release);
                    const auto link = inst->nativeModBoard.at (field);
                    inst->nativeModBoard.post (link, parameter);
                    return;
                }
                if (nativeui::isMixerControlOffset (offset))
                {
                    const int idx = offset - nativeui::kMixerControl;
                    const bool solo = idx < nativeui::mixer::kMute;
                    const int strip = idx - (solo ? nativeui::mixer::kSolo : nativeui::mixer::kMute);
                    if (! std::isfinite (parameter)
                        || (inst->nativeMixerActive.load (std::memory_order_relaxed) && ! inst->mixerStripEditable (strip)))
                    {
                        // Rejected tap: restore the host's Button value without changing the saved masks.
                        inst->mixerHandlesDue.store (true, std::memory_order_release);
                        return;
                    }
                    inst->setMixerBit (strip, solo, parameter >= 0.5f);
                    inst->refreshNativeMixerVisuals (inst->nativeMixerActive.load (std::memory_order_relaxed));
                    inst->mixerVisualsDue.store (true, std::memory_order_release);
                    return;
                }
                if (nativeui::isMixerSoloVisualOffset (offset)
                    || nativeui::isMixerMuteVisualOffset (offset))
                    return;   // read-only presentation
                if (nativeui::isMacroTargetOffset (offset))
                {
                    const auto link = inst->nativeMacroTargets.at (offset - nativeui::kMacroTarget);
                    if (parameter >= 0.5f && inst->nativeMacroTargetPreset.load (std::memory_order_acquire)
                                            == inst->stateGeneration.load (std::memory_order_acquire))
                        inst->nativeMacroTargets.post (link, parameter);
                    return;
                }
                if (nativeui::isModTargetsOffset (offset))
                {
                    namespace n = nativeui::targets;
                    const int field = offset - nativeui::kModTargets;
                    if (field == n::kPrevPage)
                    {
                        // Previous: the skin button writes 1 here; the Page cell takes it as a step down (0), Next writes 1 on the Page handle
                        if (parameter >= 0.5f && inst->nativeModTargets.at (n::Page).cell().target >= 0)
                            inst->nativeModTargets.post (inst->nativeModTargets.at (n::Page), 0.0f, inst->stateGeneration.load (std::memory_order_acquire));
                        return;
                    }
                    const auto link = inst->nativeModTargets.at (field);
                    const auto cell = link.cell();
                    const bool action = field == n::Back || field == n::Add
                        || (field >= n::FirstRow && (field - n::FirstRow) % n::RowFields == n::Remove);
                    if (field < n::kFields && cell.target >= 0 && (! action || parameter >= 0.5f)
                        && std::fabs (parameter - inst->nativeModTargetValue (field, cell)) > 1.0e-6f)
                    {
                        if (field == n::Add)
                            inst->screenListRequested.store (true, std::memory_order_release);
                        inst->nativeModTargets.post (link, parameter, inst->stateGeneration.load (std::memory_order_acquire));
                    }
                    return;
                }
                if (nativeui::isOscDetailPresentationOffset (offset))
                {
                    if (offset == nativeui::kOscRootLoad && parameter >= 0.5f)
                    {
                        const auto load = inst->nativeOscDetail.at (nativeui::oscdetail::kRootLoad);
                        if (load.cell().target >= 0)
                        {
                            inst->screenListRequested.store (true, std::memory_order_release);
                            inst->nativeOscDetail.post (load, parameter, inst->stateGeneration.load (std::memory_order_acquire));
                        }
                    }
                    return;
                }
                if (offset == nativeui::kFilterDualAvailable || nativeui::isPzToolbarOffset (offset))
                {
                    const int slot = nativeui::pzActionSlot (offset);
                    if (slot >= 0 && parameter >= 0.5f && inst->nativePzToolbarPreset.load (std::memory_order_acquire)
                            == inst->stateGeneration.load (std::memory_order_acquire))
                        inst->nativePzActions.post (inst->nativePzActions.at (slot), parameter);
                    return;
                }
                if (offset == nativeui::kMasterScaleInput)
                {
                    int mode = inst->scaleInput.load();
                    if (parameter >= 0.5f && mode == PluginInstance::ScaleInputOff)
                        inst->scaleInput.compare_exchange_strong (mode, PluginInstance::ScaleInputArmed);
                    else if (parameter < 0.5f)
                        while (mode >= PluginInstance::ScaleInputArmed
                               && !inst->scaleInput.compare_exchange_weak (mode, PluginInstance::ScaleInputOff)) {}
                    if (logging)
                        synthyboy_mpc::PlayLog::line ("key-mode input=%.3f state=%d", parameter, inst->scaleInput.load());
                    return;
                }
                if (nativeui::isOscDetailOffset (offset))
                {
                    namespace n = nativeui::oscdetail;
                    const int handle = nativeui::oscDetailHandle (offset);
                    const uint64_t preset = inst->stateGeneration.load (std::memory_order_acquire);
                    if (handle >= n::kMenusBase)
                    {
                        if (std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
                            inst->nativeOscDetail.postMenu (handle - n::kMenusBase, parameter, preset);
                    }
                    else if (handle != n::kView && (handle < n::kKind || handle >= n::kNavigation))
                    {
                        const int detField = PluginInstance::oscDetailField (handle);
                        const auto snapshot = inst->nativeOscDetail.at (detField);
                        const auto cell = snapshot.cell();
                        const bool readOnly = handle < n::kKind && (cell.kind == n::Choice || cell.kind == n::SnapRoot || cell.kind >= n::kFirstMenuKind);   // the Scale radio writes its Data handle
                        const bool legacyPitch = cell.target >= 0 && cell.kind == n::RadioPitchMode
                            && inst->paramMirror[cell.target].load (std::memory_order_relaxed) > 2.0f;
                        if (! readOnly && (legacyPitch || std::fabs (parameter - inst->oscDetailValue (handle, cell)) > 1.0e-6f))
                        {
                            if (cell.kind == n::Action && detField == n::kLoad && parameter >= 0.5f)
                                inst->screenListRequested.store (true, std::memory_order_release);
                            inst->nativeOscDetail.post (snapshot, parameter, preset);
                        }
                    }
                    return;
                }
                if (const int field = PluginInstance::nativeOscSettingField (offset); field >= 0)
                {
                    const auto snapshot = inst->nativeOscSettings.at (field);
                    const auto cell = snapshot.cell();
                    if (inst->nativeOsc.snapshot().powered() && cell.kind == nativeui::osc::SettingsSource
                        && field == nativeui::osc::kSettings + nativeui::osc::AbcSource)
                    {
                        if (inst->nativeOscSettings.postSourceOpener (snapshot, parameter))
                            inst->screenListRequested.store (true, std::memory_order_release);
                        return;
                    }
                    if (inst->nativeOsc.snapshot().powered() && cell.target >= 0
                        && std::fabs (parameter - inst->nativeOscSettingValue (cell)) > 1.0e-6f)
                        inst->nativeOscSettings.post (snapshot, parameter);
                    return;
                }
                if ((offset >= nativeui::kOscAbcTitle && offset < nativeui::kFxHeader)
                    || offset == nativeui::kOscSettingsView || nativeui::isOscWarpEnabledOffset (offset))
                    return;
                if (offset >= nativeui::kPlayOsc && offset < nativeui::kPlayLfoStandardSync)
                {
                    namespace n = nativeui::playoscui;
                    const int handle = offset - nativeui::kPlayOsc;
                    if (handle > 0)
                    {
                        const int source = (handle - 1) / n::kFields + 1;
                        if (source == inst->playSel[0].load (std::memory_order_acquire)
                            && std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
                            inst->nativePlayOsc.post (source, (handle - 1) % n::kFields, parameter,
                                inst->stateGeneration.load (std::memory_order_acquire), inst->playOscSelectionRev.load (std::memory_order_acquire));
                    }
                    return;
                }
                if (offset >= nativeui::kPlayEnvLfo)
                {
                    const int field = PluginInstance::nativePlayEnvLfoField (offset);
                    if (field >= 0 && std::fabs (parameter - inst->nativePlayEnvLfoValue (field)) > 1.0e-6f)
                        inst->nativePlayEnvLfo.post (field, parameter, inst->stateGeneration.load (std::memory_order_acquire),
                                                     inst->playEnvLfoRevision.load (std::memory_order_acquire));
                    return;
                }
                if (offset >= nativeui::kLfoDetail)
                {
                    const int field = nativeui::lfodetail::handleField (offset - nativeui::kLfoDetail);
                    if (field >= 0 && std::fabs (parameter - inst->nativeLfoDetail.value (field)) > 1.0e-6f)
                        inst->nativeLfoDetail.post (inst->nativeLfoDetail.at (field), parameter);
                    return;
                }
                if (offset >= nativeui::kFxChain)
                {
                    if (std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
                    {
                        const auto generation = inst->stateGeneration.load (std::memory_order_acquire);
                        if (applyingListChoice)
                            inst->nativeFxChain.postList (offset - nativeui::kFxChain, parameter, generation);   // the list hid the page: the tab is left and suspended before the page applies it
                        else
                            inst->nativeFxChain.post (offset - nativeui::kFxChain, parameter, generation);
                    }
                    return;
                }
                if (offset >= nativeui::kLfoEditor)
                {
                    namespace n = nativeui::lfoeditor;
                    const int field = offset - nativeui::kLfoEditor - n::kValues;
                    if (field >= 0 && field < n::kCount
                        && std::fabs (parameter - inst->nativeLfoEditor.value (field)) > 1.0e-6f)
                        inst->nativeLfoEditor.post (inst->nativeLfoEditor.at (field), parameter);
                    return;
                }
                if (offset >= nativeui::kFxHeader)
                {
                    namespace h = nativeui::fxheader;
                    const int field = offset - nativeui::kFxHeader;   // ONE retargeted header: the handle is the field
                    if (! std::isfinite (parameter) || field >= h::kFields)
                        return;
                    if (h::State::isChoiceField (field))
                    {
                        // a panel choice (the effect's parameter, or the Compressor BAND): only while the effect is on (the off veil covers the panel)
                        const auto link = inst->nativeFxChoices.at ((field - h::Choice0) / 4);
                        const auto choiceCell = link.cell();
                        if (choiceCell.source >= 0 && choiceCell.target >= 0 && std::strcmp (synthyboy::paramTable()[choiceCell.source].key, "fxfilter.style") == 0)
                        {
                            // the grouped list row is a (model, style) pair: only the list writes it, and a row that keeps the style number still changes the model
                            if (applyingListChoice && inst->nativeFxHeader.state().on())
                                inst->nativeFxChoices.postList (link, parameter);
                            return;
                        }
                        if (inst->nativeFxHeader.state().on() && link.cell().target != -1
                            && std::fabs (parameter - inst->nativeFxChoiceValue (field)) > 1.0e-6f)
                        {
                            if (applyingListChoice)
                                inst->nativeFxChoices.postList (link, parameter);
                            else
                                inst->nativeFxChoices.post (link, parameter);
                        }
                        return;
                    }
                    if (std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
                    {
                        const auto generation = inst->stateGeneration.load (std::memory_order_acquire);
                        if (applyingListChoice)
                            inst->nativeFxHeader.postList (field, parameter, generation);
                        else
                            inst->nativeFxHeader.post (field, parameter, generation);
                    }
                    return;
                }
                if (offset >= nativeui::kOscRoutingBySource)
                {
                    inst->nativeOsc.post (nativeui::osc::kRouting, parameter, offset - nativeui::kOscRoutingBySource + 1);
                    return;
                }
                if (offset >= nativeui::kMasterOutput)
                {
                    namespace m = nativeui::master;
                    const int field = offset - nativeui::kMasterOutput;
                    if (inst->nativeMasterView.load (std::memory_order_relaxed) == m::Main
                        && std::isfinite (parameter))
                    {
                        if (field == m::Limiter && (parameter >= 0.5f) != inst->outputStage.limiter())
                            inst->setOutputLimiter (parameter >= 0.5f);
                        else if (field == m::ClearClip && parameter >= 0.5f)
                        {
                            inst->nativeMasterClearPending.store (true, std::memory_order_relaxed);
                            inst->nativeMasterClearAck.store (true, std::memory_order_relaxed);
                        }
                    }
                    return;
                }
                if (offset >= nativeui::kOscPower)
                {
                    inst->nativeOsc.postPower (offset - nativeui::kOscPower + 1, parameter);
                    return;
                }
                if (offset >= nativeui::kVoiceSequence)
                {
                    if (! inst->voiceControlEnabled()) return;
                    if (applyingListChoice)
                    {
                        inst->nativeVoice.postListChoice (offset - nativeui::kVoiceSequence, parameter);
                        return;
                    }
                    const auto cell = inst->nativeVoice.at (offset - nativeui::kVoiceSequence);
                    if (std::fabs (parameter - inst->nativeVoiceValue (cell.slot, cell.cell())) > 1.0e-6f)
                        inst->nativeVoice.post (cell, parameter);
                    return;
                }
                if (offset >= nativeui::kModNavigation)
                {
                    namespace n = nativeui::mod;
                    const int field = offset - nativeui::kModNavigation;
                    if (inst->nativeModNavigation.suspended())
                        return;   // a left tab: a stale event must not request a list
                    const bool changed = field >= n::Add ? parameter >= 0.5f
                        : std::fabs (parameter - inst->nativeModNavigationValue (field)) > 1.0e-6f;
                    if (changed)
                    {
                        if (field >= n::kHeaderNavigation)
                        {
                            const int rowAction = (field - n::kHeaderNavigation) % n::kRowNavigation;
                            if (rowAction == n::OpenSource || rowAction == n::OpenDestination)
                                inst->screenListRequested.store (true, std::memory_order_release);
                        }
                        inst->nativeModNavigation.post (inst->nativeModNavigation.at (field), parameter);
                    }
                    return;
                }
                if (offset == nativeui::kPlayLfoStandard)
                    return;
                if (offset >= nativeui::kEnvView)
                {
                    if (offset >= nativeui::kEnvFields && std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
                        inst->nativeEnvEditor.post (inst->nativeEnvEditor.at (offset - nativeui::kEnvFields), parameter);
                    return;
                }
                if (offset >= nativeui::kModView)
                {
                    if (offset >= nativeui::kModFields && std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
                        inst->nativeMod.post (inst->nativeMod.at (offset - nativeui::kModFields), parameter);
                    return;
                }
                if (offset == nativeui::kMasterView)
                    return;   // the overlay is the exclusive publisher of the tab's visibility
                if (offset >= nativeui::kOscBase)
                    inst->nativeOsc.post (offset - nativeui::kOscBase, parameter);
                else if (offset >= nativeui::kFilterBase)
                {
                    const int slot = offset - nativeui::kFilterValueBase;
                    if (slot >= 0 && slot < nativeui::FilterSlots && slot != nativeui::FilterModel && slot != nativeui::FilterStyle
                        && std::fabs (parameter - inst->nativeFilterValue (slot)) > 1.0e-6f)
                    {
                        const auto binding = inst->nativeFilter.at (slot);
                        MPCKIT_LOG ("host-edit", info, "setParameter instance=%u index=%d filterSlot=%s target=%d norm=%.9g",
                                    inst->logId, static_cast<int> (index), nativeui::kFilterNames[slot], binding.cell().target,
                                    static_cast<double> (parameter));
                        inst->nativeFilter.post (binding, parameter);
                    }
                }
                else if (offset >= nativeui::kLfoBase)
                {
                    const int field = offset - nativeui::kLfoBase;
                    if (std::fabs (parameter - inst->nativeLfo.value (field)) > 1.0e-6f)
                        inst->nativeLfo.post (field, parameter);
                }
                else if (offset >= nativeui::kFxValueBase)
                {
                    if (offset == nativeui::kFilterStyleMode || (offset == nativeui::kFilterStyleMenu && ! applyingListChoice))
                        return;
                    const auto menu = inst->nativeFilterMenu (offset);
                    if (menu.slot >= 0)
                    {
                        if (std::fabs (parameter - inst->nativeFxValue (menu.cell())) > 1.0e-6f)
                            inst->nativeFilter.post (menu, parameter);
                    }
                    else
                    {
                        const auto snapshot = inst->nativeFxEndpoint (offset);
                        const auto cell = snapshot.cell();
                        if (inst->nativeFxHeader.state().on() && cell.target >= 0
                            && std::fabs (parameter - inst->nativeFxValue (cell)) > 1.0e-6f)
                            inst->nativeFxCells.post (snapshot, parameter);
                    }
                }
            }
            return;
        }
        if (PluginInstance::isQParam (index))
        {
            const int q = index - PluginInstance::qBase();
            const synthyboy_mpc::QRouter::Write w = inst->qBank.hostWrite (q, parameter, restoring || ! inst->qBindingsReady(),
                                                                          [inst] (int t, float v) { inst->qWrite (t, v); });
            if (logging)
            {
                static const char* const kOutcome[] = { "no target", "echo, nothing changed", "ignored (restore or stale Q map)", "written" };
                synthyboy_mpc::PlayLog::line ("setParameter %d (Q %d, real %d) %.9g -> %s", static_cast<int> (index), q + 1, inst->qBank.target (q), static_cast<double> (parameter), kOutcome[static_cast<int> (w)]);
            }
            return;
        }
        if (PluginInstance::isPlayParam (index))
        {
            namespace pl = synthyboy_mpc::play;
            if (PluginInstance::isPlaySelector (index))
            {
                const int g = index - PluginInstance::playBase();
                if (logging)
                    synthyboy_mpc::PlayLog::line ("setParameter %d (Play selector %d) %.9g -> %s", static_cast<int> (index), g, static_cast<double> (parameter), restoring ? "ignored (restore window)" : "taken");
                if (restoring)
                    return;
                // not a sound edit (no protection disarm): which instance the page shows is the player's view, not part of the sound
                inst->playSetSelector (g, pl::selectorInstance (g, parameter));
                return;
            }
            const int p = PluginInstance::playProxyOf (index);
            if (inst->playProxyBlockedByRandomLfo (p))
            {
                if (logging)
                    synthyboy_mpc::PlayLog::line ("setParameter %d (Play proxy %d) -> ignored (standard LFO control)", static_cast<int> (index), p);
                return;
            }
            const int real = inst->playRealOf (p, PluginInstance::PlayProxyAccess::Write);
            if (real < 0)
                return;
            // the proxy IS the real parameter of the selected instance: the same write as the host's own write to that parameter, so the engine sees an ordinary change. The value the host
            // sends back after a report (or the same value again) changes nothing and disarms nothing.
            const float v = std::isfinite (parameter) ? std::min (std::max (parameter, 0.0f), 1.0f) : 0.0f;
            const bool echo = std::fabs (v - inst->playTargetValue (real)) <= PluginInstance::kEchoTolerance;
            if (logging)
                synthyboy_mpc::PlayLog::line ("setParameter %d (Play proxy %d, real %d) %.9g -> %s", static_cast<int> (index), p, real, static_cast<double> (parameter), echo ? "echo, nothing changed" : (restoring ? "ignored (restore window)" : "written"));
            if (echo || restoring)
                return;
            writeRealParam (inst, static_cast<size_t> (real), v);
            inst->playLast[p].store (v, std::memory_order_relaxed);   // the host knows this value: the poll does not report it back
            inst->playMarkRealDue (static_cast<unsigned> (real));
            return;
        }
        if (const int engIdx = synthyboy_mpc::hostmap::internalToEngine (index); engIdx >= 0)
        {
            if (! inst->mixerHostParamEditable (engIdx))
            {
                // Real handles serve native Mixer cells and host automation. Scope the edit gate to the Mixer;
                // keep the stored value and tell the host what its disabled read-only cell must display.
                if (std::isfinite (parameter) && std::fabs (parameter - inst->playTargetValue (engIdx)) > PluginInstance::kEchoTolerance)
                    inst->playMarkRealDue (static_cast<unsigned> (engIdx));
                return;
            }
#if MPCKIT_DEV_LOG
            // A restore may replay the whole table. Keep the default trace scoped to the Filter observation.
            const char* key = synthyboy::paramTable()[engIdx].key;
            if (std::strncmp (key, "filter1.", 8) == 0 || std::strncmp (key, "filter2.", 8) == 0 || std::strcmp (key, "filter.routing") == 0)
                MPCKIT_LOG ("host-edit", info, "setParameter instance=%u index=%d eng=%d key=%s norm=%.9g restoreWindow=%d",
                            inst->logId, static_cast<int> (index), engIdx, key, static_cast<double> (parameter), restoring ? 1 : 0);
#endif
            // a real parameter: in the restore window the value the plugin reports is an echo (the float round trip of a normalised value may differ in the last bit); anything else is an ordinary
            // edit and ends the window
            if (restoring)
            {
                const synthyboy::ParamInfo& info = synthyboy::paramTable()[engIdx];
                const float reported = synthyboy::toNormalised (info, inst->paramMirror[engIdx].load (std::memory_order_relaxed));
                if (std::isfinite (parameter) && std::fabs (parameter - reported) <= PluginInstance::kEchoTolerance)
                {
                    if (logging)
                        synthyboy_mpc::PlayLog::line ("setParameter %d (real %d) %.9g -> echo (restore window), nothing changed", static_cast<int> (index), engIdx, static_cast<double> (parameter));
                    return;
                }
                inst->restoreClose();
            }
            if (logging)
                synthyboy_mpc::PlayLog::line ("setParameter %d (real %d) %.9g -> written", static_cast<int> (index), engIdx, static_cast<double> (parameter));
        }
        else if (logging)
            synthyboy_mpc::PlayLog::line ("setParameter %d (display / pad pressure) %.9g", static_cast<int> (index), static_cast<double> (parameter));
    }
    if (PluginInstance::isPadPressureParam (index))
    {
        // not a sound edit (no protection disarm): the pad setting is independent of the program
        const float v = std::isfinite (parameter) ? std::min (std::max (parameter, 0.0f), 1.0f) : 0.0f;
        if (index == PluginInstance::padPressureBase())
            inst->padPressure.store (v >= 0.5f, std::memory_order_relaxed);
        else
            inst->padPressureAmount.store (v * 100.0f, std::memory_order_relaxed);
        inst->updateEnginePadPressure();
        return;
    }
    const int engIdx = synthyboy_mpc::hostmap::internalToEngine (index);
    if (engIdx < 0 || inst->voiceControlEditBlocked (engIdx))
        return;
    writeRealParam (inst, static_cast<size_t> (engIdx), parameter);
}

// ---------------------------------------------------------------------------
// Native choice lists (native_choice_list.h): the rows of a control, the driver on the display thread
// ---------------------------------------------------------------------------

bool PluginInstance::isWarpTypeParam (int paramIndex) noexcept
{
    if (paramIndex < 0 || paramIndex >= static_cast<int> (synthyboy::paramCount()))
        return false;
    const char* key = synthyboy::paramTable()[paramIndex].key;
    if (key == nullptr || std::strncmp (key, "osc", 3) != 0)
        return false;
    const size_t len = std::strlen (key);
    auto endsWith = [key, len] (const char* suffix) noexcept
    {
        const size_t slen = std::strlen (suffix);
        return len >= slen && std::strcmp (key + len - slen, suffix) == 0;
    };
    return endsWith (".warp.type") || endsWith (".warp2.type");
}

bool PluginInstance::buildWarpItems (int paramIndex, nativeui::choicelist::Items& items, int& current) const
{
    namespace wg = nativeui::warpgroups;
    static_assert (wg::kNumWarpTypes == synthyboy::kNumWarpTypes);
    static_assert (wg::kFirstSpectralWarp == synthyboy::kFirstSpectralWarp);
    if (paramIndex < 0 || paramIndex >= static_cast<int> (synthyboy::paramCount()))
        return false;
    const auto& info = synthyboy::paramTable()[paramIndex];
    if (info.choices == nullptr || info.numChoices != synthyboy::kNumWarpTypes)
        return false;
    int oscType = synthyboy::kOscTypeWavetable;
    if (info.key != nullptr && std::strncmp (info.key, "osc", 3) == 0 && info.key[3] >= '1' && info.key[3] <= '4')
    {
        static const int kOscTypeIdx[4] = {
            synthyboy::findParamIndex (synthyboy::hashKey ("osc1.type")),
            synthyboy::findParamIndex (synthyboy::hashKey ("osc2.type")),
            synthyboy::findParamIndex (synthyboy::hashKey ("osc3.type")),
            synthyboy::findParamIndex (synthyboy::hashKey ("osc4.type")),
        };
        const int typeIdx = kOscTypeIdx[info.key[3] - '1'];
        if (typeIdx >= 0)
            oscType = static_cast<int> (std::lround (paramMirror[typeIdx].load (std::memory_order_relaxed)));
    }
    if (! wg::populateWarpItems (
            items,
            [&] (int idx) { return synthyboy_mpc::ui::shownChoice (info.key, idx, info.choices[idx]); },
            [&] (int idx) { return synthyboy::toNormalised (info, info.min + static_cast<float> (idx)); },
            [&] (int idx)
            {
                // Spectral warps (76..98) only act on the Spectral oscillator (core/include/synthyboy/params.h:128, core/src/param_table.cpp:57).
                if (idx >= synthyboy::kFirstSpectralWarp && oscType != synthyboy::kOscTypeSpectral)
                    return false;
                return true;
            }))
        return false;
    current = std::clamp (static_cast<int> (std::lround (paramMirror[paramIndex].load (std::memory_order_relaxed) - info.min)),
                          0, synthyboy::kNumWarpTypes - 1);
    return true;
}

/** The rows of the control whose Data handle is host parameter `hostIndex` and the row it shows now (`current`). Every name comes from the source the host's display of that handle reads (the engine
    display text, the native handle's effGetParamDisplay branch, the name tables of the domains and picks), and every value is exactly the normalised value the host writes into that handle for the choice
    (its effGetParameterProperties integer range). false: the control lists nothing now (unbound, unavailable or no names); no list opens. Display thread; it reads atomics and snapshots only. */
bool PluginInstance::choiceItems (int hostIndex, nativeui::choicelist::Items& items, int& current, bool fromMixer) const
{
    namespace cl = nativeui::choicelist;
    items.clear();
    current = 0;
    if (fromMixer && ! mixerDestinationEditable (hostIndex))
        return false;
    char name[cl::kNameLen];
    auto title = [&items] (const char* text)
    {
        items.setTitle (text);
        for (char* c = items.title; *c != '\0'; ++c)
            *c = static_cast<char> (std::toupper (static_cast<unsigned char> (*c)));
    };
    auto choiceNames = [&] (const char* const* names, int count, int now)   // index i is the handle's integer i of 0 .. count - 1
    {
        for (int i = 0; i < count; ++i)
            items.add (names[i], count > 1 ? static_cast<float> (i) / static_cast<float> (count - 1) : 0.0f);
        current = std::clamp (now, 0, std::max (0, count - 1));
    };

    // ---- an engine parameter: its stepped choices; the row reads as effGetParamDisplay, the value is the normalised plain value (what getParameter reports for it)
    if (const int engIdx = synthyboy_mpc::hostmap::internalToEngine (hostIndex); engIdx >= 0)
    {
        if (voiceControlEditBlocked (engIdx)) return false;
        if (isWarpTypeParam (engIdx))
            return buildWarpItems (engIdx, items, current);
        const auto& info = synthyboy::paramTable()[engIdx];
        if (info.scale != synthyboy::Scale::stepped || info.choices == nullptr || info.numChoices < 2)
            return false;
        PluginInstance* self = const_cast<PluginInstance*> (this);   // engineParamDisplay only reads the mirror
        for (int i = 0; i < static_cast<int> (info.numChoices) && info.min + static_cast<float> (i) <= info.max; ++i)
        {
            const float plain = info.min + static_cast<float> (i);
            engineParamDisplay (self, engIdx, plain, name, synthyboy_mpc::kParamStrBytes);
            items.add (name, synthyboy::toNormalised (info, plain));
        }
        synthyboy_mpc::shortName (info.name, name, sizeof name, synthyboy_mpc::kParamNameChars);
        title (name);
        current = std::clamp (static_cast<int> (std::lround (paramMirror[engIdx].load (std::memory_order_relaxed) - info.min)), 0, std::max (0, items.count - 1));
        return items.count > 0;
    }
    if (! isNativeUiParam (hostIndex))
        return false;
    const int offset = hostIndex - nativeUiBase();

    // ---- the list of a bound cell (FX domain, panel choice): the choices of its parameter, names as effGetParamDisplay shows them
    const auto cellChoices = [&] (const nativeui::FxCell& cell) -> bool
    {
        if (cell.target < 0 || cell.source < 0)
            return false;
        const auto& source = synthyboy::paramTable()[cell.source];
        const float plainNow = synthyboy::fromNormalised (source, qReadNorm (cell.target));
        const int model = nativeui::fxStyleModel (cell.kind);
        if (model >= 0)
        {
            const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (model, synthyboy::filters::filterModelStyleNames (model));
            const int n = synthyboy::filters::filterModelStyleCount (model);
            if (names == nullptr || n < 2)
                return false;
            choiceNames (names, n, static_cast<int> (std::lround (plainNow)));
        }
        else
        {
            if (source.choices == nullptr || source.numChoices < 2)
                return false;
            // effGetParamDisplay names choice lround (plain) with choices[lround (plain)], and the handle's integer range is the source's min .. max
            for (int i = 0; i < static_cast<int> (source.numChoices); ++i)
                if (static_cast<float> (i) >= source.min && static_cast<float> (i) <= source.max)
                    items.add (synthyboy_mpc::ui::shownChoice (source.key, i, source.choices[i]), synthyboy::toNormalised (source, static_cast<float> (i)));
            current = std::clamp (static_cast<int> (std::lround (plainNow - source.min)), 0, std::max (0, items.count - 1));
        }
        const char* label = synthyboy_mpc::ui::shownLabel (source.key);
        if (label != nullptr)
            title (label);
        else
        {
            synthyboy_mpc::shortName (source.name, name, sizeof name, synthyboy_mpc::kParamNameChars);
            title (name);
        }
        return items.count > 0;
    };

    // ---- FX header Rack selector (MAIN, BUS 1, BUS 2, and splitter bands for instance 0 non-splitters); a bypassed effect can be moved too
    if (offset == nativeui::kFxHeader + nativeui::fxheader::Rack)
    {
        const auto state = nativeFxHeader.state();
        if (! state.hasSelection || state.layout == nativeui::fxheader::Hidden)
            return false;
        const int n = state.rackCount();
        for (int r = 0; r < n; ++r)
            items.add (synthyboy_mpc::ui::fxl::rackName (r), static_cast<float> (r) / (n - 1));
        current = std::clamp (state.rack, 0, n - 1);
        title ("RACK");
        return items.count > 0;
    }

    // ---- the four panel choices of the selected effect (Choice0..3): the effect's own parameter, or the Compressor BAND (view-local: LOW / MID / HIGH, the bands the splitter mode permits)
    if (offset >= nativeui::kFxHeader && offset < nativeui::kFxHeader + nativeui::fxheader::kFields
        && nativeui::fxheader::State::isChoiceField (offset - nativeui::kFxHeader))
    {
        const int index = (offset - nativeui::kFxHeader - nativeui::fxheader::Choice0) / 4;
        const auto state = nativeFxHeader.state();
        const auto cell = nativeFxChoices.at (index).cell();   // setParameter drops a choice write while the effect is off
        if (cell.target < 0 || ! state.on())
            return false;
        if (cell.target == nativeui::FxChoiceBank::kBandSentinel)
        {
            constexpr const char* bands[] { "LOW", "MID", "HIGH" };
            for (int band = 0; band < 3; ++band)
                if (state.permitsBand (band))
                    items.add (bands[band], static_cast<float> (band) / 2.0f);
            current = 0;
            for (int i = 0; i < items.count; ++i)
                if (std::fabs (items.values[i] - static_cast<float> (std::clamp (state.band, 0, 2)) / 2.0f) < 1.0e-6f)
                    current = i;
            char label[sizeof (nativeui::ChoiceSlot::label)];
            nativeFxChoices.label (index, label, sizeof label);
            title (label[0] != '\0' ? label : "BAND");
            return items.count > 0;
        }
        if (cell.source >= 0 && std::strcmp (synthyboy::paramTable()[cell.source].key, "fxfilter.style") == 0 && nativeui::fxStyleModel (cell.kind) >= 0)
        {
            // the grouped list of the FX filter, as on the Filter tab: the model is the group, its styles are the rows; the chosen row writes both (the overlay decodes it)
            const auto* modelInfo = synthyboy::findParamByKey ("fxfilter.model");
            if (modelInfo == nullptr || modelInfo->choices == nullptr || static_cast<int> (modelInfo->numChoices) < nativeui::filterstyles::kModels)
                return false;
            const int model = nativeui::fxStyleModel (cell.kind);
            const int style = static_cast<int> (std::lround (synthyboy::fromNormalised (synthyboy::paramTable()[cell.source], qReadNorm (cell.target))));
            current = nativeui::filterstyles::populate (
                items, model, std::clamp (style, 0, std::max (0, synthyboy::filters::filterModelStyleCount (model) - 1)),
                [&] (int m) { return synthyboy_mpc::ui::shownChoice (modelInfo->key, m, modelInfo->choices[m]); },
                [&] (int m, int s) { return synthyboy_mpc::ui::shownFilterStyleNames (m, synthyboy::filters::filterModelStyleNames (m))[s]; });
            title ("FILTER");
            return items.count > 0 && current >= 0;
        }
        return cellChoices (cell);
    }

    // ---- FX chain + ADD effect menu (effects and splitters currently offered by the chain)
    if (offset == nativeui::kFxChain + nativeui::fxchain::Menu)
    {
        namespace c = nativeui::fxchain;
        namespace fx = synthyboy_mpc::ui::fxl;
        if (nativeFxChain.at (c::Menu).cell().target < 0)
            return false;
        const uint32_t offered = nativeFxChain.offered();
        for (int k = 1; k <= c::kTypes; ++k)
            if ((offered & (1u << (k - 1))) != 0)
                items.add (fx::layoutOf (k).name, static_cast<float> (k) / c::kTypes);
        current = -1;
        items.hasCurrent = false;   // a command list: no row is current, neither on open nor after a tap (every row stays in the regular weight)
        title ("ADD EFFECT");
        return items.count > 0;
    }

    // ---- Filter chain routing (Parallel, F1 to F2, F2 to F1)
    if (nativeui::isFilterChainMenu (offset))
    {
        if (nativeFilter.layout() == 0)
            return false;
        choiceNames (nativeui::kFilterChainNames, nativeui::kFilterChainRoutes, filterRoutingChoice());
        title ("FILTER CHAIN");
        return true;
    }

    // ---- the standalone LFO / RND page choice fields (WAVEFORM, STYLE, DIVISION, MODE, DIRECTION)
    if (offset >= nativeui::kLfoBase && offset < nativeui::kFilterBase)
    {
        namespace n = nativeui::lfo;
        const int field = offset - nativeui::kLfoBase;
        const uint64_t active = nativeLfo.publication();
        if (active == 0 || (active & n::bit (field)) == 0)
            return false;
        const auto* info = PluginInstance::nativeLfoInfo (field);
        if (info == nullptr || info->choices == nullptr || info->numChoices < 2)
            return false;
        for (int i = 0; i < info->numChoices && info->min + static_cast<float> (i) <= info->max; ++i)
        {
            const char* row = (field == n::kShape && i == n::kShapeLast) ? "Drawn" : info->choices[i];
            const float norm = synthyboy::toNormalised (*info, info->min + static_cast<float> (i));
            if (field == n::kDivision)
            {
                char label[32];
                std::snprintf (label, sizeof label, "%s%s", row, n::divisionVariantSuffix (nativeLfo.value (n::kSync), i));
                items.add (label, norm);
            }
            else
                items.add (row, norm);
        }
        const float plain = synthyboy::fromNormalised (*info, nativeLfo.value (field));
        current = std::clamp (static_cast<int> (std::lround (plain - info->min)), 0, std::max (0, items.count - 1));
        title (field == n::kShape ? "WAVEFORM"
             : field == n::kStyle ? "STYLE"
             : field == n::kDivision ? "DIVISION"
             : field == n::kDirection ? "DIRECTION" : "MODE");
        return items.count > 0;
    }

    if (offset >= nativeui::kFilterValueBase + nativeui::FilterPoint && offset <= nativeui::kFilterValueBase + nativeui::FilterGridY)
    {
        const int slot = offset - nativeui::kFilterValueBase;
        const int field = slot - nativeui::FilterPoint;
        const auto link = nativeFilter.at (slot);
        if (link.cell().target < 0)
            return false;
        const auto domain = synthyboy_mpc::ui::scurve::kNumericDomains[field];
        const float active = nativeFilterCurve[nativeui::kFilterCurveFields + field].load (std::memory_order_relaxed);
        const int points = static_cast<int> (nativeFilterCurve[nativeui::kFilterCurvePointCount].load (std::memory_order_relaxed));
        float first = static_cast<float> (domain.min), last = static_cast<float> (domain.max);
        if (slot == nativeui::FilterPoint)
            last = static_cast<float> (points);
        else if (slot == nativeui::FilterX)
        {
            first = nativeFilterCurve[nativeui::kFilterCurveXMin].load (std::memory_order_relaxed);
            last = nativeFilterCurve[nativeui::kFilterCurveXMax].load (std::memory_order_relaxed);
        }
        else if (slot == nativeui::FilterCurve && link.cell().source >= points)
            first = last = active;
        if (points < synthyboy_mpc::ui::scurve::kMinPoints)
            return false;
        if (first > last)
            first = last = active;

        title (nativeui::kFilterNames[slot]);
        items.binding = link.link;
        current = static_cast<int> (std::lround ((active - first) / domain.step));
        for (float value = first; value <= last; value += domain.step)
        {
            std::snprintf (name, sizeof name, slot == nativeui::FilterCurve ? "%.2f" : slot == nativeui::FilterY ? "%.0f%%" : "%.0f",
                           static_cast<double> (value));
            items.add (name, (value - domain.min) / (domain.max - domain.min));
        }
        current = std::clamp (current, 0, items.count - 1);
        return true;
    }

    if (offset == nativeui::kFilterStyleMenu)
    {
        // one dropdown for the filter: the model is the group, the styles of the model are its rows (the chosen row writes both, applyChoiceSelection)
        const auto menu = nativeFilterMenu (offset);
        const auto modelCell = nativeFilter.at (nativeui::FilterModel).cell();
        if (menu.cell().target < 0 || modelCell.target < 0 || modelCell.source < 0 || menu.cell().source < 0)
            return false;
        const auto& modelInfo = synthyboy::paramTable()[modelCell.source];
        if (modelInfo.choices == nullptr || static_cast<int> (modelInfo.numChoices) < nativeui::filterstyles::kModels)
            return false;
        items.binding = menu.link;
        const int model = std::clamp (static_cast<int> (std::lround (synthyboy::fromNormalised (modelInfo, qReadNorm (modelCell.target)))), 0, nativeui::filterstyles::kModels - 1);
        const int style = static_cast<int> (std::lround (synthyboy::fromNormalised (synthyboy::paramTable()[menu.cell().source], qReadNorm (menu.cell().target))));
        current = nativeui::filterstyles::populate (
            items, model, std::clamp (style, 0, std::max (0, synthyboy::filters::filterModelStyleCount (model) - 1)),
            [&] (int m) { return synthyboy_mpc::ui::shownChoice (modelInfo.key, m, modelInfo.choices[m]); },
            [&] (int m, int s) { return synthyboy_mpc::ui::shownFilterStyleNames (m, synthyboy::filters::filterModelStyleNames (m))[s]; });
        title ("FILTER");
        return items.count > 0 && current >= 0;
    }
    if (offset == nativeui::kFxDomainBase + nativeui::kFxModel)
    {
        const auto menu = nativeFilterMenu (offset);
        items.binding = menu.link;
        return cellChoices (menu.cell());
    }

    // ---- the group choices of the Mod page header (bound only in their filter mode); the host shows the skin's names (kModSourceGroupNames / kModDestinationGroupNames)
    if (offset == nativeui::kModNavigation + nativeui::mod::SourceGroup || offset == nativeui::kModNavigation + nativeui::mod::DestinationGroup)
    {
        const bool sources = offset == nativeui::kModNavigation + nativeui::mod::SourceGroup;
        if (nativeModNavigation.at (offset - nativeui::kModNavigation).cell().target < 0)
            return false;
        static_assert (std::size (cl::kModSourceGroupNames) == nativeui::mod::kLastSourceGroup + 1);
        static_assert (std::size (cl::kModDestinationGroupNames) == nativeui::mod::kLastDestinationGroup + 1);
        if (sources)
            choiceNames (cl::kModSourceGroupNames, nativeui::mod::kLastSourceGroup + 1, nativeModSourceGroup.load (std::memory_order_relaxed));
        else
            choiceNames (cl::kModDestinationGroupNames, nativeui::mod::kLastDestinationGroup + 1, nativeModDestinationGroup.load (std::memory_order_relaxed));
        title (sources ? "Source group" : "Target module");
        return true;
    }

    // ---- the Voice page: the row list and the step of the sequence ("STEP n" as effGetParamDisplay writes it)
    if (offset == nativeui::kVoiceSequence + nativeui::voice::kRow || offset == nativeui::kVoiceSequence + nativeui::voice::kStep)
    {
        namespace n = nativeui::voice;
        if (! voiceControlEnabled()) return false;
        const int field = offset - nativeui::kVoiceSequence;
        const auto cell = nativeVoice.displayCell (field);
        if (cell.target < 0)
            return false;
        if (field == n::kRow)
            choiceNames (n::kRowNames, n::kRows, cell.target);
        else
        {
            for (int step = 0; step < n::kSteps; ++step)
            {
                std::snprintf (name, sizeof name, "STEP %d", step + 1);
                items.add (name, static_cast<float> (step) / (n::kSteps - 1));
            }
            current = std::clamp (cell.target, 0, n::kSteps - 1);
        }
        title (field == n::kRow ? "Row" : "Step");
        return true;
    }

    // ---- the routing of one source on the Osc pages (shown only while that source is on screen): the seven destinations
    if (offset >= nativeui::kOscRoutingBySource && offset < nativeui::kOscRoutingBySource + nativeui::osc::kLastSource)
    {
        namespace n = nativeui::osc;
        const auto state = nativeOsc.snapshot();
        if (! state.displaysSource (offset - nativeui::kOscRoutingBySource + 1))
            return false;
        choiceNames (n::kDestinationNames, n::kLastRoute + 1, state.destination());
        title ("Routing");
        return true;
    }

    // ---- the MODE of the LFO shape editor: the names of lfo1.sync_type as effGetParamDisplay formats them
    if (offset == nativeui::kLfoEditor + nativeui::lfoeditor::kValues + nativeui::lfoeditor::kMode)
    {
        namespace n = nativeui::lfoeditor;
        const auto* mode = synthyboy::findParamByKey ("lfo1.sync_type");
        if (mode == nullptr || nativeLfoEditor.at (n::kMode).cell().target < 0)
            return false;
        const auto range = n::rangeOf (n::kMode, 0, false);
        for (int i = range.min; i <= range.max; ++i)
        {
            synthyboy_mpc::overlay::uibind::formatValue (*mode, static_cast<float> (i), name, synthyboy_mpc::kParamStrBytes);
            items.add (name, range.encode (i));
        }
        current = static_cast<int> (range.decode (nativeLfoEditor.value (n::kMode))) - range.min;
        title ("Mode");
        return true;
    }

    // ---- MODULATE of a point modulation: TIME / LEVEL / CURVE (bound while points are selected)
    if (offset == nativeui::kLfoDetail + nativeui::lfodetail::fieldHandle (nativeui::lfodetail::Target))
    {
        namespace n = nativeui::lfodetail;
        if (nativeLfoDetail.at (n::Target).cell().target < 0)
            return false;
        const auto range = n::rangeOf (n::Target);
        for (int i = range.min; i <= range.max; ++i)
            items.add (n::kPointTargets[i], range.encode (i));
        current = static_cast<int> (range.decode (nativeLfoDetail.value (n::Target))) - range.min;
        title ("Modulate");
        return true;
    }

    // ---- the standalone Osc main-page header and settings (TYPE / WAVEFORM / KIND / SOUND / WARP): open the bound engine parameter's list while powered
    if (const int field = nativeOscSettingField (offset); field >= 0)
    {
        const auto cell = nativeOscSettings.at (field).cell();
        if (cell.target < 0 || ! nativeOsc.snapshot().powered())
            return false;
        const int layout = nativeOscSettings.layout();
        if (layout >= nativeui::osc::SettingsWavetable)
        {
            if (field == nativeui::osc::kSettings + nativeui::osc::AbcUnisonCount)
            {
                const auto& info = synthyboy::paramTable()[cell.target];
                const int minimum = static_cast<int> (info.min);
                const int maximum = static_cast<int> (info.max);
                const int active = static_cast<int> (std::lround (paramMirror[cell.target].load (std::memory_order_relaxed)));
                for (int count = minimum; count <= maximum; ++count)
                {
                    char label[16] {};
                    std::snprintf (label, sizeof (label), "%d", count);
                    items.add (label, synthyboy::toNormalised (info, static_cast<float> (count)));
                }
                current = active - minimum;
                title ("VOICES");
                return true;
            }
            if (isWarpTypeParam (cell.target))
                return buildWarpItems (cell.target, items, current);
            if (field == nativeui::osc::kSettings + nativeui::osc::AbcType && cell.kind == nativeui::osc::SettingsType)
            {
                const auto& info = synthyboy::paramTable()[cell.target];
                constexpr int kTypes = static_cast<int> (std::size (nativeui::osc::kTypeChoices));
                if (info.choices == nullptr || info.numChoices != kTypes)
                    return false;
                const int raw = static_cast<int> (std::lround (paramMirror[cell.target].load (std::memory_order_relaxed)));
                for (int i = 0; i < kTypes; ++i)
                {
                    const int choice = nativeui::osc::kTypeChoices[i];
                    items.add (synthyboy_mpc::ui::shownChoice (info.key, choice, info.choices[choice]), static_cast<float> (i) / (kTypes - 1));
                    if (choice == raw)
                        current = i;
                }
                title ("TYPE");
                return true;
            }
            return false;
        }
        if (layout == nativeui::osc::SettingsNoise && field == nativeui::osc::kSubSettings + 1)
        {
            const auto& info = synthyboy::paramTable()[cell.target];
            if (info.choices == nullptr || info.numChoices < 2)
                return false;
            for (int i = 0; i < static_cast<int> (info.numChoices) && info.min + static_cast<float> (i) <= info.max; ++i)
                items.add (synthyboy_mpc::ui::shownChoice (info.key, i, info.choices[i]), synthyboy::toNormalised (info, info.min + static_cast<float> (i)));
            current = std::clamp (static_cast<int> (std::lround (paramMirror[cell.target].load (std::memory_order_relaxed) - info.min)), 0, std::max (0, items.count - 1));
            title ("SOUND");
            return items.count > 0;
        }
        return false;
    }

    // ---- a menu or selector of the oscillator detail / setup page: the choices of the engine parameter bound to it (ui::shownChoice, as effGetParamDisplay)
    if (nativeui::isOscDetailOffset (offset))
    {
        namespace n = nativeui::oscdetail;
        const int detailHandle = nativeui::oscDetailHandle (offset);
        if (detailHandle >= n::kMenusBase || (detailHandle >= n::kValue && detailHandle < n::kKind))
        {
            const auto cell = oscDetailListCell (detailHandle);
            if (detailHandle < n::kMenusBase && cell.kind != n::Choice && cell.kind != n::SnapRoot && cell.kind != n::SnapScale)
                return false;
            if (cell.target < 0 || cell.kind == n::Action || cell.kind == n::Semitone || cell.kind == n::Snap || cell.kind == n::Phase)
                return false;
            if (cell.kind == n::SnapRoot)
            {
                for (int i = 0; i < 12; ++i)
                    items.add (n::snap::kRootNames[i], static_cast<float> (i) / 11.0f);
                current = std::clamp (cell.source, 0, 11);
                title ("ROOT");
                return true;
            }
            if (cell.kind == n::SnapScale)
            {
                for (int i = 0; i < n::snap::kScales; ++i)
                    items.add (n::snap::kScaleNames[i], static_cast<float> (i) / static_cast<float> (n::snap::kScales - 1));
                current = std::clamp (cell.source, 0, n::snap::kScales - 1);
                title ("SCALE");
                return true;
            }
            if (isWarpTypeParam (cell.target))
                return buildWarpItems (cell.target, items, current);
            const auto& info = synthyboy::paramTable()[cell.target];
            if (info.choices == nullptr || info.numChoices < 2)
                return false;
            for (int i = 0; i < static_cast<int> (info.numChoices) && info.min + static_cast<float> (i) <= info.max; ++i)
                items.add (synthyboy_mpc::ui::shownChoice (info.key, i, info.choices[i]), synthyboy::toNormalised (info, info.min + static_cast<float> (i)));
            current = std::clamp (static_cast<int> (std::lround (paramMirror[cell.target].load (std::memory_order_relaxed) - info.min)), 0, std::max (0, items.count - 1));
            synthyboy_mpc::shortName (info.name, name, sizeof name, synthyboy_mpc::kParamNameChars);
            title (name);
            return items.count > 0;
        }
    }

    // LFO and RND share the destination hierarchy. Group rows only navigate;
    // a leaf carries the matrix destination number to the armed editor.
    if (nativeui::isLfoPickOffset (offset))
    {
        namespace n = nativeui::lfopick;
        namespace ub = synthyboy_mpc::overlay::uibind;
        const int field = n::handleField (offset - nativeui::kLfoPick);
        const auto link = nativeLfoPick.at (field);
        if (link.cell().target < 0)
            return false;
        const int last = ub::lfoPickLast (field);
        const auto range = n::rangeOf (last);
        items.binding = link.link;
        items.hasCurrent = field == n::Source && nativeLfoDetail.display().point != nativeui::lfodetail::MixedSources;
        current = items.hasCurrent ? static_cast<int> (range.decode (nativeLfoPick.value (field))) : -1;
        const auto snapshot = std::atomic_load (&overlayContent);
        synthyboy_mpc::overlay::MacroNames macros;
        macros.load (snapshot ? snapshot->state.get() : nullptr);
        const synthyboy_mpc::overlay::NamesScope scope (macros);
        if (field != n::Target)
        {
            title (field == n::Source ? "Source" : "Add source");
            if (field == n::Source)
                items.add ("NONE", range.encode (0));
            for (int i = 1; i <= last; ++i)
                items.add (synthyboy_mpc::overlay::ModUi::sourceName (i), range.encode (i));
            return items.count > 0;
        }

        title ("Add target");
        const auto& dest = ub::DestIndex::get();
        for (size_t group = 0; group < dest.groups.size(); ++group)
        {
            const int first = items.count;
            for (const int choice : dest.choices[group])
                if (! items.add (synthyboy_mpc::overlay::ModUi::destName (choice), range.encode (choice)))
                    return false;
            if (! items.addGroupRange (dest.groups[group].c_str(), first, items.count))
                return false;
        }
        return items.count > 0;
    }

    return false;
}

/** Publishes the page of the open list into the modulation picker's list cells exactly as nativeui::choicelist::ChoiceList::publish does (the names first, then the cells: rows with kChoiceBias + index, their gates, BACK,
    PREVIOUS, NEXT, GROUPS / back arrow, the list gate and the title, all with a fresh identity per page so the host reads the names again). Display thread, under choiceListMutex. */
void PluginInstance::choiceListPublish() noexcept
{
    const auto preset = stateGeneration.load (std::memory_order_acquire);
    if (nativeModBoardPreset.load (std::memory_order_relaxed) != preset)
        nativeModBoard.invalidate();
    choiceSession->publishSession (
        [this] (const nativeui::nativetext::ListPage* p) { if (p != nullptr) nativeListText.set (*p); else nativeListText.clear(); },
        [this] (const nativeui::liststate::State& s) { publishListState (s); },
        [this] (int gate, const nativeui::FxCell* f) { nativeModBoard.publish (gate, f); });
    nativeModBoardPreset.store (preset, std::memory_order_release);
    nativeModBoardDue.store (true, std::memory_order_release);
}

/** Closes the open list: the gate goes to 0 and the cells go back to layout 0 with no names, so the overlay pages publish theirs again. Display thread, under choiceListMutex. */
void PluginInstance::choiceListClose (int reason) noexcept
{
    MPCKIT_LOG ("ui", info, "list close reason=%s seen=%d", synthyboy_mpc::listcontainer::kReasonNames[std::clamp (reason, 0, 6)], choiceListWatch.popupSeen ? 1 : 0);
    choiceDiagCloseReason.store (reason, std::memory_order_release);
    choiceListWatch = {};
    choiceListOpen.store (false, std::memory_order_release);
    choiceSession->closeAndHide (
        [this] (const nativeui::nativetext::ListPage*) { nativeListText.clear(); },
        [this] (const nativeui::liststate::State& s) { publishListState (s); },
        [this] (int gate, const nativeui::FxCell* f) { nativeModBoard.publish (gate, f); });
    nativeModBoardDue.store (true, std::memory_order_release);
}

/** The driver of the native choice lists, on the display thread (a display.add step before "Native UI", which reports the cells and then the gate). It works with the overlay off: it needs only the
    host's writes and this thread.
    - Closes the open list when the state changed (a program, a chunk: stateGeneration), when the overlay identified another page of this instance or another instance's page (nativeScreen,
      IInstance::nativeScreenShown; without the overlay nothing tells the page and the list stays until a row, BACK or a new opener), or when the control no longer lists the same rows.
    - Takes the latest opener (a new one replaces an open list), builds its rows (choiceItems) and opens on the page of the current row; a control that lists nothing opens nothing.
    - Takes one gesture of the list cells: a row applies its value and closes, BACK closes, PREVIOUS / NEXT page, GROUPS does nothing.
    A row is applied via applyChoiceSelection: standalone Osc A/B/C setting (the TYPE row mapped to its engine value) and Osc Detail menu handles write their bound engine target directly (uiWrite) and mark the bank report due (so opening Choice List or disabling the overlay cannot drop the choice); engine parameters and other handles go through pluginSetParameter + uiDirty. */
void PluginInstance::applyChoiceSelection (AEffect* e, int handle, float chosen, bool fromMixer)
{
    if (fromMixer && ! mixerDestinationEditable (handle))
        return; // a popup leaf may be queued when its generator powers off
    if (isNativeUiParam (handle))
    {
        const int offset = handle - nativeUiBase();
        if (offset == nativeui::kFilterStyleMenu)
        {
            // the grouped filter list: the row is a (model, style) pair, both engine parameters are written together
            const auto modelCell = nativeFilter.at (nativeui::FilterModel).cell();
            const auto styleCell = nativeFilter.at (nativeui::FilterStyle).cell();
            int model = 0, style = 0;
            if (modelCell.target >= 0 && styleCell.target >= 0 && nativeui::filterstyles::decode (chosen, model, style))
            {
                uiWrite (modelCell.target, synthyboy::toNormalised (synthyboy::paramTable()[modelCell.source], static_cast<float> (model)));
                uiWrite (styleCell.target, synthyboy::toNormalised (synthyboy::paramTable()[styleCell.source], static_cast<float> (style)));
            }
            return;
        }
        if (offset >= nativeui::kFilterValueBase + nativeui::FilterPoint && offset <= nativeui::kFilterValueBase + nativeui::FilterGridY)
        {
            // The picker already rechecked the open list's binding. It can apply while the host drawer owns focus.
            const auto link = nativeFilter.at (offset - nativeui::kFilterValueBase);
            if (link.cell().target >= 0)
                nativeFilter.storePendingUnreported (link, chosen);
            return;
        }
        if (const int field = nativeOscSettingField (offset); field >= 0)
        {
            const auto cell = nativeOscSettings.at (field).cell();
            if (cell.target >= 0 && nativeOsc.snapshot().powered()
                && cell.kind != nativeui::osc::SettingsSource && cell.kind != nativeui::osc::SettingsAction
                && cell.kind != nativeui::osc::SettingsOctave)
            {
                if (cell.kind == nativeui::osc::SettingsType)
                {
                    // the TYPE rows carry the picture index i / (n - 1) (kTypeChoices order, n = its size: six with the Sub), the engine value is kTypeChoices[i]; the page reads the type parameter on every update and switches its layout.
                    // A post into the settings bank would wait for that page update, which does not run while the host list hides the page markers, and the pending edit expires when the page republishes.
                    const auto& info = synthyboy::paramTable()[cell.target];
                    constexpr int lastType = static_cast<int> (std::size (nativeui::osc::kTypeChoices)) - 1;
                    const int picture = std::clamp (static_cast<int> (std::lround (chosen * static_cast<float> (lastType))), 0, lastType);
                    chosen = synthyboy::toNormalised (info, static_cast<float> (nativeui::osc::kTypeChoices[picture]));
                }
                uiWrite (cell.target, chosen);
                preparedOscSettingsDue.store (true, std::memory_order_release);
                return;
            }
        }
        if (nativeui::isOscDetailOffset (offset))
        {
            namespace n = nativeui::oscdetail;
            const int detailHandle = nativeui::oscDetailHandle (offset);
            if (detailHandle >= n::kMenusBase || (detailHandle >= n::kValue && detailHandle < n::kKind))
            {
                const auto cell = oscDetailListCell (detailHandle);
                if (cell.target >= 0 && (cell.kind == n::SnapRoot || cell.kind == n::SnapScale))
                {
                    const int field = PluginInstance::oscDetailField (detailHandle);
                    nativeOscDetail.post (nativeOscDetail.at (field), chosen, stateGeneration.load (std::memory_order_acquire));
                    return;
                }
                if (cell.target >= 0 && (cell.kind == n::Choice || cell.kind >= n::kFirstMenuKind))
                {
                    uiWrite (cell.target, chosen);
                    preparedOscDetailDue.store (true, std::memory_order_release);
                    return;
                }
            }
        }
    }
    applyingListChoice = true;
    setInternalParameter (e, handle, chosen);
    applyingListChoice = false;
    if (const int engIdx = synthyboy_mpc::hostmap::internalToEngine (handle); engIdx >= 0)
        uiDirty[engIdx >> 6].fetch_or (uint64_t { 1 } << (engIdx & 63), std::memory_order_release);   // the host learns the engine write (uiPoll)
}

void PluginInstance::choiceListPoll (AEffect* e, double nowMsOverride)
{
    namespace cl = nativeui::choicelist;
    namespace nb = nativeui::modboard;
    auto& session = *choiceSession;
    const synthyboy_mpc::listcontainer::ListContainer& container = synthyboy_mpc::listcontainer::ListContainer::current();
    const double now = nowMsOverride >= 0.0 ? nowMsOverride : steadyMs();
    const uint64_t preset = stateGeneration.load (std::memory_order_acquire);
    const int screen = nativeScreen.load (std::memory_order_acquire);
    // The tap that opens a list (and the tap on a row) is a write of the host's own button, and the host puts its "*" after the preset name for it. The plugin shows no modified mark by design:
    // the host drops its "*" when it reads the program name again, so that is asked once at each edge of a list, after the writes of the tap are over.
    {
        const bool listUp = choiceListOpen.load (std::memory_order_acquire) || nativeModBoard.layout() == 2;
        if (listUp != nativeListWasUp)
        {
            nativeListWasUp = listUp;
            nativeListRefreshAtMs = now + cl::kDebounceMs;
        }
        if (nativeListRefreshAtMs >= 0.0 && now >= nativeListRefreshAtMs)
        {
            nativeListRefreshAtMs = -1.0;
            programNameRefreshDue.store (true, std::memory_order_release);
        }
    }
    // "List Close" written by the host (a tap beside the drawer), a leaf row of a view-owned list or the overlay controller (the tab changed) ends an open session here, the display thread; the count is taken at every poll, open list or not
    const bool reporting = nativeOverlayReporting.load (std::memory_order_acquire);
    if (container.takeEnd (listEndSeen) && session.isOpen())
    {
        const std::lock_guard<std::mutex> owner (choiceListMutex);
        choiceListClose (kClosePlugin);
    }
    if (session.isOpen())
    {
        if (choiceListScreen < 0 && screen >= 0)
            choiceListScreen = screen;   // opened before the overlay identified the page: the first page it identifies is the list's
        int closeReason = kCloseNone;
        if (preset != choiceListPreset)
            closeReason = kClosePreset;
        else if (screen == -2 || (choiceListScreen >= 0 && screen >= 0 && screen != choiceListScreen))
            closeReason = kCloseScreen;
        else if (choiceListFromMixer && ! mixerDestinationEditable (cl::slotHandle (session.slot())))
            closeReason = kClosePlugin;
        if (closeReason == kCloseNone)
            closeReason = static_cast<ChoiceCloseReason> (container.endedByScreen (choiceListWatch, reporting, screen, now));   // the popup: its page markers went and came back, or never went
        if (closeReason != kCloseNone)
        {
            const std::lock_guard<std::mutex> owner (choiceListMutex);
            choiceListClose (closeReason);
        }
    }

    unsigned openerContext = 0;
    const int request = session.take (-1, &openerContext);
    if (request >= 0)
    {
        int current = 0;
        const int handle = cl::slotHandle (request);
        const std::lock_guard<std::mutex> owner (choiceListMutex);
        choiceDiagTaken.fetch_add (1, std::memory_order_relaxed);
        choiceDiagSlot.store (request, std::memory_order_relaxed);
        choiceDiagHandle.store (handle, std::memory_order_relaxed);
        const bool fromMixer = openerContext != 0;
        const bool itemsOk = choiceItems (handle, session.items(), current, fromMixer);
        {
            const std::lock_guard<std::mutex> diag (choiceDiagMutex);
            synthyboy_mpc::putBounded (choiceDiagTitle, sizeof choiceDiagTitle, session.items().title);
        }
        choiceDiagCount.store (session.items().count, std::memory_order_relaxed);
        choiceDiagItems.store (itemsOk ? 1 : 0, std::memory_order_release);
        MPCKIT_LOG ("ui", info, "list request slot=%d handle=%d items=%d count=%d title=%s screen=%d", request, handle, itemsOk ? 1 : 0, session.items().count,
                    session.items().title, screen);
        if (itemsOk && session.open (request, current, now))
        {
            choiceListPreset = preset;
            choiceListFromMixer = fromMixer;
            choiceListScreen = screen >= 0 ? screen : -1;
            container.sessionOpened (choiceListWatch, reporting, screen, now);
            choiceListPublish();
            choiceListOpen.store (true, std::memory_order_release);
        }
        else if (choiceListOpen.load (std::memory_order_relaxed))
            choiceListClose (kClosePlugin);   // the new opener replaces the open list, also when it lists nothing
        else
            session.close();
        choiceListRequestedAtMs.store (-1000000, std::memory_order_release);   // answered (opened or not): only an open list holds the page state now
        return;
    }
    if (! session.isOpen())
        return;

    int applySlot = -1;
    uint32_t openedSig = 0;
    float chosen = 0.0f;
    bool apply = false;
    {
        const std::lock_guard<std::mutex> owner (choiceListMutex);
        session.pollSession (
            [this] (int field, float& val)
            {
                const auto link = nativeModBoard.at (field);
                const auto cell = link.cell();
                return cell.target >= 0 && nativeModBoard.take (field, cell, val);
            },
            [this] (const nativeui::nativetext::ListPage* p) { if (p != nullptr) nativeListText.set (*p); else nativeListText.clear(); },
            [this] (const nativeui::liststate::State& s) { publishListState (s); },
            [this, preset] (int gate, const nativeui::FxCell* f)
            {
                if (nativeModBoardPreset.load (std::memory_order_relaxed) != preset)
                    nativeModBoard.invalidate();
                nativeModBoard.publish (gate, f);
                nativeModBoardPreset.store (preset, std::memory_order_release);
                nativeModBoardDue.store (true, std::memory_order_release);
            },
            [this] { choiceListClose (kCloseApply); },
            [&] (int slot, uint32_t sig, float val) { applySlot = slot; openedSig = sig; chosen = val; apply = true; },
            now);
    }
    if (apply)
    {
        const int handle = cl::slotHandle (applySlot);
        int current = 0;
        if (choiceItems (handle, *choiceCheck, current, choiceListFromMixer) && choiceCheck->signature() == openedSig)
        {
            applyChoiceSelection (e, handle, chosen, choiceListFromMixer);
            container.leafApplied();   // the popup: the host keeps its popup open after a row, one tap beside the drawer closes it (host_popup_close.h)
            if (container.endsSessionOnLeaf())
            {
                const std::lock_guard<std::mutex> owner (choiceListMutex);
                choiceListClose (kCloseApply);   // the panel: a leaf ends the session here, on the display thread: nativeUiPoll reports "Choice List Open" = 0 right after (never from inside the host's own setParameter)
            }
        }
    }
}

/** The value of internal parameter `index`. */
static float getInternalParameter(AEffect* e, VstInt32 index)
{
    PluginInstance* inst = getInstance(e);
    if (!inst || index < 0)
        return 0.0f;
    synthyboy_mpc::PlayLog::countGet();

    if (PluginInstance::isReservedParam (index))
        return inst->reservedValue.load (std::memory_order_relaxed);
    if (PluginInstance::isOverlayParam (index))
        return inst->overlayValue.load (std::memory_order_relaxed);
    if (PluginInstance::isQParam (index))
        return inst->qBank.value (index - PluginInstance::qBase());
    if (PluginInstance::isNativeUiParam (index))
        return inst->nativeUiValue (index - PluginInstance::nativeUiBase());
    if (PluginInstance::isPlayParam (index))
    {
        if (PluginInstance::isPlaySelector (index))
        {
            const int g = index - PluginInstance::playBase();
            return synthyboy_mpc::play::selectorNormalised (g, inst->playSel[g].load (std::memory_order_relaxed));
        }
        return inst->playProxyValue (PluginInstance::playProxyOf (index));
    }
    if (PluginInstance::isPadPressureParam (index))
        return index == PluginInstance::padPressureBase() ? (inst->padPressure.load (std::memory_order_relaxed) ? 1.0f : 0.0f)
                                                          : inst->padPressureAmount.load (std::memory_order_relaxed) * 0.01f;
    const int engIdx = synthyboy_mpc::hostmap::internalToEngine (index);
    if (engIdx < 0)
        return 0.0f;

    // Read from the atomic mirror (thread-safe, reflects the latest value)
    float plain = inst->paramMirror[engIdx].load(std::memory_order_relaxed);
    const synthyboy::ParamInfo* info = synthyboy::paramTable() + engIdx;
    return synthyboy::toNormalised(*info, plain);
}

// ---------------------------------------------------------------------------
// Audio processing
// ---------------------------------------------------------------------------

// Isolated noinline render block so the compiler cannot hoist or sink inlined DSP arithmetic
// (OutputStage::process, OutputPeak::note) across the caller's FlushDenormalsScope.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void renderAudioBlock(PluginInstance* inst, float* out0, float* out1, VstInt32 sampleFrames) noexcept
{
    // Pass events directly to the engine (no slicing, no copy)
    inst->engine->process(inst->events.count > 0 ? inst->events.slots : nullptr,
                          static_cast<int>(inst->events.count),
                          out0, out1, sampleFrames);
    // A preset swap of the engine (it starts this block with the old output faded out): the staged trim of the new preset takes effect at once.
    if (const uint32_t swaps = inst->engine->presetSwaps(); swaps != inst->presetSwapsSeen)
    {
        inst->presetSwapsSeen = swaps;
        if (inst->gainStaged.exchange (false, std::memory_order_acq_rel))
        {
            inst->outputStage.setGainDb (inst->stagedGainDb.load (std::memory_order_relaxed));
            inst->outputStage.snapGain();
        }
    }
    // Make-up gain and the look-ahead peak limiter (output_stage.h; off: the gain only, no delay): what leaves here is what the host gets.
    inst->outputStage.process (out0, out1, sampleFrames);
    if (inst->latencyNow() != inst->latencyReported.load (std::memory_order_relaxed))
        inst->latencyDirty.store (true, std::memory_order_release);   // told to the host by the next dispatcher call off the audio thread
    if (out0 != nullptr)
        synthyboy_mpc::outputPeak().note (out0, out1, sampleFrames);   // the peak for the status file (output_peak.h): one pass, relaxed atomics
}

static void pluginSetParameter(AEffect* e, VstInt32 hostIndex, float parameter)
{
    try   // as the dispatcher: no exception may reach the host's frames
    {
        if (const int index = synthyboy_mpc::hostmap::hostToInternal (hostIndex); index >= 0)
            setInternalParameter (e, index, parameter);
    }
    catch (...) {}
}

static float pluginGetParameter(AEffect* e, VstInt32 hostIndex)
{
    try
    {
        const int index = synthyboy_mpc::hostmap::hostToInternal (hostIndex);
        return index >= 0 ? getInternalParameter (e, index) : 0.0f;
    }
    catch (...) { return 0.0f; }
}

static void pluginProcessReplacing(AEffect* e, float** /*inputs*/, float** outputs, VstInt32 sampleFrames)
{
    // Return early for sampleFrames <= 0 (keep pending events for next block; must precede any memset)
    if (sampleFrames <= 0)
        return;

    PluginInstance* inst = getInstance(e);
    if (!inst || !inst->engine || !outputs)
    {
        // Zero output
        if (outputs && e)
        {
            for (int i = 0; i < e->numOutputs; ++i)
                if (outputs[i])
                    std::memset(outputs[i], 0, sizeof(float) * static_cast<size_t>(sampleFrames));
        }
        return;
    }


#if MPCKIT_DEV_LOG
    const bool debugTiming=inst->performanceDebug.enabled();
    const auto debugStart=debugTiming?synthyboy_mpc::PerformanceDebug::nowNs():0;
    const bool debugSections=debugTiming&&synthyboy::sectionTimingAvailable();
    if(debugSections)synthyboy::sectionReset();
#endif
    const int64_t firstBlockT0 = synthyboy_mpc::startupTimes().reached (synthyboy_mpc::StartupTimes::kFirstAudio) ? 0 : synthyboy_mpc::StartupTimes::nowNs();   // only until the first block has gone all the way

    // Update transport from host once per block (VST2 ABI: index = 0, value = filter flags)
    if (inst->audioMaster)
    {
        VstTimeInfo* timeInfo = reinterpret_cast<VstTimeInfo*>(
            static_cast<VstIntPtr>(inst->audioMaster(e, audioMasterGetTime, 0, kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying, nullptr, 0.0f)));
        if (timeInfo)
        {
            if ((timeInfo->flags & kVstTempoValid) != 0 && std::isfinite(timeInfo->tempo) && timeInfo->tempo > 0.0)
                inst->transport.bpm = timeInfo->tempo;
            inst->overlayBpm.store (inst->transport.bpm, std::memory_order_relaxed);
            if ((timeInfo->flags & kVstPpqPosValid) != 0 && std::isfinite(timeInfo->ppqPos))
                inst->transport.songPosBeats = timeInfo->ppqPos;
            inst->transport.playing = (timeInfo->flags & kVstTransportPlaying) != 0;
        }
        // If host returns null, keep previous values
        inst->engine->setTransport(inst->transport);
    }

    bool stopped = false;
    auto& events = inst->events;
    const size_t count = inst->eventInbox.drain (events.slots, EventBuffer::kHostCapacity, stopped);
    // Keep all post-stop events, including the last host slot of a full block.
    if (stopped)
    {
        std::move_backward (events.slots, events.slots + count, events.slots + count + 1);
        synthyboy::Event off;
        off.type = synthyboy::Event::AllNotesOff;
        off.channel = -1;
        off.value = 1.0f;
        events.slots[0] = off;
    }
    events.count = count + (stopped ? 1 : 0);

    // Clamp event frames to the last frame of the block and keep monotonic order (SynthEngine::process assumes frame-sorted events)
    bool sorted = true;
    for (size_t i = 0; i < inst->events.count; ++i)
    {
        if (static_cast<int32_t>(inst->events.slots[i].frame) >= sampleFrames)
            inst->events.slots[i].frame = sampleFrames - 1;
        if (i > 0 && inst->events.slots[i].frame < inst->events.slots[i - 1].frame)
            sorted = false;
    }
    if (!sorted)
    {
        for (size_t i = 1; i < inst->events.count; ++i)
        {
            const synthyboy::Event key = inst->events.slots[i];
            size_t j = i;
            while (j > 0 && inst->events.slots[j - 1].frame > key.frame)
            {
                inst->events.slots[j] = inst->events.slots[j - 1];
                --j;
            }
            inst->events.slots[j] = key;
        }
    }

    float* out0 = (e->numOutputs > 0) ? outputs[0] : nullptr;
    float* out1 = (e->numOutputs > 1) ? outputs[1] : nullptr;

    // Render inside FlushDenormalsScope after audioMasterGetTime so host callbacks run in the host's FP mode and cannot clear FZ.
    {
        synthyboy_mpc::FlushDenormalsScope flushDenormals;
        renderAudioBlock(inst, out0, out1, sampleFrames);
    }

#if MPCKIT_DEV_LOG
    if(debugTiming)
    {
        const auto elapsed=synthyboy_mpc::PerformanceDebug::nowNs()-debugStart;
        synthyboy::LiveValues live;
        const bool have=inst->engine->copyReadout(live);
        inst->performanceDebug.record(elapsed,sampleFrames,inst->sampleRate,have?live.activeVoices:0);
        if(debugSections)
        {
            for(int i=0;i<synthyboy::sectionCount();++i)
            {double ms=0;unsigned long long calls=0;synthyboy::sectionRead(i,ms,calls);inst->performanceDebug.recordSection(i,ms);}
            for(int o=0;o<4;++o)inst->performanceDebug.recordOsc(o,synthyboy::sectionOscMs(o));
        }
    }
#endif
    if (firstBlockT0 != 0)
        synthyboy_mpc::startupTimes().addDetail (synthyboy_mpc::StartupTimes::kFirstBlock, synthyboy_mpc::StartupTimes::nowNs() - firstBlockT0);
    synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kFirstAudio);   // the first block that went all the way (a relaxed load after the first)
}

// ---------------------------------------------------------------------------
// VSTPluginMain entry point
// ---------------------------------------------------------------------------

// Ensure the symbol is exported even with hidden visibility
#if defined(__APPLE__) || defined(__linux__)
    #define MPC_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
    #define MPC_PLUGIN_EXPORT
#endif

namespace
{
/** The policy of the engine's helper threads (the effect module builder, the Convolve job thread; engine/dsp/helper_thread.h): a normal scheduling class, nice 0, and the cores the overlay
    thread uses (not the isolated cores and not the cores the audio threads are pinned to, overlay/discovery.h planCpus), instead of what they inherit from the thread that happened to
    create them (the host's loader, a thread of any policy). Runs on the helper thread, once at its start; best effort, never throws. */
void engineHelperThreadPolicy (const char* name) noexcept
{
    try
    {
        synthyboy_mpc::useNormalScheduling (0, name);
#if defined(__linux__)
        const synthyboy_mpc::overlay::CpuState st = synthyboy_mpc::overlay::planOwnCpus();
        if (st.plan.changed)
            synthyboy_mpc::overlay::setAffinity (0, st.plan.allowed);
#endif
    }
    catch (...)
    {
    }
}
} // namespace

extern "C"
{
    MPC_PLUGIN_EXPORT AEffect* VSTPluginMain(audioMasterCallback audioMaster)
    {
        synthyboy_mpc::startupTimes().begin();   // the start-up record (startup_timing.h): time zero is the first entry here
        (void) synthyboy_mpc::outputPeak(); (void) synthyboy_mpc::noteDiagnostics();   // belt and braces: touched before any instance exists (they are constant-initialised globals, no guard on the MIDI or audio thread)
        synthyboy::setHelperThreadStartHook (&engineHelperThreadPolicy);   // before any engine exists: its helper threads get the policy above
        try { MPCKIT_LOG_START ("synthyboy", mpckit::Level::info); } catch (...) {}   // dev builds only: the developer log (kit/log.h), info by default, configurable via /tmp/synthyboy-log.conf
        // Load theme tokens once from Content/{colors,sizes}.json on the creating host thread before any instance or overlay starts.
        {
            Dl_info info;
            std::string pluginFolder;
            if (dladdr (reinterpret_cast<const void*>(&VSTPluginMain), &info) && info.dli_fname)
                pluginFolder = synthyboy_mpc::pluginFolderFor (info.dli_fname);
            const std::string contentDir = pluginFolder.empty() ? std::string() : synthyboy_mpc::contentDirFor (pluginFolder);
            std::string themeErr;
            if (! synthyboy_mpc::ui::theme::ensureLoaded (contentDir, themeErr))
            {
#if MPCKIT_DEV_LOG
                static std::atomic<bool> themeErrorLogged { false };
                if (! themeErrorLogged.exchange (true, std::memory_order_relaxed))
                    MPCKIT_LOG ("startup", error, "theme load failed: %s", themeErr.c_str());
#else
                (void) themeErr;
#endif
                return nullptr;
            }
        }
        (void) synthyboy_mpc::hostmap::dense();   // the translation tables are built here, never on the audio thread
        // Create the plugin instance. No exception may reach the host: a failure here means "no plugin".
        PluginInstance* inst = nullptr;
        try { inst = new PluginInstance(); }
        catch (...) { return nullptr; }

        // Set up the AEffect struct
        AEffect* effect = new (std::nothrow) AEffect();
        if (!effect)
        {
            delete inst;
            return nullptr;
        }

        std::memset(effect, 0, sizeof(AEffect));
        effect->magic = kEffectMagic;
        effect->dispatcher = pluginDispatcher;
        effect->processReplacing = pluginProcessReplacing;
        effect->setParameter = pluginSetParameter;
        effect->getParameter = pluginGetParameter;
        effect->numPrograms = static_cast<VstInt32>(inst->numPrograms());
        effect->numParams = synthyboy_mpc::hostmap::hostParamCount();
        effect->numInputs = 0;
        effect->numOutputs = 2;
        effect->flags = effFlagsCanReplacing | effFlagsIsSynth | effFlagsProgramChunks;
        effect->resvd1 = 0;
        effect->resvd2 = 0;
        effect->initialDelay = inst->outputStage.limiter() ? static_cast<VstInt32> (synthyboy::OutputStage::lookaheadFor (44100.0)) : 0;   // set again by effSetSampleRate and by every change (latencyDirty)
        inst->latencyReported.store (effect->initialDelay, std::memory_order_relaxed);
        inst->latencyDirty.store (false, std::memory_order_relaxed);
        effect->object = inst;
        // Build unique ID from four bytes: (('S'<<24)|('f'<<16)|('S'<<8)|'B')
        effect->uniqueID = (static_cast<VstInt32>('S') << 24) | (static_cast<VstInt32>('f') << 16)
                         | (static_cast<VstInt32>('S') << 8) | static_cast<VstInt32>('B');
        effect->version = SYNTHYBOY_VST2_VERSION; // 0.1.0 build 1 -> 101

        // Store the host callback for transport queries
        inst->audioMaster = audioMaster;

        // Call the host callback to let the host identify itself
        if (audioMaster)
            audioMaster(effect, audioMasterVersion, 0, 0, nullptr, 0.0f);

        try { synthyboy_mpc::StartupDetailScope t (synthyboy_mpc::StartupTimes::kStartLive); inst->startLive (effect); }
        catch (...) {} // no thread: the cursors stay idle
        try { synthyboy_mpc::StartupDetailScope t (synthyboy_mpc::StartupTimes::kStartOverlay); inst->startOverlay(); synthyboy_mpc::PlayLog::line ("VSTPluginMain: instance %p attached to the overlay, slot %d", static_cast<void*> (inst), inst->overlaySlot.load()); }
        catch (const std::exception& ex) { synthyboy_mpc::PlayLog::line ("VSTPluginMain: startOverlay threw: %s", ex.what()); } // no overlay: the plugin works as without it
        catch (...) { synthyboy_mpc::PlayLog::line ("VSTPluginMain: startOverlay threw"); }

        synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kMainReturned);
        MPCKIT_LOG ("startup", info, "VSTPluginMain returns");
        return effect;
    }
}
