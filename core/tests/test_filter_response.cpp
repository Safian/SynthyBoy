// SynthyBoy - tests of FilterResponse (core/src/filter_response.cpp): the curve of the real filter code, the readout of the modulated cutoff.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/filter_response.h"
#include "synthyboy/modulation.h"
#include "synthyboy/readout.h"
#include "synthyboy/state.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;
constexpr int kPoints = 512;
constexpr float kMin = 20.0f, kMax = 20000.0f;

void setv (ParamValues& v, const char* key, float x)
{
    const ParamInfo* p = findParamByKey (key);
    if (!CHECK (p != nullptr))
        return;
    v.plain[findParamIndex (p->id)] = constrainValue (*p, x);
}

ParamValues patch (int model, int style, float cutoff, float resonance = 0.0f)
{
    ParamValues v = ParamValues::defaults();
    setv (v, "filter1.on", 1);
    setv (v, "filter1.model", static_cast<float> (model));
    setv (v, "filter1.style", static_cast<float> (style));
    setv (v, "filter1.cutoff", cutoff);
    setv (v, "filter1.resonance", resonance);
    return v;
}

std::vector<float> curve (FilterResponse& fr, const ParamValues& v, FilterResponse::Request req = {})
{
    std::vector<float> db (kPoints);
    fr.compute (v, req, db.data(), kPoints);
    return db;
}

float hzAt (int i) { return kMin * std::pow (kMax / kMin, static_cast<float> (i) / static_cast<float> (kPoints - 1)); }
int indexOf (float hz) { return static_cast<int> (std::lround (std::log (hz / kMin) / std::log (kMax / kMin) * (kPoints - 1))); }
float at (const std::vector<float>& c, float hz) { return c[static_cast<size_t> (indexOf (hz))]; }

/** The frequency (Hz) where the curve first falls to -12 dB or lower, searched from the passband upwards (linear interpolation of dB on the log axis). */
float crossing12 (const std::vector<float>& c)
{
    for (int i = std::max (1, indexOf (30.0f)); i < kPoints; ++i)
        if (c[static_cast<size_t> (i)] <= -12.0f)
        {
            const float a = c[static_cast<size_t> (i - 1)], b = c[static_cast<size_t> (i)];
            const float t = a > b ? (a + 12.0f) / (a - b) : 1.0f; // a > -12 >= b, except where the curve starts below -12 dB
            const float x = std::clamp (t, 0.0f, 1.0f);
            return std::exp (std::log (hzAt (i - 1)) * (1.0f - x) + std::log (hzAt (i)) * x);
        }
    return 0.0f;
}

/** A curve a test can trust: the values are inside the clamp (compute () guarantees finite values and the range by construction, so that alone proves nothing) AND the
    curve carries a signal: a filter that ran away (the engine zeroes a block that exceeds 200) or produced NaN everywhere would show -120 dB flat. (A flat 0 dB is legal: a style a model does not have passes the signal.) */
bool hasSignal (const std::vector<float>& c)
{
    float hi = c[0];
    for (float x : c)
    {
        if (!std::isfinite (x) || x < -120.0f || x > 60.0f)
            return false;
        hi = std::max (hi, x);
    }
    return hi > -100.0f;
}

constexpr int kAnalog = 0, kNormal = 22, kComb = 6;
} // namespace

TEST (filter_response_analog_12_and_24_db_low_pass)
{
    FilterResponse fr (kSr);
    const auto c12 = curve (fr, patch (kAnalog, 0, 1000.0f));
    const auto c24 = curve (fr, patch (kAnalog, 1, 1000.0f));
    CHECK (hasSignal (c12));
    CHECK (hasSignal (c24));
    std::printf ("    analog 12 dB: 100 Hz %.2f dB, 1 kHz %.2f dB, 8 kHz %.2f dB; 24 dB: 100 Hz %.2f, 1 kHz %.2f, 8 kHz %.2f\n", at (c12, 100.0f), at (c12, 1000.0f), at (c12, 8000.0f),
                at (c24, 100.0f), at (c24, 1000.0f), at (c24, 8000.0f));
    CHECK (std::fabs (at (c12, 100.0f)) < 1.5f);
    CHECK (std::fabs (at (c24, 100.0f)) < 1.5f);
    CHECK (at (c12, 8000.0f) < -15.0f);
    CHECK (at (c24, 8000.0f) < -30.0f);
    CHECK (at (c24, 8000.0f) < at (c12, 8000.0f) - 6.0f); // steeper
}

