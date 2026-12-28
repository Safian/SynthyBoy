// SynthyBoy - engine: the 13 effect modules as objects (key reading + DSP), run by the slots of the effect pool.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <chrono>
#include <cstdarg>
#include <cstdio>

#include "../voice/filter_setup.h"
#include "fx_effects.h"
#include "fx_hyper.h"
#include "fx_module.h"
#include "synthyboy/fx/hyper_dimension.h"
#include "synthyboy/fx/utility.h"
#include "bode.h"
#include "convolve.h"
#include "synthyboy/fx_types.h"
#include "fx_makeup.h"

namespace synthyboy
{
namespace synth
{
// ---------------------------------------------------------------------------------------------------------------------------------- worker
FxWorker& FxWorker::instance()
{
    static FxWorker w;
    return w;
}

FxWorker::FxWorker() : thread ([this] { loop(); }) {}

FxWorker::~FxWorker()
{
    stop.store (true);
    wake.notify();
    if (thread.joinable())
        thread.join();
}

bool FxWorker::submit (Fn fn, void* ctx) noexcept
{
    for (auto& j : jobs)
    {
        int expected = 0;
        if (j.state.compare_exchange_strong (expected, 1))
        {
            j.fn = fn;
            j.ctx = ctx;
            j.state.store (2, std::memory_order_release);
            wake.notify();
            return true;
        }
    }
    return false;
}

void FxWorker::loop()
{
    runHelperThreadStartHook ("sb-fx-job");   // the shell's scheduling class and cores, not those of the thread that first used a Convolve (dsp/helper_thread.h)
    while (!stop.load (std::memory_order_acquire))
    {
        // a submit () that comes while the jobs are being run sets the flag again, so the wait below returns at once: no wake-up is lost, and nothing wakes the thread when there is no work
        for (auto& j : jobs)
            if (j.state.load (std::memory_order_acquire) == 2)
            {
                try
                {
                    j.fn (j.ctx);
                }
                catch (...)
                {
                    // a job cleans up after itself (it resets its own busy flag); nothing may end the helper thread or the host process
                }
                j.state.store (0, std::memory_order_release);
            }
        if (stop.load (std::memory_order_acquire))
            break;
        wake.wait();
    }
}

int fxModuleKeyIndex (const char* key) noexcept
{
    for (int t = 1; t < kNumFxInstanceTypes; ++t)
    {
        const char* prefix = fxTypeDescriptor (t).prefix;
        const size_t length = std::strlen (prefix);
        if (std::strncmp (key, prefix, length) == 0 && key[length] == '.')
            return fxSchemaNumber (t, key);
    }
    return -1;
}

namespace
{
/** The row of the key in the schema of its type: the index of its value in the array a module reads. */
int K (const char* key) noexcept { return fxModuleKeyIndex (key); }

// Exact power-of-two reciprocals of { 0, 128 .. 0.0625 } (bit-identical to dividing by beats).
constexpr float kInvDivisionBeats[13] = { 0.0f, 1.0f / 128.0f, 1.0f / 64.0f, 1.0f / 32.0f, 1.0f / 16.0f, 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f };
// Exact power-of-two beats for delay/bode/convolve divisions 0 .. 8 (16 / 2^i).
constexpr float kDelayDivBeats[9] = { 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f, 0.0625f };

inline float delayDivisionBeats (const float* base, int idx) noexcept
{
    if (idx < 0)
        return 1.0f;
    const float v = std::clamp (base[idx], 0.0f, 8.0f);
    const int iv = static_cast<int> (v);
    return (static_cast<float> (iv) == v) ? kDelayDivBeats[iv] : 16.0f / std::exp2 (v);
}

float V (const float* base, int idx) noexcept { return fxValue (base, idx); }
float pct (const float* base, int idx) noexcept { return fxValue (base, idx) * 0.01f; }
int choice (const float* base, int idx) noexcept { return idx >= 0 ? static_cast<int> (base[idx] + 0.5f) : 0; }

/** The loudness models of the modules (FxModule::makeupPower) are cheap but run every control period for a bypassed module: the result is kept while the keys they read are the same. */
template <int N>
struct MakeupCache
{
    float key[N] = {};
    float result = 1.0f;
    bool valid = false;
    bool same (const float (&k)[N]) const noexcept
    {
        if (!valid)
            return false;
        for (int i = 0; i < N; ++i)
            if (key[i] != k[i])
                return false;
        return true;
    }
    float store (const float (&k)[N], float r) noexcept
    {
        for (int i = 0; i < N; ++i)
            key[i] = k[i];
        result = r;
        valid = true;
        return r;
    }
};

float lfoRate (const float* base, int rateIdx, int syncIdx, int divIdx, double bpm) noexcept
{
    const int sync = choice (base, syncIdx);
    if (sync == 0)
        return V (base, rateIdx);
    const float invBeats = kInvDivisionBeats[std::clamp (choice (base, divIdx), 0, 12)];
    const float r = invBeats > 0.0f ? static_cast<float> (bpm / 60.0) * invBeats : 0.0f;
    return sync == 2 ? r * (1.0f / 1.5f) : (sync == 3 ? r * 1.5f : r);
}

/** Aligns an LFO phase (in cycles [0, 1)) to the host song position when sync != 0 and transport/sync changed. */
struct LfoSyncAlign
{
    bool prevSync = false;
    int prevDiv = -1;
    double prevBeats = -1.0;

    void reset() noexcept { prevSync = false; prevDiv = -1; prevBeats = -1.0; }

    template <typename Fx>
    void apply (Fx& fx, const float* base, int syncIdx, int divIdx, double songBeats) noexcept
    {
        const int sync = choice (base, syncIdx);
        if (sync == 0)
        {
            prevSync = false;
            return;
        }
        const int div = std::clamp (choice (base, divIdx), 0, 12);
        if (!prevSync || div != prevDiv || songBeats != prevBeats)
        {
            const double invBeats = static_cast<double> (kInvDivisionBeats[div]);
            const double cyclesPerBeat = sync == 2 ? invBeats * (1.0 / 1.5) : (sync == 3 ? invBeats * 1.5 : invBeats);
            const double cyc = songBeats * cyclesPerBeat;
            fx.setPhase (static_cast<float> (cyc - std::floor (cyc)));
            prevSync = true;
            prevDiv = div;
            prevBeats = songBeats;
        }
    }
};

// ---------------------------------------------------------------------------------------------------------------------------------- chorus
class ChorusModule final : public FxModule
{
public:
    ChorusModule() : FxModule (K ("chorus.level"))
    {
        mix = K ("chorus.mix"); rate = K ("chorus.rate"); sync = K ("chorus.sync"); division = K ("chorus.division"); depth = K ("chorus.depth");
        feedback = K ("chorus.feedback"); d1 = K ("chorus.delay1"); d2 = K ("chorus.delay2");
        cutoff = K ("chorus.filter_cutoff"); startPhase = K ("chorus.start_phase"); filterMode = K ("chorus.filter_mode");
    }
    int moduleIndex() const noexcept override { return 0; }
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); syncAlign.reset(); lastPhase = -1.0f; }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        Chorus::Params p;
        const float initial = b[startPhase];
        if (initial != lastPhase)
            fx.setPhase (initial / 360.0f);
        lastPhase = initial;
        p.mix = wetMix (clamp01 (pct (b, mix)));
        p.rate = lfoRate (b, rate, sync, division, f.bpm);
        p.withSong = choice (b, sync) != 0;
        syncAlign.apply (fx, b, sync, division, f.songBeats);
        p.depth = clamp01 (V (b, depth) * (1.0f / 32.0f)); // the sweep extent, measured: kClassicSweepPerDepth at 32 ms of the knob
        p.feedback = pct (b, feedback);
        // the taps sit 1 ms behind 0.95 of the knob (measured on the tap positions of a click train)
        p.delay1 = (1.0f + 0.95f * V (b, d1)) * 0.001f;
        p.delay2 = (1.0f + 0.95f * V (b, d2)) * 0.001f;
        p.cutoff = V (b, cutoff);
        p.highpass = choice (b, filterMode) != 0;
        fx.fast = f.lowCost;
        fx.scalarLoops = f.scalarLoops;
        fx.set (p);
    }
    void idleAdvance (int n) noexcept override { fx.idle (n); }
    void run (float* l, float* r, int n) noexcept override { fx.rackAwakeSamples = rackAwakeSamples; fx.process (l, r, n, callOffset(), callPeriod()); }

private:
    Chorus fx;
    LfoSyncAlign syncAlign;
    int mix, rate, sync, division, depth, feedback, d1, d2, cutoff, startPhase, filterMode;
    float lastPhase = -1.0f;
};

