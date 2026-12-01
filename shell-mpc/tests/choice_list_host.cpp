// The native choice lists (shell-mpc/native_choice_list.h and PluginInstance choiceListPoll / applyChoiceSelection): opener debounce, paged session, two-level WARP list, suspended native Osc banks and FromGesture fast taps.
// Usage: choice_list_host
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#define SYNTHYBOY_MPC_LFO_LIVE 1
#define SYNTHYBOY_MPC_SPECTRUM 1
#define SYNTHYBOY_MPC_PAD_PRESSURE 1
#include "../synthyboy_mpc.cpp"

#include <cmath>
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

int main()
{
    // ---- the table and the handle block
    {
        check (cl::kSlots == 163, "163 slots (113 + 3 warp + 4 osc + 6 lfo + 3 filter + 1 fx add + 32 fx rack + 1 osc unison voices)");
        check (cl::slotOfHandle (21) == 0 && cl::slotOfHandle (3769) == 112 && cl::slotOfHandle (2980) == 113
               && cl::slotOfHandle (2982) == 114 && cl::slotOfHandle (3410) == 115 && cl::slotOfHandle (22) == -1,
               "slotOfHandle finds existing and appended warp slots, -1 for no opener");
        check (cl::slotOfHandle (2972) == 116 && cl::slotOfHandle (2947) == 117 && cl::slotOfHandle (2954) == 118 && cl::slotOfHandle (2955) == 119,
               "slotOfHandle resolves Osc TYPE, WAVEFORM, KIND, SOUND");
        check (cl::slotOfHandle (2788) == 120 && cl::slotOfHandle (2789) == 121 && cl::slotOfHandle (2795) == 122
               && cl::slotOfHandle (2798) == 123 && cl::slotOfHandle (2799) == 124 && cl::slotOfHandle (2803) == 125,
               "slotOfHandle resolves LFO WAVEFORM, STYLE, DIVISION, MODE, DIRECTION");
        check (cl::slotOfHandle (3626) == 126 && cl::slotOfHandle (3627) == 127 && cl::slotOfHandle (3628) == 128,
               "slotOfHandle resolves Filter CHAIN handles");
        check (cl::slotOfHandle (3241) == 129, "slotOfHandle resolves FX ADD handle");
        bool fxRackOk = true;
        for (int i = 0; i < 32; ++i)
        {
            const int handle = 3029 + 4 * i;
            fxRackOk = fxRackOk && cl::slotOfHandle (handle) == 130 + i && cl::slotParameter (130 + i) == 4012 + i;
        }
        check (fxRackOk, "slotOfHandle and slotParameter resolve all 32 FX Rack handles");
        check (cl::slotParameter (0) == 3872 && cl::slotParameter (112) == 3984
               && cl::slotParameter (113) == 3995 && cl::slotParameter (115) == 3997
               && cl::slotParameter (116) == 3998 && cl::slotParameter (120) == 4002
               && cl::slotParameter (126) == 4008 && cl::slotParameter (129) == 4011
               && cl::slotParameter (162) == 4044,
               "slotParameter keeps 3872..3984 and appends tail 3995..4044 after liststate");
        check (nu::kChoiceListOpen == 3871 - 2687 && nu::kChoiceList == 3872 - 2687
               && nu::kListState == 3985 - 2687 && nu::kChoiceListTail == 3995 - 2687
               && nu::kListCurrent == 4045 - 2687 && nu::kListMore == 4052 - 2687 && nu::kModBoardMore == 4056 - 2687 && nu::kCount == 4060 - 2687
               && nu::modboard::kListRows == 9,
               "liststate stays at 3985..3994, choice-list tail at 3995..4044, kListCurrent follows at 4045..4051 and the rows 8, 9 of a nine-row page sit at 4052..4059");
        {
            // every logical modboard field has exactly one host offset, the old block keeps its layout, and rows 8 / 9 (and the two list flags of each) are the eight appended indices
            bool bijection = true, flagsDistinct = true;
            int baseMoved = 0;
            for (int field = 0; field < nu::modboard::kHandles; ++field)
            {
                const int offset = nu::modBoardOffset (field);
                bijection = bijection && nu::isModBoardControlOffset (offset) && nu::modBoardField (offset) == field;
                if (nu::modboard::baseSlot (field) >= 0 && offset - nu::kModBoardControl != nu::modboard::baseSlot (field))
                    ++baseMoved;
            }
            for (int row = 0; row < nu::modboard::kListRows; ++row)
            {
                const int bitA = nu::listFlagBit (nu::listArrowOffset (row)), bitC = nu::listFlagBit (nu::listCurrentOffset (row));
                flagsDistinct = flagsDistinct && bitA >= 0 && bitC >= 0 && bitA != bitC && bitA == nu::liststate::arrowBit (row) && bitC == nu::liststate::currentBit (row)
                                && bitA < 32 && bitC < 32;
            }
            check (bijection && baseMoved == 0 && flagsDistinct, "modBoardOffset / modBoardField are a bijection over the 27 logical fields, the old 23 cells keep their offsets, the 18 row flags have distinct bits");
            check (nu::modBoardOffset (nu::modboard::ListRow + 6) == nu::kModBoardControl + 9 && nu::modBoardOffset (nu::modboard::ListRow + 7) == 4056 - 2687
                   && nu::modBoardOffset (nu::modboard::ListRow + 8) == 4057 - 2687 && nu::modBoardOffset (nu::modboard::ListRowGate + 7) == 4058 - 2687
                   && nu::modBoardOffset (nu::modboard::ListRowGate + 8) == 4059 - 2687 && nu::listCurrentOffset (7) == 4052 - 2687 && nu::listCurrentOffset (8) == 4053 - 2687
                   && nu::listArrowOffset (7) == 4054 - 2687 && nu::listArrowOffset (8) == 4055 - 2687 && nu::listCurrentOffset (6) == 4051 - 2687 && nu::listArrowOffset (6) == 3991 - 2687,
                   "rows 8 and 9: choice 4056, 4057, gates 4058, 4059, current 4052, 4053, arrows 4054, 4055; rows 1..7 stay");
        }
        check (! nu::isTextGateOffset (nu::kChoiceListOpen) && nu::isChoiceListOffset (nu::kChoiceList) && nu::isChoiceListOffset (nu::kListState - 1)
               && ! nu::isChoiceListOffset (nu::kChoiceListOpen) && ! nu::isChoiceListOffset (nu::kListState)
               && nu::isChoiceListOffset (nu::kChoiceListTail) && nu::isChoiceListOffset (nu::kListCurrent - 1) && ! nu::isChoiceListOffset (nu::kListCurrent)
               && nu::isListCurrentOffset (nu::kListCurrent) && nu::isListCurrentOffset (nu::kListMore - 1) && ! nu::isListCurrentOffset (nu::kListMore)
               && nu::isListMoreOffset (nu::kListMore) && nu::isListMoreOffset (nu::kModBoardMore - 1) && ! nu::isListMoreOffset (nu::kModBoardMore),
               "the predicates of both choice-list blocks and kListCurrent");
        check (nu::choiceListSlotOfOffset (nu::kChoiceList) == 0 && nu::choiceListSlotOfOffset (nu::kListState - 1) == 112
               && nu::choiceListSlotOfOffset (nu::kChoiceListTail) == 113 && nu::choiceListSlotOfOffset (nu::kListCurrent - 1) == 162,
               "choiceListSlotOfOffset maps both blocks to 0..162");
        check (nu::isListStateOffset (nu::kListState) && nu::isListStateOffset (nu::kChoiceListTail - 1)
               && ! nu::isListStateOffset (nu::kListState - 1) && ! nu::isListStateOffset (nu::kChoiceListTail)
               && nu::liststate::kHandles == 10, "the predicates of the list-state block");
        char rowBuf[32];
        nu::liststate::copyRowName (rowBuf, sizeof rowBuf, "Basic \xe2\x96\xb6");
        check (std::strcmp (rowBuf, "Basic") == 0, "copyRowName strips trailing folder/category arrow");
        nu::liststate::copyRowName (rowBuf, sizeof rowBuf, "Sine");
        check (std::strcmp (rowBuf, "Sine") == 0, "copyRowName keeps plain row names unchanged");
    }
    // ---- the port: one tap is one request, latest wins, per-slot debounce
    {
        cl::RequestPort port;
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
        port.post (7, 2300.0);
        check (port.take() == 7, "slot 7 after its own window is a new request");
        port.post (-1, 2968.0);
        port.post (cl::kSlots, 2968.0);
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
        auto session = std::make_unique<cl::Session>();
        fill (session->items, 0);
        check (! session->open (4, 0) && ! session->isOpen(), "an empty list does not open");
        fill (session->items, 5);    // single page: no prev, no next
        check (session->open (1, 0) && ! session->deeperLevel() && ! session->hasPrevious() && ! session->hasNext(), "single-page choice list: not deeper, no prev, no next");
        for (int r = 0; r < cl::kRows; ++r)
            check (! session->rowOpensLevel (r), "choice list rows are always final");
        fill (session->items, 22);   // pages of 9: 0..8, 9..17, 18..21
        check (session->open (4, 0) && ! session->hasPrevious() && session->hasNext(), "first page of 3: no prev, has next");
        check (session->open (4, 12) && session->isOpen() && session->slot() == 4, "opens for its slot");
        check (session->first() == 9 && session->rowsOnPage() == 9 && std::strcmp (session->rowName (3), "Item 12") == 0, "opens on the page that holds the current row");
        check (session->hasPrevious() && session->hasNext() && ! session->deeperLevel(), "middle page of 3: has prev, has next, not deeper");
        check (session->next() && session->first() == 18 && session->rowsOnPage() == 4, "NEXT: the last page holds the rest");
        check (session->hasPrevious() && ! session->hasNext(), "last page of 3: has prev, no next");
        check (! session->next() && session->first() == 18, "no page after the last one");
        check (std::strcmp (session->rowName (4), "") == 0, "a row past the end shows nothing");
        float value = -1.0f;
        check (! session->choose (4, value) && session->isOpen() && value == -1.0f, "a tap on an empty row does nothing");
        check (session->previous() && session->previous() && session->first() == 0 && ! session->previous(), "PREVIOUS down to the first page, not past it");
        check (! session->hasPrevious() && session->hasNext(), "back to first page: no prev, has next");
        check (session->choose (8, value) && value == 8.0f / 21.0f && session->isOpen() && session->slot() == 4 && session->rowIsCurrent (8) && ! session->rowIsCurrent (4),
               "one tap on the ninth row gives its value, marks current and keeps session open");
        check (session->choose (4, value) && value == 4.0f / 21.0f && session->isOpen() && session->rowIsCurrent (4) && ! session->rowIsCurrent (8),
               "a second tap in the same open popup updates value and current mark");
        check (! session->hasPrevious() && session->hasNext(), "still open on page 1: no prev, has next");
        session->close();
        check (! session->choose (0, value), "a closed list takes no row");
        check (session->open (2, 99) && session->first() == 0, "a current row out of range opens the first page");
        check (session->open (2, -1) && session->first() == 0, "no current row opens the first page");
        check (session->open (2, 21) && session->first() == 18, "the current last row opens the last page");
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

        auto session = std::make_unique<cl::Session>();
        const int warpSlot = cl::slotOfHandle (2980);

        // Spectral oscillator (spectralAvailable == true): None + all 10 groups
        check (wg::populateWarpItems (session->items, warpName, warpValue, [] (int) { return true; }), "populateWarpItems succeeds with spectral");
        check (session->open (warpSlot, 0) && session->isOpen(), "WARP opens at None");
        check (std::strcmp (session->title(), "WARP") == 0 && ! session->deeperLevel(), "Level 1 title is WARP");
        check (session->first() == 0 && session->rowsOnPage() == 9 && ! session->hasPrevious() && session->hasNext(), "Level 1 page 1 of 2 holds nine rows");
        check (std::strcmp (session->rowName (0), "None") == 0 && ! session->rowOpensLevel (0), "row 0 is final None");
        check (std::strcmp (session->rowName (1), "Sync + Shape") == 0 && session->rowOpensLevel (1), "row 1 is Sync + Shape with arrow");
        check (std::strcmp (session->rowName (6), "FM") == 0 && session->rowOpensLevel (6), "row 6 is FM with arrow");
        check (std::strcmp (session->rowName (7), "PD") == 0 && std::strcmp (session->rowName (8), "AM + RM") == 0 && session->rowOpensLevel (8), "row 9 is AM + RM with arrow");
        check (session->next() && session->first() == 9 && session->rowsOnPage() == 2 && session->hasPrevious() && ! session->hasNext(), "Level 1 page 2 holds Spectral, Mask + Vocode");
        check (std::strcmp (session->rowName (0), "Spectral") == 0 && session->rowOpensLevel (0), "Spectral on page 2");
        check (std::strcmp (session->rowName (1), "Mask + Vocode") == 0 && session->rowOpensLevel (1), "Mask + Vocode on page 2");

        // Enter Mask + Vocode (page 2 row 2) -> Level 2 -> header back arrow returns to Level 1 page 2
        float val = -1.0f;
        check (! session->choose (1, val) && session->isOpen() && session->deeperLevel(), "tapping group enters Level 2 without closing");
        check (std::strcmp (session->title(), "Mask + Vocode") == 0 && session->rowsOnPage() == 6 && ! session->rowOpensLevel (0), "Mask + Vocode has 6 final rows");
        check (std::strcmp (session->rowName (0), "Warp 93") == 0 && std::strcmp (session->rowName (5), "Warp 98") == 0, "Mask + Vocode entries 93..98");
        check (session->up() && ! session->deeperLevel() && std::strcmp (session->title(), "WARP") == 0 && session->first() == 9,
               "header back arrow returns to Level 1 on page 2 holding Mask + Vocode");

        // Choose None on page 1 -> yields index 0 and keeps list open with row 0 marked current
        check (session->previous() && session->first() == 0, "back to Level 1 page 1");
        check (session->choose (0, val) && val == 0.0f && session->isOpen() && session->rowIsCurrent (0), "choosing None yields 0, keeps open and marks row 0 current");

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
        check (wg::populateWarpItems (session->items, warpName, warpValue, [] (int idx) { return idx < wg::kFirstSpectralWarp; }),
               "populateWarpItems succeeds without spectral");
        check (session->open (warpSlot, 0) && session->signature() != specSig, "spectral-less signature differs");
        check (session->items.rootCount == 9 && session->items.groupCount == 8, "spectral-less Level 1 has None + 8 non-spectral groups");
        check (session->rowsOnPage() == 9 && ! session->hasNext()
               && std::strcmp (session->rowName (7), "PD") == 0 && std::strcmp (session->rowName (8), "AM + RM") == 0,
               "spectral-less Level 1 is one page that ends at AM + RM (no Spectral / Mask + Vocode)");
        check (session->open (warpSlot, 85) && ! session->deeperLevel() && session->first() == 0,
               "reopen at unavailable spectral warp on spectral-less oscillator falls back to Level 1 page 1");
    }
    // ---- migrated flat choice lists (Osc TYPE/WAVEFORM/KIND/SOUND, LFO, Filter CHAIN, FX RACK/ADD)
    {
        auto session = std::make_unique<cl::Session>();
        float val = -1.0f;

        // Osc TYPE (slot 116 -> 2972): matches kTypeChoices { 0, 4, 1, 2, 3, 5 }
        static constexpr const char* kOscTypes[6] = { "Wavetable", "Sample", "Granular", "Spectral", "Multisample", "Sub" };
        session->items.clear();
        session->items.setTitle ("TYPE");
        for (int i = 0; i < 6; ++i)
            session->items.add (kOscTypes[nu::osc::kTypeChoices[i]], static_cast<float> (i) / 5.0f);
        check (session->open (cl::slotOfHandle (2972), 1) && std::strcmp (session->rowName (1), "Multisample") == 0,
               "Osc TYPE lists Multisample at index 1 in order");
        check (session->choose (1, val) && std::fabs (val - 0.2f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (1),
               "choosing Osc TYPE Multisample yields 0.2 and keeps popup open");
        check (session->choose (5, val) && std::fabs (val - 1.0f) < 1.0e-6f && std::strcmp (session->rowName (5), "Sub") == 0 && session->rowIsCurrent (5),
               "choosing Osc TYPE Sub yields 1.0 and marks row 5 current");

        // Sub WAVEFORM (2947), Noise KIND (2954), Noise SOUND (2955)
        session->items.clear();
        session->items.setTitle ("SOUND");
        static constexpr const char* kNoiseSounds[9] = {
            "White Noise", "Pink Noise", "Brown Noise", "Geiger", "Tape Hiss", "Vinyl Clicks", "Digital Hash", "Velvet Noise", "Atmosphere"
        };
        for (int i = 0; i < 9; ++i)
            session->items.add (kNoiseSounds[i], static_cast<float> (i) / 8.0f);
        check (session->open (cl::slotOfHandle (2955), 8) && session->first() == 0 && std::strcmp (session->rowName (8), "Atmosphere") == 0,
               "Noise SOUND: all nine sounds on one page, Atmosphere is row 9");
        check (session->choose (8, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (8),
               "choosing Noise SOUND Atmosphere yields 1.0 and marks row 9 current");

        // LFO WAVEFORM (2788): 13th entry reads "Drawn" (matching effGetParamDisplay)
        session->items.clear();
        session->items.setTitle ("WAVEFORM");
        for (int i = 0; i <= nu::lfo::kShapeLast; ++i)
            session->items.add (i == nu::lfo::kShapeLast ? "Drawn" : "Wave", static_cast<float> (i) / nu::lfo::kShapeLast);
        check (session->open (cl::slotOfHandle (2788), 12) && session->first() == 9 && std::strcmp (session->rowName (3), "Drawn") == 0,
               "LFO WAVEFORM opens on page 2 with Drawn");
        check (session->choose (3, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (3),
               "choosing LFO Drawn yields 1.0 and marks row 4 current");

        // Filter CHAIN (3626/3627/3628): matches kFilterChainNames
        session->items.clear();
        session->items.setTitle ("FILTER CHAIN");
        for (int i = 0; i < nu::kFilterChainRoutes; ++i)
            session->items.add (nu::kFilterChainNames[i], static_cast<float> (i) / nu::kFilterChainLastChoice);
        check (session->open (cl::slotOfHandle (3627), 1) && std::strcmp (session->rowName (1), "F1 to F2") == 0,
               "Filter CHAIN opens with F1 to F2");
        check (session->choose (1, val) && std::fabs (val - 0.5f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (1),
               "choosing Filter CHAIN F1 to F2 yields 0.5 and marks row 1 current");

        // FX Rack (3029..3153) and FX Add (3241)
        session->items.clear();
        session->items.setTitle ("RACK");
        static constexpr const char* kRacks[10] = { "MAIN", "BUS 1", "BUS 2", "L/H LOW", "L/H HIGH", "L/M/H LOW", "L/M/H MID", "L/M/H HIGH", "M/S MID", "M/S SIDE" };
        for (int r = 0; r < 10; ++r)
            session->items.add (kRacks[r], static_cast<float> (r) / 9.0f);
        check (session->open (cl::slotOfHandle (3029), 9) && session->first() == 9 && std::strcmp (session->rowName (0), "M/S SIDE") == 0,
               "FX Rack opens on page 2 for M/S SIDE");
        check (session->choose (0, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (0),
               "choosing FX Rack M/S SIDE yields 1.0 and marks row 1 current");

        session->items.clear();
        session->items.setTitle ("ADD EFFECT");
        // Offered bitmask with Chorus (1) and Splitter M/S (16) enabled
        const uint32_t offered = (1u << 0) | (1u << 15);
        for (int k = 1; k <= 16; ++k)
            if ((offered & (1u << (k - 1))) != 0)
                session->items.add (k == 1 ? "Chorus" : "Splitter M/S", static_cast<float> (k) / 16.0f);
        check (session->open (cl::slotOfHandle (3241), 0) && session->rowsOnPage() == 2 && std::strcmp (session->rowName (1), "Splitter M/S") == 0,
               "FX Add lists only offered effects");
        check (session->choose (1, val) && std::fabs (val - 1.0f) < 1.0e-6f && session->isOpen() && session->rowIsCurrent (1),
               "choosing FX Add Splitter M/S yields 16/16 and marks row 1 current");
    }

    // ---- PluginInstance reproduction: two-level WARP list through pluginSetParameter + choiceListPoll
    {
        static std::vector<std::pair<int, float>> automated;
        automated.clear();
        auto hostMaster = [] (AEffect*, VstInt32 opcode, VstInt32 index, VstIntPtr, void*, float opt) -> VstIntPtr
        {
            if (opcode == audioMasterAutomate)
                automated.emplace_back (index, opt);
            return 0;
        };
        auto hasAutomated = [] (int index)
        {
            for (const auto& entry : automated)
                if (entry.first == index)
                    return true;
            return false;
        };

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

        check (PluginInstance::nativeUiBase() == 2687, "nativeUiBase matches committed handle layout");

        nu::osc::ViewState oscView {};
        oscView.source = 2;   // Osc A
        oscView.powered = true;
        oscView.preset = 1;
        plugin->nativeOsc.publish (oscView, false);

        std::array<nu::FxCell, nu::osc::kSettingsAll> settingsFields {};
        settingsFields[nu::osc::kSettings + nu::osc::AbcWarp1Type] = { osc1Warp1, osc1Warp1, nu::osc::SettingsMenu };
        settingsFields[nu::osc::kSettings + nu::osc::AbcWarp2Type] = { osc1Warp2, osc1Warp2, nu::osc::SettingsMenu };
        plugin->nativeOscSettings.publish (oscView.source, nu::osc::SettingsWavetable, settingsFields.data(), false);

        nu::oscdetail::State detState {};
        detState.frame = nu::oscdetail::Root;
        detState.source = oscView.source;
        detState.preset = 1;
        constexpr int kWarp2DetailMenu = 3410 - 2687 - nu::kOscDetail - nu::oscdetail::kMenusBase;
        detState.fields[0] = { osc1Warp2, osc1Warp2, nu::oscdetail::kFirstMenuKind + kWarp2DetailMenu };
        plugin->nativeOscDetail.publish (detState, false);

        // Simulate Play List Backdrop hiding the page markers (OscPageUi::leftTab -> suspendNativeOsc) or the overlay off.
        plugin->nativeOsc.suspend();
        plugin->nativeOscSettings.suspend();
        plugin->nativeOscDetail.suspend();

        auto modRow = [] (int row) { return PluginInstance::nativeUiBase() + nu::modBoardOffset (nu::modboard::ListRow + row); };
        const int warp1Slot = cl::slotOfHandle (2980);
        const int warp2DetailSlot = cl::slotOfHandle (3410);

        auto runDisplayTick = [&]
        {
            plugin->choiceListPoll (&effect);
            plugin->nativeUiPoll (&effect);
            plugin->uiPoll (&effect);
        };

        auto fastTap = [&] (int handle)
        {
            pluginSetParameter (&effect, handle, 1.0f);
            pluginSetParameter (&effect, handle, 0.0f);
            runDisplayTick();
        };

        // Open WARP 1 (current None), enter "Sync + Shape", choose every entry (entries 1, 11, 2, 3, 5, 6, 18, 19: all eight rows fit one nine-row page; the eighth sits in the appended cells of row 8).
        constexpr int kSyncShape[] { 1, 11, 2, 3, 5, 6, 18, 19 };
        for (int k = 0; k < 8; ++k)
        {
            const int expectedIdx = kSyncShape[k];
            pluginSetParameter (&effect, osc1On, 1.0f);
            pluginSetParameter (&effect, osc1Warp1, 0.0f);
            runDisplayTick();
            automated.clear();

            if (k == 0)
                pluginSetParameter (&effect, cl::slotParameter (warp1Slot), 1.0f);
            else
                plugin->choiceListRequests.post (warp1Slot, 1.0e9 + static_cast<double> (k) * 300.0);
            runDisplayTick();
            check (plugin->overlayView.nativeChoiceListOpen() && plugin->choiceSession->isOpen() && ! plugin->choiceSession->deeperLevel(),
                   "WARP 1 opens at Level 1 even while nativeOscSettings is suspended");

            // Row 1 ("Sync + Shape") with FromGesture fast tap (1.0f press + 0.0f release before choiceListPoll).
            fastTap (modRow (1));
            check (plugin->choiceSession->deeperLevel() && std::strcmp (plugin->choiceSession->title(), "Sync + Shape") == 0,
                   "fast tap enters Sync + Shape");

            check (plugin->choiceSession->first() == 0 && ! plugin->choiceSession->hasNext (), "Sync + Shape is one page of nine rows");

            fastTap (modRow (k));

            char engineDisp[128] {};
            pluginDispatcher (&effect, effGetParamDisplay, osc1Warp1, 0, engineDisp, 0);
            check (plugin->choiceSession->isOpen() && plugin->overlayView.nativeChoiceListOpen(),
                   "choosing final Sync + Shape row keeps session open");
            check (plugin->choiceSession->rowIsCurrent (k)
                   && plugin->nativeUiValue (nu::listCurrentOffset (k)) == 1.0f,
                   "kListCurrent flag marks the tapped row as current");
            check (std::fabs (plugin->paramMirror[osc1Warp1].load() - static_cast<float> (expectedIdx)) < 1.0e-4f,
                   "choosing Sync + Shape row applies warp table index to osc1.warp.type");
            check (std::fabs (pluginGetParameter (&effect, 2980) - static_cast<float> (expectedIdx) / 98.0f) < 1.0e-6f
                   && std::strcmp (engineDisp, "None") != 0,
                   "native 2980 value matches applied osc1.warp.type");
            check (hasAutomated (osc1Warp1) && hasAutomated (2980),
                   "host receives automation updates for both osc1.warp.type and native 2980");
        }
        plugin->choiceListClose();

        // Tapping two rows sequentially while staying open applies both and moves kListCurrent;
        // losing markers (MenuOverlay open) then regaining markers closes; guard closes unshown popup.
        auto runDisplayTickAt = [&] (double nowMs)
        {
            plugin->choiceListPoll (&effect, nowMs);
            plugin->nativeUiPoll (&effect);
            plugin->uiPoll (&effect);
        };
        auto fastTapAt = [&] (int handle, double nowMs)
        {
            pluginSetParameter (&effect, handle, 1.0f);
            pluginSetParameter (&effect, handle, 0.0f);
            runDisplayTickAt (nowMs);
        };
        pluginSetParameter (&effect, osc1Warp1, 0.0f);
        runDisplayTick();
        plugin->overlayView.nativeScreenShown (2);
        plugin->choiceListRequests.post (warp1Slot, 1.5e9);
        runDisplayTickAt (1000.0);
        check (plugin->choiceSession->isOpen() && plugin->nativeUiValue (nu::kListCurrent + 0) == 1.0f,
               "WARP 1 opens with None (row 0) marked current");
        fastTapAt (modRow (1), 1050.0);   // enter Sync + Shape
        fastTapAt (modRow (0), 1100.0);   // Sync (1)
        check (plugin->choiceSession->isOpen() && plugin->nativeUiValue (nu::kListCurrent + 0) == 1.0f
               && std::fabs (plugin->paramMirror[osc1Warp1].load() - 1.0f) < 1.0e-4f,
               "first final tap writes warp 1 and marks row 0 current");
        fastTapAt (modRow (2), 1150.0);   // Sync Sharp (2)
        check (plugin->choiceSession->isOpen() && plugin->nativeUiValue (nu::kListCurrent + 2) == 1.0f
               && plugin->nativeUiValue (nu::kListCurrent + 0) == 0.0f
               && std::fabs (plugin->paramMirror[osc1Warp1].load() - 2.0f) < 1.0e-4f,
               "second final tap in same popup writes warp 2 and moves current mark");
        plugin->choiceListPoll (&effect, 1500.0);
        check (plugin->choiceSession->isOpen(), "markers visible before guard timeout keep popup open");
        plugin->overlayView.nativeScreenShown (-1);   // host MenuOverlay blurred markers
        plugin->choiceListPoll (&effect, 1600.0);
        check (plugin->choiceSession->isOpen(), "obscured markers keep popup open while user browses");
        plugin->overlayView.nativeScreenShown (2);    // host MenuOverlay closed -> markers returned
        plugin->choiceListPoll (&effect, 1650.0);
        check (! plugin->choiceSession->isOpen() && ! plugin->overlayView.nativeChoiceListOpen(),
               "markers returning after popup blur close choice session");

        // Never-opened popup (markers remain visible past kPopupOpenGuardMs) closes via guard timeout
        plugin->choiceListRequests.post (warp1Slot, 2.5e9);
        plugin->choiceListPoll (&effect, 2968.0);
        check (plugin->choiceSession->isOpen(), "freshly opened list stays open at guard start");
        plugin->choiceListPoll (&effect, 2968.0 + nu::liststate::kPopupOpenGuardMs - 10.0);
        check (plugin->choiceSession->isOpen(), "session stays open just before guard timeout");
        plugin->choiceListPoll (&effect, 2968.0 + nu::liststate::kPopupOpenGuardMs + 10.0);
        check (! plugin->choiceSession->isOpen(), "guard timeout closes session whose popup never obscured markers");

        // Reset overlay reporting for headless 3410 oscDetail test
        plugin->nativeOverlayReporting.store (false, std::memory_order_release);

        // Verify osc1.warp2.type through nativeOscDetail menu 3410 while suspended (row 1 "Sync").
        pluginSetParameter (&effect, osc1Warp2, 0.0f);
        runDisplayTick();
        automated.clear();

        plugin->choiceListRequests.post (warp2DetailSlot, 3.5e9);
        runDisplayTick();
        fastTap (modRow (1));   // Sync + Shape
        fastTap (modRow (0));   // row 1: Sync (index 1)
        check (plugin->choiceSession->isOpen()
               && plugin->choiceSession->rowIsCurrent (0)
               && std::fabs (plugin->paramMirror[osc1Warp2].load() - 1.0f) < 1.0e-4f
               && hasAutomated (osc1Warp2) && hasAutomated (3410),
               "3410 oscDetail warp2.type applies row 1 while nativeOscDetail is suspended and keeps open");

        // ---- PROBE kClosePopupAfterLeaf (2026-12-01): a screen list of the probe (the merged source list) reports "Choice List Open" (Parameter 3871) 1 while it is open, 0 after a final row, 1 again at the
        // next gesture; the host is told at every change; a choice list session is not touched by it
        {
            auto publish = [&] (bool active, bool closes, bool leaf)
            {
                nu::liststate::State state;
                state.active = active;
                state.closesAfterLeaf = closes;
                state.leafApplied = leaf;
                const std::lock_guard<std::mutex> owner (plugin->choiceListMutex);
                plugin->publishListState (state);
            };
            const int openHandle = cl::kOpenParameter;
            plugin->choiceListClose();
            runDisplayTick();
            check (pluginGetParameter (&effect, openHandle) == 0.0f, "probe: no list, the open handle is 0");
            publish (true, false, false);   // a screen list that does not take part (any other list): the handle stays 0 as before the probe
            runDisplayTick();
            check (pluginGetParameter (&effect, openHandle) == 0.0f, "probe: a screen list outside the probe keeps the open handle at 0");
            automated.clear();
            publish (true, true, false);
            runDisplayTick();
            check (pluginGetParameter (&effect, openHandle) == 1.0f && plugin->nativeUiValue (nu::kChoiceListOpen) == 1.0f && hasAutomated (openHandle),
                   "probe: the source list open reports 1 and the host is told");
            automated.clear();
            publish (true, true, true);     // a final row was applied
            runDisplayTick();
            check (pluginGetParameter (&effect, openHandle) == 0.0f && hasAutomated (openHandle),
                   "probe: after a final row the open handle is 0 and the host is told");
            automated.clear();
            publish (true, true, false);    // the next gesture (a level, a page, back, a row that opens a level): 1 again, so the rows keep working when the host stays open
            runDisplayTick();
            check (pluginGetParameter (&effect, openHandle) == 1.0f && hasAutomated (openHandle), "probe: the next gesture restores the open handle to 1");
            automated.clear();
            publish (true, true, true);
            runDisplayTick();
            publish (false, false, false);  // the list went away (the host closed the popup, or the owner closed it)
            runDisplayTick();
            check (pluginGetParameter (&effect, openHandle) == 0.0f, "probe: a list that is off the page reports 0");
            // a choice list session keeps its own value 1 while it is open, whatever a screen list published
            plugin->choiceListRequests.post (warp1Slot, 4.5e9);
            runDisplayTick();
            check (plugin->choiceSession->isOpen() && pluginGetParameter (&effect, openHandle) == 1.0f, "probe: a choice list reports 1 while it is open");
            plugin->choiceListClose();
        }
    }
    if (fails == 0)
        std::printf ("choice_list_host: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
