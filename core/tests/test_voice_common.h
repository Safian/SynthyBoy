// SynthyBoy - engine tests, voice side: the includes and the helpers that more than one file of test_voice_*.cpp uses.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "fx_slot.h"
#include "oracle.h"
#include "synthyboy/engine.h"
#include "synthyboy/content_state.h"
#include "synthyboy/mixer_routing.h"
#include "synthyboy/readout.h"
#include "synthyboy/user_content.h"
#include "synthyboy/modulation.h"
#include "test_runner.h"
#include "test_util.h"
#include "fx/fx_effects.h"
#include "osc/classic_unison_law.h"
#include "voice/voice.h"

// MSVC does not define M_PI without _USE_MATH_DEFINES: portable constant.
static constexpr double kTestPi = 3.14159265358979323846;

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;

std::unique_ptr<IEngine> make()
{
    auto e = createEngine();
    e->setParam (kParamMasterPolyphony, 32.0f);
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    return e;
}

void set (IEngine& e, const char* key, float v)
{
    if (sbtest::setEffectKey (e, key, v))
        return;
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}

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

/** A pure sine patch: the first oscillator on a sine, no filter, a short attack. */
void sinePatch (IEngine& e)
{
    set (e, "osc1.wavetable", 0);
    set (e, "osc1.level", 100);
    set (e, "filter1.on", 0);
    set (e, "master.volume", 0);
    set (e, "env1.attack", 1);
    set (e, "env1.release", 50);
}

/** The dominant frequency of x in [from, from + n) (parabolic interpolation of the spectrum peak). */
double freqOf (const std::vector<float>& x, size_t from, size_t n = 16384)
{
    const auto ps = oracle::powerSpectrum (x, from, n);
    const auto peaks = oracle::topPeaks (ps, kSr, n, 1);
    return peaks.empty() ? 0.0 : peaks[0].hz;
}

double ampOf (const std::vector<float>& x, size_t from, size_t n)
{
    return oracle::rms (x, from, from + n) * 1.41421356;
}

sbtest::Rendered run (IEngine& e, const std::vector<Event>& ev, double seconds)
{
    return sbtest::render (e, ev, static_cast<int> (seconds * kSr), 256);
}

Event expression (double t, int key, Event::Expression ex, float value, int channel = 0)
{
    Event e = sbtest::noteOn (static_cast<int> (t * kSr), key, 0.0f, channel);
    e.type = Event::NoteExpression;
    e.expression = ex;
    e.value = value;
    return e;
}

} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// tuning, scale, A4, MPE