// ---------------------------------------------------------------------------------------------------------------------------------- compressor
class CompressorModule final : public FxModule
{
public:
    CompressorModule() : FxModule (K ("compressor.level"))
    {
        mix = K ("compressor.mix"); attack = K ("compressor.attack"); release = K ("compressor.release"); multiband = K ("compressor.multiband");
        threshold = K ("compressor.threshold"); ratio = K ("compressor.ratio"); makeup = K ("compressor.makeup"); upward = K ("compressor.upward");
        xLow = K ("compressor.crossover_low"); xHigh = K ("compressor.crossover_high"); alignDry = K ("compressor.align_dry");
        static const char* const names[3] = { "low", "mid", "high" };
        static const char* const suffix[5] = { "gain", "threshold", "deadband", "ratio", "upward" };
        for (int b = 0; b < 3; ++b)
            for (int k = 0; k < 5; ++k)
            {
                char key[64];
                std::snprintf (key, sizeof key, "compressor.%s.%s", names[b], suffix[k]);
                band[b][k] = K (key);
            }
    }
    int moduleIndex() const noexcept override { return 1; }
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        Compressor::Params p {};
        p.mix = wetMix (clamp01 (pct (b, mix)));
        p.attackMs = V (b, attack);
        p.releaseMs = V (b, release);
        p.crossLow = V (b, xLow);
        p.crossHigh = V (b, xHigh);
        p.alignDry = choice (b, alignDry) != 0;
        p.knobs.threshold = pct (b, threshold);
        p.knobs.ratio = V (b, ratio);
        p.knobs.makeup = V (b, makeup);
        p.knobs.upward = pct (b, upward);
        p.knobs.multiband = choice (b, multiband) != 0;
        for (int i = 0; i < 3; ++i)
            p.knobs.band[i] = { V (b, band[i][0]), pct (b, band[i][1]), V (b, band[i][2]), pct (b, band[i][3]), pct (b, band[i][4]) };
        fx.fast = f.lowCost;
        fx.set (p);
    }
    void run (float* l, float* r, int n) noexcept override { fx.process (l, r, n, callOffset(), callPeriod()); }
    int latency() const noexcept override { return fx.latencySamples(); }

private:
    Compressor fx;
    int mix, attack, release, multiband, threshold, ratio, makeup, upward, xLow, xHigh, alignDry, band[3][5];
};

// ---------------------------------------------------------------------------------------------------------------------------------- delay
class DelayModule final : public FxModule
{
public:
    DelayModule() : FxModule (K ("delay.level"))
    {
        mix = K ("delay.mix"); feedback = K ("delay.feedback"); time = K ("delay.time"); time2 = K ("delay.time2"); sync = K ("delay.sync");
        division = K ("delay.division"); division2 = K ("delay.division2"); style = K ("delay.style"); cutoff = K ("delay.filter_cutoff");
        spread = K ("delay.filter_spread"); offset = K ("delay.offset"); offsetLeft = K ("delay.offset_left"); hq = K ("delay.hq");
    }
    int moduleIndex() const noexcept override { return 2; }
    float flushSeconds() const noexcept override { return 20.0f; } // an echo may come 16 s after the one before (4 s times the offset)
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        Delay::Params p;
        p.mix = wetMix (clamp01 (pct (b, mix)));
        p.feedback = pct (b, feedback);
        const int s = choice (b, sync);
        p.freeTime = s == 0;
        if (s == 0)
        {
            p.timeL = V (b, time) * 0.001f;
            p.timeR = V (b, time2) * 0.001f;
        }
        else
        {
            // 9 divisions from 4 bars to 1/64 note: beats = 16 / 2^i
            const float sc = s == 2 ? 1.5f : (s == 3 ? 2.0f / 3.0f : 1.0f);
            const float spb = 60.0f / static_cast<float> (std::max (f.bpm, 1.0));
            p.timeL = delayDivisionBeats (b, division) * spb * sc;
            p.timeR = delayDivisionBeats (b, division2) * spb * sc;
        }
        p.cutoff = V (b, cutoff);
        p.bandwidth = V (b, spread);
        p.style = choice (b, style);
        p.offsetR = offset >= 0 ? V (b, offset) : 1.0f;
        p.offsetL = offsetLeft >= 0 ? V (b, offsetLeft) : 1.0f;
        p.hq = hq >= 0 && b[hq] >= 0.5f;
        fx.set (p);
    }
    void run (float* l, float* r, int n) noexcept override { fx.process (l, r, n, callOffset(), callPeriod()); }

private:
    Delay fx;
    int mix, feedback, time, time2, sync, division, division2, style, cutoff, spread, offset, offsetLeft, hq;
};

// ---------------------------------------------------------------------------------------------------------------------------------- distortion
class DistortionModule final : public FxModule
{
public:
    DistortionModule() : FxModule (K ("distortion.level"))
    {
        type = K ("distortion.type"); stages = K ("distortion.stages"); drive = K ("distortion.drive"); mix = K ("distortion.mix"); order = K ("distortion.filter_order");
        cutoff = K ("distortion.filter_cutoff"); res = K ("distortion.filter_resonance"); blend = K ("distortion.filter_blend"); keytrack = K ("distortion.filter_keytrack");
    }
    int moduleIndex() const noexcept override { return 3; }
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        Distortion::Params p;
        p.type = std::clamp (choice (b, type), 0, kNumDistortionTypes - 1);
        p.drive = clamp01 (pct (b, drive));
        p.stages = static_cast<int> (std::lround (V (b, stages)));
        p.mix = wetMix (clamp01 (pct (b, mix)));
        p.order = choice (b, order);
        const float kt = (p.order != 0 && keytrack >= 0) ? pct (b, keytrack) : 0.0f;
        p.cutoff = V (b, cutoff) * ((kt != 0.0f && f.lastNote != 60.0f) ? std::exp2 (kt * (f.lastNote - 60.0f) * (1.0f / 12.0f)) : 1.0f);
        p.resonance = V (b, res);
        p.blend = clamp01 (pct (b, blend)) * 2.0f;
        const auto* curves = f.content != nullptr ? f.content->shaper : nullptr;
        fx.setShaper (curves == nullptr || curves[0].empty() ? nullptr : curves[0].data(), curves == nullptr || curves[1].empty() ? nullptr : curves[1].data());
        fx.set (p);
    }
    void run (float* l, float* r, int n) noexcept override { fx.process (l, r, n, callOffset(), callPeriod()); }
    int latency() const noexcept override { return Distortion::kLatency; }

