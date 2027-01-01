// SynthyBoy - MPC plugin-drawn layer: the TABLES of the effect pages (FxLayout). ONE mechanism for every effect the FX page can show: for each of the 13 effect types of the pool (kFxTypeChorus .. kFxTypeConvolve) and for
// the three splitters (kKindSplitterLh / Lmh / Ms, fixed modules without a type of the pool) a table of its controls in the standard rows of four cells. A ROW is one block of the effect and ONE Q group (in reading
// order: the rows of the page on Q 1 .. 16). A control is named by its KEY ("chorus.rate": a schema row of the type, or a parameter), so the name, the range, the unit and the choices have one source; the table says only
// where it stands and when it is live.
//
// THE RULE (one, for every effect): every control has a condition (a parameter of the same effect and the values of it the control does something under: `Live`; none = always).
//   1. A cell can hold TWO controls that exclude each other (a free rate and a division of the tempo, COMB OFFSET / FORMANT X ...): the cell shows the one that is live, the other is not on the page.
//   2. A control that is not live is ALWAYS HIDDEN (bold cut, never dim): the live controls of a row stand together from the left (its Q group has fewer members), a row with nothing live is gone and the rows
//      below move up.
// FUNCTIONAL PANELS: panelsOf(kind) assigns every row to one named panel.
// Small effects show all rows together; larger effects group related parameters
// into two or three explicit tabs. Conditional rows compact within their panel.
// The display keeps its own renderer and yields space only for a dense panel.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "choice_names.h"
#include "synthyboy/filters/filter_types.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace ui { namespace fxl {

/** The pages of the effects: kind 1 .. 13 is a type of the pool (synthyboy::FxInstanceType), then the three splitters (splitter index 0 .. 2 of the racks). */
constexpr int kKindSplitterLh = synthyboy::kNumFxInstanceTypes, kKindSplitterLmh = kKindSplitterLh + 1, kKindSplitterMs = kKindSplitterLh + 2;
constexpr int kNumKinds = kKindSplitterMs + 1;
constexpr int kMaxRows = 8;
constexpr int kMaxPanels = 3, kPanelChoices = 4, kPanelSlots = 10;

/** The condition a control is live under: the parameter `key` (of the same effect) rounds to one of the values whose bit is set in `modes`; key == nullptr: always live. */
struct Live
{
    const char* key = nullptr;
    uint32_t modes = 0;
    const char* key2 = nullptr;   // an optional second condition (both must hold): the second time of the Delay is live in the sync AND in a style that has a second time
    uint32_t modes2 = 0;
    using Predicate = bool (*) (int, int) noexcept;
    Predicate predicate = nullptr;  // model and style combinations that cannot be represented by independent masks
    bool always() const noexcept { return key == nullptr; }
    static bool in (uint32_t set, float plainValue) noexcept
    {
        const long v = std::lround (plainValue);
        return v >= 0 && v < 32 && ((set >> v) & 1u) != 0;
    }
    bool holds (float first, float second) const noexcept
    {
        if (predicate)
            return predicate (static_cast<int> (std::lround (first)), static_cast<int> (std::lround (second)));
        return in (modes, first) && (! key2 || in (modes2, second));
    }
};

/** One control of a cell: its engine key, when it is live, and a label where the one of the engine would not read well (nullptr: derived from the engine's name). */
struct Alt
{
    const char* key = nullptr;
    Live live;
    const char* name = nullptr;
};
/** A cell: one control, or two that exclude each other (the first live one is shown). A cell without a key is empty. */
constexpr int kAlts = 3;   // the most controls that exclude each other in one cell (the compressor's THRESHOLD of the selected band: LOW / MID / HIGH)
struct Cell
{
    Alt alt[kAlts];
    Cell() = default;
    Cell (const Alt& a) { alt[0] = a; }   // a cell of one control
    Cell (const Alt& a, const Alt& b) { alt[0] = a; alt[1] = b; }
    Cell (const Alt& a, const Alt& b, const Alt& c) { alt[0] = a; alt[1] = b; alt[2] = c; }
};
/** The VIEW-LOCAL selector of the compressor (not an engine parameter, no Q slot): a cell whose control key is kViewBand is the BAND selector (LOW / MID / HIGH) of the editor, and the condition key kViewBand in a `Live`
    stands for the EFFECTIVE selected band (0 low, 1 mid, 2 high; one band = mid). */
constexpr const char* kViewBand = "@band";
inline bool isView (const char* key) noexcept { return key != nullptr && key[0] == '@'; }
struct Row
{
    Cell cell[4];
    const char* title = "";   // the name of the block: the name of the Q group on the Q-Link panel
};
struct Panel
{
    const char* name = nullptr;
    Cell choice[kPanelChoices];
    Cell slot[kPanelSlots];
};
struct Layout
{
    int kind = 0;
    const char* name = "";
    int numPanels = 1;
    Panel panel[kMaxPanels];
    int numRows = 0;
    Row row[kMaxRows];          // Q-Link groups (4 controls per row, in reading order)
    int rowPanel[kMaxRows] = {};
};

/** View-local functional panels. Rows own the Q groups; Panel::choice[0..3] and Panel::slot[0..9] own the fixed panel positions (two rows of five). A control that leaves the page in some mode
    (RATE under a tempo sync) stands at the end of its row, so no gap opens between the others. */
struct Panels
{
    int count = 1;
    const char* names[kMaxPanels] = { "MAIN", nullptr, nullptr };
    int rows[kMaxRows] = {};
};

