// The native choice lists (shell-mpc/native_choice_list.h and PluginInstance choiceListPoll / applyChoiceSelection): opener debounce, paged session, two-level WARP list, suspended native Osc banks and FromGesture fast taps.
// Usage: choice_list_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../synthyboy_mpc.cpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <cstdio>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

#include "native_choice_list.h"
#include "native_ui_params.h"
#include "warp_choice_groups.h"

namespace cl = synthyboy_mpc::nativeui::choicelist;
namespace nu = synthyboy_mpc::nativeui;
namespace wg = synthyboy_mpc::nativeui::warpgroups;
namespace hm = synthyboy_mpc::hostmap;

/** The place on the host list of the engine parameter with this key. */
static int hostOfEngine (const char* key) { return hm::engineToInternal (synthyboy::findParamIndex (synthyboy::hashKey (key))); }

static int fails = 0;
static void check (bool ok, const char* what) { if (! ok) { std::printf ("FAIL %s\n", what); ++fails; } }

static void fill (cl::Items& items, int count)
{
    items.clear();
    items.setTitle ("TEST");
    char name[16];
    for (int i = 0; i < count; ++i)
    {
        std::snprintf (name, sizeof name, "Item %d", i);
        items.add (name, count > 1 ? static_cast<float> (i) / static_cast<float> (count - 1) : 0.0f);
    }
}

// Exercise the actual host writes, including release before the next display poll.
static void checkDrawerLifecycle()
{
    const int key = hostOfEngine ("master.scale.type");
    check (cl::slotOfHandle (hostOfEngine ("master.scale.key")) < 0, "the root piano has no choice-list opener");
    const int opener = cl::slotParameter (cl::slotOfHandle (key));
    const auto row = [] (int i) { return hm::kNativeUiBase + nu::modBoardOffset (nu::modboard::ListRow + i); };
    struct Drawer
    {
        std::unique_ptr<PluginInstance> instance = std::make_unique<PluginInstance>();
        AEffect effect {};
        double now = 1000.0;
        Drawer()
        {
            effect.object = instance.get();
            instance->audioMaster = [] (AEffect*, VstInt32, VstInt32, VstIntPtr, void*, float) -> VstIntPtr { return 0; };
            instance->hostKnows.store (true, std::memory_order_release);
            screen (2);
        }
        void screen (int id) { instance->overlayView.nativeScreenShown (id); }
        void tap (int id)
        {
            setInternalParameter (&effect, id, 1.0f);
            setInternalParameter (&effect, id, 0.0f);
        }
        void poll (double delta = 1.0)
        {
            instance->choiceListPoll (&effect, now += delta);
            instance->nativeUiPoll (&effect);   // arm only the cell revisions actually reported to the host
            instance->uiPoll (&effect);
        }
        bool open() const { return instance->overlayView.nativeChoiceListOpen(); }
    };

    Drawer popup, peer;
    peer.tap (opener);
    peer.screen (3);
    peer.poll();
    check (! peer.open(), "popup: a queued opener cannot open the drawer on a different tab");
    peer.tap (opener);
    peer.instance->stateGeneration.fetch_add (1);
    peer.poll();
    check (! peer.open() && ! peer.instance->overlayView.nativeListInputBlocked(), "popup: preset change cancels pending opener");
    peer.screen (-1);
    popup.tap (opener);
    popup.poll();
    popup.screen (-1);
    popup.poll (cl::kDebounceMs);
    popup.tap (row (2));
    popup.poll();
    popup.tap (row (4)); // a second write before the host finishes closing
    popup.poll();
    check (popup.open() && std::fabs (getInternalParameter (&popup.effect, key) - 2.0f / 19.0f) < 1.0e-6f,
           "popup: rapid taps cannot replace the accepted leaf while awaiting dismissal");
    auto& view = popup.instance->overlayView;
    check (! peer.instance->overlayView.takeNativePopupClose(), "popup: an unrelated instance cannot consume the close");
    check (view.takeNativePopupClose() && ! view.takeNativePopupClose(), "popup: exactly one close per leaf");
    popup.screen (2);
    popup.poll();
    popup.tap (opener);
    popup.poll();
    check (popup.open() && popup.instance->choiceSession->rowIsCurrent (2), "popup: immediate reopen shows the committed choice");
    popup.screen (-1);
    popup.poll (cl::kDebounceMs);
    popup.tap (row (2));
    popup.poll();
    check (view.takeNativePopupClose(), "popup: selecting the current item requests dismissal too");
    popup.screen (2);
    popup.poll();
    popup.tap (opener);
    popup.poll();
    popup.screen (-1);
    popup.poll (cl::kDebounceMs);
    popup.tap (row (5));
    popup.poll();
    check (popup.instance->choiceSession->rowIsCurrent (5), "popup: reopening accepts a fresh row gesture");
    popup.screen (3);
    check (! view.takeNativePopupClose(), "popup: a tab change invalidates a delayed close before the next display poll");
    popup.poll();
    check (! popup.open(), "popup: the tab change ends the old session");

    peer.instance->nativeOverlayReporting.store (false);
    peer.tap (opener);
    peer.poll();
    peer.tap (row (3));
    peer.poll (cl::kDebounceMs);
    peer.tap (row (4));
    peer.poll();
    check (peer.instance->choiceSession->rowIsCurrent (4) && ! peer.instance->overlayView.takeNativePopupClose(),
           "popup: without overlay reporting the manual drawer remains usable");
}

// Keep the Play layout cached during the transition, as the host does between tabs.
static void checkVoiceSelectorsAfterPlay()
{
    namespace ov = synthyboy_mpc::overlay;
    using Router = synthyboy_mpc::QRouter;
    auto plugin = std::make_unique<PluginInstance>();
    AEffect effect {};
    effect.object = plugin.get();
    effect.numParams = hm::hostParamCount();
    const auto text = [&] (int q, int opcode = effGetParamDisplay) {
        char buf[128] {};
        pluginDispatcher (&effect, opcode, hm::internalToHost (hm::kQBase + q), 0, buf, 0.0f);
        return std::string (buf);
    };
    auto& bank = plugin->qBank;
    const auto turn = [&] (int q, float value) {
        return bank.hostWrite (q, value, false, [] (int, float) { check (false, "a selector must never edit an engine parameter"); });
    };
    plugin->overlayView.setPlaySelection (0, 5);
    plugin->overlayView.setPlaySelection (1, 3);
    nu::playenvlfo::State play;
    play.context.view = nu::playenvlfo::RndHz;
    play.context.lfo = nu::playenvlfo::kStandardLfos + 2;
    plugin->nativePlayEnvLfo.publish (play);
    const int selectors[] = { Router::encode (ov::PlayView::kVirtPlayOsc, Router::kVirtual), Router::kNone,
                              Router::encode (ov::PlayView::kVirtPlayEnv, Router::kVirtual), Router::encode (ov::PlayView::kVirtPlayLfo, Router::kVirtual) };
    bank.setGroup (selectors, 4);
    check (text (0) == "Noise" && text (2) == "Env 3" && text (3) == "RND 2", "Play selector texts follow their own saved choices");
    check (turn (0, 0.5f) == Router::Write::written, "queue a Play selector change before switching pages");

    ov::VoiceUi voice;
    ov::UiStack stack;
    stack.openFull (ov::VoiceUi::kElementPage);
    setInternalParameter (&effect, hostOfEngine ("voicectl.on"), 1.0f);
    plugin->qReadyRevision.store (plugin->qBindingState.load());
    voice.update (plugin->overlayView, stack, 100.0, {});
    check (text (0) == "STEP 1" && text (1) == "PAN" && bank.target (3) == hostOfEngine ("voicectl.s1.pan"),
           "Voice STEP and ROW replace Play Noise and VALUE follows PAN");
    check (text (0, effGetParamName) == nu::voice::kNames[nu::voice::kStep] && text (1, effGetParamName) == nu::voice::kNames[nu::voice::kRow]
           && text (1, effGetParamLabel).empty(), "Voice selectors use the native names and have no unit");
    check (turn (0, 1.0f) == Router::Write::written && turn (1, 1.0f) == Router::Write::written, "write the last Voice step and row");
    voice.update (plugin->overlayView, stack, 200.0, {});
    check (text (0) == "STEP 8" && text (1) == "MOD 2" && bank.target (3) == hostOfEngine ("voicectl.s8.mod2"),
           "Voice reads both selections back and retargets VALUE");
    const int editor = Router::encode (1, Router::kVirtual);
    bank.setGroup (&editor, 1);
    check (text (0).empty() && text (0, effGetParamName) == "Q 1", "a local editor ID cannot display a retained selector");
    bank.setGroup (selectors, 4);
    float value = 0.0f;
    check (! bank.takeVirtual (ov::PlayView::kVirtPlayOsc, value) && text (0) == "Noise", "a late write cannot change Play after returning");
}

