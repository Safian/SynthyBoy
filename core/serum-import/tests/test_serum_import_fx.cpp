// SynthyBoy - tests of imported FX stage mappings and FX modulation parameters.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "serum_fixtures.h"
#include "../engine/fx/fx_distortion_table.h"
#include "serum_map.h"
#include "synthyboy/fx_rack.h"
#include "synthyboy/modulation.h"
#include "synthyboy/preset.h"
#include "test_runner.h"

using namespace synthyboy;
using namespace sbserum;

namespace
{
Bytes wrapFxRack (const std::vector<Bytes>& slots)
{
    Preset p;
    p.set ("FXRack0", map ({ { "FX", arr (slots) } }));
    return p.file ("FXFixture");
}

Bytes fxModule (const char* name, double typeCode, const Map& params)
{
    return map ({
        { "type", num (typeCode) },
        { name, map ({ { "plainParams", map (params) } }) }
    });
}

double slotPlain (const SerumImportResult& r, int slotIndex, const char* moduleKey)
{
    const auto& keys = fxInstanceKeys (slotIndex);
    const int type = static_cast<int> (r.values.plain[keys.type]);
    const auto& desc = fxTypeDescriptor (type);
    const int targetIdx = findParamIndex (hashKey (moduleKey));
    for (int j = 0; j < desc.count; ++j)
        if (desc.source[j] == targetIdx)
            return fxInstancePlain (type, j, r.values.plain[keys.p[j]]);
    return -99999.0;
}

bool hasReportItem (const SerumImportResult& r, ItemKind kind, const std::string& pathSubstr)
{
    for (const auto& e : r.report.entries)
        if (e.kind == kind && e.serumPath.find (pathSubstr) != std::string::npos)
            return true;
    return false;
}
} // namespace

TEST (serum_multiband_gain_modulation_targets_the_placed_band_with_measured_depth)
{
    Preset patch;
    patch.set ("FXRack1", map ({ { "FX", arr ({ fxModule ("FXDelay", 4, {}),
                                               fxModule ("FXComp", 5, { { "kParamMultiband", num (1) } }) }) } }));
    const char* bands[] = { "compressor.low.gain", "compressor.mid.gain", "compressor.high.gain" };
    for (int i = 0; i < 3; ++i)
        patch.set ("ModSlot" + std::to_string (i), map ({
            { "source", nums ({ 25.0 + i, 0 }) }, { "destModuleTypeString", text ("FXComp") },
            { "destModuleID", num (101) }, { "destModuleParamName", text ("kParamGain" + std::to_string (i)) },
            { "plainParams", map ({ { "kParamAmount", num (i == 1 ? -75 : 75) } }) }
        }));
    const auto r = run (patch.file ());
    CHECK_EQ (r.status, ImportStatus::ok);
    const auto& desc = fxTypeDescriptor (kFxTypeCompressor);
    for (int i = 0; i < 3; ++i)
    {
        const auto mod = modSlotParams (i);
        const int actual = modDestinationParamIndex (static_cast<size_t> (r.values.plain[mod.destination]));
        const int source = findParamIndex (hashKey (bands[i]));
        const auto q = std::find (desc.source, desc.source + desc.count, source);
        CHECK (q != desc.source + desc.count);
        if (q != desc.source + desc.count)
            CHECK_EQ (actual, fxInstanceKeys (1).p[q - desc.source]);
        CHECK_NEAR (r.values.plain[mod.amount], i == 1 ? -50.0 : 50.0, 0.0001);
    }
}

TEST (serum_fx_vintage_reverb_maps_scale_size_mode_freqc_and_predelay)
{
    // Build a Vintage Reverb matching Ladder settings plus non-zero kParamPreDelay to verify
    // kParamDelay does not clobber predelay, and dropped Ladder fields are modeled.
    const auto bytes = wrapFxRack ({
        fxModule ("FXReverb", 6.0, {
            { "kParamEnable", num (1.0) },
            { "kParamType", text ("kVintage") },
            { "kParamDelay", num (140.531) },
            { "kParamPreDelay", num (0.045) },
            { "kParamSize", num (61.696) },
            { "kParamVintageScale", num (43.684) },
            { "kParamVintageScaleB", num (79.357) },
            { "kParamMode", num (16.784) },
            { "kParamFreqC", num (19.708) },
            { "kParamFreq", num (27.604) },
            { "kParamFreqB", num (12.604) },
            { "kParamFeedback", num (11.198) },
            { "kParamWidth", num (28.906) },
            { "kParamWet", num (0.0) }
        })
    });
    const auto r = run (bytes);
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r, 0, "reverb.predelay"), 45.0, 0.05);
    CHECK_NEAR (slotPlain (r, 0, "reverb.size"), 43.684, 0.001);
    CHECK_NEAR (slotPlain (r, 0, "reverb.er_size"), 79.357, 0.001);
    CHECK_NEAR (slotPlain (r, 0, "reverb.feedback"), 61.696, 0.001);
    CHECK_NEAR (slotPlain (r, 0, "reverb.diff_a"), 19.708, 0.001);
    CHECK_NEAR (slotPlain (r, 0, "reverb.diff_b"), 16.784, 0.001);
    CHECK_NEAR (slotPlain (r, 0, "reverb.vintage_bandwidth"), 0.4 * 140.531, 0.001);
    CHECK (slotPlain (r, 0, "reverb.pre_low_cut") < 40.0);
    CHECK (slotPlain (r, 0, "reverb.pre_high_cut") > 11900.0);
    CHECK (! hasReportItem (r, ItemKind::dropped, "FXReverb"));

    // Source Size changes the tank feedback independently of the delay lengths.
    const auto smallBytes = wrapFxRack ({
        fxModule ("FXReverb", 6.0, {
            { "kParamEnable", num (1.0) },
            { "kParamType", text ("kVintage") },
            { "kParamDelay", num (140.531) },
            { "kParamSize", num (10.0) },
            { "kParamVintageScale", num (43.684) }
        })
    });
    const auto rSmall = run (smallBytes);
    CHECK_EQ (rSmall.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (rSmall, 0, "reverb.predelay"), 0.0, 1e-4);
    CHECK_NEAR (slotPlain (rSmall, 0, "reverb.feedback"), 10.0, 0.001);
    CHECK_NEAR (slotPlain (rSmall, 0, "reverb.size"), 43.684, 0.001);
}

TEST (serum_fx_plate_reverb_ignores_kParamDelay_for_predelay)
{
    const auto bytes = wrapFxRack ({
        fxModule ("FXReverb", 6.0, {
            { "kParamEnable", num (1.0) },
            { "kParamType", text ("kPlate") },
            { "kParamDelay", num (140.0) },
            { "kParamSize", num (35.0) }
        })
    });
    const auto r = run (bytes);
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r, 0, "reverb.predelay"), 0.0, 1e-4);
    CHECK_NEAR (slotPlain (r, 0, "reverb.decay"), 3500.0, 10.0);
}

