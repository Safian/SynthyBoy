// SynthyBoy - append-only native skin parameters after Q 16.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "native_choice_list.h"
#include "native_lfo_controls.h"
#include "native_env_controls.h"
#include "native_master_controls.h"
#include "native_mod_controls.h"
#include "native_osc_controls.h"
#include "native_text.h"

namespace synthyboy_mpc::nativeui
{
constexpr int kMixerStrips = 10;
constexpr int kMixerPeakBase = 0;
constexpr int kMixerHoldBase = kMixerPeakBase + kMixerStrips;
constexpr int kFxValueBase = kMixerHoldBase + kMixerStrips;   // the handles below this one are the meters (peak and hold of the ten strips)
constexpr int kFxCells = 16;
constexpr int kFxSlotCount = 10;
constexpr int kFxChoices = 4;
constexpr int kFxKindBase = kFxValueBase + kFxCells;
constexpr int kFxLayout = kFxKindBase + kFxCells;
constexpr int kFxLayoutLast = 2;
constexpr int kFxSlotHidden = 0, kFxSlotUniDial = 1, kFxSlotBiDial = 2, kFxSlotToggle = 3, kFxSlotNumber = 4, kFxSlotKindLast = 4;
constexpr int kFxDomainBase = kFxLayout + 1;
constexpr int kFxStyleModels = 27;
constexpr int kFxHidden = 0, kFxDial = 1, kFxToggle = 2, kFxFirstDomain = 3;
enum FxDomain
{
    kFxModel, kFxSync, kFxLongDivision, kFxBands, kFxShortDivision, kFxDelayRightDivision,
    kFxDelayStyle, kFxDistortion, kFxFilterOrder, kFxLowMode, kFxMidMode, kFxHighMode,
    kFxConvolveIr, kFxCompressorMode, kFxReverbType, kFxReverbRoom, kFxMid2Mode, kFxLaw,
    kFxVoices, kFxUnison, kFxConvolveLaw, kFxStyleBase,
};
constexpr int kFxDomains = kFxStyleBase + kFxStyleModels;
constexpr int kFxBipolar = kFxFirstDomain + kFxDomains;
constexpr int kFxKindLast = kFxBipolar;
constexpr int kLfoBase = kFxDomainBase + kFxDomains;
constexpr int kFilterBase = kLfoBase + lfo::kCount;
constexpr int kFilterValueBase = kFilterBase + 1;
constexpr int kFilterIndicatorBase = kFilterValueBase + 28;
constexpr int kOscBase = kFilterIndicatorBase + 5;
constexpr int kMasterView = kOscBase + osc::kCount;
constexpr int kModView = kMasterView + 1;
constexpr int kModRows = kModView + 1;
constexpr int kModFields = kModRows + mod::kRows;
constexpr int kEnvView = kModView + mod::kOffsets;
constexpr int kEnvFields = kEnvView + 1;
constexpr int kPlayLfoStandard = kEnvFields + env::kFields;
constexpr int kModNavigation = kPlayLfoStandard + 1;
constexpr int kVoiceSequence = kModNavigation + mod::kNavigation;
constexpr int kVoiceSequenceCount = 3;
constexpr int kOscPower = kVoiceSequence + kVoiceSequenceCount;
constexpr int kMasterOutput = kOscPower + osc::kLastSource;
constexpr int kOscSettingsView = kMasterOutput + master::kOutputFields;
constexpr int kOscSettings = kOscSettingsView + 1;
constexpr int kOscRoutingBySource = kOscSettings + osc::kSettings;
constexpr int kOscWarpLayout = kOscRoutingBySource + osc::kLastSource;
constexpr int kOscAbcSettings = kOscWarpLayout + 1;
constexpr int kOscAbcTitle = kOscAbcSettings + osc::kAbcTitle;
static_assert (osc::kAbcTitle + 1 <= osc::kAbcLegacySlots);
constexpr bool isOscAbcSettingOffset (int offset) noexcept { return offset >= kOscAbcSettings && offset < kOscAbcTitle; }
namespace fxheader
{
enum Field
{
    Source,       // 0 -> 3058: selected item (0 empty, 1..32 active)
    Layout,       // 1 -> 3059: 0=Empty, 1=EffectPanel, 2=SplitterLanes
    Power,        // 2 -> 3060: selected effect power (0/1 switch)
    Rack,         // 3 -> 3061: selected effect move-to-rack (0..9, ListOpen 4044)
    Page,         // 4 -> 3062: sub-panel tab index (0..2)
    Remove,       // 5 -> 3063: selected effect trash (0/1 ResetOnGestureEnd)
    MoveLeft,     // 6 -> 3064: move selected effect earlier (0/1 ResetOnGestureEnd)
    Choice0,      // 7 -> 3065: panel choice slot 0 (ListOpen 4045)
    MoveRight,    // 8 -> 3066: move selected effect later (0/1 ResetOnGestureEnd)
    CanMoveLeft,  // 9 -> 3067: exact 0/1 gate for MoveLeft
    CanMoveRight, // 10 -> 3068: exact 0/1 gate for MoveRight
    Choice1,      // 11 -> 3069: panel choice slot 1 (ListOpen 4046)
    ActiveRack,   // 12 -> 3070: screen header rack view (0=MAIN, 1=BUS 1, 2=BUS 2)
    InBand,       // 13 -> 3071: exact 0/1 gate (1 inside splitter band)
    ExitBand,     // 14 -> 3072: < SPLITTER back action (0/1 ResetOnGestureEnd)
    Choice2,      // 15 -> 3073: panel choice slot 2 (ListOpen 4047)
    TabCount,     // 16 -> 3074: 0..3 read-only
    Tab0Label,    // 17 -> 3075: dynamic tab 0 label revision fraction
    Tab1Label,    // 18 -> 3076: dynamic tab 1 label revision fraction
    Choice3,      // 19 -> 3077: panel choice slot 3 (ListOpen 4048)
    Tab2Label,    // 20 -> 3078: dynamic tab 2 label revision fraction
    Title,        // 21 -> 3079: panel title revision fraction
    Notice,       // 22 -> 3080: Convolve missing-content notice revision fraction
    HasNotice,    // 23 -> 3081: exact 0/1 gate for Notice
    BandPath,     // 24 -> 3082: band scope breadcrumb revision fraction
    HasSelection, // 25 -> 3083: exact 0/1 gate (1 when active rack has >= 1 effect)
    ChoiceGate0,  // 26 -> 3084: exact 0/1 gate for Choice0
    ChoiceGate1,  // 27 -> 3085: exact 0/1 gate for Choice1
    ChoiceGate2,  // 28 -> 3086: exact 0/1 gate for Choice2
    ChoiceGate3,  // 29 -> 3087: exact 0/1 gate for Choice3
    kFields
};
constexpr int kItems = 32;
constexpr int kHandles = 130;
constexpr int choiceField (int index) noexcept { return Choice0 + index * 4; }
static_assert (kFields <= kHandles);
}
constexpr int kFxHeader = kOscAbcSettings + osc::kAbcLegacySlots;
static_assert (2687 + kFxHeader == 3026);
static_assert (2687 + kFxHeader + fxheader::Rack == 3029);
static_assert (2687 + kFxHeader + fxheader::Choice0 == 3033);
static_assert (2687 + kFxHeader + fxheader::Choice1 == 3037);
static_assert (2687 + kFxHeader + fxheader::Choice2 == 3041);
static_assert (2687 + kFxHeader + fxheader::Choice3 == 3045);
static_assert (2687 + kFxHeader + fxheader::ChoiceGate3 == 3055);
constexpr int kLfoEditor = kFxHeader + fxheader::kHandles;
namespace lfoeditor
{
constexpr int kView = 0, kValues = 1, kAvailability = 23, kScale = 34, kHandles = 35;
}
constexpr int kFxChain = kLfoEditor + lfoeditor::kHandles;
constexpr int kFxChainHandles = 54;
static_assert (2687 + kFxChain == 3191);
constexpr int kLfoDetail = kFxChain + kFxChainHandles;
constexpr int kLfoDetailHandles = 17;
constexpr int kPlayEnvLfo = kLfoDetail + kLfoDetailHandles;
constexpr int kPlayEnvLfoHandles = 8;
constexpr int kPlayOsc = kPlayEnvLfo + kPlayEnvLfoHandles;
constexpr int kPlayOscHandles = 31;
constexpr int kPlayLfoStandardSync = kPlayOsc + kPlayOscHandles;
constexpr int kOscDetail = kPlayLfoStandardSync + 1;
constexpr int kOscDetailHandles = 110;
constexpr int kFxBandBase = kOscDetail + kOscDetailHandles;
constexpr int kFxBandMode = kFxBandBase + fxheader::kItems;
constexpr int kPzAction = kFxBandMode + 1;
constexpr int kPzSource = kPzAction + 2;
constexpr int kPzAvailability = kPzSource + 1;
constexpr int kOscRootLoad = kPzAvailability + 1;
constexpr int kOscRootLoadView = kOscRootLoad + 3;
constexpr int kModTargets = kOscRootLoadView + 1;
constexpr int kModTargetsHandles = 35;
constexpr int kMacroTarget = kModTargets + kModTargetsHandles;
constexpr int kMacroTargetCount = 8;
namespace mixer
{
constexpr int kSolo = 0;
constexpr int kSoloCount = 10;
constexpr int kMute = kSolo + kSoloCount;
constexpr int kMuteCount = 10;
constexpr int kHandles = kMute + kMuteCount;
constexpr int kLastVisualState = 4;
}
constexpr int kMixerControl = kMacroTarget + kMacroTargetCount;
constexpr int kModDetailControl = kMixerControl + mixer::kHandles;
// Read-only Mixer UI presentation handles appended after the Mod detail controls.
constexpr int kMixerSoloVisual = kModDetailControl + moddetail::kHandles;
constexpr int kMixerMuteVisual = kMixerSoloVisual + kMixerStrips;
constexpr int kModBoardControl = kMixerMuteVisual + kMixerStrips;
constexpr int kMixerStereoBase = kModBoardControl + modboard::kBaseHandles;   // rows 8, 9 and 10 of a list page live in the appended tail (kModBoardMore), so nothing after this renumbers
constexpr int kMixerStereoFields = 6; // PeakL, PeakR, HoldL, HoldR, ClipL, ClipR (10 strips each)
constexpr int kMasterScaleInput = kMixerStereoBase + kMixerStereoFields * kMixerStrips;
// The SDK menu labels are fixed per handle. One five-choice menu per routing state
// marks that route while the host's current-choice indicator follows the edited filter.
constexpr int kFilterChainMenu = kMasterScaleInput + 1;
constexpr int kFilterChainRoutes = 3, kFilterChainLastChoice = kFilterChainRoutes - 1;   // the routing only (Parallel, F1 to F2, F2 to F1)
inline constexpr const char* kFilterChainNames[kFilterChainRoutes] = { "Parallel", "F1 to F2", "F2 to F1" };
constexpr int kFxEditorPower = kFilterChainMenu + kFilterChainRoutes;
constexpr int kLfoTargetsAction = kFxEditorPower + 1;
// The band lanes of an FX splitter (components/native/band_lane): lane after lane, kLaneHandles each (shell-mpc/native_fx_bands.h).
namespace fxbands
{
constexpr int kLanes = 3, kCards = 13;
enum Field { Tile = 0, Range = 1, Info = 2, Count = 3, Open = 4, Add = 5, AddAvail = 6, Select = 7, Power = Select + kCards, kLaneHandles = Power + kCards };
constexpr int kHandles = kLanes * kLaneHandles;
}
constexpr int kFxBandLanes = kLfoTargetsAction + 1;
// The host choices of the LFO (native_lfo_pick.h): the SOURCE of a point modulation, ADD SOURCE and ADD TARGET (GROUP and one TARGET list per group); appended after the band lanes.
constexpr int kLfoPick = kFxBandLanes + fxbands::kHandles;
constexpr int kLfoPickHandles = 44;
// Appended 2026-11-28 (ng/modosc): read-only dynamic text lines of the Mod page (native_text.h) and the twelve notes of the transpose snap (cells bound by osc_ui.h publishNativeNoteMask).
constexpr int kNativeText = kLfoPick + kLfoPickHandles;
constexpr int kNativeTextLines = nativetext::kLegacyLines;
constexpr int kNoteMask = kNativeText + kNativeTextLines;
constexpr int kNoteMaskHandles = 13;   // 12 notes (bit 0 = C .. bit 11 = B) and the gate (1 while the mask is on the page)
constexpr bool isLfoPickOffset (int offset) noexcept { return offset >= kLfoPick && offset < kNativeText; }
constexpr bool isFxBandsOffset (int offset) noexcept { return offset >= kFxBandLanes && offset < kNativeText; }
// Appended 2026-11-28 (ng/drawvmm): read-only text lines of the Macros tab (nativetext::MacroLine: the names of the eight cards, the title, the count and the empty hint of the targets page) and the gate of its sub pages
// (exactly 0 on the macro cards page, exactly 1 while the targets, the add-target list or the rename keyboard is open: the native cards and texts of the base page are gated by it).
constexpr int kMacroText = kNoteMask + kNoteMaskHandles;
constexpr int kMacroTextLines = 11;
constexpr int kMacroSubpage = kMacroText + kMacroTextLines;
constexpr bool isMacroTextOffset (int offset) noexcept { return offset >= kMacroText && offset < kMacroSubpage; }
// Appended 2026-11-28 (ng/drawlfomod): the further text lines (nativetext::kLegacyLines ..): the texts the pages used to draw themselves; the handle of line `line` is nativeTextHandle (line).
constexpr int kDrawText = kMacroSubpage + 1;
// Appended 2026-11-28 (ng/kbd): the native text keyboard (components/native/keyboard, shell-mpc/native_text_entry.h): the context (0 closed, 1..8 the name of macro 1..8, 9 the name of a new LFO shape, 10 the new
// name of a saved one; the host shows its display string, the title, while the keyboard is open), the key code the skin buttons write (0 idle .. 99, ResetOnGestureEnd) and the text shown by a Label (its display string).
constexpr int kTextEdit = kDrawText + nativetext::kDrawLines;
constexpr int kTextEditContext = kTextEdit, kTextEditKey = kTextEdit + 1, kTextEditText = kTextEdit + 2;
constexpr int kTextEditContexts = 11, kTextEditKeys = 100;
// Appended 2026-11-28 (ng/keyline): the presence gates of text lines that own a native cell (the keyline under a title): exactly 0 while the line is empty, exactly 1 while it has text. The skin gates the cell
// with IndexedEnabling/1/2/Parameter <gate>; the value of the text line itself is a changing fraction in (0, 1], which NonZero accepts for any text, and is not a gate.
constexpr int kTextGate = kTextEdit + 3;
constexpr int kTextGates = 2;   // 0: nativetext::TargetsTitle (Targets / Modulations keyline), 1: nativetext::OscDetailTitle (the oscillator detail keyline)
constexpr int textGateLine (int gate) noexcept { return gate == 0 ? nativetext::TargetsTitle : nativetext::OscDetailTitle; }
// Appended 2026-11-28 (play list): "Play List", the code of the Play page's own paged list the skin radio Buttons open (native_choice_list.h: 0 none, 1 source, 2 LFO/RND, 3 noise sound, 4 LFO shape, 5 LFO division,
// 6 standard LFO, 7 oscillator selector, 8 envelope selector, 9 oscillator type, 10 route, 11 and 12 reserved (were the Sub wave and the Sub octave), 13 LFO style, 14 LFO sync, 15 LFO retrig); stepped integer 0 .. 15, written by the host, never stored (getParameter is always 0). Host index 2719 + offset = Parameter 3902 (the text gates end at 3901).
constexpr int kPlayList = kTextGate + kTextGates;
constexpr int kPlayListLastCode = 15;   // == choicelist::ChoiceList::kLastPlayCode (native_choice_list.h; checked in synthyboy_mpc.cpp)
static_assert (kPlayList == 3870 - 2687, "Play List is Parameter 3870 in skin/defs_play.json");
// Appended 2026-11-28 (choice lists): "Choice List Open" (read-only gate of the list modal: exactly 1 while a choice list is open, else 0) and the openers "Choice List 0" .. (one per slot of
// choicelist::kSlotHandles; a skin Button writes 1 through ResetOnGestureEnd, never stored, getParameter is always 0). native_choice_list.h holds the table and the plain-data model.
constexpr int kChoiceListOpen = kPlayList + 1;
constexpr int kChoiceList = kChoiceListOpen + 1;
constexpr int kChoiceListSlots = choicelist::kFirstBlockSlots;
static_assert (kChoiceListOpen == choicelist::kOpenParameter - 2687, "Choice List Open is Parameter 3871 in the skin (IndexedEnabling of nativeListModal)");
static_assert (kChoiceList == choicelist::kFirstSlotParameter - 2687, "Choice List 0 is Parameter 3872 in the skin (the ListOpen handle of every opener)");
// Appended 2026-11-28 (two-level list state): exact 0/1 facts of the open native list page (row arrows 0..6, deeper level, previous/next page).
namespace liststate
{
// The flags are read from ONE 32 bit set (bit = the position below): bits 0 .. 9 are the host block kListState, bits 10 .. 16 the current flags of rows 1 .. 7 (kListCurrent),
// bits 17 .. 20 the appended tail kListMore: the current flags of rows 8 and 9, then the arrows of rows 8 and 9 (nine rows a page, owner 2026-12-01), bits 21, 22 the tail kListLate: the current flag and the arrow of
// row 10 (ten rows a page; the host indices of the older cells never move).
constexpr int kRowArrow = 0;                            // 0 .. modboard::kBaseRows - 1 (Parameter 3985 .. 3991): 1 when row opens a deeper level, else 0 (rows 8, 9, 10: kMoreBits / kLateBits, see arrowBit)
constexpr int kDeeperLevel = modboard::kBaseRows;       // 7 (Parameter 3992): 1 when on a deeper level (header shows the back arrow), else 0
constexpr int kHasPrev = kDeeperLevel + 1;              // 8 (Parameter 3993): 1 when there is a previous page, else 0
constexpr int kHasNext = kHasPrev + 1;                  // 9 (Parameter 3994): 1 when there is a next page, else 0
constexpr int kHandles = kHasNext + 1;                  // 10
constexpr int kMoreBits = kHandles + modboard::kBaseRows;   // 17: first bit of the appended tail
constexpr int kMoreHandles = 2 * modboard::kMidRows;        // 4: current 8, 9, arrow 8, 9
constexpr int kLateBits = kMoreBits + kMoreHandles;         // 21: first bit of the second appended tail
constexpr int kLateHandles = 2 * modboard::kLateRows;       // 2: current 10, arrow 10
constexpr int arrowBit (int row) noexcept
{
    if (row < modboard::kBaseRows) return kRowArrow + row;
    if (row < modboard::kNineRows) return kMoreBits + modboard::kMidRows + (row - modboard::kBaseRows);
    return kLateBits + 2 * (row - modboard::kNineRows) + 1;
}
constexpr int currentBit (int row) noexcept
{
    if (row < modboard::kBaseRows) return kHandles + row;
    if (row < modboard::kNineRows) return kMoreBits + (row - modboard::kBaseRows);
    return kLateBits + 2 * (row - modboard::kNineRows);
}
static_assert (kLateBits + kLateHandles <= 32, "the list flags are read from one 32 bit set");
// Guard between ListOpen write and host blurring the primary FB for MenuOverlay (docs/dsp-knowledge/mpc-display.md: ~7.5x max 198.4 ms host commit gap).
constexpr double kPopupOpenGuardMs = 1500.0;

struct State
{
    bool active = false;
    bool deeperLevel = false;
    bool hasPrev = false;
    bool hasNext = false;
    std::array<bool, modboard::kListRows> rowOpensLevel {};
    std::array<bool, modboard::kListRows> rowCurrent {};
};

inline void copyRowName (char* out, size_t cap, const char* text) noexcept
{
    if (out == nullptr || cap == 0)
        return;
    std::snprintf (out, cap, "%s", text != nullptr ? text : "");
    const size_t len = std::strlen (out);
    constexpr const char kArrow[] = " \xe2\x96\xb6";
    constexpr size_t kArrowLen = sizeof (kArrow) - 1;
    if (len >= kArrowLen && std::memcmp (out + len - kArrowLen, kArrow, kArrowLen) == 0)
        out[len - kArrowLen] = '\0';
}
}
constexpr int kListState = kChoiceList + kChoiceListSlots;
// Further choice-list openers appended after liststate (Parameter 3995 .. 4044) so Parameter 3985 .. 3994 never renumber.
constexpr int kChoiceListTail = kListState + liststate::kHandles;
constexpr int kChoiceListTailSlots = choicelist::kTailBlockSlots;
static_assert (kChoiceListTail == choicelist::kTailSlotParameter - 2687, "Choice List tail starts at Parameter 3995 in the skin");
// Appended 2026-11-29 (popup list current choice): exact 0/1 flags per row (Parameter 4045 .. 4051 = rows 1 .. 7), appended after kChoiceListTail so Parameter 3985 .. 4044 never renumber.
constexpr int kListCurrent = kChoiceListTail + kChoiceListTailSlots;
static_assert (kListCurrent == 4045 - 2687, "List Row Current flags start at Parameter 4045 in the skin");
// Appended 2026-12-01 (nine rows a page): the further rows keep every older index in place. kListMore (Parameter 4052 .. 4055): current flags of rows 8, 9, then the arrow flags of rows 8, 9;
// kModBoardMore (Parameter 4056 .. 4061): the choice cells of rows 8, 9, then their gates, then the choice cell and the gate of row 10. Twelve new skin-bindable indices, Parameter 4052 .. 4063 (the engine tail moved up by twelve, to 4064).
// Appended 2026-12-01 (ten rows a page): kListLate (Parameter 4062, 4063): the current flag and the arrow flag of row 10 (the engine tail moves up by four more, to 4064).
constexpr int kListMore = kListCurrent + modboard::kBaseRows;
constexpr int kModBoardMore = kListMore + liststate::kMoreHandles;
constexpr int kListLate = kModBoardMore + modboard::kExtraHandles;
constexpr int kOscDetailExtraMenus = kListLate + liststate::kLateHandles;
constexpr int kOscDetailExtraMenuCount = 5;
constexpr int kChoiceListLate = kOscDetailExtraMenus + kOscDetailExtraMenuCount;
constexpr int kChoiceListLateSlots = choicelist::kSlots - kChoiceListSlots - kChoiceListTailSlots;
// Appended 2026-12-02 (T-052, Mod matrix live modulation dot): seven read-only 0/1 handles (Parameter 4074 .. 4080 = rows 1 .. 7), one passive 16 px Indicator per matrix row.
// Appended 2026-12-02 (T-058, Play LFO RETRIG): Parameter 4081 = sync_type of the compact Play LFO view; the engine tail moves up by one, to 4082.
// Appended 2026-12-03 (Unified MPC Undo): Parameter 4082 = StateContent revision counter (0..255), automated on final curve/shape edits so physical MPC UNDO/REDO restores StateContent.
constexpr int kModLive = kChoiceListLate + kChoiceListLateSlots;
constexpr int kPlayLfoRetrig = kModLive + mod::kRows;
constexpr int kContentUndoRev = kPlayLfoRetrig + 1;
constexpr int kCount = kContentUndoRev + 1;
static_assert (kModLive == 4074 - 2687 && mod::kRows == 7, "Mod live dots start at Parameter 4074, one per matrix row");
static_assert (kPlayLfoRetrig == 4081 - 2687, "Play LFO Retrig (sync_type) is Parameter 4081 in the skin");
static_assert (kContentUndoRev == 4082 - 2687, "Content Undo Revision is Parameter 4082");
constexpr bool isModLiveOffset (int offset) noexcept { return offset >= kModLive && offset < kPlayLfoRetrig; }
static_assert (kListMore == 4052 - 2687 && kModBoardMore == 4056 - 2687 && kListLate == 4062 - 2687 && kOscDetailExtraMenus == 4064 - 2687, "extra osc detail menus start at Parameter 4064");
static_assert (kChoiceListLate == choicelist::kLateSlotParameter - 2687, "Choice List late block starts at Parameter 4069 in the skin");
static_assert (kCount + 2687 <= 4096, "every skin Parameter N stays below 4096");
constexpr bool isListCurrentOffset (int offset) noexcept { return offset >= kListCurrent && offset < kListMore; }
constexpr bool isListMoreOffset (int offset) noexcept { return offset >= kListMore && offset < kModBoardMore; }
constexpr bool isListLateOffset (int offset) noexcept { return offset >= kListLate && offset < kListLate + liststate::kLateHandles; }
/** The bit of nativeListStateBits that a list-flag offset reads (the block kListState, kListCurrent, kListMore or kListLate), or -1. */
constexpr int listFlagBit (int offset) noexcept
{
    if (offset >= kListState && offset < kChoiceListTail) return offset - kListState;
    if (isListCurrentOffset (offset)) return liststate::kHandles + (offset - kListCurrent);
    if (isListMoreOffset (offset)) return liststate::kMoreBits + (offset - kListMore);
    if (isListLateOffset (offset)) return liststate::kLateBits + (offset - kListLate);
    return -1;
}
/** The host offset of the current-choice flag / the deeper-level arrow flag of row `row` (0 .. modboard::kListRows - 1) of a list page. */
/** The host offset of a LOGICAL modboard field (modboard::Field) and its inverse. */
constexpr int modBoardOffset (int field) noexcept
{
    const int slot = modboard::baseSlot (field);
    return slot >= 0 ? kModBoardControl + slot : kModBoardMore + modboard::extraSlot (field);
}
constexpr bool isModBoardControlOffset (int offset) noexcept
{
    return (offset >= kModBoardControl && offset < kMixerStereoBase) || (offset >= kModBoardMore && offset < kListLate);
}
constexpr int modBoardField (int offset) noexcept
{
    return offset < kMixerStereoBase ? modboard::fieldOfBaseSlot (offset - kModBoardControl) : modboard::fieldOfExtraSlot (offset - kModBoardMore);
}
constexpr bool isChoiceListOffset (int offset) noexcept
{
    return (offset >= kChoiceList && offset < kChoiceList + kChoiceListSlots)
        || (offset >= kChoiceListTail && offset < kChoiceListTail + kChoiceListTailSlots)
        || (offset >= kChoiceListLate && offset < kChoiceListLate + kChoiceListLateSlots);
}
constexpr int choiceListSlotOfOffset (int offset) noexcept
{
    if (offset < kChoiceList + kChoiceListSlots) return offset - kChoiceList;
    if (offset < kChoiceListLate) return kChoiceListSlots + (offset - kChoiceListTail);
    return kChoiceListSlots + kChoiceListTailSlots + (offset - kChoiceListLate);
}
constexpr int nativeTextHandle (int line) noexcept { return line < nativetext::kLegacyLines ? kNativeText + line : kDrawText + (line - nativetext::kLegacyLines); }
constexpr bool isDrawTextOffset (int offset) noexcept { return offset >= kDrawText && offset < kTextEdit; }
constexpr bool isTextEditOffset (int offset) noexcept { return offset >= kTextEdit && offset < kTextGate; }
constexpr bool isTextGateOffset (int offset) noexcept { return offset >= kTextGate && offset < kPlayList; }
constexpr int nativeTextLine (int offset) noexcept { return offset < kNoteMask ? offset - kNativeText : nativetext::kLegacyLines + (offset - kDrawText); }
constexpr bool isNativeTextOffset (int offset) noexcept { return (offset >= kNativeText && offset < kNoteMask) || isDrawTextOffset (offset); }
constexpr bool isNoteMaskOffset (int offset) noexcept { return offset >= kNoteMask && offset < kNoteMask + kNoteMaskHandles; }
constexpr bool isFilterChainMenu (int offset) noexcept { return offset >= kFilterChainMenu && offset < kFxEditorPower; }
constexpr bool isOscDetailOffset (int offset) noexcept
{
    return (offset >= kOscDetail && offset < kOscDetail + kOscDetailHandles)
        || (offset >= kOscDetailExtraMenus && offset < kOscDetailExtraMenus + kOscDetailExtraMenuCount);
}
constexpr int oscDetailHandle (int offset) noexcept
{
    constexpr int kBaseMenus = 10, kMenusBase = 100;
    return offset >= kOscDetailExtraMenus ? kMenusBase + kBaseMenus + (offset - kOscDetailExtraMenus)
                                          : offset - kOscDetail;
}
constexpr int oscDetailMenuOffset (int menu) noexcept
{
    constexpr int kBaseMenus = 10, kMenusBase = 100;
    return menu < kBaseMenus ? kOscDetail + kMenusBase + menu
                             : kOscDetailExtraMenus + (menu - kBaseMenus);
}
constexpr bool isPzToolbarOffset (int offset) noexcept { return offset >= kPzAction && offset <= kPzAvailability; }
constexpr bool isOscRootLoadOffset (int offset) noexcept { return offset >= kOscRootLoad && offset <= kOscRootLoadView; }
constexpr bool isModTargetsOffset (int offset) noexcept { return offset >= kModTargets && offset < kMacroTarget; }
constexpr bool isMacroTargetOffset (int offset) noexcept { return offset >= kMacroTarget && offset < kMixerControl; }
constexpr bool isMixerControlOffset (int offset) noexcept { return offset >= kMixerControl && offset < kModDetailControl; }
constexpr bool isMixerSoloVisualOffset (int offset) noexcept { return offset >= kMixerSoloVisual && offset < kMixerMuteVisual; }
constexpr bool isMixerMuteVisualOffset (int offset) noexcept { return offset >= kMixerMuteVisual && offset < kModBoardControl; }
constexpr bool isModDetailControlOffset (int offset) noexcept { return offset >= kModDetailControl && offset < kMixerSoloVisual; }
constexpr bool isMixerStereoOffset (int offset) noexcept { return offset >= kMixerStereoBase && offset < kMasterScaleInput; }
namespace pz
{
enum Action { Back = 1, Reset, Remove, Apply };
enum Availability { None, RemoveOnly, Both, ApplyOnly };
}

inline float meterValue (float value) noexcept
{
    return std::isfinite (value) ? std::clamp (value, 0.0f, 1.0f) : 0.0f;
}
}