private:
    Distortion fx;
    int type, stages, drive, mix, order, cutoff, res, blend, keytrack;
};

// ---------------------------------------------------------------------------------------------------------------------------------- EQ
class EqModule final : public FxModule
{
public:
    EqModule() : FxModule (K ("eq.level"))
    {
        static const char* names[3] = { "low", "mid", "high" };
        for (int b = 0; b < 3; ++b)
        {
            char key[64];
            const char* suffix[4] = { "mode", "cutoff", "gain", "resonance" };
            for (int k = 0; k < 4; ++k)
            {
                std::snprintf (key, sizeof key, "eq.%s.%s", names[b], suffix[k]);
                band[b][k] = K (key);
            }
        }
        mid2[0] = K ("eq.mid2.mode"); mid2[1] = K ("eq.mid2.cutoff"); mid2[2] = K ("eq.mid2.gain"); mid2[3] = K ("eq.mid2.resonance");
    }
    int moduleIndex() const noexcept override { return 4; }
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); }
    void configure (const FxFrame&, const float* b) noexcept override
    {
        Equalizer::Params p;
        Equalizer::Band* bands[3] = { &p.low, &p.mid, &p.high };
        for (int i = 0; i < 3; ++i)
        {
            bands[i]->mode = choice (b, band[i][0]);
            bands[i]->hz = V (b, band[i][1]);
            bands[i]->gainDb = V (b, band[i][2]);
            bands[i]->res = clamp01 (pct (b, band[i][3]));
        }
        p.mid2.mode = choice (b, mid2[0]);
        p.mid2.hz = V (b, mid2[1]);
        p.mid2.gainDb = V (b, mid2[2]);
        p.mid2.res = clamp01 (pct (b, mid2[3]));
        fx.set (p);
    }
    void run (float* l, float* r, int n) noexcept override { fx.process (l, r, n, callOffset(), callPeriod()); }

private:
    Equalizer fx;
    int band[3][4], mid2[4];
};

// ---------------------------------------------------------------------------------------------------------------------------------- FX filter
class FilterModule final : public FxModule
{
public:
    FilterModule() : FxModule (K ("fxfilter.level"))
    {
        model = K ("fxfilter.model"); style = K ("fxfilter.style"); cutoff = K ("fxfilter.cutoff"); res = K ("fxfilter.resonance"); drive = K ("fxfilter.drive");
        blend = K ("fxfilter.blend"); mix = K ("fxfilter.mix"); var = K ("fxfilter.var");
        keytrack = K ("fxfilter.keytrack"); pan = K ("fxfilter.pan"); combOffset = K ("fxfilter.comb_offset"); formantX = K ("fxfilter.formant.x");
        formantY = K ("fxfilter.formant.y"); formantRes = K ("fxfilter.formant.resonance"); formantSpread = K ("fxfilter.formant.spread");
        formantTranspose = K ("fxfilter.formant.transpose"); cleanMode = K ("fxfilter.clean_mode");
    }
    int moduleIndex() const noexcept override { return 5; }
    void prepare (double sr) override { fx.prepare (sr, true, true, true, false); }   // at the rate of the host
    void reset() noexcept override
    {
        fx.reset();
        wetGainRamp.reset();
        dryGainRamp.reset();
    }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        FilterSettings s;
        s.noSmoothing = f.noSmoothing;
        s.fast = f.lowCost;
        s.scalarOnly = f.scalarLoops;
        s.model = choice (b, model);
        s.style = choice (b, style);
        // the same knobs as those of the voice filters; key tracking follows the last played note
        s.cutoffHz = V (b, cutoff);
        const float kt = V (b, keytrack);
        if (kt != 0.0f)
            s.cutoffHz *= semitonesToRatio ((f.lastNote - kKeyTrackOriginKey) * kt * 0.01f);
        const float side = V (b, pan) * 0.01f, panShift = side * side * side * (32.0f / 12.0f);
        if (panShift != 0.0f)
        {
            s.cutoffHzR = s.cutoffHz * std::exp2 (panShift);
            s.cutoffHz *= std::exp2 (-panShift);
        }
        s.clean = cleanMode >= 0 && b[cleanMode] >= 0.5f;
        s.combOffset = V (b, combOffset);
        s.formantX = pct (b, formantX);
        s.formantY = pct (b, formantY);
        s.formantRes = pct (b, formantRes);
        s.formantSpread = pct (b, formantSpread);
        s.formantTranspose = V (b, formantTranspose);
        s.resonance = pct (b, res);
        s.driveKnob = pct (b, drive);
        s.driveDb = 0.2f * V (b, drive);   // the eight classic models: 100 % = 20 dB
        s.blend = pct (b, blend);
        s.mix = 1.0f;
        s.var = pct (b, var);
        fx.draw (f.content != nullptr ? &f.content->filterGraphs[2] : nullptr);
        fx.set (s);
        wetGain = wetMix (clamp01 (pct (b, mix)));
        {
            const float amplitude = std::sin (wetGain * 1.57079632679f);
            wetGain = amplitude * amplitude;
        }
        dryGain = 1.0f - (wetGain * wetGain);
        wetGainRamp.set (wetGain);
        dryGainRamp.set (dryGain);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        float wl[kControlPeriod], wr[kControlPeriod];
        const int t0Base = callOffset();
        const int period = callPeriod();
        const bool rampMix = wetGainRamp.active (period) || (dryGainRamp.active (period));
        const float invP = 1.0f / static_cast<float> (std::max (period, 1));
        for (int pos = 0; pos < n;)
        {
            const int chunk = std::min (n - pos, kControlPeriod);
            fx.setAwake (rackAwakeSamples - pos);
            fx.process (l + pos, r + pos, wl, wr, chunk, (t0Base + pos) % kControlPeriod);
            for (int i = 0; i < chunk; ++i)
                {
                    const float w = rampMix ? wetGainRamp.at (t0Base + pos, i, invP) : wetGain;
                    const float dry = rampMix ? dryGainRamp.at (t0Base + pos, i, invP) : dryGain;
                    l[pos + i] = l[pos + i] * dry + wl[i] * w;
                    r[pos + i] = r[pos + i] * dry + wr[i] * w;
                }
            pos += chunk;
        }
    }

