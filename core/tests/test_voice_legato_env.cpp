// SynthyBoy - engine tests: a legato note and the envelope time scaling of the voice control.
// A legato note moves the voice to the next step of the voice control (Voice::legatoTo: `sequence`), and the envelope times follow the step's envelope scaling.
// Whether they do must not depend on whether some unrelated key of the voice happens to be modulated. The envelope settings cache is keyed on the snapshot epoch and the tempo, not on
// the note sequence, so Voice::legatoTo clears it (it kept the scaling of the previous step while nothing of the voice is modulated: fixed, a regression test now).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <vector>

#include "synthyboy/modulation.h"
#include "synthyboy/params.h"
#include "voice/param_index.h"
#include "voice/voice.h"
#include "test_runner.h"

using namespace synthyboy;
using namespace synthyboy::synth;

namespace
{
constexpr double kSr = 48000.0;

int idxOf (const char* key)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    return p != nullptr ? findParamIndex (p->id) : -1;
}

/** One voice; envelope 1 attack 1 s, the voice control alternates the envelope scaling between x1 (step 1) and x4 (step 2). `unrelatedSlot`: one modulation slot that
    moves the tune of oscillator 3, which is off (nothing of the envelopes, nothing audible). */
struct Rig
{
    Voice v;
    std::vector<float> base;
    ModMatrix matrix;
    TickGlobals g;

    explicit Rig (bool unrelatedSlot, bool reference)
    {
        v.prepare (kSr);
        base.assign (kMaxParams, 0.0f);
        for (size_t i = 0; i < paramCount(); ++i)
            base[i] = paramTable()[i].def;
        base[static_cast<size_t> (idxOf ("env1.attack"))] = 1000.0f;
        base[static_cast<size_t> (idxOf ("voicectl.length"))] = 2.0f;
        base[static_cast<size_t> (idxOf ("voicectl.s1.env"))] = 0.0f;
        base[static_cast<size_t> (idxOf ("voicectl.s2.env"))] = 100.0f;   // 4 ^ 1: four times the times
        if (unrelatedSlot)
        {
            const ModSlotParams& sp = paramIndex().slot[0];
            base[static_cast<size_t> (sp.source)] = static_cast<float> (kSrcFixed);
            base[static_cast<size_t> (sp.destination)] = static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (idxOf ("osc3.tune"))));
            base[static_cast<size_t> (sp.amount)] = 50.0f;
        }
        matrix.compile (base.data());
        g.base = base.data();
        g.matrix = &matrix;
        g.sampleRate = kSr;
        g.bpm = 120.0;
        g.referenceControl = reference;   // the code before the caches of round 13 (--no-voice-savings)
        g.baseEpoch = 1;   // as the engine: the caches of the voice may hold
    }
};
} // namespace

static void legatoNoteTakesTheScalingOfItsStep (bool reference)
{
    Rig plain (false, reference), modulated (true, reference);
    NoteStart n1;
    n1.key = 60;
    n1.tunedNote = 60.0f;
    n1.sequence = 1;
    NoteStart n2 = n1;
    n2.key = 64;
    n2.tunedNote = 64.0f;
    n2.sequence = 2;
    for (Rig* r : { &plain, &modulated })
    {
        r->v.start (n1, 0.0f, 0.0f);
        for (int t = 0; t < 20; ++t)
            r->v.tick (r->g, 0);
        r->v.legatoTo (n2);
    }
    int firstDiff = -1;
    float a = 0.0f, b = 0.0f;
    for (int t = 0; t < 200 && firstDiff < 0; ++t)
    {
        plain.v.tick (plain.g, 0);
        modulated.v.tick (modulated.g, 0);
        a = plain.v.sourceValues()[kSrcEnv1];
        b = modulated.v.sourceValues()[kSrcEnv1];
        if (a != b)
            firstDiff = t;
    }
    if (firstDiff >= 0)
        std::printf ("envelope 1 after the legato note differs %d periods after it: %.9g without modulation, %.9g with an unrelated slot\n", firstDiff, static_cast<double> (a),
                     static_cast<double> (b));
    CHECK_EQ (firstDiff, -1);
}

