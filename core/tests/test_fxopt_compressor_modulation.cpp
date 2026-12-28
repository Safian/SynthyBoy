// SynthyBoy - regression: the continuous compressor values are modulation destinations and reach the DSP.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../../bench/fx_slot.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "fx/fx_compressor.h"
#include "fx/fx_module.h"
#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/modulation.h"
#include "synthyboy/state.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;
namespace
{
int indexOf (const char* key)
{
    const auto* p = findParamByKey (bench::fxSlotKey (key).c_str());
    CHECK (p != nullptr);
    return p != nullptr ? findParamIndex (p->id) : 0;
}
void set (IEngine& e, const char* key, float value)
{
    if (! bench::setFx (e, key, value))
        e.setParam (paramTable()[indexOf (key)].id, value);
}
const char* const bands[] = { "low", "mid", "high" };
const char* const fields[] = { "gain", "threshold", "deadband", "ratio", "upward" };
std::string bandKey (int b, int f) { return std::string ("compressor.") + bands[b] + "." + fields[f]; }
double difference (const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0;
    for (size_t i = 0; i < a.size(); ++i) d += std::fabs (static_cast<double> (a[i]) - b[i]);
    return d;
}
std::unique_ptr<IEngine> patch (bool enabled)
{
    auto e = createEngine();
    Quality q = qualityForTier (Tier::high);
    e->prepare (48000, 128, q);
    set (*e, "osc1.on", 1); set (*e, "osc2.on", 0); set (*e, "osc3.on", 0);
    set (*e, "filter1.on", 0); set (*e, "filter2.on", 0);
    set (*e, "env1.attack", 0); set (*e, "env1.decay", 0); set (*e, "env1.sustain", 100);
    set (*e, "env2.attack", 80); set (*e, "env2.decay", 0); set (*e, "env2.sustain", 100);
    set (*e, "compressor.on", enabled ? 1 : 0); set (*e, "compressor.multiband", 1);
    set (*e, "compressor.mix", 100); set (*e, "compressor.threshold", 70);
    return e;
}
void route (IEngine& e, const char* destination, float amount)
{
    const int d = indexOf (destination);
    set (e, "mod01.source", 2); // Env 2: a voice envelope on a global FX destination.
    set (e, "mod01.destination", static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (d))));
    set (e, "mod01.amount", amount);
}
std::vector<float> sounding (IEngine& e)
{
    return sbtest::render (e, { sbtest::noteOn (0, 48) }, 16384, 128).left;
}
}

TEST (fx_compressor_band_values_are_modulation_destinations)
{
    for (int b = 0; b < 3; ++b)
        for (int f = 0; f < 5; ++f)
        {
            const int idx = indexOf (bandKey (b, f).c_str());
            CHECK ((paramTable()[idx].flags & kParamModulatable) != 0);
            const size_t choice = modDestinationChoiceOf (static_cast<size_t> (idx));
            CHECK (choice != 0u);
            CHECK_EQ (modDestinationParamIndex (choice), idx);
        }
}

TEST (fx_compressor_envelope_changes_output_and_zero_depth_or_off_is_identical)
{
    auto plain = patch (true); const auto baseline = sounding (*plain);
    auto zero = patch (true); route (*zero, "compressor.mid.threshold", 0);
    CHECK_EQ (sounding (*zero), baseline);
    auto env = patch (true); route (*env, "compressor.mid.threshold", 25);
    const auto mod = sounding (*env);
    CHECK (sbtest::allFinite (mod));
    CHECK (difference (mod, baseline) > 1.0);
    auto off = patch (false); const auto dry = sounding (*off);
    auto offEnv = patch (false); route (*offEnv, "compressor.mid.threshold", 25);
    CHECK_EQ (sounding (*offEnv), dry);
    CHECK_EQ (env->getParam (paramTable()[indexOf ("compressor.mid.threshold")].id), plain->getParam (paramTable()[indexOf ("compressor.mid.threshold")].id));   // the route leaves the knob
}