private:
    FilterUnit fx;
    float wetGain = 1.0f, dryGain = 0.0f;
    ControlRamp wetGainRamp, dryGainRamp;
    int model, style, cutoff, res, drive, blend, mix, var, keytrack, pan, combOffset, formantX, formantY, formantRes, formantSpread, formantTranspose, cleanMode;
};

// ---------------------------------------------------------------------------------------------------------------------------------- flanger
class FlangerModule final : public FxModule
{
public:
    FlangerModule() : FxModule (K ("flanger.level"))
    {
        mix = K ("flanger.mix"); feedback = K ("flanger.feedback"); rate = K ("flanger.rate"); sync = K ("flanger.sync"); division = K ("flanger.division");
        depth = K ("flanger.depth"); phase = K ("flanger.phase_offset"); startPhase = K ("flanger.start_phase");
    }
    int moduleIndex() const noexcept override { return 6; }
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); syncAlign.reset(); lastPhase = -1.0f; }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        Flanger::Params p;
        const float initial = b[startPhase];
        if (initial != lastPhase)
            fx.setPhase (initial / 360.0f);
        lastPhase = initial;
        p.mix = wetMix (clamp01 (pct (b, mix)));
        p.feedback = pct (b, feedback);
        p.rate = lfoRate (b, rate, sync, division, f.bpm);
        p.withSong = choice (b, sync) != 0;
        syncAlign.apply (fx, b, sync, division, f.songBeats);
        p.depth = clamp01 (pct (b, depth));
        p.phaseOffset = V (b, phase) / 360.0f;
        fx.set (p);
    }
    void idleAdvance (int n) noexcept override { fx.idle (n); }
    void run (float* l, float* r, int n) noexcept override { fx.process (l, r, n, callOffset(), callPeriod()); }
    bool hasMakeup() const noexcept override { return true; }
    float makeupPower (const FxFrame&, const float* b, const makeup::ProgramDesc& program) noexcept override
    {
        // the comb of the mean delay of the sweep (0.12 ms + 3.5 ms x depth x triangle)
        const float k[2] = { V (b, feedback), 1.0f / (0.00012f + 0.00175f * clamp01 (pct (b, depth))) };
        if (!cache.same (k))
        {
            gains = makeup::flangerBandGains (k[0], k[1]);
            cache.store (k, 1.0f);
        }
        return makeup::flangerPower (V (b, mix), gains, program);
    }
    float makeupCoherent (const FxFrame&, const float* b, const makeup::ProgramDesc&) noexcept override { return std::cos (clamp01 (pct (b, mix)) * 1.5707963f); }

private:
    Flanger fx;
    LfoSyncAlign syncAlign;
    MakeupCache<2> cache;
    makeup::BandGains gains {};
    int mix, feedback, rate, sync, division, depth, phase, startPhase;
    float lastPhase = -1.0f;
};

// ---------------------------------------------------------------------------------------------------------------------------------- phaser
class PhaserModule final : public FxModule
{
public:
    PhaserModule() : FxModule (K ("phaser.level"))
    {
        mix = K ("phaser.mix"); feedback = K ("phaser.feedback"); rate = K ("phaser.rate"); sync = K ("phaser.sync"); division = K ("phaser.division");
        depth = K ("phaser.depth"); center = K ("phaser.center"); poles = K ("phaser.poles"); phase = K ("phaser.phase_offset"); depth2 = K ("phaser.depth2");
        startPhase = K ("phaser.start_phase");
    }
    int moduleIndex() const noexcept override { return 7; }
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); syncAlign.reset(); lastStart = -1.0f; }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        Phaser::Params p;
        p.mix = wetMix (clamp01 (pct (b, mix)));
        p.feedback = pct (b, feedback);
        p.rate = lfoRate (b, rate, sync, division, f.bpm);
        p.withSong = choice (b, sync) != 0;
        const float initial = b[startPhase];
        if (initial != lastStart)
        {
            fx.setPhase (initial / 360.0f);
            lastStart = initial;
        }
        syncAlign.apply (fx, b, sync, division, f.songBeats);
        p.depth = clamp01 (pct (b, depth));
        p.centerHz = V (b, center);
        p.phaseOffset = V (b, phase) / 360.0f;
        p.poles = static_cast<int> (std::lround (V (b, poles)));
        p.spread = clamp01 (pct (b, depth2));
        fx.fast = f.lowCost;
        fx.set (p);
    }
    void idleAdvance (int n) noexcept override { fx.idle (n); }
    void run (float* l, float* r, int n) noexcept override { fx.rackAwakeSamples = rackAwakeSamples; fx.process (l, r, n, callOffset(), callPeriod()); }

private:
    Phaser fx;
    LfoSyncAlign syncAlign;
    int mix, feedback, rate, sync, division, depth, center, poles, phase, depth2, startPhase;
    float lastStart = -1.0f;
};

// ---------------------------------------------------------------------------------------------------------------------------------- reverb
class ReverbModule final : public FxModule
{
public:
    ReverbModule() : FxModule (K ("reverb.level")), type (K ("reverb.type")), predelay (K ("reverb.predelay"))
    {
        static constexpr const char* keys[kKnobs] = { "reverb.mix", "reverb.size", "reverb.decay", "reverb.low_cut", "reverb.high_cut", "reverb.tone", "reverb.shape", "reverb.rate",
                                                      "reverb.width", "reverb.scale_a", "reverb.scale_b" };
        for (int k = 0; k < kKnobs; ++k)
            knob[k] = K (keys[k]);
    }
    int moduleIndex() const noexcept override { return 8; }
    float flushSeconds() const noexcept override { return 20.0f; } // a long tail falls slowly: be sure it is gone, not between two reflections
    void prepare (double sr) override { fx.prepare (sr); }
    void reset() noexcept override { fx.reset(); }
    void configure (const FxFrame&, const float* b) noexcept override
    {
        const auto at = [&] (int k) { return clamp01 (pct (b, knob[k])); };
        now.type = choice (b, type);
        now.predelay = V (b, predelay) * 0.001f;
        now.mix = wetMix (at (0));
        now.size = at (1);
        now.decay = at (2);
        now.lowCut = at (3);
        now.highCut = at (4);
        now.tone = at (5);
        now.shape = at (6);
        now.rate = at (7);
        now.width = at (8);
        now.scaleA = at (9);
        now.scaleB = at (10);
        fx.set (now);
    }
    void run (float* l, float* r, int n) noexcept override { fx.process (l, r, n, callOffset(), callPeriod()); }
    bool hasMakeup() const noexcept override { return true; }
    float makeupPower (const FxFrame&, const float* b, const makeup::ProgramDesc& program) noexcept override
    {
        const float k[7] = { static_cast<float> (choice (b, type)), clamp01 (pct (b, knob[1])), clamp01 (pct (b, knob[2])), clamp01 (pct (b, knob[3])),
                             clamp01 (pct (b, knob[4])), clamp01 (pct (b, knob[8])), clamp01 (pct (b, knob[9])) };
        if (!cache.same (k))
        {
            wetDb = makeup::reverbWetDb ({ static_cast<int> (k[0]), k[1], k[2], k[3], k[4], k[5], k[6] });
            cache.store (k, 1.0f);
        }
        return makeup::reverbPower (V (b, knob[0]), wetDb, program);
    }

private:
    static constexpr int kKnobs = 11;
    Reverb fx;
    Reverb::Params now;
    MakeupCache<7> cache;
    float wetDb = 0.0f;
    int type, predelay, knob[kKnobs] = {};
};

