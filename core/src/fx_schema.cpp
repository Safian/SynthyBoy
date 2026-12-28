// SynthyBoy - core: the effect schema, the parameters of every effect type.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A row describes parameter K of a type: key, name, range, curve, unit, default and choice names. The rows are no parameters of the synthesizer:
// a slot of the effect pool holds the normalised value of row K in fxiNN.pKK.

#include "param_rows.h"
#include "synthyboy/fx_types.h"

namespace synthyboy
{
namespace
{
using namespace rows;

constexpr const char* const kFxSync[] = { "Free (Hz)", "Tempo", "Tempo dotted", "Tempo triplet" };
constexpr const char* const kDelayStyles[] = { "Mono", "Stereo", "Ping pong", "Mid ping pong",
                                                "Tap->Delay" };
constexpr const char* const kDistortionTypes[] = { "Soft clip", "Hard clip", "Linear fold", "Sine fold", "Bit crush", "Down sample",
                                                   "Tube", "Diode 1", "Diode 2", "Zero-Square", "Asym", "Rectify", "X-Shaper", "X-Shaper (Asym)",
                                                   "Overdrive", "Soft saturation", "Stomp box", "Sine shaper", "Tape" };
constexpr const char* const kDistortionFilterOrder[] = { "None", "Pre", "Post" };
constexpr const char* const kEqLowModes[] = { "Shelf", "High pass" };
constexpr const char* const kEqBandModes[] = { "Peak", "Notch" };
constexpr const char* const kPassModes[] = { "Low pass", "High pass" };
constexpr const char* const kEqHighModes[] = { "Shelf", "Low pass" };
constexpr const char* const kEqBand2Modes[] = { "Off", "Peak", "Notch" };
constexpr const char* const kConvolveImpulses[] = { "None", "Preset IR 1", "Preset IR 2", "Preset IR 3", "Preset IR 4" };
constexpr const char* const kReverbTypes[] = { "Plate", "Hall", "Vintage", "Space", "Abyss" };

#define SB_COMP(KEY, NAME, DEADBAND) \
    cont ("compressor." KEY ".gain", "Compressor " NAME " Gain", "FX / Compressor", -24.0f, 24.0f, 0.0f, Unit::dB, kMod), \
    SB_PCT_RANGE ("compressor." KEY ".threshold", "Compressor " NAME " Threshold", "FX / Compressor", 0.0f, 200.0f, 100.0f, kMod), \
    cont ("compressor." KEY ".deadband", "Compressor " NAME " Deadband", "FX / Compressor", 3.0f, 24.0f, DEADBAND, Unit::dB, kMod), \
    SB_PCT ("compressor." KEY ".ratio", "Compressor " NAME " Ratio", "FX / Compressor", 100.0f, kMod), \
    SB_PCT ("compressor." KEY ".upward", "Compressor " NAME " Upward Ratio", "FX / Compressor", 100.0f, kMod)

#define SB_EQ(KEY, NAME, MODES, CUTOFF) \
    pick ("eq." KEY ".mode", "EQ " NAME " Mode", "FX / EQ", MODES, 0), \
    logc ("eq." KEY ".cutoff", "EQ " NAME " Cutoff", "FX / EQ", 21.5332f, 20000.0f, CUTOFF, Unit::Hz, kMod), \
    cont ("eq." KEY ".gain", "EQ " NAME " Gain", "FX / EQ", -24.0f, 24.0f, 0.0f, Unit::dB, kMod), \
    SB_PCT ("eq." KEY ".resonance", "EQ " NAME " Resonance", "FX / EQ", 60.0f, kMod)

// chorus
constexpr ParamInfo kChorus[] = {
    SB_PCT ("chorus.mix", "Chorus Mix", "FX / Chorus", 50.0f, kMod),
    cont ("chorus.rate", "Chorus Rate", "FX / Chorus", 0.0f, 20.0f, 0.078125f, Unit::Hz, kMod, 2, 0.25f),
    pick ("chorus.sync", "Chorus Sync", "FX / Chorus", kFxSync, 0),
    window ("chorus.division", "Chorus Rate BPM", "FX / Chorus", kDivisions, 0, 11, 8),
    cont ("chorus.depth", "Chorus Depth", "FX / Chorus", 0.0f, 26.0f, 26.0f, Unit::ms, kMod, 1, 0.5f),
    SB_PCT_RANGE ("chorus.feedback", "Chorus Feedback", "FX / Chorus", 0.0f, 95.0f, 9.5f, kMod),
    cont ("chorus.delay1", "Chorus Delay 1", "FX / Chorus", 0.0f, 20.0f, 5.0f, Unit::ms, kMod, 1, 0.5f),
    cont ("chorus.delay2", "Chorus Delay 2", "FX / Chorus", 0.0f, 20.0f, 0.0f, Unit::ms, kMod, 1, 0.5f),
    logc ("chorus.filter_cutoff", "Chorus Filter Cutoff", "FX / Chorus", 50.0f, 20000.0f, 1000.0f, Unit::Hz, kMod),
    fxLevel ("chorus.level", "Chorus Level", "FX / Chorus"),
    cont ("chorus.start_phase", "Chorus Start Phase", "FX / Chorus", 0.0f, 360.0f, 0.0f, Unit::degrees, kAuto, 1),
    pick ("chorus.filter_mode", "Chorus Filter Mode", "FX / Chorus", kPassModes, 0)
};

// compressor
constexpr ParamInfo kCompressor[] = {
    SB_PCT ("compressor.mix", "Compressor Mix", "FX / Compressor", 100.0f, kMod),
    cont ("compressor.attack", "Compressor Attack", "FX / Compressor", 0.1f, 1000.0f, 90.1f, Unit::ms, kMod, 1, 0.5f),
    cont ("compressor.release", "Compressor Release", "FX / Compressor", 0.1f, 1000.0f, 90.1f, Unit::ms, kMod, 1, 0.5f),
    SB_COMP ("low", "Low", 7.0f),
    SB_COMP ("mid", "Mid", 11.6f),
    SB_COMP ("high", "High", 5.3f),
    fxLevel ("compressor.level", "Compressor Level", "FX / Compressor"),
    logc ("compressor.crossover_low", "Compressor Low Crossover", "FX / Compressor", 20.0f, 5000.0f, 128.3f, Unit::Hz, kMod, 0),
    logc ("compressor.crossover_high", "Compressor High Crossover", "FX / Compressor", 300.0f, 18000.0f, 2500.0f, Unit::Hz, kMod, 0),
    onOff ("compressor.multiband", "Compressor Multiband", "FX / Compressor", false),
    SB_PCT ("compressor.threshold", "Compressor Threshold", "FX / Compressor", 50.0f, kMod),
    logc ("compressor.ratio", "Compressor Ratio", "FX / Compressor", 1.0f, 64.0f, 4.0f, Unit::none, kMod),
    cont ("compressor.makeup", "Compressor Makeup", "FX / Compressor", 1.0f, 31.0f, 1.0f, Unit::none, kMod, 2, 0.5f),
    onOff ("compressor.align_dry", "Compressor Align Dry", "FX / Compressor", true),
    SB_PCT ("compressor.upward", "Compressor Upward Ratio", "FX / Compressor", 0.0f, kMod)
};

// delay
constexpr ParamInfo kDelay[] = {
    SB_PCT ("delay.mix", "Delay Mix", "FX / Delay", 30.0f, kMod),
    SB_PCT ("delay.feedback", "Delay Feedback", "FX / Delay", 40.0f, kMod),
    cont ("delay.time", "Delay Time", "FX / Delay", 1.0f, 501.0f, 62.36f, Unit::ms, kMod, 1, 0.25f),
    cont ("delay.time2", "Delay Time 2", "FX / Delay", 1.0f, 501.0f, 77.31f, Unit::ms, kMod, 1, 0.25f),
    pick ("delay.sync", "Delay Sync", "FX / Delay", kFxSync, 1),
    window ("delay.division", "Delay Time BPM", "FX / Delay", kDivisions, 4, 9, 4),
    window ("delay.division2", "Delay Time 2 BPM", "FX / Delay", kDivisions, 4, 9, 4),
    pick ("delay.style", "Delay Style", "FX / Delay", kDelayStyles, 1),
    logc ("delay.filter_cutoff", "Delay Filter Cutoff", "FX / Delay", 40.0f, 18000.0f, 848.528f, Unit::Hz, kMod),
    cont ("delay.filter_spread", "Delay Filter Bandwidth", "FX / Delay", 0.75f, 8.25f, 6.74923f, Unit::none, kMod, 2),
    fxLevel ("delay.level", "Delay Level", "FX / Delay"),
    onOff ("delay.hq", "Delay High Quality", "FX / Delay", true),
    cont ("delay.offset", "Delay Offset", "FX / Delay", 0.5f, 1.5f, 1.0f, Unit::none, kMod, 3),
    cont ("delay.offset_left", "Delay Offset Left", "FX / Delay", 0.5f, 1.5f, 1.0f, Unit::none, kMod, 3)
};

// distortion
constexpr ParamInfo kDistortion[] = {
    pick ("distortion.type", "Distortion Type", "FX / Distortion", kDistortionTypes, 0),
    SB_PCT ("distortion.drive", "Distortion Drive", "FX / Distortion", 25.0f, kMod),
    SB_PCT ("distortion.mix", "Distortion Mix", "FX / Distortion", 100.0f, kMod),
    pick ("distortion.filter_order", "Distortion Filter Order", "FX / Distortion", kDistortionFilterOrder, 0),
    logc ("distortion.filter_cutoff", "Distortion Filter Cutoff", "FX / Distortion", 8.1757989f, 13289.75f, 424.98f, Unit::Hz, kMod),
    cont ("distortion.filter_resonance", "Distortion Filter Q", "FX / Distortion", 0.075f, 7.575f, 1.95f, Unit::none, kMod, 2, 0.5f),
    SB_PCT ("distortion.filter_blend", "Distortion Filter Blend", "FX / Distortion", 0.0f, kMod),
    fxLevel ("distortion.level", "Distortion Level", "FX / Distortion"),
    whole ("distortion.stages", "Distortion Stages", "FX / Distortion", 1.0f, 16.0f, 1.0f, Unit::none, kAuto),
    SB_PCT_RANGE ("distortion.filter_keytrack", "Distortion Filter Key Track", "FX / Distortion", -100.0f, 100.0f, 0.0f, kMod)
};

// eq
constexpr ParamInfo kEQ[] = {
    SB_EQ ("low", "Low", kEqLowModes, 209.6f),
    SB_EQ ("mid", "Mid", kEqBandModes, 1000.0f),
    SB_EQ ("high", "High", kEqHighModes, 2040.7f),
    fxLevel ("eq.level", "EQ Level", "FX / EQ"),
    SB_EQ ("mid2", "Mid 2", kEqBand2Modes, 3000.0f)
};

// fx filter
constexpr ParamInfo kFxFilter[] = {
    SB_FILTER ("fxfilter", "FX Filter", "FX Filter", 8.175799f, 19912.13f, 403.482f, 0.0f)
};

// flanger
constexpr ParamInfo kFlanger[] = {
    SB_PCT ("flanger.mix", "Flanger Mix", "FX / Flanger", 100.0f, kMod),
    SB_PCT ("flanger.feedback", "Flanger Feedback", "FX / Flanger", 50.0f, kMod),
    cont ("flanger.rate", "Flanger Rate", "FX / Flanger", 0.0f, 20.0f, 0.078125f, Unit::Hz, kMod, 2, 0.25f),
    pick ("flanger.sync", "Flanger Sync", "FX / Flanger", kFxSync, 0),
    window ("flanger.division", "Flanger Rate BPM", "FX / Flanger", kDivisions, 0, 11, 8),
    SB_PCT ("flanger.depth", "Flanger Depth", "FX / Flanger", 100.0f, kMod),
    cont ("flanger.phase_offset", "Flanger Phase Offset", "FX / Flanger", 0.0f, 360.0f, 180.0f, Unit::degrees, kMod, 0),
    fxLevel ("flanger.level", "Flanger Level", "FX / Flanger"),
    cont ("flanger.start_phase", "Flanger Start Phase", "FX / Flanger", 0.0f, 360.0f, 0.0f, Unit::degrees, kAuto, 1)
};

// phaser
constexpr ParamInfo kPhaser[] = {
    SB_PCT ("phaser.mix", "Phaser Mix", "FX / Phaser", 100.0f, kMod),
    SB_PCT ("phaser.feedback", "Phaser Feedback", "FX / Phaser", 80.0f, kMod),
    cont ("phaser.rate", "Phaser Rate", "FX / Phaser", 0.0f, 20.0f, 0.078125f, Unit::Hz, kMod, 2, 0.25f),
    pick ("phaser.sync", "Phaser Sync", "FX / Phaser", kFxSync, 0),
    window ("phaser.division", "Phaser Rate BPM", "FX / Phaser", kDivisions, 0, 11, 8),
    SB_PCT ("phaser.depth", "Phaser Depth", "FX / Phaser", 50.0f, kMod),
    logc ("phaser.center", "Phaser Frequency", "FX / Phaser", 20.0f, 18000.0f, 600.0f, Unit::Hz, kMod),
    whole ("phaser.poles", "Phaser Poles", "FX / Phaser", 1.0f, 18.0f, 4.0f, Unit::none, kMod),
    cont ("phaser.phase_offset", "Phaser Phase Offset", "FX / Phaser", 0.0f, 360.0f, 180.0f, Unit::degrees, kMod, 0),
    fxLevel ("phaser.level", "Phaser Level", "FX / Phaser"),
    SB_PCT ("phaser.depth2", "Phaser Depth 2", "FX / Phaser", 50.0f, kMod),
    cont ("phaser.start_phase", "Phaser Start Phase", "FX / Phaser", 0.0f, 360.0f, 0.0f, Unit::degrees, kAuto, 1)
};

// reverb
constexpr ParamInfo kReverb[] = {
    pick ("reverb.type", "Reverb Type", "FX / Reverb", kReverbTypes, 1),
    SB_PCT ("reverb.mix", "Reverb Mix", "FX / Reverb", 20.0f, kMod),
    SB_PCT ("reverb.size", "Reverb Size", "FX / Reverb", 35.0f, kMod),
    SB_PCT ("reverb.decay", "Reverb Decay", "FX / Reverb", 35.0f, kMod),
    cont ("reverb.predelay", "Reverb Pre-delay", "FX / Reverb", 0.0f, 2500.0f, 0.0f, Unit::ms, kMod, 1, 0.3f),
    SB_PCT ("reverb.low_cut", "Reverb Low Cut", "FX / Reverb", 0.0f, kMod),
    SB_PCT ("reverb.high_cut", "Reverb High Cut", "FX / Reverb", 35.0f, kMod),
    SB_PCT ("reverb.tone", "Reverb Tone", "FX / Reverb", 70.0f, kMod),
    SB_PCT ("reverb.shape", "Reverb Shape", "FX / Reverb", 70.0f, kMod),
    SB_PCT ("reverb.rate", "Reverb Rate", "FX / Reverb", 25.0f, kMod),
    SB_PCT ("reverb.width", "Reverb Width", "FX / Reverb", 20.0f, kMod),
    SB_PCT ("reverb.scale_a", "Reverb Scale A", "FX / Reverb", 70.0f, kMod),
    SB_PCT ("reverb.scale_b", "Reverb Scale B", "FX / Reverb", 70.0f, kMod),
    fxLevel ("reverb.level", "Reverb Level", "FX / Reverb")
};

// hyper dimension
constexpr ParamInfo kHyperDimension[] = {
    SB_PCT ("hyperdim.rate", "Hyper Rate", "FX / Hyper Dimension", 40.0f, kMod),
    whole ("hyperdim.unison", "Hyper Unison", "FX / Hyper Dimension", 0.0f, 7.0f, 4.0f, Unit::voices, kAuto),
    SB_PCT ("hyperdim.detune", "Hyper Detune", "FX / Hyper Dimension", 25.0f, kMod),
    onOff ("hyperdim.retrig", "Hyper Retrigger", "FX / Hyper Dimension", false),
    SB_PCT ("hyperdim.mix", "Hyper Mix", "FX / Hyper Dimension", 50.0f, kMod),
    SB_PCT ("hyperdim.dim_size", "Dimension Size", "FX / Hyper Dimension", 50.0f, kMod),
    SB_PCT ("hyperdim.dim_mix", "Dimension Mix", "FX / Hyper Dimension", 0.0f, kMod),
    fxLevel ("hyperdim.level", "Hyper Dimension Level", "FX / Hyper Dimension"),
    cont ("hyperdim.lfo_l0", "Hyper Voice 1 Start Phase L", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_l1", "Hyper Voice 2 Start Phase L", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_l2", "Hyper Voice 3 Start Phase L", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_l3", "Hyper Voice 4 Start Phase L", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_l4", "Hyper Voice 5 Start Phase L", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_l5", "Hyper Voice 6 Start Phase L", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_l6", "Hyper Voice 7 Start Phase L", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_r0", "Hyper Voice 1 Start Phase R", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_r1", "Hyper Voice 2 Start Phase R", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_r2", "Hyper Voice 3 Start Phase R", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_r3", "Hyper Voice 4 Start Phase R", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_r4", "Hyper Voice 5 Start Phase R", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_r5", "Hyper Voice 6 Start Phase R", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4),
    cont ("hyperdim.lfo_r6", "Hyper Voice 7 Start Phase R", "FX / Hyper Dimension", -1.0f, 1.0f, -1.0f, Unit::none, kAuto, 4)
};

// utility
constexpr ParamInfo kUtility[] = {
    onOff ("utility.polarity_l", "Utility Polarity Left", "FX / Utility", false),
    onOff ("utility.polarity_r", "Utility Polarity Right", "FX / Utility", false),
    logc ("utility.lpf", "Utility Low Pass", "FX / Utility", 50.0f, 20000.0f, 20000.0f, Unit::Hz, kMod),
    logc ("utility.hpf", "Utility High Pass", "FX / Utility", 1.0f, 400.0f, 1.0f, Unit::Hz, kMod),
    onOff ("utility.mono_bass", "Utility Mono Bass", "FX / Utility", false),
    logc ("utility.mono_freq", "Utility Mono Bass Frequency", "FX / Utility", 20.25f, 400.0f, 90.0f, Unit::Hz, kMod),
    cont ("utility.width", "Utility Width", "FX / Utility", 0.0f, 800.0f, 100.0f, Unit::percent, kMod, 1, 1.0f / 3.0f),
    SB_PCT_RANGE ("utility.pan", "Utility Pan", "FX / Utility", -100.0f, 100.0f, 0.0f, kMod),
    SB_PCT ("utility.mix", "Utility Mix", "FX / Utility", 100.0f, kMod),
    fxLevel ("utility.level", "Utility Level", "FX / Utility")
};

// bode
constexpr ParamInfo kBode[] = {
    onOff ("bode.mono_input", "Bode Mono Input", "FX / Bode", false),
    SB_PCT_RANGE ("bode.shift", "Bode Shift", "FX / Bode", -100.0f, 100.0f, 0.0f, kMod),
    logc ("bode.range", "Bode Range", "FX / Bode", 0.1f, 5000.0f, 22.36f, Unit::Hz, kMod),
    SB_PCT ("bode.width", "Bode Width", "FX / Bode", 100.0f, kMod),
    cont ("bode.delay", "Bode Delay", "FX / Bode", 0.0f, 5000.0f, 100.0f, Unit::ms, kMod, 1, 0.25f),
    pick ("bode.sync", "Bode Sync", "FX / Bode", kFxSync, 0),
    window ("bode.division", "Bode Delay BPM", "FX / Bode", kDivisions, 4, 9, 5),
    SB_PCT ("bode.feed", "Bode Feedback", "FX / Bode", 0.0f, kMod),
    SB_PCT_RANGE ("bode.balance", "Bode Balance", "FX / Bode", -100.0f, 100.0f, 0.0f, kMod),
    SB_PCT ("bode.blur", "Bode Blur", "FX / Bode", 0.0f, kMod),
    onOff ("bode.retrig", "Bode Retrigger", "FX / Bode", false),
    SB_PCT ("bode.mix", "Bode Mix", "FX / Bode", 100.0f, kMod),
    fxLevel ("bode.level", "Bode Level", "FX / Bode"),
    SB_PCT_RANGE ("bode.out_mix", "Bode Output Mix", "FX / Bode", -100.0f, 100.0f, 0.0f, kAuto),
    onOff ("bode.swap", "Bode Swap Bands", "FX / Bode", false)
};

// convolve
constexpr ParamInfo kConvolve[] = {
    pick ("convolve.ir", "Convolve Impulse", "FX / Convolve", kConvolveImpulses, 0),
    logc ("convolve.size", "Convolve Size", "FX / Convolve", 10.0f, 1000.0f, 100.0f, Unit::percent, kMod),
    SB_PCT_RANGE ("convolve.tone", "Convolve Tone", "FX / Convolve", -100.0f, 100.0f, 0.0f, kMod),
    onOff ("convolve.phi_min", "Convolve Minimum Phase", "FX / Convolve", false),
    cont ("convolve.predelay", "Convolve Pre-delay", "FX / Convolve", 0.0f, 2500.0f, 0.0f, Unit::ms, kMod, 1, 0.2f),
    pick ("convolve.sync", "Convolve Sync", "FX / Convolve", kFxSync, 0),
    window ("convolve.division", "Convolve Pre-delay BPM", "FX / Convolve", kDivisions, 4, 9, 5),
    cont ("convolve.attack", "Convolve Attack", "FX / Convolve", 0.0f, 3000.0f, 0.0f, Unit::ms, kMod, 1, 0.2f),
    cont ("convolve.decay", "Convolve Decay", "FX / Convolve", 0.0f, 40000.0f, 40000.0f, Unit::ms, kMod, 1, 0.2f),
    SB_PCT ("convolve.damp", "Convolve Damping", "FX / Convolve", 0.0f, kMod),
    cont ("convolve.ir_gain", "Convolve IR Gain", "FX / Convolve", -34.0f, 6.0f, -18.0f, Unit::dB, kMod),
    SB_PCT ("convolve.mix", "Convolve Mix", "FX / Convolve", 20.0f, kMod),
    fxLevel ("convolve.level", "Convolve Level", "FX / Convolve")
};

template <size_t N>
constexpr FxSchema schemaOf (const ParamInfo (&rows)[N]) noexcept
{
    static_assert (N <= static_cast<size_t> (kFxInstanceParams), "an effect type has more parameters than a pool slot");
    return { rows, static_cast<int> (N) };
}

// index = FxInstanceType
constexpr FxSchema kSchemas[kNumFxInstanceTypes] = { { nullptr, 0 }, schemaOf (kChorus), schemaOf (kCompressor), schemaOf (kDelay), schemaOf (kDistortion), schemaOf (kEQ), schemaOf (kFxFilter), schemaOf (kFlanger), schemaOf (kPhaser), schemaOf (kReverb), schemaOf (kHyperDimension), schemaOf (kUtility), schemaOf (kBode), schemaOf (kConvolve) };
} // namespace

const FxSchema& fxSchema (int type) noexcept { return kSchemas[type >= 0 && type < kNumFxInstanceTypes ? type : 0]; }
} // namespace synthyboy