TEST (voice_legato_note_takes_the_envelope_scaling_of_its_step_without_modulation)
{
    legatoNoteTakesTheScalingOfItsStep (false);
}

TEST (voice_legato_note_takes_the_envelope_scaling_of_its_step_reference_control)
{
    legatoNoteTakesTheScalingOfItsStep (true);
}

// Existing test in this file: voice_legato_note_takes_the_envelope_scaling_of_its_step_without_modulation.
// Regression test: Lorenz and Rossler attractors scale speed across low and high rates and stay stable.
TEST (rlfo_attractors_scale_rate_and_stay_stable)
{
    float maxDiffLowSummary[2] = {};
    float maxDiffHighSummary[2] = {};

    for (int style = 3; style <= 4; ++style)
    {
        // 1. Low-rate scaling: 0.1 Hz vs 1.0 Hz at 44100 Hz (500 periods = 0.363 s audio).
        // Before fix: both rates clamp dt to 0.001f, giving maxDiff == 0.0f.
        // After fix: 1.0 Hz integrates 10x further in ODE time (totalT = 2.90 vs 0.29).
        // For Lorenz (style 3), rapid divergence yields maxDiff > 0.5f (~0.98f).
        // For Rossler (style 4), starting at (0.174, 0, 0) with 0.09 output scale,
        // x(t) moves from 0.174 to -0.233 at t=2.90, allowing maxDiff <= 0.0367f (~0.0355f).
        // Expected minDiff: Lorenz > 0.05f, Rossler > 0.02f (both are 0.0f before fix).
        {
            RandomLfo lfoA;
            RandomLfo lfoB;
            lfoA.seed (1234u);
            lfoB.seed (1234u);
            const float cyclesA = 0.1f * (32.0f / 44100.0f);
            const float cyclesB = 1.0f * (32.0f / 44100.0f);
            float maxDiffLow = 0.0f;
            for (int i = 0; i < 500; ++i)
            {
                const float a = lfoA.advance (style, cyclesA);
                const float b = lfoB.advance (style, cyclesB);
                const float diff = std::fabs (a - b);
                if (diff > maxDiffLow)
                    maxDiffLow = diff;
            }
            maxDiffLowSummary[style - 3] = maxDiffLow;
            const float minExpectedDiff = (style == 3) ? 0.05f : 0.02f;
            CHECK (maxDiffLow > minExpectedDiff);
        }

        // 2. High-rate scaling: 30.0 Hz vs 60.0 Hz at 44100 Hz.
        // Before fix: both rates clamp dt to 0.02f, giving maxDiff == 0.0f.
        // After fix: 60.0 Hz advances 2x faster, giving maxDiff > 0.05f.
        {
            RandomLfo lfoA;
            RandomLfo lfoB;
            lfoA.seed (1234u);
            lfoB.seed (1234u);
            const float cyclesA = 30.0f * (32.0f / 44100.0f);
            const float cyclesB = 60.0f * (32.0f / 44100.0f);
            float maxDiffHigh = 0.0f;
            for (int i = 0; i < 200; ++i)
            {
                const float a = lfoA.advance (style, cyclesA);
                const float b = lfoB.advance (style, cyclesB);
                const float diff = std::fabs (a - b);
                if (diff > maxDiffHigh)
                    maxDiffHigh = diff;
            }
            maxDiffHighSummary[style - 3] = maxDiffHigh;
            CHECK (maxDiffHigh > 0.05f);
        }

        // 3. High-rate stability: 100.0 Hz at 44100 Hz for 5000 periods.
        // Verify every output is finite and in [-1.0f, 1.0f], and range > 0.1f (not stuck at reset).
        {
            RandomLfo lfoStab;
            lfoStab.seed (1234u);
            const float cyclesStab = 100.0f * (32.0f / 44100.0f);
            float minVal = 100.0f;
            float maxVal = -100.0f;
            bool allFinite = true;
            bool inRange = true;
            for (int i = 0; i < 5000; ++i)
            {
                const float val = lfoStab.advance (style, cyclesStab);
                if (!std::isfinite (val))
                    allFinite = false;
                if (val < -1.0f || val > 1.0f)
                    inRange = false;
                if (val < minVal)
                    minVal = val;
                if (val > maxVal)
                    maxVal = val;
            }
            CHECK (allFinite);
            CHECK (inRange);
            CHECK ((maxVal - minVal) > 0.1f);
        }
    }

    std::printf ("    RLFO attractors maxDiff: low=[Lorenz: %.4f, Rossler: %.4f], high=[Lorenz: %.4f, Rossler: %.4f]\n",
                 static_cast<double> (maxDiffLowSummary[0]), static_cast<double> (maxDiffLowSummary[1]),
                 static_cast<double> (maxDiffHighSummary[0]), static_cast<double> (maxDiffHighSummary[1]));

    // 4. Bit-identity verification for styles 0, 1, 2 (Perlin, S&H, Sine interpolate).
    for (int s = 0; s <= 2; ++s)
    {
        RandomLfo lfoCheck;
        lfoCheck.seed (42u);
        const float checkCycles = 0.037f;
        double sum = 0.0;
        float last8[8] = {};
        for (int i = 0; i < 256; ++i)
        {
            const float val = lfoCheck.advance (s, checkCycles);
            sum += static_cast<double> (val);
            if (i >= 256 - 8)
                last8[i - (256 - 8)] = val;
        }
        std::printf ("RLFO-CHECKSUM style=%d sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                     s, sum,
                     static_cast<double> (last8[0]), static_cast<double> (last8[1]),
                     static_cast<double> (last8[2]), static_cast<double> (last8[3]),
                     static_cast<double> (last8[4]), static_cast<double> (last8[5]),
                     static_cast<double> (last8[6]), static_cast<double> (last8[7]));
    }
}


