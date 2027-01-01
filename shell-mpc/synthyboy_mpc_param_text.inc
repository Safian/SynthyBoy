// SynthyBoy - MPC VST2 shell: effGetParamName, effGetParamLabel and effGetParamDisplay: the host's parameter name, label and display text.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A textual part of synthyboy_mpc.cpp (one translation unit).
static VstIntPtr voiceParamText (PluginInstance* inst, VstInt32 opcode, int field, char* buf)
{
    constexpr size_t kCap = synthyboy_mpc::kParamStrBytes;
    namespace n = nativeui::voice;
    const auto cell = inst->nativeVoice.displayCell (field);
    buf[0] = '\0';
    if (opcode == effGetParamName)
        synthyboy_mpc::putBounded (buf, kCap, n::kNames[field]);
    else if (cell.target >= 0 && opcode == effGetParamDisplay)
    {
        if (field == n::kRow)
            synthyboy_mpc::putBounded (buf, kCap, n::kRowNames[cell.target]);
        else if (field == n::kStep)
            std::snprintf (buf, kCap, "%d", cell.target + 1);
        else
            synthyboy_mpc::ui::voicegrid::formatValue (cell.source / n::kSteps, inst->paramMirror[cell.target].load (std::memory_order_relaxed) * 0.01f, buf, kCap);
    }
    else if (cell.target >= 0 && field == n::kValue && opcode == effGetParamLabel)
        synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (synthyboy::paramTable()[cell.target].unit));
    return 1;
}

/** The texts of the ARP / SEQ page's own handles, on the page and on the Q-Links of its group STEP. */
static VstIntPtr seqEditorText (PluginInstance* inst, VstInt32 opcode, int handle, char* buf)
{
    constexpr size_t kCap = synthyboy_mpc::kParamStrBytes;
    namespace n = nativeui::seqeditor;
    const auto& bank = inst->nativeSeqEditor;
    buf[0] = '\0';
    if (opcode == effGetParamName)
        synthyboy_mpc::putBounded (buf, kCap, n::knobOf (handle) >= 0 ? n::kKnobNames[n::knobOf (handle)] : handle == n::kMore ? "MORE" : handle == n::kSetup ? "SETUP" : handle >= n::kButton && handle < n::kCount ? "STEP ON" : "ARP / SEQ");
    else if (opcode == effGetParamDisplay && n::knobOf (handle) >= 0)
        n::formatValue (handle, bank, buf, kCap);
    else if (opcode == effGetParamDisplay && (handle == n::kPageText || handle == n::kStepCountText))
    {
        const auto shown = bank.display();
        if (handle == n::kStepCountText)
            std::snprintf (buf, kCap, "OF %d STEPS", shown.steps);
        else
            std::snprintf (buf, kCap, "%d - %d", shown.page * n::kButtons + 1, std::min (shown.steps, (shown.page + 1) * n::kButtons));
    }
    return 1;
}

/** The label of a control of an effect as its panel shows it. */
static void fxControlText (const synthyboy::ParamInfo& source, char* buf)
{
    constexpr size_t kCap = synthyboy_mpc::kParamStrBytes;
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
                        return;
                    }
    }
    // a control that only a panel places (no Q row names it) has the label of its panel cell
    if (const char* panelName = fxl::panelNameOf (source.key))
        synthyboy_mpc::putBounded (buf, kCap, panelName);
    else
        synthyboy_mpc::shortName (source.name, buf, kCap, synthyboy_mpc::kParamNameChars);
}

/** The name of the dial of a parameter. One dial has one name in every timing: RATE in Hz and in BPM, ATTACK in seconds and in beats. */
static std::string dialName (const synthyboy::ParamInfo& info)
{
    std::string name = synthyboy_mpc::ui::shownOscName (info.name);
    for (const char* timing : { " BPM", " (Beats)" })
        if (const size_t length = std::strlen (timing); (nativeui::fxIsDivision (info.key) || std::strncmp (info.key, "env", 3) == 0)
            && name.size() > length && name.compare (name.size() - length, length, timing) == 0)
            name.resize (name.size() - length);
    return name;
}