TEST (serum_fx_lead_cal_delay_and_convolve_have_no_dropped_fx_fields)
{
    MemResolver res;
    std::vector<float> ir (4410, 0.0f);
    ir[0] = 1.0f;
    ir[441] = 0.25f;
    res.files["Impulses/Hall.wav"] = wavFloat (ir);

    const auto conv = map ({
        { "type", num (9.0) },
        { "FXConv", map ({
            { "relativePathToIR", text ("Hall.wav") },
            { "numChannels", num (1) },
            { "numFrames", num (4410) },
            { "plainParams", map ({
                { "kParamEnable", num (1.0) },
                { "kParamIpTrim", num (-14.369) },
                { "kParamWet", num (8.924) }
            }) }
        }) }
    });
    const auto del = fxModule ("FXDelay", 4.0, {
        { "kParamEnable", num (1.0) },
        { "kParamMode", num (0.0) },
        { "kParamBeatSync", num (1.0) },
        { "kParamTimeL", num (0.072629) },
        { "kParamTimeR", num (0.059344) },
        { "kParamOffsetR", num (1.5) },
        { "kParamFreq", num (603.552) },
        { "kParamBW", num (3.263) },
        { "kParamWet", num (0.0) }
    });
    Preset p;
    p.set ("FXRack0", map ({ { "FX", arr ({ del, conv }) } }));
    const auto r = run (p.file ("LeadCalFX"), &res);
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK (! hasReportItem (r, ItemKind::dropped, "FXDelay"));
    CHECK (! hasReportItem (r, ItemKind::dropped, "FXConv"));
    CHECK_NEAR (slotPlain (r, 0, "delay.style"), 1.0, 1e-4);
    CHECK_NEAR (slotPlain (r, 0, "delay.offset"), 1.5, 1e-4);
    CHECK_NEAR (slotPlain (r, 0, "delay.division"), 4.0, 1e-4);
    CHECK_NEAR (slotPlain (r, 0, "delay.division2"), 5.0, 1e-4);
    CHECK_EQ (value (r, "convolve.on"), 1.0f);
    CHECK_EQ (value (r, "convolve.law"), 1.0f);
    CHECK_NEAR (value (r, "convolve.ir_gain"), -14.37, 0.05);

    // BeatSync off (free ms) with omitted kParamTimeR uses 77.31 ms (landing at 76.29 ms after the 1.04 ms free-time offset).
    Preset freeDelay;
    freeDelay.set ("FXRack1", map ({ { "FX", arr ({
        fxModule ("FXDelay", 3.0, {
            { "kParamEnable", num (1.0) },
            { "kParamBeatSync", num (0.0) },
            { "kParamTimeL", num (0.04201025) },
            { "kParamWet", num (26.754) },
        })
    }) } }));
    const auto rf = run (freeDelay.file ("BrassDelayFree"), &res);
    CHECK_EQ (rf.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (rf, 0, "delay.sync"), 0.0, 1e-4);
    CHECK_NEAR (slotPlain (rf, 0, "delay.time"), 42.01, 0.05);
    CHECK_NEAR (slotPlain (rf, 0, "delay.time2"), 77.31, 0.05);
}

// Convolution: IpTrim follows 1 dB/dB linearly across [-34, +6] dB (the peak of the played impulse is the knob, m-387; m-344 corrected the clipped Woody table of m-299)
// and the source Wet law E = sin^2(pi w / 200), D = 1 - E^2 evaluated by the module after modulation (the Wet knob 19.12 stays convolve.mix 19.12 with convolve.classic_mix 1).
TEST (serum_fx_convolve_ir_gain_follows_the_measured_knob_and_wet_uses_the_source_law)
{
    MemResolver res;
    std::vector<float> ir (4410, 0.0f);
    ir[0] = 1.0f;
    res.files["Impulses/Hall.wav"] = wavFloat (ir);
    const struct { double trim, ourGain; } knots[] = { { -40.0, -34.0 }, { -26.0, -26.0 }, { -13.33, -13.33 }, { -8.0, -8.0 }, { 0.0, 0.0 }, { 6.0, 6.0 }, { 10.0, 6.0 } };
    for (const auto& k : knots)
    {
        const auto conv = map ({
            { "type", num (9.0) },
            { "FXConv", map ({
                { "relativePathToIR", text ("Hall.wav") }, { "numChannels", num (1) }, { "numFrames", num (4410) },
                { "plainParams", map ({ { "kParamEnable", num (1.0) }, { "kParamIpTrim", num (k.trim) }, { "kParamWet", num (19.12) } }) }
            }) }
        });
        Preset p;
        p.set ("FXRack0", map ({ { "FX", arr ({ conv }) } }));
        const auto r = run (p.file ("ConvTrim"), &res);
        CHECK_EQ (r.status, ImportStatus::ok);
        CHECK_NEAR (value (r, "convolve.ir_gain"), k.ourGain, 0.05);
        CHECK_NEAR (value (r, "convolve.mix"), 19.12, 0.01);
        CHECK_EQ (value (r, "convolve.classic_mix"), 1.0);
        CHECK_NEAR (value (r, "convolve.level"), 0.0, 0.3);
    }
}

