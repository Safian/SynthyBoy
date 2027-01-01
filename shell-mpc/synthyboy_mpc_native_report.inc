// SynthyBoy - MPC VST2 shell: the report loop of the display thread: what the host is told of the native UI handles, the Q groups, the Play proxies and the parameter names.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A textual part of synthyboy_mpc.cpp, included inside struct PluginInstance.
    void reportNativeValue (AEffect* e, int offset, float value, bool force = false)
    {
        if (value == nativeUiReported[offset] && ! force)
            return;
        nativeUiReported[offset] = value;
        if (const int hostIdx = synthyboy_mpc::hostmap::internalToHost (nativeUiBase() + offset); hostIdx >= 0)   // a handle no skin binds is not on the host list: the host is told nothing
        {
            MPCKIT_LOG ("native", trace, "report Parameter %d = %g", hostIdx, static_cast<double> (value));
            audioMaster (e, audioMasterAutomate, hostIdx, 0, nullptr, value);
        }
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
            const bool acknowledged = nativeLfoEditorAcks[field].exchange (false, std::memory_order_acq_rel);
            reportNativeValue (e, base + n::kValues + field, nativeLfoEditor.value (field),
                               shown && (moved || acknowledged));
            if (moved)
                nativeLfoEditor.report (link);
        }
        for (int field = n::kAvailability; field <= n::kScale; ++field)
            reportNativeValue (e, base + field, nativeUiValue (base + field));
        reportNativeValue (e, base + n::kView, shown ? 1.0f : 0.0f);
    }

    /** The step editor of the ARP / SEQ page: the values and texts first, the view that shows them last. */
    void nativeSeqEditorPoll (AEffect* e)
    {
        namespace n = nativeui::seqeditor;
        constexpr int base = nativeui::kSeqEditor;
        const bool shown = nativeSeqEditor.display().view != n::kHidden;
        if ((! preparedSeqDue.exchange (false, std::memory_order_acq_rel) && nativeSeqEditor.suspended()) || (! shown && nativeUiReported[base + n::kView] == 0.0f))
            return;
        for (int field = 0; field < n::kHandles; ++field)
        {
            if (n::isReadout (field))
                continue;
            const auto link = nativeSeqEditor.at (field);
            const bool moved = nativeSeqEditor.needsReport (link);
            const bool acknowledged = nativeSeqEditorAcks[static_cast<size_t> (field)].exchange (false, std::memory_order_acq_rel);
            reportNativeValue (e, base + field, nativeSeqEditor.value (field), shown && (moved || acknowledged));
            if (moved)
                nativeSeqEditor.report (link);
        }
        for (int handle = n::kPreviousOn; handle <= n::kStepCountText; ++handle)
            reportNativeValue (e, base + handle, nativeUiValue (base + handle));
        reportNativeValue (e, base + n::kView, nativeUiValue (base + n::kView));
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
            const bool acknowledged = nativeLfoPickAcks[field].exchange (false, std::memory_order_acq_rel);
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
            const bool acknowledged = nativeLfoDetailAcks[field].exchange (false, std::memory_order_acq_rel);
            if (moved)
                nativeLfoDetail.report (link);
            reportNativeValue (e, base + n::fieldHandle (field), nativeLfoDetail.value (field),
                               display.view != n::Hidden && (moved || acknowledged));
        }
        reportNativeValue (e, base + n::kPointState, static_cast<float> (display.point) / n::LastPointState);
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

    /** Cold pre-population of the Env tabs (page-load pattern rule 7): a private EnvUi publishes the bank of the envelope shown last (Env 1 at first), which is then suspended. A live Env tab is left alone. */
    void prepareEnvPresentation()
    {
        namespace ov = synthyboy_mpc::overlay;
        if (nativeEnvEditor.layout() > 0 && ! nativeEnvEditor.suspended())
            return;
        auto env = std::make_unique<ov::EnvUi>();
        env->prepareSnapshot (overlayView, ov::EnvUi::envOfSustain (nativeEnvEditor.at (nativeui::env::Sustain).cell().target));
    }

    /** Cold pre-population of the Filter, Note, Velo, Macros, Arp, Mixer, Voice, Master and Tuning tabs (page-load pattern rule 7). A live Filter or Arp tab is left alone; the other pages publish the same
        values themselves. */
    void prepareRemainingPresentation()
    {
        namespace ov = synthyboy_mpc::overlay;
        if (nativeFilter.suspended() || nativeFilter.layout() == 0)
        {
            auto filter = std::make_unique<ov::FilterUi>();
            filter->prepareSnapshot (overlayView, 3);   // the slots of the curve pages
            filter->prepareSnapshot (overlayView, 1);
        }
        if (nativeSeqEditor.suspended() || nativeSeqEditor.display().view == nativeui::seqeditor::kHidden)
        {
            std::make_unique<ov::ArpSeqUi>()->prepareSnapshot (overlayView);
            preparedSeqDue.store (true, std::memory_order_release);
        }
        std::make_unique<ov::MacroUi>()->prepareSnapshot (overlayView);
        std::make_unique<ov::MixerUi>()->markIgnored (overlayView);
        std::make_unique<ov::VoiceUi>()->markIgnored (overlayView);
        std::make_unique<ov::MasterUi>()->prepareSnapshot (overlayView);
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
        prepareEnvPresentation();
        prepareRemainingPresentation();
        // Private models build the exact same compact bindings as Play without touching
        // the displayed page, its Q group, pending gestures or the audio engine.
        auto osc = std::make_unique<ov::OscUi>();
        std::string sourceName;
        const auto oscState = osc->prepareCompactPresentation (overlayView, sourceName);
        auto lfo = std::make_unique<ov::LfoUi>();
        lfo->prepareCompactPresentation (overlayView);
        const auto envLfo = ov::PlayEnvLfo::compactPresentation (overlayView, *lfo);
        const auto lfoRoot = lfo->prepareStandaloneRoot (overlayView);
        {
            std::lock_guard<std::mutex> guard (playPresentationMutex);
            if (lfoRoot.preset == oscState.preset && lfoRoot.preset == overlayView.stateGeneration()
                && ! nativeLfo.activeFor (lfoRoot.preset))
                nativeLfo.publish (lfoRoot, false);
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
            if (handle <= 0)
                return;
            namespace n = nativeui::playoscui;
            const int field = (handle - 1) % n::kFields;
            const int source = (handle - 1) / n::kFields + 1;
            if (source == n::kSources && field == n::Second)
                return;   // Noise FILTER binds directly, while First supplies its sound list.
            const int shown = playOscShownOffset (field);
            if (shown >= 0)
                reportNativeValue (e, shown, nativeUiValue (shown), force);
            if (source == n::kSources && field == n::First)
                reportNativeValue (e, nativeui::kPlayOscSource, nativeUiValue (nativeui::kPlayOscSource), force);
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
            const int offset = field == n::Timing ? nativeui::kPlayLfoStandardSync
                             : field == n::Retrig       ? nativeui::kPlayLfoRetrig
                                                        : base + 1 + field;
            reportNativeValue (e, offset, nativePlayEnvLfoValue (field), moved && view != 0.0f);
        }
        reportNativeValue (e, base, view);
    }

    void nativeLfoPoll (AEffect* e)
    {
        namespace n = nativeui::lfo;
        uint64_t active;
        std::array<float, n::kCount> values {};
        {
            // Copy one coherent presentation. Release the lock before any host callback.
            std::lock_guard<std::mutex> guard (playPresentationMutex);
            if (nativeLfoRetireDue.load (std::memory_order_acquire) && ! choiceListHeld())
            {
                nativeLfoRetireDue.store (false, std::memory_order_release);
                nativeLfo.retire();
            }
            active = nativeLfo.presentation();
            if (active == nativeLfoAnnounced && ! nativeLfo.publication())
                return;
            if (active != 0)
                for (int field = 0; field < n::kCount; ++field)
                    values[field] = nativeLfo.value (field);
        }
        const bool moved = active != nativeLfoAnnounced;
        const int layout = static_cast<int> (std::lround (values[n::kLayout] * n::kLayoutLast));

        for (int field = 0; field < n::kCount; ++field)
        {
            // These cells are visible in every standard layout, even when their writes are disarmed.
            // Report the stored values so a disabled cell never inherits another LFO's display.
            const bool readOnly = layout >= 1 && layout <= 3 && (field == n::kRise || field == n::kHost || field == n::kMono);
            if (field != n::kLayout && ((active & n::bit (field)) != 0 || readOnly))
                reportNativeValue (e, nativeui::kLfoBase + field, values[field], moved);
        }
        // An LFO and an RND tab each keep their layout while the other is open. 0 (the shape editor, a page above) belongs to the page that is open.
        auto& gate = layout > n::kLayoutLast / 2 || (layout == 0 && lfoGateIsRnd) ? nativeRndLayout : nativeLfoLayout;
        lfoGateIsRnd = &gate == &nativeRndLayout;
        gate.store (layout, std::memory_order_relaxed);
        reportNativeValue (e, nativeui::kLfoBase + n::kLayout, nativeUiValue (nativeui::kLfoBase + n::kLayout));
        reportNativeValue (e, nativeui::kRndLayout, nativeUiValue (nativeui::kRndLayout));
        nativeLfo.report (active);
        nativeLfoAnnounced = active;
    }

    void nativeFilterPoll (AEffect* e)
    {
        for (int slot = 0; slot < nativeui::kPzActionSlots; ++slot)
        {
            const auto link = nativePzActions.at (slot);
            reportNativeValue (e, nativeui::pzToolbarOffset (slot), 0.0f, nativePzAcks[slot].exchange (false, std::memory_order_acq_rel)
                               || (link.cell().target >= 0 && nativePzActions.needsReport (link)));
            nativePzActions.report (link);
        }
        reportNativeValue (e, nativeui::kPzAvailability, nativeUiValue (nativeui::kPzAvailability));
        reportNativeValue (e, nativeui::kPzSource, nativeUiValue (nativeui::kPzSource));
        if (nativeFilterRetireDue.load (std::memory_order_acquire) && ! choiceListHeld())
        {
            nativeFilterRetireDue.store (false, std::memory_order_release);
            nativeFilter.suspend();
        }
        const float view = nativeUiValue (nativeui::kFilterBase);
        const float curveView = nativeUiValue (nativeui::kCurveView);
        if (view == 0.0f && curveView == 0.0f && nativeUiReported[nativeui::kFilterBase] == 0.0f && nativeUiReported[nativeui::kCurveView] == 0.0f)
            return;
        reportNativeValue (e, nativeui::kFilterChainMenu, nativeUiValue (nativeui::kFilterChainMenu));
        bool modelChanged = false;
        const auto styleLink = nativeFilter.at (nativeui::FilterStyle);   // the text of the model depends on the style (param_text: the name both share is written once)
        const bool styleChanged = nativeFilter.needsReport (styleLink) || nativeFilterMenuValue (styleLink.cell()) != nativeUiReported[nativeui::kFilterStyleMenu];
        for (int slot = 0; slot < nativeui::FilterSlots; ++slot)
        {
            const auto link = nativeFilter.at (slot);
            const bool moved = nativeFilter.needsReport (link);
            // Without the forced 0 the host keeps the id of the last command and drops the next tap on the same button.
            const bool acknowledged = slot == nativeui::FilterAction && std::exchange (nativeFilterActionAck, false);
            reportNativeValue (e, nativeui::kFilterValueBase + slot, nativeFilterValue (slot, link.cell()), moved || acknowledged);
            const auto cell = link.cell();
            if (slot == nativeui::FilterModel || slot == nativeui::FilterStyle)
            {
                const int offset = slot == nativeui::FilterStyle ? nativeui::kFilterStyleMenu : nativeui::kFilterModelMenu;
                const float value = nativeFilterMenuValue (cell);
                if (slot == nativeui::FilterModel)
                    modelChanged = value != nativeUiReported[offset];
                reportNativeValue (e, offset, value, moved || modelChanged || styleChanged);
            }
            if (moved)
                nativeFilter.report (link);
        }
        reportNativeValue (e, nativeui::kFilterStyleMode, nativeFilterStyleMode());
        for (int offset = nativeui::kFilterIndicatorBase; offset < nativeui::kOscBase; ++offset)
            reportNativeValue (e, offset, nativeUiValue (offset));
        reportNativeValue (e, nativeui::kFilterDualAvailable, nativeUiValue (nativeui::kFilterDualAvailable));
        // The labels depend on the filter selection. Publish their values before the layout.
        for (int i = 0; i < nativeui::kFilterOutCount; ++i)
            reportNativeValue (e, nativeui::kFilterOut + i, nativeUiValue (nativeui::kFilterOut + i), view != nativeUiReported[nativeui::kFilterBase]);
        reportNativeValue (e, nativeui::kFilterFamily, nativeUiValue (nativeui::kFilterFamily));
        reportNativeValue (e, nativeui::kFilterBase, view);
        reportNativeValue (e, nativeui::kCurveView, curveView);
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
            const bool refreshClip = nativeMasterClearAck.exchange (false, std::memory_order_relaxed);
            for (const int field : { m::GlideOn, m::PolyOn, m::LimitOn, m::Limiter, m::Clip })
                reportNativeValue (e, base + field, nativeUiValue (base + field), field == m::Clip && refreshClip);
        }
        const auto transport = scaleTransport.load (std::memory_order_relaxed);
        const float input = nativeUiValue (nativeui::kMasterScaleInput);
        reportNativeValue (e, nativeui::kMasterScaleInput, input, input > 0.0f && transport != reportedScaleTransport);
        reportedScaleTransport = transport;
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
                               (rebound && (cell.target >= 0 || cell.source >= 0)) || nativeOscDetailAcks[field].exchange (false, std::memory_order_acq_rel));
            if (field < n::kCells)
                reportNativeValue (e, base + n::kKind + field, oscDetailValue (n::kKind + field, cell));
            if (rebound)
                nativeOscDetail.report (snapshot);
        }
        for (const int offset : { nativeui::kOscDetailLoadView, nativeui::kOscRootLoadView })
            reportNativeValue (e, offset, oscDetailPresentationValue (offset));
        reportNativeValue (e, base, view);
    }

    void nativeOscSettingsPoll (AEffect* e)
    {
        if (! preparedOscSettingsDue.exchange (false, std::memory_order_acq_rel) && nativeOscSettings.suspended())
            return;
        const int settings = nativeOscSettings.abcLayout();
        const float view = static_cast<float> (settings) / nativeui::osc::kLastSettings;
        if (view == 0.0f && nativeUiReported[nativeui::kOscSettingsView] == 0.0f)
            return;
        pollLabelNotice (oscSourceLabelNotice);
        for (int field = 0; field < nativeui::osc::kSettingsAll; ++field)
        {
            const auto snapshot = nativeOscSettings.at (field);
            const bool moved = nativeOscSettings.needsReport (snapshot);
            const int offset = field < nativeui::osc::kSettings ? nativeui::kOscSettings + field
                : nativeui::kOscAbcSettings + field - nativeui::osc::kSettings;
            reportNativeValue (e, offset, nativeUiValue (offset), moved || nativeOscSettingAcks[field].exchange (false, std::memory_order_acq_rel));
            nativeOscSettings.report (snapshot);
        }
        reportNativeValue (e, nativeui::kOscWarp1Enabled, nativeUiValue (nativeui::kOscWarp1Enabled));
        reportNativeValue (e, nativeui::kOscWarp2Enabled, nativeUiValue (nativeui::kOscWarp2Enabled));
        reportNativeValue (e, nativeui::kOscPositionPolarity, nativeui::osc::positionPolarity (settings));
        const bool changed = view != nativeUiReported[nativeui::kOscSettingsView];
        reportNativeValue (e, nativeui::kOscSettingsView, view);
        if (changed && nativeui::osc::positionPresentation (settings).caption)
            requestNativeControlNames();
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
        return nativeFxHeader.takeLabelsChanged();
    }

    bool nativeFxChoicesPoll (AEffect* e, bool due)
    {
        if (! due && nativeFxChoices.suspended())
            return false;
        namespace h = nativeui::fxheader;
        bool rebound = false;
        const bool impulses = impulseNamesDue.exchange (false, std::memory_order_acq_rel);
        for (int index = 0; index < nativeui::kFxChoices; ++index)
        {
            const auto link = nativeFxChoices.at (index);
            const bool moved = nativeFxChoices.needsReport (link) || (impulses && link.cell().kind == nativeui::kFxFirstDomain + nativeui::kFxConvolveIr);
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

    /** The steps of nativeui::kQFrameOff, one full tick apart. */
    void nativeQFramePoll (AEffect* e)
    {
        const auto now = std::chrono::steady_clock::now();
        const int stage = nativeQFrameStage.load (std::memory_order_relaxed);
        int next = stage;
        if (nativeQFrameLeft.exchange (false, std::memory_order_relaxed) || ! nativeQFrameOff.load (std::memory_order_relaxed))
            next = 0;   // the host draws the frame on every new tab: between two pages without it the steps start again
        else if (stage == 0 || (stage < nativeui::kQFrameStageLast && now - nativeQFrameStageSince >= mpckit::DisplayThread::kPeriod))
            next = stage + 1;
        if (next != stage)
            nativeQFrameStageSince = now;
        nativeQFrameStage.store (next, std::memory_order_relaxed);
        reportNativeValue (e, nativeui::kQFrameOff, nativeUiValue (nativeui::kQFrameOff));
    }
    std::chrono::steady_clock::time_point nativeQFrameStageSince;   // display thread

    void nativeUiPoll (AEffect* e)
    {
        nativeQFramePoll (e);   // before every page gate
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
        nativeSeqEditorPoll (e);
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
            const bool fxNames = fxNamesMoved (nativeModDetailReportedFx);
            for (int i = 0; i < nativeui::moddetail::kHandles; ++i)
            {
                const auto link = nativeModDetailNavigation.at (i);
                const float val = nativeUiValue (nativeui::kModDetailControl + i);
                const int choice = nativeModDetailChoice (i, link.cell());
                const bool moved = nativeModDetailNavigation.needsReport (link) || choice != nativeModDetailReportedChoices[static_cast<size_t> (i)] || fxNames;
                nativeModDetailReportedChoices[static_cast<size_t> (i)] = choice;
                reportNativeValue (e, nativeui::kModDetailControl + i, val, moved);
                nativeModDetailNavigation.report (link);
            }
            for (int i = 0; i < nativeui::kModDetailAppliesCount; ++i)
                reportNativeValue (e, nativeui::kModDetailApplies + i, nativeUiValue (nativeui::kModDetailApplies + i));
        }
        if (nativeModBoardDue.load (std::memory_order_acquire) && nativeModBoardDue.exchange (false, std::memory_order_acq_rel))
        {
            for (int i = 0; i < nativeui::liststate::kHandles; ++i)   // the row arrows, back arrow and pager flags before the cells and the list gate (CLAUDE.md page-load item 8)
                reportNativeValue (e, nativeui::kListState + i, nativeUiValue (nativeui::kListState + i));
            for (int i = 0; i < nativeui::modboard::kBaseRows; ++i)   // exact 0/1 current-choice flags per list row 
                reportNativeValue (e, nativeui::kListCurrent + i, nativeUiValue (nativeui::kListCurrent + i));
            for (int i = 0; i < nativeui::liststate::kMoreHandles; ++i)   // the current flags and arrows of rows 8 and 9 (kListMore)
                reportNativeValue (e, nativeui::kListMore + i, nativeUiValue (nativeui::kListMore + i));
            for (int i = 0; i < nativeui::liststate::kLateHandles; ++i)   // the current flag and the arrow of row 10 (after the cells of rows 8 .. 10)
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
        listNote (listIsUp());
        reportNativeValue (e, nativeui::kChoiceListOpen, nativeUiValue (nativeui::kChoiceListOpen));   // after the rows, their gates and names of the list (choiceListPoll)
        if (const int opener = choiceOpenerRearm.exchange (-1, std::memory_order_acq_rel); opener >= 0)
            reportNativeValue (e, opener, 0.0f, true);   // an opener is never stored: the host's copy of it goes back to 0 (the Button's tap is reset by the host at the end of the gesture, a toggle by Enter is not)
        for (uint32_t rest = nativeListStepRest.exchange (0, std::memory_order_acq_rel); rest != 0; rest &= rest - 1)   // a list field the wheel stepped: the host's copy rests again, so the next turn has room both ways
        {
            const int field = __builtin_ctz (rest);
            nativeListStepSeen[static_cast<size_t> (field)].store (0.0f, std::memory_order_release);
            reportNativeValue (e, nativeui::stepperOffset (nativeui::screenlist::OscSource + field), nativeui::screenlist::kRest, true);
        }
        for (int line = 0; line < nativeui::nativetext::kLines; ++line)
            reportNativeValue (e, nativeui::nativeTextHandle (line), nativeText.value (line));
        for (int line = 0; line < nativeui::nativetext::kMacroLines; ++line)
            reportNativeValue (e, nativeui::kMacroText + line, nativeMacroText.value (line));
        reportNativeValue (e, nativeui::kMacroSubpage, nativeMacroSubpage.load (std::memory_order_relaxed));
        for (int gate = 0; gate < nativeui::kTextGates; ++gate)
            reportNativeValue (e, nativeui::kTextGate + gate, nativeUiValue (nativeui::kTextGate + gate));
        reportNativeValue (e, nativeui::kTextEditContext, nativeUiValue (nativeui::kTextEditContext));
        reportNativeValue (e, nativeui::kTextEditText, nativeUiValue (nativeui::kTextEditText));
        if (nativeNoteMask.layout() != 0 || nativeNoteMaskDue.exchange (false, std::memory_order_acq_rel) || scaleOnNoteMask())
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
                               nativeModTargetAcks[field].exchange (false, std::memory_order_acq_rel) || (rebound && cell.target >= 0));
            names |= rebound && cell.target >= 0;
            nativeModTargets.report (link);
        }
        for (int field = n::kPageGate; field < n::kHandles; ++field)
        {
            const bool prevAck = nativeModTargetAcks[field].exchange (false, std::memory_order_acq_rel);
            reportNativeValue (e, base + field, nativeUiValue (base + field), field == n::kPrevPage && prevAck);
        }
        reportNativeValue (e, nativeui::kModSourceAddPosition, nativeUiValue (nativeui::kModSourceAddPosition));
        reportNativeValue (e, base + n::kView, view);
        if (names)
            requestNativeControlNames();
    }

    void nativeModPoll (AEffect* e)
    {
        const int modView = nativeMod.layout();
        const float view = static_cast<float> (modView) / nativeui::mod::kLastView;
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
        const bool changed = view != nativeUiReported[nativeui::kModView];
        reportNativeValue (e, nativeui::kModView, view);
        if (changed && modView == nativeui::mod::Detail)
            requestNativeControlNames();
    }

    void nativeVoicePoll (AEffect* e)
    {
        namespace v = nativeui::voice;
        if (! nativeVoice.layout())
        {
            nativeVoiceShownComplete = false;
            return;
        }
        const auto selected = nativeVoice.at (v::kValue);
        const bool entering = ! nativeVoiceShownComplete;
        // Only row and step are host selectors. The selected value is internal context for the shown cells.
        for (const int field : { v::kRow, v::kStep })
        {
            const auto snapshot = nativeVoice.at (field);
            if (snapshot.cell().target < 0)
                continue;
            reportNativeValue (e, nativeui::kVoiceSequence + field, nativeVoiceValue (field, snapshot.cell()), entering);
            if (nativeVoice.needsReport (snapshot))
                nativeVoice.report (snapshot);
        }
        // The shown cells: the rows of the selected step.
        if (selected.cell().target < 0) return;
        bool complete = true;
        for (int i = 0; i < v::kRows; ++i)
        {
            const int offset = nativeui::kVoiceShownRow + i;
            const auto link = nativeVoice.at (v::shownSlot (offset));
            const auto cell = link.cell();
            if (cell.target < 0 || cell.source != selected.cell().source)
            {
                complete = false;    // the overlay is publishing the next selection, retry its labels
                continue;
            }
            reportNativeValue (e, offset, qReadNorm (cell.target), entering);
            if (nativeVoice.needsReport (link)) nativeVoice.report (link);
        }
        nativeVoiceShownComplete = complete;
        if (complete && nativeVoice.needsReport (selected)) nativeVoice.report (selected);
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
        const bool fxNames = fxNamesMoved (nativeModReportedFx);
        for (int field = n::SourceGroup; field < n::kNavigation; ++field)
        {
            const auto snapshot = nativeModNavigation.at (field);
            const int choice = nativeModDisplayChoice (field, snapshot.cell());
            const bool moved = nativeModNavigation.needsReport (snapshot) || choice != nativeModReportedChoices[field] || fxNames;
            nativeModReportedChoices[field] = choice;
            reportNativeValue (e, base + field, nativeUiValue (base + field), moved);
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
        reportNativeValue (e, nativeui::kOscNoiseView, nativeUiValue (nativeui::kOscNoiseView));
        for (int c = 0; c < nativeui::ignored::kControls; ++c)
            reportNativeValue (e, nativeui::kIgnored + c, nativeUiValue (nativeui::kIgnored + c));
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
#if MPCKIT_DEV_LOG
        logHostReads();
#endif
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
        hostTexts.valid = false;   // the host reads the names of the new state by itself: what it holds is not what we sent last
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

    static constexpr int kReasonProgramName = 1, kReasonMacroNames = 2, kReasonQGroup = 4, kReasonNativeControl = 8, kReasonShownText = 16;
    static std::string reasonNames (int reasons)
    {
        static const char* const names[5] = { "programName", "macroNames", "qGroup", "nativeControl", "shownText" };
        std::string out;
        for (int b = 0; b < 5; ++b)
            if (reasons & (1 << b))
                out += (out.empty() ? "" : "+") + std::string (names[b]);
        return out;
    }
    int proxyReasons = 0;   // display thread only: the reasons of the pending refresh (developer log)
#if MPCKIT_DEV_LOG
    // How long the host reads the parameter list after a refresh: it serves no touch in that time.
    std::atomic<int> hostReads { 0 };
    std::atomic<long long> hostReadFirstMs { 0 }, hostReadLastMs { 0 };
    void noteHostRead() noexcept
    {
        const long long now = steadyMs();
        if (hostReads.fetch_add (1, std::memory_order_relaxed) == 0)
            hostReadFirstMs.store (now, std::memory_order_relaxed);
        hostReadLastMs.store (now, std::memory_order_relaxed);
    }
    void logHostReads()
    {
        if (hostReads.load (std::memory_order_relaxed) < 100 || steadyMs() - hostReadLastMs.load (std::memory_order_relaxed) < 150)
            return;
        const int calls = hostReads.exchange (0, std::memory_order_relaxed);
        MPCKIT_LOG ("perf", info, "hostRead calls=%d span=%lldms ended=%lldms ago", calls,
                    hostReadLastMs.load (std::memory_order_relaxed) - hostReadFirstMs.load (std::memory_order_relaxed), steadyMs() - hostReadLastMs.load (std::memory_order_relaxed));
    }
#endif

    // Allow one primary-frame update before asking the MPC to rebuild parameter menus,
    // and coalesce rapid page/control bursts onto the trailing-edge settle window.
    bool requestNativeControlNames (int reason = kReasonNativeControl)
    {
        if (! requestProxyNames (reason))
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

    HostTexts readHostTexts();
    VstIntPtr hostName (int host, char (&text)[synthyboy_mpc::kParamStrBytes]);

    /** The pending refresh is to be sent now. A refresh makes the host read its whole parameter list again and it serves no touch in that time (m-1323). One that would bring nothing new is dropped. A name the
        skin draws is brought at once, and so are the Q-Link names on a device that shows them all the time. Everything else shows only while a Q-Link turns: it waits for that, or for a rested touch screen. */
    bool hostTextsDue()
    {
        const HostTexts now = readHostTexts();
        const bool turning = qNameWanted.exchange (false, std::memory_order_acq_rel);
        if (! hostTexts.valid || now.drawn != hostTexts.drawn)
            return true;
        const bool qNames = now.qNames != hostTexts.qNames;
        if (! qNames && now.others == hostTexts.others)
        {
            MPCKIT_LOG ("perf", info, "refreshSuppressed reason=%s same names", reasonNames (proxyReasons).c_str());
            pageSwitchNamesPending = false;
            proxyNamesRequestedAt = -1;
            proxyReasons = 0;
            return false;
        }
        return (qNames && (synthyboy_mpc::ui::QGroup::wideDevice() || turning)) || steadyMs() - std::max (overlayLastTouchMs(), proxyNamesRequestedAt) >= touchRestMs;
    }

    void flushProxyNames (AEffect* e)
    {
        if (proxyNamesRequestedAt < 0)
            return;
        // A full metadata refresh rebuilds the MPC menus and postpones the primary-plane redraw: a page switch is refreshed by the display tick after the one that raised it (the new controls were published
        // before), never by a timer. A program change does not get here (program epoch).
        if (pageSwitchNamesPending && proxyFlushTick <= proxyNamesRequestTick + 1)
            return;
        if ((proxyReasons & ~(kReasonQGroup | kReasonNativeControl | kReasonMacroNames)) == 0 && ! hostTextsDue())
            return;
        pageSwitchNamesPending = false;
        proxyNamesRequestedAt = -1;
        const int reasons = std::exchange (proxyReasons, 0);
        hostTexts = readHostTexts();
        qNotifyGroup (e, reasons);
    }

    static constexpr VstInt32 playBase() noexcept { return reservedParamIndex() + 1; }   // "Play Osc"; "Play Env" and "Play LFO" follow, then the proxies
    static bool isPlayParam (VstInt32 index) noexcept { return index >= playBase() && index < playBase() + synthyboy_mpc::play::kParams; }
    static bool isPlaySelector (VstInt32 index) noexcept { return index >= playBase() && index < playBase() + synthyboy_mpc::play::kSelectors; }
    static int playProxyOf (VstInt32 index) noexcept { return index - playBase() - synthyboy_mpc::play::kSelectors; }   // 0 .. 23
    static int playGroupOfProxy (int proxy) noexcept { return proxy / synthyboy_mpc::play::kSlots; }
    static int playSlotOfProxy (int proxy) noexcept { return proxy % synthyboy_mpc::play::kSlots; }
    enum class PlayProxyAccess { Read, Write };
    /** Real parameter of the selected instance. */
    int playRealOf (int proxy, PlayProxyAccess access = PlayProxyAccess::Read) const noexcept
    {
        namespace pl = synthyboy_mpc::play;
        const int g = playGroupOfProxy (proxy);
        const int instance = playSel[g].load (std::memory_order_relaxed);
        const int slot = playSlotOfProxy (proxy);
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
        const bool initial = ! playLastValid;
        if (initial)
        {
            // RND can be restored before the first poll. A cached zero
            // would suppress its first announcement to the compact skin.
            nativeUiReported[nativeui::kPlayLfoStandard] = -1.0f;
            playLastValid = true;
        }
        for (int g = 0; g < pl::kGroups; ++g)
        {
            const bool force = playGroupDue[g].exchange (false, std::memory_order_acq_rel);
            if (force)
                if (const int selector = synthyboy_mpc::hostmap::internalToHost (firstParam + g); selector >= 0)
                    audioMaster (e, audioMasterAutomate, selector, 0, nullptr, pl::selectorNormalised (g, playSel[g].load (std::memory_order_relaxed)));
            for (int s = 0; s < pl::kSlots; ++s)
            {
                const int p = g * pl::kSlots + s;
                const int host = synthyboy_mpc::hostmap::internalToHost (firstParam + pl::kSelectors + p);
                if (host < 0)
                    continue;   // Internal slots without a skin proxy have no host reports.
                const int real = playRealOf (p);
                const float v = playTargetValue (real);
                if (! initial && ! force && playLastTarget[p] == real && std::fabs (v - playLast[p].load (std::memory_order_relaxed)) <= 1.0e-6f)
                    continue;
                playLastTarget[p] = real;
                playLast[p].store (v, std::memory_order_relaxed);
                if (force || ! initial)
                    audioMaster (e, audioMasterAutomate, host, 0, nullptr, v);
            }
        }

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