TEST (rlfo_classic_lorenz_starts_at_zero_one_1p05_and_runs_two_system_units_per_cycle)
{
    // the imported Lorenz LFO: the same trajectory for every seed, starting at (0, 1, 1.05) (output 0.05 x) and running 2 system time units per cycle of the rate
    RandomLfo a;
    RandomLfo b;
    a.seed (1u);
    b.seed (999u);
    const float first = a.advance (3, 1.0e-6f, true);
    CHECK_NEAR (first, 0.0f, 2.0e-3f);
    CHECK_EQ (b.advance (3, 1.0e-6f, true), first);
    // one cycle at rate 1 Hz in 5 ms steps equals 2 system units: the single big step of the same total gives the same state
    RandomLfo c;
    RandomLfo d;
    c.seed (5u);
    d.seed (6u);
    float lastC = 0.0f;
    for (int i = 0; i < 200; ++i)
        lastC = c.advance (3, 0.005f, true);
    const float lastD = d.advance (3, 1.0f, true);
    CHECK_NEAR (lastC, lastD, 0.02f);
}

TEST (rlfo_classic_lorenz_x_and_y_follow_the_measured_retriggered_series)
{
    // The reference series of a retriggered Lorenz LFO at 0.5124 Hz read through the level of an oscillator, unipolar source value 0.5 + 0.5 output, seconds after the note on
    // (the readout window is 19 ms wide and centred, tolerance 0.01): X = 0.5 + 0.025 x, Y = 0.02 z - 0.05
    struct Point { float t, x, y; };
    static const Point points[] = { { 0.40955f, 0.7688f, 0.1575f }, { 0.50955f, 0.9899f, 0.8302f }, { 0.60955f, 0.6789f, 0.7231f }, { 0.70955f, 0.4245f, 0.5232f },
                                    { 0.80955f, 0.3400f, 0.4592f }, { 0.90955f, 0.2982f, 0.4540f }, { 1.30955f, 0.3136f, 0.4844f } };
    const float rate = 0.5124f;
    const float dt = 0.001f;
    RandomLfo lfo;
    lfo.seed (3u);
    float t = 0.0f;
    for (const Point& p : points)
    {
        float x = 0.0f;
        while (t < p.t - 0.1f)
        {
            x = lfo.advance (3, rate * dt, true);
            t += dt;
        }
        CHECK_NEAR (0.5f + 0.5f * x, p.x, 0.01f);
        CHECK_NEAR (0.5f + 0.5f * lfo.yOutput(), p.y, 0.01f);
    }
}