// ---------------------------------------------------------------------------------------------------------------------------------- Hyper / Dimension
class HyperModule final : public FxModule
{
public:
    HyperModule() : FxModule (K ("hyperdim.level"))
    {
        rate = K ("hyperdim.rate"); unison = K ("hyperdim.unison"); detune = K ("hyperdim.detune"); mix = K ("hyperdim.mix");
        dimSize = K ("hyperdim.dim_size"); dimMix = K ("hyperdim.dim_mix"); retrig = K ("hyperdim.retrig");
        for (int v = 0; v < 7; ++v)
        {
            phaseL[v] = K (("hyperdim.lfo_l" + std::to_string (v)).c_str());
            phaseR[v] = K (("hyperdim.lfo_r" + std::to_string (v)).c_str());
        }
    }
    int moduleIndex() const noexcept override { return 9; }
    void prepare (double sr) override
    {
        classic.prepare (sr);
    }
    void reset() noexcept override
    {
        classic.reset();
        notesSeen = false;
        lastNoteOns = 0;
    }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        if (!notesSeen)
        {
            lastNoteOns = f.noteOns;
            notesSeen = true;
        }
        if (f.noteOns != lastNoteOns)
        {
            lastNoteOns = f.noteOns;
            if (retrig >= 0 && b[retrig] >= 0.5f)
                classic.retrigger();
        }
        {
            // with Retrig the first sound is a note start too
            const bool together = b[retrig] >= 0.5f;
            float sl[7], sr[7];
            for (int v = 0; v < 7; ++v)
            {
                sl[v] = together ? 0.0f : (phaseL[v] >= 0 ? b[phaseL[v]] : -1.0f); // a stored phase p starts at p + 0.5
                sr[v] = together ? 0.0f : (phaseR[v] >= 0 ? b[phaseR[v]] : -1.0f);
            }
            classic.setStartPhases (sl, sr);
        }
        // the Rate knob moves the voice delay triangles at x^2 Hz; without voices the unit passes the dry signal
        const float rateKnob = clamp01 (pct (b, rate)), rateHz = rateKnob * rateKnob;
        const float hm = choice (b, unison) > 0 ? clamp01 (pct (b, mix)) : 0.0f;
        const float dm = clamp01 (pct (b, dimMix));
        const float wm = wetMix (std::max (hm, dm));
        const bool forceProbe = (wm == 1.0f && hm == 0.0f && dm == 0.0f);
        classic.set (forceProbe ? 1.0f : hm, choice (b, unison), clamp01 (pct (b, detune)), rateHz, forceProbe ? 1.0f : dm, clamp01 (pct (b, dimSize)));
    }
    void run (float* l, float* r, int n) noexcept override { classic.process (l, r, n, callPeriod()); }
    bool hasMakeup() const noexcept override { return true; }
    float makeupPower (const FxFrame&, const float* b, const makeup::ProgramDesc& program) noexcept override
    {
        const float k[3] = { static_cast<float> (choice (b, unison)), V (b, mix), V (b, dimMix) };
        if (!cache.same (k))
        {
            gains = makeup::hyperBandGains (static_cast<int> (k[0]), k[1], k[2]);
            cache.store (k, 1.0f);
        }
        return makeup::hyperPower (gains, program);
    }
    float makeupCoherent (const FxFrame&, const float* b, const makeup::ProgramDesc&) noexcept override
    {
        const float s = choice (b, unison) > 0 ? std::sin (0.5f * kPif * clamp01 (pct (b, mix))) : 0.0f;
        return 1.0f - 0.55f * s * s;
    }

private:
    MakeupCache<3> cache;
    makeup::BandGains gains {};
    ClassicHyper classic;
    int rate, unison, detune, mix, dimSize, dimMix, retrig;
    int phaseL[7] = {}, phaseR[7] = {};
    uint32_t lastNoteOns = 0;
    bool notesSeen = false;
};

// ---------------------------------------------------------------------------------------------------------------------------------- Utility
class UtilityModule final : public FxModule
{
public:
    UtilityModule() : FxModule (K ("utility.level"))
    {
        polL = K ("utility.polarity_l"); polR = K ("utility.polarity_r"); lpf = K ("utility.lpf"); hpf = K ("utility.hpf"); monoBass = K ("utility.mono_bass");
        monoFreq = K ("utility.mono_freq"); width = K ("utility.width"); pan = K ("utility.pan"); mix = K ("utility.mix");
    }
    int moduleIndex() const noexcept override { return 10; }
    void prepare (double sr) override { classic.prepare (sr); }
    void reset() noexcept override { classic.reset(); }
    void configure (const FxFrame&, const float* b) noexcept override
    {
        ClassicUtility::Params p;
        p.invertL = b[polL] >= 0.5f;
        p.invertR = b[polR] >= 0.5f;
        p.lpfFreq = V (b, lpf);
        p.lpfEnabled = true; // the filters never leave the path, also at the ends of their knobs
        p.hpfFreq = V (b, hpf);
        p.hpfEnabled = true;
        p.monoBassEnabled = b[monoBass] >= 0.5f;
        p.monoBassFreq = V (b, monoFreq);
        p.width = pct (b, width);
        p.pan = pct (b, pan);
        p.mix = wetMix (clamp01 (pct (b, mix)));
        classic.set (p);
    }
    void run (float* l, float* r, int n) noexcept override { classic.process (l, r, n); }

private:
    ClassicUtility classic;
    int polL, polR, lpf, hpf, monoBass, monoFreq, width, pan, mix;
};