TEST (filter_response_resonance_makes_a_peak_near_the_cutoff)
{
    FilterResponse fr (kSr);
    const auto flat = curve (fr, patch (kAnalog, 0, 1000.0f, 0.0f));
    const auto res = curve (fr, patch (kAnalog, 0, 1000.0f, 90.0f));
    const float pass = at (res, 100.0f);
    float peak = -200.0f, peakHz = 0.0f;
    for (int i = 0; i < kPoints; ++i)
        if (res[static_cast<size_t> (i)] > peak)
            peak = res[static_cast<size_t> (i)], peakHz = hzAt (i);
    std::printf ("    resonance 90 %%: passband %.2f dB, peak %.2f dB at %.0f Hz (without resonance %.2f dB at 1 kHz)\n", pass, peak, peakHz, at (flat, 1000.0f));
    CHECK (peak >= pass + 6.0f);
    CHECK (peakHz > 500.0f && peakHz < 2000.0f);
    // the curve without resonance has no peak and sits well below the resonant one at the cutoff (a display that ignored the knob would fail here)
    float flatPeak = -200.0f;
    for (float x : flat)
        flatPeak = std::max (flatPeak, x);
    CHECK (flatPeak <= at (flat, 100.0f) + 0.5f);
    CHECK (at (res, 1000.0f) > at (flat, 1000.0f) + 10.0f);
    CHECK (hasSignal (flat));
    CHECK (hasSignal (res));
}

// The level at the cutoff rises with every step of the Analog resonance (it once fell from 0 to 40 percent, where most patches sit).
TEST (filter_response_analog_resonance_rises_over_the_whole_knob)
{
    FilterResponse fr (kSr);
    for (int style : { 0, 1 })
    {
        float last = -100.0f;
        for (float res : { 0.0f, 10.0f, 20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f })
        {
            const float db = at (curve (fr, patch (kAnalog, style, 1000.0f, res)), 1000.0f);
            CHECK (db > last + 0.5f);
            last = db;
        }
    }
}

// Dirty (1) and Diode (4): every step of the resonance raises the peak against the passband and lowers the passband itself.
TEST (filter_response_dirty_and_diode_resonance_rises_against_a_falling_passband)
{
    FilterResponse fr (kSr);
    struct Case { int model; float peakHz; }; // the Diode peaks near half its cutoff
    for (const Case c : { Case { 1, 1000.0f }, Case { 4, 500.0f } })
        for (int style : { 0, 1 })
        {
            float lastPeak = -100.0f, lastPass = 100.0f;
            for (float res : { 20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f })
            {
                const std::vector<float> v = curve (fr, patch (c.model, style, 1000.0f, res));
                const float pass = at (v, 100.0f), peak = at (v, c.peakHz) - pass;
                CHECK (peak > lastPeak + 0.5f);
                CHECK (pass < lastPass);
                lastPeak = peak;
                lastPass = pass;
            }
        }
}

TEST (filter_response_cutoff_octave_translates_the_curve)
{
    FilterResponse fr (kSr);
    for (int model : { kAnalog, kNormal })
        for (int style : { 0, 1 })
        {
            const int st = model == kNormal ? 2 + style : style; // Normal: Low 12 / Low 24
            const float a = crossing12 (curve (fr, patch (model, st, 1000.0f)));
            const float b = crossing12 (curve (fr, patch (model, st, 2000.0f)));
            const double octaves = std::log2 (static_cast<double> (b) / static_cast<double> (a));
            std::printf ("    model %d style %d: -12 dB at %.0f Hz and %.0f Hz (%.3f octaves)\n", model, st, a, b, octaves);
            CHECK (a > 0.0f && b > 0.0f);
            CHECK (std::fabs (octaves - 1.0) < 0.1);
        }
}

