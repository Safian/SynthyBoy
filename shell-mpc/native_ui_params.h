// SynthyBoy - the native UI parameters of the skin.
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
#include "native_fx_cpu.h"
#include "native_master_controls.h"
#include "native_mod_controls.h"
#include "native_osc_controls.h"
#include "native_text.h"

namespace synthyboy_mpc::nativeui
{
constexpr int kMixerStrips = 10;
constexpr int kFxValueBase = 0;
constexpr int kFxSlotCount = 10;
constexpr int kFxChoices = 4;
constexpr int kFxKindBase = kFxValueBase + kFxSlotCount;
constexpr int kFxLayout = kFxKindBase + kFxSlotCount;   // no host index; a change of it arms the native paint window (synthyboy_mpc_native_report.inc reportNativeValue)
constexpr int kFxLayoutLast = 2;
constexpr int kFxSlotHidden = 0, kFxSlotUniDial = 1, kFxSlotBiDial = 2, kFxSlotToggle = 3, kFxSlotNumber = 4, kFxSlotKindLast = 4;
constexpr int kFilterModelMenu = kFxLayout + 1;
constexpr int kFilterStyleMenu = kFilterModelMenu + 1;
constexpr int kFilterStyleMode = kFilterStyleMenu + 1;   // hidden, passive label, or selector
constexpr int kFxStyleModels = 29;   // the filter models (native_fx_cells.h checks it; the gate of `Filter Native Edit PZ Curve` in skin/defs_filter.json counts them too)
constexpr int kFxHidden = 0, kFxDial = 1, kFxToggle = 2, kFxFirstDomain = 3;
enum FxDomain
{
    kFxModel, kFxDelayStyle, kFxDistortion, kFxFilterOrder, kFxLowMode, kFxMidMode, kFxHighMode,
    kFxConvolveIr, kFxReverbType, kFxPassMode, kFxMid2Mode,
    kFxStyleBase,
};
constexpr int kFxDomains = kFxStyleBase + kFxStyleModels;
constexpr int kFxBipolar = kFxFirstDomain + kFxDomains;
constexpr int kFxKindLast = kFxBipolar;
constexpr int kLfoBase = kFilterStyleMode + 1;
constexpr int kFilterBase = kLfoBase + lfo::kCount;
constexpr int kFilterValueBase = kFilterBase + 1;   // the slots FilterRouting and FilterStyle have no host index; they are slots of the filter cell bank that filter_ui.h and the model / style domain handles read
constexpr int kFilterIndicatorBase = kFilterValueBase + 28;
constexpr int kOscBase = kFilterIndicatorBase + 1;   // one indicator: the dual-response toggle (native_filter_controls.h kFilterIndicators)
constexpr int kMasterView = kOscBase + osc::kCount;   // no host index: nativeMasterView / nativeMasterSkinPanel gate the Master writes and outputs and the poll reads its value (docs/ui-components/screens/master.md)
constexpr int kModView = kMasterView + 1;
constexpr int kModRows = kModView + 1;
constexpr int kModFields = kModRows + mod::kRows;
constexpr int kEnvView = kModView + mod::kOffsets;
constexpr int kEnvFields = kEnvView + 1;
constexpr int kPlayLfoStandard = kEnvFields + env::kFields;
constexpr int kModNavigation = kPlayLfoStandard + 1;
constexpr int kVoiceSequence = kModNavigation + mod::kNavigation;
constexpr int kVoiceSequenceCount = 3;
constexpr int kOscPower = kVoiceSequence + kVoiceSequenceCount;   // Only the shared A-D header exports a power handle. Noise binds noise.on.
constexpr int kMasterOutput = kOscPower + osc::kLastSource;
constexpr int kOscSettingsView = kMasterOutput + master::kOutputFields;
constexpr int kOscSettings = kOscSettingsView + 1;
constexpr int kOscRoutingBySource = kOscSettings + osc::kSettings;   // one handle per source (offset = source - 1): Osc C and D have no host index (no skin definition)
constexpr int kOscWarp1Enabled = kOscRoutingBySource + osc::kLastSource;
constexpr int kOscAbcSettings = kOscWarp1Enabled + 1;
constexpr int kOscAbcTitle = kOscAbcSettings + osc::kAbcTitle;
constexpr bool isOscAbcSettingOffset (int offset) noexcept { return offset >= kOscAbcSettings && offset < kOscAbcTitle; }
namespace fxheader
{
enum Field
{
    Source,       // 0 -> 3058: selected item (0 empty, 1..32 active)
    Layout,       // 1 -> 3059: 0=Empty, 1=EffectPanel, 2=SplitterLanes (no host index: tests/fx_panel_props_host.cpp pins its value and range, the header reports it in order)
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
    TabCount,     // 16 -> 3074: 0..3 of the five steps 0..4, read-only
    Tab0Label,    // 17 -> 3075: dynamic tab 0 label revision fraction
    Tab1Label,    // 18 -> 3076: dynamic tab 1 label revision fraction
    Choice3,      // 19 -> 3077: panel choice slot 3 (ListOpen 4048)
    Tab2Label,    // 20 -> 3078: dynamic tab 2 label revision fraction
    Title,        // 21 -> 3079: panel title revision fraction
    Notice,       // 22 -> 3080: Convolve missing-content notice revision fraction
    HasNotice,    // 23 -> 3081: exact 0/1 gate for Notice
    BandPath,     // 24 -> 3082: band scope breadcrumb revision fraction
    HasSelection, // 25 -> 3083: exact 0/1 gate (1 when active rack has >= 1 effect)
    ChoiceGate0,  // 26 -> 3084: the look of Choice0: fxheader::ChoiceLook
    ChoiceGate1,  // 27 -> 3085: the look of Choice1: fxheader::ChoiceLook
    ChoiceGate2,  // 28 -> 3086: the look of Choice2: fxheader::ChoiceLook
    ChoiceGate3,  // 29 -> 3087: the look of Choice3: fxheader::ChoiceLook
    kFields
};
/** The look of a choice of the header (the value of `ChoiceGate<i>`): a choice of two states is a text switch, one of three a row of its three names (the texts stand in the skin, so every
    row is a look of its own), a longer one a dropdown, over two places where the row of the next choice stands behind it. */
enum ChoiceLook { NoChoice, Dropdown, Switch, WideDropdown, PlaceRow, BandRow, PeakRow, PassRow, kLastChoiceLook = PassRow };
constexpr int kItems = 32;
constexpr int kHandles = kFields;
constexpr int choiceField (int index) noexcept { return Choice0 + index * 4; }
}
constexpr int kFxHeader = kOscAbcTitle + 1;
constexpr int kLfoEditor = kFxHeader + fxheader::kHandles;
namespace lfoeditor
{
constexpr int kView = 0, kValues = 1, kAvailability = 19, kScale = 29, kHandles = 30;
}
constexpr int kFxChain = kLfoEditor + lfoeditor::kHandles;
constexpr int kFxChainHandles = 35;
constexpr int kLfoDetail = kFxChain + kFxChainHandles;
constexpr int kLfoDetailHandles = 6;
constexpr int kPlayEnvLfo = kLfoDetail + kLfoDetailHandles;
constexpr int kPlayEnvLfoHandles = 6;
constexpr int kPlayOsc = kPlayEnvLfo + kPlayEnvLfoHandles;
constexpr int kPlayOscHandles = 31;
constexpr int kPlayLfoStandardSync = kPlayOsc + kPlayOscHandles;
constexpr int kOscDetail = kPlayLfoStandardSync + 1;
constexpr int kOscDetailHandles = 67;
constexpr int kPzAction = kOscDetail + kOscDetailHandles;
constexpr int kPzSource = kPzAction + 2;
constexpr int kPzAvailability = kPzSource + 1;
constexpr int kOscRootLoad = kPzAvailability + 1;
constexpr int kOscDetailLoadView = kOscRootLoad + 1; // 1 while a detail page offers LOAD
constexpr int kOscRootLoadView = kOscDetailLoadView + 1;
constexpr int kModTargets = kOscRootLoadView + 1;
constexpr int kModTargetsHandles = 36;
constexpr int kMacroTarget = kModTargets + kModTargetsHandles;
constexpr int kMacroTargetCount = synthyboy::kNumMacros;
namespace mixer
{
constexpr int kSolo = 0;
constexpr int kSoloCount = 10;
constexpr int kMute = kSolo + kSoloCount;
constexpr int kMuteCount = 10;
constexpr int kHandles = kMute + kMuteCount;
constexpr int kLastVisualState = 4;
}
constexpr int kMixerControl = kMacroTarget + kMacroTargetCount;   // mixer::kSolo + 9 (the solo of strip 10) has no host index: strip-indexed block, the engine mask bit is the strip
constexpr int kModDetailControl = kMixerControl + mixer::kHandles;
// Read-only Mixer UI presentation handles.
constexpr int kMixerSoloVisual = kModDetailControl + moddetail::kHandles;
constexpr int kMixerMuteVisual = kMixerSoloVisual + kMixerStrips;
constexpr int kModBoardControl = kMixerMuteVisual + kMixerStrips;   // logical fields of the list cell bank (native_mod_controls.h Field) that modBoardField addresses; ListBack and ListGate have no host index
constexpr int kMixerStereoBase = kModBoardControl + modboard::kBaseHandles;
constexpr int kMixerStereoFields = 6; // PeakL, PeakR, HoldL, HoldR, ClipL, ClipR (10 strips each)
constexpr int kMasterScaleInput = kMixerStereoBase + kMixerStereoFields * kMixerStrips;
constexpr int kFilterChainMenu = kMasterScaleInput + 1;
constexpr int kFilterChainRoutes = 3, kFilterChainLastChoice = kFilterChainRoutes - 1;   // the routing only (Parallel, F1 to F2, F2 to F1)
inline constexpr const char* kFilterChainNames[kFilterChainRoutes] = { "Parallel", "F1 to F2", "F2 to F1" };
constexpr int kLfoTargetsAction = kFilterChainMenu + 1;
// The band lanes of an FX splitter (components/native/band_lane): lane after lane, kLaneHandles each (shell-mpc/native_fx_bands.h).
namespace fxbands
{
constexpr int kLanes = 3, kCards = 6;
enum Field { Tile = 0, Range = 1, Info = 2, Count = 3, Open = 4, Add = 5, AddAvail = 6, Select = 7, Bypass = Select + kCards, Icon = Bypass + 1, kLaneHandles = Icon + kCards };
constexpr int kHandles = kLanes * kLaneHandles;
}
constexpr int kFxBandLanes = kLfoTargetsAction + 1;
// The host choices of the LFO (native_lfo_pick.h): the SOURCE of a point modulation, ADD SOURCE and ADD TARGET (GROUP and one TARGET list per group).
constexpr int kLfoPick = kFxBandLanes + fxbands::kHandles;
constexpr int kLfoPickHandles = 40;
// Read-only dynamic text lines of the Mod page (native_text.h) and the twelve notes of the transpose snap (cells bound by osc_ui.h publishNativeNoteMask; while the Tuning page is up and no oscillator mask is, the notes of the Master scale).
constexpr int kNativeText = kLfoPick + kLfoPickHandles;
constexpr int kNativeTextLines = nativetext::kLegacyLines;
constexpr int kNoteMask = kNativeText + kNativeTextLines;
constexpr int kNoteMaskHandles = 13;   // 12 notes (bit 0 = C .. bit 11 = B) and the gate (1 while the mask is on the page)
constexpr bool isLfoPickOffset (int offset) noexcept { return offset >= kLfoPick && offset < kNativeText; }
constexpr bool isFxBandsOffset (int offset) noexcept { return offset >= kFxBandLanes && offset < kLfoPick; }
// Read-only text lines of the Macros tab (nativetext::MacroLine: the names and target counts of the sixteen cards) and the gate of its sub pages
// (exactly 0 on the macro cards page, exactly 1 while the targets, the add-target list or the rename keyboard is open: the native cards and texts of the base page are gated by it).
constexpr int kMacroText = kNoteMask + kNoteMaskHandles;
constexpr int kMacroTextLines = 2 * synthyboy::kNumMacros;
constexpr int kMacroSubpage = kMacroText + kMacroTextLines;
constexpr bool isMacroTextOffset (int offset) noexcept { return offset >= kMacroText && offset < kMacroSubpage; }
// The further text lines (nativetext::kLegacyLines ..): the texts the pages used to draw themselves; the handle of line `line` is nativeTextHandle (line).
constexpr int kDrawText = kMacroSubpage + 1;
// The native text keyboard (components/native/keyboard, shell-mpc/native_text_entry.h): the context (0 closed, 1..16 the name of macro 1..16, 17 the name of a new LFO shape, 18 the new
// name of a saved one; the host shows its display string, the title, while the keyboard is open), the key code the skin buttons write (0 idle .. 99, ResetOnGestureEnd) and the text shown by a Label (its display string).
constexpr int kTextEdit = kDrawText + nativetext::kDrawLines;
constexpr int kTextEditContext = kTextEdit, kTextEditKey = kTextEdit + 1, kTextEditText = kTextEdit + 2;
constexpr int kTextEditContexts = synthyboy::kNumMacros + 3, kTextEditKeys = 100;
// The presence gates of text lines that own a native cell (the keyline under a title): exactly 0 while the line is empty, exactly 1 while it has text. The skin gates the cell
// with IndexedEnabling/1/2/Parameter <gate>; the value of the text line itself is a changing fraction in (0, 1], which is not a gate (NonZero hides nothing on a device: docs/dsp-knowledge/skin-host-behaviour.md).
constexpr int kTextGate = kTextEdit + 3;
constexpr int kTextGates = 11;   // 0: nativetext::TargetsTitle (Targets / Modulations keyline), 1: nativetext::OscDetailTitle (the title of an oscillator detail page), 2: nativetext::ModTitle (the Mod matrix header title),
                                 // 3..6: nativetext::CurveUsed0..3 (NOTE / VELO dot brightness), 7..10: nativetext::CurveUsedAmount0..3 (row visibility)
constexpr int textGateLine (int gate) noexcept
{
    return gate == 0 ? nativetext::TargetsTitle : gate == 1 ? nativetext::OscDetailTitle : gate == 2 ? nativetext::ModTitle
         : gate < 7 ? nativetext::CurveUsed0 + (gate - 3) : nativetext::CurveUsedAmount0 + (gate - 7);
}
// "Choice List Open" (read-only gate of the list modal: exactly 1 while a choice list is open, else 0) and the openers "Choice List 0" .. (one per slot of
// choicelist::kSlotHandles; a skin Button writes 1 through ResetOnGestureEnd, never stored, getParameter is always 0). native_choice_list.h holds the table and the plain-data model.
constexpr int kChoiceListOpen = kTextGate + kTextGates;
constexpr int kChoiceList = kChoiceListOpen + 1;
// Exact 0/1 facts of the open native list page (row arrows 0..6, deeper level, previous/next page).
namespace liststate
{
// The flags are read from ONE 32 bit set (bit = the position below): bits 0 .. 9 are the block kListState, bits 10 .. 16 the current flags of rows 1 .. 7 (kListCurrent),
// bits 17 .. 20 kListMore (the current flags of rows 8 and 9, then their arrows; nine rows a page), bits 21, 22 kListLate (the current flag and the arrow of row 10).
constexpr int kRowArrow = 0;                            // 0 .. modboard::kBaseRows - 1 (kListState + 0 .. 6): 1 when row opens a deeper level, else 0 (rows 8, 9, 10: kMoreBits / kLateBits, see arrowBit)
constexpr int kDeeperLevel = modboard::kBaseRows;       // 7 (kListState + 7): 1 when on a deeper level (header shows the back arrow), else 0
constexpr int kHasPrev = kDeeperLevel + 1;              // 8 (kListState + 8): 1 when there is a previous page, else 0
constexpr int kHasNext = kHasPrev + 1;                  // 9 (kListState + 9): 1 when there is a next page, else 0
constexpr int kHandles = kHasNext + 1;                  // 10
constexpr int kMoreBits = kHandles + modboard::kBaseRows;   // 17: first bit of kListMore
constexpr int kMoreHandles = 2 * modboard::kMidRows;        // 4: current 8, 9, arrow 8, 9
constexpr int kLateBits = kMoreBits + kMoreHandles;         // 21: first bit of kListLate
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
constexpr int kListState = kChoiceList + choicelist::kSlots;
// Exact 0/1 current-choice flags per row (kListCurrent + 0 .. 6 = rows 1 .. 7).
constexpr int kListCurrent = kListState + liststate::kHandles;
// Nine rows a page: kListMore (4 handles) has the current flags of rows 8, 9, then their arrow flags; kModBoardMore (6 handles) the choice cells of rows 8, 9, their gates, then the choice cell and
// the gate of row 10. kListLate (+ 0, 1): the current flag and the arrow flag of row 10.
constexpr int kListMore = kListCurrent + modboard::kBaseRows;
constexpr int kModBoardMore = kListMore + liststate::kMoreHandles;
constexpr int kListLate = kModBoardMore + modboard::kExtraHandles;
// Mod matrix live modulation dot: seven read-only 0/1 handles (kModLive + 0 .. 6 = rows 1 .. 7), one passive 16 px Indicator per matrix row.
// kPlayLfoRetrig = sync_type of the compact Play LFO view. kContentUndoRev = StateContent revision counter (0..255), automated on final curve/shape edits so physical MPC UNDO/REDO restores StateContent.
constexpr int kModLive = kListLate + liststate::kLateHandles;
constexpr int kPlayLfoRetrig = kModLive + mod::kRows;
constexpr int kContentUndoRev = kPlayLfoRetrig + 1;
// FX CPU markers: kFxCpu + 0 .. 7 = the chain tile 0 .. 7 is bypassed by the FX CPU budget, kFxCpu + 8 = the open effect panel's effect is (native_fx_cpu.h); exact 0/1, read-only.
constexpr int kFxCpu = kContentUndoRev + 1;
// Osc wave view: kOscWaveView = the wavetable display view as a two-button radio group (0 = 2D, 1 = STACK; read and write, kept in the chunk-only tab view state),
// kOscWaveViewShown = exact 0/1, the radio group is on screen (the Osc root page shows a wavetable display); read-only.
constexpr int kOscWaveView = kFxCpu + fxcpu::kHandles;
constexpr int kOscWaveViewShown = kOscWaveView + 1;
constexpr int kModSourceAddPosition = kOscWaveViewShown + 1;
constexpr int kOscWarp2Enabled = kModSourceAddPosition + 1;
constexpr int kTargetsRowText = kOscWarp2Enabled + 1;
// Each PZ button has its own binary handle; the per-filter slots at kPzAction are Back.
constexpr int kPzActionExtra = kTargetsRowText + nativetext::kLines - nativetext::TargetsRow0;
constexpr int kPzActionSlots = 8;
constexpr int kFilterDualAvailable = kPzActionExtra + kPzActionSlots - 2;
// The selected Play source shares the route, type and source lists. Dials and power bind to engine parameters.
constexpr int kPlayOscRoute = kFilterDualAvailable + 1;
constexpr int kPlayOscType = kPlayOscRoute + 1;
constexpr int kPlayOscSource = kPlayOscType + 1;
// Voice sequence: kVoiceShownRow + r is row r of the selected step. It reads, writes and shows the engine parameter of that cell; a write is reported to the host on the engine parameter.
constexpr int kVoiceShownRows = 6;
constexpr int kVoiceShownRow = kPlayOscSource + 1;
// Filter OUT is read-only. The model family selects the ordinary, comb or formant control layout.
constexpr int kFilterOut = kVoiceShownRow + kVoiceShownRows;
constexpr int kFilterOutCount = 5;
constexpr int kFilterFamily = kFilterOut + kFilterOutCount;
constexpr int kOscPositionPolarity = kFilterFamily + 1;
// The ARP / SEQ page (native_seq_editor.h): the values a write reaches, then what only the plugin writes.
namespace seqeditor
{
constexpr int kButtons = 16;   // the steps of a page
constexpr int kValues = 0, kView = 9 + kButtons, kPreviousOn = kView + 1, kNextOn = kView + 2, kPageText = kView + 3, kStepCountText = kView + 4;
constexpr int kExtra = kStepCountText + 1, kHandles = kExtra + 6;   // the values of the FEEL tab and SETUP, writable again
constexpr int kViewLast = 11;   // one more than the last view: a gate never ends on the top step of its handle
}
constexpr int kSeqEditor = kOscPositionPolarity + 1;
// What applies to the slot, one read-only flag per bit of modmodel::Detail::Applies (auxiliary source, stereo, CURVE, auxiliary CURVE); the gates of its cells.
constexpr int kModDetailApplies = kSeqEditor + seqeditor::kHandles, kModDetailAppliesCount = 4;
/** Not 0 while the four Q banks do not stand on the fixed areas of the tab (`qlinkBoundsData`): the skin takes the Q frame of the host off. The host looks at that when the visible cells change and leaves the lines
    of the frame on the page, so in step 2 an empty layer over the tab comes for one tick, and in step 3 it goes: the host draws the page again. */
constexpr int kQFrameOff = kModDetailApplies + kModDetailAppliesCount, kQFrameStageLast = 3;
/** The controls the engine leaves out in some states (overlay/ignored_controls.h has the rules): 1 while the value of the control does nothing. The skin then shows the control dimmed in its place, without touch, focus
    and data wheel (components/native/ignored); the knob of a Q bank that would turn it is empty. */
namespace ignored
{
enum Control
{
    OscPosition, OscDetune, OscBlend, OscWarp1Amount, OscWarp1Var, OscWarp2Amount, OscWarp2Var,
    OscDensity, OscLength, OscLengthRand, OscOffset, OscPitch, OscDirection, OscPanRand, OscLevelRand,
    NoiseKeyTrack, NoiseBlend, NoiseStart, NoiseLoop,
    MixFilter1Level, MixFilter1Pan, MixFilter1Out, MixFilter2Level, MixFilter2Pan, MixFilter2Out,
    FilterCutoff, FilterReso, FilterDrive, FilterMix, FilterTrack, FilterVar, FilterBlend, FilterClean,
    LfoMono, LfoHost, RndSmooth,
    EnvRetrig, CurveLegato, CurveCurve,
    FxSlot0, FxSlot1, FxSlot2, FxSlot3, FxSlot4, FxSlot5, FxSlot6, FxSlot7, FxSlot8, FxSlot9, FxChoice0, FxChoice1, FxChoice2, FxChoice3,
    ArpStart,
    TuningKey, TuningInput, TuningYBipolar,
    MasterPhase, MasterSpread,
    VoiceValue, VoiceRandPan, VoiceRandDetune, VoiceRandCutoff, VoiceTargetA, VoiceTargetB, VoiceTargetC, VoiceTargetD, VoiceTargetNoise,
    ModRoute,   // the slot detail: every control of a route that is off, except SOURCE, TARGET and ROUTE
    ArpRetrig, ArpBeatRetrig, ArpChord, ArpFold, ArpFoldKey, ArpWrap, ArpVelTime, ArpVelTarget,
    ArpNote,    // what belongs to the notes of the selected step, while it has none
    ArpStrum, ArpStrumRandom,
    ArpSwingDivision,
    FxBandBypass,
    PlayLfoRate,   // KEY timing: the note sets the rate
    LfoSwing, FilterEnv1, FilterRouting, ArpShift,
    PointPrevious, PointNext,   // the steppers of POINT (curve page, LFO shape editor) at the first and the last point
    MixDirect,   // DIRECT (Mixer) while nothing is routed to Direct Out
    kControls
};
}
constexpr int kIgnored = kQFrameOff + 1;
/** The openers of the lists a page owns (the slot lists have theirs in native_choice_list.h): a write of 1 opens the list, the handle always reads 0. The first kPlayCodes are the lists of the Play page in the order of
    choicelist::ChoiceList::PlayCode. The field that shows the value is the other half of the cell (stepperOf). */
namespace screenlist
{
constexpr int kPlayCodes = 9, kRows = mod::kRows;
enum Opener { Play, OscSource = Play + kPlayCodes, DetailSource, DetailTarget, DetailAux, RowSource, RowTarget = RowSource + kRows, kOpeners = RowTarget + kRows };
/** The fields without a value of their own that the data wheel steps: the openers from OscSource on. */
constexpr int kSteppers = kOpeners - OscSource;
constexpr float kRest = 0.5f, kStep = 0.01f;   // a stepper reads kRest: a write above the last value is one step forward, below it one step back
}
constexpr int kScreenOpener = kIgnored + ignored::kControls;
/** The buttons that write one fixed value of a handle several buttons share, one 0/1 handle each: a press of the wheel on the button (`Toggle Switch`) carries no value. The shell turns the press into the value
    the shared handle takes (kValues), so the pages read one handle. */
namespace actionbutton
{
enum Button { CurveInit, CurveUndo, CurveDelete, CurveTargets, FilterDual, FilterPz, NextTargetPage, FirstSource };
/** The sources on the board of the Mod page (the numbers of the engine's source table), in the order of their buttons. */
inline constexpr int kSources[] = { 1, 2, 3, 7, 8, 9, 10, 19, 20, 21, 22, 27, 23, 25, 24, 26, 55 };
constexpr int kSourceButtons = static_cast<int> (sizeof (kSources) / sizeof (kSources[0]));
/** The steppers beside POINT on the curve page and in the LFO shape editor. */
constexpr int kPointPrevious = FirstSource + kSourceButtons, kPointNext = kPointPrevious + 1;
constexpr int kButtons = kPointNext + 1;
}
constexpr int kActionButton = kScreenOpener + screenlist::kOpeners;
/** The panel of the Noise tab (osc::SettingsNoise or osc::SettingsNoiseSample on the scale of kOscSettingsView). It follows the parameter and is right whatever page is open, so the host paints the tab whole. */
constexpr int kOscNoiseView = kActionButton + actionbutton::kButtons;
/** The views kFilterBase and the LFO layout handle do not share: NOTE / VELO (the view numbers 3 and 4 of the filter bank) and the layouts of RND (4 .. 6). Each keeps its last value while another page is open. */
constexpr int kCurveView = kOscNoiseView + 1, kRndLayout = kCurveView + 1;
constexpr int kCount = kRndLayout + 1;
constexpr bool isOwnViewOffset (int offset) noexcept { return offset >= kOscNoiseView && offset < kCount; }
constexpr bool isActionButtonOffset (int offset) noexcept { return offset >= kActionButton && offset < kActionButton + actionbutton::kButtons; }
constexpr bool isScreenOpenerOffset (int offset) noexcept { return offset >= kScreenOpener && offset < kScreenOpener + screenlist::kOpeners; }
/** The field that shows the value of opener `opener` and takes the data wheel (its Data handle), -1 for a list of the Play page. */
constexpr int stepperOffset (int opener) noexcept
{
    namespace s = screenlist;
    if (opener == s::OscSource) return kOscAbcSettings + osc::AbcSource;
    if (opener >= s::DetailSource && opener <= s::DetailAux) return kModDetailControl + moddetail::Source + opener - s::DetailSource;
    if (opener >= s::RowTarget && opener < s::kOpeners) return kModNavigation + mod::navigationField (opener - s::RowTarget, mod::OpenDestination);
    if (opener >= s::RowSource && opener < s::RowTarget) return kModNavigation + mod::navigationField (opener - s::RowSource, mod::OpenSource);
    return -1;
}
/** The opener whose field `offset` is, -1 when the handle is no such field. */
constexpr int stepperOf (int offset) noexcept
{
    for (int opener = screenlist::OscSource; opener < screenlist::kOpeners; ++opener)
        if (stepperOffset (opener) == offset)
            return opener;
    return -1;
}
constexpr bool isIgnoredOffset (int offset) noexcept { return offset >= kIgnored && offset < kIgnored + ignored::kControls; }
constexpr bool isModDetailAppliesOffset (int offset) noexcept { return offset >= kModDetailApplies && offset < kQFrameOff; }
constexpr bool isSeqEditorOffset (int offset) noexcept { return offset >= kSeqEditor && offset < kModDetailApplies; }
constexpr bool isFilterOut (int offset) noexcept { return offset >= kFilterOut && offset < kFilterFamily; }
constexpr bool isVoiceShownOffset (int offset) noexcept { return offset >= kVoiceShownRow && offset < kFilterOut; }
constexpr int pzActionOffset (int slot) noexcept { return slot < 2 ? kPzAction + slot : kPzActionExtra + slot - 2; }
/** The handle the host knows for a PZ toolbar button: the one of Filter 1 stands for the filter whose PZ curve is open (the host list has no Filter 2 entries). */
constexpr int pzToolbarOffset (int slot) noexcept { return pzActionOffset (slot & ~1); }
constexpr int pzActionSlot (int offset) noexcept
{
    if (offset >= kPzAction && offset < kPzSource)
        return offset - kPzAction;
    return offset >= kPzActionExtra && offset < kFilterDualAvailable ? offset - kPzActionExtra + 2 : -1;
}
constexpr bool isOscWarpEnabledOffset (int offset) noexcept { return offset == kOscWarp1Enabled || offset == kOscWarp2Enabled; }
constexpr bool isFxCpuOffset (int offset) noexcept { return offset >= kFxCpu && offset < kFxCpu + fxcpu::kHandles; }
constexpr bool isModLiveOffset (int offset) noexcept { return offset >= kModLive && offset < kPlayLfoRetrig; }
constexpr bool isListCurrentOffset (int offset) noexcept { return offset >= kListCurrent && offset < kListMore; }
constexpr bool isListMoreOffset (int offset) noexcept { return offset >= kListMore && offset < kModBoardMore; }
constexpr bool isListLateOffset (int offset) noexcept { return offset >= kListLate && offset < kListLate + liststate::kLateHandles; }
/** The bit of nativeListStateBits that a list-flag offset reads (the block kListState, kListCurrent, kListMore or kListLate), or -1. */
constexpr int listFlagBit (int offset) noexcept
{
    if (offset >= kListState && offset < kListCurrent) return offset - kListState;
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
constexpr bool isChoiceListOffset (int offset) noexcept { return offset >= kChoiceList && offset < kListState; }
constexpr int choiceListSlotOfOffset (int offset) noexcept { return offset - kChoiceList; }
constexpr int nativeTextHandle (int line) noexcept { return line >= nativetext::TargetsRow0 ? kTargetsRowText + line - nativetext::TargetsRow0 : line < nativetext::kLegacyLines ? kNativeText + line : kDrawText + (line - nativetext::kLegacyLines); }
constexpr bool isDrawTextOffset (int offset) noexcept { return offset >= kDrawText && offset < kTextEdit; }
constexpr bool isTextEditOffset (int offset) noexcept { return offset >= kTextEdit && offset < kTextGate; }
constexpr bool isTextGateOffset (int offset) noexcept { return offset >= kTextGate && offset < kChoiceListOpen; }
constexpr int nativeTextLine (int offset) noexcept { return offset >= kTargetsRowText ? nativetext::TargetsRow0 + offset - kTargetsRowText : offset < kNoteMask ? offset - kNativeText : nativetext::kLegacyLines + (offset - kDrawText); }
constexpr bool isNativeTextOffset (int offset) noexcept { return (offset >= kNativeText && offset < kNoteMask) || isDrawTextOffset (offset) || (offset >= kTargetsRowText && offset < kPzActionExtra); }
constexpr bool isNoteMaskOffset (int offset) noexcept { return offset >= kNoteMask && offset < kNoteMask + kNoteMaskHandles; }
constexpr bool isFilterChainMenu (int offset) noexcept { return offset == kFilterChainMenu; }
constexpr bool isOscDetailOffset (int offset) noexcept { return offset >= kOscDetail && offset < kOscDetail + kOscDetailHandles; }
constexpr bool isPzToolbarOffset (int offset) noexcept { return pzActionSlot (offset) >= 0 || offset == kPzSource || offset == kPzAvailability; }
constexpr bool isOscDetailPresentationOffset (int offset) noexcept { return offset >= kOscRootLoad && offset <= kOscRootLoadView; }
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

// Who takes a host write of a native UI handle (synthyboy_mpc_param_write.inc): every offset of the bank belongs to exactly one range below, and a range names the writer (the handler of the shell)
// that answers it. The ranges are the blocks declared above, in offset order, and tile [0, kCount) without a gap or an overlap (checked at compile time and by native_param_dispatch_host).
// Ignored: the handles only the plugin writes (its facts, texts, gates, presentation and read-only flags): a host write changes nothing.
enum class Writer : int
{
    Ignored, FxValue, LfoBase, FilterBase, OscBase, ModEditor, EnvEditor, ModNavigation, VoiceSequence, OscPower, MasterOutput, OscSettings, OscRouting, FxHeader, LfoEditor,
    FxChain, LfoDetail, PlayEnvLfo, PlayOsc, OscDetail, PzToolbar, OscDetailPresentation, ModTargets, MacroTarget, MixerControl, ModDetailControl, ModBoardControl,
    MasterScaleInput, FilterChainMenu, LfoTargetsAction, FxBands, LfoPick, NoteMask, TextKey, ChoiceListOpener, ContentUndoRev, OscWaveView, VoiceShown, SeqEditor,
    ScreenOpener, ActionButton,
    kCount
};
struct WriteRange
{
    int first;   // the first offset of the range
    int last;    // one past the last offset
    Writer writer;
};
inline constexpr WriteRange kWriteRanges[] =
{
    { kFxValueBase, kLfoBase, Writer::FxValue },
    { kLfoBase, kFilterBase, Writer::LfoBase },
    { kFilterBase, kOscBase, Writer::FilterBase },
    { kOscBase, kMasterView, Writer::OscBase },
    { kMasterView, kModView, Writer::Ignored },
    { kModView, kEnvView, Writer::ModEditor },
    { kEnvView, kPlayLfoStandard, Writer::EnvEditor },
    { kPlayLfoStandard, kModNavigation, Writer::Ignored },
    { kModNavigation, kVoiceSequence, Writer::ModNavigation },
    { kVoiceSequence, kOscPower, Writer::VoiceSequence },
    { kOscPower, kMasterOutput, Writer::OscPower },
    { kMasterOutput, kOscSettingsView, Writer::MasterOutput },
    { kOscSettingsView, kOscSettings, Writer::Ignored },
    { kOscSettings, kOscRoutingBySource, Writer::OscSettings },
    { kOscRoutingBySource, kOscWarp1Enabled, Writer::OscRouting },
    { kOscWarp1Enabled, kOscAbcSettings, Writer::Ignored },
    { kOscAbcSettings, kOscAbcTitle, Writer::OscSettings },
    { kOscAbcTitle, kFxHeader, Writer::Ignored },
    { kFxHeader, kLfoEditor, Writer::FxHeader },
    { kLfoEditor, kFxChain, Writer::LfoEditor },
    { kFxChain, kLfoDetail, Writer::FxChain },
    { kLfoDetail, kPlayEnvLfo, Writer::LfoDetail },
    { kPlayEnvLfo, kPlayOsc, Writer::PlayEnvLfo },
    { kPlayOsc, kPlayLfoStandardSync, Writer::PlayOsc },
    { kPlayLfoStandardSync, kOscDetail, Writer::PlayEnvLfo },
    { kOscDetail, kPzAction, Writer::OscDetail },
    { kPzAction, kOscRootLoad, Writer::PzToolbar },
    { kOscRootLoad, kOscRootLoadView + 1, Writer::OscDetailPresentation },
    { kModTargets, kMacroTarget, Writer::ModTargets },
    { kMacroTarget, kMixerControl, Writer::MacroTarget },
    { kMixerControl, kModDetailControl, Writer::MixerControl },
    { kModDetailControl, kMixerSoloVisual, Writer::ModDetailControl },
    { kMixerSoloVisual, kModBoardControl, Writer::Ignored },
    { kModBoardControl, kMixerStereoBase, Writer::ModBoardControl },
    { kMixerStereoBase, kMasterScaleInput, Writer::Ignored },
    { kMasterScaleInput, kFilterChainMenu, Writer::MasterScaleInput },
    { kFilterChainMenu, kFilterChainMenu + 1, Writer::FilterChainMenu },
    { kLfoTargetsAction, kFxBandLanes, Writer::LfoTargetsAction },
    { kFxBandLanes, kLfoPick, Writer::FxBands },
    { kLfoPick, kNativeText, Writer::LfoPick },
    { kNativeText, kNoteMask, Writer::Ignored },
    { kNoteMask, kNoteMask + kNoteMaskHandles, Writer::NoteMask },
    { kMacroText, kTextEditKey, Writer::Ignored },
    { kTextEditKey, kTextEditKey + 1, Writer::TextKey },
    { kTextEditKey + 1, kChoiceList, Writer::Ignored },
    { kChoiceList, kListState, Writer::ChoiceListOpener },
    { kListState, kModBoardMore, Writer::Ignored },
    { kModBoardMore, kListLate, Writer::ModBoardControl },
    { kListLate, kModLive, Writer::Ignored },
    { kModLive, kPlayLfoRetrig, Writer::Ignored },
    { kPlayLfoRetrig, kContentUndoRev, Writer::PlayEnvLfo },
    { kContentUndoRev, kFxCpu, Writer::ContentUndoRev },
    { kFxCpu, kOscWaveView, Writer::Ignored },
    { kOscWaveView, kOscWaveViewShown, Writer::OscWaveView },
    { kOscWaveViewShown, kPzActionExtra, Writer::Ignored },
    { kPzActionExtra, kPlayOscRoute, Writer::PzToolbar },
    { kPlayOscRoute, kVoiceShownRow, Writer::PlayOsc },
    { kVoiceShownRow, kFilterOut, Writer::VoiceShown },
    { kFilterOut, kSeqEditor, Writer::Ignored },
    { kSeqEditor, kSeqEditor + seqeditor::kView, Writer::SeqEditor },
    { kSeqEditor + seqeditor::kView, kSeqEditor + seqeditor::kExtra, Writer::Ignored },
    { kSeqEditor + seqeditor::kExtra, kModDetailApplies, Writer::SeqEditor },
    { kModDetailApplies, kScreenOpener, Writer::Ignored },
    { kScreenOpener, kActionButton, Writer::ScreenOpener },
    { kActionButton, kOscNoiseView, Writer::ActionButton },
    { kOscNoiseView, kCount, Writer::Ignored },
};
inline constexpr int kWriteRangeCount = static_cast<int> (sizeof (kWriteRanges) / sizeof (kWriteRanges[0]));
constexpr bool writeRangesTile() noexcept
{
    int next = 0;
    for (const WriteRange& range : kWriteRanges)
    {
        if (range.first != next || range.last <= range.first)
            return false;
        next = range.last;
    }
    return next == kCount;
}
static_assert (writeRangesTile(), "the write ranges tile the native UI bank in offset order");
/** The writer of the handle at `offset` (Ignored outside the bank). */
constexpr Writer writerOf (int offset) noexcept
{
    if (offset < 0 || offset >= kCount)
        return Writer::Ignored;
    int low = 0, high = kWriteRangeCount;   // the last range that starts at or before offset
    while (high - low > 1)
    {
        const int mid = (low + high) / 2;
        if (kWriteRanges[mid].first <= offset)
            low = mid;
        else
            high = mid;
    }
    return kWriteRanges[low].writer;
}
}