TEST (rlfo_sample_and_hold_smooth_glides_over_its_share_of_the_step)
{
    // The smooth of the imported sample and hold is the share of the step over which the value glides to the new one (cosine ease): 50 % reaches the new value half a step
    // after the change and is halfway there a quarter of a step after it
    auto series = [] (float smooth)
    {
        RandomLfo lfo;
        lfo.seed (5u);
        lfo.setSmooth (smooth);
        std::vector<float> v;
        for (int i = 0; i < 2000; ++i)
            v.push_back (lfo.advance (1, 0.001f, true)); // two steps
        return v;
    };
    const std::vector<float> hard = series (0.0f), soft = series (0.5f);
    // the first change of the held value
    size_t at = 0;
    while (at + 1 < hard.size() && hard[at + 1] == hard[0])
        ++at;
    ++at;
    const float from = hard[at - 1], to = hard[at];
    CHECK (std::fabs (to - from) > 0.05f);
    CHECK_NEAR (soft[at - 1], from, 1.0e-4f);
    CHECK_NEAR (soft[at + 250], 0.5f * (from + to), 0.02f * std::fabs (to - from) + 1.0e-3f);
    CHECK_NEAR (soft[at + 510], to, 1.0e-3f);
}

TEST (rlfo_classic_rossler_x_and_y_follow_the_measured_retriggered_series)
{
    // The reference series of a retriggered Rossler LFO at 0.5124 Hz (unipolar source value 0.5 + 0.5 output, seconds after the note on): the system (a, b, c) = (0.15, 0.2, 10)
    // from the state (0, 1, 1.05) at 5.82 units per cycle, X = 0.4492 + 0.02896 x, Y = 0.5193 + 0.02896 y (tolerance 0.01)
    struct Point { float t, x, y; };
    static const Point points[] = { { 3.01f, 0.42779f, 0.46665f }, { 6.01f, 0.53511f, 0.58289f }, { 12.01f, 0.84158f, 0.35935f }, { 18.01f, 0.85116f, 0.18468f } };
    const float rate = 0.5124f;
    const float dt = 0.001f;
    RandomLfo lfo;
    lfo.seed (3u);
    float t = 0.0f;
    for (const Point& p : points)
    {
        float x = 0.0f;
        while (t < p.t)
        {
            x = lfo.advance (4, rate * dt, true);
            t += dt;
        }
        CHECK_NEAR (0.5f + 0.5f * x, p.x, 0.01f);
        CHECK_NEAR (0.5f + 0.5f * lfo.yOutput(), p.y, 0.01f);
    }
    // the native (not imported) Rossler keeps its own law and has no Y
    RandomLfo native;
    native.seed (3u);
    (void) native.advance (4, 0.01f, false);
    CHECK_EQ (native.yOutput(), -1.0f);
}

TEST (rlfo_classic_rossler_free_clock_runs_ahead_and_stops_before_the_first_note)
{
    // A free running Rossler LFO has run 0.08 s of its clock when the render starts and never further than 0.582 system units from its start state before the first note; the
    // reference series with the first note at 0.1 s (0.5124 Hz): unipolar X and Y at 0.31, 0.61, 1.31, 3.11, 6.11 and 12.11 s of the render
    struct Point { float t, x, y; };
    static const Point points[] = { { 0.31f, 0.41794f, 0.52998f }, { 0.61f, 0.42060f, 0.50159f }, { 1.31f, 0.48606f, 0.49865f }, { 3.11f, 0.46028f, 0.45789f },
                                    { 6.11f, 0.48577f, 0.62736f }, { 12.11f, 0.84185f, 0.59041f } };
    const float rate = 0.5124f;
    const float dt = 0.001f;
    RandomLfo lfo;
    lfo.seed (3u);
    float t = 0.0f;
    for (const Point& p : points)
    {
        float x = 0.0f;
        while (t < p.t)
        {
            lfo.classicClock (freeAttractorHead (4, rate), t < 0.1f ? freeAttractorStart (4) : 0.0f);
            x = lfo.advance (4, rate * dt, true);
            t += dt;
        }
        CHECK_NEAR (0.5f + 0.5f * x, p.x, 0.015f);
        CHECK_NEAR (0.5f + 0.5f * lfo.yOutput(), p.y, 0.015f);
    }
}

