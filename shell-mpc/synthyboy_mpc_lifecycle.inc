// SynthyBoy - MPC VST2 shell: the overlay instance parameter, start and stop of the overlay and the display thread, construction, program load jobs, destruction.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A textual part of synthyboy_mpc.cpp, included inside struct PluginInstance.
    // The display-only parameter "Overlay Instance" (the last parameter of the list; not automatable, not in the chunk): the skin shows it as a film strip colour, so the overlay knows
    // WHICH instance's page is on screen (overlay/instance_slots.h). The value is the frame of this instance's slot / 32; the host reads it with getParameter and redraws the picture
    // when the display thread reports it (audioMasterAutomate): once after creation, when the value changes and whenever the overlay thread asks (requestOverlayReport).
    std::atomic<int> overlaySlot { -1 };                       // the slot the overlay service gave this instance (-1: none, the instance never shows the overlay)
    AEffect* hostEffect = nullptr;                             // the AEffect the host holds for this instance (set once at creation; the developer parameter dump reads the host numbers through it)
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
        if (slot < 0)
            overlayView.displayLayerOff ("LAYER UNAVAILABLE");
#if SYNTHYBOY_MPC_WRITE_FILES
        if (slot >= 0 && slot < 16)
        {
            DevDumpRegistry& reg = DevDumpRegistry::get();
            std::lock_guard<std::mutex> g (reg.m);
            reg.bySlot[static_cast<size_t> (slot)] = this;
        }
        synthyboy_mpc::overlay::Service::instance().setDevPoll ([] { serveParameterDump(); });