TEST (serum_fx_hall_and_plate_reverb_cuts_decay_and_unused_fields)
{
    // pad kHall: Delay=36.47 -> the Delay term of the fall time (1.27 s), Feedback ignored, FreqB=50 -> shelf damp + open high cut.
    const auto hallBytes = wrapFxRack ({
        fxModule ("FXReverb", 6.0, {
            { "kParamEnable", num (1.0) },
            { "kParamType", text ("kHall") },
            { "kParamSize", num (54.695) },
            { "kParamDelay", num (36.47) },
            { "kParamFeedback", num (28.0) },
            { "kParamFreq", num (29.578) },
            { "kParamFreqB", num (50.0) },
            { "kParamFreqC", num (42.4) },
            { "kParamMode", num (58.6) },
            { "kParamVintageScale", num (59.6) },
            { "kParamVintageScaleB", num (24.4) },
            { "kParamWidth", num (0.0) },
            { "kParamWet", num (100.0) }
        })
    });
    const auto rHall = run (hallBytes);
    CHECK_EQ (rHall.status, ImportStatus::ok);
    CHECK (! hasReportItem (rHall, ItemKind::dropped, "FXReverb"));
    CHECK_NEAR (slotPlain (rHall, 0, "reverb.predelay"), 0.0, 1e-4);
    CHECK_NEAR (slotPlain (rHall, 0, "reverb.decay"), 1270.0, 15.0);
    // the Delay term of the fall time of the source tail (m-397): Delay 15 / 30 / 45 / 60 / 75 / 90 / 100 % -> 0.56 / 1.03 / 1.67 / 2.5 / 3.8 / 5.4 / 6.4 s
    const struct { double knob, decayMs; } hallKnots[] = { { 15.0, 560.0 }, { 30.0, 1030.0 }, { 45.0, 1670.0 }, { 60.0, 2500.0 }, { 75.0, 3800.0 }, { 90.0, 5400.0 }, { 100.0, 6400.0 } };
    for (const auto& k : hallKnots)
    {
        const auto kb = wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kHall") }, { "kParamDelay", num (k.knob) }, { "kParamWet", num (100.0) } }) });
        CHECK_NEAR (slotPlain (run (kb), 0, "reverb.decay"), k.decayMs, 0.01 * k.decayMs);
    }
    CHECK (slotPlain (rHall, 0, "reverb.pre_low_cut") < 50.0);
    CHECK (slotPlain (rHall, 0, "reverb.pre_high_cut") >= 11999.0);
    CHECK (slotPlain (rHall, 0, "reverb.high_shelf_gain") < -0.5);
    // FreqB and Freq absent: the source default FreqB 35 applies (shelf -6 x^2 dB, open high cut), Freq 0 (no low cut), as for an explicit FreqB of 35
    const auto absentBytes = wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kHall") }, { "kParamSize", num (37.09) }, { "kParamDelay", num (45.5) }, { "kParamWet", num (100.0) } }) });
    const auto rAbsent = run (absentBytes);
    CHECK_NEAR (slotPlain (rAbsent, 0, "reverb.high_shelf_gain"), -0.735, 0.02);
    CHECK (slotPlain (rAbsent, 0, "reverb.pre_high_cut") >= 11999.0);
    CHECK (slotPlain (rAbsent, 0, "reverb.pre_low_cut") < 21.0);

    // chord kPlate: Mode & FreqC ignored (zero audio effect), Freq=64.36 -> high lowcut, FreqB=10.75 -> open high cut.
    const auto plateBytes = wrapFxRack ({
        fxModule ("FXReverb", 6.0, {
            { "kParamEnable", num (1.0) },
            { "kParamType", text ("kPlate") },
            { "kParamSize", num (25.84) },
            { "kParamFeedback", num (69.29) },
            { "kParamFreq", num (64.36) },
            { "kParamFreqB", num (10.75) },
            { "kParamFreqC", num (3.61) },
            { "kParamMode", num (65.32) },
            { "kParamWet", num (51.3) }
        })
    });
    const auto rPlate = run (plateBytes);
    CHECK_EQ (rPlate.status, ImportStatus::ok);
    CHECK (! hasReportItem (rPlate, ItemKind::dropped, "FXReverb"));
    CHECK (slotPlain (rPlate, 0, "reverb.pre_low_cut") > 5000.0);
    CHECK (slotPlain (rPlate, 0, "reverb.pre_high_cut") >= 11999.0);
    CHECK_NEAR (slotPlain (rPlate, 0, "reverb.high_shelf_gain"), 0.0, 1e-4);
}

// The stored `lfo` field of the HyperD block (two rows of eight start phases, left and right) is imported as the per-voice start phases (m-443).
TEST (serum_fx_hyper_dimension_stored_voice_start_phases)
{
    const auto row = [] (const std::vector<double>& v)
    {
        std::vector<Bytes> items;
        for (double x : v) items.push_back (num (x));
        return arr (items);
    };
    const auto bytes = wrapFxRack ({
        map ({
            { "type", num (10.0) },
            { "FXHyperD", map ({
                { "plainParams", map ({ { "kParamEnable", num (1.0) }, { "kParamUnison", num (5.0) }, { "kParamWet", num (29.59) } }) },
                { "lfo", arr ({ row ({ 0.14908740, 0.49667332, 0.64233077, 0.94659746, 0.29162180, 0.76842332, 0.88499302, 0.88822335 }),
                                row ({ 0.06028127, 0.57362461, 0.06575245, 0.81120473, 0.95869899, 0.04997137, 0.81828833, 0.96951562 }) }) }
            }) }
        })
    });
    const auto r = run (bytes);
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.lfo_l0"), 0.14908740, 1e-5);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.lfo_l6"), 0.88499302, 1e-5);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.lfo_r0"), 0.06028127, 1e-5);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.lfo_r6"), 0.81828833, 1e-5);
}

TEST (serum_fx_hyper_dimension_classic_mode_and_level_law)
{
    const auto bytes = wrapFxRack ({
        fxModule ("FXHyperD", 10.0, {
            { "kParamEnable", num (1.0) },
            { "kParamUnison", num (5.0) },
            { "kParamDetune", num (53.85) },
            { "kParamRate", num (44.35) },
            { "kParamWet", num (29.59) },
            { "kParamDimESize", num (60.52) },
            { "kParamDimEWet", num (0.74) },
            { "kParamDimELevelOut", num (0.3) }
        })
    });
    const auto r = run (bytes);
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK (! hasReportItem (r, ItemKind::dropped, "FXHyperD"));
    CHECK_EQ (slotPlain (r, 0, "hyperdim.classic_mode"), 1.0f);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.mix"), 29.59, 0.05);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.dim_size"), 60.52, 0.05);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.dim_mix"), 0.74, 0.05);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.level"), 40.0 * std::log10 (0.6), 0.1);
    // the Rate knob moves the voice delay triangle at knob^2 Hz (m-296: 0.0225 Hz at 15 %, 0.0987 Hz at 31 %, 0.37 Hz at 60 %)
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.rate"), 0.4435 * 0.4435, 0.002);
    CHECK_NEAR (slotPlain (r, 0, "hyperdim.classic_rate"), -1.0, 1e-4);

    // Rates below 0.05 Hz (the native hyperdim.rate floor) are preserved in hyperdim.classic_rate (m-392).
    const auto slowBytes = wrapFxRack ({
        fxModule ("FXHyperD", 10.0, {
            { "kParamEnable", num (1.0) },
            { "kParamUnison", num (2.0) },
            { "kParamDetune", num (25.0) },
            { "kParamRate", num (15.0) },
            { "kParamWet", num (100.0) }
        })
    });
    const auto rSlow = run (slowBytes);
    CHECK_EQ (rSlow.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (rSlow, 0, "hyperdim.classic_rate"), 0.0225, 1e-5);
}

TEST (serum_fx_flanger_and_utility_classic_modes_and_width)
{
    const auto flangerDefaultBytes = wrapFxRack ({
        fxModule ("FXFlanger", 7.0, {
            { "kParamEnable", num (1.0) },
            { "kParamDepth", num (53.07) },
            { "kParamFeedback", num (59.21) },
            { "kParamWet", num (77.63) }
        })
    });
    const auto rf0 = run (flangerDefaultBytes);
    CHECK_EQ (rf0.status, ImportStatus::ok);
    CHECK_EQ (slotPlain (rf0, 0, "flanger.classic_mode"), 1.0f);
    CHECK_NEAR (slotPlain (rf0, 0, "flanger.phase_offset"), 180.0, 1e-4);

    const auto flangerWideBytes = wrapFxRack ({
        fxModule ("FXFlanger", 7.0, {
            { "kParamEnable", num (1.0) },
            { "kParamWidth", num (50.0) }
        })
    });
    const auto rf50 = run (flangerWideBytes);
    CHECK_EQ (rf50.status, ImportStatus::ok);
    CHECK_EQ (slotPlain (rf50, 0, "flanger.classic_mode"), 1.0f);
    CHECK_NEAR (slotPlain (rf50, 0, "flanger.phase_offset"), 50.0, 1e-4);

    // FXUtils >200% Width routes to utility.classic_width while <=200% keeps utility.width, with zero dropped FX fields.
    const auto utilsWideBytes = wrapFxRack ({
        fxModule ("FXUtils", 11.0, {
            { "kParamEnable", num (1.0) },
            { "kParamWidth", num (423.18) },
            { "kParamBalance", num (38.08) },
            { "kParamPolarityR", num (1.0) },
            { "kParamLFMono", num (1.0) },
            { "kParamLFXover", num (151.9) }
        })
    });
    const auto ruWide = run (utilsWideBytes);
    CHECK_EQ (ruWide.status, ImportStatus::ok);
    CHECK (! hasReportItem (ruWide, ItemKind::dropped, "FXUtils"));
    CHECK_EQ (slotPlain (ruWide, 0, "utility.classic_mode"), 1.0f);
    CHECK_NEAR (slotPlain (ruWide, 0, "utility.classic_width"), 423.18, 0.05);

    const auto utilsNarrowBytes = wrapFxRack ({
        fxModule ("FXUtils", 11.0, {
            { "kParamEnable", num (1.0) },
            { "kParamWidth", num (150.0) }
        })
    });
    const auto ruNarrow = run (utilsNarrowBytes);
    CHECK_EQ (ruNarrow.status, ImportStatus::ok);
    CHECK_EQ (slotPlain (ruNarrow, 0, "utility.classic_mode"), 1.0f);
    CHECK_NEAR (slotPlain (ruNarrow, 0, "utility.width"), 150.0, 0.05);
    CHECK (slotPlain (ruNarrow, 0, "utility.classic_width") < 0.0f);
}