TEST (filter_response_high_pass_and_band_pass_styles)
{
    FilterResponse fr (kSr);
    // model 22 "Normal": styles 2 / 3 low pass 12 / 24, 4 / 5 high pass 12 / 24, 6 / 7 band pass 12 / 24
    for (int st : { 4, 5 })
    {
        const auto c = curve (fr, patch (kNormal, st, 1000.0f));
        CHECK (at (c, 100.0f) < -15.0f);
        CHECK (at (c, 8000.0f) > -3.0f);
    }
    {
        const auto hp12 = curve (fr, patch (kNormal, 4, 1000.0f)), hp24 = curve (fr, patch (kNormal, 5, 1000.0f));
        CHECK (at (hp24, 100.0f) < at (hp12, 100.0f) - 15.0f); // 24 dB per octave is steeper than 12 on the way down
    }
    for (int st : { 6, 7 })
    {
        const auto c = curve (fr, patch (kNormal, st, 1000.0f));
        CHECK (at (c, 100.0f) < at (c, 1000.0f) - 12.0f);
        CHECK (at (c, 10000.0f) < at (c, 1000.0f) - 12.0f);
        const int top = static_cast<int> (std::max_element (c.begin(), c.end()) - c.begin());
        CHECK (hzAt (top) > 900.0f && hzAt (top) < 1100.0f); // the band pass peaks at its cutoff ...
        CHECK (c[static_cast<size_t> (top)] < -4.0f && c[static_cast<size_t> (top)] > -14.0f); // ... at -6 dB (12) / -12 dB (24), as this model is built
    }
    {
        const auto bp12 = curve (fr, patch (kNormal, 6, 1000.0f)), bp24 = curve (fr, patch (kNormal, 7, 1000.0f));
        CHECK (at (bp24, 100.0f) < at (bp12, 100.0f) - 10.0f);
        CHECK (at (bp24, 10000.0f) < at (bp12, 10000.0f) - 10.0f);
    }
}

TEST (filter_response_comb_has_several_peaks)
{
    FilterResponse fr (kSr);
    ParamValues v = patch (kComb, 0, 400.0f, 70.0f);
    const auto c = curve (fr, v);
    int peaks = 0;
    for (int i = 2; i < kPoints - 2; ++i)
    {
        const float x = c[static_cast<size_t> (i)];
        if (x > c[static_cast<size_t> (i - 1)] && x >= c[static_cast<size_t> (i + 1)] && x > c[static_cast<size_t> (i - 2)] && x > c[static_cast<size_t> (i + 2)])
        {
            // a peak counts when the curve dropped by 3 dB to a trough on both sides before the next peak: look +-40 points
            float lo = x, lo2 = x;
            for (int k = std::max (0, i - 40); k < i; ++k)
                lo = std::min (lo, c[static_cast<size_t> (k)]);
            for (int k = i + 1; k < std::min (kPoints, i + 40); ++k)
                lo2 = std::min (lo2, c[static_cast<size_t> (k)]);
            if (x - lo >= 3.0f && x - lo2 >= 3.0f)
                ++peaks;
        }
    }
    std::printf ("    comb: %d separate peaks\n", peaks);
    CHECK (peaks >= 3);
}

TEST (filter_response_every_model_is_finite_and_fast)
{
    FilterResponse fr (kSr);
    const int models = static_cast<int> (findParamByKey ("filter1.model")->max) + 1; // the list kFilterModels of the table
    CHECK (models == 29);
    double worstMs = 0.0, sumMs = 0.0;
    int worstModel = -1, worstStyle = -1, runs = 0;
    for (int m = 0; m < models; ++m)
        for (int st = 0; st < 12; ++st)
            for (float res : { 20.0f, 100.0f })
            {
                ParamValues v = patch (m, st, 1500.0f, res);
                std::vector<float> db (256);
                // the speed is the thread's own CPU time, the best of several runs: the wall clock of a test that runs in parallel with the whole suite measures the other tests too
                bool ok = true;
                const double ms = sbtest::bestCpuMs (5, [&] { ok = fr.compute (v, {}, db.data(), 256); });
                CHECK (ok);
                if (!CHECK (hasSignal (db)))
                    std::printf ("    model %d style %d res %.0f: not finite / out of range\n", m, st, res);
                sumMs += ms;
                ++runs;
                if (ms > worstMs)
                    worstMs = ms, worstModel = m, worstStyle = st;
            }
    std::printf ("    %d computes (%d samples, %.2f Hz per bin): mean %.3f ms, worst %.3f ms thread CPU, best of 5 (model %d style %d)\n", runs, fr.impulseLength(), fr.binWidthHz(), sumMs / runs, worstMs,
                worstModel, worstStyle);
    if (!sbtest::instrumented())
        CHECK (worstMs < 5.0);
}