/** The texts of a Q-Link that turns parameter `real`: the hardware display says what the control on the page says. The value text carries its unit. */
static void knobText (PluginInstance* inst, VstInt32 opcode, int real, char* buf)
{
    constexpr size_t kCap = synthyboy_mpc::kParamStrBytes;
    buf[0] = '\0';
    if (opcode == effGetParamLabel)
        return;
    const auto cell = inst->fxCellOf (real);
    const auto& info = inst->shownInfo (real);
    const float plain = inst->shownPlain (real);
    if (opcode == effGetParamName)
    {
        if (synthyboy_mpc::macroParamName (inst->overlayView.content(), real, buf, kCap))
            return;
        if (cell.source >= 0)
        {
            for (int slot = 0; slot < nativeui::kFxSlotCount; ++slot)
                if (const char* shown = inst->nativeFxCells.at (slot).cell().target == real ? inst->nativeFxCells.name (slot) : nullptr)
                {
                    synthyboy_mpc::putBounded (buf, kCap, shown);   // the label of the cell in the present mode of the effect
                    return;
                }
            fxControlText (info, buf);
            return;
        }
        // the module only where two knobs of the page would have the same title (the levels of the mixer)
        const std::string name = dialName (info);
        const char* title = synthyboy_mpc::knobTitle (name.c_str());
        for (int q = 0; q < synthyboy_mpc::QRouter::kCount; ++q)
            if (const int other = inst->qBank.target (q); other >= 0 && other != real && inst->fxCellOf (other).source < 0
                && std::strcmp (synthyboy_mpc::knobTitle (dialName (inst->shownInfo (other)).c_str()), title) == 0)
            {
                title = name.c_str();
                break;
            }
        synthyboy_mpc::shortName (title, buf, kCap, synthyboy_mpc::kParamNameChars);
    }
    else if (cell.source >= 0)
        inst->fxCellDisplay (cell, buf, kCap);

    else if (const std::string file = inst->tableFileName (real); ! file.empty())
        synthyboy_mpc::putBounded (buf, kCap, file.c_str());
    else if (! ownValueText (inst, real, plain, buf, kCap))
    {
        if (info.choices != nullptr)
        {
            const int choice = std::clamp (static_cast<int> (std::lround (plain - info.min)), 0, info.numChoices - 1);
            synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::ui::shownChoice (info.key, choice, info.choices[choice]));
        }
        else if (info.scale == synthyboy::Scale::stepped)
            synthyboy_mpc::ui::shownValueText (info, plain, buf, kCap);
        else
            synthyboy_mpc::overlay::uibind::formatValue (info, plain, buf, kCap);
    }
}

