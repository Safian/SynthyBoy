// The slot detail page of the Mod tab shows the choice of its three list fields: Source and Aux Source write the name of the slot's source,
// Target the name of its destination, the same texts the matrix row of the slot shows. The fields without a choice (Back) stay empty, and
// nothing is written while the page is not published.
// Usage: mod_detail_display_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

static int fails = 0;
static void check (bool ok, const std::string& what)
{
    if (! ok)
    {
        std::printf ("FAIL %s\n", what.c_str());
        ++fails;
    }
}

int main()
{
    namespace nd = synthyboy_mpc::nativeui::moddetail;
    using synthyboy_mpc::overlay::ModUi;
    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = synthyboy_mpc::hostmap::hostParamCount();
    auto shown = [&] (int field)
    {
        char text[kVstMaxParamStrLen * 8] {};
        const int host = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kModDetailControl + field);
        check (host >= 0, "the detail field has a host parameter");
        pluginDispatcher (&effect, effGetParamDisplay, host, 0, text, 0.0f);
        return std::string (text);
    };

    const auto slot = synthyboy::modSlotParams (0);
    plugin->paramMirror[slot.source].store (3.0f);
    plugin->paramMirror[slot.destination].store (5.0f);
    plugin->paramMirror[slot.auxSource].store (2.0f);
    check (shown (nd::Source).empty() && shown (nd::Target).empty(), "nothing is shown while the page is not published");

    std::array<synthyboy_mpc::nativeui::FxCell, nd::kHandles> fields {};
    fields[nd::Source] = { slot.source, 0, synthyboy_mpc::nativeui::kFxToggle };
    fields[nd::Target] = { slot.destination, 0, synthyboy_mpc::nativeui::kFxToggle };
    fields[nd::AuxSource] = { slot.auxSource, 0, synthyboy_mpc::nativeui::kFxToggle };
    plugin->nativeModDetailNavigation.publish (1, fields.data());

    check (std::strlen (ModUi::sourceName (3)) > 0 && shown (nd::Source) == ModUi::sourceName (3), "Source shows the name of the slot's source, got '" + shown (nd::Source) + "'");
    check (std::strlen (ModUi::destName (5)) > 0 && shown (nd::Target) == ModUi::destName (5), "Target shows the name of the slot's destination, got '" + shown (nd::Target) + "'");
    check (shown (nd::AuxSource) == ModUi::sourceName (2), "Aux Source shows the name of the auxiliary source, got '" + shown (nd::AuxSource) + "'");
    check (shown (nd::Back).empty(), "Back has no text");

    plugin->paramMirror[slot.auxSource].store (0.0f);
    check (shown (nd::AuxSource) == "NONE", "Aux Source without a source reads NONE, got '" + shown (nd::AuxSource) + "'");
    plugin->paramMirror[slot.source].store (4.0f);
    check (shown (nd::Source) == ModUi::sourceName (4), "Source follows a change of the slot's source");
    check (plugin->nativeModDetailChoice (nd::Source, fields[nd::Source]) == 4 && plugin->nativeModDetailChoice (nd::Back, fields[nd::Back]) == 0,
           "the choice the display thread compares follows the source and is 0 for a field without one");

    // The delay dial shares one host handle. Both modes can read zero.
    namespace nu = synthyboy_mpc::nativeui;
    namespace m = nu::mod;
    auto& navigation = plugin->nativeModDetailNavigation;
    const auto deleteOffset = nu::kModDetailControl + nd::Delete;
    auto tapDelete = [&] (float value) { setInternalParameter (&effect, PluginInstance::nativeUiBase() + deleteOffset, value); };
    float action = 0.0f;
    auto takeDelete = [&] { return navigation.take (nd::Delete, fields[nd::Delete], action) && action == 1.0f; };
    fields[nd::Delete] = { 2, 0, nu::kFxToggle };
    navigation.publish (1, fields.data());
    navigation.report (navigation.at (nd::Delete));
    check (shown (nd::Delete) == "DELETE" && plugin->nativeUiValue (deleteOffset) == 0.0f, "delete starts disarmed");
    tapDelete (0.0f);
    check (! takeDelete(), "a stale confirmation cannot arm delete");
    tapDelete (1.0f);
    check (takeDelete(), "the first press requests arming");
    fields[nd::Delete].source = 1;
    navigation.publish (1, fields.data());
    tapDelete (0.0f);
    check (! takeDelete(), "confirmation requires a reported armed face");
    navigation.report (navigation.at (nd::Delete));
    check (shown (nd::Delete) == "CONFIRM?" && plugin->nativeUiValue (deleteOffset) == 1.0f, "the same handle shows confirmation");
    tapDelete (1.0f);
    check (! takeDelete(), "a repeated arm cannot confirm");
    tapDelete (0.0f);
    check (takeDelete(), "a second press confirms");
    tapDelete (0.0f);
    ++fields[nd::Delete].target;
    navigation.publish (1, fields.data());
    check (! takeDelete(), "a confirmation cannot follow a slot change");

    namespace master = nu::master;
    const auto clipOffset = nu::kMasterOutput + master::Clip;
    auto tapClip = [&] (float value) { setInternalParameter (&effect, PluginInstance::nativeUiBase() + clipOffset, value); };
    plugin->nativeMasterView.store (master::Main);
    tapClip (1.0f);
    check (plugin->nativeUiValue (clipOffset) == 0.0f && ! plugin->overlayView.takeNativeMasterClipClear(),
           "a dark clip indicator stays dark");
    check (plugin->nativeMasterClearAck.exchange (false), "a dark tap reasserts the actual readout");
    plugin->nativeMasterValues[master::Clip].store (1.0f);
    tapClip (1.0f);
    check (! plugin->nativeMasterClearAck.load() && ! plugin->overlayView.takeNativeMasterClipClear(),
           "a host echo cannot clear a peak or trigger another report");
    tapClip (0.0f);
    check (plugin->overlayView.takeNativeMasterClipClear() && ! plugin->overlayView.takeNativeMasterClipClear(),
           "one tap clears the timed clip indicator once");
    plugin->nativeMasterView.store (master::Hidden);
    tapClip (0.0f);
    check (! plugin->overlayView.takeNativeMasterClipClear(), "Master ignores hidden clip requests");

    constexpr int delay = m::kDetail + m::Delay;
    const int delayHost = synthyboy_mpc::hostmap::internalToHost (PluginInstance::nativeUiBase() + nu::kModFields + delay);
    std::array<nu::FxCell, m::kFields> cells {};
    for (int mode : {m::DetailDelay, m::DetailBeats})
    {
        const int target = mode == m::DetailDelay ? slot.delay : slot.delayBeats;
        cells[delay] = { target, target, nu::kFxDial };
        plugin->nativeMod.publish (mode, cells.data());
        const auto snapshot = plugin->nativeMod.at (delay);
        check (plugin->nativeMod.needsReport (snapshot), "a zero-valued delay change requires a new report");
        char caption[128] {};
        pluginDispatcher (&effect, effGetParamName, delayHost, 0, caption, 0.0f);
        check (std::strcmp (caption, mode == m::DetailDelay ? "DELAY" : "BEATS") == 0, "sync selects the dial caption");
        VstParameterProperties actual {}, expected {};
        fillParameterProperties (synthyboy::paramTable()[target], &expected);
        check (pluginDispatcher (&effect, effGetParameterProperties, delayHost, 0, &actual, 0.0f) == 1
               && actual.flags == expected.flags && actual.stepFloat == expected.stepFloat
               && actual.smallStepFloat == expected.smallStepFloat && actual.largeStepFloat == expected.largeStepFloat,
               "the delay dial takes the step of its bound parameter");
        plugin->nativeMod.report (snapshot);
        float value = 0;
        check (! plugin->nativeMod.take (delay, cells[delay], value), "sync discards a pending edit of the other delay");
        plugin->nativeMod.post (snapshot, 0.5f);
    }

    if (fails == 0)
        std::printf ("mod_detail_display_host: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
