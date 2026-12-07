// The LFO page's header dropdowns (WAVEFORM 2788, STYLE 2789, DIVISION 2795, MODE 2798, DIRECTION 2803): an opener write through setInternalParameter + choiceListPoll opens the list with the right title and rows.
// Usage: lfo_choice_list_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "native_choice_list.h"
#include "native_ui_params.h"

namespace cl = synthyboy_mpc::nativeui::choicelist;
namespace nu = synthyboy_mpc::nativeui;

static int fails = 0;
static void check (bool ok, const char* what) { if (! ok) { std::printf ("FAIL %s\n", what); ++fails; } }
static double steadyClock() { return static_cast<double> (PluginInstance::steadyMs()); }

int main()
{
    namespace n = nu::lfo;
    auto hostMaster = [] (AEffect*, VstInt32, VstInt32, VstIntPtr, void*, float) -> VstIntPtr { return 0; };
    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    plugin->audioMaster = hostMaster;
    plugin->hostKnows.store (true, std::memory_order_release);

    // the state lfo_ui.h nativeView publishes for the standard LFO 1 in Hz mode (layout 1): every field the page shows
    n::ViewState state;
    state.selection = 1;
    state.layout = 1;
    state.preset = 1;
    state.fields = n::bit (n::kAction);
    for (int field = 0; field < n::kCount; ++field)
        if (field != n::kStyle && field != n::kRandomMode && field != n::kRandomStereo && field != n::kDivision
            && field != n::kTranspose && field != n::kTune && field != n::kAction && field != n::kLayout && PluginInstance::nativeLfoInfo (field) != nullptr)
            state.fields |= n::bit (field);
    state.values[n::kLayout] = static_cast<float> (state.layout) / n::kLayoutLast;
    plugin->nativeLfo.publish (state);

    struct Case { int field; const char* title; };
    const Case cases[] = { { n::kShape, "WAVEFORM" }, { n::kMode, "MODE" }, { n::kDirection, "DIRECTION" } };
    double clock = 1.0e6;
    for (const auto& c : cases)
    {
        const int handle = synthyboy_mpc::hostmap::kNativeUiBase + nu::kLfoBase + c.field;
        const int slot = cl::slotOfHandle (handle);
        check (slot >= 0, "the LFO field has an opener slot");
        plugin->choiceSession->post (slot, clock);
        plugin->overlayView.nativeScreenShown (13);
        plugin->choiceListPoll (&effect, clock + 300.0);
        check (plugin->choiceSession->isOpen() && std::strcmp (plugin->choiceSession->title(), c.title) == 0, c.title);
        plugin->choiceListClose();
        clock += 1.0e5;
    }
    // the real tap on the header dropdown: the host writes the opener of the skin (its opener handle, ResetOnGestureEnd: 1, then 0) and shows its popup over the page. The popup takes the page's markers off the
    // screen, the overlay then withdraws the page state (LfoUi::leftTab -> setNativeLfoState ({})): the list must still open, and the chosen row must still be written.
    const int shapeHandle = synthyboy_mpc::hostmap::kNativeUiBase + nu::kLfoBase;
    const int shapeSlot = cl::slotOfHandle (shapeHandle);
    check (cl::slotParameter (shapeSlot) == synthyboy_mpc::hostmap::kNativeUiBase + nu::kChoiceListTail + (shapeSlot - cl::kFirstBlockSlots), "WAVEFORM is an opener of the choice-list tail block");
    plugin->nativeLfoPoll (&effect);   // the display thread reports the page: writes are armed
    clock = steadyClock();
    setInternalParameter (&effect, cl::slotParameter (shapeSlot), 1.0f);
    setInternalParameter (&effect, cl::slotParameter (shapeSlot), 0.0f);
    plugin->overlayView.setNativeLfoState ({});   // the page leaves its tab under the popup
    check (plugin->nativeLfo.publication() != 0, "a page withdrawn while its list is requested keeps its state");
    plugin->choiceListPoll (&effect);
    check (plugin->choiceSession->isOpen() && std::strcmp (plugin->choiceSession->title(), "WAVEFORM") == 0, "its opener opens WAVEFORM although the page left its tab");
    {
        // the choice list lines of the overlay status file (IInstance::diagnostics)
        std::string diag;
        plugin->overlayView.diagnostics (diag);
        const std::string want = "choice_list_last_request: slot " + std::to_string (shapeSlot) + " handle " + std::to_string (shapeHandle) + "\n";
        check (diag.find ("choice_list_requests: 1\n") != std::string::npos, "status: one opener write seen");
        check (diag.find (want) != std::string::npos, "status: the request taken names slot and handle");
        check (diag.find ("choice_list_last_items: true count 13 title WAVEFORM\n") != std::string::npos, "status: choiceItems true, 13 rows, WAVEFORM");
        check (diag.find ("choice_list_open: 1\n") != std::string::npos && diag.find ("lfo_publication: ") != std::string::npos
                   && diag.find ("lfo_publication: 0\n") == std::string::npos, "status: list open, LFO publication non-zero");
    }
    plugin->overlayView.setNativeLfoState ({});
    plugin->nativeLfoPoll (&effect);
    check (plugin->nativeLfo.publication() != 0, "the state stays while the list is open");
    plugin->applyChoiceSelection (&effect, shapeHandle, 0.5f);   // a row of the list
    float written = -1.0f;
    check (plugin->nativeLfo.take (state, n::kShape, written) && std::fabs (written - 0.5f) < 1.0e-6f, "the chosen row is a pending write of the page");
    plugin->choiceListClose();
    plugin->nativeLfoPoll (&effect);
    check (plugin->nativeLfo.publication() == 0, "after the list closed the withdrawn state is withdrawn");
    {
        std::string diag;
        plugin->overlayView.diagnostics (diag);
        check (diag.find ("choice_list_last_close_reason: plugin\n") != std::string::npos && diag.find ("choice_list_open: 0\n") != std::string::npos, "status: closed by the plugin, not open");
    }
    plugin->overlayView.setNativeLfoState (state);
    check (plugin->nativeLfo.publication() != 0, "the page publishes again when it returns");
    // no list requested: leaving the tab withdraws the state at once, as before
    plugin->overlayView.setNativeLfoState ({});
    check (plugin->nativeLfo.publication() == 0, "leaving the tab without a list withdraws the state");
    namespace pick = nu::lfopick;
    constexpr int targetHandle = synthyboy_mpc::hostmap::kNativeUiBase + nu::kLfoPick + pick::fieldHandle (pick::Target);
    const int targetSlot = cl::slotOfHandle (targetHandle);
    check (targetSlot >= 0, "ADD TARGET has one opener");
    pick::State picker;
    picker.context.view = pick::AddTarget;
    picker.context.owner = 1;
    picker.fields = uint64_t { 1 } << pick::Target;
    const auto& destinations = synthyboy_mpc::overlay::uibind::DestIndex::get();
    const auto range = pick::rangeOf (static_cast<int> (synthyboy::modDestinationCount()));
    for (int lfo : { 0, 10 })   // a regular LFO and a random LFO share the same picker
    {
        picker.context.slot = lfo;
        plugin->overlayView.setNativeLfoPick (picker);
        plugin->nativeLfoPickPoll (&effect);
        plugin->overlayView.nativeScreenShown (lfo == 0 ? 13 : 23);
        setInternalParameter (&effect, cl::slotParameter (targetSlot), 1.0f);
        check (plugin->overlayView.nativeScreenListOpen(), "popup holds the LFO editor as soon as the opener is written");
        plugin->choiceListPoll (&effect);
        auto& session = *plugin->choiceSession;
        check (session.isOpen() && std::strcmp (session.title(), "ADD TARGET") == 0, "ADD TARGET opens the shared drawer");
        check (session.items().groupCount == static_cast<int> (destinations.groups.size()), "all matrix destination groups are present");
        const auto firstGroup = destinations.choices.front();
        float leaf = -1.0f;
        check (session.rowOpensLevel (0) && ! session.choose (0, leaf) && session.deeperLevel(), "a group navigates without applying");
        check (session.choose (0, leaf) && range.decode (leaf) == firstGroup.front(), "a leaf carries its matrix destination");
        plugin->applyChoiceSelection (&effect, targetHandle, leaf);
        check (plugin->overlayView.takeNativeLfoPick (picker, pick::Target, written) && range.decode (written) == firstGroup.front(), "only the active LFO/RND editor receives the destination");
        auto other = picker;
        ++other.context.slot;
        plugin->applyChoiceSelection (&effect, targetHandle, leaf);
        plugin->overlayView.setNativeLfoPick (other);
        check (! plugin->overlayView.takeNativeLfoPick (other, pick::Target, written), "a pending destination cannot reach another tab");
        plugin->choiceListClose ();
        // Separate the two opener gestures in the debouncer without wall-clock sleeps.
        plugin->choiceSession = std::make_unique<cl::ChoiceList>();
    }
    if (fails == 0)
        std::printf ("lfo_choice_list_host: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