TEST (filter_response_overrides_equal_a_changed_snapshot)
{
    FilterResponse fr (kSr);
    for (int model : { kAnalog, 3, 8, kComb })
    {
        ParamValues v = patch (model, 0, 1000.0f, 40.0f);
        const auto base = curve (fr, v);
        FilterResponse::Request same;
        same.cutoffHz = 1000.0f;
        same.resonancePercent = 40.0f;
        const auto withSame = curve (fr, v, same);
        CHECK (std::memcmp (base.data(), withSame.data(), base.size() * sizeof (float)) == 0);

        FilterResponse::Request over;
        over.cutoffHz = 3000.0f;
        over.resonancePercent = 75.0f;
        const auto overridden = curve (fr, v, over);
        const auto snapshot = curve (fr, patch (model, 0, 3000.0f, 75.0f));
        CHECK (std::memcmp (overridden.data(), snapshot.data(), snapshot.size() * sizeof (float)) == 0);
        CHECK (std::memcmp (base.data(), overridden.data(), base.size() * sizeof (float)) != 0);
    }
}

TEST (filter_response_key_tracking_uses_the_reference_note)
{
    FilterResponse fr (kSr);
    ParamValues v = patch (kAnalog, 0, 1000.0f);
    setv (v, "filter1.keytrack", 100.0f);
    FilterResponse::Request r32, r44;
    r32.referenceNote = 32; // the origin key of the key tracking: the knob's cutoff
    r44.referenceNote = 44; // one octave up: cutoff 2 kHz
    CHECK (curve (fr, v, r32) == curve (fr, patch (kAnalog, 0, 1000.0f)));
    const float a = crossing12 (curve (fr, v, r32));
    const float b = crossing12 (curve (fr, v, r44));
    CHECK (std::fabs (std::log2 (static_cast<double> (b) / static_cast<double> (a)) - 1.0) < 0.1);
    FilterResponse::Request r60;
    CHECK (curve (fr, v, r60) == curve (fr, v));
}

TEST (filter_response_is_deterministic_and_filter_2_works)
{
    FilterResponse fr (kSr);
    ParamValues v = patch (3, 1, 2500.0f, 60.0f);
    const auto a = curve (fr, v);
    const auto b = curve (fr, v);
    CHECK (std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0);
    FilterResponse other (kSr); // a fresh instance gives the same bits
    const auto c = curve (other, v);
    CHECK (std::memcmp (a.data(), c.data(), a.size() * sizeof (float)) == 0);

    // filter 2 (off by default) with the same settings gives the same curve as filter 1
    ParamValues w = ParamValues::defaults();
    setv (w, "filter2.on", 1);
    setv (w, "filter2.model", 3);
    setv (w, "filter2.style", 1);
    setv (w, "filter2.cutoff", 2500.0f);
    setv (w, "filter2.resonance", 60.0f);
    FilterResponse::Request r2;
    r2.filter = 2;
    const auto d = curve (fr, w, r2);
    CHECK (std::memcmp (a.data(), d.data(), a.size() * sizeof (float)) == 0);
}

TEST (filter_response_switched_off_returns_false)
{
    FilterResponse fr (kSr);
    ParamValues v = patch (kAnalog, 0, 1000.0f);
    setv (v, "filter1.on", 0);
    std::vector<float> db (64, 5.0f);
    CHECK (!fr.compute (v, {}, db.data(), 64));
    for (float x : db)
        CHECK (x == 0.0f);
    FilterResponse::Request r2;
    r2.filter = 2; // off by default
    std::fill (db.begin(), db.end(), 5.0f);
    CHECK (!fr.compute (ParamValues::defaults(), r2, db.data(), 64));
    for (float x : db)
        CHECK (x == 0.0f);
    r2.filter = 3;
    std::fill (db.begin(), db.end(), 5.0f);
    CHECK (!fr.compute (v, r2, db.data(), 64));
    for (float x : db)
        CHECK (x == 0.0f);
}