// Multiband compressor lower ratio: the global RatioBelow times (2 x the band RatioBelow - 1) in percent, a band at 0.5 is neutral and below it expands (isolated sustained notes through each band, m-506; bass 808 stage 0.58 / 0.54 -> 0.07 / 0.03 dB).
TEST (serum_fx_multiband_comp_lower_ratio_is_the_global_times_twice_the_band_value_minus_one)
{
    const auto bytes = wrapFxRack ({
        fxModule ("FXComp", 5.0, {
            { "kParamEnable", num (1.0) }, { "kParamMultiband", num (1.0) }, { "kParamRatioBelow", num (0.3177083730697632) },
            { "kParamRatioBelow0", num (0.45) }, { "kParamRatioBelow1", num (0.0) }, { "kParamRatioBelow2", num (0.84) }, { "kParamWet", num (64.62) }
        })
    });
    const auto r = run (bytes);
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r, 0, "compressor.low.lower_ratio"), -3.18, 0.05);
    CHECK_NEAR (slotPlain (r, 0, "compressor.mid.lower_ratio"), -31.77, 0.05);
    CHECK_NEAR (slotPlain (r, 0, "compressor.high.lower_ratio"), 21.60, 0.05);
    CHECK (! hasReportItem (r, ItemKind::dropped, "kParamRatioBelow"));
}

// Bell Ladder Mg FX filter: ClassicLadderMg in fx_modules.cpp applies the -1.95 dB base gain and linear drive gain directly, leaving fxfilter.level at the stored output level (m-340).
TEST (serum_fx_ladder_mg_filter_level_follows_the_measured_drive_gain)
{
    const auto importFilter = [] (double drive, double levelOut)
    {
        return run (wrapFxRack ({ fxModule ("FXFilter", 7.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("LadderMg") }, { "kParamFreq", num (0.52) },
                                                              { "kParamDrive", num (drive) }, { "kParamLevelOut", num (levelOut) }, { "kParamWet", num (100.0) } }) }));
    };
    const auto r0 = importFilter (0.0, 0.5);
    const auto r100 = importFilter (100.0, 0.5);
    CHECK_EQ (slotPlain (r0, 0, "fxfilter.classic_mix"), 1.0f);
    CHECK_NEAR (slotPlain (r0, 0, "fxfilter.level"), 0.0, 1.0e-4);
    CHECK_NEAR (slotPlain (r100, 0, "fxfilter.level"), 0.0, 1.0e-4);
    CHECK_NEAR (slotPlain (r100, 0, "fxfilter.drive"), 20.0, 1.0e-4);
}

// The import report lists the units that the FX budget of tier low bypasses (Hyper 20 + Reverb 20 percent against 35): the engine's own admission evaluates the imported keys (m-335).
TEST (serum_fx_import_report_lists_the_units_the_low_tier_budget_bypasses)
{
    const auto bypassed = [] (const SerumImportResult& r) -> std::string
    {
        for (const auto& e : r.report.entries)
            if (e.detail == "fx_budget_tier_low_bypasses")
                return e.ourValue;
        return "";
    };
    const auto heavy = run (wrapFxRack ({
        fxModule ("FXHyperD", 11.0, { { "kParamEnable", num (1.0) }, { "kParamWet", num (50.0) } }),
        fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kHall") }, { "kParamWet", num (30.0) } })
    }));
    CHECK_EQ (heavy.status, ImportStatus::ok);
    CHECK (bypassed (heavy).find ("Reverb") != std::string::npos);
    const auto light = run (wrapFxRack ({ fxModule ("FXUtils", 11.0, { { "kParamEnable", num (1.0) }, { "kParamWidth", num (150.0) } }) }));
    CHECK_EQ (light.status, ImportStatus::ok);
    CHECK_EQ (bypassed (light), std::string());
}

// Multiband compressor Deadband0..2 shifts each band's upward lower threshold by -1 dB per unit with a 3 dB floor, leaving upper thresholds and omitted defaults unchanged (m-339).
TEST (serum_fx_multiband_comp_deadband_sets_lower_threshold_with_floor)
{
    const auto def = run (wrapFxRack ({
        fxModule ("FXComp", 5.0, { { "kParamEnable", num (1.0) }, { "kParamMultiband", num (1.0) }, { "kParamRatioBelow", num (0.8) } })
    }));
    CHECK_EQ (def.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (def, 0, "compressor.low.lower_threshold"), -33.28, 0.05);
    CHECK_NEAR (slotPlain (def, 0, "compressor.mid.lower_threshold"), -34.30, 0.05);
    CHECK_NEAR (slotPlain (def, 0, "compressor.high.lower_threshold"), -33.22, 0.05);

    const auto varied = run (wrapFxRack ({
        fxModule ("FXComp", 5.0, {
            { "kParamEnable", num (1.0) }, { "kParamMultiband", num (1.0) }, { "kParamRatioBelow", num (0.8) },
            { "kParamDeadband0", num (0.0) }, { "kParamDeadband1", num (24.0) }, { "kParamDeadband2", num (3.0) }
        })
    }));
    CHECK_EQ (varied.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (varied, 0, "compressor.low.upper_threshold"), -26.40, 0.05);
    CHECK_NEAR (slotPlain (varied, 0, "compressor.mid.upper_threshold"), -22.78, 0.05);
    CHECK_NEAR (slotPlain (varied, 0, "compressor.low.lower_threshold"), -29.28, 0.05);
    CHECK_NEAR (slotPlain (varied, 0, "compressor.mid.lower_threshold"), -46.70, 0.05);
    CHECK_NEAR (slotPlain (varied, 0, "compressor.high.lower_threshold"), -30.92, 0.05);
    CHECK (! hasReportItem (varied, ItemKind::dropped, "kParamDeadband"));
}

