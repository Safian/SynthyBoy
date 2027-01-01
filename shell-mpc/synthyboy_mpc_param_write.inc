// SynthyBoy - MPC VST2 shell: the parameter writes: the engine parameters (writeRealParam) and the internal parameters (setInternalParameter, with one handler per range of native UI handles).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A textual part of synthyboy_mpc.cpp (one translation unit).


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

    if (inst->engine)
        inst->publishParam (index);
}

/** True while applyChoiceSelection () forwards a host-list row to pluginSetParameter () on this thread (the FX banks keep such a choice across the tab being left). */
static thread_local bool applyingListChoice = false;

/** A handle only the plugin writes (its texts, gates, presentation, read-only facts and flags): a host write changes nothing. */
static void nativeWriteIgnored (PluginInstance*, VstInt32, int, float)
{
}

/** The FX parameter, kind and domain handles and the Filter style menus. */
static void nativeWriteFxValue (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (offset == nativeui::kFilterStyleMode)
        return;
    if (offset == nativeui::kFilterStyleMenu)
    {
        inst->writeFilterStyleRow (parameter);
        return;
    }
    const auto menu = inst->nativeFilterMenu (offset);
    if (menu.slot >= 0)
    {
        if (inst->nativeFilter.hasPending (menu.slot) || std::fabs (parameter - inst->nativeFxValue (menu.cell())) > 1.0e-6f)
            inst->nativeFilter.postForPreset (menu, parameter, inst->stateGeneration.load (std::memory_order_acquire));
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

/** The values of the LFO tab. */
static void nativeWriteLfoBase (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = offset - nativeui::kLfoBase;
    const auto active = inst->nativeLfo.publication();
    if (active && std::fabs (parameter - inst->nativeLfo.value (field)) > 1.0e-6f)
    {
        MPCKIT_LOG ("host-edit", info, "native input instance=%u lfoField=%d revision=%u norm=%.9g",
                    inst->logId, field, static_cast<unsigned> (active >> 32), static_cast<double> (parameter));
        inst->nativeLfo.post (field, parameter, active);
    }
}

/** The values of the Filter tab. */
static void nativeWriteFilterBase (PluginInstance* inst, [[maybe_unused]] VstInt32 index, int offset, float parameter)
{
    const int slot = offset - nativeui::kFilterValueBase;
    const auto binding = inst->nativeFilter.at (slot);
    if (slot >= 0 && slot < nativeui::FilterSlots && slot != nativeui::FilterModel && slot != nativeui::FilterStyle
        && (std::fabs (parameter - inst->nativeFilterValue (slot, binding.cell())) > 1.0e-6f
            || (slot != nativeui::FilterAction && inst->nativeFilter.hasPending (slot))))
    {
        if (binding.cell().target < 0)
            return;   // an inactive cell only shows a value
        MPCKIT_LOG ("host-edit", info, "setParameter instance=%u index=%d filterSlot=%s target=%d norm=%.9g",
                    inst->logId, static_cast<int> (index), nativeui::kFilterNames[slot], binding.cell().target,
                    static_cast<double> (parameter));
        inst->nativeFilter.postForPreset (binding, parameter, inst->stateGeneration.load (std::memory_order_acquire));
    }
}

/** The values of the oscillator tab. */
static void nativeWriteOscBase (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    inst->nativeOsc.post (offset - nativeui::kOscBase, parameter);
}

/** The fields of the Mod matrix page. */
static void nativeWriteModEditor (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (offset < nativeui::kModFields)
        return;
    const auto snapshot = inst->nativeMod.at (offset - nativeui::kModFields);
    const int target = snapshot.cell().target;
    if (target >= 0 && std::fabs (parameter - inst->qReadNorm (target)) > 1.0e-6f)
        inst->nativeMod.post (snapshot, parameter);
    return;
}

/** The fields of the envelope editor. */
static void nativeWriteEnvEditor (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (offset < nativeui::kEnvFields)
        return;
    // The comparison and the queued gesture must refer to the same binding.
    const int field = offset - nativeui::kEnvFields;
    const auto snapshot = inst->nativeEnvEditor.at (field);
    const int target = snapshot.cell().target;
    if (std::fabs (parameter - inst->nativeEnvValue (field, target)) > 1.0e-6f)
    {
        MPCKIT_LOG ("host-edit", info, "native input instance=%u envField=%d target=%d norm=%.9g",
                    inst->logId, field, target, static_cast<double> (parameter));
        inst->nativeEnvEditor.post (snapshot, parameter);
    }
    return;
}

/** The navigation of the Mod matrix page. */
static void nativeWriteModNavigation (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace n = nativeui::mod;
    const int field = offset - nativeui::kModNavigation;
    if (inst->nativeModNavigation.suspended())
        return;   // a left tab: a stale event must not request a list
    if (const int opener = nativeui::stepperOf (offset); opener >= 0)
    {
        if (inst->nativeModNavigation.at (field).cell().target >= 0)
            inst->stepNativeList (opener, parameter);
        return;
    }
    const bool changed = field >= n::Add ? parameter >= 0.5f
        : std::fabs (parameter - inst->nativeModNavigationValue (field)) > 1.0e-6f;
    if (changed)
        inst->nativeModNavigation.post (inst->nativeModNavigation.at (field), parameter);
}

/** A shown cell of the Voice sequence: the engine parameter it stands for, written as an edit of the page (the host learns it on the engine parameter). */
static void nativeWriteVoiceShown (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (! inst->voiceControlEnabled()) return;
    const auto cell = inst->nativeVoice.at (nativeui::voice::shownSlot (offset));
    if (cell.cell().target >= 0 && (inst->nativeVoice.hasPending (cell.slot) || std::fabs (parameter - inst->qReadNorm (cell.cell().target)) > 1.0e-6f))
        inst->nativeVoice.postForPreset (cell, parameter, inst->stateGeneration.load (std::memory_order_acquire));
}

/** The controls of the Voice sequence page. */
static void nativeWriteVoiceSequence (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (! inst->voiceControlEnabled()) return;
    const auto cell = inst->nativeVoice.at (offset - nativeui::kVoiceSequence);
    if (inst->nativeVoice.hasPending (cell.slot) || std::fabs (parameter - inst->nativeVoiceValue (cell.slot, cell.cell())) > 1.0e-6f)
        inst->nativeVoice.postForPreset (cell, parameter, inst->stateGeneration.load (std::memory_order_acquire));
    return;
}

/** The power of an oscillator (one handle per source). */
static void nativeWriteOscPower (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    inst->nativeOsc.postPower (offset - nativeui::kOscPower + 1, parameter);
    return;
}

/** The Master output fields (limiter, clear clip), taken while the Master tab is shown. */
static void nativeWriteMasterOutput (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace m = nativeui::master;
    const int field = offset - nativeui::kMasterOutput;
    if (inst->nativeMasterView.load (std::memory_order_relaxed) == m::Main
        && std::isfinite (parameter))
    {
        if (field == m::Limiter && (parameter >= 0.5f) != inst->outputStage.limiter())
            inst->setOutputLimiter (parameter >= 0.5f);
        else if (field == m::Clip)
        {
            // The meter owns the light. A tap while dark must not latch it or clear a future peak.
            const bool lit = inst->nativeMasterClip.load (std::memory_order_relaxed);
            if ((parameter >= 0.5f) == lit)
                return;
            if (lit)
                inst->nativeMasterClearPending.store (true, std::memory_order_relaxed);
            inst->nativeMasterClearAck.store (true, std::memory_order_relaxed);
        }
    }
    return;
}

/** The settings of the oscillator pages. */
static void nativeWriteOscSettings (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = PluginInstance::nativeOscSettingField (offset);
    const auto snapshot = inst->nativeOscSettings.at (field);
    const auto cell = snapshot.cell();
    if (inst->nativeOsc.snapshot().powered() && cell.kind == nativeui::osc::SettingsSource
        && field == nativeui::osc::kSettings + nativeui::osc::AbcSource)
    {
        if (! inst->nativeOscSettings.suspended())
            inst->stepNativeList (nativeui::screenlist::OscSource, parameter);
        return;
    }
    if (inst->nativeOsc.snapshot().powered() && cell.target >= 0
        && (std::fabs (parameter - inst->nativeOscSettingValue (cell)) > 1.0e-6f
            || (! nativeui::osc::settingsAction (cell.kind) && inst->nativeOscSettings.hasPending (field))))
    {
        MPCKIT_LOG ("host-edit", info, "native input instance=%u oscField=%d target=%d norm=%.9g",
                    inst->logId, field, cell.target, static_cast<double> (parameter));
        inst->nativeOscSettings.post (snapshot, parameter);
    }
    return;
}

/** The routing of an oscillator (one handle per source). */
static void nativeWriteOscRouting (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    inst->nativeOsc.post (nativeui::osc::kRouting, parameter, offset - nativeui::kOscRoutingBySource + 1);
    return;
}

/** The header of the FX panel and its choices (one retargeted header: the handle is the field). */
static void nativeWriteFxHeader (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace h = nativeui::fxheader;
    const int field = offset - nativeui::kFxHeader;   // ONE retargeted header: the handle is the field
    if (! std::isfinite (parameter) || field >= h::kFields)
        return;
    if (h::State::isChoiceField (field))
    {
        // a panel choice (the effect's parameter, or the Compressor BAND): only while the effect is on (the off veil covers the panel)
        const auto link = inst->nativeFxChoices.at ((field - h::Choice0) / 4);
        // Compressor BAND stores a view-local sentinel in both indices. The kind
        // identifies a grouped filter style without indexing the parameter table.
        if (nativeui::fxStyleModel (link.cell().kind) >= 0)
        {
            // a row of the grouped list is a (model, style) pair, from the list and from the wheel alike: a row that keeps the style number still changes the model
            if (inst->nativeFxHeader.state().on() && std::fabs (parameter - inst->nativeFxChoiceValue (field)) > 1.0e-6f)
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

/** The values of the LFO shape editor. */
static void nativeWriteLfoEditor (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace n = nativeui::lfoeditor;
    const int field = offset - nativeui::kLfoEditor - n::kValues;
    if (field >= 0 && field < n::kCount
        && std::fabs (parameter - inst->nativeLfoEditor.value (field)) > 1.0e-6f)
    {
        // SHAPES and MORE open the host list popup of the screen.
        if ((field == n::kShapes || field == n::kMore) && (parameter < 0.5f || ! inst->tryRequestScreenList()))
            return;
        inst->nativeLfoEditor.post (inst->nativeLfoEditor.at (field), parameter);
    }
    return;
}

/** The step editor of the ARP / SEQ page. A row of MORE arrives while the list hides the page. */
static void nativeWriteSeqEditor (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = offset - nativeui::kSeqEditor;
    auto& bank = inst->nativeSeqEditor;
    if (field < 0 || field >= nativeui::seqeditor::kHandles || nativeui::seqeditor::isReadout (field) || std::fabs (parameter - bank.value (field)) <= 1.0e-6f)
        return;
    if (! applyingListChoice)
        bank.postForPreset (bank.at (field), parameter, inst->stateGeneration.load (std::memory_order_acquire));
    else if (bank.matches (inst->stateGeneration.load (std::memory_order_acquire)))
        bank.postList (bank.at (field), parameter);
}

/** The tiles of the FX chain. */
static void nativeWriteFxChain (PluginInstance* inst, VstInt32, int offset, float parameter)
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

/** The LFO detail page. */
static void nativeWriteLfoDetail (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = nativeui::lfodetail::handleField (offset - nativeui::kLfoDetail);
    if (field >= 0 && std::fabs (parameter - inst->nativeLfoDetail.value (field)) > 1.0e-6f)
        inst->nativeLfoDetail.post (inst->nativeLfoDetail.at (field), parameter);
    return;
}

/** The envelope and LFO controls of the Play page (also its standard-sync and retrig handles); a handle that maps to no field changes nothing. */
static void nativeWritePlayEnvLfo (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = PluginInstance::nativePlayEnvLfoField (offset);
    if (field >= 0 && std::fabs (parameter - inst->nativePlayEnvLfoValue (field)) > 1.0e-6f)
        inst->nativePlayEnvLfo.post (field, parameter, inst->stateGeneration.load (std::memory_order_acquire),
                                     inst->playEnvLfoRevision.load (std::memory_order_acquire));
    return;
}

/** The oscillator controls of the Play page. */
static void nativeWritePlayOsc (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace n = nativeui::playoscui;
    const int selected = inst->playSel[0].load (std::memory_order_acquire);
    if (const int field = PluginInstance::playOscShownField (offset, selected); field >= 0)
    {
        if (offset == nativeui::kPlayOscType)
            return;   // a caption
        if (selected > 0 && std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
            inst->nativePlayOsc.post (selected, field, parameter,
                inst->stateGeneration.load (std::memory_order_acquire), inst->playOscSelectionRev.load (std::memory_order_acquire));
        return;
    }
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

/** The controls and menus of the oscillator detail pages. */
static void nativeWriteOscDetail (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace n = nativeui::oscdetail;
    const int handle = offset - nativeui::kOscDetail;
    const uint64_t preset = inst->stateGeneration.load (std::memory_order_acquire);
    if (handle != n::kView && (handle < n::kKind || handle >= n::kNavigation))
    {
        const int detField = PluginInstance::oscDetailField (handle);
        const auto snapshot = inst->nativeOscDetail.at (detField);
        const auto cell = snapshot.cell();
        const bool readOnly = handle < n::kKind && cell.kind == n::Gate;
        if (handle < n::kKind && cell.kind == n::Choice)
        {
            // a list field: the wheel writes the parameter as a row of the list does
            if (cell.target >= 0 && std::fabs (parameter - inst->oscDetailValue (handle, cell)) > 1.0e-6f)
            {
                inst->uiWrite (cell.target, parameter);
                inst->preparedOscDetailDue.store (true, std::memory_order_release);
            }
            return;
        }
        if (! readOnly && std::fabs (parameter - inst->oscDetailValue (handle, cell)) > 1.0e-6f)
        {
            if (cell.kind == n::Action && detField == n::kLoad && parameter >= 0.5f)
                if (! inst->tryRequestScreenList())
                    return;
            MPCKIT_LOG ("host-edit", info, "native input instance=%u oscDetail=%d target=%d norm=%.9g announced=%d suspended=%d",
                        inst->logId, detField, cell.target, static_cast<double> (parameter), inst->nativeOscDetail.needsReport (snapshot) ? 0 : 1,
                        inst->nativeOscDetail.suspended() ? 1 : 0);
            inst->nativeOscDetail.post (snapshot, parameter, preset);
        }
    }
    return;
}

/** The buttons of the PZ toolbar and the dual-response availability. */
static void nativeWritePzToolbar (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    int slot = nativeui::pzActionSlot (offset);
    if (slot >= 0 && (inst->nativePzPresentation.load (std::memory_order_acquire) & 3) == 2)
        slot |= 1;   // the toolbar of Filter 2: the same buttons, its slots
    if (slot >= 0 && parameter >= 0.5f && inst->nativePzToolbarPreset.load (std::memory_order_acquire)
            == inst->stateGeneration.load (std::memory_order_acquire))
        inst->nativePzActions.post (inst->nativePzActions.at (slot), parameter);
    return;
}

/** The presentation handles of the oscillator detail page (the root Load button). */
static void nativeWriteOscDetailPresentation (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (offset == nativeui::kOscRootLoad && parameter >= 0.5f)
    {
        const auto load = inst->nativeOscDetail.at (nativeui::oscdetail::kRootLoad);
        if (load.cell().target >= 0 && inst->tryRequestScreenList())
        {
            inst->nativeOscDetail.post (load, parameter, inst->stateGeneration.load (std::memory_order_acquire));
        }
    }
    return;
}

static void openNativeChoice (PluginInstance* inst, int offset, int slot)
{
    inst->choiceOpenerRearm.store (offset, std::memory_order_release);
    const int handle = nativeui::choicelist::slotHandle (slot);
    if (handle < 0)
        return;
    // the IMPULSE field of Convolve: its list goes on into the folders a file can be loaded from, so the page owns it (overlay/impulse_list.h)
    namespace h = nativeui::fxheader;
    if (const int field = handle - inst->nativeUiBase() - nativeui::kFxHeader; field >= 0 && field < h::kFields && h::State::isChoiceField (field)
        && inst->nativeFxHeader.state().on() && inst->nativeFxChoices.at ((field - h::Choice0) / 4).cell().kind == nativeui::kFxFirstDomain + nativeui::kFxConvolveIr)
    {
        if (! inst->listIsUp())
        {
            inst->impulseBrowseDue.store (true, std::memory_order_release);   // before the request: the page may take it at once
            inst->tryRequestScreenList();
        }
        return;
    }
    // Ignore repeated opener writes for the already-open slot (e.g. Data Dial turns on a focused dropdown).
    if (inst->choiceListOpen.load (std::memory_order_acquire)
        && inst->choiceDiagSlot.load (std::memory_order_relaxed) == slot)
        return;
    inst->choiceDiagWrites.fetch_add (1, std::memory_order_relaxed);
    inst->choiceDiagWriteSlot.store (slot, std::memory_order_relaxed);
    // The point source needs the live selection under the popup.
    const int choice = handle - inst->nativeUiBase();
    const bool keepsEditor = nativeui::isOscDetailOffset (choice) || (choice >= nativeui::kFilterValueBase && choice < nativeui::kFilterIndicatorBase)
        || nativeui::isSeqEditorOffset (choice) || nativeui::isLfoPickOffset (choice);
    inst->overlayView.cancelScreenListClose();
    inst->choiceListKeepsEditor.store (keepsEditor, std::memory_order_release);
    const nativeui::choicelist::ChoiceList::Origin origin {
        inst->nativeScreen.load (std::memory_order_acquire), inst->stateGeneration.load (std::memory_order_acquire), true };
    inst->choiceSession->post (slot, 0, nativeui::choicelist::kSlots, inst->nativeMixerActive.load (std::memory_order_relaxed) ? 1u : 0u, &origin);
}

/** The shared Targets and Modulations pages. */
static void nativeWriteModTargets (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace n = nativeui::targets;
    const int field = offset - nativeui::kModTargets;
    if (field == n::kPrevPage)
    {
        // Previous: the skin button writes 1 here; the Page cell takes it as a step down (0), Next (actionbutton::NextTargetPage) as a step up (1)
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
        {
            if (cell.target != n::ScreenAdd)
            {
                // Re-arm the actual row button. The slot has no separate host opener.
                namespace pick = nativeui::lfopick;
                namespace cl = nativeui::choicelist;
                constexpr int base = PluginInstance::nativeUiBase() + nativeui::kLfoPick;
                constexpr int source = cl::slotOfHandle (base + pick::fieldHandle (pick::AddSourceChoice));
                constexpr int target = cl::slotOfHandle (base + pick::fieldHandle (pick::Target));
                static_assert (source >= 0 && target >= 0);
                if (inst->nativeModTargets.canOpenPicker (link, inst->stateGeneration.load (std::memory_order_acquire)))
                    openNativeChoice (inst, offset, cell.target == n::PickTarget ? target : source);
                return;
            }
            if (! inst->tryRequestScreenList())
                return;
        }
        inst->nativeModTargets.post (link, parameter, inst->stateGeneration.load (std::memory_order_acquire));
    }
    return;
}

/** A target row of the Macros tab. */
static void nativeWriteMacroTarget (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const auto link = inst->nativeMacroTargets.at (offset - nativeui::kMacroTarget);
    if (parameter >= 0.5f && inst->nativeMacroTargetPreset.load (std::memory_order_acquire)
                            == inst->stateGeneration.load (std::memory_order_acquire))
        inst->nativeMacroTargets.post (link, parameter);
    return;
}

/** The Solo and Mute buttons of the Mixer strips. */
static void nativeWriteMixerControl (PluginInstance* inst, VstInt32, int offset, float parameter)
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

/** The controls of the slot detail page of the Mod tab. */
static void nativeWriteModDetailControl (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = offset - nativeui::kModDetailControl;
    if (field == nativeui::moddetail::Delete)
    {
        // Only a new edge of the reported slot can arm (0 -> 1) or confirm (1 -> 0).
        // Both issue a single request to the editor, which owns the confirmation state.
        const auto link = inst->nativeModDetailNavigation.at (field);
        if (std::isfinite (parameter) && (parameter >= 0.5f) != (link.cell().source > 0))
            inst->nativeModDetailNavigation.post (link, 1.0f);
        return;
    }
    const auto link = inst->nativeModDetailNavigation.at (field);
    if (const int opener = nativeui::stepperOf (offset); opener >= 0)
    {
        if (link.cell().target >= 0)
            inst->stepNativeList (opener, parameter);
        return;
    }
    if (parameter >= 0.5f)
        inst->nativeModDetailNavigation.post (link, parameter);
}

/** The cells of a list page (the logical fields of modboard). */
static void nativeWriteModBoardControl (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = nativeui::modBoardField (offset);
    if (field >= nativeui::modboard::ListGate || field == nativeui::modboard::Gate)
        return;
    if (field >= nativeui::modboard::ListRow && parameter < 0.5f)
        return;
    if (field == nativeui::modboard::Group && parameter >= 0.5f)
        if (! inst->tryRequestScreenList())
            return;
    const auto link = inst->nativeModBoard.at (field);
    inst->nativeModBoard.post (link, parameter);
    return;
}

/** The scale-input button of the Tuning page. */
static void nativeWriteMasterScaleInput (PluginInstance* inst, VstInt32, int, float parameter)
{
    int mode = inst->scaleInput.load();
    if (parameter >= 0.5f && mode == PluginInstance::ScaleInputOff)
    {
#if MPCKIT_DEV_LOG
        inst->scaleInputLogged.store (0);
#endif
        inst->scaleInput.compare_exchange_strong (mode, PluginInstance::ScaleInputArmed);
    }
    else if (parameter < 0.5f)
        while (mode >= PluginInstance::ScaleInputArmed
               && !inst->scaleInput.compare_exchange_weak (mode, PluginInstance::ScaleInputOff)) {}
    return;
}

/** The routing menu of the Filter tab. */
static void nativeWriteFilterChainMenu (PluginInstance* inst, VstInt32, int, float parameter)
{
    if (! std::isfinite (parameter) || parameter < 0.0f || parameter > 1.0f || inst->nativeFilterView.load (std::memory_order_acquire) == 0 || inst->nativeFilter.suspended()
        || ! inst->nativeFilter.matches (inst->stateGeneration.load (std::memory_order_acquire)))
        return;
    const int choice = static_cast<int> (std::lround (parameter * nativeui::kFilterChainLastChoice));
    const auto* route = synthyboy::findParamByKey ("filter.routing");
    if (route != nullptr)
        inst->uiWrite (static_cast<int> (route - synthyboy::paramTable()), static_cast<float> (choice) / nativeui::kFilterChainLastChoice);
    return;
}

/** The action of the LFO targets list. */
static void nativeWriteLfoTargetsAction (PluginInstance* inst, VstInt32, int, float parameter)
{
    if (parameter > 0.5f && parameter <= 1.0f)
        inst->nativeLfo.postTargets();
}

/** The band lanes of an FX splitter. */
static void nativeWriteFxBands (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (std::fabs (parameter - inst->nativeUiValue (offset)) > 1.0e-6f)
    {
        const auto generation = inst->stateGeneration.load (std::memory_order_acquire);
        if (applyingListChoice)
            inst->nativeFxBands.postList (offset - nativeui::kFxBandLanes, parameter, generation);   // the list hid the page, as in the chain row
        else
            inst->nativeFxBands.post (offset - nativeui::kFxBandLanes, parameter, generation);
    }
    return;
}

/** The host choices of the LFO (native_lfo_pick.h). */
static void nativeWriteLfoPick (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = nativeui::lfopick::handleField (offset - nativeui::kLfoPick);
    // An explicit NONE leaf must clear a mixed-source selection, although its published index is already zero.
    const bool explicitNone = applyingListChoice && field == nativeui::lfopick::Source && parameter == 0.0f;
    if (field >= 0 && std::isfinite (parameter) && (explicitNone || std::fabs (parameter - inst->nativeLfoPick.value (field)) > 1.0e-6f))
        inst->nativeLfoPick.post (inst->nativeLfoPick.at (field), parameter);
    return;
}

/** The twelve notes of the transpose snap; the gate is read-only. */
static void nativeWriteNoteMask (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    const int field = offset - nativeui::kNoteMask;
    if (field < nativeui::kNoteMaskHandles - 1)   // the gate is read-only
        inst->nativeNoteMask.post (inst->nativeNoteMask.at (field), parameter);
    return;
}

/** A key of the native keyboard: the codes of one tap come twice, the port debounces them. */
static void nativeWriteTextKey (PluginInstance* inst, VstInt32, int, float parameter)
{
    inst->nativeTextKeys.post (synthyboy_mpc::textentry::keyOfValue (parameter, nativeui::kTextEditKeys));
    return;
}

/** The buttons that open a list and have no value: they open it by their own handle, which always reads 0. */
static constexpr bool isMenuOpener (int offset) noexcept
{
    using namespace nativeui;
    return offset == kLfoEditor + lfoeditor::kValues + lfoeditor::kShapes || offset == kLfoEditor + lfoeditor::kValues + lfoeditor::kMore || offset == kModTargets + targets::Add
        || offset == kOscDetail + oscdetail::kNavigation + 1 || offset == kOscRootLoad || modBoardField (offset) == modboard::Group;
}

/** An opener of a list a page owns (nativeui::screenlist): one tap comes as 1.0 (twice) and 0.0 at the end of the gesture, a press of the wheel as 1.0; never stored. */
static void nativeWriteScreenOpener (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace s = nativeui::screenlist;
    if (! (parameter > 0.5f))
        return;
    inst->choiceOpenerRearm.store (offset, std::memory_order_release);
    const int opener = offset - nativeui::kScreenOpener;
    if (opener < s::OscSource)
    {
        if (inst->tryRequestScreenList())
            inst->playListPort.postPlay (opener - s::Play + 1);
    }
    else if (opener == s::OscSource)
    {
        const auto snapshot = inst->nativeOscSettings.at (nativeui::osc::kSettings + nativeui::osc::AbcSource);
        if (inst->nativeOsc.snapshot().powered() && ! inst->listIsUp() && inst->nativeOscSettings.postSourceOpener (snapshot, parameter))
            inst->requestScreenList();
    }
    else if (opener <= s::DetailAux)
    {
        const auto snapshot = inst->nativeModDetailNavigation.at (nativeui::stepperOffset (opener) - nativeui::kModDetailControl);
        if (! inst->nativeModDetailNavigation.suspended() && snapshot.cell().target >= 0 && inst->tryRequestScreenList())
            inst->nativeModDetailNavigation.storePendingUnreported (snapshot, 1.0f);
    }
    else
    {
        const auto snapshot = inst->nativeModNavigation.at (nativeui::stepperOffset (opener) - nativeui::kModNavigation);
        if (! inst->nativeModNavigation.suspended() && snapshot.cell().target >= 0 && inst->tryRequestScreenList())
            inst->nativeModNavigation.storePendingUnreported (snapshot, 1.0f);
    }
}

/** One step of POINT in the editor that is shown, the LFO shape editor or the curve page; from no single selected point the first step selects point 1. It stops at the ends. */
static void nativeStepPoint (PluginInstance* inst, int step, uint64_t generation)
{
    if (const auto lfo = inst->nativeLfoEditor.display(); lfo.shown)
    {
        namespace n = nativeui::lfoeditor;
        const auto range = n::rangeOf (n::kPoint, lfo.points, lfo.scale);
        const int next = static_cast<int> (range.decode (inst->nativeLfoEditor.displayValue (n::kPoint))) + step;
        if (next >= 1 && next <= lfo.points)
            inst->nativeLfoEditor.post (inst->nativeLfoEditor.at (n::kPoint), range.encode (next));
        return;
    }
    const auto binding = inst->nativeFilter.at (nativeui::FilterPoint);
    if (binding.cell().target < 0)
        return;
    const auto domain = synthyboy_mpc::ui::scurve::numericDomain (0, static_cast<int> (inst->nativeFilterCurve[nativeui::kFilterCurvePoints].load (std::memory_order_relaxed)));
    const float span = static_cast<float> (domain.max - domain.min);
    float value = inst->nativeFilterCurve[0].load (std::memory_order_relaxed);
    inst->nativeFilter.peekPending (binding, value);   // a second tap before the page took the first
    const int next = static_cast<int> (std::lround (value * span)) + step;
    if (next >= 0 && next <= domain.max - domain.min)
        inst->nativeFilter.postForPreset (binding, static_cast<float> (next) / span, generation);
}

/** A button with a handle of its own that writes one fixed value of a shared handle (nativeui::actionbutton); never stored. */
static void nativeWriteActionButton (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    namespace a = nativeui::actionbutton;
    if (! (parameter > 0.5f))
        return;
    inst->choiceOpenerRearm.store (offset, std::memory_order_release);   // a press of the wheel toggles it: the host's copy goes back to 0
    const uint32_t generation = inst->stateGeneration.load (std::memory_order_acquire);
    const int button = offset - nativeui::kActionButton;
    if (button < a::NextTargetPage)
    {
        static constexpr int kActions[] = { nativeui::FilterInit, nativeui::FilterUndo, nativeui::FilterDelete, nativeui::FilterTargets, nativeui::FilterBoth, nativeui::FilterEditPz };
        static_assert (std::size (kActions) == a::NextTargetPage);
        const auto binding = inst->nativeFilter.at (nativeui::FilterAction);
        if (binding.cell().target >= 0)
            inst->nativeFilter.postForPreset (binding, static_cast<float> (kActions[button]) / static_cast<float> (nativeui::FilterLastAction), generation);
    }
    else if (button == a::NextTargetPage)
    {
        const auto page = inst->nativeModTargets.at (nativeui::targets::Page);
        if (page.cell().target >= 0)
            inst->nativeModTargets.post (page, 1.0f, generation);
    }
    else if (button == a::kPointPrevious || button == a::kPointNext)
        nativeStepPoint (inst, button == a::kPointNext ? 1 : -1, generation);
    else
        inst->nativeModBoard.post (inst->nativeModBoard.at (nativeui::modboard::Source),
                                   static_cast<float> (a::kSources[button - a::FirstSource]) / static_cast<float> (synthyboy::modSourceCount()));
}

/** An opener of a choice list: one tap comes as 1.0 (twice, ChoiceList debounces it) and 0.0 at the end of the gesture; never stored. */
static void nativeWriteChoiceListOpener (PluginInstance* inst, VstInt32, int offset, float parameter)
{
    if (parameter > 0.5f)
        openNativeChoice (inst, offset, nativeui::choiceListSlotOfOffset (offset));
}

/** The content undo revision the host automates with the physical UNDO / REDO (applied by contentUndoPoll () on the display thread). */
static void nativeWriteContentUndoRev (PluginInstance* inst, VstInt32, int, float parameter)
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

/** The wavetable display view radio group (2D, STACK). */
static void nativeWriteOscWaveView (PluginInstance* inst, VstInt32, int, float parameter)
{
    if (std::isfinite (parameter))
        inst->tabViewState[synthyboy_mpc::overlay::IInstanceView::kTabViewWaveView].store (parameter > 0.5f ? 1 : 0, std::memory_order_relaxed);
    return;
}

using NativeWriteFn = void (*) (PluginInstance* inst, VstInt32 index, int offset, float parameter);
struct NativeWriter
{
    nativeui::Writer writer;
    NativeWriteFn write;
};
/** The handler of every nativeui::Writer, in the order of the enum (checked below): the table of setInternalParameter (). */
static constexpr NativeWriter kNativeWriters[] =
{
    { nativeui::Writer::Ignored, nativeWriteIgnored },
    { nativeui::Writer::FxValue, nativeWriteFxValue },
    { nativeui::Writer::LfoBase, nativeWriteLfoBase },
    { nativeui::Writer::FilterBase, nativeWriteFilterBase },
    { nativeui::Writer::OscBase, nativeWriteOscBase },
    { nativeui::Writer::ModEditor, nativeWriteModEditor },
    { nativeui::Writer::EnvEditor, nativeWriteEnvEditor },
    { nativeui::Writer::ModNavigation, nativeWriteModNavigation },
    { nativeui::Writer::VoiceSequence, nativeWriteVoiceSequence },
    { nativeui::Writer::OscPower, nativeWriteOscPower },
    { nativeui::Writer::MasterOutput, nativeWriteMasterOutput },
    { nativeui::Writer::OscSettings, nativeWriteOscSettings },
    { nativeui::Writer::OscRouting, nativeWriteOscRouting },
    { nativeui::Writer::FxHeader, nativeWriteFxHeader },
    { nativeui::Writer::LfoEditor, nativeWriteLfoEditor },
    { nativeui::Writer::FxChain, nativeWriteFxChain },
    { nativeui::Writer::LfoDetail, nativeWriteLfoDetail },
    { nativeui::Writer::PlayEnvLfo, nativeWritePlayEnvLfo },
    { nativeui::Writer::PlayOsc, nativeWritePlayOsc },
    { nativeui::Writer::OscDetail, nativeWriteOscDetail },
    { nativeui::Writer::PzToolbar, nativeWritePzToolbar },
    { nativeui::Writer::OscDetailPresentation, nativeWriteOscDetailPresentation },
    { nativeui::Writer::ModTargets, nativeWriteModTargets },
    { nativeui::Writer::MacroTarget, nativeWriteMacroTarget },
    { nativeui::Writer::MixerControl, nativeWriteMixerControl },
    { nativeui::Writer::ModDetailControl, nativeWriteModDetailControl },
    { nativeui::Writer::ModBoardControl, nativeWriteModBoardControl },
    { nativeui::Writer::MasterScaleInput, nativeWriteMasterScaleInput },
    { nativeui::Writer::FilterChainMenu, nativeWriteFilterChainMenu },
    { nativeui::Writer::LfoTargetsAction, nativeWriteLfoTargetsAction },
    { nativeui::Writer::FxBands, nativeWriteFxBands },
    { nativeui::Writer::LfoPick, nativeWriteLfoPick },
    { nativeui::Writer::NoteMask, nativeWriteNoteMask },
    { nativeui::Writer::TextKey, nativeWriteTextKey },
    { nativeui::Writer::ChoiceListOpener, nativeWriteChoiceListOpener },
    { nativeui::Writer::ContentUndoRev, nativeWriteContentUndoRev },
    { nativeui::Writer::OscWaveView, nativeWriteOscWaveView },
    { nativeui::Writer::VoiceShown, nativeWriteVoiceShown },
    { nativeui::Writer::SeqEditor, nativeWriteSeqEditor },
    { nativeui::Writer::ScreenOpener, nativeWriteScreenOpener },
    { nativeui::Writer::ActionButton, nativeWriteActionButton },
};
static constexpr bool nativeWritersInEnumOrder() noexcept
{
    for (size_t i = 0; i < sizeof (kNativeWriters) / sizeof (kNativeWriters[0]); ++i)
        if (static_cast<size_t> (kNativeWriters[i].writer) != i)
            return false;
    return sizeof (kNativeWriters) / sizeof (kNativeWriters[0]) == static_cast<size_t> (nativeui::Writer::kCount);
}
static_assert (nativeWritersInEnumOrder(), "one handler for every nativeui::Writer, in the order of the enum");

/** The write of internal parameter `index` (the host's own writes arrive through pluginSetParameter, which translates its host index). */
static void setInternalParameter(AEffect* e, VstInt32 index, float parameter)
{
    PluginInstance* inst = getInstance(e);
    if (!inst || index < 0)
        return;
    if (PluginInstance::isReservedParam (index))
        return;
    // Wake the display thread on exit (after the write/post has been published) so it never wakes before the mailbox is populated and sleeps another idle period.
    struct WakeOnExit { PluginInstance* p; ~WakeOnExit() noexcept { p->displayWake.wake(); } } wakeOnExit { inst };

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
        const bool restoring = inst->restoreActive();
        if (PluginInstance::isNativeUiParam (index))
        {
            const int offset = index - PluginInstance::nativeUiBase();
            if (! restoring || inst->restoreTouchOffset.load (std::memory_order_acquire) == offset)
            {
                if (parameter > 0.5f && isMenuOpener (offset))
                    inst->choiceOpenerRearm.store (offset, std::memory_order_release);   // a press of the wheel toggles it: the host's copy goes back to 0
                kNativeWriters[static_cast<size_t> (nativeui::writerOf (offset))].write (inst, index, offset, parameter);   // the range the offset falls in (native_ui_params.h kWriteRanges)
            }
            return;
        }
        if (PluginInstance::isQParam (index))
        {
            const int q = index - PluginInstance::qBase();
            if (! restoring)
                inst->qNameWanted.store (true, std::memory_order_release);
            inst->qBank.hostWrite (q, parameter, restoring || ! inst->qBindingsReady(),
                                   [inst] (int t, float v) { inst->qWrite (t, v); },
                                   [inst] (int t) noexcept { return stepCountOf (inst->shownInfo (t)); });
            return;
        }
        if (PluginInstance::isPlayParam (index))
        {
            namespace pl = synthyboy_mpc::play;
            if (PluginInstance::isPlaySelector (index))
            {
                const int g = index - PluginInstance::playBase();
                if (restoring)
                    return;
                // not a sound edit (no protection disarm): which instance the page shows is the player's view, not part of the sound
                inst->playSetSelector (g, pl::selectorInstance (g, parameter));
                return;
            }
            const int p = PluginInstance::playProxyOf (index);
            if (inst->playProxyBlockedByRandomLfo (p))
                return;
            const int real = inst->playRealOf (p, PluginInstance::PlayProxyAccess::Write);
            if (real < 0)
                return;
            // the proxy IS the real parameter of the selected instance: the same write as the host's own write to that parameter, so the engine sees an ordinary change. The value the host
            // sends back after a report (or the same value again) changes nothing and disarms nothing.
            const float v = std::isfinite (parameter) ? std::min (std::max (parameter, 0.0f), 1.0f) : 0.0f;
            const bool echo = std::fabs (v - inst->playTargetValue (real)) <= PluginInstance::kEchoTolerance;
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
                    return;
                inst->restoreClose();
            }
        }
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

