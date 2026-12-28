// SynthyBoy - MPC VST2 shell: content publication to the overlay, content requests, the content job (wavetables, samples), content undo and curve polls.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A textual part of synthyboy_mpc.cpp, included inside struct PluginInstance.
    OverlayView overlayView { *this };
    std::atomic<double> overlayRate { 44100.0 };   // sampleRate for the overlay thread (sampleRate itself is the host thread's)
    std::atomic<double> overlayBpm { 120.0 };      // the host's tempo for the overlay thread (the synced LFO rates)
    std::shared_ptr<const synthyboy_mpc::overlay::OscContentSnapshot> overlayContent;   // a copy of `content` for the overlay thread (std::atomic_load / atomic_store): custom LFO shapes, user wavetables
    std::atomic<uint64_t> contentPublishSeq { 0 };   // moves with every publication of the content to the overlay: a program load that is still being prepared sees that another writer changed the content meanwhile
    void publishOverlayContent()
    {
        contentPublishSeq.fetch_add (1, std::memory_order_acq_rel);
        const auto shown = std::atomic_load (&overlayContent);
        const auto sameImpulse = [] (const synthyboy::ContentFileRef& a, const synthyboy::ContentFileRef& b) { return a.sha256 == b.sha256 && a.file == b.file; };
        if (shown == nullptr || shown->state == nullptr || ! std::equal (content.impulses.begin(), content.impulses.end(), shown->state->impulses.begin(), shown->state->impulses.end(), sameImpulse))
            impulseNamesDue.store (true, std::memory_order_release);
        const synthyboy_mpc::overlay::OscContentSnapshot snapshot { std::make_shared<const synthyboy::StateContent> (content),
                                                                  engine ? engine->preparedOscContent() : nullptr };
        noiseFileLoaded.store (snapshot.prepared && synthyboy::contentSlotUsable (*snapshot.prepared,
            synthyboy::ContentSlotKind::sample, synthyboy::kNoiseSampleOsc - 1), std::memory_order_release);
        std::atomic_store (&overlayContent, std::make_shared<const synthyboy_mpc::overlay::OscContentSnapshot> (snapshot));
#if MPCKIT_DEV_LOG
        performanceDebug.setContentBytes(snapshot.prepared ? synthyboy::contentBytes (*snapshot.prepared) : 0);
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
    static constexpr int kImpulseLane = synthyboy::kNoiseSampleOsc + 1;   // the requests of the impulses, after those of the five sources
    struct ContentRequest
    {
        int osc = 0, kind = 0;   // 0 wavetable, 1 sample, 2 instrument, 3 impulse (osc = kImpulseLane)
        uint64_t serial = 0, generation = 0;
        std::string path;
        synthyboy::ContentFileRef ref;
        int param = -1;          // an impulse: the choice of the Convolve that asked for it
    };
    struct ContentResult
    {
        synthyboy::StateContent next;
        std::shared_ptr<const synthyboy::synth::ContentSet> decoded;
        std::vector<std::string> roots;
        std::vector<std::pair<int, float>> writes;   // normalized parameter edits for the display thread
        std::string error;
        int impulse = 0;   // the place an impulse was put in
    };
    std::atomic<bool> impulseBrowseDue { false };   // the IMPULSE field was pressed: the page opens its list
    std::atomic<bool> impulseNamesDue { false };    // the impulses of the preset changed: the field shows another name at the same value
    uint64_t contentSerial = 0;
    std::array<ContentRequest, kImpulseLane> queuedContent {};
    std::array<uint64_t, kImpulseLane> latestContent {};
    ContentRequest activeContent;
    std::shared_ptr<const synthyboy_mpc::overlay::OscContentSnapshot> contentBaseline;
    std::future<ContentResult> contentJob;   // display thread only; drained before the instance can be reaped
    std::atomic<bool> contentJobDone { false };   // set by the job before it wakes the display thread: only the return of its result is left then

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
    // A cold request can be skipped before decoding or dropped after it. Only a complete swap counts as applied.
    std::atomic<unsigned> programLoadsSkipped { 0 }, programLoadsDecoded { 0 }, programLoadsApplied { 0 }, programLoadsDropped { 0 };
    std::atomic<unsigned> programLoadsFailed { 0 }, programLoadsPartial { 0 };
    enum class LoadFailure { none, decode, engine, overlay };
    std::atomic<LoadFailure> programLoadFailure { LoadFailure::none };
    std::atomic<long long> programLoadFailedMs { 0 };
    std::function<void (uint64_t)> programLoadGateForTest;    // after decode and before the state lock
    std::function<void (LoadFailure)> programLoadFaultForTest;
    struct ProgramLoad
    {
        uint64_t serial, publishSeq;
        synthyboy::ParamValues values;
        synthyboy::StateContent state;
        synthyboy::UserContentStore store;
        ProgramLoad (uint64_t id, uint64_t seq, const synthyboy::ParamValues& params, const synthyboy::StateContent& c, const synthyboy::UserContentStore& files)
            : serial (id), publishSeq (seq), values (params), state (c), store (files) {}
    };
    std::mutex programLoadJobsMutex;
    std::condition_variable programLoadWake;
    std::unique_ptr<ProgramLoad> waitingProgram;    // newest unclaimed request, protected by programLoadJobsMutex
    std::array<std::thread, 2> programWorkers;       // a slow decode need not hold up the next selection
    unsigned busyProgramWorkers = 0;
    std::string contentLoadMessage, contentDirPath;
    std::atomic<int> contentLoadStatus { 0 };                 // 0 none, 1 loading, 2 done, 3 failed
    std::atomic<long long> contentLoadFailedMs { 0 };
    std::set<std::string> contentPackRoots;
    std::atomic<bool> wtLoading { false };                     // a wavetable file is waiting to be loaded or is being loaded: the amber bar of the pages
    std::atomic<int> wtStepMail[4] {};                         // the Q knob of an oscillator whose table is a file: steps (-1 / +1, summed) the overlay turns into "the previous / next file of the category"
    std::atomic<bool> wtFileLoaded[4] {};                      // the content has a wavetable file for oscillator 1 .. 4 (set by publishOverlayContent)
    static int keyIndex (const char* key) noexcept { const synthyboy::ParamInfo* p = synthyboy::findParamByKey (key); return p != nullptr ? static_cast<int> (p - synthyboy::paramTable()) : -1; }
    std::atomic<bool> noiseFileLoaded { false };
    const int noiseType = keyIndex ("noise.type");
    const int noiseSound = keyIndex ("noise.sample");
    const int voiceControlPower = keyIndex ("voicectl.on");
    bool voiceControlEnabled() const noexcept { return voiceControlPower >= 0 && paramMirror[voiceControlPower].load (std::memory_order_relaxed) >= 0.5f; }
    bool voiceControlEditBlocked (int t) const noexcept
    {
        return t >= 0 && t < static_cast<int> (synthyboy::paramCount()) && t != voiceControlPower
            && std::strncmp (synthyboy::paramTable()[t].key, "voicectl.", 9) == 0 && ! voiceControlEnabled();
    }
    const int mpePower = keyIndex ("master.mpe.on");
    bool mpeControlEditBlocked (int t) const noexcept
    {
        return t >= 0 && t < static_cast<int> (synthyboy::paramCount()) && t != mpePower
            && std::strncmp (synthyboy::paramTable()[t].key, "master.mpe.", 11) == 0
            && (mpePower < 0 || paramMirror[mpePower].load (std::memory_order_relaxed) < 0.5f);
    }
    int wtParam[4] = { keyIndex ("osc1.wavetable"), keyIndex ("osc2.wavetable"), keyIndex ("osc3.wavetable"), keyIndex ("osc4.wavetable") };
    /** The Q knob's write of a table index. A stepped Q knob on oscN.wavetable while the oscillator plays a FILE table (the parameter is "Preset table" and the content has the file) does not move the parameter
        to the neighbouring built-in table: it leaves one step for the overlay, which loads the previous / next file of the category (wavetable_catalogue.h). Atomics only (the host's thread or the audio thread). */
    void qWrite (int t, float normalised) noexcept
    {
        // A queued turn can arrive before the next Q group drops the disabled MPE targets.
        if (voiceControlEditBlocked (t) || mpeControlEditBlocked (t)) return;
        if (! mixerHostParamEditable (t))
            return; // the current skin/Q group will be refreshed; a queued turn must not edit a powered-off source
        // The styles of a filter effect end at the last one of its model.
        if (const auto cell = fxCellOf (t); nativeui::fxStyleModel (cell.kind) >= 0)
        {
            const auto& style = *nativeui::fxSourceInfo (cell.source);
            const int last = std::max (0, synthyboy::filters::filterModelStyleCount (nativeui::fxStyleModel (cell.kind)) - 1);
            normalised = std::min (normalised, synthyboy::toNormalised (style, static_cast<float> (last)));
        }
        // A queued generator turn can outlive its Q bank when the sample finishes loading.
        // Never acquire the overlay's shared content pointer on the audio thread.
        if (t == noiseSound && noiseType >= 0
            && paramMirror[noiseType].load (std::memory_order_relaxed) >= 0.5f && noiseFileLoaded.load (std::memory_order_acquire))
            return;
        // A power change can reach the mirror before Play republishes its Q bank.
        if (t >= 0 && static_cast<size_t> (t) < synthyboy::paramCount())
        {
            const char* field = nullptr;
            const int strip = mixerGeneratorField (synthyboy::paramTable()[t].key, field);
            if (strip >= 0 && std::strcmp (field, strip == 4 ? "filter" : "destination") == 0
                && ! mixerStripEditable (strip))
                return;
        }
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
        auto add = [&] (const char* label, const std::string& path, const std::vector<std::string>& hidden = {}) { if (! path.empty() && isDir (path)) out.push_back ({ label, path, hidden }); };
        add ("SD CARD", "/sdcard");
        add ("PLUGIN CONTENT", contentDirPath, { contentDirPath + "/content", contentDirPath + "/cache" });   // generated copies and caches are private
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
        if (request.osc < 1 || request.osc > kImpulseLane || (request.kind == 3) != (request.osc == kImpulseLane)
            || (request.osc == synthyboy::kNoiseSampleOsc && request.kind != 1))
            return;
        request.serial = ++contentSerial;
        request.generation = stateGeneration.load (std::memory_order_acquire);
        latestContent[request.osc - 1] = request.serial;
        if (request.kind == 0)
            wtLoading.store (true, std::memory_order_relaxed);
        queuedContent[request.osc - 1] = std::move (request);
        contentLoadStatus.store (1, std::memory_order_relaxed);
        displayWake.wake();   // the job starts now, not at the end of the display thread's 100 ms idle wait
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
        if (osc >= 1 && osc <= 4)
            cancelContentLoad (osc, 0);
    }
    /** Withdraws the request of `kind` in the lane `osc` that is queued or decoding. */
    void cancelContentLoad (int osc, int kind)
    {
        std::lock_guard<std::mutex> g (contentReqMutex);
        const int slot = osc - 1;
        if (queuedContent[slot].serial && queuedContent[slot].kind == kind)
            queuedContent[slot] = {};
        if (! queuedContent[slot].serial && activeContent.serial && activeContent.osc == osc && activeContent.kind == kind)
            latestContent[slot] = ++contentSerial;
        const auto pending = [this] (const ContentRequest& q) { return q.serial != 0 && q.serial == latestContent[q.osc - 1]; };
        const auto waitingTable = [&] (const ContentRequest& q) { return pending (q) && q.kind == 0; };
        wtLoading.store (waitingTable (activeContent) || std::any_of (queuedContent.begin(), queuedContent.end(), waitingTable), std::memory_order_relaxed);
        if (! pending (activeContent) && std::none_of (queuedContent.begin(), queuedContent.end(), pending) && contentLoadStatus.load (std::memory_order_relaxed) == 1)
            contentLoadStatus.store (0, std::memory_order_relaxed);
    }
    void requestImpulseLoad (int param, const std::string& path)
    {
        queueContent ({ kImpulseLane, 3, 0, 0, path, {}, param });
    }
    /** The number of convolve.ir among the parameters of an effect slot. */
    static int impulseNumber() noexcept
    {
        static const int number = []
        {
            return std::max (0, synthyboy::fxSchemaNumber (synthyboy::kFxTypeConvolve, "convolve.ir"));
        }();
        return number;
    }
    /** The impulse choice (0 None, n the n-th place) that `param` holds now; -1: it is not the choice of a Convolve. */
    int impulseChoice (int param) const noexcept
    {
        int slot = 0, number = 0;
        if (param < 0 || ! synthyboy::fxInstanceOfParam (static_cast<size_t> (param), slot, number))
            return -1;
        const int type = synthyboy::fxInstanceKeys (slot).type;
        if (number != impulseNumber() || std::lround (synthyboy::fromNormalised (synthyboy::paramTable()[type], qReadNorm (type))) != synthyboy::kFxTypeConvolve)
            return -1;
        return static_cast<int> (std::lround (synthyboy::fxInstancePlain (synthyboy::kFxTypeConvolve, number, qReadNorm (param))));
    }
    /** The place a new impulse goes to: where the same file is, else an empty one, else the one `param` plays when no other Convolve plays it, else one that no Convolve plays; -1: all are in use. */
    int impulsePlaceFor (const synthyboy::StateContent& state, const synthyboy::ContentFileRef& ref, int param) const
    {
        const auto place = [&] (int i) { return static_cast<size_t> (i) < state.impulses.size() ? state.impulses[static_cast<size_t> (i)] : synthyboy::ContentFileRef {}; };
        for (int i = 0; i < synthyboy::kMaxContentImpulses; ++i)
            if (! ref.sha256.empty() && place (i).sha256 == ref.sha256)
                return i;
        for (int i = 0; i < synthyboy::kMaxContentImpulses; ++i)
            if (place (i).file.empty())
                return i;
        bool played[synthyboy::kMaxContentImpulses + 1] = {};
        const auto note = [&] (int p) { const int n = impulseChoice (p); if (p != param && n >= 0) played[std::min (n, synthyboy::kMaxContentImpulses)] = true; };

        for (int s = 0; s < synthyboy::kNumFxInstances; ++s)
            note (synthyboy::fxInstanceKeys (s).p[impulseNumber()]);
        const int own = impulseChoice (param);
        if (own > 0 && ! played[own])
            return own - 1;
        for (int i = 0; i < synthyboy::kMaxContentImpulses; ++i)
            if (! played[i + 1])
                return i;
        return -1;
    }
    /** A WAV file becomes an impulse of the preset: copied into the user store, put into a place, chosen by the Convolve that asked. */
    bool prepareImpulse (const ContentRequest& request, synthyboy::UserContentStore& store, ContentResult& result)
    {
        const std::string name = baseName (request.path);
        std::vector<uint8_t> bytes;
        synthyboy::SampleFacts facts;
        synthyboy::ContentFileRef ref;
        if (! readWholeFile (request.path, bytes, synthyboy::kMaxContentFileBytes))
            result.error = "cannot read the file";
        else if (! synthyboy::probeSampleWav (bytes, name, facts))
            result.error = "not a WAV file the engine can read";
        else if (! store.addFile (synthyboy::ContentKind::impulse, name, bytes, ref))
            result.error = "could not store the impulse";
        else if ((result.impulse = impulsePlaceFor (result.next, ref, request.param)) < 0)
            result.error = "all impulse places are in use";
        else
        {
            synthyboy::attachImpulse (result.next, ref, result.impulse);
            result.writes.emplace_back (request.param, synthyboy::fxInstanceNormalise (synthyboy::kFxTypeConvolve, impulseNumber(), static_cast<float> (result.impulse + 1)));
            return true;
        }
        return false;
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
        const auto failure = programLoadFailure.load (std::memory_order_acquire);
        if (s != 1 && s != 3 && failure != LoadFailure::none && steadyMs() - programLoadFailedMs.load (std::memory_order_relaxed) <= 4000)
        {
            if (message)
                *message = failure == LoadFailure::decode ? "Preset decode failed" :
                           failure == LoadFailure::engine ? "Preset content swap failed" : "Preset display update failed";
            return 3;
        }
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

    // One queued write per curve. The display thread moves queued bits to the upper
    // half while applying a batch. A release posted during publication stays queued.
    struct CurveWrites
    {
        static_assert (synthyboy::kMaxContentLfoShapes <= 16);
        std::atomic<uint32_t> bits { 0 };
        uint64_t generation = 0;
        bool commit = false;
        void post (int i, bool final, uint64_t preset) noexcept
        {
            if (generation != preset)
            {
                bits.fetch_and (0xffff0000u, std::memory_order_release);
                generation = preset;
                commit = false;
            }
            commit |= final;
            bits.fetch_or (1u << i, std::memory_order_release);
        }
        bool pending (int i) const noexcept { return (bits.load (std::memory_order_acquire) & (0x10001u << i)) != 0; }

        struct Batch
        {
            CurveWrites& writes;
            uint32_t mask = 0;
            uint64_t generation = 0;
            bool commit = false;
            bool consumed = false;
            void read (bool consume) noexcept   // caller holds the same queue mutex as post()
            {
                mask = writes.bits.load (std::memory_order_relaxed) & 0xffffu;
                if (mask)
                {
                    generation = writes.generation;
                    commit = writes.commit;
                    if (! consume)
                        return;
                    consumed = true;
                    writes.commit = false;
                    writes.bits.store (mask << 16, std::memory_order_release);
                }
            }
            bool operator[] (int i) const noexcept { return (mask & (1u << i)) != 0; }
            ~Batch()
            {
                if (mask && consumed)
                    writes.bits.fetch_and (0xffffu, std::memory_order_release);
            }
        };
    };

    // ---- the drawn shapes of the LFOs the overlay LFO page writes (overlay/lfo_ui.h): the overlay thread posts the shape (the latest per LFO wins), the display thread puts it into the content (under `contentMutex`
    // like every change of `content`), gives it to the engine and to the overlay's copy. A shape the content validation would refuse (it would make saveState drop the whole section) is not applied.
    std::mutex lfoShapeMutex;
    synthyboy::ContentLfoShape lfoShapeReq[synthyboy::kMaxContentLfoShapes];
    CurveWrites lfoShapeWrites;
    void requestLfoShape (int lfo, const synthyboy::ContentLfoShape& shape, bool final = true)
    {
        if (lfo < 1 || lfo > synthyboy::kMaxContentLfoShapes)
            return;
        std::lock_guard<std::mutex> g (lfoShapeMutex);
        lfoShapeReq[lfo - 1] = shape;
        lfoShapeReq[lfo - 1].lfo = lfo;
        lfoShapeWrites.post (lfo - 1, final, stateGeneration.load (std::memory_order_acquire));
    }
    // Hold contentMutex from before dequeue through publication. Save uses the same
    // validation on a private copy without consuming edits or touching undo or audio.
    enum class EditRead { Preview, Consume };
    void acceptCurves (synthyboy::StateContent& target, synthyboy::StateContent&& next,
                       EditRead mode, bool commit, int& commitRev)
    {
        if (! synthyboy::validateContent (next))
            return;
        if (mode == EditRead::Consume)
        {
            contentUndo.seed (synthyboy_mpc::curvesOf (target));
            if (commit)
                commitRev = contentUndo.commit (synthyboy_mpc::curvesOf (next));
        }
        target = std::move (next);
        if (mode == EditRead::Consume)
        {
            engine->setContent (content);
            publishOverlayContent();
        }
    }
    template <class Apply>
    void pollCurves (AEffect* e, Apply apply)
    {
        int commitRev = -1;
        {
            std::unique_lock<std::mutex> guard (contentMutex, std::try_to_lock);
            if (! guard || ! engine)
                return;
            (this->*apply) (content, EditRead::Consume, commitRev);
        }
        notifyContentUndoHost (e, commitRev);
    }
    void applyLfoShapes (synthyboy::StateContent& target, EditRead mode, int& commitRev)
    {
        synthyboy::ContentLfoShape take[synthyboy::kMaxContentLfoShapes];
        CurveWrites::Batch have { lfoShapeWrites };
        {
            std::lock_guard<std::mutex> g (lfoShapeMutex);
            have.read (mode == EditRead::Consume);
            for (int i = 0; i < synthyboy::kMaxContentLfoShapes; ++i)
                if (have[i])
                    take[i] = lfoShapeReq[i];
        }
        if (! have.mask)
            return;
        if (have.generation != stateGeneration.load (std::memory_order_acquire))
            return;
        synthyboy::StateContent next = target;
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
        acceptCurves (target, std::move (next), mode, have.commit, commitRev);
    }
    void lfoShapePoll (AEffect* e) { pollCurves (e, &PluginInstance::applyLfoShapes); }
    // ---- the NOTE / VELO curves the overlay curve editor writes (overlay/scalar_curve_ui.h): the same hand-over as the LFO shapes (the overlay thread posts, the latest per source wins; the display thread puts the points into the
    // content under `contentMutex`, gives it to the engine and to the overlay's copy; a curve the content validation would refuse is not applied and the old one stays).
    std::mutex scalarCurveMutex;
    std::vector<synthyboy::ContentPoint> scalarCurveReq[2];
    CurveWrites scalarCurveWrites;
    void requestScalarCurve (int which, const std::vector<synthyboy::ContentPoint>& points, bool final = true)
    {
        if (which < 0 || which > 1)
            return;
        std::lock_guard<std::mutex> g (scalarCurveMutex);
        scalarCurveReq[which] = points;
        scalarCurveWrites.post (which, final, stateGeneration.load (std::memory_order_acquire));
    }
    void applyScalarCurves (synthyboy::StateContent& target, EditRead mode, int& commitRev)
    {
        std::vector<synthyboy::ContentPoint> take[2];
        CurveWrites::Batch have { scalarCurveWrites };
        {
            std::lock_guard<std::mutex> g (scalarCurveMutex);
            have.read (mode == EditRead::Consume);
            for (int i = 0; i < 2; ++i)
                if (have[i])
                    take[i] = mode == EditRead::Consume ? std::move (scalarCurveReq[i]) : scalarCurveReq[i];
        }
        if (! have.mask)
            return;
        if (have.generation != stateGeneration.load (std::memory_order_acquire))
            return;
        synthyboy::StateContent next = target;
        if (have[0]) next.velocityCurve = std::move (take[0]);
        if (have[1]) next.noteCurve = std::move (take[1]);
        acceptCurves (target, std::move (next), mode, have.commit, commitRev);
    }
    void scalarCurvePoll (AEffect* e) { pollCurves (e, &PluginInstance::applyScalarCurves); }
    // ---- the step patterns of the ARP / SEQ page (overlay/arp_seq_ui.h): the same hand-over; [0] arpeggiator, [1] step sequencer
    std::mutex sequencerStepsMutex;
    std::vector<synthyboy::ContentStepNote> sequencerStepsReq[2];
    CurveWrites sequencerStepsWrites;
    void requestSequencerSteps (int which, const std::vector<synthyboy::ContentStepNote>& steps, bool final = true)
    {
        if (which < 0 || which > 1)
            return;
        std::lock_guard<std::mutex> g (sequencerStepsMutex);
        sequencerStepsReq[which] = steps;
        sequencerStepsWrites.post (which, final, stateGeneration.load (std::memory_order_acquire));
    }
    void applySequencerSteps (synthyboy::StateContent& target, EditRead mode, int& commitRev)
    {
        std::vector<synthyboy::ContentStepNote> take[2];
        CurveWrites::Batch have { sequencerStepsWrites };
        {
            std::lock_guard<std::mutex> g (sequencerStepsMutex);
            have.read (mode == EditRead::Consume);
            for (int i = 0; i < 2; ++i)
                if (have[i])
                    take[i] = mode == EditRead::Consume ? std::move (sequencerStepsReq[i]) : sequencerStepsReq[i];
        }
        if (! have.mask || have.generation != stateGeneration.load (std::memory_order_acquire))
            return;
        synthyboy::StateContent next = target;
        if (have[0]) next.arpSteps = std::move (take[0]);
        if (have[1]) next.seqSteps = std::move (take[1]);
        acceptCurves (target, std::move (next), mode, have.commit, commitRev);
    }
    void sequencerStepsPoll (AEffect* e) { pollCurves (e, &PluginInstance::applySequencerSteps); }
    synthyboy_mpc::FilterCurveEdits filterCurveEdits;
    void applyFilterCurves (synthyboy::StateContent& target, EditRead mode, int& commitRev)
    {
        synthyboy_mpc::FilterCurveEdits::Batch batch;
        if (! filterCurveEdits.read (mode == EditRead::Consume, batch))
            return;
        bool anyFinal = false;
        if (mode == EditRead::Consume)
            for (auto& due : filterCurveFinalDue)
                anyFinal |= due.exchange (false, std::memory_order_acq_rel);
        const uint64_t generation = stateGeneration.load (std::memory_order_relaxed);
        const auto editable = [&] (int filter)
        {
            const auto* model = synthyboy::findParamByKey (filter == 2 ? "filter2.model" : "filter1.model");
            const auto* power = synthyboy::findParamByKey (filter == 2 ? "filter2.on" : "filter1.on");
            return model != nullptr && power != nullptr
                && overlayView.param (model - synthyboy::paramTable()) == synthyboy_mpc::overlay::FilterUi::kModelPz
                && overlayView.param (power - synthyboy::paramTable()) >= 0.5f;
        };
        synthyboy::StateContent next = target;
        if (! synthyboy_mpc::FilterCurveEdits::apply (next, std::move (batch), generation, editable))
            return;
        acceptCurves (target, std::move (next), mode, anyFinal, commitRev);
    }
    void filterCurvePoll (AEffect* e) { pollCurves (e, &PluginInstance::applyFilterCurves); }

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
            float factor=1.0f;
            if(aux!=0)
            {
                if(!synthyboy_mpc::externalSourceSupported(aux)||!std::isfinite(live.source[aux-1]))return false;
                factor=synthyboy_mpc::externalAux(synthyboy_mpc::externalUnit(live.source[aux-1],synthyboy_mpc::externalReadoutBipolar(aux)),plain(sp.auxPower),plain(sp.auxInv)>=0.5f);
            }
            const bool gate=synthyboy_mpc::externalDelayOpen(live.newestVoiceAgeSeconds,plain(sp.delay));
            amount=gate?std::clamp(plain(sp.amount)/100.0f,-1.0f,1.0f)*factor:0.0f;return true;
        });

    }

    bool applyMacroNames (synthyboy::StateContent& target, EditRead mode)
    {
        std::string names[synthyboy::kNumMacros];
        bool have[synthyboy::kNumMacros] = {};
        uint64_t generations[synthyboy::kNumMacros] = {};
        if (! macroNameQueue.read (mode == EditRead::Consume, names, have, generations))
            return false;
        const uint64_t generation = stateGeneration.load (std::memory_order_relaxed);
        bool changed = false;
        for (int m = 0; m < synthyboy::kNumMacros; ++m)
        {
            if (! have[m] || generations[m] != generation)
                continue;
            const auto clean = synthyboy::sanitizeMacroName (names[m], m);
            if (clean != target.macroNames[m])
            {
                target.macroNames[m] = clean;
                changed = true;
            }
        }
        return changed;
    }
    void previewContentEdits (synthyboy::StateContent& target)
    {
        int unused = -1;
        applyMacroNames (target, EditRead::Preview);
        applyLfoShapes (target, EditRead::Preview, unused);
        applyScalarCurves (target, EditRead::Preview, unused);
        applySequencerSteps (target, EditRead::Preview, unused);
        applyFilterCurves (target, EditRead::Preview, unused);
    }
    void macroNamePoll()
    {
        {
            std::unique_lock<std::mutex> guard (contentMutex, std::try_to_lock);
            if (guard && applyMacroNames (content, EditRead::Consume))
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
        if (contentJob.valid() && ! contentJobDone.load (std::memory_order_acquire))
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
                if (activeContent.kind == 3 && impulseChoice (activeContent.param) < 0)
                    status = 0;   // the Convolve that asked for the impulse was removed meanwhile
                else if (contentBaseline != baseline)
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
                contentJobDone.store (false, std::memory_order_relaxed);
                contentJob = std::async (std::launch::async, [this, request = activeContent, store = *contentStore, next = content, previous = engine->preparedOscContent()] () mutable
                {
                    struct Done   // first, so it runs last, on every way out: the result is taken over at once, not at the end of the idle wait
                    {
                        PluginInstance& p;
                        ~Done() { p.contentJobDone.store (true, std::memory_order_release); p.displayWake.wake(); }
                    } done { *this };
                    synthyboy_mpc::useNormalScheduling (0, "sb-content");
                    ContentResult result;
                    result.next = std::move (next);
                    const bool ok = request.kind == 0 ? prepareWavetable (request, store, result) : request.kind == 3 ? prepareImpulse (request, store, result) : prepareSample (request, store, result);
                    if (ok && ! synthyboy::validateContent (result.next))
                        result.error = request.kind == 0 ? synthyboy::wavetableRefusalText ("the name cannot be kept in the state")
                                                         : "the selected file cannot be saved in the project";
                    else if (ok && ! closing.load())
                    {
                        auto decoded = synthyboy::decodeContent (result.next, &store, previous.get());
                        const synthyboy::ContentSlotKind slotKind = request.kind == 0 ? synthyboy::ContentSlotKind::wavetable :
                            request.kind == 1 ? synthyboy::ContentSlotKind::sample : request.kind == 3 ? synthyboy::ContentSlotKind::impulse : synthyboy::ContentSlotKind::multisample;
                        const bool valid = decoded && synthyboy::contentSlotUsable (*decoded, slotKind, request.kind == 3 ? result.impulse : request.osc - 1);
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
        // where the file was picked from: the source list opens there (also after the project is loaded again)
        const std::string origin = path.size() <= synthyboy::kMaxContentStringBytes ? path : std::string();   // a longer path is not kept: the state refuses it
        for (auto& s : next.samples)
            if (kind == 1 && s.osc == osc)
                s.origin = origin;
        for (auto& in : next.instruments)
            if (kind == 2 && in.osc == osc)
                in.origin = origin;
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
