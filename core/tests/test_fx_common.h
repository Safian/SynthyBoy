// SynthyBoy - engine tests, effects: the includes and the helpers that more than one file of test_fx_*.cpp uses.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "dsp/fastmath.h"
#include "../../bench/fx_slot.h"
#include "fx/fx_chain.h"
#include "fx/fx_compressor.h"
#include "fx/fx_effects.h"
#include "fx/fx_hyper.h"
#include "fx/fx_latency.h"
#include "voice/filter_setup.h"
#include "voice/filter_unit.h"
#include "oracle.h"
#include "synthyboy/filters/filter_types.h"
#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/engine.h"
#include "synthyboy/fx_types.h"
#include "synthyboy/readout.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;
bool verbose() { return std::getenv ("SBFX_VERBOSE") != nullptr; }

std::unique_ptr<IEngine> make (int block = 256)
{
    auto e = createEngine();
    e->setParam (kParamMasterPolyphony, 32.0f);
    e->prepare (kSr, block, qualityForTier (Tier::high));
    return e;
}

void set (IEngine& e, const char* key, float v)
{
    if (bench::setFx (e, key, v))
        return;
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}


/** A short saw burst: osc1 level 100, env attack 0 / decay 20 ms / sustain 0. */
void burstPatch (IEngine& e, int wavetable = 1)
{
    set (e, "osc1.wavetable", static_cast<float> (wavetable));
    set (e, "osc1.level", 100);
    set (e, "filter1.on", 0);
    set (e, "master.volume", 0);
    set (e, "env1.attack", 0);
    set (e, "env1.decay", 20);
    set (e, "env1.sustain", 0);
    set (e, "env1.release", 5);
}

