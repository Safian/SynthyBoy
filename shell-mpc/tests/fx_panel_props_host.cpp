// SynthyBoy - the host-visible metadata of the ONE retargeted native FX header : VST properties, values, display strings, the panel choice lists,
// the read-only cache of a left FX tab (suspendNativeFx) and the cold pre-population (prepareFxPresentation).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

namespace nu = synthyboy_mpc::nativeui;
namespace h = synthyboy_mpc::nativeui::fxheader;
namespace fxl = synthyboy_mpc::ui::fxl;

static int fails = 0;
static void check (bool ok, const char* what)
{
    if (! ok)
    {
        std::fprintf (stderr, "FAIL %s\n", what);
        ++fails;
    }
}

/** The parameter of pool slot 1 that holds the effect parameter `key` while the slot has this type. */
static int slotParam (int type, const char* key) { return synthyboy::fxInstanceKeys (0).p[synthyboy::fxSchemaNumber (type, key)]; }

static int headerIndex (int field) { return PluginInstance::nativeUiBase() + nu::kFxHeader + field; }

static bool properties (AEffect* effect, int field, VstParameterProperties& out)
{
    out = {};
    return dispatch (effect, effGetParameterProperties, headerIndex (field), 0, &out, 0) != 0;
}

static std::string display (AEffect* effect, int field)
{
    char text[128] {};
    dispatch (effect, effGetParamDisplay, headerIndex (field), 0, text, 0);
    return text;
}

static std::string name (AEffect* effect, int field)
{
    char text[128] {};
    dispatch (effect, effGetParamName, headerIndex (field), 0, text, 0);
    return text;
}

static h::State reverbState (int tab, bool on = true)
{
    h::State state;
    state.item = nu::fxheader::kPoolItem;
    state.kind = synthyboy::kFxTypeReverb;
    state.layout = h::EffectPanel;
    state.rack = 0;
    state.activeRack = 1;
    state.tab = tab;
    const auto panels = fxl::panelsOf (synthyboy::kFxTypeReverb);
    state.panelCount = panels.count;
    state.powerOn = on;
    state.canMoveLeft = true;
    state.canMoveRight = true;
    state.hasSelection = true;
    state.choiceGate[0] = true;
    state.title = "REVERB";
    for (int t = 0; t < panels.count; ++t)
        state.tabLabels[t] = panels.names[t];
    return state;
}