// A burst of 16 note-ons in one block with the polyphony limit 8 (the MPC Key 61 at tier low): in Kill mode no more than the limit may sound from the first sample. The voices beyond it are given up
// at their note-on (the rule of killExcess: with the default priority the earliest goes), not at the next control tick, so they never render the first control period. The keys fall from 75 to 60, so
// the 8 survivors (the last 8 notes, keys 67 .. 60) are the lower ones and the 8 victims (keys 75 .. 68) are the louder, higher sines: whatever the victims render is plainly visible in the first 32 frames.
namespace
{
std::unique_ptr<IEngine> burstEngine (Tier tier, float override)
{
    auto e = createEngine();
    e->prepare (kSr, 256, qualityForTier (tier));
    sinePatch (*e);
    set (*e, "master.polyphony", 8);
    set (*e, "master.voice_override", override);
    setVoiceCountAlpha (*e, 0.0f); // no voice-count gain: the energy of the voices adds up
    return e;
}

/** One block of 128 frames with the notes `first` .. `first + count - 1` descending from key 75 at frame 0; the first 32 frames (the first control period) and the whole block are returned. */
struct BurstResult
{
    std::vector<float> left, right;
    VoiceStats stats;
    int active = 0;
    double firstPeriodEnergy() const
    {
        double s = 0.0;
        for (size_t i = 0; i < 32; ++i)
            s += static_cast<double> (left[i]) * left[i] + static_cast<double> (right[i]) * right[i];
        return s;
    }
};

BurstResult burst (IEngine& e, int firstIndex, int count)
{
    std::vector<Event> ev;
    for (int i = firstIndex; i < firstIndex + count; ++i)
        ev.push_back (sbtest::noteOn (0, 75 - i, 1.0f));
    BurstResult r;
    r.left.assign (128, 0.0f);
    r.right.assign (128, 0.0f);
    e.process (ev.data(), static_cast<int> (ev.size()), r.left.data(), r.right.data(), 128);
    r.active = e.activeVoices();
    CHECK (e.voiceStats (r.stats));
    return r;
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// LFO sync types, swing, stereo, slot rise / fall / delay, amount destinations, stereo source

namespace
{
/** LFO 1 on the pan of the sine oscillator (+25 %): the left peak gives the pan control, 2 * pan = the LFO value. */
struct PanProbe
{
    sbtest::Rendered out;
    /** The pan at which the left channel of an oscillator has the gain g (the measured pan table, falling with the pan). */
    static double panOfGain (double g)
    {
        double lo = -1.0, hi = 1.0;
        for (int i = 0; i < 40; ++i)
        {
            const double p = 0.5 * (lo + hi);
            (synth::classicunison::panLeft (static_cast<float> (p)) > g ? lo : hi) = p;
        }
        return 0.5 * (lo + hi);
    }
    double peakAt (const std::vector<float>& x, double t) const
    {
        const size_t a = static_cast<size_t> ((t - 0.002) * kSr), b = static_cast<size_t> ((t + 0.002) * kSr);
        float p = 0.0f;
        for (size_t i = a; i < b && i < x.size(); ++i)
            p = std::max (p, std::fabs (x[i]));
        return p;
    }
    // master.volume is 0 dB (sinePatch) and a fresh engine takes it at once, so the peak is the gain
    double left (double t) const { return panOfGain (peakAt (out.left, t)); }
    double right (double t) const { return -panOfGain (peakAt (out.right, t)); }
    /** The pan from the level ratio of the channels (independent of the amplitude envelope), both lanes alike. */
    double both (double t) const
    {
        const double r = peakAt (out.left, t) / std::max (peakAt (out.right, t), 1.0e-9);
        double lo = -1.0, hi = 1.0;
        for (int i = 0; i < 40; ++i)
        {
            const double p = 0.5 * (lo + hi);
            const double ratio = synth::classicunison::panLeft (static_cast<float> (p)) / std::max (static_cast<double> (synth::classicunison::panRight (static_cast<float> (p))), 1.0e-9);
            (ratio > r ? lo : hi) = p;
        }
        return 0.5 * (lo + hi);
    }
};

std::unique_ptr<IEngine> lfoPan (int shape, float rate)
{
    auto e = make();
    sinePatch (*e);
    set (*e, "env1.release", 3000);
    set (*e, "lfo1.shape", static_cast<float> (shape));
    set (*e, "lfo1.rate", rate);
    set (*e, "lfo1.smooth", 0);
    set (*e, "mod01.source", srcChoice ("lfo1"));
    set (*e, "mod01.destination", dstChoice ("osc1.pan"));
    set (*e, "mod01.amount", 25);
    return e;
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// voice control

namespace
{
double lineAt (const std::vector<float>& x, double t0, double hz, size_t n = 4800)
{
    const size_t a = static_cast<size_t> (t0 * kSr);
    double re = 0, im = 0;
    for (size_t i = 0; i < n; ++i)
    {
        re += x[a + i] * std::cos (2.0 * kTestPi * hz * static_cast<double> (i) / kSr);
        im += x[a + i] * std::sin (2.0 * kTestPi * hz * static_cast<double> (i) / kSr);
    }
    return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (n);
}
} // namespace

// ------------------------------------------------------------------------------------------------------------------------------------
// effects: the delay vectors D1 / D2, the flanger, the chorus CH1

namespace
{
std::unique_ptr<IEngine> burstPatch()
{
    auto e = make();
    set (*e, "osc1.wavetable", 0);
    set (*e, "osc1.level", 100);
    set (*e, "osc1.phase", 90);
    set (*e, "filter1.on", 0);
    set (*e, "master.volume", 0);
    set (*e, "env1.attack", 0);
    set (*e, "env1.decay", 5);
    set (*e, "env1.sustain", 0);
    set (*e, "env1.release", 5);
    return e;
}

double peakIn (const std::vector<float>& x, double t0, double t1)
{
    float p = 0.0f;
    for (size_t i = static_cast<size_t> (t0 * kSr); i < static_cast<size_t> (t1 * kSr) && i < x.size(); ++i)
        p = std::max (p, std::fabs (x[i]));
    return p;
}
} // namespace