// the sync of the effects: 0 free (Hz or ms), 1 tempo (the note value carries straight, dotted and triplet)
constexpr uint32_t kReverbPlate = 1u << 0, kReverbHall = 1u << 1, kReverbVintage = 1u << 2, kReverbSpace = 1u << 3, kReverbAbyss = 1u << 4, kReverbAll = 31u;
constexpr uint32_t kSyncFree = 1u << 0, kSyncTempo = 1u << 1;
// Hyper with voices, Convolve with an impulse: any choice but the first
constexpr uint32_t kNotFirst = ~1u;
// the styles of the Delay (delay.style: 0 Mono, 1 Stereo, 2 Ping pong, 3 Mid ping pong, 4 Tap->Delay): every style but Mono reads the second time (core/engine/fx/fx_effects.h: the right side of Mono uses the left time)
constexpr uint32_t kStyleSecondTime = (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4);

namespace dsl {
inline Alt k (const char* key, const char* name = nullptr) { return Alt { key, {}, name }; }
inline Alt when (const char* key, const char* liveKey, uint32_t modes, const char* name = nullptr) { return Alt { key, Live { liveKey, modes }, name }; }
inline Alt when2 (const char* key, const char* liveKey, uint32_t modes, const char* liveKey2, uint32_t modes2, const char* name = nullptr) { return Alt { key, Live { liveKey, modes, liveKey2, modes2 }, name }; }
/** A dial of the FX filter: live while the style reads `Control`. */
template <synthyboy::filters::FilterControl Control>
bool filterReads (int model, int style) noexcept { return synthyboy::filters::filterUses (model, style, Control); }
template <synthyboy::filters::FilterControl Control>
Alt filterDial (const char* key, const char* name) { return Alt { key, Live { "fxfilter.model", 0, "fxfilter.style", 0, filterReads<Control> }, name }; }
using Reads = synthyboy::filters::FilterControl;
inline Cell triple (Alt a, Alt b, Alt c3) { return Cell (a, b, c3); }
/** The BAND selector cell: live while the compressor is in its multiband mode. */
inline Cell bandSelector() { return Cell (Alt { kViewBand, Live { "compressor.multiband", 1u << 1 }, "BAND" }); }
inline Cell c (Alt a) { return Cell (a); }
inline Cell c (const char* key, const char* name = nullptr) { return c (k (key, name)); }
inline Cell pair (Alt a, Alt b) { return Cell (a, b); }
inline Cell none() { return Cell {}; }
inline Row row (const char* title, Cell a, Cell b = none(), Cell cc = none(), Cell d = none())
{
    Row r;
    r.title = title;
    r.cell[0] = a; r.cell[1] = b; r.cell[2] = cc; r.cell[3] = d;
    return r;
}
struct Choices { Cell c[kPanelChoices]; };
inline Choices ch (Cell a = none(), Cell b = none(), Cell cc = none(), Cell d = none()) { return Choices { { a, b, cc, d } }; }
inline Panel pan (const char* name, Choices cs,
                  Cell s0 = none(), Cell s1 = none(), Cell s2 = none(), Cell s3 = none(), Cell s4 = none(),
                  Cell s5 = none(), Cell s6 = none(), Cell s7 = none(), Cell s8 = none(), Cell s9 = none())
{
    Panel p;
    p.name = name;
    for (int i = 0; i < kPanelChoices; ++i)
        p.choice[i] = cs.c[i];
    p.slot[0] = s0; p.slot[1] = s1; p.slot[2] = s2; p.slot[3] = s3; p.slot[4] = s4;
    p.slot[5] = s5; p.slot[6] = s6; p.slot[7] = s7; p.slot[8] = s8; p.slot[9] = s9;
    return p;
}
/** One dial for the speed or the time of the effect: free, or the division of the tempo while the effect is in sync (`syncKey`). Both have one name. */
inline Cell rate (const char* rateKey, const char* divKey, const char* syncKey, const char* name = "RATE")
{
    return pair (when (rateKey, syncKey, kSyncFree, name), when (divKey, syncKey, kSyncTempo, name));
}
}