int main()
{
    {
        // a title longer than the row (a deep folder path of a browser) keeps its end: the folder that is open
        cl::Items items;
        items.setTitle ("PLUGIN CONTENT / com.safian.synthyboy.factory-samples / instruments / glass_bells");
        const std::string shown = items.title;
        check (shown.size() < sizeof items.title && shown.rfind ("...", 0) == 0 && shown.size() >= 11 && shown.compare (shown.size() - 11, 11, "glass_bells") == 0, "a long list title keeps its end");
    }
    // ---- the table and the handle block
    {
        constexpr int filterCurveFirst = 125;
        check (cl::kSlots == filterCurveFirst + cl::kFilterCurveBlockSlots, "Filter curve openers follow the unchanged Setup block");
        check (cl::slotOfHandle (hostOfEngine ("osc1.destination")) == 0 && cl::slotOfHandle (hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcWarp1Type) == 93
               && cl::slotOfHandle (hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcWarp2Type) == 94 && cl::slotOfHandle (hostOfEngine ("osc1.unison.voices")) == -1,
               "slotOfHandle finds existing and appended warp slots, -1 for no opener");
        check (cl::slotHandle (46) == hm::kNativeUiBase + nu::oscDetailMenuOffset (1), "Granular LENGTH / DIVISION keeps its detail opener");
        check (cl::slotHandle (52) == -1 && cl::slotHandle (95) == -1 && cl::slotHandle (112) == -1
               && cl::slotOfHandle (hm::kNativeUiBase + nu::oscDetailMenuOffset (7)) == -1
               && cl::slotOfHandle (hm::kNativeUiBase + nu::oscDetailMenuOffset (8)) == -1
               && cl::slotOfHandle (hm::kNativeUiBase + nu::oscDetailMenuOffset (10)) == -1,
               "retired oscillator openers reserve their slots without a Data target");
        check (cl::slotOfHandle (hm::kNativeUiBase + nu::kOscAbcSettings) == -1 && cl::slotOfHandle (hm::kNativeUiBase + nu::kOscSettings) == -1 && cl::slotOfHandle (hm::kNativeUiBase + nu::kOscSettings + 7) == -1 && cl::slotOfHandle (hm::kNativeUiBase + nu::kOscSettings + 8) == 97,
               "Noise KIND has no list opener; Noise SOUND still uses its own slot");
        check (cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoBase) == 98 && cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoBase + nu::lfo::kStyle) == 99 && cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoBase + nu::lfo::kDivision) == 100
               && cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoBase + nu::lfo::kMode) == -1 && cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoBase + nu::lfo::kRandomMode) == 101 && cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoBase + nu::lfo::kDirection) == -1,
               "slotOfHandle resolves LFO WAVEFORM, STYLE, DIVISION and the random MODE; the LFO MODE and DIRECTION are radios without a list");
        check (cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoPick + 4) == 57 && cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoPick + 39) == -1
               && cl::slotOfHandle (hm::kNativeUiBase + nu::kFilterStyleMenu) == 19 && cl::slotOfHandle (hm::kNativeUiBase + nu::kFilterStyleMode) == -1,
               "ADD TARGET and STYLE each have one opener, retired slots keep their numbering");
        check (cl::slotOfHandle (hm::kNativeUiBase + nu::kFilterChainMenu) == 102 && cl::slotHandle (103) == -1 && cl::slotHandle (104) == -1,
               "slotOfHandle resolves Filter CHAIN handles");
        check (cl::slotOfHandle (hm::kNativeUiBase + nu::kFxChain + 34) == 105, "slotOfHandle resolves FX ADD handle");
        bool fxRackOk = true;
        for (int i = 0; i < 5; ++i)   // the Rack and the four panel choices: the header has no further list handle
        {
            const int handle = hm::kNativeUiBase + nu::kFxHeader + nu::fxheader::Rack + 4 * i;
            const int slot = 106 + i;
            fxRackOk = fxRackOk && cl::slotOfHandle (handle) == slot && cl::slotParameter (slot) == hm::kNativeUiBase + nu::kChoiceListTail + (slot - cl::kFirstBlockSlots);
        }
        check (fxRackOk, "slotOfHandle and slotParameter resolve the five FX header list handles");
        constexpr int setupFields[] { 0, 1, 4, 14, 15, 18, 21, 25 };
        bool setupListsBound = true;
        for (int i = 0; i < nu::kChoiceListSetupSlots; ++i)
        {
            const int slot = filterCurveFirst - nu::kChoiceListSetupSlots + i;
            const int data = hm::kNativeUiBase + nu::kOscDetail + 1 + setupFields[i];
            const bool radio = i == 0 || i == 2 || i == 4 || i == 7;   // Envelope, Phase, Scale, Pitch are radios
            setupListsBound = setupListsBound && cl::slotHandle (slot) == (radio ? -1 : data)
                && cl::slotOfHandle (data) == (radio ? -1 : slot)
                && cl::slotParameter (slot) == hm::kNativeUiBase + nu::kChoiceListSetup + i;
        }
        check (setupListsBound, "Setup dropdowns retain their opener positions and radios have no opener");
        bool filterCurveListsBound = true;
        for (int i = 0; i < cl::kFilterCurveBlockSlots; ++i)
        {
            const int slot = filterCurveFirst + i;
            const int data = hm::kNativeUiBase + nu::kFilterValueBase + nu::FilterPoint + i;
            filterCurveListsBound = filterCurveListsBound && cl::slotHandle (slot) == data
                && cl::slotOfHandle (data) == slot
                && cl::slotParameter (slot) == hm::kNativeUiBase + nu::kChoiceListFilterCurve + i
                && hm::internalToHost (cl::slotParameter (slot)) >= 0;
        }
        check (filterCurveListsBound, "all six Filter curve fields have exported, unique choice openers");
        check (cl::slotHandle (111) == hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcUnisonCount
               && hm::internalToHost (cl::slotParameter (111)) >= 0,
               "oscillator unison count has an exported choice opener");
        for (const int retired : { 96, 114, 115, 116, 117, 119, 124 })
            check (cl::slotHandle (retired) == -1 && hm::internalToHost (cl::slotParameter (retired)) == -1,
                   "retired oscillator list slots are not exported");
        check (cl::slotParameter (0) == hm::kNativeUiBase + nu::kChoiceList && cl::slotParameter (cl::kFirstBlockSlots - 1) == hm::kNativeUiBase + nu::kChoiceList + cl::kFirstBlockSlots - 1
               && cl::slotParameter (cl::kFirstBlockSlots) == hm::kNativeUiBase + nu::kChoiceListTail
               && cl::slotParameter (cl::kFirstBlockSlots + cl::kTailBlockSlots - 1) == hm::kNativeUiBase + nu::kChoiceListTail + cl::kTailBlockSlots - 1
               && cl::slotParameter (cl::kFirstBlockSlots + cl::kTailBlockSlots) == hm::kNativeUiBase + nu::kChoiceListLate,
               "slotParameter walks the first block, the tail block after liststate and the late block");
        // the blocks follow each other as they were appended (the skin binds the handles by name through components/native/host_params)
        check (nu::kChoiceList == nu::kChoiceListOpen + 1 && nu::kListState == nu::kChoiceList + cl::kFirstBlockSlots && nu::kChoiceListTail == nu::kListState + nu::liststate::kHandles
               && nu::kListCurrent == nu::kChoiceListTail + cl::kTailBlockSlots && nu::kListMore == nu::kListCurrent + nu::modboard::kBaseRows
               && nu::kModBoardMore == nu::kListMore + nu::liststate::kMoreHandles && nu::kListLate == nu::kModBoardMore + nu::modboard::kExtraHandles
               && nu::modboard::kListRows == 10,
               "liststate follows the first slot block, the choice-list tail the liststate, kListCurrent the tail, and the rows 8, 9, 10 of a ten-row page the current flags");
        {
            // every logical modboard field has exactly one host offset, the old block keeps its layout, and rows 8 / 9 (and the two list flags of each) are the twelve appended indices
            bool bijection = true, flagsDistinct = true;
            int baseMoved = 0, controlOffsets = 0;
            for (int field = 0; field < nu::modboard::kHandles; ++field)
            {
                const int offset = nu::modBoardOffset (field);
                bijection = bijection && nu::isModBoardControlOffset (offset) && nu::modBoardField (offset) == field;
                if (nu::modboard::baseSlot (field) >= 0 && offset - nu::kModBoardControl != nu::modboard::baseSlot (field))
                    ++baseMoved;
            }
            for (int offset = 0; offset < nu::kCount; ++offset)
                if (nu::isModBoardControlOffset (offset))
                    ++controlOffsets;   // no other host offset is taken for a modboard field
            uint32_t seen = (1u << nu::liststate::kDeeperLevel) | (1u << nu::liststate::kHasPrev) | (1u << nu::liststate::kHasNext);   // the three page flags
            for (int row = 0; row < nu::modboard::kListRows; ++row)
            {
                const int bitA = nu::liststate::arrowBit (row), bitC = nu::liststate::currentBit (row);
                flagsDistinct = flagsDistinct && bitA >= 0 && bitC >= 0 && bitA < 32 && bitC < 32 && bitA != bitC;
                if (bitA >= 0 && bitA < 32 && bitC >= 0 && bitC < 32)
                {
                    flagsDistinct = flagsDistinct && (seen & (1u << bitA)) == 0;   // not the bit of another row's flag, nor of a page flag
                    seen |= 1u << bitA;
                    flagsDistinct = flagsDistinct && (seen & (1u << bitC)) == 0;
                    seen |= 1u << bitC;
                }
            }
            bijection = bijection && controlOffsets == nu::modboard::kHandles;
            check (bijection && baseMoved == 0 && flagsDistinct && __builtin_popcount (seen) == 3 + 2 * nu::modboard::kListRows,
                   "modBoardOffset / modBoardField are a bijection over the logical fields (no other offset is a modboard field), the base cells keep their offsets, the arrow and current flags of the ten rows and the three page flags are 23 distinct bits");
            check (nu::modBoardOffset (nu::modboard::ListRow + 6) == nu::kModBoardControl + 9 && nu::modBoardOffset (nu::modboard::ListRow + 7) == nu::kModBoardMore
                   && nu::modBoardOffset (nu::modboard::ListRow + 8) == nu::kModBoardMore + 1 && nu::modBoardOffset (nu::modboard::ListRowGate + 7) == nu::kModBoardMore + 2
                   && nu::modBoardOffset (nu::modboard::ListRowGate + 8) == nu::kModBoardMore + 3
                   && nu::modBoardOffset (nu::modboard::ListRow + 9) == nu::kModBoardMore + 4 && nu::modBoardOffset (nu::modboard::ListRowGate + 9) == nu::kModBoardMore + 5,
                   "rows 8 and 9: choice cells, then their gates; row 10: choice cell, gate; rows 1..7 stay");
            check (nu::liststate::currentBit (9) == nu::liststate::kLateBits && nu::liststate::arrowBit (9) == nu::liststate::kLateBits + 1
                   && nu::listFlagBit (nu::kListLate) == nu::liststate::currentBit (9) && nu::listFlagBit (nu::kListLate + 1) == nu::liststate::arrowBit (9)
                   && nu::isListLateOffset (nu::kListLate) && nu::isListLateOffset (nu::kListLate + 1) && ! nu::isListLateOffset (nu::kListLate + 2)
                   && nu::modboard::rowsPerPage (false) == 10 && nu::modboard::rowsPerPage (true) == 9 && nu::modboard::firstItemRow (true) == 1,
                   "row 10: current flag and arrow flag; ten item rows on a flat page, nine below the back arrow row");
        }
        check (! nu::isTextGateOffset (nu::kChoiceListOpen) && nu::isChoiceListOffset (nu::kChoiceList) && nu::isChoiceListOffset (nu::kListState - 1)
               && ! nu::isChoiceListOffset (nu::kChoiceListOpen) && ! nu::isChoiceListOffset (nu::kListState)
               && nu::isChoiceListOffset (nu::kChoiceListTail) && nu::isChoiceListOffset (nu::kListCurrent - 1) && ! nu::isChoiceListOffset (nu::kListCurrent)
               && nu::isListCurrentOffset (nu::kListCurrent) && nu::isListCurrentOffset (nu::kListMore - 1) && ! nu::isListCurrentOffset (nu::kListMore)
               && nu::isListMoreOffset (nu::kListMore) && nu::isListMoreOffset (nu::kModBoardMore - 1) && ! nu::isListMoreOffset (nu::kModBoardMore),
               "the predicates of both choice-list blocks and kListCurrent");
        check (nu::choiceListSlotOfOffset (nu::kChoiceList) == 0 && nu::choiceListSlotOfOffset (nu::kListState - 1) == 92
               && nu::choiceListSlotOfOffset (nu::kChoiceListTail) == 93 && nu::choiceListSlotOfOffset (nu::kListCurrent - 1) == 111,
               "choiceListSlotOfOffset maps both blocks to 0..111");
        check (nu::liststate::kHandles == 10, "the predicates of the list-state block");
        char rowBuf[32];
        nu::liststate::copyRowName (rowBuf, sizeof rowBuf, "Basic \xe2\x96\xb6");
        check (std::strcmp (rowBuf, "Basic") == 0, "copyRowName strips trailing folder/category arrow");
        nu::liststate::copyRowName (rowBuf, sizeof rowBuf, "Sine");
        check (std::strcmp (rowBuf, "Sine") == 0, "copyRowName keeps plain row names unchanged");
    }
    // ---- the port: one tap is one request, latest wins, per-slot debounce
    {
        cl::ChoiceList port;
        check (port.take() == -1, "nothing pending at first");
        port.post (5, 1000.0);
        port.post (5, 1080.0);   // the second press event of the same tap
        check (port.take() == 5, "the first press is taken");
        check (port.take() == -1, "the second press inside the window is dropped");
        port.post (5, 1300.0);
        check (port.take() == 5, "a new tap after the window is a new request");
        port.post (7, 2000.0);
        port.post (9, 2010.0);
        check (port.take() == 9, "another slot replaces the pending one (latest wins)");
        port.post (9, 2100.0);
        check (port.take() == -1, "the debounce is per slot: the second press of slot 9 is dropped");
        port.post (7, 2100.0);
        check (port.take() == -1, "slot 7 was taken at 2000 (then replaced): its own window still drops it");
        unsigned context = 0;
        port.post (12, 3000.0, 0, cl::kSlots, 1);
        port.post (12, 3010.0, 0, cl::kSlots, 0);
        check (port.take (-1, &context) == 12 && context == 1, "debounced duplicate preserves original opener context");
        port.post (12, 3500.0, 0, cl::kSlots, 1);
        port.post (13, 3510.0, 0, cl::kSlots, 0);
        check (port.take (-1, &context) == 13 && context == 0, "latest opener replaces its id and context together");
        port.post (7, 2300.0);
        check (port.take() == 7, "slot 7 after its own window is a new request");
        port.post (-1, 12968.0);
        port.post (cl::kSlots, 12968.0);
        check (port.take() == -1, "slots out of range are ignored");
        port.post (3, 3968.0);
        port.clear();
        check (port.take() == -1, "clear forgets what is pending");
        port.post (3, 4100.0);
        check (port.take() == -1, "clear keeps the debounce time: the late second press of a tap stays one tap");
    }
    // ---- items: the cap and the signature
    {
        auto items = std::make_unique<cl::Items>();
        fill (*items, cl::kMaxItems);
        check (items->count == cl::kMaxItems && ! items->add ("x", 0.0f) && items->count == cl::kMaxItems, "a full list drops a further row");
        const uint32_t a = items->signature();
        fill (*items, 10);
        const uint32_t b = items->signature();
        fill (*items, 10);
        check (items->signature() == b && a != b, "the same rows give the same signature, others another");
        items->values[3] = 0.5f;
        check (items->signature() != b, "a value change changes the signature");
        char longName[200];
        std::memset (longName, 'a', sizeof longName - 1);
        longName[sizeof longName - 1] = '\0';
        items->add (longName, 1.0f);
        check (std::strlen (items->names[items->count - 1]) == static_cast<size_t> (cl::kNameLen - 1), "a long name is cut to the row length");
    }
    // ---- the session: open on the page of the current row, paging, row -> value + close, BACK
    {
        auto session = std::make_unique<cl::ChoiceList>();
        fill (session->items(), 0);
        check (! session->open (4, 0) && ! session->isOpen(), "an empty list does not open");
        fill (session->items(), 5);    // single page: no prev, no next
        check (session->open (1, 0) && ! session->deeperLevel() && ! session->hasPrevious() && ! session->hasNext(), "single-page choice list: not deeper, no prev, no next");
        for (int r = 0; r < cl::kRows; ++r)
            check (! session->rowOpensLevel (r), "choice list rows are always final");
        fill (session->items(), 22);   // a flat list has no header row: pages of 10: 0..9, 10..19, 20..21
        check (session->open (4, 0) && ! session->hasPrevious() && session->hasNext(), "first page of 3: no prev, has next");
        check (session->open (4, 12) && session->isOpen() && session->slot() == 4, "opens for its slot");
        check (session->first() == 10 && session->rowsOnPage() == 10 && std::strcmp (session->rowName (2), "Item 12") == 0, "opens on the page that holds the current row");
        check (session->hasPrevious() && session->hasNext() && ! session->deeperLevel(), "middle page of 3: has prev, has next, not deeper");
        check (session->next() && session->first() == 20 && session->rowsOnPage() == 2, "NEXT: the last page holds the rest");
        check (session->hasPrevious() && ! session->hasNext(), "last page of 3: has prev, no next");
        check (! session->next() && session->first() == 20, "no page after the last one");
        check (std::strcmp (session->rowName (4), "") == 0, "a row past the end shows nothing");
        float value = -1.0f;
        check (! session->choose (4, value) && session->isOpen() && value == -1.0f, "a tap on an empty row does nothing");
        check (session->previous() && session->previous() && session->first() == 0 && ! session->previous(), "PREVIOUS down to the first page, not past it");
        check (! session->hasPrevious() && session->hasNext(), "back to first page: no prev, has next");
        check (session->choose (9, value) && value == 9.0f / 21.0f && session->isOpen() && session->slot() == 4 && session->rowIsCurrent (9) && ! session->rowIsCurrent (4),
               "one tap on the tenth row gives its value, marks current and keeps session open");
        check (session->choose (4, value) && value == 4.0f / 21.0f && session->isOpen() && session->rowIsCurrent (4) && ! session->rowIsCurrent (9),
               "a second tap in the same open popup updates value and current mark");
        check (! session->hasPrevious() && session->hasNext(), "still open on page 1: no prev, has next");
        session->close();
        check (! session->choose (0, value), "a closed list takes no row");
        check (session->open (2, 99) && session->first() == 0, "a current row out of range opens the first page");
        check (session->open (2, -1) && session->first() == 0, "no current row opens the first page");
        check (session->open (2, 21) && session->first() == 20, "the current last row opens the last page");
        session->close();   // BACK
        check (! session->isOpen() && session->rowsOnPage() == 0, "BACK closes");
        check (! session->open (cl::kSlots, 0), "a slot out of range does not open");
    }
    // ---- two-level WARP group table, spectral availability, selection, reopening and back-to-page
    {
        check (wg::isValidGroupTable() && wg::kGroupCount == 10, "warp group table partitions 1..98 into 10 groups exactly once");
        int counts[wg::kNumWarpTypes] {};
        for (int g = 0; g < wg::kGroupCount; ++g)
            for (int e = 0; e < wg::kGroups[g].count; ++e)
                ++counts[wg::kGroups[g].entries[e]];
        bool exactOnce = counts[0] == 0;
        for (int i = 1; i < wg::kNumWarpTypes; ++i)
            exactOnce = exactOnce && counts[i] == 1;
        check (exactOnce, "runtime verification: union of warp groups is 1..98 with no duplicates (0 is None)");

        auto warpName = [] (int idx) -> const char*
        {
            static char buf[wg::kNumWarpTypes][24];
            if (idx == 0)
                return "None";
            std::snprintf (buf[idx], sizeof buf[idx], "Warp %d", idx);
            return buf[idx];
        };
        auto warpValue = [] (int idx) -> float
        {
            return static_cast<float> (idx) / static_cast<float> (wg::kNumWarpTypes - 1);
        };

        auto session = std::make_unique<cl::ChoiceList>();
        const int warpSlot = cl::slotOfHandle (hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcWarp1Type);

        // Spectral oscillator (spectralAvailable == true): None + all 10 groups
        check (wg::populateWarpItems (session->items(), warpName, warpValue, [] (int) { return true; }), "populateWarpItems succeeds with spectral");
        check (session->open (warpSlot, 0) && session->isOpen(), "WARP opens at None");
        check (std::strcmp (session->title(), "WARP") == 0 && ! session->deeperLevel(), "Level 1 title is WARP");
        check (session->first() == 0 && session->rowsOnPage() == 10 && session->perPage() == 10 && ! session->hasPrevious() && session->hasNext(), "Level 1 page 1 of 2 holds ten rows (no header row on Level 1)");
        check (std::strcmp (session->rowName (0), "None") == 0 && ! session->rowOpensLevel (0), "row 0 is final None");
        check (std::strcmp (session->rowName (1), "Sync + Shape") == 0 && session->rowOpensLevel (1), "row 1 is Sync + Shape with arrow");
        check (std::strcmp (session->rowName (6), "FM") == 0 && session->rowOpensLevel (6), "row 6 is FM with arrow");
        check (std::strcmp (session->rowName (7), "PD") == 0 && std::strcmp (session->rowName (8), "AM + RM") == 0 && session->rowOpensLevel (8), "row 9 is AM + RM with arrow");
        check (std::strcmp (session->rowName (9), "Spectral") == 0 && session->rowOpensLevel (9), "Spectral is the tenth row of page 1");
        check (session->next() && session->first() == 10 && session->rowsOnPage() == 1 && session->hasPrevious() && ! session->hasNext(), "Level 1 page 2 holds Mask + Vocode");
        check (std::strcmp (session->rowName (0), "Mask + Vocode") == 0 && session->rowOpensLevel (0), "Mask + Vocode on page 2");

        // Enter Mask + Vocode (page 2 row 2) -> Level 2 -> header back arrow returns to Level 1 page 2
        float val = -1.0f;
        check (! session->choose (0, val) && session->isOpen() && session->deeperLevel() && session->perPage() == 9, "tapping group enters Level 2 (nine rows a page) without closing");
        check (std::strcmp (session->title(), "Mask + Vocode") == 0 && session->rowsOnPage() == 6 && ! session->rowOpensLevel (0), "Mask + Vocode has 6 final rows");
        check (std::strcmp (session->rowName (0), "Warp 93") == 0 && std::strcmp (session->rowName (5), "Warp 98") == 0, "Mask + Vocode entries 93..98");
        check (session->up() && ! session->deeperLevel() && std::strcmp (session->title(), "WARP") == 0 && session->first() == 10,
               "header back arrow returns to Level 1 on page 2 holding Mask + Vocode");

        // Choose None on page 1 -> yields index 0 and keeps list open with row 0 marked current
        check (session->previous() && session->first() == 0, "back to Level 1 page 1");
        check (session->choose (0, val) && val == 0.0f && session->isOpen() && session->rowIsCurrent (0), "choosing None yields 0, keeps open and marks row 0 current");

        // the header of a deeper level and row 1 of a flat page sit in the same place, so a level change publishes in an order in which they never show together:
        // entering the deeper level hides the rows first (cells, then the state flag), leaving it hides the header first (state flag, then the cells)
        {
            std::string order;
            auto setText = [] (const nu::nativetext::ListPage*) {};
            auto setState = [&] (const nu::liststate::State&) { order += 'S'; };
            auto setCells = [&] (int, const nu::FxCell*) { order += 'C'; };
            check (session->open (warpSlot, 0), "reopen for the publish order");
            session->publishSession (setText, setState, setCells);   // top level: state, then cells
            check (order == "SC", "a flat level publishes the state flag, then the cells");
            order.clear();
            float v = 0.0f;
            session->choose (1, v);   // enter Sync + Shape
            session->publishSession (setText, setState, setCells);
            check (order == "CS", "entering a deeper level publishes the cells (rows hidden) before the state flag that shows the header");
            order.clear();
            session->publishSession (setText, setState, setCells);
            check (order == "SC", "staying on the deeper level keeps the usual order");
            order.clear();
            session->up();
            session->publishSession (setText, setState, setCells);
            check (order == "SC", "leaving the deeper level publishes the state flag (header hidden) before the cells that show row 1");
        }

        // Choose an entry from Sync + Shape (row 1: entries 1, 11, 2, 3, 5, 6, 18, 19)
        check (session->open (warpSlot, 0), "reopen at None");
        check (! session->choose (1, val) && std::strcmp (session->title(), "Sync + Shape") == 0 && session->rowsOnPage() == 8 && ! session->hasNext(),
               "Sync + Shape opens as one page of 8 rows");
        check (std::strcmp (session->rowName (7), "Warp 19") == 0, "Sync + Shape row 8 holds 19 Mirror");
        check (session->choose (7, val) && std::fabs (val - 19.0f / 98.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (7),
               "choosing entry yields its table index, keeps open and marks row 8 current");

        // Reopening lands on the group and page of the current value
        check (session->open (warpSlot, 63) && session->deeperLevel() && std::strcmp (session->title(), "FM") == 0
               && session->first() == 18 && std::strcmp (session->rowName (1), "Warp 63") == 0,
               "reopen at 63 (FM Linear from Filter 2) lands in FM on page 3");
        check (session->open (warpSlot, 85) && session->deeperLevel() && std::strcmp (session->title(), "Spectral") == 0
               && session->first() == 9 && std::strcmp (session->rowName (0), "Warp 85") == 0,
               "reopen at 85 lands in Spectral on page 2");

        const uint32_t specSig = session->signature();

        // Spectral-less oscillator (no Spectral / Mask + Vocode group)
        check (wg::populateWarpItems (session->items(), warpName, warpValue, [] (int idx) { return idx < wg::kFirstSpectralWarp; }),
               "populateWarpItems succeeds without spectral");
        check (session->open (warpSlot, 0) && session->signature() != specSig, "spectral-less signature differs");
        check (session->items().rootCount == 9 && session->items().groupCount == 8, "spectral-less Level 1 has None + 8 non-spectral groups");
        check (session->rowsOnPage() == 9 && ! session->hasNext()
               && std::strcmp (session->rowName (7), "PD") == 0 && std::strcmp (session->rowName (8), "AM + RM") == 0,
               "spectral-less Level 1 is one page that ends at AM + RM (no Spectral / Mask + Vocode)");
        check (session->open (warpSlot, 85) && ! session->deeperLevel() && session->first() == 0,
               "reopen at unavailable spectral warp on spectral-less oscillator falls back to Level 1 page 1");
    }
    // ---- saved Pitch Step is displayed as Semitones without changing the engine value
    {
        namespace n = nu::oscdetail;
        auto plugin = std::make_unique<PluginInstance>();
        const int pitch = synthyboy::findParamIndex (synthyboy::hashKey ("osc1.pitch_mode"));
        plugin->paramMirror[pitch].store (3.0f);
        const nu::FxCell radio { pitch, 0, n::RadioPitchMode };
        check (plugin->oscDetailValue (n::kValue, radio) == 0.0f && plugin->paramMirror[pitch].load() == 3.0f,
               "the retired Step choice displays as Semitones without rewriting the preset");
        plugin->paramMirror[pitch].store (2.0f);
        check (plugin->oscDetailValue (n::kValue, radio) == 1.0f, "the Ratio button is the last of the three exposed pitch modes");
    }
    // ---- migrated flat choice lists (Osc TYPE/WAVEFORM/KIND/SOUND, LFO, Filter CHAIN, FX RACK/ADD)
    {
        auto session = std::make_unique<cl::ChoiceList>();
        float val = -1.0f;

        // Noise SOUND remains a nine-option dropdown.
        session->items().clear();
        session->items().setTitle ("SOUND");
        static constexpr const char* kNoiseSounds[9] = {
            "White Noise", "Pink Noise", "Brown Noise", "Geiger", "Tape Hiss", "Vinyl Clicks", "Digital Hash", "Velvet Noise", "Atmosphere"
        };
        for (int i = 0; i < 9; ++i)
            session->items().add (kNoiseSounds[i], static_cast<float> (i) / 8.0f);
        check (session->open (cl::slotOfHandle (hm::kNativeUiBase + nu::kOscSettings + 8), 8) && session->first() == 0 && std::strcmp (session->rowName (8), "Atmosphere") == 0,
               "Noise SOUND: all nine sounds on one page, Atmosphere is row 9");
        check (session->choose (8, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (8),
               "choosing Noise SOUND Atmosphere yields 1.0 and marks row 9 current");

        // LFO WAVEFORM (2788): 13th entry reads "Drawn" (matching effGetParamDisplay)
        session->items().clear();
        session->items().setTitle ("WAVEFORM");
        for (int i = 0; i <= nu::lfo::kShapeLast; ++i)
            session->items().add (i == nu::lfo::kShapeLast ? "Drawn" : "Wave", static_cast<float> (i) / nu::lfo::kShapeLast);
        check (session->open (cl::slotOfHandle (hm::kNativeUiBase + nu::kLfoBase), 12) && session->first() == 10 && std::strcmp (session->rowName (2), "Drawn") == 0,
               "LFO WAVEFORM opens on page 2 with Drawn");
        check (session->choose (2, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (2),
               "choosing LFO Drawn yields 1.0 and marks row 3 current");

        // Filter CHAIN: matches kFilterChainNames
        session->items().clear();
        session->items().setTitle ("FILTER CHAIN");
        for (int i = 0; i < nu::kFilterChainRoutes; ++i)
            session->items().add (nu::kFilterChainNames[i], static_cast<float> (i) / nu::kFilterChainLastChoice);
        check (session->open (cl::slotOfHandle (hm::kNativeUiBase + nu::kFilterChainMenu), 1) && std::strcmp (session->rowName (1), "F1 to F2") == 0,
               "Filter CHAIN opens with F1 to F2");
        check (session->choose (1, val) && std::fabs (val - 0.5f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (1),
               "choosing Filter CHAIN F1 to F2 yields 0.5 and marks row 1 current");

        // FX Rack (3029..3153) and FX Add (3241)
        session->items().clear();
        session->items().setTitle ("RACK");
        static constexpr const char* kRacks[10] = { "MAIN", "BUS 1", "BUS 2", "L/H LOW", "L/H HIGH", "L/M/H LOW", "L/M/H MID", "L/M/H HIGH", "M/S MID", "M/S SIDE" };
        for (int r = 0; r < 10; ++r)
            session->items().add (kRacks[r], static_cast<float> (r) / 9.0f);
        check (session->open (cl::slotOfHandle (hm::kNativeUiBase + nu::kFxHeader + 3), 9) && session->first() == 0 && session->rowsOnPage() == 10 && std::strcmp (session->rowName (9), "M/S SIDE") == 0,
               "FX Rack: all ten racks on one page, M/S SIDE is the tenth row");
        check (session->choose (9, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (9),
               "choosing FX Rack M/S SIDE yields 1.0 and marks row 10 current");

        session->items().clear();
        session->items().setTitle ("ADD EFFECT");
        // Offered bitmask with Chorus (1) and Splitter M/S (16) enabled
        const uint32_t offered = (1u << 0) | (1u << 15);
        for (int k = 1; k <= 16; ++k)
            if ((offered & (1u << (k - 1))) != 0)
                session->items().add (k == 1 ? "Chorus" : "Splitter M/S", static_cast<float> (k) / 16.0f);
        session->items().hasCurrent = false;   // a command list
        check (session->open (cl::slotOfHandle (hm::kNativeUiBase + nu::kFxChain + 34), 0) && session->rowsOnPage() == 2 && std::strcmp (session->rowName (1), "Splitter M/S") == 0,
               "FX Add lists only offered effects");
        check (! session->rowIsCurrent (0) && ! session->rowIsCurrent (1), "a command list opens with no row current, even when the owner passes a current index");
        check (session->choose (1, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && ! session->rowIsCurrent (0) && ! session->rowIsCurrent (1),
               "choosing FX Add Splitter M/S yields 16/16 and marks no row current (a command list has no current value)");
    }

    checkVoiceSelectorsAfterPlay();
    checkDrawerLifecycle();
    // ---- host popup lifecycle: ended by page markers returning or guard timeout; gate named for the host popup's title bar; a leaf row keeps the session until the popup closes
    {
        namespace lc = synthyboy_mpc::listcontainer;
        static std::vector<std::pair<int, float>> automated;
        automated.clear();
        auto hostMaster = [] (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float opt) -> VstIntPtr
        {
            if (opcode == audioMasterAutomate)
                automated.emplace_back (hm::hostToInternal (index), opt);
            return 0;
        };
        const int openId = hm::kNativeUiBase + nu::kChoiceListOpen;
        auto lastReported = [&] (int internal) { float v = -1.0f; for (const auto& e : automated) if (e.first == internal) v = e.second; return v; };
        auto plugin = std::make_unique<PluginInstance>();
        AEffect effect {};
        effect.object = plugin.get();
        plugin->audioMaster = hostMaster;
        plugin->hostKnows.store (true, std::memory_order_release);
        auto modRow = [] (int row) { return PluginInstance::nativeUiBase() + nu::modBoardOffset (nu::modboard::ListRow + row); };
        const int scaleSlot = cl::slotOfHandle (hostOfEngine ("master.scale.type"));
        double now = 8.0e6;
        auto tick = [&] { plugin->choiceListPoll (&effect, now += 400.0); plugin->nativeUiPoll (&effect); plugin->uiPoll (&effect); };

        char name[64] {};
        dispatch (&effect, effGetParamName, openId, 0, name, 0);
        check (std::strcmp (name, "Select") == 0, "popup: the name of Choice List Open is the fixed one the host draws in its popup");
        plugin->overlayView.nativeScreenShown (2);
        plugin->choiceSession->post (scaleSlot, 1.0e9);
        tick();
        check (plugin->choiceSession->isOpen() && lastReported (openId) == 1.0f, "popup: the list opens and Choice List Open = 1 is reported");
        plugin->overlayView.nativeScreenShown (-1);   // the host popup blurred the page markers
        tick();
        check (plugin->choiceSession->isOpen(), "popup: obscured markers keep the session open while the user browses");
        setInternalParameter (&effect, modRow (2), 1.0f);   // a leaf row: applies, the host popup is closed by the overlay's tap, the session stays until the markers return
        setInternalParameter (&effect, modRow (2), 0.0f);
        tick();
        check (plugin->choiceSession->isOpen(), "popup: a leaf row does not end the session (the host popup is still open)");
        plugin->overlayView.nativeScreenShown (2);    // the popup closed: the markers returned
        tick();
        check (! plugin->choiceSession->isOpen() && lastReported (openId) == 0.0f, "popup: the markers returning end the session and report Choice List Open = 0");
        plugin->choiceSession->post (scaleSlot, 2.0e9);
        plugin->choiceListPoll (&effect, now += 400.0);
        const double opened = now;
        plugin->choiceListPoll (&effect, opened + lc::kPopupOpenGuardMs - 10.0);
        check (plugin->choiceSession->isOpen(), "popup: the session stays open just before the guard time");
        plugin->choiceListPoll (&effect, opened + lc::kPopupOpenGuardMs + 10.0);
        check (! plugin->choiceSession->isOpen(), "popup: the guard time closes a session whose popup never obscured the markers");
    }
    // ---- PluginInstance reproduction: two-level WARP list through setInternalParameter + choiceListPoll
    {
        static std::vector<std::pair<int, float>> automated;
        automated.clear();
        auto hostMaster = [] (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float opt) -> VstIntPtr
        {
            if (opcode == audioMasterAutomate)
                automated.emplace_back (hm::hostToInternal (index), opt);
            return 0;
        };
        auto hasAutomated = [] (int index)
        {
            for (const auto& entry : automated)
                if (entry.first == index)
                    return true;
            return false;
        };

        // the host hears of a parameter exactly when it is on the host list (hostmap::internalToHost); the entries of `automated` are internal ids
        auto hostHeard = [&] (int index) { return hasAutomated (index) == (hm::internalToHost (index) >= 0); };
        auto plugin = std::make_unique<PluginInstance>();
        AEffect effect {};
        effect.object = plugin.get();
        plugin->audioMaster = hostMaster;
        plugin->hostKnows.store (true, std::memory_order_release);

        const auto paramIndex = [] (const char* key)
        {
            return static_cast<int> (synthyboy::findParamByKey (key) - synthyboy::paramTable());
        };
        const int osc1On = paramIndex ("osc1.on");
        const int osc1Warp1 = paramIndex ("osc1.warp.type");
        const int osc1Warp2 = paramIndex ("osc1.warp2.type");

        check (PluginInstance::nativeUiBase() == hm::kNativeUiBase, "nativeUiBase is the base of the host parameter map");

        nu::osc::ViewState oscView {};
        oscView.source = 2;   // Osc A
        oscView.powered = true;
        oscView.preset = 1;
        plugin->nativeOsc.publish (oscView, false);

        std::array<nu::FxCell, nu::osc::kSettingsAll> settingsFields {};
        settingsFields[nu::osc::kSettings + nu::osc::AbcWarp1Type] = { osc1Warp1, osc1Warp1, nu::osc::SettingsMenu };
        settingsFields[nu::osc::kSettings + nu::osc::AbcWarp2Type] = { osc1Warp2, osc1Warp2, nu::osc::SettingsMenu };
        plugin->nativeOscSettings.publish (oscView.source, nu::osc::SettingsWavetable, settingsFields.data(), false);

        // Simulate Play List Backdrop hiding the page markers (OscPageUi::leftTab -> suspendNativeOsc) or the overlay off.
        plugin->nativeOsc.suspend();
        plugin->nativeOscSettings.suspend();
        plugin->nativeOscDetail.suspend();

        auto modRow = [] (int row) { return PluginInstance::nativeUiBase() + nu::modBoardOffset (nu::modboard::ListRow + row); };
        // the cell rows of the popup: Level 1 and flat lists start at row 0, a deeper level keeps the back arrow row as row 0 and its items sit in rows 1 ..
        auto currentFlag = [&] (int cellRow) { return plugin->nativeUiValue (cellRow < nu::modboard::kBaseRows ? nu::kListCurrent + cellRow : cellRow < nu::modboard::kNineRows ? nu::kListMore + (cellRow - nu::modboard::kBaseRows) : nu::kListLate); };
        const int warp1Slot = cl::slotOfHandle (hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcWarp1Type);
        const int warp2Handle = hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcWarp2Type;
        const int warp2Slot = cl::slotOfHandle (warp2Handle);

        double fakeNow = 5.0e6;   // a clock the test moves by 400 ms a tick: a gesture inside the opening guard (kDebounceMs) of the opening is the opening tap's second press and is ignored
        auto runDisplayTick = [&]
        {
            plugin->choiceListPoll (&effect, fakeNow += 400.0);
            plugin->nativeUiPoll (&effect);
            plugin->uiPoll (&effect);
        };

        auto fastTap = [&] (int handle)
        {
            setInternalParameter (&effect, handle, 1.0f);
            setInternalParameter (&effect, handle, 0.0f);
            runDisplayTick();
        };

        // Open WARP 1 (current None), enter "Sync + Shape", choose every entry (entries 1, 11, 2, 3, 5, 6, 18, 19: all eight rows fit one nine-row page below the back arrow row; the eighth sits in the appended cells of row 9).
        constexpr int kSyncShape[] { 1, 11, 2, 3, 5, 6, 18, 19 };
        for (int k = 0; k < 8; ++k)
        {
            const int expectedIdx = kSyncShape[k];
            setInternalParameter (&effect, osc1On, 1.0f);
            setInternalParameter (&effect, osc1Warp1, 0.0f);
            runDisplayTick();
            automated.clear();

            if (k == 0)
                setInternalParameter (&effect, cl::slotParameter (warp1Slot), 1.0f);
            else
                plugin->choiceSession->post (warp1Slot, 1.0e9 + static_cast<double> (k) * 300.0);
            runDisplayTick();
            check (plugin->overlayView.nativeChoiceListOpen() && plugin->choiceSession->isOpen() && ! plugin->choiceSession->deeperLevel(),
                   "WARP 1 opens at Level 1 even while nativeOscSettings is suspended");

            // Row 1 ("Sync + Shape") with FromGesture fast tap (1.0f press + 0.0f release before choiceListPoll).
            fastTap (modRow (1));
            check (plugin->choiceSession->deeperLevel() && std::strcmp (plugin->choiceSession->title(), "Sync + Shape") == 0,
                   "fast tap enters Sync + Shape");

            check (plugin->choiceSession->first() == 0 && ! plugin->choiceSession->hasNext (), "Sync + Shape is one page of nine rows");

            fastTap (modRow (k + 1));   // the items of a deeper level start below the back arrow row

            char engineDisp[128] {};
            dispatch (&effect, effGetParamDisplay, osc1Warp1, 0, engineDisp, 0);
            check (plugin->choiceSession->isOpen() && plugin->overlayView.nativeChoiceListOpen(),
                   "in popup mode a final Sync + Shape row keeps the session open until the popup closes");
            plugin->choiceListClose();
            check (std::fabs (plugin->paramMirror[osc1Warp1].load() - static_cast<float> (expectedIdx)) < 1.0e-4f,
                   "choosing Sync + Shape row applies warp table index to osc1.warp.type");
            check (std::fabs (getInternalParameter (&effect, hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcWarp1Type) - static_cast<float> (expectedIdx) / 98.0f) < 1.0e-6f
                   && std::strcmp (engineDisp, "None") != 0,
                   "native osc1 warp1 handle value matches applied osc1.warp.type");
            check (hostHeard (osc1Warp1) && hostHeard (hm::kNativeUiBase + nu::kOscAbcSettings + nu::osc::AbcWarp1Type),
                   "host receives automation updates for both osc1.warp.type and its native handle");
        }
        plugin->choiceListClose();

        auto runDisplayTickAt = [&] (double nowMs)
        {
            plugin->choiceListPoll (&effect, nowMs);
            plugin->nativeUiPoll (&effect);
            plugin->uiPoll (&effect);
        };
        auto fastTapAt = [&] (int handle, double nowMs)
        {
            setInternalParameter (&effect, handle, 1.0f);
            setInternalParameter (&effect, handle, 0.0f);
            runDisplayTickAt (nowMs);
        };
        setInternalParameter (&effect, osc1Warp1, 0.0f);
        runDisplayTick();
        plugin->overlayView.nativeScreenShown (2);
        plugin->choiceSession->post (warp1Slot, 1.5e9);
        runDisplayTickAt (1000.0);
        check (plugin->choiceSession->isOpen() && currentFlag (0) == 1.0f,
               "WARP 1 opens with None (row 0) marked current");
        {
            char name[64] {};
            dispatch (&effect, effGetParamName, hm::kNativeUiBase + nu::kChoiceListOpen, 0, name, 0);
            check (std::strcmp (name, "Select") == 0, "the name of the popup gate is fixed");
        }
        // a group row enters its level and keeps the list open (a group is never final); the first leaf applies and asks the overlay to close the popup
        fastTapAt (modRow (1), 1400.0);   // enter Sync + Shape
        check (plugin->choiceSession->isOpen() && plugin->choiceSession->deeperLevel(), "a group row enters its level, the list stays open");
        check (currentFlag (0) == 0.0f, "the back arrow row of a deeper level is never marked current");
        fastTapAt (modRow (1), 1800.0);   // Sync (1): the first item, below the back arrow row
        check (std::fabs (plugin->paramMirror[osc1Warp1].load() - 1.0f) < 1.0e-4f,
               "the first final tap writes warp 1");
        plugin->choiceListClose();

        // the second press event of the opening tap lands on the list that just appeared: it is not a gesture of the list
        plugin->overlayView.nativeScreenShown (2);
        setInternalParameter (&effect, osc1Warp1, 0.0f);   // None: the list opens on the top level
        plugin->choiceSession->post (warp1Slot, 2.2e9);
        runDisplayTickAt (9000.0);
        fastTapAt (modRow (1), 9100.0);   // row 1 is the group Sync + Shape: it would enter it
        check (plugin->choiceSession->isOpen() && ! plugin->choiceSession->deeperLevel(), "a gesture inside the opening guard (kDebounceMs) is dropped");
        fastTapAt (modRow (1), 9400.0);
        check (plugin->choiceSession->deeperLevel(), "the same gesture after the guard enters the group");

        // in popup mode: the popup hides the page markers (-1), then returning markers (2) end the session
        plugin->overlayView.nativeScreenShown (-1);
        plugin->choiceListPoll (&effect, 9800.0);
        check (plugin->choiceSession->isOpen(), "hiding page markers under the open popup keeps the session open");
        plugin->overlayView.nativeScreenShown (2);
        plugin->choiceListPoll (&effect, 10200.0);
        check (! plugin->choiceSession->isOpen() && ! plugin->overlayView.nativeChoiceListOpen(), "returning page markers close the popup session");

        check (plugin->programNameRefreshDue.exchange (false), "after a list opened or closed the host is asked once to read the program name again (it drops its own modified star)");

        // Return to the headless list path.
        plugin->nativeOverlayReporting.store (false, std::memory_order_release);

        // Verify osc1.warp2.type through the main oscillator WARP 2 opener while suspended.
        setInternalParameter (&effect, osc1Warp2, 0.0f);
        runDisplayTick();
        automated.clear();

        fastTap (cl::slotParameter (warp2Slot));
        runDisplayTick();
        fastTap (modRow (1));   // Sync + Shape
        fastTap (modRow (1));   // item 1: Sync (index 1), below the back arrow row
        check (std::fabs (plugin->paramMirror[osc1Warp2].load() - 1.0f) < 1.0e-4f
               && hostHeard (osc1Warp2) && hostHeard (warp2Handle),
               "the main WARP 2 opener applies Sync while nativeOscSettings is suspended");

        // a command list marks nothing: the ADD EFFECT list publishes no current flag (every row stays in the regular weight), a value list does
        plugin->choiceListClose();
        nu::fxchain::State chain {};
        chain.mode = nu::fxchain::CanAdd;
        chain.offered = (1u << 0) | (1u << 1) | (1u << 2);
        plugin->nativeFxChain.publish (chain, plugin->stateGeneration.load (std::memory_order_acquire), true);
        auto items = std::make_unique<cl::Items>();
        int current = 7;
        check (plugin->choiceItems (PluginInstance::nativeUiBase() + nu::kFxChain + nu::fxchain::Menu, *items, current) && items->count > 0 && current == -1
                   && std::strcmp (items->title, "ADD EFFECT") == 0,
               "the ADD EFFECT list is a command list: it has no current row");
        auto addSession = std::make_unique<cl::ChoiceList>();
        addSession->items() = *items;
        check (addSession->open (cl::slotOfHandle (hm::kNativeUiBase + nu::kFxChain + 34), current) && ! addSession->rowIsCurrent (0) && addSession->current() == -1,
               "the ADD EFFECT session marks no row current, so no current flag is published");
        // through the plugin: open ADD EFFECT (slot of the kFxChain Menu handle), publish, tap a row: no current flag of any of the ten rows is ever 1
        plugin->choiceSession->post (cl::slotOfHandle (hm::kNativeUiBase + nu::kFxChain + 34), 3.0e9);
        runDisplayTick();
        bool noFlag = plugin->choiceSession->isOpen() && std::strcmp (plugin->choiceSession->title(), "ADD EFFECT") == 0;
        for (int r = 0; r < nu::modboard::kListRows; ++r)
            noFlag = noFlag && currentFlag (r) == 0.0f;
        check (noFlag, "ADD EFFECT opened through the plugin publishes no current flag");
        fastTap (modRow (1));
        noFlag = true;
        for (int r = 0; r < nu::modboard::kListRows; ++r)
            noFlag = noFlag && currentFlag (r) == 0.0f;
        check (noFlag, "a tap on an ADD EFFECT row marks no row current");
        plugin->choiceListClose();
        // cell row 10 (kModBoardMore, kListLate) of a flat page: the SCALE TYPE list (master.scale.type) has twenty rows, so its tenth is published, gated on, marked current after a tap, and a next page follows
        plugin->choiceSession->post (cl::slotOfHandle (hostOfEngine ("master.scale.type")), 4.0e9);
        runDisplayTick();
        check (plugin->choiceSession->isOpen() && ! plugin->choiceSession->deeperLevel() && plugin->choiceSession->rowsOnPage() == nu::modboard::kListRows && plugin->choiceSession->hasNext(),
               "SCALE TYPE fills the ten rows of a flat page and has a next page");
        check (plugin->nativeUiValue (nu::modBoardOffset (nu::modboard::ListRowGate + 9)) == 1.0f, "the gate of cell row 10 (kModBoardMore gate) is on");
        check (currentFlag (9) == 0.0f && plugin->nativeUiValue (nu::kListLate + 1) == 0.0f, "cell row 10 is not current and has no arrow before the tap");
        fastTap (modRow (9));
        check (plugin->choiceSession->isOpen(), "a tap on cell row 10 (kModBoardMore choice cell) is taken in popup mode");
        plugin->choiceListClose();
        // The display source belongs to the revision even if the native dial cannot be edited.
        {
            constexpr int slot = nu::FilterCutoff, handle = hm::kNativeUiBase + nu::kFilterValueBase + slot;
            const int a = paramIndex ("filter1.cutoff"), b = paramIndex ("filter2.cutoff");
            const auto preset = plugin->stateGeneration.load();
            nu::FxCell cells[nu::FilterSlots] {};
            int readout[nu::FilterSlots] {};
            plugin->paramMirror[a].store (440.0f);
            plugin->paramMirror[b].store (440.0f);
            const auto publish = [&] (int target) {
                readout[slot] = target + 1;
                plugin->overlayView.setNativeFilterControls (1, cells, nullptr, nullptr, readout);
                automated.clear();
                plugin->nativeFilterPoll (&effect);
            };
            publish (a);
            const auto first = plugin->nativeFilter.at (slot);
            publish (b);
            const auto second = plugin->nativeFilter.at (slot);
            check (first.link != second.link && second.cell().source == b && second.cell().target < 0 && hasAutomated (handle),
                   "a different disabled Filter refreshes the source even with identical normalized values");
            publish (b);
            check (! hasAutomated (handle), "an unchanged Filter readout does not keep reporting");
            setInternalParameter (&effect, handle, 0.9f);
            float value = 0.0f;
            cells[slot] = { b, b, nu::kFxDial };
            publish (b);
            check (! plugin->overlayView.takeNativeFilterSlot (slot, cells[slot], value), "an inactive Filter cannot arm a later edit");
            const auto live = plugin->nativeFilter.at (slot);
            plugin->nativeFilter.postForPreset (live, 0.9f, preset + 1);
            check (! plugin->overlayView.takeNativeFilterSlot (slot, cells[slot], value), "a stale Filter producer cannot post");
            setInternalParameter (&effect, handle, 0.9f);
            check (plugin->overlayView.takeNativeFilterSlot (slot, cells[slot], value) && std::fabs (value - 0.9f) < 1.0e-6f,
                   "a reported live Filter accepts the same target");
            const float currentCutoff = plugin->nativeFilterValue (slot);
            setInternalParameter (&effect, handle, 0.9f);
            setInternalParameter (&effect, handle, currentCutoff);
            check (plugin->overlayView.takeNativeFilterSlot (slot, cells[slot], value) && value == currentCutoff,
                   "the last Filter edit wins when returning to the displayed value before consumption");
            plugin->nativeFilter.postForPreset (live, 0.3f, preset);
            plugin->nativeFilter.publishPreset (preset + 1, 1, cells);
            check (! plugin->nativeFilter.takeForPreset (slot, cells[slot], value, preset + 1),
                   "a preset change discards even same-target edits");
            plugin->overlayView.setNativeFilterControls (0, nullptr, nullptr, nullptr);
        }
        // the Voice STEP list (opener slot of kVoiceSequence + kStep): the popup hides the page markers, so the Voice tab is left (VoiceUi::leftTab publishes the inactive state, the links are
        // zero) before the list is filled and while a row is tapped. The list still shows its eight steps (the retained selection, Bank::displayCell) and the row is kept for the page.
        {
            namespace nv = nu::voice;
            const nv::ViewState onPage { true, 0, 2, paramIndex ("voicectl.s3.pan"), plugin->stateGeneration.load() };
            plugin->nativeVoice.publish (onPage);
            nv::ViewState left {};
            left.preset = onPage.preset;
            plugin->nativeVoice.publish (left);   // the tab is left
            check (plugin->nativeVoice.at (nv::kStep).cell().target < 0 && plugin->nativeVoice.displayCell (nv::kStep).target == 2, "a left Voice tab has no live link and keeps the selected step for the readout");
            const int stepSlot = cl::slotOfHandle (hm::kNativeUiBase + nu::kVoiceSequence + nv::kStep);
            check (stepSlot >= 0, "the Voice STEP opener has a slot");
            plugin->choiceSession->post (stepSlot, 5.0e9);
            runDisplayTick();
            check (plugin->choiceSession->isOpen() && plugin->choiceSession->rowsOnPage() == nv::kSteps && plugin->choiceSession->rowIsCurrent (2),
                   "the Voice STEP list opens with its eight steps and marks the selected one while the tab is left");
            fastTap (modRow (5));
            plugin->choiceListClose();
            float chosen = -1.0f;
            check (plugin->nativeVoice.take (onPage, nv::kStep, chosen) && std::fabs (chosen - 5.0f / static_cast<float> (nv::kSteps - 1)) < 1.0e-6f,
                   "the tapped step is kept for the page across the left tab (Bank::postListChoice) and taken on its next update");
            check (! plugin->nativeVoice.take (onPage, nv::kStep, chosen), "the kept step is taken once");
            const int power = hostOfEngine ("voicectl.on");
            const int pan = hostOfEngine ("voicectl.s1.pan");
            setInternalParameter (&effect, pan, 0.75f);
            const char* keys[] { "pan", "detune", "cutoff", "env", "mod1", "mod2" };
            for (int r = 0; r < nv::kRows; ++r)
                for (int s = 0; s < nv::kSteps; ++s)
                {
                    const auto target = [&] (int row, int step) {
                        char key[64];
                        std::snprintf (key, sizeof key, "voicectl.s%d.%s", step + 1, keys[row]);
                        return paramIndex (key);
                    };
                    const nv::ViewState view { true, r, s, target (r, s), onPage.preset };
                    for (int i = 0; i < nv::kSteps + nv::kRows; ++i)
                    {
                        const int expected = i < nv::kSteps ? target (r, i) : target (i - nv::kSteps, s);
                        check (expected >= 0 && plugin->nativeVoice.shown (nu::kVoiceShownStep + i, view.cell (nv::kValue)).target == expected,
                               "every Voice proxy resolves the exact engine key");
                    }
                }
            const auto writeShown = [&] { setInternalParameter (&effect, hm::kNativeUiBase + nu::kVoiceShownStep, 0.25f); };
            const auto unchanged = [&] { return std::fabs (getInternalParameter (&effect, pan) - 0.75f) < 1.0e-6f; };
            writeShown();
            plugin->overlayView.setNativeVoiceState (onPage);
            check (unchanged(), "a hidden Voice step cannot edit the retained display selection");
            writeShown();
            plugin->overlayView.setNativeVoiceState (onPage);
            check (unchanged(), "a shown step waits for the host report");
            plugin->nativeVoicePoll (&effect);
            writeShown();
            check (unchanged(), "a Voice write waits for its overlay consumer");
            auto moved = onPage;
            moved.row = 1;
            moved.target = paramIndex ("voicectl.s3.detune");
            plugin->overlayView.setNativeVoiceState (moved);
            plugin->overlayView.setNativeVoiceState (onPage);
            check (unchanged(), "switching rows expires queued writes even on a return to the same selection");
            plugin->nativeVoicePoll (&effect);
            writeShown();
            setInternalParameter (&effect, hm::kNativeUiBase + nu::kVoiceShownStep, 0.75f);
            plugin->overlayView.setNativeVoiceState (onPage);
            check (unchanged(), "the last Voice edit wins even when it equals the displayed value");
            writeShown();
            plugin->overlayView.setNativeVoiceState (onPage);
            check (std::fabs (getInternalParameter (&effect, pan) - 0.25f) < 1.0e-6f, "a reported step edits its engine parameter");
            setInternalParameter (&effect, pan, 0.75f);
            auto stale = onPage;
            ++stale.preset;
            plugin->nativeVoice.publish (stale);
            plugin->nativeVoicePoll (&effect);
            writeShown();
            float rejected = 0.0f;
            check (! plugin->nativeVoice.takeForPreset (nv::kCount, plugin->nativeVoice.at (nv::kCount).cell(), rejected, stale.preset)
                   && unchanged(), "a Voice step from another preset cannot be edited");
            plugin->nativeVoice.publish (onPage);
            plugin->nativeVoicePoll (&effect);
            plugin->nativeVoice.cancelEdits();
            writeShown();
            plugin->overlayView.setNativeVoiceState (onPage);
            check (unchanged(), "a suspended Voice step cannot be edited");
            plugin->nativeVoice.postListChoice (nv::kStep, 0.5f, stale.preset);
            check (! plugin->nativeVoice.take (onPage, nv::kStep, chosen), "a late list result from another preset is ignored");
            plugin->nativeVoice.postListChoice (nv::kStep, 0.5f, onPage.preset);
            setInternalParameter (&effect, power, 0.0f);
            check (! plugin->voiceControlEnabled(), "Voice Enable switches the module off");
            setInternalParameter (&effect, pan, 0.0f);
            check (std::fabs (getInternalParameter (&effect, pan) - 0.75f) < 1.0e-6f, "a disabled Voice edit preserves its value");
            plugin->choiceSession->post (stepSlot, 6.0e9);
            runDisplayTick();
            check (! plugin->choiceSession->isOpen(), "a disabled Voice cannot open its STEP list");
            setInternalParameter (&effect, power, 1.0f);
            plugin->nativeVoice.publish (onPage);
            check (plugin->voiceControlEnabled() && !plugin->nativeVoice.take (onPage, nv::kStep, chosen), "reenabling Voice discards the queued pre-bypass edit");
            check (std::fabs (getInternalParameter (&effect, pan) - 0.75f) < 1.0e-6f, "reenabling restores the stored Voice value");

        }
    }
    if (fails == 0)
        std::printf ("choice_list_host: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
