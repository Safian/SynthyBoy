// SynthyBoy - tests of imported FX stage mappings and FX modulation parameters.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <vector>

#include "serum_fixtures.h"
#include "synthyboy/fx_rack.h"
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
    CHECK_NEAR (slotPlain (r, 0, "reverb.decay"), 2140.7, 30.0);
    CHECK_NEAR (slotPlain (r, 0, "reverb.chorus_rate"), 0.15 + 0.04 * 19.708, 0.02);
    CHECK (slotPlain (r, 0, "reverb.pre_low_cut") < 40.0);
    CHECK (slotPlain (r, 0, "reverb.pre_high_cut") > 11900.0);
    CHECK (! hasReportItem (r, ItemKind::dropped, "FXReverb"));

    // Verify kParamSize scales Vintage T60 linearly (size 10 vs 61.7 -> ~0.35s).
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
    CHECK_NEAR (slotPlain (rSmall, 0, "reverb.decay"), 349.5, 40.0);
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