inline const Layout& layoutOf (int kind) noexcept
{
    using namespace dsl;
    static const Layout kAll[kNumKinds] = {
        // 0: none
        Layout { 0, "None", 1, { pan ("MAIN", ch()) }, 0, {}, {} },
        // 1: Chorus
        Layout { synthyboy::kFxTypeChorus, "Chorus", 1, {
            pan ("MAIN",
                 ch (c ("chorus.sync", "SYNC"), c ("chorus.filter_mode", "FILTER")),
                 c ("chorus.delay1", "DELAY"), c ("chorus.delay2", "DELAY 2"), c ("chorus.filter_cutoff", "CUTOFF"), c ("chorus.mix", "MIX"), c ("chorus.level", "LEVEL"),
                 c ("chorus.depth", "DEPTH"), c ("chorus.feedback", "FEEDBACK"), rate ("chorus.rate", "chorus.rate_beat", "chorus.sync")) },
            3, {
                row ("MODULATION", rate ("chorus.rate", "chorus.rate_beat", "chorus.sync"), c ("chorus.sync"), c ("chorus.depth"), c ("chorus.feedback")),
                row ("DELAY & FILTER", c ("chorus.delay1"), c ("chorus.delay2"), c ("chorus.filter_cutoff"), c ("chorus.filter_mode")),
                row ("OUTPUT", c ("chorus.mix"), c ("chorus.level")) },
            { 0, 0, 0 } },
        // 2: Compressor (27 params): the BAND tab shows the five values of the band the BAND selector has
        Layout { synthyboy::kFxTypeCompressor, "Compressor", 2, {
            pan ("MAIN",
                 ch (c ("compressor.multiband", "MULTIBAND"), bandSelector(), c (when ("compressor.align_dry", "compressor.multiband", 1u << 1, "ALIGN DRY"))),
                 c ("compressor.threshold", "THRESHOLD"), c ("compressor.ratio", "RATIO"),
                 pair (when ("compressor.attack", "compressor.multiband", 1u << 0, "ATTACK"), when ("compressor.upward", "compressor.multiband", 1u << 1, "UPWARD")),
                 c ("compressor.release", "RELEASE"), c ("compressor.makeup", "MAKEUP"), c ("compressor.mix", "MIX"), c ("compressor.level", "LEVEL"),
                 c (when ("compressor.crossover_low", "compressor.multiband", 1u << 1, "LOW XOVER")),
                 c (when ("compressor.crossover_high", "compressor.multiband", 1u << 1, "HIGH XOVER"))),
            pan ("BAND",
                 ch (none(), bandSelector()),
                 triple (when2 ("compressor.low.gain", kViewBand, 1u << 0, "compressor.multiband", 1u << 1, "GAIN"), when2 ("compressor.mid.gain", kViewBand, 1u << 1, "compressor.multiband", 1u << 1, "GAIN"), when2 ("compressor.high.gain", kViewBand, 1u << 2, "compressor.multiband", 1u << 1, "GAIN")),
                 triple (when2 ("compressor.low.threshold", kViewBand, 1u << 0, "compressor.multiband", 1u << 1, "THRESH"), when2 ("compressor.mid.threshold", kViewBand, 1u << 1, "compressor.multiband", 1u << 1, "THRESH"), when2 ("compressor.high.threshold", kViewBand, 1u << 2, "compressor.multiband", 1u << 1, "THRESH")),
                 triple (when2 ("compressor.low.ratio", kViewBand, 1u << 0, "compressor.multiband", 1u << 1, "RATIO"), when2 ("compressor.mid.ratio", kViewBand, 1u << 1, "compressor.multiband", 1u << 1, "RATIO"), when2 ("compressor.high.ratio", kViewBand, 1u << 2, "compressor.multiband", 1u << 1, "RATIO")),
                 triple (when2 ("compressor.low.upward", kViewBand, 1u << 0, "compressor.multiband", 1u << 1, "UPWARD"), when2 ("compressor.mid.upward", kViewBand, 1u << 1, "compressor.multiband", 1u << 1, "UPWARD"), when2 ("compressor.high.upward", kViewBand, 1u << 2, "compressor.multiband", 1u << 1, "UPWARD")),
                 triple (when2 ("compressor.low.deadband", kViewBand, 1u << 0, "compressor.multiband", 1u << 1, "DEADBAND"), when2 ("compressor.mid.deadband", kViewBand, 1u << 1, "compressor.multiband", 1u << 1, "DEADBAND"), when2 ("compressor.high.deadband", kViewBand, 1u << 2, "compressor.multiband", 1u << 1, "DEADBAND"))) },
            5, {
                row ("COMPRESSOR", c ("compressor.threshold", "THRESHOLD"), c ("compressor.ratio", "RATIO"),
                     pair (when ("compressor.attack", "compressor.multiband", 1u << 0, "ATTACK"), when ("compressor.upward", "compressor.multiband", 1u << 1, "UPWARD")),
                     c ("compressor.release", "RELEASE")),
                row ("OUTPUT", c ("compressor.makeup", "MAKEUP"), c ("compressor.mix", "MIX"), c ("compressor.level", "LEVEL"), c ("compressor.multiband", "MULTIBAND")),
                row ("MULTIBAND", when ("compressor.crossover_low", "compressor.multiband", 1u << 1, "LOW XOVER"), when ("compressor.crossover_high", "compressor.multiband", 1u << 1, "HIGH XOVER"),
                     c (when ("compressor.align_dry", "compressor.multiband", 1u << 1, "ALIGN DRY"))),
                row ("BAND", triple (when ("compressor.low.gain", kViewBand, 1u << 0, "GAIN"), when ("compressor.mid.gain", kViewBand, 1u << 1, "GAIN"), when ("compressor.high.gain", kViewBand, 1u << 2, "GAIN")),
                     triple (when ("compressor.low.threshold", kViewBand, 1u << 0, "THRESH"), when ("compressor.mid.threshold", kViewBand, 1u << 1, "THRESH"), when ("compressor.high.threshold", kViewBand, 1u << 2, "THRESH")),
                     triple (when ("compressor.low.ratio", kViewBand, 1u << 0, "RATIO"), when ("compressor.mid.ratio", kViewBand, 1u << 1, "RATIO"), when ("compressor.high.ratio", kViewBand, 1u << 2, "RATIO")),
                     triple (when ("compressor.low.upward", kViewBand, 1u << 0, "UPWARD"), when ("compressor.mid.upward", kViewBand, 1u << 1, "UPWARD"), when ("compressor.high.upward", kViewBand, 1u << 2, "UPWARD"))),
                row ("BAND", triple (when ("compressor.low.deadband", kViewBand, 1u << 0, "DEADBAND"), when ("compressor.mid.deadband", kViewBand, 1u << 1, "DEADBAND"), when ("compressor.high.deadband", kViewBand, 1u << 2, "DEADBAND"))) },
            { 0, 0, 0, 1, 1 } },
        // 3: Delay (14 params)
        Layout { synthyboy::kFxTypeDelay, "Delay", 2, {
            pan ("MAIN",
                 ch (c ("delay.style", "STYLE"), c ("delay.sync", "SYNC")),
                 c ("delay.feedback", "FEEDBACK"), c ("delay.filter_cutoff", "CUTOFF"), c ("delay.filter_spread", "BANDWIDTH"), c ("delay.mix", "MIX"), none(),
                 rate ("delay.time", "delay.time_beat", "delay.sync", "TIME L"),
                 pair (when2 ("delay.time2", "delay.sync", kSyncFree, "delay.style", kStyleSecondTime, "TIME R"), when2 ("delay.time2_beat", "delay.sync", kSyncTempo, "delay.style", kStyleSecondTime, "TIME R"))),
            pan ("OUTPUT",
                 ch (),
                 c ("delay.offset_left", "OFFSET L"), c ("delay.offset", "OFFSET R"), c ("delay.level", "LEVEL"), c ("delay.hq", "HQ")) },
            3, {
                row ("TIME", c ("delay.style"), c ("delay.sync"),
                     rate ("delay.time", "delay.time_beat", "delay.sync", "TIME L"),
                     pair (when2 ("delay.time2", "delay.sync", kSyncFree, "delay.style", kStyleSecondTime, "TIME R"), when2 ("delay.time2_beat", "delay.sync", kSyncTempo, "delay.style", kStyleSecondTime, "TIME R"))),
                row ("FEEDBACK & MIX", c ("delay.feedback"), c ("delay.filter_cutoff"), c ("delay.filter_spread"), c ("delay.mix")),
                row ("OUTPUT", c ("delay.offset_left", "OFFSET L"), c ("delay.offset", "OFFSET R"), c ("delay.level"), c ("delay.hq", "HQ")) },
            { 0, 0, 1 } },
        // 4: Distortion (9 params)
        Layout { synthyboy::kFxTypeDistortion, "Distortion", 1, {
            pan ("MAIN",
                 ch (c ("distortion.type", "TYPE"), c ("distortion.filter_order", "FILTER")),
                 c ("distortion.drive", "DRIVE"), c ("distortion.mix", "MIX"), c ("distortion.level", "LEVEL"), c (when ("distortion.stages", "distortion.type", 1u << 14, "STAGES")), none(),
                 c (when ("distortion.filter_cutoff", "distortion.filter_order", (1u << 1) | (1u << 2), "CUTOFF")),
                 c (when ("distortion.filter_resonance", "distortion.filter_order", (1u << 1) | (1u << 2), "RESO")),
                 c (when ("distortion.filter_blend", "distortion.filter_order", (1u << 1) | (1u << 2), "BLEND")),
                 c (when ("distortion.filter_keytrack", "distortion.filter_order", (1u << 1) | (1u << 2), "KEY TRACK"))) },
            3, {
                row ("DISTORTION", c ("distortion.type"), c ("distortion.drive"), c ("distortion.mix"), c ("distortion.level")),
                row ("FILTER", c ("distortion.filter_order"),
                     when ("distortion.filter_cutoff", "distortion.filter_order", (1u << 1) | (1u << 2)),
                     when ("distortion.filter_resonance", "distortion.filter_order", (1u << 1) | (1u << 2)),
                     when ("distortion.filter_blend", "distortion.filter_order", (1u << 1) | (1u << 2))),
                row ("TRACK", when ("distortion.filter_keytrack", "distortion.filter_order", (1u << 1) | (1u << 2)), when ("distortion.stages", "distortion.type", 1u << 14, "STAGES")) },
            { 0, 0, 0 } },
        // 5: EQ (18 params)
        Layout { synthyboy::kFxTypeEq, "EQ", 3, {
            pan ("MAIN",
                 ch (),
                 c ("eq.low.cutoff", "LOW FREQ"),
                 c (when ("eq.low.gain", "eq.low.mode", 1u << 0, "LOW GAIN")),
                 c ("eq.mid.cutoff", "MID FREQ"),
                 c (when ("eq.mid.gain", "eq.mid.mode", 1u << 0, "MID GAIN")),
                 c ("eq.high.cutoff", "HIGH FREQ"),
                 c (when ("eq.high.gain", "eq.high.mode", 1u << 0, "HIGH GAIN")),
                 c ("eq.level", "LEVEL")),
            pan ("TONE",
                 ch (c ("eq.low.mode", "LOW CUT"), c ("eq.mid.mode", "MID NOTCH"), c ("eq.high.mode", "HIGH CUT"))   /* text switches: lit = High pass, Notch, Low pass */,
                 c ("eq.low.resonance", "LOW RESO"), c ("eq.mid.resonance", "MID RESO"), c ("eq.high.resonance", "HIGH RESO")),
            pan ("MID 2",
                 ch (c ("eq.mid2.mode", "MID 2 MODE")),
                 c (when ("eq.mid2.cutoff", "eq.mid2.mode", (1u << 1) | (1u << 2), "MID 2 FREQ")),
                 c (when ("eq.mid2.gain", "eq.mid2.mode", 1u << 1, "MID 2 GAIN")),
                 c (when ("eq.mid2.resonance", "eq.mid2.mode", (1u << 1) | (1u << 2), "MID 2 RESO"))) },
            4, {
                row ("LOW & MID", c ("eq.low.cutoff", "LOW FREQ"), when ("eq.low.gain", "eq.low.mode", 1u << 0, "LOW GAIN"),
                     c ("eq.mid.cutoff", "MID FREQ"), when ("eq.mid.gain", "eq.mid.mode", 1u << 0, "MID GAIN")),
                row ("HIGH & OUT", c ("eq.high.cutoff", "HIGH FREQ"), when ("eq.high.gain", "eq.high.mode", 1u << 0, "HIGH GAIN"),
                     c ("eq.level")),
                row ("RESONANCE", c ("eq.low.resonance", "LOW RESO"), c ("eq.mid.resonance", "MID RESO"), c ("eq.high.resonance", "HIGH RESO")),
                row ("MID 2", c ("eq.mid2.mode"), when ("eq.mid2.cutoff", "eq.mid2.mode", (1u << 1) | (1u << 2), "MID 2 FREQ"),
                     when ("eq.mid2.gain", "eq.mid2.mode", 1u << 1, "MID 2 GAIN"), when ("eq.mid2.resonance", "eq.mid2.mode", (1u << 1) | (1u << 2), "MID 2 RESO")) },
            { 0, 0, 1, 2 } },
        // 6: FX Filter (18 params): a dial is live while the style reads it (filters::filterUses); KEY TRACK and PAN move the cutoff; the formant model (bit 5) has dials of its own in the same cells
        Layout { synthyboy::kFxTypeFilter, "FX Filter", 2, {
            pan ("MAIN",
                 ch (c ("fxfilter.style", "STYLE")),
                 pair (filterDial<Reads::Cutoff> ("fxfilter.cutoff", "CUTOFF"), when ("fxfilter.formant.x", "fxfilter.model", 1u << 5, "FORMANT X")),
                 pair (filterDial<Reads::Resonance> ("fxfilter.resonance", "RESO"), when ("fxfilter.formant.y", "fxfilter.model", 1u << 5, "FORMANT Y")),
                 pair (filterDial<Reads::Drive> ("fxfilter.drive", "DRIVE"), when ("fxfilter.formant.transpose", "fxfilter.model", 1u << 5, "F. TRANS")),
                 c (filterDial<Reads::Mix> ("fxfilter.mix", "MIX")),
                 pair (filterDial<Reads::Blend> ("fxfilter.blend", "BLEND"), when ("fxfilter.formant.spread", "fxfilter.model", 1u << 5, "F. SPREAD")),
                 pair (filterDial<Reads::Cutoff> ("fxfilter.keytrack", "KEY TRACK"), when ("fxfilter.formant.resonance", "fxfilter.model", 1u << 5, "F. RESO")),
                 c (when ("fxfilter.comb_offset", "fxfilter.model", 1u << 6, "COMB OFF"))),
            pan ("SHAPE",
                 ch (),
                 c ("fxfilter.level", "LEVEL"), c (filterDial<Reads::Cutoff> ("fxfilter.pan", "PAN")), c (filterDial<Reads::Var> ("fxfilter.var", "VAR")), c (filterDial<Reads::Clean> ("fxfilter.clean_mode", "CLEAN"))) },
            4, {
                row ("FILTER", c ("fxfilter.model"), c ("fxfilter.style"), c ("fxfilter.cutoff"), c ("fxfilter.resonance", "RESO")),
                row ("DRIVE & SHAPE", c ("fxfilter.drive"), c ("fxfilter.mix"), c ("fxfilter.blend"), c ("fxfilter.keytrack", "KEY TRACK")),
                row ("OUTPUT", c ("fxfilter.level"), c ("fxfilter.pan"), c ("fxfilter.var"), c ("fxfilter.clean_mode", "CLEAN")),
                row ("FORMANT", pair (when ("fxfilter.comb_offset", "fxfilter.model", 1u << 6, "COMB OFF"), when ("fxfilter.formant.x", "fxfilter.model", 1u << 5)),
                     when ("fxfilter.formant.y", "fxfilter.model", 1u << 5),
                     when ("fxfilter.formant.resonance", "fxfilter.model", 1u << 5),
                     when ("fxfilter.formant.spread", "fxfilter.model", 1u << 5)) },
            { 0, 0, 1, 1 } },
        // 7: Flanger
        Layout { synthyboy::kFxTypeFlanger, "Flanger", 1, {
            pan ("MAIN",
                 ch (c ("flanger.sync", "SYNC")),
                 c ("flanger.feedback", "FEEDBACK"), c ("flanger.mix", "MIX"), c ("flanger.level", "LEVEL"), none(), none(),
                 c ("flanger.depth", "DEPTH"), c ("flanger.phase_offset", "PHASE"), rate ("flanger.rate", "flanger.rate_beat", "flanger.sync")) },
            2, {
                row ("MODULATION", rate ("flanger.rate", "flanger.rate_beat", "flanger.sync"), c ("flanger.sync"), c ("flanger.depth"), c ("flanger.phase_offset", "PHASE")),
                row ("FEEDBACK & OUT", c ("flanger.feedback"), c ("flanger.mix"), c ("flanger.level")) },
            { 0, 0 } },
        // 8: Phaser
        Layout { synthyboy::kFxTypePhaser, "Phaser", 1, {
            pan ("MAIN",
                 ch (c ("phaser.sync", "SYNC")),
                 c ("phaser.feedback", "FEEDBACK"), c ("phaser.phase_offset", "PHASE"), c ("phaser.mix", "MIX"), c ("phaser.level", "LEVEL"), none(),
                 c ("phaser.depth2", "DEPTH 2"), c ("phaser.poles", "POLES"), c ("phaser.depth", "DEPTH"), c ("phaser.center", "CENTER"), rate ("phaser.rate", "phaser.rate_beat", "phaser.sync")) },
            3, {
                row ("MODULATION", rate ("phaser.rate", "phaser.rate_beat", "phaser.sync"), c ("phaser.sync"), c ("phaser.depth"), c ("phaser.center")),
                row ("FEEDBACK & OUT", c ("phaser.feedback"), c ("phaser.phase_offset", "PHASE"), c ("phaser.mix"), c ("phaser.level")),
                row ("SWEEP", c ("phaser.depth2", "DEPTH 2"), c ("phaser.poles")) },
            { 0, 0, 0 } },
        // 9: Reverb (14 editable params; a knob shows only for the algorithms that hear it, under the name of what it does there)
        Layout { synthyboy::kFxTypeReverb, "Reverb", 2, {
            pan ("MAIN",
                 ch (c ("reverb.type", "ALGORITHM")),
                 c ("reverb.predelay", "PRE-DELAY"), pair (when ("reverb.size", "reverb.type", kReverbAll & ~kReverbVintage, "SIZE"), when ("reverb.size", "reverb.type", kReverbVintage, "DECAY")),
                 pair (when ("reverb.decay", "reverb.type", kReverbHall | kReverbSpace | kReverbAbyss, "DECAY"), when ("reverb.decay", "reverb.type", kReverbVintage, "BRIGHTNESS")),
                 c ("reverb.low_cut", "LOW CUT"), c ("reverb.high_cut", "HIGH CUT"), c ("reverb.mix", "MIX"), c ("reverb.level", "LEVEL"),
                 c ("reverb.force_enable", "FORCE ALL")),
            pan ("MOD",
                 ch (),
                 pair (when ("reverb.width", "reverb.type", kReverbAll & ~kReverbPlate, "DEPTH"), when ("reverb.width", "reverb.type", kReverbPlate, "WIDTH")),
                 pair (when ("reverb.rate", "reverb.type", kReverbAll & ~kReverbPlate, "RATE"), when ("reverb.rate", "reverb.type", kReverbPlate, "DAMPING")),
                 pair (when ("reverb.tone", "reverb.type", kReverbAbyss, "DIFFUSION"), when ("reverb.tone", "reverb.type", kReverbVintage, "DIFFUSE IN")),
                 pair (when ("reverb.shape", "reverb.type", kReverbAbyss, "PATTERN"), when ("reverb.shape", "reverb.type", kReverbVintage, "DIFFUSE TANK")),
                 c (when ("reverb.scale_a", "reverb.type", kReverbVintage, "TANK SIZE")), c (when ("reverb.scale_b", "reverb.type", kReverbVintage, "INPUT SIZE"))) },
            3, {
                row ("REVERB", c ("reverb.predelay", "PRE-DELAY"), c ("reverb.size", "SIZE"), c ("reverb.decay", "DECAY"), c ("reverb.mix", "MIX")),
                row ("TONE & OUT", c ("reverb.low_cut", "LOW CUT"), c ("reverb.high_cut", "HIGH CUT"), c ("reverb.type", "ALGORITHM"), c ("reverb.level", "LEVEL")),
                row ("MODULATION", c ("reverb.width", "WIDTH"), c ("reverb.rate", "RATE"), c ("reverb.tone", "TONE"), c ("reverb.shape", "SHAPE")) },
            { 0, 0, 1 } },
        // 10: Hyper / Dimension (8 params)
        Layout { synthyboy::kFxTypeHyperDimension, "Hyper/Dimension", 1, {
            pan ("MAIN",
                 ch (),
                 c ("hyperdim.unison", "VOICES"), c (when ("hyperdim.rate", "hyperdim.unison", kNotFirst, "RATE")), c (when ("hyperdim.detune", "hyperdim.unison", kNotFirst, "DETUNE")), c (when ("hyperdim.retrig", "hyperdim.unison", kNotFirst, "RETRIG")), c (when ("hyperdim.mix", "hyperdim.unison", kNotFirst, "HYPER MIX")),
                 c ("hyperdim.dim_size", "DIM SIZE"), c ("hyperdim.dim_mix", "DIM MIX"), c ("hyperdim.level", "LEVEL")) },
            2, {
                row ("HYPER", c ("hyperdim.unison", "VOICES"), c ("hyperdim.rate"), c ("hyperdim.detune"), c ("hyperdim.retrig", "RETRIG")),
                row ("DIMENSION", c ("hyperdim.dim_size", "DIM SIZE"), c ("hyperdim.dim_mix", "DIM MIX"), c ("hyperdim.mix", "HYPER MIX"), c ("hyperdim.level", "LEVEL")) },
            { 0, 0 } },
        // 11: Utility (10 params)
        Layout { synthyboy::kFxTypeUtility, "Utility", 1, {
            pan ("MAIN",
                 ch (),
                 c ("utility.width", "WIDTH"), c ("utility.pan", "PAN"), c ("utility.hpf", "HPF"), c ("utility.lpf", "LPF"), c ("utility.mix", "MIX"),
                 c ("utility.level", "LEVEL"), c ("utility.polarity_l", "POL L"), c ("utility.polarity_r", "POL R"),
                 c ("utility.mono_bass", "MONO BASS"), c (when ("utility.mono_freq", "utility.mono_bass", 1u << 1, "MONO FREQ"))) },
            3, {
                row ("STEREO & FILTERS", c ("utility.width"), c ("utility.pan"), c ("utility.hpf", "HPF"), c ("utility.lpf", "LPF")),
                row ("MONO & MIX", c ("utility.mono_bass", "MONO BASS"), when ("utility.mono_freq", "utility.mono_bass", 1u << 1, "MONO FREQ"), c ("utility.mix"), c ("utility.level")),
                row ("POLARITY", c ("utility.polarity_l", "POL L"), c ("utility.polarity_r", "POL R")) },
            { 0, 0, 0 } },
        // 12: Bode (14 params)
        Layout { synthyboy::kFxTypeBode, "Bode", 2, {
            pan ("SHIFT",
                 ch (),
                 c ("bode.shift", "SHIFT"), c ("bode.range", "RANGE"), c ("bode.out_mix", "BANDS"), c ("bode.balance", "BALANCE"), c ("bode.feed", "FEEDBACK"),
                 c ("bode.mix", "MIX"), c ("bode.level", "LEVEL")),
            pan ("DELAY",
                 ch (c ("bode.sync", "SYNC")),
                 rate ("bode.delay", "bode.delay_beat", "bode.sync", "DELAY"), c ("bode.blur", "BLUR"), c ("bode.width", "WIDTH"), none(), none(),
                 c ("bode.swap", "SWAP"), c ("bode.mono_input", "MONO IN"), c ("bode.retrig", "RETRIG")) },
            4, {
                row ("SHIFT", c ("bode.shift"), c ("bode.range"), c ("bode.out_mix", "BANDS"), c ("bode.balance")),
                row ("FEEDBACK & MIX", c ("bode.feed", "FEEDBACK"), c ("bode.mix"), c ("bode.level")),
                row ("DELAY", rate ("bode.delay", "bode.delay_beat", "bode.sync", "DELAY"), c ("bode.sync"), c ("bode.blur"), c ("bode.width")),
                row ("STEREO", c ("bode.swap", "SWAP"), c ("bode.mono_input", "MONO IN"), c ("bode.retrig", "RETRIG")) },
            { 0, 0, 1, 1 } },
        // 13: Convolve (14 params)
        Layout { synthyboy::kFxTypeConvolve, "Convolve", 2, {
            pan ("MAIN",
                 ch (c ("convolve.ir", "IMPULSE"), c (when ("convolve.sync", "convolve.ir", kNotFirst, "SYNC"))),
                 pair (when2 ("convolve.predelay", "convolve.sync", kSyncFree, "convolve.ir", kNotFirst, "PRE-DELAY"), when2 ("convolve.predelay_beat", "convolve.sync", kSyncTempo, "convolve.ir", kNotFirst, "PRE-DELAY")), c (when ("convolve.size", "convolve.ir", kNotFirst, "SIZE")), c (when ("convolve.tone", "convolve.ir", kNotFirst, "TONE")),
                 c (when ("convolve.attack", "convolve.ir", kNotFirst, "ATTACK")), c (when ("convolve.decay", "convolve.ir", kNotFirst, "DECAY")),
                 c (when ("convolve.mix", "convolve.ir", kNotFirst, "MIX"))),
            pan ("TAIL",
                 ch (),
                 c (when ("convolve.damp", "convolve.ir", kNotFirst, "DAMP")), c (when ("convolve.ir_gain", "convolve.ir", kNotFirst, "IR GAIN")), c ("convolve.level", "LEVEL"), c (when ("convolve.phi_min", "convolve.ir", kNotFirst, "MIN PHASE"))) },
            4, {
                row ("IMPULSE", c ("convolve.ir"), c ("convolve.size"), c ("convolve.tone"),
                     rate ("convolve.predelay", "convolve.predelay_beat", "convolve.sync", "PRE-DELAY")),
                row ("ENVELOPE", c ("convolve.attack"), c ("convolve.decay"), c ("convolve.mix")),
                row ("TAIL", c ("convolve.sync"), c ("convolve.phi_min", "MIN PHASE"), c ("convolve.damp", "DAMP"), c ("convolve.ir_gain", "IR GAIN")),
                row ("OUTPUT", c ("convolve.level")) },
            { 0, 0, 1, 1 } },
        // The splitters: the dials stand in the first two columns, the bands beside them (native_fx_bands.h) with a BYPASS switch each; the rows give the Q-Links.
        // 14: Splitter L/H
        Layout { kKindSplitterLh, "Splitter L/H", 1, {
            pan ("MAIN",
                 ch (),
                 c ("splitter_lh.freq", "SPLIT FREQ"), none(), none(), none(), none(),
                 c ("splitter_lh.level", "LEVEL")) },
            1, {
                row ("SPLIT", c ("splitter_lh.freq", "SPLIT FREQ"), c ("splitter_lh.level", "LEVEL"), c ("splitter_lh.low_bypass", "LOW BYPASS"), c ("splitter_lh.high_bypass", "HIGH BYPASS")) },
            { 0 } },
        // 15: Splitter L/M/H
        Layout { kKindSplitterLmh, "Splitter L/M/H", 1, {
            pan ("MAIN",
                 ch (),
                 c ("splitter_lmh.freq_low", "LOW SPLIT"), c ("splitter_lmh.freq_high", "HIGH SPLIT"), none(), none(), none(),
                 c ("splitter_lmh.level", "LEVEL")) },
            2, {
                row ("SPLIT", c ("splitter_lmh.freq_low", "LOW SPLIT"), c ("splitter_lmh.freq_high", "HIGH SPLIT"), c ("splitter_lmh.level", "LEVEL")),
                row ("BYPASS", c ("splitter_lmh.low_bypass", "LOW BYPASS"), c ("splitter_lmh.mid_bypass", "MID BYPASS"), c ("splitter_lmh.high_bypass", "HIGH BYPASS")) },
            { 0, 0 } },
        // 16: Splitter M/S
        Layout { kKindSplitterMs, "Splitter M/S", 1, {
            pan ("MAIN",
                 ch (),
                 c ("splitter_ms.level", "LEVEL")) },
            1, {
                row ("MID / SIDE", c ("splitter_ms.level", "LEVEL"), c ("splitter_ms.mid_bypass", "MID BYPASS"), c ("splitter_ms.side_bypass", "SIDE BYPASS")) },
            { 0 } },
    };
    return kAll[kind >= 0 && kind < kNumKinds ? kind : 0];
}