int main()
{
    {
        nu::fxcpu::Flags flags;
        flags.publish (1u);
        unsigned reported = 0;
        flags.poll ([&] (int handle, float value) {
            if (value == 1.0f) reported |= 1u << handle;
            if (handle == 0) flags.publish (1u << nu::fxcpu::kDisplay);
        });
        check (reported == 1u, "FX CPU report uses one coherent published snapshot");
        reported = 0;
        flags.poll ([&] (int handle, float value) { if (value == 1.0f) reported |= 1u << handle; });
        check (reported == (1u << nu::fxcpu::kDisplay), "next poll sees the updated FX CPU flags");
    }
    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = PluginInstance::nativeUiBase() + nu::kCount;
    const auto generation = [&] { return plugin->stateGeneration.load (std::memory_order_acquire); };

    {
        namespace chain = nu::fxchain;
        chain::Bank bank;
        chain::State state;
        state.mode = chain::CanAdd;
        state.count = 1;
        VstParameterProperties props {};
        for (const int offset : { chain::Icon, chain::Face })
        {
            const int index = PluginInstance::nativeUiBase() + nu::kFxChain + offset;
            check (dispatch (&effect, effGetParameterProperties, index, 0, &props, 0) != 0
                   && props.maxInteger == (offset == chain::Icon ? 33 : 3)
                   && !(props.flags & kVstParameterIsSwitch), "FX strip reports the full frame range");
        }
        for (int kind = 0; kind <= 16; ++kind)
            for (int frame = 0; frame < 4; ++frame)
            {
                state.selected = frame & 1;
                state.cards[0] = { 0, kind, 0, frame < 2 };
                bank.publish (state, generation());
                check (std::lround (bank.value (chain::Face) * 3) == frame, "selection and power select one tile face");
                check (std::lround (bank.value (chain::Icon) * 33) == kind + state.selected * 17, "selected icon bank preserves type");
                check (bank.value (chain::Select) == state.selected && bank.value (chain::Power) == (frame < 2),
                       "selection and power still read back as independent exact flags");
            }
    }

    // ---- the handle contract: the fields sit where the skin binds them (kFxHeader + field)
    check (h::Power == 2 && h::Rack == 3 && h::MoveLeft == 6 && h::MoveRight == 8 && h::ActiveRack == 12, "header fields keep their order (the skin binds them by name through components/native/host_params)");

    // ---- VST properties
    {
        VstParameterProperties p {};
        check (properties (&effect, h::Page, p) && p.maxInteger == 2 && p.minInteger == 0 && p.stepInteger == 1 && p.stepFloat == .5f
                   && (p.flags & kVstParameterIsSwitch) == 0,
               "Page is a three step panel proxy, not a boolean");
        check (properties (&effect, h::ActiveRack, p) && p.maxInteger == 2 && p.stepFloat == .5f && (p.flags & kVstParameterIsSwitch) == 0,
               "ActiveRack is a three step proxy (MAIN, BUS 1, BUS 2)");
        check (properties (&effect, h::Source, p) && p.maxInteger == h::kItems, "Source counts the 32 items");
        check (properties (&effect, h::Layout, p) && p.maxInteger == h::kLastLayout, "Layout is 0..2");
        check (properties (&effect, h::TabCount, p) && p.maxInteger == 4 && (p.flags & kVstParameterIsSwitch) == 0, "TabCount has the five steps 0..4");
        for (const int field : { h::Power, h::Remove, h::MoveLeft, h::MoveRight, h::CanMoveLeft, h::CanMoveRight, h::InBand, h::ExitBand,
                                 h::HasNotice, h::HasSelection })
        {
            const bool ok = properties (&effect, field, p) && p.maxInteger == 1 && (p.flags & kVstParameterIsSwitch) != 0;
            check (ok, "action and gate fields are 0/1 switches");
        }
        for (const int field : { h::ChoiceGate0, h::ChoiceGate1, h::ChoiceGate2, h::ChoiceGate3 })
        {
            const bool ok = properties (&effect, field, p) && p.maxInteger == h::kLastChoiceLook && (p.flags & kVstParameterIsSwitch) == 0;
            check (ok, "a choice gate has one step per look");
        }
        check (properties (&effect, h::Rack, p) && p.maxInteger == synthyboy::kNumBusRacks - 1, "Rack without a selection counts the three buses");
    }

    // ---- values and display strings of the one retargeted header
    for (const int kind : { synthyboy::kFxTypeReverb, synthyboy::kFxTypeEq })   // two tabs and three
    {
        const auto panels = fxl::panelsOf (kind);
        check (panels.count == (kind == synthyboy::kFxTypeEq ? 3 : 2), "Reverb has two panel tabs, EQ three");
        for (int tab = 0; tab < panels.count; ++tab)
        {
            auto state = reverbState (0);
            state.kind = kind;
            state.tab = tab;
            state.panelCount = panels.count;
            for (int t = 0; t < panels.count; ++t)
                state.tabLabels[t] = panels.names[t];
            plugin->nativeFxHeader.publish (state, generation());
            check (getInternalParameter (&effect, headerIndex (h::Page)) == tab / 2.0f && display (&effect, h::Page) == panels.names[tab], "Page value and tab name follow the published tab");
        }
    }
    {
        plugin->nativeFxHeader.publish (reverbState (0), generation());
        check (getInternalParameter (&effect, headerIndex (h::ActiveRack)) == 0.5f && display (&effect, h::ActiveRack) == "BUS 1", "ActiveRack reads BUS 1");
        check (getInternalParameter (&effect, headerIndex (h::Source)) == static_cast<float> (h::kPoolItem + 1) / h::kItems && getInternalParameter (&effect, headerIndex (h::Layout)) == 0.5f,
               "Source and Layout name the selected item and the effect panel");
        check (getInternalParameter (&effect, headerIndex (h::HasSelection)) == 1.0f && getInternalParameter (&effect, headerIndex (h::CanMoveLeft)) == 1.0f
                   && getInternalParameter (&effect, headerIndex (h::CanMoveRight)) == 1.0f, "HasSelection and the move gates are exact 1");
        check (getInternalParameter (&effect, headerIndex (h::InBand)) == 0.0f && getInternalParameter (&effect, headerIndex (h::HasNotice)) == 0.0f, "InBand and HasNotice are exact 0");
        check (display (&effect, h::Power) == "On" && display (&effect, h::Rack) == "MAIN", "Power and Rack display");
        check (getInternalParameter (&effect, headerIndex (h::TabCount)) == 0.5f && std::strcmp (display (&effect, h::Title).c_str(), "REVERB") == 0
                   && name (&effect, h::Title) == "REVERB", "the title text reaches the host as name and display string");
        check (getInternalParameter (&effect, headerIndex (h::ChoiceGate0)) == static_cast<float> (h::Dropdown) / h::kLastChoiceLook
                   && getInternalParameter (&effect, headerIndex (h::ChoiceGate1)) == 0.0f,
               "the choice gates read the look of their choice, 0 without one");

        // a bypassed effect keeps its actions: Remove, MoveLeft and MoveRight stay bound
        plugin->nativeFxHeader.publish (reverbState (0, false), generation());
        const auto off = reverbState (0, false);
        check (off.cell (h::Remove).target >= 0 && off.cell (h::MoveLeft).target >= 0 && off.cell (h::MoveRight).target >= 0 && off.cell (h::Power).target >= 0,
               "Trash, Move and Power stay operable while the effect is off");
        check (getInternalParameter (&effect, headerIndex (h::Power)) == 0.0f && display (&effect, h::Power) == "Off", "a bypassed effect reads Power Off");
    }

    // ---- MoveLeft / MoveRight / ActiveRack: a host write is queued and taken by the overlay with the exact published editor
    {
        const auto state = reverbState (0);
        plugin->nativeFxHeader.publish (state, generation());
        for (const int field : { h::MoveLeft, h::MoveRight, h::ActiveRack })
            plugin->nativeFxHeader.report (plugin->nativeFxHeader.at (field));   // what nativeFxHeaderPoll does after reporting the field
        setInternalParameter (&effect, headerIndex (h::MoveLeft), 1.0f);
        float taken = -1.0f;
        check (plugin->nativeFxHeader.take (h::MoveLeft, state, taken) && taken == 1.0f, "MoveLeft write reaches the editor");
        check (! plugin->nativeFxHeader.take (h::MoveRight, state, taken), "an untouched MoveRight yields nothing");
        setInternalParameter (&effect, headerIndex (h::ActiveRack), 1.0f);
        check (plugin->nativeFxHeader.take (h::ActiveRack, state, taken) && taken == 1.0f, "ActiveRack write (BUS 2) reaches the editor");
    }

    // ---- Choice0..3: the display string and the paged list of the selected effect's parameter, and the Compressor BAND
    {
        const int source = nu::fxSourceOf ("reverb.type"), index = slotParam (synthyboy::kFxTypeReverb, "reverb.type");
        const auto* type = nu::fxSourceInfo (source);
        check (type != nullptr && type->choices != nullptr && type->numChoices >= 2, "reverb.type is a stepped choice");
        if (type != nullptr && type->choices != nullptr)
        {
            nu::ChoiceSlot slots[nu::kFxChoices];
            slots[0].target = index;
            slots[0].source = source;
            slots[0].kind = nu::fxDomainKind (*type, 0);
            std::snprintf (slots[0].label, sizeof slots[0].label, "TYPE");
            slots[1].target = nu::ChoiceSlot::kBandTarget;
            slots[1].kind = nu::kFxDial;
            std::snprintf (slots[1].label, sizeof slots[1].label, "BAND");
            plugin->nativeFxChoices.publish (slots, nu::kFxChoices);
            auto state = reverbState (0);
            state.choiceGate[1] = true;
            state.band = 1;
            state.bandMode = h::AllBands;
            plugin->nativeFxHeader.publish (state, generation());

            // the host reads the effect's parameter through the Q target bank (0 until an engine is bound): the expectations follow what it reads
            const int shown = static_cast<int> (std::lround (synthyboy::fromNormalised (*type, plugin->qReadNorm (index))));
            char expected[128] {};
            synthyboy_mpc::putBounded (expected, sizeof expected, synthyboy_mpc::ui::shownChoice (type->key, shown, type->choices[shown]));
            check (display (&effect, h::Choice0) == expected, "Choice0 displays the current choice name");
            check (name (&effect, h::Choice0) == "TYPE" && name (&effect, h::Choice1) == "BAND", "the closed dropdown names are the slot labels");
            check (display (&effect, h::Choice1) == "MID", "the Compressor BAND choice displays the viewed band");
            check (getInternalParameter (&effect, headerIndex (h::Choice1)) == 0.5f, "the BAND choice reads band / 2");
            check (display (&effect, h::Choice2).empty() && getInternalParameter (&effect, headerIndex (h::Choice2)) == 0.0f, "a hidden choice slot is empty");

            VstParameterProperties p {};
            check (properties (&effect, h::Choice0, p) && p.maxInteger == static_cast<int> (type->max) && p.minInteger == static_cast<int> (type->min),
                   "Choice0 integer range is the parameter's range");
            check (properties (&effect, h::Choice1, p) && p.maxInteger == 2, "the BAND choice has three steps");

            synthyboy_mpc::nativeui::choicelist::Items items;
            int current = -1;
            check (plugin->choiceItems (headerIndex (h::Choice0), items, current) && items.count >= 2 && current == shown - static_cast<int> (type->min) && std::strlen (items.title) > 0,
                   "populateChoiceList lists the choices of Choice0 and marks the current one");
            check (plugin->choiceItems (headerIndex (h::Choice1), items, current) && items.count == 3
                       && std::strcmp (items.names[0], "LOW") == 0 && std::strcmp (items.names[2], "HIGH") == 0 && current == 1,
                   "the BAND list holds the three bands");
            check (! plugin->choiceItems (headerIndex (h::Choice2), items, current), "a hidden choice slot opens no list");

            // the host writes the chosen row into the handle: the plugin queues it with the published cell
            plugin->nativeFxChoices.report (plugin->nativeFxChoices.at (0));
            setInternalParameter (&effect, headerIndex (h::Choice0), type->numChoices > 2 ? 2.0f / (type->numChoices - 1) : 1.0f);
            float taken = -1.0f;
            check (plugin->nativeFxChoices.take (0, slots[0], taken), "a Choice0 write reaches the editor");

            // the Rack list: every rack of the selected item, written as rack / (n - 1); a bypassed effect can be moved too
            plugin->nativeFxHeader.publish (reverbState (0, false), generation());
            check (plugin->choiceItems (headerIndex (h::Rack), items, current) && items.count == synthyboy::kNumFxRacks
                       && std::strcmp (items.names[2], "BUS 2") == 0 && current == 0,
                   "the RACK list holds the ten racks of an instance-0 module and works while the effect is off");
            check (! plugin->choiceItems (headerIndex (h::Choice0), items, current), "a bypassed effect opens no choice list (the off veil covers the panel)");
        }
    }

    // ---- the FX filter has one grouped STYLE list: the model is the group, a row is a (model, style) pair that only the list writes
    {
        const int source = nu::fxSourceOf ("fxfilter.style"), index = slotParam (synthyboy::kFxTypeFilter, "fxfilter.style");
        const auto* style = nu::fxSourceInfo (source);
        check (style != nullptr, "fxfilter.style exists");
        if (style != nullptr)
        {
            nu::ChoiceSlot slots[nu::kFxChoices];
            slots[0].target = index;
            slots[0].source = source;
            slots[0].kind = nu::fxDomainKind (*style, 2);
            std::snprintf (slots[0].label, sizeof slots[0].label, "STYLE");
            plugin->nativeFxChoices.publish (slots, nu::kFxChoices);
            plugin->nativeFxHeader.publish (reverbState (0), generation());

            synthyboy_mpc::nativeui::choicelist::Items items;
            int current = -1;
            check (plugin->choiceItems (headerIndex (h::Choice0), items, current) && items.count == nu::filterstyles::rowCount()
                       && current == nu::filterstyles::flatIndex (2, 0), "the FX filter STYLE list holds every (model, style) row and marks the current model's row");
            plugin->nativeFxChoices.report (plugin->nativeFxChoices.at (0));
            setInternalParameter (&effect, headerIndex (h::Choice0), nu::filterstyles::rowValue (2, 0));
            float taken = -1.0f;
            check (! plugin->nativeFxChoices.take (0, slots[0], taken), "a write that is not a list row is dropped");
            plugin->applyChoiceSelection (&effect, headerIndex (h::Choice0), nu::filterstyles::rowValue (3, 1), false);
            int model = -1, row = -1;
            check (plugin->nativeFxChoices.take (0, slots[0], taken) && nu::filterstyles::decode (taken, model, row) && model == 3 && row == 1,
                   "a list row reaches the editor as its (model, style) pair");
        }
    }

    // ---- the left FX tab keeps its display values readable and arms no write (suspendNativeFx, page-load pattern rule 6)
    {
        const auto state = reverbState (1);
        plugin->nativeFxHeader.publish (state, generation());
        plugin->nativeFxHeader.report (plugin->nativeFxHeader.at (h::MoveLeft));
        plugin->overlayView.suspendNativeFx();
        check (plugin->nativeFxHeader.suspended() && plugin->nativeFxCells.suspended() && plugin->nativeFxChoices.suspended()
                   && plugin->nativeFxChain.suspended() && plugin->nativeFxBands.suspended(), "suspendNativeFx suspends all five FX banks");
        const auto panels = fxl::panelsOf (synthyboy::kFxTypeReverb);
        check (getInternalParameter (&effect, headerIndex (h::Page)) == 0.5f && display (&effect, h::Page) == panels.names[1]
                   && getInternalParameter (&effect, headerIndex (h::ActiveRack)) == 0.5f && display (&effect, h::Title) == "REVERB"
                   && getInternalParameter (&effect, headerIndex (h::Layout)) == 0.5f, "a suspended header keeps values, tab name and title readable");
        setInternalParameter (&effect, headerIndex (h::MoveLeft), 1.0f);
        float taken = -1.0f;
        check (! plugin->nativeFxHeader.take (h::MoveLeft, state, taken), "a suspended header takes no write");
        // the tab returns: the next publish re-arms the bank with fresh input revisions
        plugin->nativeFxHeader.publish (state, generation());
        check (! plugin->nativeFxHeader.suspended(), "publishing again re-arms the header");
    }

    // ---- leaving and returning to FX while a popup list (Choice0) is open
    {
        const int source = nu::fxSourceOf ("reverb.type"), index = slotParam (synthyboy::kFxTypeReverb, "reverb.type");
        const auto* type = nu::fxSourceInfo (source);
        if (type != nullptr && type->choices != nullptr && type->numChoices >= 2)
        {
            nu::ChoiceSlot slots[nu::kFxChoices];
            slots[0].target = index;
            slots[0].source = source;
            slots[0].kind = nu::fxDomainKind (*type, 0);
            std::snprintf (slots[0].label, sizeof slots[0].label, "TYPE");
            const auto state = reverbState (0);
            plugin->nativeFxHeader.publish (state, generation());
            plugin->nativeFxChoices.publish (slots, nu::kFxChoices);

            synthyboy_mpc::nativeui::choicelist::Items items;
            int current = -1;
            check (plugin->choiceItems (headerIndex (h::Choice0), items, current) && items.count >= 2,
                   "Choice0 popup list opens before leaving FX");

            // Leave FX while popup is open: suspendNativeFx blocks stale writes
            plugin->overlayView.suspendNativeFx();
            check (plugin->nativeFxChoices.suspended(), "suspendNativeFx suspends nativeFxChoices");
            setInternalParameter (&effect, headerIndex (h::Choice0), 1.0f);
            float taken = -1.0f;
            check (! plugin->nativeFxChoices.take (0, slots[0], taken),
                   "Choice0 write while suspended is not taken");

            // Return to FX: re-publishing re-arms Choice0 for list open & pick
            plugin->nativeFxHeader.publish (state, generation());
            plugin->nativeFxChoices.publish (slots, nu::kFxChoices);
            check (! plugin->nativeFxChoices.suspended(), "re-publishing re-arms nativeFxChoices");
            check (plugin->choiceItems (headerIndex (h::Choice0), items, current) && items.count >= 2,
                   "Choice0 popup list opens after returning to FX");
            plugin->nativeFxChoices.report (plugin->nativeFxChoices.at (0));
            setInternalParameter (&effect, headerIndex (h::Choice0), type->numChoices > 2 ? 2.0f / (type->numChoices - 1) : 1.0f);
            check (plugin->nativeFxChoices.take (0, slots[0], taken),
                   "Choice0 pick after returning to FX reaches the editor");
        }
    }

    // ---- cold pre-population: a private FxUi publishes the Main rack read-only, nothing is armed
    {
        auto cold = std::make_unique<PluginInstance>();
        cold->prepareFxPresentation();
        check (cold->nativeFxHeader.suspended() && cold->nativeFxChain.suspended() && cold->nativeFxCells.suspended(),
               "prepareFxPresentation leaves every FX bank suspended");
        check (cold->nativeFxChain.value (nu::fxchain::View) > 0.0f, "the cold chain shows at least the + tile (View > 0) before the first visit");
        check (cold->preparedFxDue.load (std::memory_order_acquire), "the first poll reports the prepared banks once");
        float taken = -1.0f;
        check (! cold->nativeFxChain.take (nu::fxchain::Menu, nu::fxchain::State {}, taken), "no gesture is armed by the cold publish");
    }

    // ---- the band tile texts of the M/S splitter: its kind (16) survives the published lane bits, so the tile names MID / SIDE and shows no frequency range
    {
        nu::fxbands::State bands;
        bands.shown = true;
        bands.bands = 2;
        for (int l = 0; l < 2; ++l)
        {
            bands.lane[static_cast<size_t> (l)].kind = synthyboy_mpc::ui::fxl::kKindSplitterMs;
            bands.lane[static_cast<size_t> (l)].band = l;
        }
        nu::fxbands::Bank bank;
        bank.publish (bands, 1);
        char text[48];
        bank.text (nu::fxbands::kLaneHandles * 1 + nu::fxbands::Tile, text, sizeof text);
        check (std::strcmp (text, "SIDE") == 0, "the M/S tile of band 1 is named SIDE");
        bank.text (nu::fxbands::Tile, text, sizeof text);
        check (std::strcmp (text, "MID") == 0, "the M/S tile of band 0 is named MID");
        bank.text (nu::fxbands::Range, text, sizeof text);
        check (std::strstr (text, " Hz") == nullptr, "the M/S tile shows no frequency range");
    }

    std::printf ("FX header host metadata: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