// Non-tape FXDistortion sets distortion.classic_mix = 1 and keeps distortion.mix in source percentage so runtime modulation of Wet follows Serum's dry/wet curve.
TEST (serum_fx_distortion_uses_runtime_classic_mix_and_wet_trim)
{
    const auto r = run (wrapFxRack ({
        fxModule ("FXDistortion", 4.0, {
            { "kParamEnable", num (1.0) }, { "kParamMode", text ("kDownsample") },
            { "kParamDrive", num (13.6) }, { "kParamWet", num (0.0) }
        })
    }));
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_EQ (slotPlain (r, 0, "distortion.classic_mix"), 1.0f);
    CHECK_NEAR (slotPlain (r, 0, "distortion.mix"), 0.0, 1.0e-4);
    CHECK_NEAR (slotPlain (r, 0, "distortion.level"), 0.0, 1.0e-4);
    // the table mode keeps the source drive knob (0.6 v - 30) and its row in the curve key; the module reads the table after the route
    CHECK_NEAR (slotPlain (r, 0, "distortion.drive"), 0.6 * 13.6 - 30.0, 1.0e-3);
    CHECK_EQ (static_cast<int> (slotPlain (r, 0, "distortion.classic_curve")), kDistortionTableCurveBase + distortionTableRowOf ("kDownsample"));
    CHECK_NEAR (slotPlain (r, 0, "distortion.classic_wet_trim"), 0.0, 1.0e-4);
}