TEST (fx_compressor_destination_state_roundtrip)
{
    const auto choiceFor = [] (const char* key) { return static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (indexOf (key)))); };
    const float last = static_cast<float> (choiceCount (paramTable()[indexOf ("mod01.destination")]) - 1);
    for (float destination : { 1.0f, choiceFor ("compressor.low.gain"), choiceFor ("compressor.mid.threshold"), choiceFor ("compressor.high.upward"), last })
    {
        ParamValues before = ParamValues::defaults();
        before.plain[indexOf ("mod01.destination")] = destination;
        before.plain[indexOf ("compressor.mid.threshold")] = 0.37f;
        const auto saved = saveState (before);
        ParamValues after = ParamValues::defaults();
        CHECK_EQ (loadState (saved.data(), saved.size(), after).status, LoadStatus::ok);
        CHECK_EQ (after.plain[indexOf ("mod01.destination")], destination);
        CHECK_EQ (after.plain[indexOf ("compressor.mid.threshold")], 0.37f);
    }
}

TEST (fx_compressor_pool_envelope_targets_only_its_own_slot)
{
    const auto& type = fxTypeDescriptor (kFxTypeCompressor);
    auto render = [&] (int activeSlot, int targetSlot, float amount)
    {
        auto e = patch (false);
        int thresholdNumber = -1;
        for (int s = 0; s < 2; ++s)
        {
            const auto& keys = fxInstanceKeys (s);
            e->setParam (paramTable()[keys.type].id, kFxTypeCompressor);
            for (int n = 0; n < type.count; ++n)
            {
                const ParamInfo& src = *fxInstanceSource (kFxTypeCompressor, n);
                float plain = src.def;
                if (std::strcmp (src.key, "compressor.multiband") == 0) plain = 1;
                if (std::strcmp (src.key, "compressor.mix") == 0) plain = 100;
                if (std::strcmp (src.key, "compressor.threshold") == 0) plain = 70;
                if (std::strcmp (src.key, "compressor.mid.threshold") == 0) thresholdNumber = n;
                e->setParam (paramTable()[keys.p[n]].id, fxInstanceNormalise (kFxTypeCompressor, n, plain));
            }
            e->setParam (paramTable()[keys.on].id, s == activeSlot ? 1.0f : 0.0f);
        }
        CHECK (thresholdNumber >= 0);
        const auto& target = paramTable()[fxInstanceKeys (targetSlot).p[thresholdNumber]];
        route (*e, target.key, amount);
        return sounding (*e);
    };
    for (int activeSlot = 0; activeSlot < 2; ++activeSlot)
    {
        const auto plain = render (activeSlot, activeSlot, 0);
        const auto own = render (activeSlot, activeSlot, 25);
        CHECK (sbtest::allFinite (own));
        CHECK (difference (plain, own) > 1.0);
        CHECK_EQ (render (activeSlot, 1 - activeSlot, 25), plain);
    }
}

TEST (one_band_compressor_has_a_hard_ceiling_behind_the_makeup_and_three_bands_have_none)
{
    for (const bool bands : { false, true })
    {
        synth::Compressor c;
        c.prepare (48000.0);
        synth::Compressor::Params p;
        p.knobs.multiband = bands;
        p.knobs.threshold = 0.0f;
        p.knobs.makeup = 31.0f;
        p.mix = 1.0f;
        c.set (p);
        std::vector<float> l (4800), r;
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = 0.5f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / 48000.0f);
        r = l;
        c.process (l.data(), r.data(), static_cast<int> (l.size()));
        const float peak = std::fabs (*std::max_element (l.begin() + 2400, l.end(), [] (float a, float b) { return std::fabs (a) < std::fabs (b); }));
        if (!CHECK (bands ? peak > 5.0f : std::fabs (peak - 3.3244f) < 0.08f)) // the DC blocker behind the ceiling still settles
            std::printf ("    three bands %d: peak %.4f\n", bands, peak);
    }
}