// ---------------------------------------------------------------------------------------------------------------------------------- Bode
class BodeModule final : public FxModule
{
public:
    BodeModule() : FxModule (K ("bode.level"))
    {
        mono = K ("bode.mono_input"); shift = K ("bode.shift"); range = K ("bode.range"); width = K ("bode.width"); delay = K ("bode.delay");
        sync = K ("bode.sync"); division = K ("bode.division"); feed = K ("bode.feed"); balance = K ("bode.balance"); blur = K ("bode.blur"); mix = K ("bode.mix");
        retrig = K ("bode.retrig"); outMix = K ("bode.out_mix"); swap = K ("bode.swap");
    }
    int moduleIndex() const noexcept override { return 11; }
    void prepare (double sr) override { fx.prepare (sr, kControlPeriod); }
    void reset() noexcept override { fx.reset(); notesSeen = false; lastNoteOns = 0; }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        // bode.retrig: every note-on restarts the carrier phase; the notes before the module's first block do not count
        if (!notesSeen)
        {
            lastNoteOns = f.noteOns;
            notesSeen = true;
        }
        if (f.noteOns != lastNoteOns)
        {
            lastNoteOns = f.noteOns;
            if (retrig >= 0 && b[retrig] >= 0.5f)
                fx.retrig();
        }
        fx::Bode::Params p;
        p.monoInput = b[mono] >= 0.5f;
        p.shift = pct (b, shift);
        p.range = V (b, range);
        p.width = clamp01 (pct (b, width));
        p.outMix = outMix >= 0 ? 0.01f * b[outMix] : 0.0f;
        p.swap = b[swap] >= 0.5f;
        const int s = choice (b, sync);
        p.bpm = s != 0;
        p.tempoBpm = f.bpm;
        p.delay = V (b, delay) * 0.001f;
        p.delayBeats = static_cast<double> (delayDivisionBeats (b, division)) * (s == 2 ? 1.5 : (s == 3 ? 2.0 / 3.0 : 1.0));
        p.feedback = clamp01 (pct (b, feed));
        p.balance = std::clamp (pct (b, balance), -1.0f, 1.0f);
        p.blur = clamp01 (pct (b, blur));
        p.mix = wetMix (clamp01 (pct (b, mix)));
        p.level = 0.0f;
        fx.params = p;
    }
    void run (float* l, float* r, int n) noexcept override { fx.process (l, r, n); }
    int latency() const noexcept override { return fx.latency(); }
    bool hasMakeup() const noexcept override { return true; }
    float makeupPower (const FxFrame&, const float* b, const makeup::ProgramDesc& program) noexcept override
    {
        // the shift in Hz is the shift (percent) of the range: Bode::process, deltaFreq = shift x range
        const float shiftHz = std::fabs (std::clamp (pct (b, shift), -1.0f, 1.0f) * std::clamp (V (b, range), 0.0f, 5000.0f));
        const float k[3] = { V (b, mix), V (b, feed), shiftHz };
        if (!cache.same (k))
        {
            gain = makeup::bodeGain (k[0], k[1], k[2]);
            cache.store (k, 1.0f);
        }
        return makeup::bodePower (gain, b[mono] >= 0.5f, program);
    }
    float makeupCoherent (const FxFrame&, const float* b, const makeup::ProgramDesc&) noexcept override { return 1.0f - clamp01 (pct (b, mix)); }

private:
    MakeupCache<3> cache;
    float gain = 1.0f;
    fx::Bode fx;
    int mono, shift, range, width, delay, sync, division, feed, balance, blur, mix, retrig;
    int outMix, swap;
    uint32_t lastNoteOns = 0;
    bool notesSeen = false;
};

// ---------------------------------------------------------------------------------------------------------------------------------- Convolve
/** The impulse response convolution (the modern wavetable synth-free partitioned convolver of core/fx-extra-b). A change of the impulse or of a parameter that shapes
    it is built on the helper thread (never on the audio thread); the audio thread takes the new convolver over when it is ready, or, when `Quality::realtime` is off,
    waits for it so that an offline render does not depend on the thread timing. */
