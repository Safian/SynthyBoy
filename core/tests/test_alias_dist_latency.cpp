// SynthyBoy - engine tests: the latency of the distortion, the Bode shifter and the limiter: what is reported and where the signal starts.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../../bench/fx_slot.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/params.h"
#include "synthyboy/quality.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;
using KV = std::vector<std::pair<std::string, float>>;

void setParam (IEngine& e, const char* key, float v)
{
    if (bench::setFx (e, key, v))
        return;
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}

std::string poolKey (int slot, const char* what)
{
    char buf[48];
    std::snprintf (buf, sizeof buf, "fxi%02d.%s", slot, what);
    return buf;
}

void setSlot (IEngine& e, int slot, int type, int rack = 0, int order = 1023, bool on = true)
{
    float d[kFxInstanceParams];
    fxInstanceDefaults (type, d);
    setParam (e, poolKey (slot, "type").c_str(), static_cast<float> (type));
    for (int k = 0; k < kFxInstanceParams; ++k)
    {
        char name[8];
        std::snprintf (name, sizeof name, "p%02d", k + 1);
        setParam (e, poolKey (slot, name).c_str(), d[k]);
    }
    setParam (e, poolKey (slot, "rack").c_str(), static_cast<float> (rack));
    setParam (e, poolKey (slot, "order").c_str(), static_cast<float> (order));
    setParam (e, poolKey (slot, "on").c_str(), on ? 1.0f : 0.0f);
}

// The first sample above this level is the onset: the linear phase filters (distortion, Bode) ring below it before their centre.
constexpr float kOnsetLevel = 1.0e-2f;

struct LatencyResult { int reported; double onset; };

LatencyResult measureLatency (const Quality& q, const KV& cfg, const std::vector<std::pair<int, int>>& slots = {}, bool slotOn = true)
{
    auto e = createEngine();
    e->setParam (kParamMasterPolyphony, 32.0f);
    e->prepare (kSr, 256, q);
    setParam (*e, "osc1.wavetable", 0.0f);
    setParam (*e, "osc1.level", 100.0f);
    setParam (*e, "filter1.on", 0.0f);
    setParam (*e, "env1.attack", 0.0f);
    setParam (*e, "master.volume", 0.0f);
    for (const auto& kv : cfg)
        setParam (*e, kv.first.c_str(), kv.second);
    int slot = 1;
    for (const auto& s : slots)
        setSlot (*e, slot++, s.first, s.second, 1023, slotOn);
    const auto r = sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69) }, static_cast<int> (0.5 * kSr), 256);
    double onset = -1.0;
    for (size_t i = 0; i < r.left.size(); ++i)
        if (std::fabs (r.left[i]) > kOnsetLevel)
        {
            onset = static_cast<double> (i) - 0.1 * kSr;
            break;
        }
    return { e->latencySamples(), onset };
}

} // namespace

// The distortion has 7 samples of delay at every tier (docs/dsp-knowledge/distortion.md).
TEST (alias_dist_latency_reported_when_the_module_is_on)
{
    for (const Tier tier : { Tier::low, Tier::medium, Tier::high })
    {
        const Quality q = qualityForTier (tier);
        const auto plain = measureLatency (q, {});
        CHECK_EQ (plain.reported, 0);
        auto check = [&] (const LatencyResult& r, int samples)
        {
            CHECK_EQ (r.reported, samples);
            CHECK (std::fabs ((r.onset - plain.onset) - samples) <= 1.5);
        };
        check (measureLatency (q, { { "distortion.on", 1.0f } }), 7);
        // the dry path is delayed too
        check (measureLatency (q, { { "distortion.on", 1.0f }, { "distortion.mix", 0.0f } }), 7);
        check (measureLatency (q, { { "distortion.on", 1.0f }, { "main.fx_bypass", 1.0f } }), 0);
        // the Direct destination is delayed to match Main
        check (measureLatency (q, { { "distortion.on", 1.0f }, { "osc1.destination", 4.0f } }), 7);
        // added to the 11 samples of Bode
        check (measureLatency (q, { { "distortion.on", 1.0f }, { "bode.on", 1.0f }, { "bode.mix", 100.0f } }), 11 + 7);
        CHECK_EQ (measureLatency (q, {}, { { kFxTypeDistortion, 0 } }, true).reported, 7);
        // a bypassed slot keeps the delay
        CHECK_EQ (measureLatency (q, {}, { { kFxTypeDistortion, 0 } }, false).reported, 7);
    }
}

TEST (alias_dist_latency_of_bode_and_the_limiter)
{
    const Quality high = qualityForTier (Tier::high);
    const auto plain = measureLatency (high, {});
    CHECK_EQ (plain.reported, 0);

    const int L = 11; // the latency of the Bode shifter
    // the look-ahead of the limiter (Ratio at its top, one band): 0.99 ms + 0.005 x Attack (90.1 ms), docs/dsp-knowledge/compressor.md
    const int Lim = static_cast<int> (kSr * (0.00099 + 0.000005 * 90.1));
    // The shifted signal of Bode passes an all-pass pair, not a delay: its first samples (under -60 dB) come up to 2 samples before the dry path, which is delayed by L exactly.
    constexpr double kOnsetSlack = 2.0;
    struct Case { const char* name; KV cfg; std::vector<std::pair<int, int>> slots; int reported; };
    const std::vector<Case> cases = {
        { "bode in main", { { "bode.on", 1 }, { "bode.mix", 100 } }, {}, L },
        { "bode in main, dry", { { "bode.on", 1 }, { "bode.mix", 0 } }, {}, L },
        { "bode in bus 1, dest main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 } }, {}, L },
        { "bode in bus 1, dest direct", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "bus1.destination", 1 } }, {}, L },
        { "limiter", { { "compressor.on", 1 }, { "compressor.ratio", 64 } }, {}, Lim },
        { "bode + limiter in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "compressor.on", 1 }, { "compressor.ratio", 64 } }, {}, L + Lim },
        { "bode in bus 1 + limiter in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "compressor.on", 1 }, { "compressor.ratio", 64 } }, {}, L + Lim },
        { "bode slot in main", {}, { { kFxTypeBode, 0 } }, L },
        { "compressor slot, defaults", {}, { { kFxTypeCompressor, 0 } }, 0 },
    };
    for (const Case& c : cases)
    {
        const auto r = measureLatency (high, c.cfg, c.slots);
        CHECK_EQ (r.reported, c.reported);
        CHECK (std::fabs ((r.onset - plain.onset) - c.reported) <= kOnsetSlack);
    }
}