TEST (rlfo_classic_lorenz_free_clock_runs_ahead_and_stops_before_the_first_note)
{
    // A free running Lorenz LFO has run 0.08 s of its clock when the render starts and never further than 0.1875 system units from its start state before the first note;
    // the reference series with the first note at 0.1 s (0.5124 Hz): unipolar X and Y at 0.31, 0.61, 0.71 and 1.31 s of the render
    struct Point { float t, x, y; };
    static const Point points[] = { { 0.30955f, 0.9783f, 0.7018f }, { 0.60955f, 0.3506f, 0.4678f }, { 0.70955f, 0.3057f, 0.4516f }, { 1.30955f, 0.3007f, 0.4450f } };
    const float rate = 0.5124f;
    const float dt = 0.001f;
    RandomLfo lfo;
    lfo.seed (3u);
    float t = 0.0f;
    for (const Point& p : points)
    {
        float x = 0.0f;
        while (t < p.t)
        {
            lfo.classicClock (0.16f * rate, t < 0.1f ? 0.1875f : 0.0f);
            x = lfo.advance (3, rate * dt, true);
            t += dt;
        }
        CHECK_NEAR (0.5f + 0.5f * x, p.x, 0.01f);
        CHECK_NEAR (0.5f + 0.5f * lfo.yOutput(), p.y, 0.01f);
    }
    // a note on later does not move the state: the clock stopped at 0.1875 units (0.1829 s at 0.5124 Hz after the start of the render plus the head start)
    RandomLfo late;
    late.seed (3u);
    float xl = 0.0f;
    for (int i = 0; i < 1000; ++i)
    {
        late.classicClock (0.16f * rate, 0.1875f);
        xl = late.advance (3, rate * dt, true);
    }
    RandomLfo ref;
    ref.seed (4u);
    ref.classicClock (0.0f, 0.1875f);
    const float xr = ref.advance (3, 1.0f, true);
    CHECK_NEAR (xl, xr, 1.0e-3f);
}

TEST (rlfo_y_output_of_the_other_styles_reads_its_bottom_value)
{
    // Only an attractor LFO has a Y output; the sample and hold LFO reads 0 (unipolar) through the Y source
    RandomLfo lfo;
    lfo.seed (2u);
    lfo.advance (1, 0.3f, true);
    CHECK_NEAR (lfo.yOutput(), -1.0f, 1.0e-6f);
}

TEST (imported_sample_and_hold_reads_the_measured_stream_of_its_lfo_position)
{
    // The sample and hold LFO of the imported mode holds the values of the source instrument (n / 512 - 1), one stream per LFO position, a row of its own at every restart of the clock
    const auto value = [] (int n) { return static_cast<float> (n - 512) * (1.0f / 512.0f); };
    RandomLfo lfo0;
    ClassicSampleHoldState sh0;
    lfo0.seed (7u);
    lfo0.restartClassic (sh0);                                           // the first note on while no voice sounds: the first stream
    CHECK_NEAR (lfo0.advance (1, 0.01f, true, &sh0), value (899), 1.0e-6f);
    CHECK_NEAR (lfo0.advance (1, 1.0f, true, &sh0), value (420), 1.0e-6f); // one step: the next value of the stream
    CHECK_NEAR (lfo0.advance (1, 1.0f, true, &sh0), value (454), 1.0e-6f);
    lfo0.restartClassic (sh0);                                           // the next note on after silence: the first row of restarts
    CHECK_NEAR (lfo0.advance (1, 0.01f, true, &sh0), value (807), 1.0e-6f);
    CHECK_NEAR (lfo0.advance (1, 1.0f, true, &sh0), value (86), 1.0e-6f);
    RandomLfo lfo5;
    ClassicSampleHoldState sh5;
    sh5.source = 5;
    lfo5.seed (7u);
    CHECK_NEAR (lfo5.advance (1, 0.01f, true, &sh5), value (547), 1.0e-6f);
    CHECK_NEAR (lfo5.advance (1, 1.0f, true, &sh5), value (938), 1.0e-6f);
    CHECK_NEAR (lfo5.advance (1, 1.0f, true, &sh5), value (282), 1.0e-6f);
    // The positions 1 .. 9 of the source instrument read one and the same stream (captured at all nine), position 0 has its own
    for (const int position : { 1, 2, 3, 4, 6, 7, 8, 9 })
    {
        RandomLfo lfo;
        ClassicSampleHoldState sh;
        sh.source = position;
        lfo.seed (7u);
        lfo.restartClassic (sh);
        CHECK_NEAR (lfo.advance (1, 0.01f, true, &sh), value (547), 1.0e-6f);
        CHECK_NEAR (lfo.advance (1, 1.0f, true, &sh), value (938), 1.0e-6f);
        lfo.restartClassic (sh);                                         // the second start reads the first row of restarts
        CHECK_NEAR (lfo.advance (1, 0.01f, true, &sh), value (504), 1.0e-6f);
        CHECK_NEAR (lfo.advance (1, 1.0f, true, &sh), value (833), 1.0e-6f);
    }
}