/** The host's name, label or display text (`opcode`) of the internal parameter `index`; 1 when the text was written to `ptr`. */
static VstIntPtr hostParamText (PluginInstance* inst, VstInt32 opcode, VstInt32 index, void* ptr)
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
        if (nativeui::isSeqEditorOffset (offset))
            return seqEditorText (inst, opcode, offset - nativeui::kSeqEditor, buf);
        if (nativeui::isFilterOut (offset))
        {
            constexpr const char* names[nativeui::kFilterOutCount] { "Filter Out Destination", "Filter Out Bus 1", "Filter Out Bus 2", "Filter Out Level", "Filter Out Pan" };
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, names[offset - nativeui::kFilterOut]);
            else if (const int target = inst->filterOutTarget (offset); target >= 0)
                return hostParamText (inst, opcode, synthyboy_mpc::hostmap::engineToInternal (target), ptr);
            return 1;
        }
        if (offset == nativeui::kFilterFamily)
        {
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, "Filter Family");
            return 1;
        }
        if (nativeui::isScreenOpenerOffset (offset))
        {
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, "Page List");
            return 1;   // the display stays empty
        }
        if (nativeui::isActionButtonOffset (offset))
        {
            namespace a = nativeui::actionbutton;
            static constexpr const char* kNames[] = { "Curve Init", "Curve Undo", "Curve Delete Point", "Curve Targets", "Filter Dual", "Filter Pole Zero Editor", "Next Page" };
            static_assert (std::size (kNames) == a::FirstSource);
            const int button = offset - nativeui::kActionButton;
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, button < a::FirstSource ? kNames[button] : button == a::kPointPrevious ? "Previous Point" : button == a::kPointNext ? "Next Point"
                                                    : synthyboy::modSourceTable()[a::kSources[button - a::FirstSource] - 1].name);
            return 1;   // the display stays empty
        }
        if (nativeui::isIgnoredOffset (offset))
        {
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, "Control Without Effect");
            return 1;
        }
        if (offset == nativeui::kQFrameOff)
        {
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, "Q Frame Off");
            return 1;
        }
        if (nativeui::isModDetailAppliesOffset (offset))
        {
            constexpr const char* names[] { "Mod Aux Applies", "Mod Stereo Applies", "Mod Curve Applies", "Mod Aux Curve Applies" };
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, names[offset - nativeui::kModDetailApplies]);
            return 1;
        }
        if (offset == nativeui::kOscPositionPolarity)
        {
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, "Osc Position Polarity");
            return 1;
        }
        if (PluginInstance::playOscShownField (offset) >= 0)
        {
            if (opcode == effGetParamName)
            {
                constexpr const char* names[] { "Play Osc Destination", "Play Osc Type", "Play Osc Source" };
                synthyboy_mpc::putBounded (buf, kCap, names[offset - nativeui::kPlayOscRoute]);
            }
            else if (offset == nativeui::kPlayOscSource && opcode == effGetParamDisplay
                     && nativeui::playoscui::Bank::source (inst->nativePlayOsc.view()) == nativeui::playoscui::kSources)
            {
                // The Noise: the name of its sound (the field has no text list in the skin).
                const auto cell = inst->nativePlayOsc.at (nativeui::playoscui::First).cell();
                if (cell.target >= 0)
                {
                    const auto& info = synthyboy::paramTable()[cell.target];
                    const float plain = inst->paramMirror[cell.target].load (std::memory_order_relaxed);
                    const char* name = synthyboy::choiceName (info, static_cast<size_t> (std::max (0L, std::lround (plain))));
                    synthyboy_mpc::putBounded (buf, kCap, name != nullptr ? name : "");
                }
                else if (const auto file = std::atomic_load (&inst->nativePlayOscSourceName); file != nullptr)
                    synthyboy_mpc::putBounded (buf, kCap, file->c_str());   // the noise plays a sample
            }
            else if (const int bound = inst->playOscShownHandle (offset); bound >= 0)
                return hostParamText (inst, opcode, PluginInstance::nativeUiBase() + bound, ptr);
            return 1;
        }
        if (nativeui::isVoiceShownOffset (offset))
        {
            namespace n = nativeui::voice;
            int row = -1;
            const int param = inst->nativeVoice.displayShown (offset, &row).target;
            if (opcode == effGetParamName)
                std::snprintf (buf, kCap, "Voice Selected %s", n::kRowNames[offset - nativeui::kVoiceShownRow]);
            else if (param >= 0 && row >= 0 && opcode == effGetParamDisplay)
                synthyboy_mpc::ui::voicegrid::formatValue (row, inst->paramMirror[param].load (std::memory_order_relaxed) * 0.01f, buf, kCap);
            else if (param >= 0 && opcode == effGetParamLabel)
                synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (synthyboy::paramTable()[param].unit));
            return 1;
        }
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
        if (offset == nativeui::kChoiceListOpen || nativeui::isChoiceListOffset (offset))
        {
            if (opcode == effGetParamName)
            {
                if (offset == nativeui::kChoiceListOpen)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::listcontainer::kGateName);   // title bar of the host popup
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
                else if (field < b::Bypass)
                    std::snprintf (buf, kCap, "FX Band %d Select %d", lane, field - b::Select + 1);
                else if (field == b::Bypass)
                    synthyboy_mpc::putBounded (buf, kCap, "BYPASS");   // the text of the switch
                else
                    std::snprintf (buf, kCap, "FX Band %d Icon %d", lane, field - b::Icon + 1);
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
                    const auto macros = inst->shownNames();
                    const synthyboy_mpc::overlay::NamesScope scope (macros);
                    synthyboy_mpc::putBounded (buf, kCap, source > 0 ? ub::sourceName (source) : "NONE");
                }
            }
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
                    const bool armed = inst->nativeUiValue (offset) >= 0.5f;
                    synthyboy_mpc::putBounded (buf, kCap, armed ? "CONFIRM?" : "DELETE");
                    return 1;
                }
                buf[0] = '\0';
                if (inst->nativeModDetailNavigation.layout() && (field == nativeui::moddetail::Source || field == nativeui::moddetail::Target || field == nativeui::moddetail::AuxSource))
                {
                    const auto cell = inst->nativeModDetailNavigation.at (field).cell();
                    if (cell.target <= 0)
                        return 1;
                    const int choice = inst->nativeModDetailChoice (field, cell);
                    if (field == nativeui::moddetail::Target)
                    {
                        if (! inst->externalDestinationLabel (cell.target, buf, kCap))
                        {
                            const auto names = inst->shownNames();
                            const synthyboy_mpc::overlay::NamesScope scope (names);
                            synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::overlay::ModUi::destName (choice));
                        }
                        return 1;
                    }
                    const auto names = inst->shownNames();
                    const synthyboy_mpc::overlay::NamesScope scope (names);
                    synthyboy_mpc::putBounded (buf, kCap, choice > 0 ? synthyboy_mpc::overlay::ModUi::sourceName (choice) : "NONE");
                }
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
                    const auto names = inst->shownNames();
                    const synthyboy_mpc::overlay::NamesScope scope (names);
                    name = param >= 0 ? synthyboy_mpc::overlay::uibind::shownName (param) : "";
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
                : offset == nativeui::kOscDetailLoadView ? "OSC Detail Load Visible"
                : inst->nativeOscDetail.name (n::kRootLoad);
            synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? (title ? title : "OSC Root Load") : "");
            return 1;
        }
        if (offset == nativeui::kFilterDualAvailable || nativeui::isPzToolbarOffset (offset))
        {
            if (offset == nativeui::kPzSource && opcode == effGetParamDisplay)
            {
                const int source = static_cast<int> (std::lround (inst->nativeUiValue (offset) * 2));
                if (source == 1 || source == 2)
                    std::snprintf (buf, kCap, "FILTER %d DRAWING", source);
                return 1;
            }
            const int slot = nativeui::pzActionSlot (offset);
            constexpr const char* actions[] { "Back", "Reset", "Delete Point", "Apply" };
            char name[32] {};
            if (slot >= 0)
                std::snprintf (name, sizeof name, "PZ Curve %s", actions[slot / 2]);
            else
                synthyboy_mpc::putBounded (name, sizeof name, offset == nativeui::kPzSource ? "PZ Curve Source"
                    : offset == nativeui::kPzAvailability ? "PZ Curve Tools" : "Filter Dual Available");
            synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? name : "");
            return 1;
        }
        if (offset == nativeui::kMasterScaleInput)
        {
            synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? "Scale Root Input"
                : opcode == effGetParamDisplay ? inst->scaleInputDisplay() : "");
            return 1;
        }
        if (nativeui::isOscDetailOffset (offset))
        {
            namespace n = nativeui::oscdetail;
            const int handle = offset - nativeui::kOscDetail;
            const auto cell = inst->oscDetailCell (handle);
            const int displayTarget = cell.target < 0 ? cell.source : cell.target;
            const bool parameterValue = displayTarget >= 0 && cell.kind != n::Action && cell.kind != n::Gate && handle >= n::kValue && handle < n::kKind;
            buf[0] = '\0';
            if (opcode == effGetParamName)
            {
                const char* name = "OSC Detail View";
                if (handle >= n::kKind && handle < n::kNavigation)
                {
                    std::snprintf (buf, kCap, "OSC Detail Gate %d", handle - n::kKind + 1);
                    return 1;
                }
                if (handle != n::kView)
                    // Non-automatable native UI caption slot: rendered directly by the skin when active, intentionally empty while inactive.
                    name = inst->nativeOscDetail.name (PluginInstance::oscDetailField (handle));
                synthyboy_mpc::putBounded (buf, kCap, name != nullptr ? name : "");
            }
            else if (parameterValue)
            {
                const auto& info = synthyboy::paramTable()[displayTarget];
                const float plain = inst->paramMirror[displayTarget].load (std::memory_order_relaxed);
                if (opcode == effGetParamLabel && cell.kind < n::Snap)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (info.unit));
                else if (opcode == effGetParamDisplay)
                {
                    if (cell.kind == n::Snap || cell.kind == n::SnapHardware)
                        synthyboy_mpc::putBounded (buf, kCap, inst->oscDetailValue (handle, cell) > 0.5f ? "On" : "Off");
                    else if (cell.target < 0 && std::strstr (info.key, ".transpose_snap") != nullptr)
                        synthyboy_mpc::putBounded (buf, kCap, n::snap::kRootNames[inst->nativeOscDetail.snapRoot()]);   // the dimmed ROOT list: the parameter itself is a note mask
                    else if (cell.kind == n::SnapRoot)
                        synthyboy_mpc::putBounded (buf, kCap, n::snap::kRootNames[std::clamp (cell.source, 0, 11)]);
                    else if (cell.kind == n::SnapScale)
                        synthyboy_mpc::putBounded (buf, kCap, n::snap::kScaleNames[std::clamp (cell.source, 0, n::snap::kScales - 1)]);
                    else if (info.numChoices > 0 && info.choices != nullptr)
                    {
                        const int choice = std::clamp (static_cast<int> (std::lround (plain - info.min)), 0, info.numChoices - 1);
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::ui::shownChoice (info.key, choice, info.choices[choice]));
                    }
                    else
                        synthyboy_mpc::overlay::uibind::formatValue (info, plain, buf, kCap);
                }
            }
            return 1;
        }
        if (offset == nativeui::kOscSettingsView || nativeui::isOwnViewOffset (offset) || nativeui::isOscWarpEnabledOffset (offset))
        {
            const char* name = offset == nativeui::kOscSettingsView ? "Osc Settings View"
                : offset == nativeui::kOscNoiseView ? "Osc Noise View"
                : offset == nativeui::kCurveView ? "Curve View"
                : offset == nativeui::kRndLayout ? "RND Layout"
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
            const auto snapshot = inst->nativeOscSettings.at (field);
            const auto cell = snapshot.cell();
            buf[0] = '\0';
            if (opcode == effGetParamName)
            {
                const int layout = inst->nativeOscSettings.layout();
                const char* position = n::positionPresentation (layout).caption;
                if (field == n::kSettings + n::AbcPosition && position)
                    synthyboy_mpc::putBounded (buf, kCap, position);
                else if (field == n::kSettings + n::AbcDensity && layout >= n::SettingsSample && layout <= n::SettingsMultisample)
                    synthyboy_mpc::putBounded (buf, kCap, layout == n::SettingsMultisample ? "RAND" : "PHASE");
                else if (field == n::kSettings + n::AbcUnisonCount)
                    synthyboy_mpc::putBounded (buf, kCap, "VOICES");
                else if (cell.target >= 0 && cell.kind != n::SettingsAction)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::overlay::uibind::shownName (cell.target));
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
                    float pendingNorm = 0.0f;
                    const bool hasPending = inst->nativeOscSettings.peekPending (snapshot, pendingNorm);
                    const float plain = hasPending
                        ? synthyboy::constrainValue (info, synthyboy::fromNormalised (info, pendingNorm))
                        : inst->paramMirror[cell.target].load (std::memory_order_relaxed);
                    if (cell.kind == n::SettingsPhase)
                        std::snprintf (buf, kCap, "%.0f\xc2\xb0", static_cast<double> (plain) * 3.6);
                    else if (cell.kind == n::SettingsOctave)
                    {
                        const float norm = hasPending ? pendingNorm : inst->nativeOscSettingValue (cell);
                        std::snprintf (buf, kCap, "%+d", static_cast<int> (std::lround (norm * 8)) - 4);
                    }
                    else if (cell.kind == n::SettingsSemitone)
                    {
                        const float norm = hasPending ? pendingNorm : inst->nativeOscSettingValue (cell);
                        std::snprintf (buf, kCap, "%+d", static_cast<int> (std::lround (norm * 22)) - 11);
                    }
                    else if (field == n::kSettings + n::AbcUnisonCount)
                        std::snprintf (buf, kCap, "%d", static_cast<int> (std::lround (plain)));
                    else if (info.numChoices > 0 && info.choices != nullptr)   // the type of a warp, and DENS and LENGTH of the granular page in BPM mode
                    {
                        const int choice = std::clamp (static_cast<int> (std::lround (plain - info.min)), 0, info.numChoices - 1);
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::ui::shownChoice (info.key, choice, info.choices[choice]));
                    }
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
                else if (opcode == effGetParamDisplay)
                    synthyboy_mpc::putBounded (buf, kCap, n::Bank::source (inst->nativePlayOsc.view()) == n::kSources ? "COLOR" : "PAN");
                return 1;
            }
            const int source = (handle - 1) / n::kFields + 1;
            const int field = (handle - 1) % n::kFields;
            const bool noise = source == n::kSources;
            constexpr const char* names[] { "Power", "Destination", "", "", "Pan", "Level" };
            if (opcode == effGetParamName)
            {
                const char* name = field == n::First ? (noise ? "Sound" : "Type")
                                 : field == n::Second ? (noise ? "Color" : "Source")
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
                else if (opcode == effGetParamDisplay && field == (noise ? n::First : n::Second))
                {
                    const auto name = std::atomic_load (&inst->nativePlayOscSourceName);
                    synthyboy_mpc::putBounded (buf, kCap, name != nullptr ? name->c_str() : "");
                }
            }
            return 1;
        }
        // These indicators are outside the Play bank. They carry a host name,
        // but no display text that could cover the skin's state pictures.
        if (nativeui::isModLiveOffset (offset) || nativeui::isFxCpuOffset (offset)
            || offset == nativeui::kOscWaveView || offset == nativeui::kOscWaveViewShown)
        {
            if (opcode != effGetParamName)
                return 1;
            if (nativeui::isModLiveOffset (offset))
                std::snprintf (buf, kCap, "Mod Row %d Live", offset - nativeui::kModLive + 1);
            else if (nativeui::isFxCpuOffset (offset))
            {
                const int slot = offset - nativeui::kFxCpu;
                if (slot < nativeui::fxcpu::kTiles)
                    std::snprintf (buf, kCap, "FX Tile %d CPU Bypass", slot + 1);
                else
                    synthyboy_mpc::putBounded (buf, kCap, "FX Panel CPU Bypass");
            }
            else
                synthyboy_mpc::putBounded (buf, kCap, offset == nativeui::kOscWaveView ? "OSC Wave View" : "OSC Wave View Shown");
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
            else if ((field >= 0 && field < n::Choose) || field == n::Timing || field == n::Retrig)
            {
                const int target = inst->nativePlayEnvLfo.at (field).cell().target;
                if (target >= 0)
                {
                    const auto& info = synthyboy::paramTable()[target];
                    const float plain = inst->paramMirror[target].load (std::memory_order_relaxed);
                    if (opcode == effGetParamLabel)
                        synthyboy_mpc::putBounded (buf, kCap, usesFormattedNativeValue (info) ? "" : synthyboy::unitLabel (info.unit));

                    else if (field == n::Timing)
                    {
                        constexpr const char* modes[] { "HZ", "SYNC", "KEY" };
                        synthyboy_mpc::putBounded (buf, kCap, modes[static_cast<int> (synthyboy_mpc::ui::lfo::syncModeOf (static_cast<int> (std::lround (plain))))]);
                    }
                    else if (field == n::Shape && std::lround (plain) == synthyboy_mpc::ui::lfo::kShapeCustom)
                        synthyboy_mpc::putBounded (buf, kCap, "Drawn");

                    else if (usesFormattedNativeValue (info))
                        synthyboy_mpc::overlay::uibind::formatValue (info, plain, buf, kCap);
                    else
                        synthyboy_mpc::ui::shownValueText (info, plain, buf, kCap);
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
                if (field >= 0)
                    synthyboy_mpc::putBounded (buf, kCap, n::kPointNames[field]);
                else
                    synthyboy_mpc::putBounded (buf, kCap, handle == n::kViewHandle ? "LFO Shape Detail View"
                                                        : handle == n::kPointState ? "LFO Point Mod State" : "LFO Reserved");
            }
            else if (opcode == effGetParamDisplay && field == n::Amount)
            {
                const auto display = inst->nativeLfoDetail.display();
                if (display.point == n::Assigned)
                    std::snprintf (buf, kCap, "%+.0f%%", n::rangeOf (field).decode (inst->nativeLfoDetail.displayValue (field)));
                else
                    synthyboy_mpc::putBounded (buf, kCap, "-");
            }
            else if (opcode == effGetParamDisplay && field == n::Offset)
            {
                const double percent = n::rangeOf (field).decode (inst->nativeLfoDetail.displayValue (field));
                if (percent >= -150.0)
                    std::snprintf (buf, kCap, "%+.0f%%", percent);
                else
                    synthyboy_mpc::putBounded (buf, kCap, "-");
            }
            else if (opcode == effGetParamDisplay && field == n::Target)
            {
                const auto target = static_cast<int> (n::rangeOf (field).decode (inst->nativeLfoDetail.displayValue (field)));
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
                else if (field < c::Face)
                    std::snprintf (buf, kCap, "FX Chain Icon %d", field - c::Icon + 1);
                else if (field < c::Menu)
                    std::snprintf (buf, kCap, "FX Chain Face %d", field - c::Face + 1);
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
                    const double value = range.decode (inst->nativeLfoEditor.displayValue (field));
                    if (info.type == n::kToggle)
                        synthyboy_mpc::putBounded (buf, kCap, value > 0.5 ? "On" : "Off");
                    else if (field == n::kPoint && state.selected == 0)
                        synthyboy_mpc::putBounded (buf, kCap, "-");
                    else if (field == n::kPoint && state.selected > 1)
                        std::snprintf (buf, kCap, "%d SEL", state.selected);
                    else if (field == n::kPoint)
                        std::snprintf (buf, kCap, state.points < 100 ? "%.0f / %d" : "%.0f/%d", value, state.points);
                    else if (range.units == 100)
                        std::snprintf (buf, kCap, "%.2f", value);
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
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::ui::fxl::rackFace (state.rack));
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
            {
                const auto& destInfo = synthyboy::paramTable()[synthyboy::findParamIndex (synthyboy::hashKey ("osc1.destination"))];
                synthyboy_mpc::putBounded (buf, kCap, synthyboy::choiceName (destInfo, state.destination()));
            }
            return 1;
        }
        if (offset >= nativeui::kMasterOutput)
        {
            namespace m = nativeui::master;
            constexpr const char* names[m::kOutputFields] { "Master Glide On", "Master Poly On", "Master Limit On",
                "Master Output Limiter", "Master Clip" };
            const int field = offset - nativeui::kMasterOutput;
            buf[0] = '\0';
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, names[field]);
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
            return voiceParamText (inst, opcode, offset - nativeui::kVoiceSequence, buf);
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
                    const auto names = inst->shownNames();
                    const synthyboy_mpc::overlay::NamesScope scope (names);
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::overlay::ModUi::sourceName (choice));
                }
                else if (action == n::OpenDestination)
                {
                    if (! inst->externalDestinationLabel (inst->nativeModNavigation.at (field).cell().target, buf, kCap))
                    {
                        const auto names = inst->shownNames();
                        const synthyboy_mpc::overlay::NamesScope scope (names);
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::overlay::ModUi::destName (choice));
                    }
                }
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
            else if (n::isValue (field))
            {
                const auto snapshot = inst->nativeEnvEditor.at (field);
                const int target = snapshot.cell().target;
                if (target >= 0)
                {
                    const auto& pi = synthyboy::paramTable()[target];
                    if (opcode == effGetParamLabel)
                        synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (pi.unit));
                    else
                    {
                        float pendingNorm = 0.0f;
                        const float plain = inst->nativeEnvEditor.peekPending (snapshot, pendingNorm)
                            ? synthyboy::constrainValue (pi, synthyboy::fromNormalised (pi, pendingNorm))
                            : inst->paramMirror[target].load (std::memory_order_relaxed);
                        synthyboy_mpc::overlay::uibind::formatValue (pi, plain, buf, kCap);
                    }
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
                const int modView = inst->nativeMod.layout();
                if (field == n::kDetail + n::Delay && modView == n::Detail)
                    synthyboy_mpc::putBounded (buf, kCap, "DELAY");
                else if (field >= n::kDetail)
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
                {
                    const auto& destInfo = synthyboy::paramTable()[synthyboy::findParamIndex (synthyboy::hashKey ("osc1.destination"))];
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy::choiceName (destInfo, state.destination()));
                }
            }
            return 1;
        }
        if (offset >= nativeui::kFilterBase)
        {
            const int slot = offset - nativeui::kFilterValueBase;
            const auto snapshot = inst->nativeFilter.at (slot);
            const auto cell = snapshot.cell();
            const auto* source = nativeui::filterFormat (slot, cell);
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
            else if (opcode == effGetParamDisplay && nativeui::filterAxisCaption (slot))
                synthyboy_mpc::putBounded (buf, kCap, slot == nativeui::FilterFormantX
                    ? (cell.source >= 0 ? "X" : "CUTOFF") : (cell.source >= 0 ? "Y" : "RESO"));
            else if (opcode == effGetParamLabel && source != nullptr)
                synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (source->unit));
            else if (opcode == effGetParamDisplay && source != nullptr)
            {
                float pendingNorm = 0.0f;
                const float norm = inst->nativeFilter.peekPending (snapshot, pendingNorm)
                    ? pendingNorm : inst->nativeFilterValue (slot, cell);
                const float plain = synthyboy::fromNormalised (*source, norm);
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
                if (const int points = static_cast<int> (inst->nativeFilterCurve[nativeui::kFilterCurvePoints].load (std::memory_order_relaxed)); slot == nativeui::FilterPoint && points > 0)
                    std::snprintf (buf, kCap, "%.0f / %d", static_cast<double> (plain), points);
                else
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
                synthyboy_mpc::putBounded (buf, kCap, usesFormattedNativeValue (*info) ? "" : synthyboy::unitLabel (info->unit));
            else if (opcode == effGetParamDisplay)
            {
                if (info != nullptr)
                {
                    const float plain = synthyboy::fromNormalised (*info, value);
                    if (info->choices != nullptr && info->numChoices > 0)
                    {
                        const int choice = std::clamp (static_cast<int> (std::lround (plain - info->min)), 0, info->numChoices - 1);
                        synthyboy_mpc::putBounded (buf, kCap, field == n::kShape && choice == n::kShapeLast ? "Drawn" : info->choices[choice]);
                    }
                    else if (usesFormattedNativeValue (*info))
                        synthyboy_mpc::overlay::uibind::formatValue (*info, plain, buf, kCap);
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
            const auto endpoint = inst->nativeFxEndpoint (offset);
            const auto cell = menu.slot >= 0 ? menu.cell() : endpoint.cell();
            // The STYLE field writes the model before the style: a style that carries the name of its model is written once, also while the filter is off (a cell without a target).
            const auto writeModelNameOnce = [&]
            {
                const int from = cell.target >= 0 ? cell.target : cell.source;
                const int model = static_cast<int> (std::lround (synthyboy::fromNormalised (*nativeui::fxSourceInfo (cell.source), inst->qReadNorm (from))));
                const auto* names = synthyboy_mpc::ui::shownFilterStyleNames (model, synthyboy::filters::filterModelStyleNames (model));
                char style[kCap] = {};
                const auto styleCell = inst->nativeFilter.at (nativeui::FilterStyle).cell();
                // The host asks for this text when the model changes, before the cell of the style follows: a model with one style names it itself.
                if (synthyboy::filters::filterModelStyleCount (model) == 1 && names != nullptr)
                    synthyboy_mpc::putBounded (style, kCap, names[0]);
                else if (styleCell.target >= 0)
                    inst->fxCellDisplay (styleCell, style, kCap);
                else if (styleCell.source >= 0)
                    hostParamText (inst, effGetParamDisplay, synthyboy_mpc::hostmap::engineToInternal (styleCell.source), style);
                if (std::strcmp (style, buf) == 0)
                    buf[0] = '\0';
            };
            if (menu.slot >= 0 && cell.target < 0 && cell.source >= 0 && opcode == effGetParamDisplay)
            {
                const auto written = hostParamText (inst, opcode, synthyboy_mpc::hostmap::engineToInternal (cell.source), ptr);
                if (menu.slot == nativeui::FilterModel)
                    writeModelNameOnce();
                return written;
            }
            if (cell.target >= 0)
            {
                const auto& source = *nativeui::fxSourceInfo (cell.source);
                if (opcode == effGetParamLabel)
                    synthyboy_mpc::putBounded (buf, kCap, synthyboy::unitLabel (source.unit));
                else if (opcode == effGetParamDisplay)
                {
                    float pendingNorm = 0.0f;
                    const bool hasPending = menu.slot >= 0
                        ? inst->nativeFilter.peekPending (menu, pendingNorm)
                        : inst->nativeFxCells.peekPending (endpoint, pendingNorm);
                    inst->fxCellDisplay (cell, buf, kCap, hasPending ? pendingNorm : -1.0f);
                    if (menu.slot == nativeui::FilterModel)
                        writeModelNameOnce();
                }
                else if (const char* shown = menu.slot < 0 ? inst->nativeFxCells.name (offset - nativeui::kFxValueBase) : nullptr)
                    synthyboy_mpc::putBounded (buf, kCap, shown);   // the label of the cell in the present mode of the effect
                else
                    fxControlText (source, buf);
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
                    synthyboy_mpc::putBounded (buf, kCap, "Filter Model");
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
            synthyboy_mpc::putBounded (buf, kCap, "Off");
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
        // the proxy reports the CURRENT target: its name (a transpose that is split in two knobs says Oct / Sem), its unit and its value text; an empty text for unbound slots and page-local editor targets: the kit's bank
        // (kit/q_targets.h) answers; a macro keeps the name it has been given ("Filter Sweep"), which only SynthyBoy knows
        const int q = index - PluginInstance::qBase();
        using Router = synthyboy_mpc::QRouter;
        const int code = inst->qBank.router().encoded (q);
        const int real = Router::targetOfCode (code);
        const int vid = Router::virtualIdOfCode (code);
        if (vid == Router::kVoiceStep || vid == Router::kVoiceRow)
            return voiceParamText (inst, opcode, vid == Router::kVoiceStep ? nativeui::voice::kStep : nativeui::voice::kRow, buf);
        if (const int knob = Router::seqKnobOf (vid); knob >= 0)
            return seqEditorText (inst, opcode, nativeui::seqeditor::kKnobs[knob], buf);
        if (vid == Router::kSeqSetup)
        {
            synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamName ? "SETUP" : opcode == effGetParamDisplay ? (inst->nativeSeqEditor.value (nativeui::seqeditor::kSetup) >= 0.5f ? "ON" : "OFF") : "");
            return 1;
        }
        if (vid == Router::kSeqLane || vid == Router::kSeqPage)
        {
            namespace n = nativeui::seqeditor;
            static constexpr const char* kLaneNames[n::kLanes] { "NOTE", "VELOCITY", "LENGTH" };
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, vid == Router::kSeqLane ? "LANE" : "PAGE");
            else if (vid == Router::kSeqPage)
                return seqEditorText (inst, opcode, n::kPageText, buf);
            else
                synthyboy_mpc::putBounded (buf, kCap, opcode == effGetParamDisplay ? kLaneNames[n::rangeOf (n::kLane, false, 0).decode (inst->nativeSeqEditor.value (n::kLane))] : "");
            return 1;
        }

        if (vid >= Router::kPlayOsc && vid <= Router::kPlayLfo)
        {
            const int group = vid - Router::kPlayOsc;
            if (opcode == effGetParamName)
                synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::play::selectorName (group));
            else if (opcode == effGetParamLabel)
                buf[0] = '\0';
            else if (vid != Router::kPlayLfo)
                synthyboy_mpc::putBounded (buf, kCap, synthyboy_mpc::play::selectorText (group, inst->playSel[group].load (std::memory_order_relaxed)).c_str());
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
        if (real >= 0 && inst->qBank.mode (q) == Router::kPlain)
            knobText (inst, opcode, real, buf);
        else if (opcode == effGetParamName && real >= 0)   // the two knobs of a split transpose: name and suffix fit the bound together
            synthyboy_mpc::nameWithSuffix (synthyboy_mpc::knobTitle (dialName (inst->shownInfo (real)).c_str()), inst->qBank.mode (q) == Router::kOct ? " Oct" : " Sem", buf, kCap);
        else if (opcode == effGetParamName)
            buf[0] = '\0';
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
            synthyboy_mpc::putBounded (buf, kCap, pl::kBindings[PluginInstance::playGroupOfProxy (p)][PluginInstance::playSlotOfProxy (p)].proxyName);
        else if (real < 0)
            buf[0] = '\0';
        else if (opcode == effGetParamLabel)
            synthyboy_mpc::putBounded (buf, kCap, usesFormattedNativeValue (synthyboy::paramTable()[real]) ? "" : synthyboy::unitLabel (synthyboy::paramTable()[real].unit));
        else
            engineParamDisplay (inst, real, inst->paramMirror[real].load (std::memory_order_relaxed), buf, kCap);   // the text of the dial on its own page
                    return 1;
    }
    if (PluginInstance::isPadPressureParam (index))
    {
        const bool amount = index == PluginInstance::padPressureBase() + 1;
        if (opcode == effGetParamName)
            synthyboy_mpc::putBounded (buf, kCap, amount ? "Pad Pressure Amount" : "Pad Pressure");
        else if (opcode == effGetParamLabel)
            buf[0] = '\0';   // the text carries the unit
        else if (amount)
            std::snprintf (buf, kCap, "%d%%", static_cast<int> (inst->padPressureAmount.load (std::memory_order_relaxed) + 0.5f));
        else
            synthyboy_mpc::putBounded (buf, kCap, inst->padPressure.load (std::memory_order_relaxed) ? "On" : "Off");
                    return 1;
    }
    const int engIdx = synthyboy_mpc::hostmap::internalToEngine (index);
    if (engIdx < 0) return 0;

    const synthyboy::ParamInfo* info = synthyboy::paramTable() + engIdx;

    if (opcode == effGetParamName)
    {
        synthyboy_mpc::shortName (synthyboy_mpc::ui::shownOscName (info->name), buf, kCap, synthyboy_mpc::kParamNameChars);   // 38 of the names are longer than the bound: the word list shortens them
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