class ConvolveModule final : public FxModule
{
public:
    ConvolveModule() : FxModule (K ("convolve.level"))
    {
        ir = K ("convolve.ir"); size = K ("convolve.size"); tone = K ("convolve.tone"); phiMin = K ("convolve.phi_min"); predelay = K ("convolve.predelay");
        sync = K ("convolve.sync"); division = K ("convolve.division"); attack = K ("convolve.attack"); decay = K ("convolve.decay"); damp = K ("convolve.damp");
        irGain = K ("convolve.ir_gain"); mix = K ("convolve.mix");
    }
    ~ConvolveModule() override
    {
        while (jobBusy.load (std::memory_order_acquire) != 0 || specBusy.load (std::memory_order_acquire) != 0)
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        delete ready.exchange (nullptr);
        delete retired.exchange (nullptr);
        delete outgoing;
        delete active;
    }
    int moduleIndex() const noexcept override { return 12; }
    void prepare (double sr) override
    {
        while (jobBusy.load (std::memory_order_acquire) != 0 || specBusy.load (std::memory_order_acquire) != 0)
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        sampleRate = sr;
        block = kControlPeriod;
        specReady.store (false);
        specLive = makeup::BandSpectrum();
        specBuiltKey = Key();
        specCache = SpecCache();
        weights = makeup::BandWeights();
        keyCache = KeyCache();
        delete ready.exchange (nullptr);
        delete retired.exchange (nullptr);
        delete outgoing;
        delete active;
        active = outgoing = nullptr;
        fadeLength = std::max (1, static_cast<int> (0.010 * sr));
        fadeLeft = 0;
        pendingAudio = false;
        builtKey = Key();
        FxWorker::instance(); // starts the thread here, not in process ()
    }
    void reset() noexcept override
    {
        endFade();
        pendingAudio = false;
        if (active != nullptr)
            active->reset();
    }
    void configure (const FxFrame& f, const float* b) noexcept override
    {
        const bool haveIr = chosen (f, b) != nullptr;
        present = haveIr;
        if (!haveIr)
        {
            endFade();
            pendingAudio = false;
            wetMix (0.0f);
            return;
        }
        Key k;
        makeKey (f, b, k);
        // live parameters
        live.tone = std::clamp (pct (b, tone), -1.0f, 1.0f);
        live.mix = wetMix (clamp01 (pct (b, mix)));
        const int s = choice (b, sync);
        live.bpm = s != 0;
        live.tempoBpm = f.bpm;
        live.preDelay = V (b, predelay) * 0.001f;
        live.preDelayBeats = static_cast<double> (delayDivisionBeats (b, division)) * (s == 2 ? 1.5 : (s == 3 ? 2.0 / 3.0 : 1.0));
        // Only one build or transition at a time. Sample the latest controls once the fade ends.
        if (fadeLeft == 0 && jobBusy.load (std::memory_order_acquire) == 0)
        {
            takeOver (k);
            if (fadeLeft == 0 && !(k == builtKey))
                startBuild (f, b, k);
        }
        if (!f.realtime)
        {
            // Long minimum-phase builds can exceed a fixed yield count.
            while (jobBusy.load (std::memory_order_acquire) != 0)
                std::this_thread::yield();
            takeOver (k);
        }
        if (active != nullptr)
        {
            active->params.tone = live.tone;
            active->params.mix = 1.0f; // the module mixes itself (equal power)
            active->params.bpm = live.bpm;
            active->params.tempoBpm = live.tempoBpm;
            active->params.preDelay = live.preDelay;
            active->params.preDelayBeats = live.preDelayBeats;
            active->params.level = 0.0f;
        }
    }
    bool hasMakeup() const noexcept override { return true; }
    /** The loudness of the module for a tier that bypasses it: the program power of dry x cos + wet x sin with the wet path of the impulse as it would be built (its spectrum, computed
        on the helper thread from the same key as the real build, so a bypassed module never builds a convolver), the tone and the pre delay on it (fx_makeup.h convolvePower). Until
        the spectrum of the first key is there (a live render) the module counts as 1. */
    float makeupPower (const FxFrame& f, const float* b, const makeup::ProgramDesc& program) noexcept override
    {
        if (chosen (f, b) == nullptr)
            return 1.0f; // no impulse: the active module does nothing either
        Key k;
        makeKey (f, b, k);
        takeOverSpectrum();
        if (!(k == specBuiltKey) && !(k == specPendingKey && specBusy.load (std::memory_order_acquire) != 0) && specBusy.load (std::memory_order_acquire) == 0)
        {
            specJob.self = this;
            specJob.impulse = *chosen (f, b);
            specJob.key = k;
            specPendingKey = k;
            specBusy.store (1, std::memory_order_release);
            if (!FxWorker::instance().submit (&ConvolveModule::runSpectrumJob, &specJob))
            {
                specJob.impulse.reset(); // refused: the block's content set still holds the impulse (never the last reference on the audio thread)
                specBusy.store (0, std::memory_order_release);
            }
        }
        if (!f.realtime)
        {
            // offline: wait for the spectrum so that the output never depends on the thread timing
            for (int guard = 0; guard < 400000 && specBusy.load (std::memory_order_acquire) != 0; ++guard)
                std::this_thread::yield();
            takeOverSpectrum();
        }
        if (!specLive.valid)
            return 1.0f;
        makeup::WetShaping sh;
        sh.tone = std::clamp (pct (b, tone), -1.0f, 1.0f);
        const int s = choice (b, sync);
        double delay = V (b, predelay) * 0.001;
        if (s != 0 && f.bpm > 10.0)
            delay = static_cast<double> (delayDivisionBeats (b, division)) * (s == 2 ? 1.5 : (s == 3 ? 2.0 / 3.0 : 1.0)) * (60.0 / f.bpm);
        sh.delaySeconds = static_cast<float> (std::clamp (delay, 0.0, fx::kConvolveMaxPredelaySec));
        const float mixNow = clamp01 (pct (b, mix));
        SpecCache& c = specCache;
        if (!(c.valid && c.generation == specGeneration && c.mix == mixNow && c.tone == sh.tone && c.delay == sh.delaySeconds && c.rate == sampleRate))
        {
            makeup::convolveBandPowers (specLive, sh, mixNow, sampleRate, c.bands, c.coherent);
            c.valid = true;
            c.generation = specGeneration;
            c.mix = mixNow;
            c.tone = sh.tone;
            c.delay = sh.delaySeconds;
            c.rate = sampleRate;
        }
        makeup::updateWeights (weights, program);   // (the weights of the program are made again only when its shares change)
        return makeup::convolvePower (c.bands, weights);
    }
    float makeupCoherent (const FxFrame&, const float*, const makeup::ProgramDesc& program) noexcept override
    {
        if (!(specLive.valid && specCache.valid))
            return 1.0f;
        makeup::updateWeights (weights, program);
        return makeup::convolveCoherent (specCache.coherent, weights);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (!present)
            return;
        const MixGains mg (live.mix);
        if (active == nullptr)
        {
            // A selected IR is being built. The wet path is silent until the first handoff.
            pendingAudio = true;
            for (int i = 0; i < n; ++i)
            {
                l[i] *= mg.dry;
                r[i] *= mg.dry;
            }
            return;
        }
        float wl[kControlPeriod], wr[kControlPeriod], oldL[kControlPeriod], oldR[kControlPeriod];
        for (int pos = 0; pos < n;)
        {
            const int chunk = std::min (n - pos, kControlPeriod);
            std::copy (l + pos, l + pos + chunk, wl);
            std::copy (r + pos, r + pos + chunk, wr);
            active->process (wl, wr, chunk);
            const int overlap = std::min (fadeLeft, chunk);
            if (overlap > 0)
            {
                if (outgoing != nullptr)
                {
                    std::copy_n (l + pos, overlap, oldL);
                    std::copy_n (r + pos, overlap, oldR);
                    outgoing->process (oldL, oldR, overlap);
                }
                // Complementary gains preserve unity for correlated responses.
                const float step = 1.0f / static_cast<float> (fadeLength);
                for (int i = 0; i < overlap; ++i)
                {
                    const float a = static_cast<float> (fadeLength - fadeLeft) * step;
                    const float x = outgoing ? oldL[i] : 0.0f;
                    const float y = outgoing ? oldR[i] : 0.0f;
                    wl[i] = x + a * (wl[i] - x);
                    wr[i] = y + a * (wr[i] - y);
                    --fadeLeft;
                }
                if (fadeLeft == 0)
                    endFade();
            }
            for (int i = 0; i < chunk; ++i)
            {
                l[pos + i] = mg.apply (l[pos + i], wl[i]);
                r[pos + i] = mg.apply (r[pos + i], wr[i]);
            }
            pos += chunk;
        }
    }

private:
    struct Key
    {
        uint64_t impulse = 0;   // ContentSet::Impulse::serial
        bool phiMin = false;
        float size = 1.0f, attack = 0.0f, decay = 0.0f, damp = 0.0f, irGain = 0.0f;
        bool operator== (const Key& o) const noexcept
        {
            return impulse == o.impulse && phiMin == o.phiMin && size == o.size && attack == o.attack && decay == o.decay && damp == o.damp && irGain == o.irGain;
        }
    };
    /** The impulse this instance has chosen among those of the preset (convolve.ir), null when there is none. */
    const std::shared_ptr<const ContentSet::Impulse>* chosen (const FxFrame& f, const float* b) const noexcept
    {
        return ir >= 0 && f.content != nullptr ? f.content->impulseOf (b[ir]) : nullptr;
    }
    /** The key of the impulse the parameters ask for (configure () and the loudness model of a bypassed module build the same one). */
    void makeKey (const FxFrame& f, const float* b, Key& k) const noexcept
    {
        // the key is a function of these values: while they are the same as at the last call the key is too (two powf and five roundf less per call)
        KeyInputs in;
        in.impulse = (*chosen (f, b))->serial;
        in.phiMin = phiMin >= 0 && b[phiMin] >= 0.5f;
        in.size = V (b, size);
        in.attack = V (b, attack);
        in.decay = V (b, decay);
        in.damp = pct (b, damp);
        in.irGain = V (b, irGain);
        if (keyCache.valid && keyCache.in == in)
        {
            k = keyCache.key;
            return;
        }
        makeKeyUncached (f, b, k);
        keyCache.in = in;
        keyCache.key = k;
        keyCache.valid = true;
    }
    void makeKeyUncached (const FxFrame& f, const float* b, Key& k) const noexcept
    {
        k.impulse = (*chosen (f, b))->serial;
        k.phiMin = phiMin >= 0 && b[phiMin] >= 0.5f;
        // Share the impulse-shaping law and its cache-key quantisation with the display.
        const auto shape = fx::convolveShape (V (b, size), V (b, attack), V (b, decay));
        k.size = shape.size;
        k.attack = shape.attack;
        k.decay = shape.decay;
        k.damp = clamp01 (pct (b, damp));
        k.irGain = V (b, irGain);
        k.damp = std::round (k.damp * 100.0f) / 100.0f;
        k.irGain = std::round (k.irGain * 10.0f) / 10.0f;
    }
    struct KeyInputs
    {
        uint64_t impulse = 0;
        bool phiMin = false;
        float size = 0, attack = 0, decay = 0, damp = 0, irGain = 0;
        bool operator== (const KeyInputs& o) const noexcept
        {
            return impulse == o.impulse && phiMin == o.phiMin && size == o.size && attack == o.attack && decay == o.decay && damp == o.damp && irGain == o.irGain;
        }
    };
    struct KeyCache
    {
        bool valid = false;
        KeyInputs in;
        Key key;
    };
    mutable KeyCache keyCache;
    makeup::BandWeights weights;   // the weights of the program of the bypassed module's loudness model
    struct Job
    {
        ConvolveModule* self = nullptr;
        std::shared_ptr<const ContentSet::Impulse> impulse;
        Key key;
        float tone = 0.0f; // the tone of live at the time of the submit: the helper thread must not read live.tone, which configure () writes
    };