inline Panels panelsOf (int kind) noexcept
{
    const Layout& l = layoutOf (kind);
    Panels p;
    p.count = std::clamp (l.numPanels, 1, kMaxPanels);
    for (int i = 0; i < kMaxPanels; ++i)
        p.names[i] = i < p.count ? l.panel[i].name : nullptr;
    for (int r = 0; r < kMaxRows; ++r)
        p.rows[r] = l.rowPanel[r];
    return p;
}

// THE RACKS OF THE BANDS (engine racks 3 .. 9, docs/params.json "FX / Racks"): rack 3 L/H low, 4 L/H high, 5 L/M/H low, 6 mid, 7 high, 8 M/S mid, 9 M/S side. Slots of the pool sit in them; a splitter stays in
// Main / Bus 1 / Bus 2.
constexpr int kFirstBandRack = 3, kNumBandRacks = 7, kNumRacks = kFirstBandRack + kNumBandRacks;
/** The bands of a splitter kind (kKindSplitter*): 2, 3, 2; 0 for any other kind. */
inline int bandsOfSplitter (int kind) noexcept { return kind == kKindSplitterLmh ? 3 : (kind == kKindSplitterLh || kind == kKindSplitterMs ? 2 : 0); }
/** The engine rack of band `band` of the splitter `kind`, -1 where there is none. */
inline int bandRack (int kind, int band) noexcept
{
    if (band < 0 || band >= bandsOfSplitter (kind))
        return -1;
    return kFirstBandRack + (kind == kKindSplitterLh ? 0 : (kind == kKindSplitterLmh ? 2 : 5)) + band;
}
/** The splitter kind and the band of a band rack (3 .. 9); false for the buses. */
inline bool bandOfRack (int rack, int& kind, int& band) noexcept
{
    if (rack < kFirstBandRack || rack >= kNumRacks)
        return false;
    const int r = rack - kFirstBandRack;
    kind = r < 2 ? kKindSplitterLh : (r < 5 ? kKindSplitterLmh : kKindSplitterMs);
    band = r < 2 ? r : (r < 5 ? r - 2 : r - 5);
    return true;
}
/** The name of a band: LOW / HIGH, LOW / MID / HIGH, MID / SIDE. */
inline const char* bandName (int kind, int band) noexcept
{
    static const char* const kLh[2] = { "LOW", "HIGH" };
    static const char* const kLmh[3] = { "LOW", "MID", "HIGH" };
    static const char* const kMs[2] = { "MID", "SIDE" };
    if (band < 0 || band >= bandsOfSplitter (kind))
        return "";
    return kind == kKindSplitterLmh ? kLmh[band] : (kind == kKindSplitterLh ? kLh[band] : kMs[band]);
}
/** The engine key of the bypass of band `band` of the splitter `kind`, nullptr where there is none. */
inline const char* bandBypassKey (int kind, int band) noexcept
{
    static const char* const kLh[2] = { "splitter_lh.low_bypass", "splitter_lh.high_bypass" };
    static const char* const kLmh[3] = { "splitter_lmh.low_bypass", "splitter_lmh.mid_bypass", "splitter_lmh.high_bypass" };
    static const char* const kMs[2] = { "splitter_ms.mid_bypass", "splitter_ms.side_bypass" };
    if (band < 0 || band >= bandsOfSplitter (kind))
        return nullptr;
    return kind == kKindSplitterLmh ? kLmh[band] : (kind == kKindSplitterLh ? kLh[band] : kMs[band]);
}
/** The name of a rack as the rack switch and the tag of a card show it: MAIN, BUS 1, BUS 2, L/H LOW ... M/S SIDE. */
inline const char* rackName (int rack) noexcept
{
    static const char* const k[kNumRacks] = { "MAIN", "BUS 1", "BUS 2", "L/H LOW", "L/H HIGH", "L/M/H LOW", "L/M/H MID", "L/M/H HIGH", "M/S MID", "M/S SIDE" };
    return rack >= 0 && rack < kNumRacks ? k[rack] : "";
}

