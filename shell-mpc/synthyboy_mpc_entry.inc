// SynthyBoy - MPC VST2 shell: the parameter read, the audio processing and the VSTPluginMain entry point.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A textual part of synthyboy_mpc.cpp (one translation unit).
/** The value of internal parameter `index`. */
static float getInternalParameter(AEffect* e, VstInt32 index)
{
    PluginInstance* inst = getInstance(e);
    if (!inst || index < 0)
        return 0.0f;

    if (PluginInstance::isReservedParam (index))
        return 0.0f;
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
    inst->publishOneDeferredParam();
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
    if (out0 != nullptr)   // one pass, relaxed atomics: the level bars of the Master page and the peak of the status file (output_peak.h)
    {
        const float left = synthyboy_mpc::OutputPeak::peakOfBlock (out0, sampleFrames), right = out1 != nullptr ? synthyboy_mpc::OutputPeak::peakOfBlock (out1, sampleFrames) : left;
        inst->noteOutputPeak (left, right);
        synthyboy_mpc::outputPeak().note (std::fmax (left, right));
    }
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
            static_cast<VstIntPtr>(inst->audioMaster(e, audioMasterGetTime, 0, kVstTempoValid | kVstPpqPosValid | kVstCyclePosValid | kVstTransportPlaying, nullptr, 0.0f)));
        inst->observeScaleTransport (timeInfo);
        if (timeInfo)
        {
            if ((timeInfo->flags & kVstTempoValid) != 0 && std::isfinite(timeInfo->tempo) && timeInfo->tempo > 0.0)
                inst->transport.bpm = timeInfo->tempo;
            inst->overlayBpm.store (inst->transport.bpm, std::memory_order_relaxed);
            if ((timeInfo->flags & kVstPpqPosValid) != 0 && std::isfinite(timeInfo->ppqPos))
                inst->transport.songPosBeats = timeInfo->ppqPos;
            inst->transport.playing = (timeInfo->flags & kVstTransportPlaying) != 0;
            const bool loop = (timeInfo->flags & kVstTransportCycleActive) != 0 && (timeInfo->flags & kVstCyclePosValid) != 0
                && std::isfinite(timeInfo->cycleStartPos) && std::isfinite(timeInfo->cycleEndPos);
            inst->transport.loopStartBeats = loop ? timeInfo->cycleStartPos : 0.0;
            inst->transport.loopEndBeats = loop ? timeInfo->cycleEndPos : 0.0;
        }
        // If host returns null, keep previous values
        inst->engine->setTransport(inst->transport);
    }

    synthyboy::Event off;
    off.type = synthyboy::Event::AllNotesOff;
    off.channel = -1;
    off.value = 1.0f;
    inst->events.receive (inst->eventInbox, sampleFrames, off);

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
        synthyboy_mpc::imagecache::sweepOnce();   // before the host loads the page: an earlier run's picture files may fill its cache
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
        effect->numPrograms = static_cast<VstInt32>(inst->hostNumPrograms());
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
        inst->hostEffect = effect;   // the developer parameter dump asks the instance as the host does
        // Build unique ID from four bytes: (('S'<<24)|('f'<<16)|('S'<<8)|'B')
        effect->uniqueID = (static_cast<VstInt32>('S') << 24) | (static_cast<VstInt32>('f') << 16)
                         | (static_cast<VstInt32>('S') << 8) | static_cast<VstInt32>('B');
        effect->version = SYNTHYBOY_VST2_VERSION;

        // Store the host callback for transport queries
        inst->audioMaster = audioMaster;

        // Call the host callback to let the host identify itself
        if (audioMaster)
            audioMaster(effect, audioMasterVersion, 0, 0, nullptr, 0.0f);

        try { synthyboy_mpc::StartupDetailScope t (synthyboy_mpc::StartupTimes::kStartLive); inst->startLive (effect); }
        catch (...) {} // no thread: the cursors stay idle
        try { synthyboy_mpc::StartupDetailScope t (synthyboy_mpc::StartupTimes::kStartOverlay); inst->startOverlay(); }
        catch (...) { inst->overlayView.displayLayerOff ("LAYER NOT STARTED"); } // The plugin can run without the overlay.

        synthyboy_mpc::startupTimes().mark (synthyboy_mpc::StartupTimes::kMainReturned);
        MPCKIT_LOG ("startup", info, "VSTPluginMain returns");
        return effect;
    }
}