#endif
        overlayValue.store (synthyboy_mpc::overlay::instanceParamValue (slot), std::memory_order_relaxed);
        markOverlayReportDue();   // the first report: the display thread makes it
        overlayAttached = true;
    }
    /** Set when the overlay thread did not let go of this instance's view in time (Service::detach): the instance must then never be freed. */
    std::atomic<bool> overlayStuck { false };
    void stopOverlay (std::chrono::steady_clock::time_point deadline) noexcept
    {
        if (! overlayAttached)
            return;
        overlayAttached = false;
#if SYNTHYBOY_MPC_WRITE_FILES
        {
            DevDumpRegistry& reg = DevDumpRegistry::get();
            std::lock_guard<std::mutex> g (reg.m);
            for (PluginInstance*& p : reg.bySlot)
                if (p == this)
                    p = nullptr;
        }
#endif
        try
        {
            if (! synthyboy_mpc::overlay::Service::instance().detach (&overlayView, deadline))
                overlayStuck.store (true, std::memory_order_release);
        }
        catch (...) { overlayStuck.store (true, std::memory_order_release); }
    }

    std::thread liveThread;
    // Completion and ownership transfer share a lock. Either effClose joins or the display thread reaps.
    struct LiveSync { std::mutex m; std::condition_variable cv; bool done = false, reap = false; };
    std::shared_ptr<LiveSync> liveSync = std::make_shared<LiveSync>();
    /** The last display parameter, "Overlay Instance" (only in a build with the overlay). */
    static bool isOverlayParam (VstInt32 index) noexcept { return index == overlayParamIndex(); }
    /** "Reserved", the host parameter 0: always reads zero and absorbs the MPC prepare and stop writes. */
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
        display.add ("Sequencer steps", [&] { sequencerStepsPoll (e); });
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
        display.run ([this] { return closing.load (std::memory_order_acquire); },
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
                if (! sync->reap)
                {
                    sync->cv.notify_all();
                    return;
                }
            }
            e->object = nullptr;
            delete this;
            delete e;
        });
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
                // 256 MiB holds ~80 full 256-frame tables (3.1 MB each, m-120) while bounding flash growth.
                constexpr uint64_t kWavetableCacheMaxBytes = 256ull * 1024ull * 1024ull;
                // The four tables used last (3.6 MB each) stay in RAM, shared by all instances: stepping back and forth in the browser does not read them again.
                constexpr size_t kWavetableRetainedBytes = 16u * 1024u * 1024u;
                synthyboy::configureWavetableCache (wtCacheDir, true, kWavetableCacheMaxBytes, kWavetableRetainedBytes);   // asynchronous: a table that was built is written to the cache by a worker thread, never by the thread that wanted the table (a 3.1 MB write on the Key 61's flash took part of effSetProgram's 514 ms, m-120)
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
        presetFiles = synthyboy_mpc::hasMpcPresetFiles (pluginFolder);
        synthyboy_mpc::startupTimes().setProgramCount (hostNumPrograms());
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

    /** Stop host calls and wake the display loop. Detach the overlay while the loop exits.
        The service and display share one watchdog. A stuck overlay retains the instance.
        On a blocked display callback, transfer ownership only after the overlay has let go. */
    bool shutdown() noexcept
    {
        const auto deadline = synthyboy_mpc::overlay::Service::stopDeadline();
        // Stop idle helpers even when a stuck overlay prevents immediate destruction.
        {
            std::lock_guard<std::mutex> lock (programLoadJobsMutex);
            if (closing.exchange (true, std::memory_order_acq_rel))
                return false;   // destructor or reentrant close: ownership is already decided by the first call
            if (waitingProgram) ++programLoadsSkipped;
            waitingProgram.reset();
        }
        displayWake.wake();
        programLoadWake.notify_all();
        synthyboy_mpc::LocalModBus::detach(localModNode);
        externalMatrix.invalidate();
        stopOverlay (deadline);
        const bool released = ! overlayStuck.load (std::memory_order_acquire);
        if (liveThread.joinable())
        {
            auto sync = liveSync;
            std::unique_lock<std::mutex> lk (sync->m);
            if (liveThread.get_id() == std::this_thread::get_id()
                || ! sync->cv.wait_until (lk, deadline, [&] { return sync->done; }))
            {
                liveThread.detach();
                sync->reap = released;   // last access before relinquishing ownership
                return false;
            }
            lk.unlock();
            liveThread.join();
        }
        return released;
    }

    /** True when a program load of this state should not decode its content on the calling (host) thread: real-time use, an engine and a store to decode with, and content the engine says is not ready. */
    bool backgroundLoadWanted (const synthyboy::ParamValues& values, const synthyboy::StateContent& c) const
    {
        return engine && contentStore && mainsOn && ! synchronousLoads.load (std::memory_order_relaxed)
            && ! engine->contentReadyFor (c, values.plain, synthyboy::paramCount());
    }
    // All terminal status changes are serialized by contentMutex. The error path must not allocate.
    void failProgramLoad (LoadFailure failure) noexcept
    {
        programLoadFailedMs.store (steadyMs(), std::memory_order_relaxed);
        programLoadFailure.store (failure, std::memory_order_release);
        (failure == LoadFailure::decode ? programLoadsFailed : programLoadsPartial).fetch_add (1, std::memory_order_relaxed);
        programLoadPending.store (false, std::memory_order_release);
        MPCKIT_LOG ("perf", error, "program load failed stage=%d", static_cast<int> (failure));
    }

    using PreparedProgram = std::shared_ptr<const synthyboy::synth::ContentSet>;
    PreparedProgram prepareProgram (const synthyboy::ParamValues& values, const synthyboy::StateContent& state, const synthyboy::IContentStore* files)
    {
        if (programLoadFaultForTest) programLoadFaultForTest (LoadFailure::decode);
        return engine->prepareStateContent (state, values.plain, synthyboy::paramCount(), files);
    }

    /** Common synchronous and background commit, under contentMutex. Decode before staging. Once a stage is open
        it must always be closed, including on an exception from the engine. A display failure cannot interrupt audio. */
    bool applyAudibleProgram (const synthyboy::ParamValues& values, PreparedProgram decoded, bool fromProgram) noexcept
    {
        if (! decoded)
        {
            try { decoded = prepareProgram (values, content, contentStore.get()); }
            catch (...) { failProgramLoad (LoadFailure::decode); return false; }
        }
        engine->setPresetParams (values);
        // Pair the stage with publishers on either side of it. A writer already
        // inside setParamAt must republish; a later writer sees this preset's mirror.
        for (size_t i = 0; i < synthyboy::paramCount(); ++i)
            if (paramPublishing[i].fetch_or (0, std::memory_order_acq_rel) != 0
                || paramMirror[i].load (std::memory_order_relaxed) != values.plain[i])
                publishParam (i);
        bool installed = false;
        try
        {
            if (programLoadFaultForTest) programLoadFaultForTest (LoadFailure::engine);
            if (decoded)
                engine->setPreparedContent (content, std::move (decoded));
            else
                engine->setContent (content);   // engines without a prepared representation
            engine->readyContent();
            installed = true;
        }
        catch (...) {}
        if (fromProgram)
        {
            applyOutputLimiter();
            stageTierTrim();
            synthyboy_mpc::noteDiagnostics().setTierTrimDb (tierTrimDb.load (std::memory_order_relaxed));
        }
        publishMixer();
        engine->beginPreset();
        if (! installed)
        {
            failProgramLoad (LoadFailure::engine);
            return false;
        }
        try
        {
            if (programLoadFaultForTest) programLoadFaultForTest (LoadFailure::overlay);
            publishOverlayContent();
        }
        catch (...) { failProgramLoad (LoadFailure::overlay); return false; }
        return true;
    }

    bool obsoleteProgram (uint64_t serial) const noexcept
    {
        return closing.load (std::memory_order_acquire) || serial != programLoadSerial.load (std::memory_order_acquire);
    }

    void runProgramLoad (ProgramLoad& request) noexcept
    {
        if (obsoleteProgram (request.serial))
        {
            programLoadsSkipped.fetch_add (1, std::memory_order_relaxed);
            return;
        }
        const long long t0 = synthyboy_mpc::StartupTimes::nowNs();
        PreparedProgram decoded;
        try
        {
            decoded = prepareProgram (request.values, request.state, &request.store);
            programLoadsDecoded.fetch_add (1, std::memory_order_relaxed);
            if (programLoadGateForTest) programLoadGateForTest (request.serial);
        }
        catch (...)
        {
            std::lock_guard<std::mutex> g (contentMutex);
            if (! obsoleteProgram (request.serial))
                failProgramLoad (LoadFailure::decode);
            else
                programLoadsDropped.fetch_add (1, std::memory_order_relaxed);
            return;
        }
        [[maybe_unused]] const double builtMs = static_cast<double> (synthyboy_mpc::StartupTimes::nowNs() - t0) / 1.0e6;
        std::lock_guard<std::mutex> g (contentMutex);
        if (obsoleteProgram (request.serial))
        {
            programLoadsDropped.fetch_add (1, std::memory_order_relaxed);
            return;
        }
        for (size_t i = 0; i < synthyboy::paramCount(); ++i)
        {
            const float m = paramMirror[i].load (std::memory_order_relaxed);
            if (! std::isnan (m)) request.values.plain[i] = m;
        }
        captureMixer (request.values);
        if (contentPublishSeq.load (std::memory_order_acquire) != request.publishSeq)
            decoded.reset();    // a curve or undo changed the target during decode
        if (! applyAudibleProgram (request.values, std::move (decoded), true)) return;
        programLoadPending.store (false, std::memory_order_release);
        programLoadsApplied.fetch_add (1, std::memory_order_release);
        MPCKIT_LOG ("perf", info, "program load serial=%llu content built in %.2fms, applied %u dropped %u skipped %u",
                    static_cast<unsigned long long> (request.serial), builtMs, programLoadsApplied.load(), programLoadsDropped.load(), programLoadsSkipped.load());
    }

    void programWorkerLoop() noexcept
    {
        synthyboy_mpc::useNormalScheduling (0, "sb-load");
        std::unique_lock<std::mutex> lock (programLoadJobsMutex);
        for (;;)
        {
            programLoadWake.wait (lock, [this] { return waitingProgram || closing.load (std::memory_order_acquire); });
            if (closing.load (std::memory_order_acquire)) return;
            auto request = std::move (waitingProgram);
            ++busyProgramWorkers;
            lock.unlock();
            runProgramLoad (*request);
            request.reset();
            lock.lock();
            --busyProgramWorkers;
        }
    }

    void startProgramLoad (uint64_t serial, const synthyboy::ParamValues& values)
    {
        std::unique_ptr<ProgramLoad> request;
        {
            std::lock_guard<std::mutex> state (contentMutex);
            if (obsoleteProgram (serial)) { ++programLoadsSkipped; return; }
            try { request = std::make_unique<ProgramLoad> (serial, contentPublishSeq.load(), values, content, *contentStore); }
            catch (...) { failProgramLoad (LoadFailure::decode); return; }
        }
        std::unique_lock<std::mutex> lock (programLoadJobsMutex);
        if (obsoleteProgram (serial)) { ++programLoadsSkipped; return; }
        // Only start a helper when the existing helpers are busy. On resource exhaustion an existing
        // helper still drains the latest request. With no helper at all keep the caller's scheduling.
        if (busyProgramWorkers < programWorkers.size() && ! programWorkers[busyProgramWorkers].joinable())
        {
            try { programWorkers[busyProgramWorkers] = std::thread ([this] { programWorkerLoop(); }); }
            catch (...)
            {
                if (! programWorkers[0].joinable())
                {
                    lock.unlock();
                    runProgramLoad (*request);
                    return;
                }
            }
        }
        if (waitingProgram) ++programLoadsSkipped;
        waitingProgram = std::move (request);
        lock.unlock();
        programLoadWake.notify_one();
    }

    void drainProgramLoads() noexcept
    {
        for (auto& worker : programWorkers)
            if (worker.joinable()) worker.join();
    }

    ~PluginInstance()
    {
        (void) shutdown();
        drainProgramLoads();
        if (contentJob.valid()) contentJob.wait();
        if (engine)
            engine->setContentStore(nullptr);
    }