/** The rack on the narrow face of the rack dropdown of the page: inside a band its name alone (the header shows the splitter). */
inline const char* rackFace (int rack) noexcept
{
    int kind = 0, band = 0;
    return bandOfRack (rack, kind, band) ? bandName (kind, band) : rackName (rack);
}

/** The name the panel of the effect gives the control of `key` (the label on the screen), or null when no panel names it: a control has ONE label, the Q-Link rows and the host's parameter names use it too. */
inline const char* panelNameOf (const char* key) noexcept
{
    if (key == nullptr)
        return nullptr;
    for (int kind = 1; kind < kNumKinds; ++kind)
    {
        const Layout& l = layoutOf (kind);
        for (int p = 0; p < std::clamp (l.numPanels, 1, kMaxPanels); ++p)
        {
            for (const Cell& c : l.panel[p].choice)
                for (const Alt& a : c.alt)
                    if (a.key != nullptr && a.name != nullptr && std::strcmp (a.key, key) == 0)
                        return a.name;
            for (const Cell& c : l.panel[p].slot)
                for (const Alt& a : c.alt)
                    if (a.key != nullptr && a.name != nullptr && std::strcmp (a.key, key) == 0)
                        return a.name;
        }
    }
    for (int kind = 1; kind < kNumKinds; ++kind)   // a control beside the panel (the BYPASS of a splitter band): its Q row names it
    {
        const Layout& l = layoutOf (kind);
        for (int r = 0; r < l.numRows; ++r)
            for (const Cell& c : l.row[r].cell)
                for (const Alt& a : c.alt)
                    if (a.key != nullptr && a.name != nullptr && std::strcmp (a.key, key) == 0)
                        return a.name;
    }
    return nullptr;
}