    void takeOver (const Key& requested) noexcept
    {
        fx::Convolve* fresh = ready.exchange (nullptr, std::memory_order_acq_rel);
        if (fresh == nullptr)
            return;
        if (active && requested == builtKey)
        {
            // The knob returned to the current setting while the replacement was building.
            retired.store (fresh, std::memory_order_release);
            return;
        }
        outgoing = active;
        active = fresh;
        builtKey = job.key;
        fadeLeft = outgoing || pendingAudio ? fadeLength : 0;
        pendingAudio = false;
    }
    void endFade() noexcept
    {
        fadeLeft = 0;
        if (outgoing != nullptr)
        {
            // The next build drains this slot before publishing another convolver.
            retired.store (outgoing, std::memory_order_release);
            outgoing = nullptr;
        }
    }
    void startBuild (const FxFrame& f, const float* b, const Key& k) noexcept
    {
        job.self = this;
        job.impulse = *chosen (f, b);
        job.key = k;
        job.tone = live.tone;
        jobBusy.store (1, std::memory_order_release);
        if (!FxWorker::instance().submit (&ConvolveModule::runJob, &job))
        {
            job.impulse.reset(); // refused: the content set of the block still holds the impulse, so this is never the last reference (nothing is freed on the audio thread)
            jobBusy.store (0, std::memory_order_release);
        }
    }
    static void runJob (void* ctx)
    {
        Job* j = static_cast<Job*> (ctx);
        ConvolveModule* m = j->self;
        delete m->retired.exchange (nullptr);
        fx::Convolve* c = nullptr;
        try
        {
            buildConvolver (j, m, c);
        }
        catch (...)
        {
            delete c;   // the half-built convolver; no new one is handed over, the old one stays active
            j->impulse.reset();
            m->jobBusy.store (0, std::memory_order_release);
            return;
        }
        delete m->ready.exchange (c, std::memory_order_acq_rel);
        j->impulse.reset();
        m->jobBusy.store (0, std::memory_order_release);
    }
    static void buildConvolver (Job* j, ConvolveModule* m, fx::Convolve*& c)
    {
        c = new fx::Convolve();
        c->prepare (m->sampleRate, m->block);
        fx::Convolve::Params p;
        p.size = j->key.size;
        p.minimumPhase = j->key.phiMin;
        p.attack = j->key.attack;
        p.decay = j->key.decay;
        p.damp = j->key.damp;
        p.irGain = j->key.irGain;
        p.mix = 1.0f;
        p.hostRate = m->sampleRate;
        c->params = p;
        if (!c->loadIr (j->impulse->data.data(), j->impulse->frames, 2, j->impulse->rate))
        {
            delete c;
            c = nullptr;
            return;
        }
        c->params.tone = j->tone;
        c->params.mix = 1.0f;
    }

    void takeOverSpectrum() noexcept
    {
        if (specReady.exchange (false, std::memory_order_acq_rel))
        {
            specLive = specPending;
            specBuiltKey = specPendingKey;
            ++specGeneration;
        }
    }
    /** The spectrum of the impulse of a key, on the helper thread (the impulse shaped as the real build does it, then its FFT): the data of the loudness model. */
    static void runSpectrumJob (void* ctx)
    {
        SpecJob* j = static_cast<SpecJob*> (ctx);
        ConvolveModule* m = j->self;
        makeup::BandSpectrum spec;
        bool ok = true;
        try
        {
            fx::Convolve c;
            c.prepare (m->sampleRate, m->block);
            fx::Convolve::Params p;
            p.size = j->key.size;
            p.minimumPhase = j->key.phiMin;
            p.attack = j->key.attack;
            p.decay = j->key.decay;
            p.damp = j->key.damp;
            p.irGain = j->key.irGain;
            p.mix = 1.0f;
                p.hostRate = m->sampleRate;
            c.params = p;
            std::vector<float> irL, irR;
            const int frames = c.shapedIr (j->impulse->data.data(), j->impulse->frames, 2, j->impulse->rate, irL, irR);
            if (frames > 0)
                makeup::irBandSpectrum (irL.data(), irR.data(), frames, m->sampleRate, spec);
        }
        catch (...)
        {
            ok = false;   // no spectrum is published; the busy flag is still released
        }
        j->impulse.reset();
        if (ok)
        {
            m->specPending = spec;
            m->specReady.store (true, std::memory_order_release);
        }
        m->specBusy.store (0, std::memory_order_release);
    }

    struct SpecJob
    {
        ConvolveModule* self = nullptr;
        std::shared_ptr<const ContentSet::Impulse> impulse;
        Key key;
    };
    struct SpecCache
    {
        bool valid = false;
        unsigned generation = 0;
        float mix = 0, tone = 0, delay = 0;
        float bands[makeup::kBands] = {}, coherent[makeup::kBands] = {};
        double rate = 0;
    };
    // the loudness model of a bypassed module (makeupPower)
    std::atomic<int> specBusy { 0 };
    std::atomic<bool> specReady { false };
    SpecJob specJob;
    makeup::BandSpectrum specPending, specLive;
    Key specBuiltKey, specPendingKey;
    SpecCache specCache;
    unsigned specGeneration = 0;

    int ir, size, tone, phiMin, predelay, sync, division, attack, decay, damp, irGain, mix;
    double sampleRate = 48000.0;
    int block = 512;
    bool present = false;
    fx::Convolve* active = nullptr;
    fx::Convolve* outgoing = nullptr;
    int fadeLeft = 0, fadeLength = 1;
    bool pendingAudio = false;
    std::atomic<fx::Convolve*> ready { nullptr }, retired { nullptr };
    std::atomic<int> jobBusy { 0 };
    Job job;
    Key builtKey;
    struct { float tone = 0.0f, mix = 0.3f, preDelay = 0.0f; bool bpm = false; double tempoBpm = 120.0, preDelayBeats = 0.25; } live;
};
} // namespace


std::unique_ptr<FxModule> makeFxModule (int module)
{
    switch (module)
    {
        case 0: return std::make_unique<ChorusModule>();
        case 1: return std::make_unique<CompressorModule>();
        case 2: return std::make_unique<DelayModule>();
        case 3: return std::make_unique<DistortionModule>();
        case 4: return std::make_unique<EqModule>();
        case 5: return std::make_unique<FilterModule>();
        case 6: return std::make_unique<FlangerModule>();
        case 7: return std::make_unique<PhaserModule>();
        case 8: return std::make_unique<ReverbModule>();
        case 9: return std::make_unique<HyperModule>();
        case 10: return std::make_unique<UtilityModule>();
        case 11: return std::make_unique<BodeModule>();
        case 12: return std::make_unique<ConvolveModule>();
        default: return nullptr;
    }
}
} // namespace synth
} // namespace synthyboy
