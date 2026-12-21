// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
// Focused native stereo meter acceptance through the actual VST dispatcher.
#include "../synthyboy_mpc.cpp"
namespace
{
int failures = 0;
void check (bool ok, const char* message)
{
    if (! ok) { std::fprintf (stderr, "FAIL: %s\n", message); ++failures; }
}
VstIntPtr callback (AEffect*, VstInt32 opcode, VstInt32, VstIntPtr, void*, float)
{
    return opcode == audioMasterVersion ? 2400 : 0;
}
struct Rig
{
    PluginInstance plugin;
    AEffect effect {};
    Rig()
    {
        effect.object = &plugin;
        effect.setParameter = setInternalParameter;
        effect.getParameter = getInternalParameter;
        effect.dispatcher = dispatch;
        effect.numParams = PluginInstance::nativeUiBase() + synthyboy_mpc::nativeui::kCount;
        plugin.audioMaster = callback;
        plugin.hostKnows.store (true, std::memory_order_release);
    }
};
}
#include "mixer_stereo_checks.h"
namespace
{
void testMixerEntryExitPublication()
{
    Rig rig;
    namespace n = synthyboy_mpc::nativeui;
    namespace ov = synthyboy_mpc::overlay;
    ov::MixerUi ui;
    ov::UiStack stack;
    ov::page::Input input;
    synthyboy::LiveValues live;
    for (int s = 0; s < n::kMixerStrips; ++s)
    {
        live.stripPeakL[s] = 0.2f; live.stripPeakR[s] = 0.3f;
        live.stripHoldL[s] = 0.4f; live.stripHoldR[s] = 0.5f;
        live.stripClipL[s] = 1.0f; live.stripClipR[s] = 1.0f;
    }
    input.live = &live;
    ui.update (rig.plugin.overlayView, stack, 1000.0, input);
    check (rig.plugin.nativeMixerActive.load() && !rig.plugin.uiFullOpen.load(), "Mixer entry activates native cells without hiding the native root");
    rig.plugin.nativeMixerPoll (&rig.effect);
    const float expected[] = { 0.2f, 0.3f, 0.4f, 0.5f, 1.0f, 1.0f };
    for (int f = 0; f < n::kMixerStereoFields; ++f)
        for (int s = 0; s < n::kMixerStrips; ++s)
            check (rig.plugin.nativeUiReported[n::kMixerStereoBase + f * n::kMixerStrips + s] == expected[f], "Mixer entry publishes all six fields of every channel");
    ui.leftTab (rig.plugin.overlayView);
    rig.plugin.nativeMixerPoll (&rig.effect);
    check (!rig.plugin.nativeMixerActive.load() && !rig.plugin.uiFullOpen.load(), "Mixer exit releases the native gate and the full-page marker");
    for (int i = 0; i < n::kMixerStereoFields * n::kMixerStrips; ++i)
        check (rig.plugin.nativeUiReported[n::kMixerStereoBase + i] == 0.0f, "Mixer exit publishes zero for every meter field");
    ui.update (rig.plugin.overlayView, stack, 1200.0, input);
    rig.plugin.nativeMixerPoll (&rig.effect);
    check (rig.plugin.nativeMixerActive.load() && rig.plugin.nativeUiReported[n::kMixerStereoBase] == expected[0], "Mixer re-entry resumes meter publication");
}

void testMixerHostEditGate()
{
    Rig rig;
    auto& plugin = rig.plugin;
    auto& effect = rig.effect;
    namespace n = synthyboy_mpc::nativeui;
    namespace cl = n::choicelist;
    auto index = [] (const std::string& key) {
        return synthyboy::findParamIndex (synthyboy::hashKey (key.c_str()));
    };
    auto write = [&] (int parameter, float normalized) {
        effect.setParameter (&effect, parameter, normalized);
    };
    auto read = [&] (int parameter) {
        return effect.getParameter (&effect, parameter);
    };
    auto same = [] (float a, float b) { return std::fabs (a - b) < 1.0e-5f; };
    auto items = std::make_unique<cl::Items>();
    plugin.restoreClose();
    const int noiseSoloVisual = PluginInstance::nativeUiBase() + n::kMixerSoloVisual + 4;
    const auto expected = synthyboy::computeMixerRouteState (0, 0, [&] (int i) { return plugin.paramMirror[i].load(); });
    check (same (read (noiseSoloVisual), static_cast<float> (expected.soloVisual[4]) / n::mixer::kLastVisualState),
           "cold native Mixer visual cache reflects default generator power before page entry");
    int strip = 0;
    for (const char* source : { "osc1", "osc2", "osc3", "osc4", "noise" })
    {
        const std::string prefix = std::string (source) + ".";
        const int power = index (prefix + "on"), level = index (prefix + "level"), dest = index (prefix + "destination");
        const int solo = PluginInstance::nativeUiBase() + n::kMixerControl + n::mixer::kSolo + strip;
        const int mute = PluginInstance::nativeUiBase() + n::kMixerControl + n::mixer::kMute + strip;
        const int q = PluginInstance::qBase();
        plugin.overlayView.setNativeMixerActive (true);
        write (power, 1.0f);
        write (level, 0.25f);
        write (dest, 0.0f);
        write (solo, 1.0f);
        write (mute, 1.0f);
        check (read (solo) == 1.0f && read (mute) == 1.0f, "enabled Mixer source accepts Solo/Mute");

        const int targets[] = { level };
        plugin.overlayView.setQGroup (targets, 1);
        plugin.overlayView.finishQBindingUpdate (plugin.overlayView.qBindingRevision());
        plugin.qPoll (&effect);
        write (q, 0.5f);
        check (same (read (level), 0.5f), "enabled source accepts actual host Q proxy");
        const int slot = cl::slotOfHandle (dest);
        check (slot >= 0, "source destination has a native list opener");
        int current = 0;
        check (plugin.choiceItems (dest, *items, current, true), "enabled source lists destination choices");
        write (cl::slotParameter (slot), 1.0f);
        plugin.choiceListPoll (&effect);
        check (plugin.choiceSession->isOpen(), "native source destination popup opens while enabled");

        // Off arrives before the display thread refreshes the skin/Q bank or a pending popup row.
        write (power, 0.0f);
        const float oldLevel = read (level);
        write (q, 0.75f);
        check (same (read (level), oldLevel), "queued real host Q turn cannot edit a disabled Mixer source");
        for (const char* field : { "level", "pan", "bus1_send", "bus2_send", "destination" })
        {
            const int real = index (prefix + field);
            const float previous = read (real);
            write (real, previous < 0.5f ? 0.9f : 0.1f);
            check (same (read (real), previous), "disabled Mixer native handle retains its stored value");
        }
        plugin.mixerHandlesDue.store (false);
        write (solo, 0.0f);
        write (mute, 0.0f);
        check (read (solo) == 1.0f && read (mute) == 1.0f && plugin.mixerHandlesDue.load(),
               "disabled source rejects native Solo/Mute writes and re-reports saved masks");
        check (! plugin.choiceItems (dest, *items, current, true), "disabled source cannot open a destination list");
        plugin.nativeMixerPoll (&effect);
        const int visual = PluginInstance::nativeUiBase() + n::kMixerMuteVisual + strip;
        const float disabledVisual = static_cast<float> (synthyboy::mixer_visual::kDisabled) / n::mixer::kLastVisualState;
        check (same (read (visual), disabledVisual), "active disabled source publishes the disabled visual state");
        plugin.overlayView.setNativeMixerActive (false); // host popup can hide the Mixer markers
        plugin.nativeMixerPoll (&effect);
        check (same (read (visual), disabledVisual), "leaving Mixer retains read-only visual cache");
        const float oldDest = read (dest);
        plugin.applyChoiceSelection (&effect, dest, 1.0f, true);
        check (same (read (dest), oldDest), "queued popup leaf cannot edit source after it powers off");
        plugin.choiceListPoll (&effect);
        check (! plugin.choiceSession->isOpen(), "source power-off ends the open destination session");
        check (plugin.choiceItems (dest, *items, current), "other pages retain their normal list policy");

        write (level, 0.1f);
        check (same (read (level), 0.1f), "ordinary real host writes are still accepted outside Mixer");
        plugin.overlayView.setNativeMixerActive (true);
        write (power, 1.0f);
        write (level, 0.4f);
        write (solo, 0.0f);
        write (mute, 0.0f);
        check (same (read (level), 0.4f) && read (solo) == 0.0f && read (mute) == 0.0f,
               "re-enabled source restores the editable Mixer controls");
        ++strip;
    }

    // Filters and returns remain routable when bypassed (only the algorithm is off).
    for (const char* source : { "filter1", "filter2", "bus1", "bus2" })
    {
        const std::string prefix = std::string (source) + ".";
        write (index (prefix + (prefix[0] == 'f' ? "on" : "fx_bypass")), prefix[0] == 'f' ? 0.0f : 1.0f);
        const int level = index (prefix + "level"), dest = index (prefix + "destination");
        write (level, 0.0f);
        int current = 0;
        check (same (read (level), 0.0f) && plugin.choiceItems (dest, *items, current, true),
               "bypassed filters and effect returns retain native Mixer edits and destination lists");
        const int targets[] = { level };
        plugin.overlayView.setQGroup (targets, 1);
        plugin.overlayView.finishQBindingUpdate (plugin.overlayView.qBindingRevision());
        plugin.qPoll (&effect);
        write (PluginInstance::qBase(), 1.0f);
        check (same (read (level), 1.0f), "bypassed filter/return accepts host Q proxy");
    }
}
}
int main()
{
    testMixerStereoSignalAndReadonlyBridge();
    testMixerHostEditGate();
    testMixerEntryExitPublication();
    return failures != 0;
}