/** The label of a control: the table's name, else the name the panel gives it (one label per control), else the engine's name for it in capitals without the name of its effect in front ("Delay Time" -> TIME); the laws and types with their own label (choice_names.h). */
inline void controlName (const Alt& a, const synthyboy::ParamInfo& pi, const char* typeName, char* out, size_t cap)
{
    const char* named = a.name != nullptr ? a.name : panelNameOf (a.key);
    if (named != nullptr)
    {
        std::snprintf (out, cap, "%.*s", static_cast<int> (cap) - 1, named);
        return;
    }
    if (const char* lab = shownLabel (pi.key))
    {
        std::snprintf (out, cap, "%.*s", static_cast<int> (cap) - 1, lab);
        return;
    }
    std::string s = pi.name != nullptr ? pi.name : "";
    const char* prefixes[] = { typeName, "Compressor", "Distortion", "EQ", "Delay", "Chorus", "Flanger", "Phaser", "Reverb", "FX Filter", "Hyper", "Utility", "Bode", "Convolve" };
    for (const char* pre : prefixes)
    {
        const size_t n = pre != nullptr ? std::strlen (pre) : 0;
        if (n > 0 && s.size() > n + 1 && s.compare (0, n, pre) == 0 && s[n] == ' ')
        {
            s = s.substr (n + 1);
            break;
        }
    }
    for (char& ch : s)
        ch = static_cast<char> (std::toupper (static_cast<unsigned char> (ch)));
    std::snprintf (out, cap, "%.*s", static_cast<int> (cap) - 1, s.c_str());
}

}}} // namespace synthyboy_mpc::ui::fxl