namespace
{
float srcChoice (const char* key)
{
    for (size_t i = 0; i < modSourceCount(); ++i)
        if (std::string (modSourceTable()[i].key) == key)
            return static_cast<float> (i + 1);
    return 0.0f;
}

float dstChoice (const char* key)
{
    const ParamInfo* p = findParamByKey (key);
    return p != nullptr ? static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (findParamIndex (p->id)))) : 0.0f;
}

void set (IEngine& e, const char* key, float v)
{
    const ParamInfo* p = findParamByKey (key);
    if (CHECK (p != nullptr))
        e.setParam (p->id, v);
}

std::unique_ptr<IEngine> lfoCutoffEngine()
{
    auto e = createEngine();
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    set (*e, "filter1.on", 1);
    set (*e, "filter1.model", 0);
    set (*e, "filter1.cutoff", 1000.0f);
    set (*e, "lfo1.shape", 0);
    set (*e, "lfo1.rate", 4.0f);
    set (*e, "lfo1.smooth", 0);
    set (*e, "mod01.source", srcChoice ("lfo1"));
    set (*e, "mod01.destination", dstChoice ("filter1.cutoff"));
    set (*e, "mod01.bipolar", 1);
    set (*e, "mod01.amount", 25.0f);
    return e;
}
} // namespace

TEST (filter_response_readout_reports_plain_value_without_voice_and_moves_with_lfo)
{
    auto e = lfoCutoffEngine();
    int idx[2];
    FilterResponse::readoutIndices (1, idx);
    CHECK (idx[0] == findParamIndex (findParamByKey ("filter1.cutoff")->id));
    CHECK (idx[1] == findParamIndex (findParamByKey ("filter1.resonance")->id));
    e->setReadoutTargets (idx, 2);

    std::vector<float> l (256), r (256);
    LiveValues live;
    // no sounding voice: the plain value of the knobs
    for (int b = 0; b < 4; ++b)
        e->process (nullptr, 0, l.data(), r.data(), 256);
    CHECK (e->copyReadout (live));
    CHECK (live.numTargets == 2);
    CHECK (live.activeVoices == 0);
    CHECK (std::fabs (live.target[0] - 1000.0f) < 0.01f);
    CHECK (std::fabs (live.target[1] - 10.0f) < 0.01f); // default resonance 10 %

    // a note is held: the LFO moves the cutoff, in Hz
    Event on = sbtest::noteOn (0, 60, 0.8f);
    e->process (&on, 1, l.data(), r.data(), 256);
    float lo = 1.0e9f, hi = -1.0e9f;
    for (int b = 0; b < 200; ++b) // 1.07 s: about four LFO cycles
    {
        e->process (nullptr, 0, l.data(), r.data(), 256);
        CHECK (e->copyReadout (live));
        CHECK (live.activeVoices >= 1);
        lo = std::min (lo, live.target[0]);
        hi = std::max (hi, live.target[0]);
        CHECK (std::fabs (live.target[1] - 10.0f) < 0.01f); // the resonance is not modulated
    }
    std::printf ("    cutoff readout under an LFO: %.1f .. %.1f Hz (knob 1000 Hz)\n", lo, hi);
    CHECK (lo < 600.0f);
    CHECK (hi > 1500.0f);
    CHECK (lo > 100.0f && hi < 10000.0f); // plain Hz: the modulated value of the knob, not clamped to the knob's range (the filter clamps what it runs on)

    // after the release and the tail the voice is gone: the plain value again
    Event off = sbtest::noteOff (0, 60);
    e->process (&off, 1, l.data(), r.data(), 256);
    for (int b = 0; b < 800; ++b)
        e->process (nullptr, 0, l.data(), r.data(), 256);
    CHECK (e->copyReadout (live));
    CHECK (live.activeVoices == 0);
    CHECK (std::fabs (live.target[0] - 1000.0f) < 0.01f);
}