double rt60 (const std::vector<float>& x, size_t from)
{
    // Schroeder backward integration; RT60 from the -5 .. -35 dB part (x2)
    std::vector<double> edc (x.size() - from);
    double acc = 0.0;
    for (size_t i = x.size(); i-- > from;)
    {
        acc += static_cast<double> (x[i]) * x[i];
        edc[i - from] = acc;
    }
    const double total = edc[0];
    double t5 = -1.0, t35 = -1.0;
    for (size_t i = 0; i < edc.size(); ++i)
    {
        const double db = 10.0 * std::log10 (std::max (edc[i] / total, 1.0e-30));
        if (t5 < 0.0 && db <= -5.0)
            t5 = static_cast<double> (i) / kSr;
        if (t35 < 0.0 && db <= -35.0)
        {
            t35 = static_cast<double> (i) / kSr;
            break;
        }
    }
    return (t5 >= 0.0 && t35 >= 0.0) ? 2.0 * (t35 - t5) : -1.0;
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// white noise through a patch: the gain of the spectrum against a reference patch at the nine frequencies of the EQ table

namespace
{
using KV = std::vector<std::pair<std::string, float>>;

std::vector<double> bandPowers (const std::vector<float>& x, const std::vector<double>& freqs, size_t from, size_t N = 8192)
{
    std::vector<double> acc (N / 2, 0.0);
    for (size_t pos = from; pos + N <= x.size(); pos += N / 2)
    {
        const auto ps = oracle::powerSpectrum (x, pos, N);
        for (size_t i = 0; i < N / 2; ++i)
            acc[i] += ps[i];
    }
    std::vector<double> out;
    for (double f : freqs)
    {
        const size_t c = static_cast<size_t> (f / (kSr / static_cast<double> (N)) + 0.5);
        double s = 0;
        for (size_t i = c - 6; i <= c + 6 && i < acc.size(); ++i)
            s += acc[i];
        out.push_back (s);
    }
    return out;
}

oracle::Overrides noiseBase (const KV& extra)
{
    oracle::Overrides ov = { { "osc1.on", 0 }, { "noise.on", 1 }, { "noise.level", 50 }, { "filter1.on", 0 }, { "master.volume", -6 }, { "env1.attack", 0 }, { "env1.release", 50 } };
    // the effect keys become the writes of their slots
    ParamValues values = ParamValues::defaults();
    std::vector<std::string> slotKeys;
    for (auto& e : extra)
    {
        const int type = bench::fxTypeOfKey (e.first.c_str());
        if (type == 0 || ! bench::setFx (values.plain, e.first.c_str(), e.second))
        {
            ov.push_back (e);
            continue;
        }
        const FxInstanceKeys& k = fxInstanceKeys (bench::fxSlotOfType (type));
        std::vector<int> written = { k.type, k.on, k.rack, k.order };
        written.insert (written.end(), k.p, k.p + kFxInstanceParams);
        for (int idx : written)
        {
            const std::string key = paramTable()[idx].key;
            if (std::find (slotKeys.begin(), slotKeys.end(), key) == slotKeys.end())
                slotKeys.push_back (key);
        }
    }
    for (const auto& key : slotKeys)
        ov.push_back ({ key, values.plain[findParamIndex (findParamByKey (key.c_str())->id)] });
    return ov;
}

/** dB gain of the effect patch against the same patch without it. */
std::vector<double> fxGain (const KV& fx, const std::vector<double>& freqs, int note = 69, double seconds = 3.2)
{
    oracle::Note n;
    n.key = note;
    n.length = seconds - 0.1;
    const auto a = oracle::render (noiseBase (fx), { n }, seconds, kSr);
    const auto b = oracle::render (noiseBase ({}), { n }, seconds, kSr);
    const auto pa = bandPowers (a.l, freqs, static_cast<size_t> (0.4 * kSr)), pb = bandPowers (b.l, freqs, static_cast<size_t> (0.4 * kSr));
    std::vector<double> g;
    for (size_t i = 0; i < freqs.size(); ++i)
        g.push_back (10.0 * std::log10 (pa[i] / pb[i]));
    return g;
}

const std::vector<double> kEqFreqs = { 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// the effect instance pool

namespace
{
std::string poolKey (int slot, const char* what)
{
    char buf[48];
    std::snprintf (buf, sizeof buf, "fxi%02d.%s", slot, what);
    return buf;
}

/** Puts a slot of `type` on with the defaults of the type (what choosing a type does in the UI). */
void setSlot (IEngine& e, int slot, int type, int rack = 0, int order = 1023, bool on = true)
{
    float d[kFxInstanceParams];
    fxInstanceDefaults (type, d);
    set (e, poolKey (slot, "type").c_str(), static_cast<float> (type));
    for (int k = 0; k < kFxInstanceParams; ++k)
    {
        char name[8];
        std::snprintf (name, sizeof name, "p%02d", k + 1);
        set (e, poolKey (slot, name).c_str(), d[k]);
    }
    set (e, poolKey (slot, "rack").c_str(), static_cast<float> (rack));
    set (e, poolKey (slot, "order").c_str(), static_cast<float> (order));
    set (e, poolKey (slot, "on").c_str(), on ? 1.0f : 0.0f);
}

void sawPatch (IEngine& e)
{
    set (e, "osc1.wavetable", 1);
    set (e, "osc1.level", 100);
    set (e, "filter1.on", 0);
    set (e, "master.volume", 0);
    set (e, "env1.attack", 0);
    set (e, "env1.sustain", 100);
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// one effect module on its own

namespace
{
/** The plain values a module of a type reads (by schema row), set by key; the defaults of the type otherwise. */
struct ModuleValues
{
    int type;
    float v[kFxInstanceParams] = {};
    explicit ModuleValues (int effectType) : type (effectType)
    {
        for (int i = 0; i < fxTypeDescriptor (type).count; ++i)
            v[i] = fxInstanceSource (type, i)->def;
    }
    float& operator[] (const char* key)
    {
        const int number = fxSchemaNumber (type, key);
        CHECK (number >= 0);
        return v[std::max (number, 0)];
    }
};
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// envelope delay under modulation

namespace
{
double envOnsetMs (const KV& cfg)
{
    auto e = make();
    set (*e, "osc1.wavetable", 0);
    set (*e, "osc1.level", 100);
    set (*e, "filter1.on", 0);
    set (*e, "master.volume", 0);
    set (*e, "env1.attack", 0);
    set (*e, "env1.sustain", 100);
    for (auto& kv : cfg)
        set (*e, kv.first.c_str(), kv.second);
    const int start = static_cast<int> (0.1 * kSr);
    const auto r = sbtest::render (*e, { sbtest::noteOn (start, 60) }, static_cast<int> (3.0 * kSr), 512);
    for (size_t i = static_cast<size_t> (start); i < r.left.size(); ++i)
        if (std::fabs (r.left[i]) > 1.0e-4f)
            return (static_cast<double> (i) - start) * 1000.0 / kSr;
    return -1.0;
}

float srcChoiceFx (const char* key)
{
    for (size_t i = 0; i < modSourceCount(); ++i)
        if (std::string (modSourceTable()[i].key) == key)
            return static_cast<float> (i + 1);
    return 0.0f;
}

float dstChoiceFx (const char* key)
{
    const ParamInfo* p = findParamByKey (bench::fxSlotKey (key).c_str());
    return p != nullptr ? static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (findParamIndex (p->id)))) : 0.0f;
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// Convolve: the impulse from the content store, both laws

namespace
{
std::vector<uint8_t> wavBytes (const std::vector<float>& mono, int rate)
{
    std::vector<uint8_t> b;
    auto put32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back (static_cast<uint8_t> (v >> (8 * i))); };
    auto put16 = [&] (uint16_t v) { b.push_back (static_cast<uint8_t> (v)); b.push_back (static_cast<uint8_t> (v >> 8)); };
    const uint32_t dataBytes = static_cast<uint32_t> (mono.size() * 2);
    b.insert (b.end(), { 'R', 'I', 'F', 'F' });
    put32 (36 + dataBytes);
    b.insert (b.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
    put32 (16);
    put16 (1);
    put16 (1);
    put32 (static_cast<uint32_t> (rate));
    put32 (static_cast<uint32_t> (rate * 2));
    put16 (2);
    put16 (16);
    b.insert (b.end(), { 'd', 'a', 't', 'a' });
    put32 (dataBytes);
    for (float v : mono)
        put16 (static_cast<uint16_t> (static_cast<int16_t> (std::lround (std::clamp (v, -1.0f, 1.0f) * 32767.0f))));
    return b;
}
} // namespace