// Overdrive and Soft Saturation: the measured limiter and saturator curve at the drive fraction, no wet trim, no approximated mark for the mode.
TEST (serum_fx_distortion_overdrive_and_soft_saturation_use_the_measured_curve)
{
    for (const char* mode : { "kOverdrive", "kSoftSat", "kStompBox" })
    {
        const auto r = run (wrapFxRack ({
            fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamMode", text (mode) }, { "kParamDrive", num (50.0) }, { "kParamWet", num (100.0) } })
        }));
        CHECK_EQ (r.status, ImportStatus::ok);
        CHECK_EQ (slotPlain (r, 0, "distortion.classic_curve"), std::string (mode) == "kOverdrive" ? 1.0f : std::string (mode) == "kSoftSat" ? 2.0f : 3.0f);
        CHECK_NEAR (slotPlain (r, 0, "distortion.drive"), 0.0, 1.0e-4);
        CHECK_NEAR (slotPlain (r, 0, "distortion.classic_wet_trim"), 0.0, 1.0e-4);
        CHECK (! hasReportItem (r, ItemKind::approximated, "kParamMode"));
    }
    const auto full = run (wrapFxRack ({ fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamMode", text ("kSoftSat") }, { "kParamDrive", num (100.0) } }) }));
    CHECK_NEAR (slotPlain (full, 0, "distortion.drive"), 30.0, 1.0e-4);
    const auto other = run (wrapFxRack ({ fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamMode", text ("kHardClip") } }) }));
    CHECK_EQ (static_cast<int> (slotPlain (other, 0, "distortion.classic_curve")), 4);   // Hard Clip is a measured curve (m-583), not a table row
    const auto tube = run (wrapFxRack ({ fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamMode", text ("kTube") } }) }));
    CHECK_EQ (static_cast<int> (slotPlain (tube, 0, "distortion.classic_curve")), kDistortionTableCurveBase + distortionTableRowOf ("kTube"));
}

// FXDistortion filter: a second order low pass whose corner is the Freq knob on the 135 note scale 3.6 semitones down and whose resonance follows BW (lead stage: Freq 0.5796, BW 0.075);
// the lead stage on identical input 0.36 / 0.17 / +0.29 -> 0.02 / 0.00 / +0.02 dB (m-509).
TEST (serum_fx_distortion_filter_follows_the_measured_corner_and_q)
{
    const auto lead = run (wrapFxRack ({
        fxModule ("FXDistortion", 4.0, {
            { "kParamEnable", num (1.0) }, { "kParamBW", num (0.075) }, { "kParamDrive", num (46.58374488353729) },
            { "kParamFreq", num (0.5795969367027283) }, { "kParamPrePost", num (2.0) }, { "kParamWet", num (18.518708646297455) }
        })
    }));
    CHECK_EQ (lead.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (lead, 0, "distortion.filter_cutoff"), 609.7, 0.5);
    CHECK_NEAR (slotPlain (lead, 0, "distortion.filter_resonance"), 24.0, 0.01);
    const auto wide = run (wrapFxRack ({
        fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamBW", num (1.5) }, { "kParamFreq", num (0.5) } })
    }));
    CHECK_NEAR (slotPlain (wide, 0, "distortion.filter_resonance"), 38.0, 0.01);
    // below Freq 0.5 the offset shrinks to 2.6 semitones at 0.3 and under (best offset of the probes at Freq 0.2 .. 0.9, m-534)
    const auto low = run (wrapFxRack ({ fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamFreq", num (0.3) } }) }));
    CHECK_NEAR (slotPlain (low, 0, "distortion.filter_cutoff"), 440.0 * std::pow (2.0, (135.0 * 0.3 - 69.0 - 2.6) / 12.0), 0.01);
    const auto mid = run (wrapFxRack ({ fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamFreq", num (0.4) } }) }));
    CHECK_NEAR (slotPlain (mid, 0, "distortion.filter_cutoff"), 440.0 * std::pow (2.0, (135.0 * 0.4 - 69.0 - 3.1) / 12.0), 0.01);
    CHECK (! hasReportItem (lead, ItemKind::dropped, "kParamBW"));
}

TEST (serum_fx_flanger_lfophasor_maps_to_classic_phase)
{
    const auto withPhasor = wrapFxRack ({
        map ({
            { "type", num (1.0) },
            { "FXFlanger", map ({
                { "lfophasor", num (0.709737) },
                { "plainParams", map ({ { "kParamEnable", num (1.0) },
                                        { "kParamDepth", num (53.07) },
                                        { "kParamFeedback", num (59.21) },
                                        { "kParamWet", num (77.63) } }) }
            }) }
        })
    });
    const auto r = run (withPhasor);
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r, 0, "flanger.classic_phase"), 360.0 * 0.709737, 1.0e-3);
    CHECK_NEAR (slotPlain (r, 0, "flanger.phase_offset"), 180.0, 1.0e-4);

    // Omitting lfophasor leaves flanger.classic_phase at its inactive default (-1.0).
    const auto omitted = wrapFxRack ({
        fxModule ("FXFlanger", 1.0, { { "kParamEnable", num (1.0) } })
    });
    const auto r0 = run (omitted);
    CHECK_EQ (r0.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r0, 0, "flanger.classic_phase"), -1.0, 1.0e-5);
}

TEST (serum_fx_hall_reverb_freq_and_freq_b_curves)
{
    const auto hallAt = [&] (double freqPct, double freqBPct)
    {
        return run (wrapFxRack ({
            fxModule ("FXReverb", 6.0, {
                { "kParamEnable", num (1.0) },
                { "kParamType", text ("kHall") },
                { "kParamDelay", num (36.47) },
                { "kParamSize", num (54.7) },
                { "kParamFreq", num (freqPct) },
                { "kParamFreqB", num (freqBPct) },
                { "kParamWet", num (100.0) }
            })
        }));
    };

    const auto low0 = hallAt (0.0, 0.0);
    const auto mid50 = hallAt (50.0, 50.0);
    const auto hi100 = hallAt (100.0, 100.0);

    // kParamFreq maps to 20 * 600^(x^2); imported Hall inverts x^2 to drive its soft RBJ low-shelf.
    CHECK_NEAR (slotPlain (low0, 0, "reverb.pre_low_cut"), 20.0, 1e-4);
    CHECK_NEAR (slotPlain (mid50, 0, "reverb.pre_low_cut"), 20.0 * std::pow (600.0, 0.25), 0.5);
    CHECK_NEAR (slotPlain (hi100, 0, "reverb.pre_low_cut"), 12000.0, 0.5);

    // kParamFreqB encodes -6 * x^2 in reverb.high_shelf_gain while leaving pre_high_cut open at 12 kHz so Nyquist compensation stays inside imported Hall.
    CHECK_NEAR (slotPlain (low0, 0, "reverb.high_shelf_gain"), 0.0, 1e-4);
    CHECK_NEAR (slotPlain (mid50, 0, "reverb.high_shelf_gain"), -1.5, 1e-3);
    CHECK_NEAR (slotPlain (hi100, 0, "reverb.high_shelf_gain"), -6.0, 1e-3);
    CHECK_NEAR (slotPlain (hi100, 0, "reverb.high_shelf_cutoff"), 3000.0, 1e-3);
    CHECK_NEAR (slotPlain (hi100, 0, "reverb.pre_high_cut"), 12000.0, 1e-3);
}

// A dropped route (here an unmodelled source) whose destination FX unit is stored disabled (kParamEnable 0, nothing switches it) is reported inactive; the unit id of the route is 100 * rack + position in the rack.
TEST (serum_fx_report_marks_a_route_to_a_disabled_fx_unit_as_inactive)
{
    const auto routeImpacts = [] (double enable, int destId)
    {
        Preset p;
        p.set ("FXRack0", map ({ { "FX", arr ({ fxModule ("FXHyperD", 9.0, { { "kParamWet", num (50.0) } }),
                                                 fxModule ("FXReverb", 6.0, { { "kParamEnable", num (enable) }, { "kParamWet", num (40.0) } }) }) } }));
        p.set ("ModSlot0", map ({ { "source", nums ({ 999.0, 0.0 }) }, { "destModuleTypeString", text ("FXReverb") }, { "destModuleID", num (destId) },
                                 { "destModuleParamName", text ("kParamWet") }, { "plainParams", plain ({ { "kParamAmount", 60.0 } }) } }));
        std::vector<SerumLossImpact> out;
        for (const auto& e : run (p.file()).report.entries)
            if (e.serumPath.rfind ("ModSlot0", 0) == 0 && e.kind == ItemKind::dropped) out.push_back (e.impact);
        return out;
    };
    const auto disabled = routeImpacts (0.0, 1);
    const auto enabled = routeImpacts (1.0, 1);
    const auto otherUnit = routeImpacts (0.0, 0);
    CHECK (! disabled.empty());
    CHECK (! enabled.empty());
    for (const auto impact : disabled) CHECK (impact == SerumLossImpact::inactive);
    for (const auto impact : enabled) CHECK (impact != SerumLossImpact::inactive);
    for (const auto impact : otherUnit) CHECK (impact != SerumLossImpact::inactive);
}

// Convolution level by impulse file (m-387): the source normalises the played impulse to its peak, so the IR GAIN of the import is the IpTrim knob for every library file (the per-file offsets of m-382 were the
// interpolation and the peak of the resampled impulse, not a property of the files).
TEST (serum_fx_convolve_ir_gain_does_not_depend_on_the_library_file)
{
    MemResolver res;
    std::vector<float> ir (4410, 0.0f);
    ir[0] = 1.0f;
    res.files["Impulses/L90 Hall - DeepBlue.flac"] = wavFloat (ir);
    res.files["Impulses/Woody.flac"] = wavFloat (ir);
    res.files["Impulses/Other.flac"] = wavFloat (ir);
    const char* const cases[] = { "L90 Hall - DeepBlue.flac", "Woody.flac", "Other.flac" };
    for (const auto c : cases)
    {
        const auto conv = map ({
            { "type", num (9.0) },
            { "FXConv", map ({
                { "relativePathToIR", text (c) }, { "numChannels", num (1) }, { "numFrames", num (4410) },
                { "plainParams", map ({ { "kParamEnable", num (1.0) }, { "kParamIpTrim", num (-14.37) }, { "kParamWet", num (8.92) } }) }
            }) }
        });
        Preset p;
        p.set ("FXRack0", map ({ { "FX", arr ({ conv }) } }));
        const auto r = run (p.file ("ConvOffset"), &res);
        CHECK_EQ (r.status, ImportStatus::ok);
        CHECK_NEAR (value (r, "convolve.ir_gain"), -14.37, 0.02);
    }
}

// Imported single-band limiter sets compressor.classic_limit = 1 and maps kParamMakeup linearly in amplitude
// as 1 + 2.1 * (m - 1) across m = 1..31 (0 / 19.4625 / 25.9771 / 32.2345 / 36.0 dB clamped, m-396).
TEST (serum_fx_limiter_classic_flag_and_linear_makeup)
{
    auto importComp = [] (double ratio, double makeup, bool multiband)
    {
        Preset p;
        p.set ("FXRack0", map ({ { "FX", arr ({ map ({
            { "type", num (1.0) },
            { "FXComp", map ({ { "plainParams", map ({
                { "kParamEnable", num (1.0) }, { "kParamRatio", num (ratio) },
                { "kParamMakeup", num (makeup) }, { "kParamMultiband", num (multiband ? 1.0 : 0.0) }
            }) } }) }
        }) }) } }));
        return run (p.file ("Limiter"));
    };

    const auto lim1 = importComp (1.0e6, 1.0, false);
    const auto lim5 = importComp (1.0e6, 5.0, false);
    const auto lim10 = importComp (1.0e6, 10.0, false);
    const auto lim20 = importComp (1.0e6, 20.0, false);
    const auto lim31 = importComp (1.0e6, 31.0, false);
    const auto comp4 = importComp (4.0, 10.0, false);
    const auto mbLim = importComp (1.0e6, 10.0, true);

    CHECK_NEAR (value (lim1, "compressor.classic_limit"), 1.0, 1e-4);
    CHECK_NEAR (value (comp4, "compressor.classic_limit"), 0.0, 1e-4);
    CHECK_NEAR (value (mbLim, "compressor.classic_limit"), 0.0, 1e-4);
    CHECK_NEAR (slotPlain (lim5, 0, "compressor.high.gain"), 19.4625, 0.005);
    CHECK_NEAR (slotPlain (lim10, 0, "compressor.high.gain"), 25.9771, 0.005);
    CHECK_NEAR (slotPlain (lim20, 0, "compressor.high.gain"), 32.2345, 0.005);
    CHECK_NEAR (slotPlain (lim31, 0, "compressor.high.gain"), 36.0, 0.005);
}

// A finite-ratio single-band compressor puts the peak compressor of the engine where the source reduces the same: the limiter ceiling of the threshold knob 0.40 dB lower (m-438);
// the limiter detent keeps the ceiling of the table.
TEST (serum_fx_single_band_compressor_threshold_follows_the_measured_reduction)
{
    auto importThreshold = [] (double thresh, double ratio)
    {
        Preset p;
        p.set ("FXRack0", map ({ { "FX", arr ({ map ({
            { "type", num (1.0) },
            { "FXComp", map ({ { "plainParams", map ({
                { "kParamEnable", num (1.0) }, { "kParamThresh", num (thresh) }, { "kParamRatio", num (ratio) }
            }) } }) }
        }) }) } }));
        return run (p.file ("Threshold"));
    };
    const auto knob50 = importThreshold (0.5, 4.0);
    const auto knob60 = importThreshold (0.6, 4.0);
    const auto knob90 = importThreshold (0.9, 4.0);
    const auto limiter = importThreshold (0.6, 1.0e6);
    CHECK_NEAR (slotPlain (knob50, 0, "compressor.mid.upper_threshold"), -7.34 - 0.40, 0.05);
    CHECK_NEAR (slotPlain (knob60, 0, "compressor.low.upper_threshold"), -13.15 - 0.40, 0.05);
    CHECK_NEAR (slotPlain (knob90, 0, "compressor.high.upper_threshold"), -49.27 - 0.40, 0.05);
    CHECK_NEAR (slotPlain (importThreshold (0.95, 8.0), 0, "compressor.low.upper_threshold"), -67.27 - 0.40, 0.05);
    CHECK_NEAR (slotPlain (importThreshold (1.0, 8.0), 0, "compressor.low.upper_threshold"), -109.66, 0.05);   // the source stops reducing near -97 dB
    CHECK_NEAR (slotPlain (limiter, 0, "compressor.mid.upper_threshold"), -13.15, 0.05);
}

// The EQ output level: the source gain is (2 v) ^ 2 on a flat EQ (v 0.1 / 0.25 / 0.3923 / 0.5 / 0.75 / 1 = -27.96 / -12.04 / -4.22 / 0 / +7.04 / +12.04 dB, m-446); the parameter was dropped before.
TEST (serum_fx_eq_level_out_follows_the_source_square_law)
{
    const auto importEq = [] (double levelOut)
    {
        return run (wrapFxRack ({ fxModule ("FXEQ", 3.0, { { "kParamEnable", num (1.0) }, { "kParamLevelOut", num (levelOut) } }) }));
    };
    CHECK_NEAR (slotPlain (importEq (0.5), 0, "eq.level"), 0.0, 1.0e-3);
    CHECK_NEAR (slotPlain (importEq (0.3923445), 0, "eq.level"), -4.22, 0.01);
    CHECK_NEAR (slotPlain (importEq (0.25), 0, "eq.level"), -12.04, 0.01);
    CHECK_NEAR (slotPlain (importEq (0.75), 0, "eq.level"), 7.04, 0.01);
    CHECK_NEAR (slotPlain (importEq (1.0), 0, "eq.level"), 12.0, 0.01);   // the knob ends at +12 dB
    CHECK (! hasReportItem (importEq (0.3923445), ItemKind::dropped, "kParamLevelOut"));
}

// The source Bode shifter has no static wet gain: with the mix table alone (no extra +1.5 dB) the stage level of the imported unit equals the source within 0.01 dB at Wet 25 / 50 / 75 / 100,
// at Shift 0 and at Shift 100 Hz (m-478). Wet 100 gives mix 100 and level 0 dB.
TEST (serum_fx_bode_wet_maps_to_the_mix_without_a_static_gain)
{
    const double wets[4] = { 25.0, 50.0, 75.0, 100.0 };
    const double wantMix[4] = { 33.299, 50.0, 66.701, 100.0 };
    const double wantLevel[4] = { 3.52, 6.0206, 3.52, 0.0 };
    for (int k = 0; k < 4; ++k)
    {
        const double w = wets[k];
        const auto bytes = wrapFxRack ({
            fxModule ("FXBode", 12.0, {
                { "kParamEnable", num (1.0) },
                { "kParamShift", num (0.0) },
                { "kParamWet", num (w) }
            })
        });
        const auto r = run (bytes);
        CHECK_EQ (r.status, ImportStatus::ok);
        CHECK_NEAR (slotPlain (r, 0, "bode.mix"), wantMix[k], 0.01);
        CHECK_NEAR (slotPlain (r, 0, "bode.level"), wantLevel[k], 0.01);
    }
}

TEST (serum_fx_bode_output_mix_rides_on_the_classic_output_mix_key)
{
    const auto r = run (wrapFxRack ({ fxModule ("FXBode", 12.0, { { "kParamEnable", num (1.0) }, { "kParamOutputMix", num (-50.0) } }) }));
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r, 0, "bode.classic_out_mix"), -50.0, 1e-3);
    CHECK (! hasReportItem (r, ItemKind::dropped, "kParamOutputMix"));
    const auto d = run (wrapFxRack ({ fxModule ("FXBode", 12.0, { { "kParamEnable", num (1.0) } }) }));
    CHECK_NEAR (slotPlain (d, 0, "bode.classic_out_mix"), 0.0, 1e-3);
}

// The route onto the Level knob of an FX unit keeps the source depth: the module adds it to the source knob (gain (2 v)^2, classicLevelDb), so the 24 / 12 dB limit of the dB destinations does not apply
// (a route of 25 percent at macro 100 gave +7.05 dB on the source, 12 dB at 50 percent, silence at -50 percent).
TEST (serum_fx_level_route_keeps_the_source_depth)
{
    Preset p;
    p.set ("FXRack0", map ({ { "FX", arr ({ fxModule ("FXFilter", 7.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("H12") }, { "kParamFreq", num (0.35) }, { "kParamWet", num (100.0) } }) }) } }));
    const auto slot = [] (double amount)
    {
        return map ({ { "source", nums ({ 16.0, 0.0 }) }, { "destModuleTypeString", text ("FXFilter") }, { "destModuleID", num (0) },
                      { "destModuleParamName", text ("kParamLevelOut") }, { "plainParams", plain ({ { "kParamAmount", amount } }) } });
    };
    p.set ("ModSlot0", slot (25.0));
    p.set ("ModSlot1", slot (-100.0));
    const auto r = run (p.file ("FXFixture"));
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (r.values.plain[modSlotParams (0).amount], 25.0, 1e-3);
    CHECK_NEAR (r.values.plain[modSlotParams (1).amount], -100.0, 1e-3);
}

TEST (serum_fx_reverb_predelay_tempo_sync_picks_the_measured_note_value_at_120_bpm)
{
    // source onsets of a 100 % wet Hall for the stored knob value with the sync on (sweep of 140 values): value -> note value in ms
    const struct { double knob, ms; } rows[] = {
        { 0.0, 5.2083 }, { 1.0e-6, 5.8594 }, { 5.0e-6, 7.8125 }, { 4.0e-5, 10.4167 }, { 1.0e-4, 11.7188 }, { 5.0e-4, 15.625 }, { 0.001, 20.8333 }, { 0.0025, 23.4375 }, { 0.005, 31.25 },
        { 0.01, 41.6667 }, { 0.0158, 46.875 }, { 0.02, 62.5 }, { 0.04, 83.3333 }, { 0.05, 93.75 }, { 0.0794, 125.0 }, { 0.1, 166.6667 }, { 0.158, 187.5 }, { 0.2, 250.0 }, { 0.2512, 300.0 },
        { 0.0278, 62.5 }, { 0.5, 500.0 } };
    for (const auto& row : rows)
    {
        const auto bytes = wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kHall") }, { "kParamPreDelay", num (row.knob) }, { "kParamPreDelayBeatSync", num (1.0) } }) });
        const auto r = run (bytes);
        CHECK_EQ (r.status, ImportStatus::ok);
        CHECK_NEAR (slotPlain (r, 0, "reverb.predelay"), std::min (row.ms, 300.0), 1e-3);   // our pre-delay ends at 300 ms
        CHECK (! hasReportItem (r, ItemKind::dropped, "kParamPreDelayBeatSync"));
    }
    // the sync off keeps the knob in seconds
    const auto off = run (wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamPreDelay", num (0.045) }, { "kParamPreDelayBeatSync", num (0.0) } }) }));
    CHECK_NEAR (slotPlain (off, 0, "reverb.predelay"), 45.0, 0.05);
}

TEST (serum_fx_vintage_reverb_without_a_stored_scale_uses_the_source_tank_lengths)
{
    // The source omits the scale knob at its factory default.
    const auto missing = run (wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kVintage") }, { "kParamSize", num (45.10485231876373) }, { "kParamDelay", num (22.80530475929354) } }) }));
    const auto stored = run (wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kVintage") }, { "kParamSize", num (45.10485231876373) }, { "kParamDelay", num (22.80530475929354) }, { "kParamVintageScale", num (70.0) }, { "kParamVintageScaleB", num (70.0) }, { "kParamMode", num (70.0) } }) }));
    CHECK_EQ (missing.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (missing, 0, "reverb.size"), slotPlain (stored, 0, "reverb.size"), 1e-3);
    CHECK_NEAR (slotPlain (missing, 0, "reverb.size"), 70.0, 1e-3);
}

TEST (serum_fx_phaser_pole_count_and_depth2_ride_on_the_blend_and_depth2_keys)
{
    const auto r = run (wrapFxRack ({ fxModule ("FXPhaser", 8.0, { { "kParamEnable", num (1.0) }, { "kParamNumPoles", num (8.0) }, { "kParamDepth2", num (0.25) } }) }));
    CHECK_EQ (r.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (r, 0, "phaser.blend"), 7.0 * 100.0 / 17.0, 0.05);
    CHECK_NEAR (slotPlain (r, 0, "phaser.depth2"), 12.0, 1e-3);
    CHECK (! hasReportItem (r, ItemKind::dropped, "kParamNumPoles"));
    CHECK (! hasReportItem (r, ItemKind::dropped, "kParamDepth2"));
    // the source defaults: 4 poles, Depth 2 at 0.5
    const auto d = run (wrapFxRack ({ fxModule ("FXPhaser", 8.0, { { "kParamEnable", num (1.0) } }) }));
    CHECK_NEAR (slotPlain (d, 0, "phaser.blend"), 3.0 * 100.0 / 17.0, 0.05);
    CHECK_NEAR (slotPlain (d, 0, "phaser.depth2"), 24.0, 1e-3);
}

TEST (serum_fx_absent_parameters_take_the_table_defaults)
{
    // one table of source defaults (the serumDefault column): a unit that stores only its Enable has every table row at the converted default, the Chorus, Flanger, Utility, Hyper and Bode rows whose key no
    // special mapping rewrites
    struct Unit { const char* name; double code; int type; };
    const Unit units[] = { { "FXChorus", 1.0, kFxTypeChorus }, { "FXFlanger", 7.0, kFxTypeFlanger }, { "FXUtils", 11.0, kFxTypeUtility }, { "FXBode", 12.0, kFxTypeBode } };
    int checked = 0;
    for (const Unit& u : units)
    {
        const auto r = run (wrapFxRack ({ fxModule (u.name, u.code, { { "kParamEnable", num (1.0) } }) }));
        CHECK_EQ (r.status, ImportStatus::ok);
        size_t count = 0;
        const auto* rows = synthyboy::serumimport::fxRulesOf (u.type, count);
        for (size_t i = 0; i < count; ++i)
        {
            const auto& rule = rows[i];
            if (! std::isfinite (rule.serumDefault) || rule.conv == synthyboy::serumimport::Conv::enumName || std::strcmp (rule.key, "utility.hpf") == 0)
                continue;
            const double got = slotPlain (r, 0, rule.key);
            if (got < -99998.0) continue;   // the key is not a parameter of the module
            CHECK_NEAR (got, synthyboy::serumimport::convert (rule, rule.serumDefault), 1e-3 * std::max (1.0, std::fabs (got)));
            ++checked;
        }
    }
    CHECK (checked >= 20);
}

TEST (serum_fx_distortion_filter_without_stored_frequency_and_bandwidth_takes_the_source_defaults)
{
    // a file stores no default: Freq 0.5343 and BW 1.95 of the distortion filter (m-549), the same laws as for a stored value
    const auto missing = run (wrapFxRack ({ fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamPrePost", num (1.0) } }) }));
    const auto stored = run (wrapFxRack ({ fxModule ("FXDistortion", 4.0, { { "kParamEnable", num (1.0) }, { "kParamPrePost", num (1.0) }, { "kParamFreq", num (0.5343) }, { "kParamBW", num (1.95) } }) }));
    CHECK_EQ (missing.status, ImportStatus::ok);
    CHECK_NEAR (slotPlain (missing, 0, "distortion.filter_cutoff"), slotPlain (stored, 0, "distortion.filter_cutoff"), 1e-3);
    CHECK_NEAR (slotPlain (missing, 0, "distortion.filter_resonance"), slotPlain (stored, 0, "distortion.filter_resonance"), 1e-3);
    CHECK_NEAR (slotPlain (missing, 0, "distortion.filter_resonance"), 39.5, 0.5);
}

TEST (serum_fx_vintage_reverb_without_stored_mode_scale_b_and_freq_c_takes_70)
{
    const auto missing = run (wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kVintage") } }) }));
    const auto stored = run (wrapFxRack ({ fxModule ("FXReverb", 6.0, { { "kParamEnable", num (1.0) }, { "kParamType", text ("kVintage") }, { "kParamVintageScale", num (70.0) }, { "kParamVintageScaleB", num (70.0) }, { "kParamMode", num (70.0) }, { "kParamFreqC", num (70.0) } }) }));
    for (const char* key : { "reverb.size", "reverb.er_size", "reverb.diff_a", "reverb.diff_b" })
        CHECK_NEAR (slotPlain (missing, 0, key), slotPlain (stored, 0, key), 1e-3);
}
