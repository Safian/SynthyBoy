// SynthyBoy - the detail pages of an oscillator: every control with its place, its parameter, when it is on the page and when it is dimmed. The skin layers (components/native/osc_detail)
// and the bindings of the plugin (overlay/osc_ui.h) both read these tables. Tab coordinates, 1280 x 628. Keep one table row per line: the skin builder parses them.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "core.h"
namespace synthyboy_mpc::ui::oscdetail {
enum class Page : int { None, SetupVoice, SetupUnison, SetupSnap, SampleRegion, SampleSlices, GrainCloud, GrainWindow, FrameMap, MultiEnv, Spectral, GrainWarp, Last = GrainWarp };
constexpr int kPages = static_cast<int> (Page::Last);
/** How a control looks and what it writes. Number: a dial of whole steps. Snap*: the parts of the one transpose_snap value. Tab: opens the page its key names. */
enum class Part : uint8_t { Dial, DialBi, Number, Switch, Radio, List, SnapScale, SnapNote, SnapRoot, SnapKeys, Tab, Fit };
/** The state of the oscillator a control needs. In `show` it is on the page only then; in `live` it is dimmed and takes no edit without it. */
enum class Rule : uint8_t {
    Always, Wave, WaveFrames, NotSub, BendPlace, Bend, Fixed, RatioSource, Voices, DetuneCurve, StackRepeat, FrameSpread, Warp1Spread, Warp2Spread, FileStart, FileSpan,
    ScaleSet, ScaleRoot, LoopOn, LoopXfade, LoopExit, KeyTrack, SliceAuto, SliceAny, SliceOne, ToBpm, FreeScan, RegionStart, RegionEnd,
    DensityFree, DensitySync, DensityGrains, LengthFree, LengthSync, LengthPercent, GrainBase, GrainScan, GrainLoop, GrainWarp1, GrainWarp2, Warp1Var, Warp2Var, WindowSkew,
    Warp1Value, Warp2Value, Remapped, MorphOn, MorphVoices, OwnEnvelope, SpectralScan, FilterTable, FilterFrames, FilterCurve };

struct Control { Page page; int slot; Part part; const char* key; const char* label; Rect rect; Rule show; Rule live; int q; };   // q: the Q group on the page, members in table order. `label` of a List is not drawn: the title of its group is its caption
/** A captioned group: its caption stands at the top edge, its line ends at the right edge. `gate`: the slot that carries "a member is shown" (-1: always up); the members lie inside the rectangle. */
struct Group { Page page; int gate; const char* title; Rect rect; };

constexpr int kSlots = 32;             // the value handles of a page; 1, 14, 18 and 21 can open a list
constexpr Rect kWindow { 8, 60, 956, 338 };
constexpr Rect kWideWindow { 8, 60, 1264, 338 };
constexpr Rect kBack { 8, 8, 120, 40 };
constexpr Rect kLoad { 336, 197, 300, 64 };
constexpr Rect kTitle { 139, 0, 410, 56 };
constexpr Rect kPiano { 30, 82, 912, 294 };
/** The two windows of the frame map inside kWindow: the oscillator's wave and the remap curve. */
constexpr Rect kMapWave { 16, 68, 560, 322 };
constexpr Rect kMapCurve { 584, 68, 372, 322 };

constexpr Control kControls[] {
    // ---- SETUP: VOICE
    { Page::SetupVoice, 28, Part::Tab, "SetupVoice", "VOICE", { 560, 8, 116, 40 }, Rule::NotSub, Rule::Always, -1 },
    { Page::SetupVoice, 29, Part::Tab, "SetupUnison", "UNISON", { 684, 8, 116, 40 }, Rule::NotSub, Rule::Always, -1 },
    { Page::SetupVoice, 30, Part::Tab, "SetupSnap", "SNAP", { 808, 8, 116, 40 }, Rule::Wave, Rule::Always, -1 },
    { Page::SetupVoice, 0, Part::Radio, "env", "ENVELOPE", { 976, 100, 146, 144 }, Rule::Always, Rule::Always, 0 },
    { Page::SetupVoice, 2, Part::Radio, "pitch_mode", "PITCH", { 1132, 100, 140, 54 }, Rule::Wave, Rule::Always, 0 },
    { Page::SetupVoice, 3, Part::Radio, "phase_memory", "PHASE", { 1132, 214, 140, 84 }, Rule::Wave, Rule::Always, 0 },
    { Page::SetupVoice, 4, Part::Switch, "smooth_interp", "SMOOTH", { 976, 300, 146, 56 }, Rule::Wave, Rule::WaveFrames, 0 },
    { Page::SetupVoice, 5, Part::Number, "map.key_low", "LOW", { 8, 443, 104, 168 }, Rule::Always, Rule::Always, 1 },
    { Page::SetupVoice, 6, Part::Number, "map.key_high", "HIGH", { 112, 443, 104, 168 }, Rule::Always, Rule::Always, 1 },
    { Page::SetupVoice, 7, Part::Switch, "map.key_warp", "FEED WARP", { 224, 474, 120, 56 }, Rule::Always, Rule::Always, 1 },
    { Page::SetupVoice, 8, Part::Switch, "map.key_fold", "FOLD", { 224, 530, 120, 56 }, Rule::Wave, Rule::Always, 1 },
    { Page::SetupVoice, 9, Part::Number, "map.vel_low", "LOW", { 368, 443, 104, 168 }, Rule::Always, Rule::Always, 2 },
    { Page::SetupVoice, 10, Part::Number, "map.vel_high", "HIGH", { 472, 443, 104, 168 }, Rule::Always, Rule::Always, 2 },
    { Page::SetupVoice, 11, Part::Switch, "pitch_bend_track", "BEND", { 600, 502, 120, 56 }, Rule::BendPlace, Rule::Bend, 2 },
    { Page::SetupVoice, 12, Part::Dial, "fixed_pitch", "FIXED", { 600, 443, 104, 168 }, Rule::Fixed, Rule::Always, 2 },
    { Page::SetupVoice, 1, Part::List, "ratio_src", "RATIO TO", { 744, 502, 200, 56 }, Rule::Wave, Rule::RatioSource, 3 },
    // ---- SETUP: UNISON
    { Page::SetupUnison, 28, Part::Tab, "SetupVoice", "VOICE", { 560, 8, 116, 40 }, Rule::NotSub, Rule::Always, -1 },
    { Page::SetupUnison, 29, Part::Tab, "SetupUnison", "UNISON", { 684, 8, 116, 40 }, Rule::NotSub, Rule::Always, -1 },
    { Page::SetupUnison, 30, Part::Tab, "SetupSnap", "SNAP", { 808, 8, 116, 40 }, Rule::Wave, Rule::Always, -1 },
    { Page::SetupUnison, 0, Part::Radio, "unison.mode", "DETUNE", { 976, 100, 146, 144 }, Rule::Always, Rule::Voices, 0 },
    { Page::SetupUnison, 2, Part::Radio, "unison.stack_repeat", "REPEAT", { 1132, 100, 140, 84 }, Rule::Always, Rule::StackRepeat, 0 },
    { Page::SetupUnison, 1, Part::List, "unison.stack", "STACK", { 976, 296, 296, 56 }, Rule::Always, Rule::Always, 0 },
    { Page::SetupUnison, 3, Part::Dial, "unison.range", "RANGE", { 8, 443, 104, 168 }, Rule::Always, Rule::Voices, 1 },
    { Page::SetupUnison, 4, Part::Dial, "unison.spread", "WIDTH", { 112, 443, 104, 168 }, Rule::Always, Rule::Voices, 1 },
    { Page::SetupUnison, 5, Part::DialBi, "unison.detune_curve", "CURVE", { 216, 443, 104, 168 }, Rule::Always, Rule::DetuneCurve, 1 },
    { Page::SetupUnison, 6, Part::DialBi, "warp.spread", "WARP 1", { 344, 443, 104, 168 }, Rule::Wave, Rule::Warp1Spread, 2 },
    { Page::SetupUnison, 7, Part::DialBi, "warp2.spread", "WARP 2", { 448, 443, 104, 168 }, Rule::Wave, Rule::Warp2Spread, 2 },
    { Page::SetupUnison, 8, Part::DialBi, "frame_spread", "FRAME", { 552, 443, 104, 168 }, Rule::Wave, Rule::FrameSpread, 2 },
    { Page::SetupUnison, 10, Part::Dial, "sample.uni_span", "SPAN", { 344, 443, 104, 168 }, Rule::FileStart, Rule::FileSpan, 2 },
    // ---- SETUP: SNAP
    { Page::SetupSnap, 28, Part::Tab, "SetupVoice", "VOICE", { 560, 8, 116, 40 }, Rule::NotSub, Rule::Always, -1 },
    { Page::SetupSnap, 29, Part::Tab, "SetupUnison", "UNISON", { 684, 8, 116, 40 }, Rule::NotSub, Rule::Always, -1 },
    { Page::SetupSnap, 30, Part::Tab, "SetupSnap", "SNAP", { 808, 8, 116, 40 }, Rule::Wave, Rule::Always, -1 },
    { Page::SetupSnap, 0, Part::SnapScale, "transpose_snap", "SCALE", { 976, 100, 296, 174 }, Rule::Wave, Rule::Always, -1 },
    { Page::SetupSnap, 31, Part::SnapKeys, "transpose_snap", "PLAY THE SCALE", { 8, 498, 260, 64 }, Rule::Wave, Rule::Always, -1 },
    { Page::SetupSnap, 2, Part::SnapNote, "transpose_snap", "SNAP PLAYED NOTES", { 312, 502, 260, 56 }, Rule::Wave, Rule::ScaleSet, -1 },
    { Page::SetupSnap, 14, Part::SnapRoot, "transpose_snap", "NOTE", { 616, 502, 200, 56 }, Rule::Wave, Rule::ScaleRoot, -1 },
    // ---- SAMPLE: REGION
    { Page::SampleRegion, 28, Part::Tab, "SampleRegion", "REGION", { 560, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::SampleRegion, 29, Part::Tab, "SampleSlices", "SLICES", { 684, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::SampleRegion, 0, Part::Radio, "sample.loop_mode", "LOOP", { 976, 100, 146, 144 }, Rule::Always, Rule::Always, 0 },
    { Page::SampleRegion, 2, Part::Switch, "sample.reverse", "REVERSE", { 1132, 100, 140, 56 }, Rule::Always, Rule::Always, 0 },
    { Page::SampleRegion, 3, Part::Switch, "sample.normalize", "NORMALIZE", { 1132, 156, 140, 56 }, Rule::Always, Rule::Always, 0 },
    { Page::SampleRegion, 4, Part::Dial, "sample.start", "START", { 8, 443, 104, 168 }, Rule::Always, Rule::RegionStart, 1 },
    { Page::SampleRegion, 5, Part::Dial, "sample.end", "END", { 112, 443, 104, 168 }, Rule::Always, Rule::RegionEnd, 1 },
    { Page::SampleRegion, 13, Part::Dial, "sample.fade_edges", "FADE", { 216, 443, 104, 168 }, Rule::Always, Rule::Always, 1 },
    { Page::SampleRegion, 6, Part::Dial, "sample.loop_start", "START", { 344, 443, 104, 168 }, Rule::Always, Rule::LoopOn, 2 },
    { Page::SampleRegion, 7, Part::Dial, "sample.loop_end", "END", { 448, 443, 104, 168 }, Rule::Always, Rule::LoopOn, 2 },
    { Page::SampleRegion, 8, Part::Dial, "sample.loop_xfade", "XFADE", { 552, 443, 104, 168 }, Rule::Always, Rule::LoopXfade, 2 },
    { Page::SampleRegion, 10, Part::Switch, "sample.loop_exit", "EXIT ON RELEASE", { 664, 502, 160, 56 }, Rule::Always, Rule::LoopExit, 3 },
    { Page::SampleRegion, 12, Part::Number, "sample.root", "ROOT", { 848, 443, 104, 168 }, Rule::Always, Rule::KeyTrack, 3 },
    // ---- SAMPLE: SLICES
    { Page::SampleSlices, 28, Part::Tab, "SampleRegion", "REGION", { 560, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::SampleSlices, 29, Part::Tab, "SampleSlices", "SLICES", { 684, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::SampleSlices, 0, Part::Radio, "sample.slice_mode", "SLICES", { 976, 100, 146, 84 }, Rule::Always, Rule::Always, 0 },
    { Page::SampleSlices, 2, Part::Radio, "sample.slice_play", "PLAY", { 976, 244, 146, 54 }, Rule::Always, Rule::SliceAny, 0 },
    { Page::SampleSlices, 3, Part::Radio, "sample.scan_range", "SCAN RANGE", { 1132, 100, 140, 114 }, Rule::Always, Rule::FreeScan, 0 },
    { Page::SampleSlices, 4, Part::Dial, "sample.slice_threshold", "THRESHOLD", { 8, 443, 136, 168 }, Rule::Always, Rule::SliceAuto, 1 },
    { Page::SampleSlices, 5, Part::Number, "sample.slice_root", "FIRST KEY", { 144, 443, 120, 168 }, Rule::Always, Rule::SliceAny, 1 },
    { Page::SampleSlices, 6, Part::DialBi, "sample.slice", "SLICE", { 264, 443, 104, 168 }, Rule::Always, Rule::SliceOne, 1 },
    { Page::SampleSlices, 9, Part::Switch, "sample.scan_to_bpm", "FIT TO BPM", { 392, 502, 160, 56 }, Rule::Always, Rule::Always, 2 },
    { Page::SampleSlices, 10, Part::Dial, "sample.length_beats", "BEATS", { 560, 443, 104, 168 }, Rule::Always, Rule::ToBpm, 2 },
    // ---- GRAINS: CLOUD
    { Page::GrainCloud, 28, Part::Tab, "GrainCloud", "CLOUD", { 560, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainCloud, 29, Part::Tab, "GrainWindow", "WINDOW", { 684, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainCloud, 30, Part::Tab, "GrainWarp", "WARP", { 808, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainCloud, 0, Part::Radio, "gran.density_mode", "DENSITY", { 976, 100, 146, 84 }, Rule::Always, Rule::Always, 0 },
    { Page::GrainCloud, 2, Part::Radio, "gran.length_mode", "LENGTH", { 1132, 100, 140, 84 }, Rule::Always, Rule::Always, 0 },
    { Page::GrainCloud, 3, Part::Radio, "gran.spawn_pattern", "SPAWN", { 976, 244, 146, 114 }, Rule::Always, Rule::Always, 0 },
    { Page::GrainCloud, 4, Part::Dial, "gran.density", "DENSITY", { 8, 443, 104, 168 }, Rule::DensityFree, Rule::Always, 1 },
    { Page::GrainCloud, 5, Part::Dial, "gran.density_beat", "DENSITY", { 8, 443, 104, 168 }, Rule::DensitySync, Rule::Always, 1 },
    { Page::GrainCloud, 6, Part::Dial, "gran.density_grains", "GRAINS", { 8, 443, 104, 168 }, Rule::DensityGrains, Rule::Always, 1 },
    { Page::GrainCloud, 7, Part::Dial, "gran.length", "LENGTH", { 112, 443, 104, 168 }, Rule::LengthFree, Rule::Always, 1 },
    { Page::GrainCloud, 8, Part::Dial, "gran.length_beat", "LENGTH", { 112, 443, 104, 168 }, Rule::LengthSync, Rule::Always, 1 },
    { Page::GrainCloud, 9, Part::Dial, "gran.length_percent", "LENGTH", { 112, 443, 104, 168 }, Rule::LengthPercent, Rule::Always, 1 },
    { Page::GrainCloud, 10, Part::Dial, "gran.max_grains", "MAX", { 216, 443, 104, 168 }, Rule::Always, Rule::Always, 1 },
    { Page::GrainCloud, 11, Part::Switch, "gran.jump_start", "JUMP", { 328, 502, 120, 56 }, Rule::Always, Rule::Always, 1 },
    { Page::GrainCloud, 13, Part::Switch, "sample.manual", "MANUAL", { 472, 474, 120, 56 }, Rule::Always, Rule::Always, 2 },
    { Page::GrainCloud, 15, Part::Switch, "sample.scan_keytrack", "KEY TRACK", { 472, 530, 120, 56 }, Rule::Always, Rule::GrainScan, 2 },
    { Page::GrainCloud, 17, Part::Dial, "sample.loop_xfade", "XFADE", { 616, 443, 104, 168 }, Rule::Always, Rule::GrainLoop, 3 },
    { Page::GrainCloud, 12, Part::Dial, "gran.length", "PER TIME", { 744, 443, 104, 168 }, Rule::GrainBase, Rule::Always, 3 },
    // ---- GRAINS: WINDOW
    { Page::GrainWindow, 28, Part::Tab, "GrainCloud", "CLOUD", { 560, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWindow, 29, Part::Tab, "GrainWindow", "WINDOW", { 684, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWindow, 30, Part::Tab, "GrainWarp", "WARP", { 808, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWindow, 0, Part::Radio, "gran.window_shape", "SHAPE", { 976, 100, 296, 144 }, Rule::Always, Rule::Always, 0 },
    { Page::GrainWindow, 2, Part::Dial, "gran.window_amount", "AMOUNT", { 8, 443, 104, 168 }, Rule::Always, Rule::Always, 1 },
    { Page::GrainWindow, 3, Part::DialBi, "gran.window_skew", "SKEW", { 112, 443, 104, 168 }, Rule::Always, Rule::WindowSkew, 1 },
    { Page::GrainWindow, 4, Part::Dial, "gran.rand_window", "AMOUNT", { 240, 443, 104, 168 }, Rule::Always, Rule::Always, 1 },
    { Page::GrainWindow, 5, Part::Dial, "gran.rand_skew", "SKEW", { 344, 443, 104, 168 }, Rule::Always, Rule::WindowSkew, 1 },
    // ---- GRAINS: WARP
    { Page::GrainWarp, 28, Part::Tab, "GrainCloud", "CLOUD", { 560, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWarp, 29, Part::Tab, "GrainWindow", "WINDOW", { 684, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWarp, 30, Part::Tab, "GrainWarp", "WARP", { 808, 8, 116, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWarp, 1, Part::List, "warp.type", "WARP 1", { 8, 502, 200, 56 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWarp, 2, Part::Dial, "warp.amount", "AMOUNT", { 216, 443, 104, 168 }, Rule::Always, Rule::Warp1Value, 0 },
    { Page::GrainWarp, 3, Part::Dial, "warp.phase", "VAR", { 320, 443, 104, 168 }, Rule::Always, Rule::Warp1Var, 0 },
    { Page::GrainWarp, 4, Part::Dial, "gran.rand_warp", "RANDOM", { 424, 443, 104, 168 }, Rule::Always, Rule::GrainWarp1, 0 },
    { Page::GrainWarp, 14, Part::List, "warp2.type", "WARP 2", { 552, 502, 200, 56 }, Rule::Always, Rule::Always, -1 },
    { Page::GrainWarp, 5, Part::Dial, "warp2.amount", "AMOUNT", { 760, 443, 104, 168 }, Rule::Always, Rule::Warp2Value, 1 },
    { Page::GrainWarp, 6, Part::Dial, "warp2.phase", "VAR", { 864, 443, 104, 168 }, Rule::Always, Rule::Warp2Var, 1 },
    { Page::GrainWarp, 7, Part::Dial, "gran.rand_warp2", "RANDOM", { 968, 443, 104, 168 }, Rule::Always, Rule::GrainWarp2, 1 },
    // ---- FRAME MAP
    { Page::FrameMap, 0, Part::Radio, "remap.slot", "CURVE", { 976, 100, 146, 114 }, Rule::Always, Rule::Remapped, 0 },
    { Page::FrameMap, 2, Part::Switch, "remap.on", "REMAP", { 1132, 100, 140, 56 }, Rule::Always, Rule::WaveFrames, 0 },
    { Page::FrameMap, 1, Part::List, "morph.type", "TYPE", { 240, 502, 200, 56 }, Rule::Always, Rule::Always, -1 },
    { Page::FrameMap, 3, Part::Dial, "remap.rise", "RISE", { 8, 443, 104, 168 }, Rule::Always, Rule::Remapped, 1 },
    { Page::FrameMap, 4, Part::Dial, "remap.fall", "FALL", { 112, 443, 104, 168 }, Rule::Always, Rule::Remapped, 1 },
    { Page::FrameMap, 5, Part::Dial, "morph.amount", "AMOUNT", { 448, 443, 104, 168 }, Rule::Always, Rule::MorphOn, 1 },
    { Page::FrameMap, 6, Part::DialBi, "morph.spread", "SPREAD", { 552, 443, 104, 168 }, Rule::Always, Rule::MorphVoices, 1 },
    // ---- the envelope of a multisample
    { Page::MultiEnv, 0, Part::Switch, "multi.override", "USE THIS ENVELOPE", { 932, 4, 264, 48 }, Rule::Always, Rule::Always, -1 },
    { Page::MultiEnv, 29, Part::Fit, "", "", { 1232, 8, 40, 40 }, Rule::Always, Rule::Always, -1 },
    { Page::MultiEnv, 2, Part::Dial, "multi.delay", "DELAY", { 8, 443, 104, 168 }, Rule::Always, Rule::OwnEnvelope, 0 },
    { Page::MultiEnv, 3, Part::Dial, "multi.attack", "ATTACK", { 112, 443, 104, 168 }, Rule::Always, Rule::OwnEnvelope, 0 },
    { Page::MultiEnv, 4, Part::Dial, "multi.hold", "HOLD", { 216, 443, 104, 168 }, Rule::Always, Rule::OwnEnvelope, 0 },
    { Page::MultiEnv, 5, Part::Dial, "multi.decay", "DECAY", { 320, 443, 104, 168 }, Rule::Always, Rule::OwnEnvelope, 0 },
    { Page::MultiEnv, 6, Part::Dial, "multi.sustain", "SUSTAIN", { 424, 443, 104, 168 }, Rule::Always, Rule::OwnEnvelope, 1 },
    { Page::MultiEnv, 7, Part::Dial, "multi.release", "RELEASE", { 528, 443, 104, 168 }, Rule::Always, Rule::OwnEnvelope, 1 },
    // ---- SPECTRAL
    { Page::Spectral, 0, Part::Switch, "sample.manual", "MANUAL", { 976, 96, 146, 56 }, Rule::Always, Rule::Always, 0 },
    { Page::Spectral, 2, Part::Switch, "sample.scan_keytrack", "KEY TRACK", { 1132, 96, 140, 56 }, Rule::Always, Rule::SpectralScan, 0 },
    { Page::Spectral, 3, Part::Switch, "spec.phase_lock", "PHASE LOCK", { 976, 152, 146, 56 }, Rule::Always, Rule::Always, 0 },
    { Page::Spectral, 4, Part::Switch, "spec.transients", "TRANSIENTS", { 1132, 152, 140, 56 }, Rule::Always, Rule::Always, 0 },
    { Page::Spectral, 5, Part::Switch, "spec.flt_use", "WAVETABLE", { 976, 252, 146, 56 }, Rule::Always, Rule::Always, 1 },
    { Page::Spectral, 1, Part::List, "spec.flt_table", "TABLE", { 976, 308, 296, 56 }, Rule::Always, Rule::FilterTable, 1 },
    { Page::Spectral, 6, Part::Dial, "spec.freq_lo", "LOW", { 8, 443, 104, 168 }, Rule::Always, Rule::Always, 2 },
    { Page::Spectral, 7, Part::Dial, "spec.freq_hi", "HIGH", { 112, 443, 104, 168 }, Rule::Always, Rule::Always, 2 },
    { Page::Spectral, 8, Part::DialBi, "spec.freq_shift", "SHIFT", { 216, 443, 104, 168 }, Rule::Always, Rule::Always, 2 },
    { Page::Spectral, 9, Part::Switch, "spec.lohi_smooth", "SMOOTH", { 328, 474, 130, 56 }, Rule::Always, Rule::Always, 2 },
    { Page::Spectral, 10, Part::Switch, "spec.lohi_post_warp", "AFTER WARP", { 328, 530, 130, 56 }, Rule::Always, Rule::Always, -1 },
    { Page::Spectral, 11, Part::DialBi, "spec.cut", "OFFSET", { 482, 443, 104, 168 }, Rule::Always, Rule::FilterCurve, 3 },
    { Page::Spectral, 12, Part::Dial, "spec.mix", "MIX", { 586, 443, 104, 168 }, Rule::Always, Rule::FilterCurve, 3 },
    { Page::Spectral, 13, Part::Dial, "spec.flt_frame", "FRAME", { 690, 443, 104, 168 }, Rule::Always, Rule::FilterFrames, 3 },
};

constexpr Group kGroups[] {
    { Page::SetupVoice, -1, "ENVELOPE", { 976, 64, 146, 180 } },
    { Page::SetupVoice, 22, "PITCH", { 1132, 64, 140, 90 } },
    { Page::SetupVoice, 23, "PHASE", { 1132, 178, 140, 120 } },
    { Page::SetupVoice, 24, "FRAMES", { 976, 268, 146, 88 } },
    { Page::SetupVoice, -1, "KEYS", { 8, 408, 336, 212 } },
    { Page::SetupVoice, -1, "VELOCITY", { 368, 408, 208, 212 } },
    { Page::SetupVoice, 25, "NOTES", { 600, 408, 120, 212 } },
    { Page::SetupVoice, 27, "RATIO TO", { 744, 408, 200, 212 } },
    { Page::SetupUnison, 22, "DETUNE", { 976, 64, 146, 180 } },
    { Page::SetupUnison, 23, "REPEAT", { 1132, 64, 140, 120 } },
    { Page::SetupUnison, 24, "STACK", { 976, 268, 296, 84 } },
    { Page::SetupUnison, 25, "UNISON", { 8, 408, 312, 212 } },
    { Page::SetupUnison, 26, "VOICE SPREAD", { 344, 408, 312, 212 } },
    { Page::SetupSnap, -1, "SCALE", { 976, 64, 296, 210 } },
    { Page::SetupSnap, -1, "SET FROM THE KEYS", { 8, 408, 280, 212 } },
    { Page::SetupSnap, 22, "NOTES", { 312, 408, 280, 212 } },
    { Page::SetupSnap, 23, "ROOT", { 616, 408, 200, 212 } },
    { Page::SampleRegion, -1, "LOOP", { 976, 64, 146, 180 } },
    { Page::SampleRegion, -1, "SAMPLE", { 1132, 64, 140, 148 } },
    { Page::SampleRegion, -1, "REGION", { 8, 408, 312, 212 } },
    { Page::SampleRegion, -1, "LOOP", { 344, 408, 480, 212 } },
    { Page::SampleRegion, 22, "PITCH", { 848, 408, 104, 212 } },
    { Page::SampleSlices, -1, "SLICES", { 976, 64, 146, 120 } },
    { Page::SampleSlices, -1, "PLAY", { 976, 208, 146, 90 } },
    { Page::SampleSlices, -1, "SCAN RANGE", { 1132, 64, 140, 150 } },
    { Page::SampleSlices, -1, "SLICE", { 8, 408, 360, 212 } },
    { Page::SampleSlices, -1, "TEMPO", { 392, 408, 272, 212 } },
    { Page::GrainCloud, -1, "DENSITY", { 976, 64, 146, 120 } },
    { Page::GrainCloud, -1, "LENGTH", { 1132, 64, 140, 120 } },
    { Page::GrainCloud, -1, "SPAWN", { 976, 208, 146, 150 } },
    { Page::GrainCloud, -1, "CLOUD", { 8, 408, 440, 212 } },
    { Page::GrainCloud, -1, "PLAY HEAD", { 472, 408, 120, 212 } },
    { Page::GrainCloud, 22, "LOOP", { 616, 408, 104, 212 } },
    { Page::GrainCloud, 23, "RATE", { 744, 408, 104, 212 } },
    { Page::GrainWindow, -1, "SHAPE", { 976, 64, 296, 180 } },
    { Page::GrainWindow, -1, "WINDOW", { 8, 408, 208, 212 } },
    { Page::GrainWindow, -1, "RANDOM", { 240, 408, 208, 212 } },
    { Page::GrainWarp, -1, "WARP 1", { 8, 408, 520, 212 } },
    { Page::GrainWarp, -1, "WARP 2", { 552, 408, 520, 212 } },
    { Page::FrameMap, -1, "CURVE", { 976, 64, 146, 150 } },
    { Page::FrameMap, -1, "MAP", { 1132, 64, 140, 92 } },
    { Page::FrameMap, -1, "FRAME GLIDE", { 8, 408, 208, 212 } },
    { Page::FrameMap, -1, "SPECTRAL MORPH", { 240, 408, 416, 212 } },
    { Page::MultiEnv, -1, "ENVELOPE", { 8, 408, 624, 212 } },
    { Page::Spectral, -1, "PLAY HEAD", { 976, 64, 296, 144 } },
    { Page::Spectral, -1, "FILTER TABLE", { 976, 220, 296, 144 } },
    { Page::Spectral, -1, "BAND", { 8, 408, 450, 212 } },
    { Page::Spectral, -1, "FILTER", { 482, 408, 312, 212 } },
};

constexpr int kNumControls = static_cast<int> (sizeof kControls / sizeof kControls[0]), kNumGroups = static_cast<int> (sizeof kGroups / sizeof kGroups[0]);
constexpr bool inside (const Rect& outer, const Rect& r) noexcept { return r.x >= outer.x && r.y >= outer.y && r.right() <= outer.right() && r.bottom() <= outer.bottom(); }
/** The window of a page. The unison page of a type without the DETUNE and STACK columns, the grain warps and the envelope have the whole width. */
constexpr Rect windowOf (Page page, bool wave) noexcept { return page == Page::MultiEnv || page == Page::GrainWarp || (page == Page::SetupUnison && ! wave) ? kWideWindow : kWindow; }
}