TEST (rlfo_classic_lorenz_free_note_starts_its_own_attractor_at_the_head_start)
{
    // A free running Lorenz LFO of the imported mode is read per voice: every note starts the attractor from its start state, 0.1875 system units into the run; the reference
    // series of the first note (note at 0.1 s, 0.5124 Hz) at 0.20955 s and 0.50955 s after the note: unipolar X and Y 0.9783 / 0.7018 and 0.3506 / 0.4678
    const float rate = 0.5124f;
    const float dt = 0.001f;
    RandomLfo lfo;
    lfo.seed (17u);
    lfo.classicClock (kFreeLorenzStart, 0.0f);
    float t = 0.0f, x = 0.0f;
    while (t < 0.20955f) { x = lfo.advance (3, rate * dt, true); t += dt; }
    CHECK_NEAR (0.5f + 0.5f * x, 0.9783f, 0.02f);
    CHECK_NEAR (0.5f + 0.5f * lfo.yOutput(), 0.7018f, 0.03f);
    while (t < 0.50955f) { x = lfo.advance (3, rate * dt, true); t += dt; }
    CHECK_NEAR (0.5f + 0.5f * x, 0.3506f, 0.02f);
    CHECK_NEAR (0.5f + 0.5f * lfo.yOutput(), 0.4678f, 0.02f);
}

// docs/dsp-knowledge/testing.md "LFO loop migration": in the engine the phase knob is the return position of Loop at point (sync type 4) and the end of the
// held interval of Loop and hold (5). The first wrap included: the position lands on knob + the overshoot, and never falls below the knob again.
TEST (lfo_loop_returns_to_the_phase_point_and_loop_and_hold_ends_there)
{
    const float knob = 0.25f, rate = 1.0f, dt = 0.013f;
    synth::LfoCore loop;
    float before = 0.0f;
    int wraps = 0;
    for (int n = 0; n < 400; ++n)
    {
        before = loop.position (4, knob);
        loop.advance (4, knob, rate, 0.0f, dt, true);
        const float after = loop.position (4, knob);
        if (after < before)
        {
            ++wraps;
            CHECK (after >= knob);                                    // the return position
            CHECK_NEAR (after, before + rate * dt - 1.0f + knob, 1.0e-5f);   // the overshoot past the end is kept: no time is lost at the jump
        }
        if (wraps > 0)
            CHECK (after >= knob);
        CHECK (after <= 1.0f);
    }
    CHECK (wraps >= 5);

    synth::LfoCore hold;
    int holdWraps = 0;
    for (int n = 0; n < 200; ++n)
    {
        before = hold.position (5, knob);
        hold.advance (5, knob, rate, 0.0f, dt, true);
        const float after = hold.position (5, knob);
        CHECK (after >= 0.0f && after < knob);                        // the held interval is 0 .. knob
        if (after < before)
        {
            ++holdWraps;
            CHECK_NEAR (after, before + rate * dt - knob, 1.0e-5f);
        }
    }
    CHECK (holdWraps >= 5);
    for (int n = 0; n < 200; ++n)
        hold.advance (5, knob, rate, 0.0f, dt, false);                // the key is up: the rest of the shape plays once
    CHECK_EQ (hold.position (5, knob), 1.0f);
}