TEST (filter_response_follows_the_modulated_cutoff_of_the_readout)
{
    auto e = lfoCutoffEngine();
    int idx[2];
    FilterResponse::readoutIndices (1, idx);
    e->setReadoutTargets (idx, 2);
    std::vector<float> l (256), r (256);
    Event on = sbtest::noteOn (0, 60, 0.8f);
    e->process (&on, 1, l.data(), r.data(), 256);
    FilterResponse fr (kSr);
    ParamValues v = patch (kAnalog, 0, 1000.0f);
    float lo = 1.0e9f, hi = -1.0e9f, loX = 0.0f, hiX = 0.0f;
    for (int b = 0; b < 100; ++b)
    {
        e->process (nullptr, 0, l.data(), r.data(), 256);
        LiveValues live;
        e->copyReadout (live);
        FilterResponse::Request req;
        req.cutoffHz = live.target[0];
        req.resonancePercent = live.target[1];
        const float x = crossing12 (curve (fr, v, req));
        if (live.target[0] < lo)
            lo = live.target[0], loX = x;
        if (live.target[0] > hi)
            hi = live.target[0], hiX = x;
    }
    std::printf("    cutoff %.0f Hz -> -12 dB at %.0f Hz; cutoff %.0f Hz -> %.0f Hz\n", lo, loX, hi, hiX);
    CHECK (hiX > loX * 1.5f);
}

TEST (filter_response_is_independent_of_a_running_engine)
{
    auto e = lfoCutoffEngine();
    std::atomic<bool> stop { false };
    std::atomic<int> blocks { 0 };
    std::thread audio ([&]
    {
        std::vector<float> l (256), r (256);
        Event on = sbtest::noteOn (0, 48, 0.9f);
        e->process (&on, 1, l.data(), r.data(), 256);
        blocks.fetch_add (1);
        while (!stop.load())
        {
            e->process (nullptr, 0, l.data(), r.data(), 256);
            blocks.fetch_add (1);
        }
    });
    FilterResponse fr (kSr);
    ParamValues v = patch (3, 1, 2000.0f, 50.0f);
    const auto ref = curve (fr, v);
    while (blocks.load() == 0) // the audio thread has started before the compute loop begins: the two really overlap
        std::this_thread::yield();
    const int rounds = sbtest::scaled (60, 12);
    for (int i = 0; i < rounds; ++i)
    {
        const auto c = curve (fr, v);
        CHECK (std::memcmp (ref.data(), c.data(), ref.size() * sizeof (float)) == 0);
    }
    stop = true;
    audio.join();
    CHECK (blocks.load() > 1);
}

TEST (live_filter_cutoff_follows_real_voice_pitch_on_both_filters)
{
    auto e = createEngine();
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    set (*e, "filter1.on", 1.0f);
    set (*e, "filter2.on", 1.0f);
    set (*e, "filter1.cutoff", 1000.0f);
    set (*e, "filter2.cutoff", 2000.0f);
    set (*e, "filter1.keytrack", 100.0f);
    set (*e, "filter2.keytrack", 100.0f);

    float l[256], r[256];
    LiveValues live;
    CHECK (e->copyReadout (live));
    // full key tracking: the knob at the origin key 32 (filter_setup.h), an octave of cutoff per octave of keys
    const auto at = [] (float knobHz, int key) { return knobHz * std::exp2 (static_cast<float> (key - 32) / 12.0f); };
    const auto near = [] (float got, float want) { return std::fabs (got - want) < 1.0e-4f * want; };
    const auto c4 = sbtest::noteOn (0, 60, 0.8f);
    e->process (&c4, 1, l, r, 256);
    CHECK (e->copyReadout (live));
    CHECK (near (live.filterVoiceCutoff[0][0], at (1000.0f, 60)));
    CHECK (near (live.filterVoiceCutoff[1][0], at (2000.0f, 60)));
    CHECK (live.filterVoiceCutoff[0][1] == 0.0f);
    const auto c5 = sbtest::noteOn (0, 72, 0.8f);
    e->process (&c5, 1, l, r, 256);
    CHECK (e->copyReadout (live));
    CHECK (near (live.filterVoiceCutoff[0][0], at (1000.0f, 72)));
    CHECK (near (live.filterVoiceCutoff[1][0], at (2000.0f, 72)));
    CHECK (near (live.filterVoiceCutoff[0][1], at (1000.0f, 60)));
    set (*e, "filter2.on", 0.0f);
    e->process (nullptr, 0, l, r, 256);
    CHECK (e->copyReadout (live));
    CHECK (live.filterVoiceCutoff[1][0] == 0.0f && live.filterVoiceCutoff[1][1] == 0.0f);
}

TEST (live_mod_slot_activity_tracks_aux_polarity_delay_and_depth)
{
    auto e = createEngine();
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    set (*e, "mod01.source", srcChoice ("fixed"));
    set (*e, "mod01.destination", dstChoice ("osc1.pan"));
    set (*e, "mod01.amount", 25.0f);
    set (*e, "mod01.aux_source", srcChoice ("macro1"));
    set (*e, "macro.1", 0.0f);

    float l[256], r[256];
    LiveValues live;
    CHECK (e->copyReadout (live));
    const auto snapshot = [&] (const Event* events = nullptr)
    {
        e->process (events, events != nullptr ? 1 : 0, l, r, 256);
        CHECK (e->copyReadout (live));
        return live.activeModSlots();
    };
    CHECK ((snapshot() & 1u) == 0);
    set (*e, "macro.1", 100.0f);
    CHECK ((snapshot() & 1u) != 0);

    const auto note = sbtest::noteOn (0, 60, 0.8f);
    set (*e, "mod01.delay", 50.0f);
    CHECK ((snapshot (&note) & 1u) == 0);
    for (int i = 0; i < 12; ++i)
        snapshot();
    CHECK ((snapshot() & 1u) != 0);

    set (*e, "mod01.delay", 0.0f);
    set (*e, "mod01.aux_source", 0.0f);
    set (*e, "mod01.source", srcChoice ("macro1"));
    set (*e, "mod01.bipolar", 1.0f);
    set (*e, "macro.1", 50.0f);
    CHECK ((snapshot() & 1u) == 0);
    set (*e, "macro.1", 100.0f);
    set (*e, "mod01.amount", 0.0f);
    set (*e, "mod02.source", srcChoice ("fixed"));
    set (*e, "mod02.destination", dstChoice ("mod01.amount"));
    set (*e, "mod02.amount", 50.0f);
    CHECK ((snapshot() & 3u) == 3u);
    set (*e, "mod01.bypass", 1.0f);
    CHECK ((snapshot() & 1u) == 0);
    set (*e, "mod01.source", 0.0f);
    set (*e, "mod02.source", 0.0f);
    CHECK (snapshot() == 0u);

}

TEST (live_mod_slot_activity_follows_the_newest_active_voice)
{
    auto e = createEngine();
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    set (*e, "env1.release", 0.0f);
    set (*e, "mod01.source", srcChoice ("poly_aftertouch"));
    set (*e, "mod01.destination", dstChoice ("osc1.pan"));
    set (*e, "mod01.amount", 25.0f);
    float l[256], r[256];
    LiveValues live;
    CHECK (e->copyReadout (live));
    Event older[] = { sbtest::noteOn (0, 60), sbtest::noteOn (0, 60) };
    older[1].type = Event::NoteExpression;
    older[1].expression = Event::Pressure;
    older[1].value = 1.0f;
    e->process (older, 2, l, r, 256);
    CHECK (e->copyReadout (live));
    CHECK ((live.activeModSlots() & 1u) != 0);

    const auto newer = sbtest::noteOn (0, 72);
    e->process (&newer, 1, l, r, 256);
    CHECK (e->copyReadout (live));
    CHECK (live.activeVoices == 2 && (live.activeModSlots() & 1u) == 0);

    const auto release = sbtest::noteOff (0, 72);
    e->process (&release, 1, l, r, 256);
    for (int i = 0; i < 16; ++i)
        e->process (nullptr, 0, l, r, 256);
    CHECK (e->copyReadout (live));
    CHECK (live.activeVoices == 1 && (live.activeModSlots() & 1u) != 0);
}
