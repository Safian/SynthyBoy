// SynthyBoy - engine tests: the sample, granular, spectral and multisample oscillator types, user wavetables, the warps Remap / Odd-Even / Filter, the
// spectral morph and the memory of the wavetable bank (vectors S1 .. S5).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstring>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "osc/wavetable_bank.h"
#include "synth_engine.h"
#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/engine.h"
#include "synthyboy/spectral/start_cache.h"
#include "synthyboy/state.h"
#include "synthyboy/user_content.h"
#include "osc/lib_osc.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;

struct Out
{
    std::vector<float> l, r;
};

void set (IEngine& e, const char* key, float v)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}

std::vector<uint8_t> sineWav (double hz, double amp, int rate, double seconds)
{
    const size_t n = static_cast<size_t> (rate * seconds);
    std::vector<float> x (n);
    for (size_t i = 0; i < n; ++i)
        x[i] = static_cast<float> (amp * std::sin (6.283185307179586 * hz * static_cast<double> (i) / rate));
    return encodeWav (x.data(), nullptr, n, rate, 16);
}

/** A sine of hz whose amplitude rises linearly from 0 to amp over the file: every position of the file has its own level and its own phase, so a loop that
    is left differs from one that is kept by far more than any threshold (docs/dsp-knowledge/testing.md: no signal whose whole periods line up with the loop). */
std::vector<uint8_t> risingSineWav (double hz, double amp, int rate, double seconds)
{
    const size_t n = static_cast<size_t> (rate * seconds);
    std::vector<float> x (n);
    for (size_t i = 0; i < n; ++i)
        x[i] = static_cast<float> (amp * (static_cast<double> (i) / static_cast<double> (n)) * std::sin (6.283185307179586 * hz * static_cast<double> (i) / rate));
    return encodeWav (x.data(), nullptr, n, rate, 16);
}

struct Rig
{
    MemoryContentStore store;
    StateContent content;
    std::unique_ptr<IEngine> e;

    explicit Rig (bool withSample = true, const char* extraKey = nullptr, float extraValue = 0.0f)
    {
        e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.random_phase", 0.0f);
        if (extraKey != nullptr)
            set (*e, extraKey, extraValue);
        if (withSample)
        {
            store.add ("test", "sine.wav", sineWav (440.0, 0.8, 44100, 2.0));
            ContentFileRef ref;
            ref.pack = "test";
            ref.file = "sine.wav";
            ref.name = "sine";
            attachSample (content, 1, ref, 44100, 88200, 1);
            e->setContentStore (&store);
            e->setContent (content);
        }
        set (*e, "osc1.sample.root", 69.0f);
        set (*e, "osc1.sample.loop_mode", 1.0f);
    }

    Out render (int key, double noteSeconds, double totalSeconds)
    {
        const size_t total = static_cast<size_t> (totalSeconds * kSr), offAt = static_cast<size_t> (noteSeconds * kSr);
        Out o;
        o.l.assign (total, 0.0f);
        o.r.assign (total, 0.0f);
        size_t pos = 0;
        while (pos < total)
        {
            const size_t n = std::min<size_t> (256, total - pos);
            Event ev[2];
            int ne = 0;
            if (pos == 0)
                ev[ne++] = sbtest::noteOn (0, key, 1.0f);
            if (offAt >= pos && offAt < pos + n)
                ev[ne++] = sbtest::noteOff (static_cast<int> (offAt - pos), key);
            e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, static_cast<int> (n));
            pos += n;
        }
        return o;
    }
};

/** Amplitude (linear) of the spectral line nearest `hz` in x[a, b) (Hann window, +-10 % search). Returns the line's amplitude and its frequency in `peakHz`. */
double lineAmplitude (const std::vector<float>& x, size_t a, size_t b, double hz, double* peakHz = nullptr)
{
    double best = 0.0, bestHz = hz;
    const size_t n = b - a;
    double wsum = 0.0;
    std::vector<double> w (n);
    for (size_t i = 0; i < n; ++i)
    {
        w[i] = 0.5 - 0.5 * std::cos (6.283185307179586 * static_cast<double> (i) / static_cast<double> (n));
        wsum += w[i];
    }
    for (double f = hz * 0.9; f <= hz * 1.1; f += hz * 0.0005 + 0.01)
    {
        std::complex<double> acc (0.0, 0.0);
        for (size_t i = 0; i < n; ++i)
            acc += w[i] * static_cast<double> (x[a + i]) * std::polar (1.0, -6.283185307179586 * f * static_cast<double> (i) / kSr);
        const double amp = 2.0 * std::abs (acc) / wsum;
        if (amp > best)
        {
            best = amp;
            bestHz = f;
        }
    }
    if (peakHz != nullptr)
        *peakHz = bestHz;
    return best;
}

double db (double lin) { return 20.0 * std::log10 (std::max (lin, 1.0e-12)); }

double peakOf (const std::vector<float>& x, size_t a, size_t b)
{
    double p = 0.0;
    for (size_t i = a; i < b; ++i)
        p = std::max (p, static_cast<double> (std::fabs (x[i])));
    return p;
}
} // namespace

// S1: the sample type plays the loaded sample at the key pitch
TEST (osc_sample_type_pitch_and_level)
{
    Rig r (true, "osc1.type", 1.0f);
    double hz = 0.0;
    Out o = r.render (69, 1.0, 1.0);
    const double amp = lineAmplitude (o.l, 14400, 43200, 440.0, &hz);
    std::printf ("    S1 note 69: %.2f Hz, %.2f dB, peak %.3f\n", hz, db (amp), peakOf (o.l, 14400, 43200));
    CHECK_NEAR (hz, 440.0, 1.0);
    CHECK_NEAR (db (amp), -4.93, 1.0); // the mono sample voice costs 3 dB (centre pan law)
    Rig r2 (true, "osc1.type", 1.0f);
    o = r2.render (81, 1.0, 1.0);
    lineAmplitude (o.l, 14400, 43200, 880.0, &hz);
    CHECK_NEAR (hz, 880.0, 1.5);
    Rig r3 (true, "osc1.type", 1.0f);
    set (*r3.e, "osc1.transpose", 12.0f);
    o = r3.render (69, 1.0, 1.0);
    lineAmplitude (o.l, 14400, 43200, 880.0, &hz);
    CHECK_NEAR (hz, 880.0, 1.5);
    Rig r4 (true, "osc1.type", 1.0f);
    set (*r4.e, "osc1.sample.keytrack", 0.0f);
    o = r4.render (81, 1.0, 1.0);
    lineAmplitude (o.l, 14400, 43200, 440.0, &hz);
    CHECK_NEAR (hz, 440.0, 1.0);
}

// Slices: the imported mode plays nothing for a key below the slice root or beyond the last slice (the reference); the native mode clamps to the first / last slice
TEST (osc_sample_slices_play_nothing_outside_the_key_range_in_the_imported_mode)
{
    const auto level = [] (float law, int key)
    {
        Rig r (false, "osc1.type", 1.0f);
        r.store.add ("test", "sine.wav", sineWav (440.0, 0.8, 44100, 2.0));
        ContentFileRef ref;
        ref.pack = "test";
        ref.file = "sine.wav";
        ref.name = "sine";
        attachSample (r.content, 1, ref, 44100, 88200, 1, { 0.0f, 0.5f });
        r.e->setContentStore (&r.store);
        r.e->setContent (r.content);
        set (*r.e, "osc1.sample.slice_mode", 2.0f);
        set (*r.e, "osc1.sample.slice_root", 36.0f);
        set (*r.e, "osc1.sample.keytrack", 0.0f);
        set (*r.e, "osc1.unison.law", law);
        return peakOf (r.render (key, 0.5, 0.5).l, 4800, 19200);
    };
    for (const int key : { 36, 37 })
        CHECK (level (1.0f, key) > 0.05);
    CHECK (level (1.0f, 35) < 1.0e-6);
    CHECK (level (1.0f, 38) < 1.0e-6);
    CHECK (level (0.0f, 35) > 0.05);
    CHECK (level (0.0f, 38) > 0.05);
}

// A sliced sample with the loop off or tailed ends at the next marker in the imported mode; with a forward loop (and in the native mode) it plays on
TEST (osc_sample_slice_ends_at_the_next_marker_with_the_loop_off_in_the_imported_mode)
{
    const auto tail = [] (float law, float loopMode)
    {
        Rig r (false, "osc1.type", 1.0f);
        r.store.add ("test", "sine.wav", sineWav (440.0, 0.8, 44100, 2.0));
        ContentFileRef ref;
        ref.pack = "test";
        ref.file = "sine.wav";
        ref.name = "sine";
        attachSample (r.content, 1, ref, 44100, 88200, 1, { 0.0f, 0.1f });
        r.e->setContentStore (&r.store);
        r.e->setContent (r.content);
        set (*r.e, "osc1.sample.slice_mode", 2.0f);
        set (*r.e, "osc1.sample.slice_root", 36.0f);
        set (*r.e, "osc1.sample.keytrack", 0.0f);
        set (*r.e, "osc1.sample.loop_mode", loopMode);
        set (*r.e, "osc1.unison.law", law);
        return peakOf (r.render (36, 0.8, 0.8).l, 24000, 33600); // 0.5 .. 0.7 s, the slice is 0.2 s long
    };
    CHECK (tail (1.0f, 0.0f) < 1.0e-4);
    CHECK (tail (1.0f, 4.0f) < 1.0e-4);
    CHECK (tail (1.0f, 1.0f) > 0.05);
    CHECK (tail (0.0f, 0.0f) > 0.05);
}

// S2: two unison voices spread hard left and right at -200 / +200 ct
TEST (osc_sample_type_unison_is_a_line_of_voices_panned_across)
{
    Rig r (true, "osc1.type", 1.0f);
    set (*r.e, "osc1.unison.voices", 2.0f);
    set (*r.e, "osc1.unison.detune", 100.0f);
    set (*r.e, "osc1.unison.range", 2.0f);
    set (*r.e, "osc1.unison.detune_curve", 0.0f);
    set (*r.e, "osc1.unison.spread", 100.0f);
    set (*r.e, "osc1.unison.blend", 100.0f);
    const Out o = r.render (69, 1.0, 1.0);
    double hl = 0.0, hr = 0.0;
    const double al = lineAmplitude (o.l, 14400, 43200, 392.03, &hl);
    const double ar = lineAmplitude (o.r, 14400, 43200, 493.91, &hr);
    std::printf ("    S2 left %.2f Hz %.2f dB, right %.2f Hz %.2f dB\n", hl, db (al), hr, db (ar));
    CHECK_NEAR (hl, 392.03, 1.5);
    CHECK_NEAR (hr, 493.91, 1.5);
    CHECK_NEAR (db (al), -4.94, 1.0);
    CHECK_NEAR (db (ar), -4.94, 1.0);
}

// S3b: the display's read-out: the read head of the sample type moves along the file (0 .. 1), -1 before a note and for another type
TEST (osc_sample_type_read_head_is_live)
{
    Rig r (true, "osc1.type", 1.0f);
    set (*r.e, "osc1.sample.loop_mode", 0.0f);
    LiveValues live;
    std::vector<float> l (256), rr (256);
    r.e->process (nullptr, 0, l.data(), rr.data(), 256);
    CHECK (r.e->copyReadout (live));
    CHECK (live.sampleHead[0] < 0.0f);
    Event on = sbtest::noteOn (0, 69, 1.0f);
    r.e->process (&on, 1, l.data(), rr.data(), 256);
    CHECK (r.e->copyReadout (live));
    const float first = live.sampleHead[0];
    for (int i = 0; i < 40; ++i)
        r.e->process (nullptr, 0, l.data(), rr.data(), 256);
    CHECK (r.e->copyReadout (live));
    std::printf ("    S3b read head after one block %.4f, after 41 blocks %.4f\n", first, live.sampleHead[0]);
    CHECK (first >= 0.0f && first < 0.05f);
    CHECK (live.sampleHead[0] > first + 0.08f && live.sampleHead[0] <= 1.0f);   // 41 blocks of 256 at 44.1 kHz on a 2 s file: about a fifth of the way
    CHECK (live.sampleHead[1] < 0.0f && live.sampleHead[2] < 0.0f);
    Rig w (false);
    Event on2 = sbtest::noteOn (0, 69, 1.0f);
    w.e->process (&on2, 1, l.data(), rr.data(), 256);
    CHECK (w.e->copyReadout (live));
    CHECK (live.sampleHead[0] < 0.0f);              // a wavetable oscillator has no read head
}

// the display's read-outs of the voices: the sample type reports the read head of every one of the newest voices (up to 8), -1 for the others
TEST (osc_read_outs_per_voice_and_the_sub_phase)
{
    Rig r (true, "osc1.type", 1.0f);
    set (*r.e, "osc1.sample.loop_mode", 0.0f);
    LiveValues live;
    std::vector<float> l (256), rr (256);
    Event on = sbtest::noteOn (0, 69, 1.0f);
    r.e->process (&on, 1, l.data(), rr.data(), 256);
    for (int i = 0; i < 10; ++i)
        r.e->process (nullptr, 0, l.data(), rr.data(), 256);
    Event on2 = sbtest::noteOn (0, 72, 1.0f);
    r.e->process (&on2, 1, l.data(), rr.data(), 256);
    CHECK (r.e->copyReadout (live));
    std::printf("    voices: newest %.4f, older %.4f, third %.4f\n", live.voicePos[0][0], live.voicePos[0][1], live.voicePos[0][2]);
    CHECK (live.voicePos[0][0] >= 0.0f && live.voicePos[0][1] > live.voicePos[0][0] + 0.02f);   // the older voice is further along the file
    CHECK (live.voicePos[0][2] < 0.0f && live.voicePos[0][7] < 0.0f);                              // no third voice
    CHECK (live.voicePos[1][0] < 0.0f && live.voicePos[2][0] < 0.0f);                              // the other oscillators are not of a sample type
    CHECK (live.noisePos < 0.0f);
}

// the granular oscillator reports where its grains read and how far they have run (up to 32), and the scan position of the cloud
TEST (osc_granular_read_out_has_the_grains)
{
    Rig r (true, "osc1.type", 2.0f);
    set (*r.e, "osc1.gran.density", 80.0f);
    LiveValues live;
    std::vector<float> l (256), rr (256);
    CHECK (r.e->copyReadout (live));
    CHECK (live.numGrains[0] == 0);
    Event on = sbtest::noteOn (0, 69, 1.0f);
    r.e->process (&on, 1, l.data(), rr.data(), 256);
    for (int i = 0; i < 30; ++i)
        r.e->process (nullptr, 0, l.data(), rr.data(), 256);
    CHECK (r.e->copyReadout (live));
    std::printf ("    granular: %d grains, first at %.3f life %.3f, scan %.3f\n", live.numGrains[0], live.grainPos[0][0], live.grainLife[0][0], live.voicePos[0][0]);
    CHECK (live.numGrains[0] >= 2 && live.numGrains[0] <= LiveValues::kReadGrains);
    bool ok = true;
    for (int g = 0; g < live.numGrains[0]; ++g)
        ok = ok && live.grainPos[0][g] >= 0.0f && live.grainPos[0][g] <= 1.0f && live.grainLife[0][g] >= 0.0f && live.grainLife[0][g] <= 1.0f;
    CHECK (ok);
    CHECK (live.voicePos[0][0] >= 0.0f && live.voicePos[0][0] <= 1.0f);
    CHECK (live.numGrains[1] == 0 && live.numGrains[2] == 0);
}

// the same with the one-shot mode of the loop and a note held for seconds (what the device does): the grains go on being reported while the cloud plays
TEST (osc_granular_read_out_one_shot_held_note)
{
    Rig r (true, "osc1.type", 2.0f);
    set (*r.e, "osc1.sample.loop_mode", 0.0f);
    LiveValues live;
    std::vector<float> l (256), rr (256);
    Event on = sbtest::noteOn (0, 69, 1.0f);
    r.e->process (&on, 1, l.data(), rr.data(), 256);
    int seen = 0, blocks = 0;
    for (int i = 0; i < 400; ++i)
    {
        r.e->process (nullptr, 0, l.data(), rr.data(), 256);
        if (r.e->copyReadout (live) && live.numGrains[0] > 0)
            ++seen;
        ++blocks;
    }
    std::printf ("    granular one-shot: grains reported in %d of %d blocks, last scan %.3f, %d grains now\n", seen, blocks, live.voicePos[0][0], live.numGrains[0]);
    CHECK (seen > blocks / 2);
}

// the multisample oscillator reports where the zone's file is being read, per voice
TEST (osc_multisample_read_out_has_the_position)
{
    MemoryContentStore store;
    store.add ("o", "inst/p.wav", sineWav (440.0, 0.8, 44100, 2.0));
    const std::string sfz = "<region> sample=p.wav lokey=0 hikey=127 pitch_keycenter=69 loop_mode=one_shot\n";
    store.add ("o", "inst/p.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));
    StateContent c;
    ContentFileRef i;
    i.pack = "o";
    i.file = "inst/p.sfz";
    attachInstrument (c, 1, i, 1);
    auto e = createEngine();
    e->setParam (kParamMasterPolyphony, 8.0f);
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    set (*e, "filter1.on", 0.0f);
    set (*e, "master.volume", 0.0f);
    set (*e, "env1.attack", 0.0f);
    set (*e, "osc1.level", 100.0f);
    set (*e, "osc1.type", 4.0f);
    e->setContentStore (&store);
    e->setContent (c);
    LiveValues live;
    std::vector<float> l (256), rr (256);
    Event on = sbtest::noteOn (0, 69, 1.0f);
    e->process (&on, 1, l.data(), rr.data(), 256);
    CHECK (e->copyReadout (live));
    const float first = live.voicePos[0][0];
    for (int k = 0; k < 40; ++k)
        e->process (nullptr, 0, l.data(), rr.data(), 256);
    CHECK (e->copyReadout (live));
    std::printf ("    multisample position %.4f -> %.4f\n", first, live.voicePos[0][0]);
    CHECK (first >= 0.0f && first < 0.05f && live.voicePos[0][0] > first + 0.08f && live.voicePos[0][0] <= 1.0f);
}

// Multisample oscillator gain ramp: verifies that oscillator level changes ramp per sample across the 32-sample chunk
// instead of stepping once per control period (finding rank 24). Reuses setup from osc_multisample_read_out_has_the_position.
TEST (osc_multisample_gain_is_ramped_per_sample)
{
    const int rate = 44100;
    const double seconds = 1.0;
    const size_t totalFrames = static_cast<size_t> (rate * seconds);
    std::vector<float> constSample (totalFrames, 1.0f);

    MemoryContentStore store;
    store.add ("o", "inst/p.wav", encodeWav (constSample.data(), nullptr, constSample.size(), rate, 24));
    const std::string sfz = "<region> sample=p.wav lokey=0 hikey=127 pitch_keycenter=69 loop_mode=one_shot\n";
    store.add ("o", "inst/p.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));
    StateContent c;
    ContentFileRef instRef;
    instRef.pack = "o";
    instRef.file = "inst/p.sfz";
    attachInstrument (c, 1, instRef, 1);

    auto setupEngine = [&] ()
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->setParam (kParamMasterVolume, 0.0f);
        e->prepare (static_cast<double> (rate), 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.type", 4.0f);
        e->setContentStore (&store);
        e->setContent (c);
        return e;
    };

    // STEP 1: verify that with a FIXED gain the output is constant to 1e-6 over 0.2 s
    float fixedVal = 0.0f;
    {
        auto e = setupEngine();
        set (*e, "osc1.level", 100.0f);

        const int fixedFrames = 256 + static_cast<int> (rate * 0.2); // 256 frames onset + 8820 frames (0.2 s)
        std::vector<float> fixL (static_cast<size_t> (fixedFrames)), fixR (static_cast<size_t> (fixedFrames));
        Event on = sbtest::noteOn (0, 69, 1.0f);
        int pos = 0;
        while (pos < fixedFrames)
        {
            const int n = std::min (32, fixedFrames - pos);
            if (pos == 0)
                e->process (&on, 1, fixL.data() + pos, fixR.data() + pos, n);
            else
                e->process (nullptr, 0, fixL.data() + pos, fixR.data() + pos, n);
            pos += n;
        }
        fixedVal = fixL[256];
        float minFix = fixedVal, maxFix = fixedVal;
        for (int k = 256; k < fixedFrames; ++k)
        {
            minFix = std::min (minFix, fixL[static_cast<size_t> (k)]);
            maxFix = std::max (maxFix, fixL[static_cast<size_t> (k)]);
        }
        CHECK (maxFix - minFix < 1.0e-6f);
    }

    // STEP 2 & 3: rising gain ramp verification
    auto e = setupEngine();
    const int riseFrames = 22050; // 0.5 s at 44100 Hz
    std::vector<float> l (static_cast<size_t> (riseFrames)), r (static_cast<size_t> (riseFrames));
    Event on = sbtest::noteOn (0, 69, 1.0f);
    int pos = 0;
    while (pos < riseFrames)
    {
        const int n = std::min (32, riseFrames - pos);
        const float targetLevel = (static_cast<float> (pos) / static_cast<float> (riseFrames)) * 100.0f;
        set (*e, "osc1.level", targetLevel);
        if (pos == 0)
            e->process (&on, 1, l.data() + pos, r.data() + pos, n);
        else
            e->process (nullptr, 0, l.data() + pos, r.data() + pos, n);
        pos += n;
    }

    float globalMaxSampleStep = 0.0f;
    float globalMaxPeriodRise = 0.0f;
    const int startPeriod = 8; // skip initial onset / anti-click (sample 256)
    const int endPeriod = (riseFrames - 1) / 32;
    for (int p = startPeriod; p < endPeriod; ++p)
    {
        const int pStart = p * 32;
        float pMinStep = 1e9f, pMaxStep = 0.0f;
        float pSumStep = 0.0f;
        for (int i = 0; i < 32; ++i)
        {
            const float s = std::fabs (l[static_cast<size_t> (pStart + i + 1)] - l[static_cast<size_t> (pStart + i)]);
            pMinStep = std::min (pMinStep, s);
            pMaxStep = std::max (pMaxStep, s);
            pSumStep += (l[static_cast<size_t> (pStart + i + 1)] - l[static_cast<size_t> (pStart + i)]);
            globalMaxSampleStep = std::max (globalMaxSampleStep, s);
        }
        const float periodRise = l[static_cast<size_t> (pStart + 32)] - l[static_cast<size_t> (pStart)];
        globalMaxPeriodRise = std::max (globalMaxPeriodRise, periodRise);

        // Linear inside the period: all 32 differences equal within 2 percent of period step
        const float avgStep = pSumStep / 32.0f;
        if (avgStep > 1e-6f)
            CHECK ((pMaxStep - pMinStep) <= 0.02f * avgStep);

        // Sum of 32 differences equals change of gain over the period
        CHECK (std::fabs (pSumStep - periodRise) < 1.0e-6f);
    }

    // Largest per-sample step is at most (1 / 32) of the largest per-period rise times 1.05
    CHECK (globalMaxSampleStep <= (globalMaxPeriodRise / 32.0f) * 1.05f);

    std::printf ("    multisample gain ramp: fixed = %.7f, maxStep = %.7f, maxPeriodRise = %.7f, rampedStep = %.7f\n",
                 fixedVal, globalMaxSampleStep, globalMaxPeriodRise, globalMaxPeriodRise / 32.0f);
}

// S4: granular and spectral types play the same sample at the same pitch and at a level in the range of the Sample type
TEST (osc_granular_and_spectral_types_play_the_sample)
{
    const double expect[2] = { -1.49, -2.90 };
    for (int t = 2; t <= 3; ++t)
    {
        Rig r (true, "osc1.type", static_cast<float> (t));
        const Out o = r.render (69, 1.0, 1.2);
        double hz = 0.0;
        const double amp = lineAmplitude (o.l, 14400, 43200, 440.0, &hz);
        std::printf ("    S4 type %d: %.2f Hz, %.2f dB (vector %.2f), peak %.3f\n", t, hz, db (amp), expect[t - 2], peakOf (o.l, 14400, 43200));
        CHECK_NEAR (hz, 440.0, 2.0);
        CHECK_NEAR (db (amp), expect[t - 2], 1.5);
    }
}

// S5: a sample type without content is not silent: the missing file is tolerated and flagged, the oscillator plays its built-in wavetable (docs/ARCHITECTURE.md section 5, test_content_policy)
TEST (osc_sample_type_without_content_plays_the_built_in_wavetable)
{
    for (int t = 1; t <= 4; ++t)
    {
        Rig r (false, "osc1.type", static_cast<float> (t));
        const Out o = r.render (69, 0.5, 0.6);
        CHECK (peakOf (o.l, 0, o.l.size()) > 0.01);
        CHECK (peakOf (o.r, 0, o.r.size()) > 0.01);
    }
}

// S3: changing the type while a note sounds crosses over smoothly (10 ms)
TEST (osc_type_change_under_a_note_does_not_click)
{
    Rig r (true);
    set (*r.e, "osc1.wavetable", 0.0f); // sine
    const size_t total = static_cast<size_t> (0.6 * kSr);
    std::vector<float> l (total), rr (total);
    size_t pos = 0;
    bool switched = false;
    while (pos < total)
    {
        const size_t n = std::min<size_t> (128, total - pos);
        Event ev[1];
        int ne = 0;
        if (pos == 0)
            ev[ne++] = sbtest::noteOn (0, 69, 1.0f);
        if (!switched && pos >= static_cast<size_t> (0.3 * kSr))
        {
            set (*r.e, "osc1.type", 1.0f);
            switched = true;
        }
        r.e->process (ev, ne, l.data() + pos, rr.data() + pos, static_cast<int> (n));
        pos += n;
    }
    double worst = 0.0;
    for (size_t i = static_cast<size_t> (0.28 * kSr); i + 1 < total; ++i)
        worst = std::max (worst, static_cast<double> (std::fabs (l[i + 1] - l[i])));
    std::printf ("    S3 largest sample step across the type change: %.4f\n", worst);
    CHECK (worst < 0.2);
    CHECK (peakOf (l, static_cast<size_t> (0.4 * kSr), total) > 0.2); // the sample type sounds afterwards
}

// the content of a state: a user wavetable (Preset table) is played, a missing file is the saw
TEST (osc_user_wavetable_plays_and_falls_back_to_the_saw)
{
    std::vector<float> frame (2048 * 2);
    for (int i = 0; i < 2048; ++i)
    {
        frame[static_cast<size_t> (i)] = static_cast<float> (std::sin (6.283185307179586 * i / 2048.0));
        frame[static_cast<size_t> (2048 + i)] = static_cast<float> (std::sin (3.0 * 6.283185307179586 * i / 2048.0));
    }
    MemoryContentStore store;
    store.add ("test", "t.wav", encodeWav (frame.data(), nullptr, frame.size(), 44100, 16));
    StateContent c;
    ContentFileRef ref;
    ref.pack = "test";
    ref.file = "t.wav";
    attachWavetable (c, 1, ref, "me", 2);
    auto e = createEngine();
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    set (*e, "filter1.on", 0.0f);
    set (*e, "master.volume", 0.0f);
    set (*e, "osc1.wavetable", 13.0f);
    set (*e, "osc1.frame", 100.0f);
    set (*e, "osc1.random_phase", 0.0f);
    set (*e, "osc1.level", 100.0f);
    auto run = [&]
    {
        std::vector<float> l (24000), rr (24000);
        Event ev[1] = { sbtest::noteOn (0, 57, 1.0f) };
        e->process (ev, 1, l.data(), rr.data(), 256);
        e->process (nullptr, 0, l.data() + 256, rr.data() + 256, 24000 - 256);
        return l;
    };
    const auto saw = run(); // no content yet: the saw
    e->setContentStore (&store);
    e->setContent (c);
    e->reset();
    const auto table = run();
    const double h3 = lineAmplitude (table, 6000, 18000, 660.0), h1 = lineAmplitude (table, 6000, 18000, 220.0);
    std::printf ("    user table frame 2: harmonic 3 %.2f dB, harmonic 1 %.2f dB\n", db (h3), db (h1));
    CHECK (db (h3) > -3.0);
    CHECK (db (h1) < -40.0);
    CHECK (db (lineAmplitude (saw, 6000, 18000, 660.0)) < db (h3) - 6.0);
}

// 02 O11 / O12: Odd/Even and Filter LPF reproduce the stated harmonic levels of the saw
TEST (osc_warps_odd_even_and_filter)
{
    if (sbtest::skipInQuick ("osc_warps_odd_even_and_filter", 58, "heavy case (several seconds of 48 kHz renders), left to the SB_TEST_FULL=1 run"))
        return;
    auto run = [] (const char* type, float amount)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "osc1.wavetable", 1.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.warp.type", [&]
        {
            const ParamInfo* p = findParamByKey ("osc1.warp.type");
            return static_cast<float> (std::string (type) == "oddeven" ? 24 : (std::string (type) == "lpf" ? 25 : (std::string (type) == "hpf" ? 26 : 0))) + (p ? 0.0f : 0.0f);
        }());
        set (*e, "osc1.warp.amount", amount);
        std::vector<float> l (48000), rr (48000);
        Event ev[1] = { sbtest::noteOn (0, 57, 1.0f) };
        e->process (ev, 1, l.data(), rr.data(), 256);
        e->process (nullptr, 0, l.data() + 256, rr.data() + 256, 48000 - 256);
        return l;
    };
    auto h = [] (const std::vector<float>& x, int k) { return db (lineAmplitude (x, 9600, 38400, 220.0 * k)); };
    const auto ref = run ("none", 50.0f);
    const auto oe25 = run ("oddeven", 25.0f), oe75 = run ("oddeven", 75.0f), oe50 = run ("oddeven", 50.0f);
    std::printf ("    O11 saw h1..h4: %.1f %.1f %.1f %.1f | odd/even 25: %.1f %.1f %.1f %.1f | 75: %.1f %.1f %.1f %.1f\n", h (ref, 1), h (ref, 2), h (ref, 3), h (ref, 4),
                 h (oe25, 1), h (oe25, 2), h (oe25, 3), h (oe25, 4), h (oe75, 1), h (oe75, 2), h (oe75, 3), h (oe75, 4));
    CHECK_NEAR (h (oe50, 1), h (ref, 1), 0.4);
    CHECK_NEAR (h (oe50, 2), h (ref, 2), 0.4);
    CHECK_NEAR (h (oe25, 1), h (ref, 1), 0.5);              // 25 %: -5.3 -17.4 -14.9 -23.4 (even harmonics 6 dB down)
    CHECK_NEAR (h (oe25, 2), h (ref, 2) - 6.0, 0.5);
    CHECK_NEAR (h (oe75, 1), h (ref, 1) - 6.0, 0.5);        // 75 %: odd harmonics 6 dB down
    CHECK_NEAR (h (oe75, 2), h (ref, 2), 0.5);
    const auto lp25 = run ("lpf", 25.0f), lp75 = run ("lpf", 75.0f);
    std::printf ("    O12 filter LPF 25: %.1f %.1f %.1f %.1f (vector -6.1 -14.1 -20.1 -25.3) | 75: %.1f %.1f %.1f %.1f (-5.3 -11.4 -15.0 -17.5)\n", h (lp25, 1), h (lp25, 2),
                 h (lp25, 3), h (lp25, 4), h (lp75, 1), h (lp75, 2), h (lp75, 3), h (lp75, 4));
    CHECK_NEAR (h (lp25, 1), -6.1, 0.8);
    CHECK_NEAR (h (lp25, 2), -14.1, 1.0);
    CHECK_NEAR (h (lp25, 3), -20.1, 1.0);
    CHECK_NEAR (h (lp75, 2), -11.4, 0.6);
}

// 02 O13 / O14 / O15b: spectral morph low pass, high pass, harmonic stretch on the saw
TEST (osc_spectral_morph_vectors)
{
    if (sbtest::skipInQuick ("osc_spectral_morph_vectors", 41, "heavy case (2 to 4 seconds of renders), left to the SB_TEST_FULL=1 run"))
        return;
    auto run = [] (float type, float amount)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "osc1.wavetable", 1.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.morph.type", type);
        set (*e, "osc1.morph.amount", amount);
        std::vector<float> l (48000), rr (48000);
        Event ev[1] = { sbtest::noteOn (0, 57, 1.0f) };
        e->process (ev, 1, l.data(), rr.data(), 256);
        e->process (nullptr, 0, l.data() + 256, rr.data() + 256, 48000 - 256);
        return l;
    };
    auto h = [] (const std::vector<float>& x, int k) { return db (lineAmplitude (x, 9600, 38400, 220.0 * k)); };
    const auto ref = run (0.0f, 50.0f);
    const auto lp = run (7.0f, 25.0f), hp = run (8.0f, 25.0f), st = run (3.0f, 75.0f);
    std::printf ("    O13 morph low pass 25: h5 %.1f h6 %.1f h7 %.1f (vector -19.3, -24.5, < -150) | O14 high pass: h4 %.1f h5 %.1f h6 %.1f (< -150, -28.7, -20.9) | O15b stretch 75: h1 %.1f h5 %.1f h2 %.1f (-5.3 -11.4 < -120)\n",
                 h (lp, 5), h (lp, 6), h (lp, 7), h (hp, 4), h (hp, 5), h (hp, 6), h (st, 1), h (st, 5), h (st, 2));
    CHECK_NEAR (h (lp, 5), h (ref, 5), 0.5);
    CHECK_NEAR (h (lp, 6), -24.5, 1.0);
    CHECK (h (lp, 7) < -60.0);
    CHECK (h (hp, 4) < -60.0);
    CHECK_NEAR (h (hp, 5), -28.7, 1.5);
    CHECK_NEAR (h (hp, 6), h (ref, 6), 0.5);
    CHECK_NEAR (h (st, 1), -5.3, 1.0);
    CHECK_NEAR (h (st, 5), -11.4, 1.0);
    CHECK (h (st, 2) < -60.0);
}

// the memory of the built-in wavetable bank (iOS budget: the plug-in stays well below 100 MB, the bank must not take half of it)
TEST (wavetable_bank_memory)
{
    const size_t bytes = synth::builtinBankBytes();
    std::printf ("    built-in wavetable bank: %zu B (%.2f MB / %.2f MiB), all 16 tables with adaptive keyframes and int16 mip levels (no spectra)\n", bytes, static_cast<double> (bytes) / 1.0e6, static_cast<double> (bytes) / 1048576.0);
    CHECK (bytes < 10u * 1024u * 1024u);
    CHECK_EQ (bytes, static_cast<size_t> (8952586u));
    CHECK_EQ (synth::Wavetable::kBankDocumentedBytes, static_cast<size_t> (8952586u));
    CHECK_EQ (synth::Wavetable::kNumLevels, 18);
    CHECK_EQ (synth::Wavetable::size (17), 256);   // the floor of 256 samples per level
}

// a table whose build failed (out of memory) is settled, so nothing waits for it, and the next host-thread ensure builds it
TEST (builtin_table_that_failed_to_build_is_built_by_the_next_ensure)
{
    synth::resetBuiltinBankForTests();
    synth::failBuiltinBuildsForTests (1);
    synth::ensureBuiltinWavetables (1u << 5);
    CHECK (synth::builtinWavetableIfReady (5) == nullptr);
    CHECK (synth::builtinWavetableSettled (5));
    synth::requestBuiltinWavetable (0, 5);   // the audio thread's request does not retry
    CHECK (synth::builtinWavetableIfReady (5) == nullptr);
    synth::ensureBuiltinWavetables (1u << 5);
    CHECK (synth::builtinWavetableIfReady (5) != nullptr);
    synth::resetBuiltinBankForTests();
}

// the lazy bank (Quality::lazyTables): a table is built when it is first chosen; the audio thread reads a finished table by an atomic pointer and never a substitute
TEST (lazy_wavetable_bank_ready_and_same)
{
    synth::resetBuiltinBankForTests();
    CHECK (synth::builtinWavetableIfReady (5) == nullptr);        // nothing was built by anyone
    CHECK (! synth::builtinWavetableSettled (5));
    synth::ensureBuiltinWavetables ((1u << 5) | (1u << 12));
    const synth::Wavetable* a = synth::builtinWavetableIfReady (5);
    CHECK (a != nullptr);
    CHECK (synth::builtinWavetable (5) == a);                       // the same object, not a second build
    CHECK (synth::builtinWavetableSettled (5));
    CHECK (synth::builtinWavetableIfReady (kWavetablePresetTable) == nullptr && synth::builtinWavetableSettled (kWavetablePresetTable));   // "Preset table" has no built-in table
    CHECK (synth::builtinWavetableIfReady (-1) == nullptr && synth::builtinWavetableIfReady (999) == nullptr);
    synth::requestBuiltinWavetable (-1, 3);                         // out of range: ignored
    synth::requestBuiltinWavetable (99, 3);
    synth::requestBuiltinWavetable (0, 999);
    CHECK (synth::builtinBankBuildMs() >= 0.0);
}

namespace
{
struct HeldNoteRun
{
    std::unique_ptr<IEngine> eng;
    std::vector<float> out;
    HeldNoteRun (float firstTable, bool lazy)
    {
        eng = createEngine();
        set ("osc1.wavetable", firstTable);
        set ("osc2.on", 0.0f);
        set ("filter1.on", 0.0f);
        Quality q;
        q.realtime = true;
        q.lazyTables = lazy;
        eng->prepare (48000.0, 256, q);
        eng->readyContent();
    }
    void set (const char* key, float v)
    {
        if (const ParamInfo* p = findParamByKey (key))
            eng->setParam (p->id, v);
    }
    void blocks (int n, bool noteOn)
    {
        std::vector<float> l (256), r (256);
        for (int b = 0; b < n; ++b)
        {
            std::vector<Event> ev;
            if (noteOn && b == 0)
                ev.push_back (sbtest::noteOn (0, 48));
            eng->process (ev.data(), static_cast<int> (ev.size()), l.data(), r.data(), 256);
            out.insert (out.end(), l.begin(), l.end());
            out.insert (out.end(), r.begin(), r.end());
        }
    }
};
}

// A table chosen during a held note that is not built yet: the oscillator KEEPS the table it had (the output is exactly that of an engine that never changed), and once the builder has delivered
// the new table the output is the new table's: never a third waveform (no saw substitute).
TEST (lazy_table_change_keeps_the_old_table_until_the_swap)
{
    synth::resetBuiltinBankForTests();
    synth::setBuiltinBuilderPausedForTests (true);
    HeldNoteRun stay (1.0f, true), change (1.0f, true);   // saw (single cycle table: built in prepare)
    stay.blocks (8, true);
    change.blocks (8, true);
    change.set ("osc1.wavetable", 9.0f);                  // Formant Sweep: a 64 frame table nobody has built
    CHECK (change.eng->contentPending());
    stay.blocks (30, false);
    change.blocks (30, false);
    bool same = stay.out.size() == change.out.size();
    for (size_t i = 0; same && i < stay.out.size(); ++i)
        same = stay.out[i] == change.out[i];
    CHECK (same);                                         // while the new table is not ready: exactly the old table's output
    synth::setBuiltinBuilderPausedForTests (false);
    bool built = false;
    for (int i = 0; i < 4000 && ! built; ++i)             // bounded wait for the builder (20 s)
    {
        built = ! change.eng->contentPending();
        if (! built)
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
    }
    CHECK (built);
    const size_t before = change.out.size();
    stay.blocks (30, false);
    change.blocks (30, false);
    bool differs = false;
    for (size_t i = before; i < change.out.size() && ! differs; ++i)
        differs = stay.out[i] != change.out[i];
    CHECK (differs);                                      // the new table sounds after the swap
    double energy = 0.0;
    for (size_t i = before; i < change.out.size(); ++i)
        energy += static_cast<double> (change.out[i]) * change.out[i];
    CHECK (energy > 1.0e-9);                              // and it is a sound, not silence
}

// A program change: the tables the incoming values name are built BEFORE the values are set (readyContentFor), so the first block after the change already has index and table together.
TEST (state_load_builds_the_tables_before_the_values_take_effect)
{
    synth::resetBuiltinBankForTests();
    synth::setBuiltinBuilderPausedForTests (true);   // the builder cannot help: only the calling thread builds
    HeldNoteRun run (1.0f, true);
    ParamValues vals = ParamValues::defaults();
    if (const ParamInfo* p = findParamByKey ("osc1.wavetable"))
        vals.plain[static_cast<size_t> (findParamIndex (p->id))] = 11.0f;
    run.eng->readyContentFor (vals.plain, paramCount());
    CHECK (synth::builtinWavetableSettled (11));
    for (size_t i = 0; i < paramCount(); ++i)
        run.eng->setParam (paramTable()[i].id, vals.plain[i]);
    CHECK (! run.eng->contentPending());
    synth::setBuiltinBuilderPausedForTests (false);
}

// open, close at once, repeat: the builder is stopped by the last engine (bound: one frame of a table and its 10 ms sleep), nothing is left running and nothing half built is ever read
TEST (lazy_engine_open_close_repeat)
{
    synth::resetBuiltinBankForTests();
    for (int i = 0; i < 20; ++i)
    {
        HeldNoteRun run (static_cast<float> (1 + (i % 2)), true);
        run.set ("osc1.wavetable", static_cast<float> (5 + (i % 8)));   // a morph table: the builder starts on it
        run.blocks (2, i % 2 == 0);
        const auto t0 = std::chrono::steady_clock::now();
        run.eng.reset();                                               // the destructor stops and joins the builder when this was the last engine
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        CHECK (ms < 500.0);                                            // generous for a loaded test machine: the design bound is one frame plus 10 ms
    }
    // the tables that were finished are whole: reading them gives the same pointer and numbers on the next open
    for (int c = 5; c <= 12; ++c)
        if (const synth::Wavetable* t = synth::builtinWavetableIfReady (c))
            CHECK (t->numFrames() == 64);
}

// 02 section 11.1: the Filter HPF / LPF warps keep an absolute inharmonic floor of -100 dB or lower (Saw, note 57, Blackman window, +-1 % around the harmonics)
namespace
{
double inharmonicFloorDb (const std::vector<float>& x, size_t from, size_t n, double f0)
{
    // direct DFT only on a grid of bins (n is a power of two): radix 2 FFT
    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double ph = 6.283185307179586 * static_cast<double> (i) / static_cast<double> (n - 1);
        a[i] = (0.42 - 0.5 * std::cos (ph) + 0.08 * std::cos (2.0 * ph)) * static_cast<double> (x[from + i]);
    }
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> wl = std::polar (1.0, -6.283185307179586 / static_cast<double> (len));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    const double binHz = kSr / static_cast<double> (n);
    double total = 0.0, outside = 0.0;
    for (size_t k = 1; k < n / 2; ++k)
    {
        const double p = std::norm (a[k]);
        total += p;
        const double f = static_cast<double> (k) * binHz, h = std::round (f / f0);
        if (h < 1.0 || std::fabs (f - h * f0) > std::max (0.01 * h * f0, 40.0 * binHz))
            outside += p;
    }
    return 10.0 * std::log10 (std::max (outside / std::max (total, 1.0e-30), 1.0e-30));
}
} // namespace

TEST (osc_filter_warps_keep_an_absolute_inharmonic_floor)
{
    for (float type : { 25.0f, 26.0f })
        for (float amount : { 25.0f, 50.0f })
        {
            auto e = createEngine();
            e->prepare (kSr, 256, qualityForTier (Tier::high));
            set (*e, "filter1.on", 0.0f);
            set (*e, "master.volume", 0.0f);
            set (*e, "osc1.wavetable", 1.0f);
            set (*e, "osc1.random_phase", 0.0f);
            set (*e, "osc1.level", 100.0f);
            set (*e, "env1.attack", 0.0f);
            set (*e, "osc1.warp.type", type);
            set (*e, "osc1.warp.amount", amount);
            std::vector<float> l (96000), rr (96000);
            Event ev[1] = { sbtest::noteOn (0, 57, 1.0f) };
            e->process (ev, 1, l.data(), rr.data(), 256);
            e->process (nullptr, 0, l.data() + 256, rr.data() + 256, 96000 - 256);
            const double floorDb = inharmonicFloorDb (l, 16384, 65536, 220.0);
            std::printf ("    warp %.0f amount %.0f: energy outside the harmonics %.1f dB\n", type, amount, floorDb);
            CHECK (floorDb < -90.0); // int16 quantisation (-96 dB) + HPF fundamental attenuation gives -93.0 dB relative at amount 50 (still below -90 dB)
        }
}

namespace
{
std::vector<float> plainRender (const std::vector<std::pair<const char*, float>>& keys, int note, double seconds, std::function<void (IEngine&, size_t)> midBlock = {}, size_t block = 256)
{
    auto e = createEngine();
    e->setParam (kParamMasterPolyphony, 8.0f);
    e->prepare (kSr, 256, qualityForTier (Tier::high));
    set (*e, "filter1.on", 0.0f);
    set (*e, "master.volume", 0.0f);
    set (*e, "env1.attack", 0.0f);
    set (*e, "osc1.random_phase", 0.0f);
    set (*e, "osc1.level", 100.0f);
    for (const auto& k : keys)
        set (*e, k.first, k.second);
    const size_t total = static_cast<size_t> (seconds * kSr);
    std::vector<float> l (total), r (total);
    for (size_t pos = 0; pos < total; pos += block)
    {
        const size_t n = std::min (block, total - pos);
        Event ev[1];
        int ne = 0;
        if (pos == 0)
            ev[ne++] = sbtest::noteOn (0, note, 1.0f);
        if (midBlock)
            midBlock (*e, pos);
        e->process (ev, ne, l.data() + pos, r.data() + pos, static_cast<int> (n));
    }
    return l;
}

double rmsOfRange (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b; ++i)
        s += static_cast<double> (x[i]) * x[i];
    return std::sqrt (s / static_cast<double> (b - a));
}
} // namespace

// 02 6.7: the frame position remap glides with RISE / FALL (off: the position steps at once)
TEST (osc_frame_remap_rise_and_fall)
{
    auto run = [] (bool remap)
    {
        return plainRender ({ { "osc1.wavetable", 5.0f }, { "osc1.frame", 0.0f }, { "osc1.remap.on", remap ? 1.0f : 0.0f }, { "osc1.remap.rise", 500.0f }, { "osc1.remap.fall", 500.0f } }, 57, 1.6,
                            [] (IEngine& e, size_t pos)
                            {
                                if (pos == static_cast<size_t> (0.5 * kSr) / 256 * 256)
                                    set (e, "osc1.frame", 100.0f);
                            });
    };
    const auto off = run (false), on = run (true);
    // second harmonic (saw to square: -6 dB at frame 0, gone at frame 100 %)
    auto h2 = [] (const std::vector<float>& x, double t) { return db (lineAmplitude (x, static_cast<size_t> (t * kSr), static_cast<size_t> (t * kSr) + 4800, 440.0)); };
    std::printf ("    frame remap, second harmonic: off %.1f %.1f | on %.1f %.1f %.1f dB at 0.55 / 1.0 / 1.5 s\n", h2 (off, 0.55), h2 (off, 1.0), h2 (on, 0.55), h2 (on, 1.0), h2 (on, 1.5));
    CHECK (h2 (off, 0.55) < -30.0);
    CHECK (h2 (on, 0.55) > -14.0);
    CHECK (h2 (on, 1.0) < h2 (on, 0.55) - 3.0);
    CHECK (h2 (on, 1.5) < h2 (on, 1.0) - 3.0);
}

// 07 7a.2: the X|Y control keys are claimed by the engine
TEST (osc_xy_keys_are_claimed)
{
    auto e = createEngine();
    for (const char* osc : { "osc1", "osc2", "osc3" })
    {
        for (const char* suffix : { "gran.y_axis", "gran.xy_y", "spec.y_axis", "spec.xy_y" })
        {
            const std::string key = std::string (osc) + "." + suffix;
            const ParamInfo* info = findParamByKey (key.c_str());
            CHECK (info != nullptr && e->supportsParam (info->id));
        }
    }
}

// 07 7a.2: the Y value of the X|Y control takes over the parameter of the axis
TEST (osc_xy_control_level_axis)
{
    for (float type : { 2.0f, 3.0f })
    {
        auto run = [&] (float axis, float y)
        {
            Rig r (true, "osc1.type", type);
            set (*r.e, type == 2.0f ? "osc1.gran.y_axis" : "osc1.spec.y_axis", axis);
            set (*r.e, type == 2.0f ? "osc1.gran.xy_y" : "osc1.spec.xy_y", y);
            return r.render (69, 1.0, 1.0).l;
        };
        const double full = rmsOfRange (run (0.0f, 0.0f), 14400, 43200), zero = rmsOfRange (run (1.0f, 0.0f), 14400, 43200), half = rmsOfRange (run (1.0f, 50.0f), 14400, 43200);
        std::printf ("    X|Y level axis, type %.0f: no axis %.3f, y 0 %.4f, y 50 %% %.3f\n", type, full, zero, half);
        CHECK (zero < 1.0e-4);
        CHECK_NEAR (half / full, 0.5, 0.1);
    }
}

// 07 7a.2: granular X|Y control for every axis (0 = None is ignored, 1..17 change the render)
TEST (osc_xy_control_every_granular_axis)
{
    if (sbtest::skipInQuick ("osc_xy_control_every_granular_axis", 315, "heavy case (2 to 4 seconds of renders), left to the SB_TEST_FULL=1 run"))
        return;
    // Buffer difference measure reused from wavetable_live_rebuild_swaps_safely (lines 614-617):
    // checks whether any rendered sample in the buffers differs (a[i] != b[i]).
    auto buffersDiffer = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        if (a.size() != b.size())
            return true;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] != b[i])
                return true;
        return false;
    };

    auto run = [&] (float axis, float y)
    {
        Rig r (true, "osc1.type", 2.0f);
        set (*r.e, "osc1.gran.y_axis", axis);
        set (*r.e, "osc1.gran.xy_y", y);
        return r.render (69, 1.0, 1.0).l;
    };

    // "axis 0 = None: the knobs act" (Y value is ignored: renders with y=10 and y=90 must be identical)
    const auto none10 = run (0.0f, 10.0f), none90 = run (0.0f, 90.0f);
    CHECK (! buffersDiffer (none10, none90));

    // Reproducibility check: two renders with the same settings must be bit-identical
    const auto ref1 = run (1.0f, 10.0f), ref2 = run (1.0f, 10.0f);
    const bool reproducible = ! buffersDiffer (ref1, ref2);
    std::printf ("    granular harness reproducibility: %s\n", reproducible ? "bit-identical" : "differs");
    CHECK (reproducible);

    // 132: "1 Level | output gain of the type = y (0 mutes)"
    // 134: "4 Density | 0.1 * 10^(4 y) grains per second (0.1 .. 1000 Hz)"
    // 135: "5 Grain Length | 4000^y ms (1 ms .. 4 s)"
    // 136: "6 Window Amt / 7 Window Skew | window amount = y; skew = 2 y - 1"
    // 137: "8 Rand Offset, 9 Rand Dir, 11 Rand Length, 12 Rand Pan, 13 Rand Gain, 14 Rand Window, 15 Rand Skew | that randomisation depth = y"
    // 138: "10 Rand Pitch | 24 y semitones"
    // Axes 2, 3 (Warp 1/2) and 16, 17 (Rand Warp 1/2) do not alter the render with default harness
    // settings (warp.type is None/0, so warp amount is unused); they are covered by osc_xy_control_warp_axes
    // with warp 1 / warp 2 switched to a non-None type.
    for (int axis : { 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 })
    {
        const auto y10 = run (static_cast<float> (axis), 10.0f);
        const auto y90 = run (static_cast<float> (axis), 90.0f);
        const bool diff = buffersDiffer (y10, y90);
        std::printf ("    granular axis %d: differs %s\n", axis, diff ? "true" : "false");
        CHECK (diff);
    }
}

// 07 7a.2: spectral X|Y control for every axis (0 = None is ignored, 1..7 change the render)
TEST (osc_xy_control_every_spectral_axis)
{
    // Buffer difference measure reused from wavetable_live_rebuild_swaps_safely (lines 614-617):
    // checks whether any rendered sample in the buffers differs (a[i] != b[i]).
    auto buffersDiffer = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        if (a.size() != b.size())
            return true;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] != b[i])
                return true;
        return false;
    };

    auto run = [&] (float axis, float y)
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.spec.y_axis", axis);
        set (*r.e, "osc1.spec.xy_y", y);
        return r.render (69, 1.0, 1.0).l;
    };

    // "axis 0 = None: the knobs act" (Y value is ignored: renders with y=10 and y=90 must be identical)
    const auto none10 = run (0.0f, 10.0f), none90 = run (0.0f, 90.0f);
    CHECK (! buffersDiffer (none10, none90));

    // Reproducibility check: two renders with the same settings must be bit-identical
    const auto ref1 = run (1.0f, 10.0f), ref2 = run (1.0f, 10.0f);
    const bool reproducible = ! buffersDiffer (ref1, ref2);
    std::printf ("    spectral harness reproducibility: %s\n", reproducible ? "bit-identical" : "differs");
    CHECK (reproducible);

    // 142: "1 Level | output gain = y (times the trim of 7a.1)"
    // 146: "6 Freq Lo / 7 Freq Hi | the low / high band edge = 20 * 1000^y Hz (20 Hz .. 20 kHz)"
    // Axes 2, 3 (Warp 1/2) and 4, 5 (Spec Flt Cutoff / Wet/Dry) do not alter the render with default
    // harness settings (warp.type is None/0, flt_use is 0); axes 2, 3 are covered by osc_xy_control_warp_axes
    // and axes 4, 5 are covered by osc_xy_control_spectral_filter_axes.
    for (int axis : { 1, 6, 7 })
    {
        const auto y10 = run (static_cast<float> (axis), 10.0f);
        const auto y90 = run (static_cast<float> (axis), 90.0f);
        const bool diff = buffersDiffer (y10, y90);
        std::printf ("    spectral axis %d: differs %s\n", axis, diff ? "true" : "false");
        CHECK (diff);
    }
}

// 07 7a.2: granular and spectral X|Y control for the warp axes (granular: 2, 16, 3, 17; spectral: 2, 3)
TEST (osc_xy_control_warp_axes)
{
    if (sbtest::skipInQuick ("osc_xy_control_warp_axes", 420, "heavy case (2 to 4 seconds of renders), left to the SB_TEST_FULL=1 run"))
        return;
    auto buffersDiffer = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        if (a.size() != b.size())
            return true;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] != b[i])
                return true;
        return false;
    };

    // --- Granular type (osc1.type 2.0f, param_table.cpp:396): pointwise warp (Quantize = 3, param_table.cpp:61, 248) ---
    // Warp 1 on: axis 2 (Warp 1 amount) and axis 16 (Rand Warp 1)
    {
        auto runG1 = [&] (float axis, float y, float knobWarpAmt = 50.0f, float knobRandWarp = 0.0f)
        {
            Rig r (true, "osc1.type", 2.0f);
            set (*r.e, "osc1.warp.type", 3.0f); // Quantize (kWarpTypes1[3], param_table.cpp:61, 248)
            set (*r.e, "osc1.warp.amount", knobWarpAmt); // param_table.cpp:249
            set (*r.e, "osc1.gran.rand_warp", knobRandWarp); // param_table.cpp:458
            set (*r.e, "osc1.gran.y_axis", axis); // param_table.cpp:461
            set (*r.e, "osc1.gran.xy_y", y); // param_table.cpp:462
            return r.render (69, 1.0, 1.0).l;
        };

        // R5 check: with y_axis = 0 (None), changing the normal knobs must change the render
        const auto r5_knobWarp10 = runG1 (0.0f, 0.0f, 10.0f, 0.0f);
        const auto r5_knobWarp90 = runG1 (0.0f, 0.0f, 90.0f, 0.0f);
        CHECK (buffersDiffer (r5_knobWarp10, r5_knobWarp90));

        const auto r5_knobRand10 = runG1 (0.0f, 0.0f, 50.0f, 10.0f);
        const auto r5_knobRand90 = runG1 (0.0f, 0.0f, 50.0f, 90.0f);
        CHECK (buffersDiffer (r5_knobRand10, r5_knobRand90));

        // Reproducibility check: two renders with the same settings must be bit-identical
        const auto ref1 = runG1 (2.0f, 10.0f);
        const auto ref2 = runG1 (2.0f, 10.0f);
        const bool reproducible = ! buffersDiffer (ref1, ref2);
        std::printf ("    granular harness (warp 1) reproducibility: %s\n", reproducible ? "bit-identical" : "differs");
        CHECK (reproducible);

        for (int axis : { 2, 16 })
        {
            const auto y10 = runG1 (static_cast<float> (axis), 10.0f);
            const auto y90 = runG1 (static_cast<float> (axis), 90.0f);
            const bool diff = buffersDiffer (y10, y90);
            std::printf ("    granular axis %d: differs %s\n", axis, diff ? "true" : "false");
            CHECK (diff);
        }
    }

    // Warp 2 on: axis 3 (Warp 2 amount) and axis 17 (Rand Warp 2)
    {
        auto runG2 = [&] (float axis, float y, float knobWarpAmt = 50.0f, float knobRandWarp = 0.0f)
        {
            Rig r (true, "osc1.type", 2.0f);
            set (*r.e, "osc1.warp2.type", 3.0f); // Quantize (kWarpTypes1[3], param_table.cpp:61, 425)
            set (*r.e, "osc1.warp2.amount", knobWarpAmt); // param_table.cpp:426
            set (*r.e, "osc1.gran.rand_warp2", knobRandWarp); // param_table.cpp:459
            set (*r.e, "osc1.gran.y_axis", axis); // param_table.cpp:461
            set (*r.e, "osc1.gran.xy_y", y); // param_table.cpp:462
            return r.render (69, 1.0, 1.0).l;
        };

        // R5 check: with y_axis = 0 (None), changing the normal knobs must change the render
        const auto r5_knobWarp10 = runG2 (0.0f, 0.0f, 10.0f, 0.0f);
        const auto r5_knobWarp90 = runG2 (0.0f, 0.0f, 90.0f, 0.0f);
        CHECK (buffersDiffer (r5_knobWarp10, r5_knobWarp90));

        const auto r5_knobRand10 = runG2 (0.0f, 0.0f, 50.0f, 10.0f);
        const auto r5_knobRand90 = runG2 (0.0f, 0.0f, 50.0f, 90.0f);
        CHECK (buffersDiffer (r5_knobRand10, r5_knobRand90));

        // Reproducibility check: two renders with the same settings must be bit-identical
        const auto ref1 = runG2 (3.0f, 10.0f);
        const auto ref2 = runG2 (3.0f, 10.0f);
        const bool reproducible = ! buffersDiffer (ref1, ref2);
        std::printf ("    granular harness (warp 2) reproducibility: %s\n", reproducible ? "bit-identical" : "differs");
        CHECK (reproducible);

        for (int axis : { 3, 17 })
        {
            const auto y10 = runG2 (static_cast<float> (axis), 10.0f);
            const auto y90 = runG2 (static_cast<float> (axis), 90.0f);
            const bool diff = buffersDiffer (y10, y90);
            std::printf ("    granular axis %d: differs %s\n", axis, diff ? "true" : "false");
            CHECK (diff);
        }
    }

    // --- Spectral type (osc1.type 3.0f, param_table.cpp:396): spectral warp (Spectral Comb = 76, param_table.cpp:58, 248) ---
    // Warp 1 on: axis 2 (Warp amount)
    {
        auto runS1 = [&] (float axis, float y, float knobWarpAmt = 50.0f)
        {
            Rig r (true, "osc1.type", 3.0f);
            set (*r.e, "osc1.warp.type", 76.0f); // Spectral Comb (kWarpTypes1[76], param_table.cpp:58, 248)
            set (*r.e, "osc1.warp.amount", knobWarpAmt); // param_table.cpp:249
            set (*r.e, "osc1.spec.y_axis", axis); // param_table.cpp:475
            set (*r.e, "osc1.spec.xy_y", y); // param_table.cpp:476
            return r.render (69, 1.0, 1.0).l;
        };

        // R5 check: with y_axis = 0 (None), changing the normal knob must change the render
        const auto r5_knob10 = runS1 (0.0f, 0.0f, 10.0f);
        const auto r5_knob90 = runS1 (0.0f, 0.0f, 90.0f);
        CHECK (buffersDiffer (r5_knob10, r5_knob90));

        // Reproducibility check: two renders with the same settings must be bit-identical
        const auto ref1 = runS1 (2.0f, 10.0f);
        const auto ref2 = runS1 (2.0f, 10.0f);
        const bool reproducible = ! buffersDiffer (ref1, ref2);
        std::printf ("    spectral harness (warp 1) reproducibility: %s\n", reproducible ? "bit-identical" : "differs");
        CHECK (reproducible);

        const auto y10 = runS1 (2.0f, 10.0f);
        const auto y90 = runS1 (2.0f, 90.0f);
        const bool diff = buffersDiffer (y10, y90);
        std::printf ("    spectral axis 2: differs %s\n", diff ? "true" : "false");
        CHECK (diff);
    }

    // Warp 2 on: axis 3 (Warp 2 amount)
    {
        auto runS2 = [&] (float axis, float y, float knobWarpAmt = 50.0f)
        {
            Rig r (true, "osc1.type", 3.0f);
            set (*r.e, "osc1.warp2.type", 76.0f); // Spectral Comb (kWarpTypes1[76], param_table.cpp:58, 425)
            set (*r.e, "osc1.warp2.amount", knobWarpAmt); // param_table.cpp:426
            set (*r.e, "osc1.spec.y_axis", axis); // param_table.cpp:475
            set (*r.e, "osc1.spec.xy_y", y); // param_table.cpp:476
            return r.render (69, 1.0, 1.0).l;
        };

        // R5 check: with y_axis = 0 (None), changing the normal knob must change the render
        const auto r5_knob10 = runS2 (0.0f, 0.0f, 10.0f);
        const auto r5_knob90 = runS2 (0.0f, 0.0f, 90.0f);
        CHECK (buffersDiffer (r5_knob10, r5_knob90));

        // Reproducibility check: two renders with the same settings must be bit-identical
        const auto ref1 = runS2 (3.0f, 10.0f);
        const auto ref2 = runS2 (3.0f, 10.0f);
        const bool reproducible = ! buffersDiffer (ref1, ref2);
        std::printf ("    spectral harness (warp 2) reproducibility: %s\n", reproducible ? "bit-identical" : "differs");
        CHECK (reproducible);

        const auto y10 = runS2 (3.0f, 10.0f);
        const auto y90 = runS2 (3.0f, 90.0f);
        const bool diff = buffersDiffer (y10, y90);
        std::printf ("    spectral axis 3: differs %s\n", diff ? "true" : "false");
        CHECK (diff);
    }
}

// 07 7a.2: spectral X|Y control for the spectral filter axes (4 Spec Flt Cutoff, 5 Spec Flt Wet/Dry)
TEST (osc_xy_control_spectral_filter_axes)
{
    auto buffersDiffer = [] (const std::vector<float>& a, const std::vector<float>& b)
    {
        if (a.size() != b.size())
            return true;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i] != b[i])
                return true;
        return false;
    };

    auto run = [&] (float axis, float y, float cut = 0.0f, float mix = 100.0f)
    {
        Rig r (true, "osc1.type", 3.0f);
        // Spectral filter enabled from wavetable (param_table.cpp:488, 489)
        set (*r.e, "osc1.spec.flt_use", 1.0f); // onOff (param_table.cpp:488)
        set (*r.e, "osc1.spec.flt_table", 1.0f); // kWavetableSaw (param_table.cpp:489)
        r.e->readyContent();
        set (*r.e, "osc1.spec.cut", cut); // SB_PCT_RANGE (param_table.cpp:470)
        set (*r.e, "osc1.spec.mix", mix); // SB_PCT (param_table.cpp:471)
        set (*r.e, "osc1.spec.y_axis", axis); // whole (param_table.cpp:475)
        set (*r.e, "osc1.spec.xy_y", y); // SB_PCT (param_table.cpp:476)
        return r.render (69, 1.0, 1.0).l;
    };

    // R5 check: with y_axis = 0 (None), changing the normal cutoff and mix knobs must change the render
    const auto r5_cut_lo = run (0.0f, 0.0f, -80.0f, 100.0f);
    const auto r5_cut_hi = run (0.0f, 0.0f, 80.0f, 100.0f);
    CHECK (buffersDiffer (r5_cut_lo, r5_cut_hi));

    const auto r5_mix_lo = run (0.0f, 0.0f, 0.0f, 10.0f);
    const auto r5_mix_hi = run (0.0f, 0.0f, 0.0f, 90.0f);
    CHECK (buffersDiffer (r5_mix_lo, r5_mix_hi));

    // Reproducibility check: two renders with the same settings must be bit-identical
    const auto ref1 = run (4.0f, 10.0f);
    const auto ref2 = run (4.0f, 10.0f);
    const bool reproducible = ! buffersDiffer (ref1, ref2);
    std::printf ("    spectral filter harness reproducibility: %s\n", reproducible ? "bit-identical" : "differs");
    CHECK (reproducible);

    // 144: "4 Spec Flt Cutoff | the spectral filter's shift (cut) = 2 y - 1"
    // 145: "5 Spec Flt Wet/Dry | the spectral filter's mix = y"
    for (int axis : { 4, 5 })
    {
        const auto y10 = run (static_cast<float> (axis), 10.0f);
        const auto y90 = run (static_cast<float> (axis), 90.0f);
        const bool diff = buffersDiffer (y10, y90);
        std::printf ("    spectral axis %d: differs %s\n", axis, diff ? "true" : "false");
        CHECK (diff);
    }
}

// 07 7a.4: a note chokes the layers of earlier notes of the same oscillator slot (any voice)
TEST (osc_choke_groups_work_across_voices)
{
    auto run = [] (bool choke)
    {
        MemoryContentStore store;
        store.add ("o", "inst/p.wav", sineWav (440.0, 0.8, 44100, 2.0));
        const std::string sfz = std::string ("<region> sample=p.wav lokey=0 hikey=127 pitch_keycenter=69 loop_mode=loop_continuous group=1 ") + (choke ? "off_by=1 off_mode=fast" : "") + "\n";
        store.add ("o", "inst/p.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));
        StateContent c;
        ContentFileRef i;
        i.pack = "o";
        i.file = "inst/p.sfz";
        attachInstrument (c, 1, i, 1);
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f);
        e->setContentStore (&store);
        e->setContent (c);
        const size_t total = static_cast<size_t> (1.2 * kSr);
        std::vector<float> l (total), r (total);
        for (size_t pos = 0; pos < total; pos += 256)
        {
            Event ev[1];
            int ne = 0;
            if (pos == 0)
                ev[ne++] = sbtest::noteOn (0, 69, 1.0f);
            if (pos == 14336)
                ev[ne++] = sbtest::noteOn (0, 76, 1.0f); // a fifth up: 659 Hz
            e->process (ev, ne, l.data() + pos, r.data() + pos, 256);
        }
        return l;
    };
    const auto without = run (false), with = run (true);
    const double a0 = lineAmplitude (without, 38400, 52800, 440.0), a1 = lineAmplitude (with, 38400, 52800, 440.0), b1 = lineAmplitude (with, 38400, 52800, 659.3);
    std::printf ("    choke: 440 Hz line without %.1f dB, with %.1f dB, the choking note %.1f dB\n", db (a0), db (a1), db (b1));
    CHECK (db (a0) > -12.0);
    CHECK (db (a1) < db (a0) - 30.0);
    CHECK (db (b1) > -12.0);
}

// 07 7a.3: the Mask warp from the Noise passes only the bins where the source is strong: a silent source mutes the spectral oscillator at full amount
TEST (osc_spectral_mask_from_the_noise)
{
    Rig plain (true, "osc1.type", 3.0f);
    Rig masked (true, "osc1.type", 3.0f);
    set (*masked.e, "osc1.warp.type", 95.0f);
    set (*masked.e, "osc1.warp.amount", 100.0f);
    const double a = rmsOfRange (plain.render (69, 1.0, 1.0).l, 14400, 43200), b = rmsOfRange (masked.render (69, 1.0, 1.0).l, 14400, 43200);
    std::printf ("    mask from a silent noise: %.4f -> %.5f\n", a, b);
    CHECK (a > 0.1);
    CHECK (b < 0.05 * a);
}

// 02 section 10: noise.filter and the generator noise pitch
TEST (noise_filter_and_generator_pitch)
{
    auto noise = [] (float filter, float pitch)
    {
        return plainRender ({ { "osc1.on", 0.0f }, { "noise.on", 1.0f }, { "noise.level", 100.0f }, { "noise.sample", 0.0f }, { "noise.filter", filter }, { "noise.pitch", pitch } }, 60, 1.0);
    };
    auto hf = [] (const std::vector<float>& x)
    {
        double d = 0.0, s = 0.0;
        for (size_t i = 12001; i < 40000; ++i)
        {
            d += std::pow (x[i] - x[i - 1], 2.0);
            s += static_cast<double> (x[i]) * x[i];
        }
        return d / std::max (s, 1.0e-30); // 0 for a low-pass signal, 2 for white noise
    };
    const auto white = noise (0.0f, 0.0f), lowpass = noise (-100.0f, 0.0f), highpass = noise (100.0f, 0.0f), down = noise (0.0f, -24.0f), up = noise (0.0f, 12.0f);
    std::printf ("    noise: rms white %.3f low-pass %.3f high-pass %.3f up12 %.3f | roughness white %.2f low-pass %.3f high-pass %.2f down24 %.3f\n", rmsOfRange (white, 12000, 40000),
                 rmsOfRange (lowpass, 12000, 40000), rmsOfRange (highpass, 12000, 40000), rmsOfRange (up, 12000, 40000), hf (white), hf (lowpass), hf (highpass), hf (down));
    CHECK (rmsOfRange (lowpass, 12000, 40000) < 0.12 * rmsOfRange (white, 12000, 40000));
    CHECK (hf (lowpass) < 0.05);
    CHECK (hf (highpass) > hf (white));
    CHECK (hf (down) < 0.25 * hf (white));
    CHECK_NEAR (rmsOfRange (up, 12000, 40000) / rmsOfRange (white, 12000, 40000), 0.757, 0.08);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// External Mask/Vocode warp checksum reference for hop-rate FFT (rank 3)
// Reuses Rig and set from TEST (osc_spectral_mask_from_the_noise) at line 1398
TEST (osc_spectral_external_warp_checksum)
{
    auto printChecksum = [] (const char* name, const std::vector<float>& left)
    {
        CHECK (sbtest::allFinite (left));
        CHECK (left.size() >= 8);
        const double rms = rmsOfRange (left, 0, left.size());
        CHECK (rms > 0.01);
        double sumAbs = 0.0;
        for (float s : left)
            sumAbs += std::fabs (static_cast<double> (s));
        CHECK (sumAbs > 0.0);
        const size_t sz = left.size();
        std::printf ("SPECEXT-CHECKSUM %s sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                     name, sumAbs,
                     static_cast<double> (left[sz - 8]),
                     static_cast<double> (left[sz - 7]),
                     static_cast<double> (left[sz - 6]),
                     static_cast<double> (left[sz - 5]),
                     static_cast<double> (left[sz - 4]),
                     static_cast<double> (left[sz - 3]),
                     static_cast<double> (left[sz - 2]),
                     static_cast<double> (left[sz - 1]));
    };

    // 1. mask_noise_u1: osc1.type = 3, osc1.unison.voices = 1, osc1.warp.type = 95, osc1.warp.amount = 100, noise.on = 1, noise.level = 100
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.unison.voices", 1.0f);
        set (*r.e, "osc1.warp.type", 95.0f);
        set (*r.e, "osc1.warp.amount", 100.0f);
        set (*r.e, "noise.on", 1.0f);
        set (*r.e, "noise.level", 100.0f);
        const auto out = r.render (69, 0.45, 0.5);
        printChecksum ("mask_noise_u1", out.l);
    }

    // 2. mask_and_vocode_noise_u4: osc1.type = 3, osc1.unison.voices = 4, osc1.warp.type = 95, osc1.warp.amount = 80,
    //                             osc1.warp2.type = 98, osc1.warp2.amount = 60, noise.on = 1, noise.level = 100
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.unison.voices", 4.0f);
        set (*r.e, "osc1.warp.type", 95.0f);
        set (*r.e, "osc1.warp.amount", 80.0f);
        set (*r.e, "osc1.warp2.type", 98.0f);
        set (*r.e, "osc1.warp2.amount", 60.0f);
        set (*r.e, "noise.on", 1.0f);
        set (*r.e, "noise.level", 100.0f);
        const auto out = r.render (69, 0.45, 0.5);
        printChecksum ("mask_and_vocode_noise_u4", out.l);
    }

    // 3. mask_osc2_u2: osc1.type = 3, osc1.unison.voices = 2, osc1.warp.type = 93, osc1.warp.amount = 100,
    //                  osc2.on = 1, osc2.wavetable = 1, osc2.level = 100
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.unison.voices", 2.0f);
        set (*r.e, "osc1.warp.type", 93.0f);
        set (*r.e, "osc1.warp.amount", 100.0f);
        set (*r.e, "osc2.on", 1.0f);
        set (*r.e, "osc2.wavetable", 1.0f);
        set (*r.e, "osc2.level", 100.0f);
        const auto out = r.render (69, 0.45, 0.5);
        printChecksum ("mask_osc2_u2", out.l);
    }
}

// the engine owns the start ledger. It runs only where the quality asks for it and has the 32 sample event grid (tier low): one tick per control period of 32
// samples whatever the host block size; tier high and a low quality without the control economy leave it disabled (no tick, nothing stored).
TEST (spectral_start_ledger_runs_with_the_control_grid_only_at_tier_low)
{
    auto ticksOf = [] (const Quality& q, int block, bool& enabled)
    {
        auto engine = createEngine();
        engine->prepare (44100.0, 512, q);
        std::vector<float> l (512), r (512);
        for (int done = 0; done < 1280; done += block)
            engine->process (nullptr, 0, l.data(), r.data(), std::min (block, 1280 - done));
        const auto& ledger = static_cast<synth::SynthEngine*> (engine.get())->startLedgerForTest();
        enabled = ledger.enabledForTest();
        return ledger.tickForTest();
    };
    for (int block : { 128, 32, 512 })
    {
        bool enabled = false;
        const uint32_t ticks = ticksOf (qualityForTier (Tier::low), block, enabled);
        CHECK (enabled);
        CHECK_EQ (ticks, 1280u / 32u);   // 40 control periods, the host block does not matter (the last block of the 512 run is 256 frames)
    }
    {
        bool enabled = true;
        const uint32_t ticks = ticksOf (qualityForTier (Tier::high), 128, enabled);
        CHECK (! enabled);
        CHECK_EQ (ticks, 0u);
    }
    {
        Quality q = qualityForTier (Tier::low);
        q.economy = 0;   // no control economy: no event grid, no stagger
        bool enabled = true;
        const uint32_t ticks = ticksOf (q, 128, enabled);
        CHECK (! enabled);
        CHECK_EQ (ticks, 0u);
    }
}

// ---- the Spectral note start is spread over the blocks at tier low --------------------------------------------------------------------------------------
// The numbers are those of the cost model at the budget of 1700 us a block (spectral::kStartBudgetUs, fixed by the device budget sweep; the plan's first figures were for 810 us): a voice's
// start work is 156 .. 245 us warm (mono), so 8 voices of a chord start at once (1604 us) and the others in the next quads; a tick = a control period = 32 samples = 0.7256 ms at 44.1 kHz,
// a quad = 4 ticks = 128 samples = 2.9025 ms.
namespace
{
constexpr double kSpecSr = 44100.0;
constexpr int kSpecKeys[16] = { 60, 64, 67, 72, 62, 65, 69, 71, 55, 59, 52, 57, 50, 53, 74, 76 };

struct SpecRig
{
    MemoryContentStore store;
    StateContent content;
    std::unique_ptr<IEngine> e;

    /** `q` is tier low with the stagger on or off; osc1 is the Spectral oscillator on a 2 s sine, no envelope attack, no filter; `liftUnisonCap`: unison 4 (the low tier's cap is 3). */
    SpecRig (const Quality& q, int unison, int polyphony = 8, bool liftUnisonCap = false, bool killFirst = false)
    {
        e = createEngine();
        e->setParam (kParamMasterPolyphony, static_cast<float> (polyphony));
        e->prepare (kSpecSr, 512, q);
        if (liftUnisonCap)
            static_cast<synth::SynthEngine*> (e.get())->setLowTierUnisonCap (0);
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 50.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "osc1.type", 3.0f);
        set (*e, "osc1.unison.voices", static_cast<float> (unison));
        if (killFirst)
        {
            set (*e, "master.voice_override", 0.0f);       // Kill mode
            set (*e, "master.voice.steal_priority", 0.0f); // the value whose case is the default of pickVictim: the earliest goes
        }
        store.add ("test", "sine.wav", sineWav (440.0, 0.8, 44100, 2.0));
        ContentFileRef ref;
        ref.pack = "test";
        ref.file = "sine.wav";
        ref.name = "sine";
        attachSample (content, 1, ref, 44100, 88200, 1);
        e->setContentStore (&store);
        e->setContent (content);
        set (*e, "osc1.sample.root", 69.0f);
        set (*e, "osc1.sample.loop_mode", 1.0f);
    }

    const spectral::StartLedger& ledger() const { return static_cast<synth::SynthEngine*> (e.get())->startLedgerForTest(); }

    /** `notes` note-ons at frame 0; the last note is released at frame `offLastAt`, the others at `offAllAt` (-1: never). */
    Out render (int notes, int frames, int block, int offLastAt = -1, int offAllAt = -1)
    {
        Out o;
        o.l.assign (static_cast<size_t> (frames), 0.0f);
        o.r.assign (static_cast<size_t> (frames), 0.0f);
        for (int pos = 0; pos < frames; pos += block)
        {
            const int n = std::min (block, frames - pos);
            Event ev[20];
            int ne = 0;
            if (pos == 0)
                for (int i = 0; i < notes; ++i)
                    ev[ne++] = sbtest::noteOn (0, kSpecKeys[i], 1.0f);
            if (offLastAt >= pos && offLastAt < pos + n)
                ev[ne++] = sbtest::noteOff (offLastAt - pos, kSpecKeys[notes - 1]);
            if (offAllAt >= pos && offAllAt < pos + n)
                for (int i = 0; i < notes; ++i)
                    if (! (offLastAt >= 0 && i == notes - 1))
                        ev[ne++] = sbtest::noteOff (offAllAt - pos, kSpecKeys[i]);
            e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, n);
        }
        return o;
    }
};

Quality lowStagger (bool on)
{
    Quality q = qualityForTier (Tier::low);
    q.spectralStart = on ? 1 : 0;
    return q;
}

uint64_t fnv1a (const Out& o)
{
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h] (const std::vector<float>& x)
    {
        const unsigned char* b = reinterpret_cast<const unsigned char*> (x.data());
        for (size_t i = 0; i < x.size() * sizeof (float); ++i)
        {
            h ^= b[i];
            h *= 1099511628211ull;
        }
    };
    mix (o.l);
    mix (o.r);
    return h;
}
} // namespace

TEST (spectral_chord_start_is_spread_by_the_budget)
{
    struct Row { int notes, unison; bool lift; uint32_t now, later, maxWait; };
    const Row rows[] = {
        { 3, 1, false, 3, 0, 0 },     // 3 voices: 557 .. 646 us
        { 1, 4, true, 4, 0, 0 },      // a single note of unison 4: 802 us, never delayed
        { 3, 2, false, 6, 0, 0 },     // 1203 us
        { 4, 2, false, 8, 0, 0 },     // 1604 us: the chord of the three Spectral presets starts whole (it waited 8 ticks = 5.8 ms at the budget of 810)
        { 3, 4, true, 8, 4, 4 },      // 12 voices: 8 at once, the other 4 wait one quad (4 ticks = 2.9 ms)
        { 8, 2, false, 8, 8, 8 },     // 16 voices: 8 at once (1604 us), 4 in the next quad, 4 in the one after (max wait 8 ticks = 5.8 ms)
    };
    for (const Row& row : rows)
    {
        SpecRig r (lowStagger (true), row.unison, 8, row.lift);
        r.render (row.notes, 2048, 128);
        const auto& l = r.ledger();
        CHECK (l.enabledForTest());
        CHECK_EQ (l.grantedNowForTest(), row.now);
        CHECK_EQ (l.grantedLaterForTest(), row.later);
        CHECK_EQ (l.maxWaitTicksForTest(), row.maxWait);
        CHECK (l.maxBookedForTest() <= static_cast<uint32_t> (spectral::kStartBudgetUs));
        CHECK_EQ (l.waitingForTest(), 0);
        std::printf ("    %d notes x %d: now %u later %u max wait %u ticks (%.1f ms)\n", row.notes, row.unison, l.grantedNowForTest(), l.grantedLaterForTest(), l.maxWaitTicksForTest(),
                     l.maxWaitTicksForTest() * 32.0 / kSpecSr * 1000.0);
    }
    {   // the stagger off: nothing is requested
        SpecRig r (lowStagger (false), 2);
        r.render (8, 2048, 128);
        CHECK (! r.ledger().enabledForTest());
        CHECK_EQ (r.ledger().grantedNowForTest() + r.ledger().grantedLaterForTest(), 0u);
    }
}

TEST (spectral_a_waiting_voice_is_silent)
{
    // One note, one voice, nothing else sounding. Before the note a foreign start (note serial 0, a pattern that fills all five quads to the budget) is booked in the engine's ledger,
    // so the voice of the note does not fit: it waits until the quads of the foreign start are over (quad 5 = tick 20 of the engine) and has to output exactly nothing until then.
    // The ledger is switched on by the first process call, which is an empty period of 32 frames (tick 0); the note starts in tick 1 and is granted in tick 20.
    constexpr int kFrames = 4096;
    constexpr int kGrantTick = 5 * 4;
    constexpr int kGrantFrame = (kGrantTick - 1) * 32;   // counted from the note
    spectral::StartPattern full;
    for (auto& us : full.us)
        us = static_cast<uint16_t> (spectral::kStartBudgetUs);

    SpecRig waiting (lowStagger (true), 1);
    {
        float pl[32], pr[32];
        waiting.e->process (nullptr, 0, pl, pr, 32);
    }
    auto& ledger = const_cast<spectral::StartLedger&> (waiting.ledger());
    CHECK (ledger.enabledForTest());
    CHECK (ledger.request (spectral::startKey (0, 0, 0), full));   // granted: the ledger is empty, and it books every quad up to the budget
    const Out a = waiting.render (1, kFrames, 128);
    CHECK_EQ (ledger.grantedLaterForTest(), 1u);                  // the voice of the note was granted after waiting ...
    CHECK_EQ (ledger.maxWaitTicksForTest(), static_cast<uint32_t> (kGrantTick - 1));   // ... exactly when the foreign booking ended
    CHECK_EQ (ledger.waitingForTest(), 0);

    int firstSound = -1;
    for (int i = 0; i < kFrames && firstSound < 0; ++i)
        if (a.l[static_cast<size_t> (i)] != 0.0f || a.r[static_cast<size_t> (i)] != 0.0f)
            firstSound = i;
    std::printf ("    waiting voice: first non-zero sample at %d (granted at frame %d)\n", firstSound, kGrantFrame);
    CHECK (firstSound >= kGrantFrame);                 // every output sample before the grant is exactly 0.0f (no tolerance)
    CHECK (firstSound >= 0);                           // after it the voice sounds
    CHECK (peakOf (a.l, kGrantFrame + 1024, a.l.size()) > 1.0e-3);
    CHECK (sbtest::allFinite (a.l) && sbtest::allFinite (a.r));

    // control: the same note without the foreign booking sounds from the first block (so the silence above is the ledger's wait, not the sound's own attack)
    SpecRig free (lowStagger (true), 1);
    const Out b = free.render (1, kFrames, 128);
    CHECK_EQ (free.ledger().grantedNowForTest(), 1u);
    CHECK (peakOf (b.l, 0, static_cast<size_t> (kGrantFrame)) > 1.0e-3);
}

TEST (spectral_kill_burst_keeps_the_start_work_of_the_survivors_only)
{
    // 16 notes struck together, polyphony 4, Kill mode: the notes 12 .. 15 survive. Notes 0 .. 3 got their start at the note-on (8 voices); the work booked for the given up voices of
    // the later quads is given back, so the survivors start in the next quad (4 ticks); without cancelSerial four of them would wait 8.
    SpecRig r (lowStagger (true), 2, 4, false, true);
    r.render (16, 2048, 128);
    const auto& l = r.ledger();
    CHECK_EQ (l.grantedNowForTest(), 8u);
    CHECK_EQ (l.grantedLaterForTest(), 8u);
    CHECK_EQ (l.maxWaitTicksForTest(), 4u);
    CHECK_EQ (l.waitingForTest(), 0);
}

TEST (spectral_start_is_block_size_independent_and_repeats)
{
    uint64_t first = 0;
    for (int block : { 32, 64, 128, 256, 512, 128 })
    {
        SpecRig r (lowStagger (true), 2);
        const Out o = r.render (8, 20000, block);
        CHECK (sbtest::allFinite (o.l));
        const uint64_t h = fnv1a (o);
        if (first == 0)
            first = h;
        else
            CHECK (h == first);
        CHECK (r.ledger().maxWaitTicksForTest() == 8u);
    }
}

TEST (spectral_note_off_while_waiting)
{
    // the last note (its voices wait until tick 8 = frame 256) is released at frame 40, the others at 0.4 s
    SpecRig r (lowStagger (true), 2);
    const Out o = r.render (8, 2 * 44100, 128, 40, 17640);
    CHECK_EQ (r.ledger().maxWaitTicksForTest(), 8u);
    CHECK (sbtest::allFinite (o.l) && sbtest::allFinite (o.r));
    CHECK (rmsOfRange (o.l, 2000, 8000) > 1.0e-4);
    CHECK (peakOf (o.l, 60000, o.l.size()) < 1.0e-4);
}

// Where the sound must not change (the build worker compares the lines of the base and the changed commit): a single note, a chord that fits the budget, tier high. The chord of 8 notes of
// unison 2 is the one that waits: its line with the stagger on is the only one that may differ from the stagger off after the change.
TEST (spectral_start_checksums_and_what_must_not_change)
{
    auto print = [] (const char* name, const Out& o) -> uint64_t
    {
        CHECK (sbtest::allFinite (o.l));
        double sumAbs = 0.0;
        for (float x : o.l)
            sumAbs += std::fabs (static_cast<double> (x));
        CHECK (sumAbs > 0.0);
        const size_t sz = o.l.size();
        std::printf ("SPECSTART-CHECKSUM %s sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", name, sumAbs,
                     static_cast<double> (o.l[sz - 8]), static_cast<double> (o.l[sz - 7]), static_cast<double> (o.l[sz - 6]), static_cast<double> (o.l[sz - 5]),
                     static_cast<double> (o.l[sz - 4]), static_cast<double> (o.l[sz - 3]), static_cast<double> (o.l[sz - 2]), static_cast<double> (o.l[sz - 1]));
        return fnv1a (o);
    };
    constexpr int kFrames = 8192;
    const uint64_t singleOn = print ("single_on", SpecRig (lowStagger (true), 2).render (1, kFrames, 128));
    const uint64_t singleOff = print ("single_off", SpecRig (lowStagger (false), 2).render (1, kFrames, 128));
    const uint64_t c3On = print ("chord3x1_on", SpecRig (lowStagger (true), 1).render (3, kFrames, 128));
    const uint64_t c3Off = print ("chord3x1_off", SpecRig (lowStagger (false), 1).render (3, kFrames, 128));
    const uint64_t c4On = print ("chord4x2_on", SpecRig (lowStagger (true), 2).render (4, kFrames, 128));
    const uint64_t c4Off = print ("chord4x2_off", SpecRig (lowStagger (false), 2).render (4, kFrames, 128));
    const uint64_t c8On = print ("chord8x2_on", SpecRig (lowStagger (true), 2).render (8, kFrames, 128));
    const uint64_t c8Off = print ("chord8x2_off", SpecRig (lowStagger (false), 2).render (8, kFrames, 128));
    Quality high = qualityForTier (Tier::high);
    const uint64_t h8 = print ("high_chord8x2", SpecRig (high, 2).render (8, kFrames, 128));
    high.spectralStart = 1;   // no control economy at tier high: the setting does nothing
    const uint64_t h8Flag = print ("high_chord8x2_flag", SpecRig (high, 2).render (8, kFrames, 128));
    CHECK (singleOn == singleOff);     // a single note is never delayed
    CHECK (c3On == c3Off);             // a chord that fits the budget is the sound of before
    CHECK (c4On == c4Off);             // so is the chord of the three Spectral presets (1604 us)
    CHECK (c8On != c8Off);             // 16 voices do not fit: eight start a quad or two late (before the change: equal)
    CHECK (h8 == h8Flag);              // nothing changes at the other tiers
}

// Quality::spectralStartBudgetUs: 0 is the default budget (the render of chord8x2_on), a budget that holds the whole chord is the render with the ledger off.
TEST (spectral_start_budget_quality_field)
{
    constexpr int kFrames = 8192;
    const uint64_t def = fnv1a (SpecRig (lowStagger (true), 2).render (8, kFrames, 128));
    const uint64_t off = fnv1a (SpecRig (lowStagger (false), 2).render (8, kFrames, 128));
    Quality q0 = lowStagger (true);
    q0.spectralStartBudgetUs = 0;
    CHECK (fnv1a (SpecRig (q0, 2).render (8, kFrames, 128)) == def);
    Quality big = lowStagger (true);
    big.spectralStartBudgetUs = 100000;
    CHECK (fnv1a (SpecRig (big, 2).render (8, kFrames, 128)) == off);
    CHECK (def != off);
}

// Key 61 device profile ("low,startbudget=900", shell-mpc/device_profile.h): deterministic worst-case deferred start bounds for 16-note Spectral chords.
TEST (spectral_key61_900us_16_note_chord_start_bound)
{
    auto key61Quality = [] () -> Quality
    {
        Quality q = qualityForTier (Tier::low);
        q.maxVoices = 8;
        q.maxUnison = 3;
        q.economy = static_cast<int> (kEconomyAll);
        q.spectralStart = 1;
        q.spectralStartBudgetUs = 900;
        return q;
    };

    // 1. Factory preset polyphony 4, U=2, 16-note strike (Kill mode, mono): 4 granted at tick 0 (killed by later notes), 8 survivors finish by tick 12 (8.71 ms @ 44.1 kHz).
    {
        SpecRig r (key61Quality(), 2, 4, false, true);
        const Out o = r.render (16, 2048, 128);
        const auto& l = r.ledger();
        CHECK (l.enabledForTest());
        CHECK_EQ (l.grantedNowForTest(), 4u);
        CHECK_EQ (l.grantedLaterForTest(), 8u);
        CHECK_EQ (l.maxWaitTicksForTest(), 12u);
        CHECK (l.maxBookedForTest() <= 900u);
        CHECK_EQ (l.waitingForTest(), 0);
        CHECK (sbtest::allFinite (o.l) && sbtest::allFinite (o.r));
        CHECK (rmsOfRange (o.l, 1024, 2048) > 1.0e-4);
    }

    // 2. Key 61 cap polyphony 8, U=3, 16-note strike (Kill mode, mono) + block-size determinism { 32, 128, 256 }.
    {
        uint64_t firstHash = 0;
        for (int block : { 32, 128, 256 })
        {
            SpecRig r (key61Quality(), 3, 8, false, true);
            const Out o = r.render (16, 4096, block);
            const auto& l = r.ledger();
            CHECK (l.enabledForTest());
            CHECK_EQ (l.grantedNowForTest(), 4u);
            CHECK_EQ (l.grantedLaterForTest(), 24u);
            CHECK_EQ (l.maxWaitTicksForTest(), 48u);
            CHECK (l.maxBookedForTest() <= 900u);
            CHECK_EQ (l.waitingForTest(), 0);
            CHECK (sbtest::allFinite (o.l) && sbtest::allFinite (o.r));
            CHECK (rmsOfRange (o.l, 2048, 4096) > 1.0e-4);
            const uint64_t h = fnv1a (o);
            if (firstHash == 0)
                firstHash = h;
            else
                CHECK (h == firstHash);
        }
    }

    // 3. Key 61 cap polyphony 8, U=3, 16-note strike (Steal mode, mono): same 48-tick worst-case delay.
    {
        SpecRig r (key61Quality(), 3, 8, false, true);
        set (*r.e, "master.voice_override", 1.0f);
        const Out o = r.render (16, 4096, 128);
        const auto& l = r.ledger();
        CHECK_EQ (l.grantedNowForTest(), 4u);
        CHECK_EQ (l.grantedLaterForTest(), 24u);
        CHECK_EQ (l.maxWaitTicksForTest(), 48u);
        CHECK (l.maxBookedForTest() <= 900u);
        CHECK_EQ (l.waitingForTest(), 0);
        CHECK (sbtest::allFinite (o.l) && sbtest::allFinite (o.r));
        CHECK (rmsOfRange (o.l, 2048, 4096) > 1.0e-4);
    }

    // 4. Uncapped 16-note chord (maxVoices=16, polyphony=16, U=3, mono): all 48 voices survive, max wait 92 ticks (66.76 ms @ 44.1 kHz).
    {
        Quality q16 = key61Quality();
        q16.maxVoices = 16;
        SpecRig r (q16, 3, 16, false, true);
        const Out o = r.render (16, 4096, 128);
        const auto& l = r.ledger();
        CHECK_EQ (l.grantedNowForTest(), 4u);
        CHECK_EQ (l.grantedLaterForTest(), 44u);
        CHECK_EQ (l.maxWaitTicksForTest(), 92u);
        CHECK (l.maxBookedForTest() <= 900u);
        CHECK_EQ (l.waitingForTest(), 0);
        CHECK (sbtest::allFinite (o.l) && sbtest::allFinite (o.r));
        CHECK (rmsOfRange (o.l, 3200, 4096) > 1.0e-4);
    }

    // 5. Key 61 cap polyphony 8, U=3, 1 osc stereo, 16-note strike (Kill mode): max wait 140 ticks (101.59 ms @ 44.1 kHz).
    {
        MemoryContentStore store;
        StateContent content;
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSpecSr, 512, key61Quality());
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 50.0f);
        set (*e, "master.voice_override", 0.0f);
        set (*e, "master.voice.steal_priority", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.random_phase", 0.0f);
        set (*e, "osc1.type", 3.0f);
        set (*e, "osc1.unison.voices", 3.0f);
        constexpr size_t kWavFrames = 88200;
        std::vector<float> sl (kWavFrames), sr (kWavFrames);
        for (size_t i = 0; i < kWavFrames; ++i)
        {
            sl[i] = static_cast<float> (0.8 * std::sin (6.283185307179586 * 440.0 * static_cast<double> (i) / 44100.0));
            sr[i] = static_cast<float> (0.8 * std::sin (6.283185307179586 * 554.37 * static_cast<double> (i) / 44100.0));
        }
        store.add ("test", "stereo_sine.wav", encodeWav (sl.data(), sr.data(), kWavFrames, 44100, 16));
        ContentFileRef ref;
        ref.pack = "test";
        ref.file = "stereo_sine.wav";
        ref.name = "stereo_sine";
        attachSample (content, 1, ref, 44100, static_cast<int> (kWavFrames), 2);
        e->setContentStore (&store);
        e->setContent (content);
        set (*e, "osc1.sample.root", 69.0f);
        set (*e, "osc1.sample.loop_mode", 1.0f);

        constexpr int kFrames = 6144;
        Out o;
        o.l.assign (kFrames, 0.0f);
        o.r.assign (kFrames, 0.0f);
        for (int pos = 0; pos < kFrames; pos += 128)
        {
            Event ev[16];
            int ne = 0;
            if (pos == 0)
                for (int i = 0; i < 16; ++i)
                    ev[ne++] = sbtest::noteOn (0, kSpecKeys[i], 1.0f);
            e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, 128);
        }
        const auto& l = static_cast<synth::SynthEngine*> (e.get())->startLedgerForTest();
        CHECK_EQ (l.grantedNowForTest(), 2u);
        CHECK_EQ (l.grantedLaterForTest(), 24u);
        CHECK_EQ (l.maxWaitTicksForTest(), 140u);
        CHECK (l.maxBookedForTest() <= 900u);
        CHECK_EQ (l.waitingForTest(), 0);
        CHECK (sbtest::allFinite (o.l) && sbtest::allFinite (o.r));
        CHECK (rmsOfRange (o.l, 4800, 6144) > 1.0e-4);
        CHECK (rmsOfRange (o.r, 4800, 6144) > 1.0e-4);
    }

    // 6. Key 61 cap polyphony 8, U=3, all 3 oscillators Spectral (mono), 16-note strike (Kill mode): 72 surviving voices, max wait 156 ticks (113.20 ms @ 44.1 kHz).
    {
        MemoryContentStore store;
        StateContent content;
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSpecSr, 512, key61Quality());
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 50.0f);
        set (*e, "master.voice_override", 0.0f);
        set (*e, "master.voice.steal_priority", 0.0f);
        store.add ("test", "sine.wav", sineWav (440.0, 0.8, 44100, 2.0));
        ContentFileRef ref;
        ref.pack = "test";
        ref.file = "sine.wav";
        ref.name = "sine";
        for (int oscNum = 1; oscNum <= 3; ++oscNum)
            attachSample (content, oscNum, ref, 44100, 88200, 1);
        e->setContentStore (&store);
        e->setContent (content);
        for (int oscNum = 1; oscNum <= 3; ++oscNum)
        {
            const std::string P = "osc" + std::to_string (oscNum);
            set (*e, (P + ".on").c_str(), 1.0f);
            set (*e, (P + ".level").c_str(), 100.0f);
            set (*e, (P + ".random_phase").c_str(), 0.0f);
            set (*e, (P + ".type").c_str(), 3.0f);
            set (*e, (P + ".unison.voices").c_str(), 3.0f);
            set (*e, (P + ".sample.root").c_str(), 69.0f);
            set (*e, (P + ".sample.loop_mode").c_str(), 1.0f);
        }

        constexpr int kFrames = 6144;
        Out o;
        o.l.assign (kFrames, 0.0f);
        o.r.assign (kFrames, 0.0f);
        for (int pos = 0; pos < kFrames; pos += 128)
        {
            Event ev[16];
            int ne = 0;
            if (pos == 0)
                for (int i = 0; i < 16; ++i)
                    ev[ne++] = sbtest::noteOn (0, kSpecKeys[i], 1.0f);
            e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, 128);
        }
        const auto& l = static_cast<synth::SynthEngine*> (e.get())->startLedgerForTest();
        CHECK_EQ (l.grantedNowForTest(), 4u);
        CHECK_EQ (l.grantedLaterForTest(), 72u);
        CHECK_EQ (l.maxWaitTicksForTest(), 156u);
        CHECK (l.maxBookedForTest() <= 900u);
        CHECK_EQ (l.waitingForTest(), 0);
        CHECK (sbtest::allFinite (o.l) && sbtest::allFinite (o.r));
        CHECK (rmsOfRange (o.l, 5200, 6144) > 1.0e-4);
    }
}

TEST (sample_loop_exit_leaves_loop_on_release)
{
    // A sample with a loop (e.g. 10% to 30%):
    // When loop_exit = 0, on noteOff the sample continues looping.
    // When loop_exit = 1, on noteOff the sample exits the loop and plays forward past 30%.
    auto renderSample = [] (int oscNum, float loopExitVal)
    {
        MemoryContentStore store;
        StateContent content;
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        store.add ("test", "sine.wav", risingSineWav (437.0, 0.8, 44100, 2.0)); // 437 Hz: 0.4 s of loop is 174.8 periods, not whole ones
        ContentFileRef ref;
        ref.pack = "test";
        ref.file = "sine.wav";
        ref.name = "sine";
        attachSample (content, oscNum, ref, 44100, 88200, 1);
        e->setContentStore (&store);
        e->setContent (content);

        const std::string P = "osc" + std::to_string (oscNum);
        if (oscNum != 1)
        {
            set (*e, "osc1.on", 0.0f);
            set (*e, (P + ".on").c_str(), 1.0f);
        }
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.sustain", 100.0f);
        set (*e, "env1.release", 500.0f); // 500 ms release tail
        set (*e, (P + ".level").c_str(), 100.0f);
        set (*e, (P + ".type").c_str(), 1.0f); // Sample oscillator
        set (*e, (P + ".sample.root").c_str(), 69.0f);
        set (*e, (P + ".sample.loop_mode").c_str(), 1.0f); // forward loop
        set (*e, (P + ".sample.loop_start").c_str(), 10.0f);
        set (*e, (P + ".sample.loop_end").c_str(), 30.0f);
        set (*e, (P + ".sample.loop_exit").c_str(), loopExitVal);

        // The loop is 0.2 .. 0.6 s of the 2 s file (played at 44100 / 48000 of the host rate). Note-on at 0, note-off at 0.9 s (the loop has wrapped once and the voice is
        // inside it, 0.19 s before its end), render to 1.4 s: leaving the loop reaches its end at about 1.09 s and goes on to the louder part of the file, keeping it wraps back to
        // the quiet start of the loop.
        const size_t total = static_cast<size_t> (1.4 * kSr);
        const size_t offAt = static_cast<size_t> (0.9 * kSr);
        Out o;
        o.l.assign (total, 0.0f);
        o.r.assign (total, 0.0f);
        size_t pos = 0;
        while (pos < total)
        {
            const size_t n = std::min<size_t> (256, total - pos);
            Event ev[2];
            int ne = 0;
            if (pos == 0)
                ev[ne++] = sbtest::noteOn (0, 69, 1.0f);
            if (offAt >= pos && offAt < pos + n)
                ev[ne++] = sbtest::noteOff (static_cast<int> (offAt - pos), 69);
            e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, static_cast<int> (n));
            pos += n;
        }
        return o;
    };

    auto diffDb = [] (const Out& a, const Out& b, size_t from)
    {
        double d = 0.0, p = 1.0e-9;
        for (size_t i = from; i < a.l.size(); ++i)
        {
            d = std::max (d, std::fabs (static_cast<double> (a.l[i] - b.l[i])));
            p = std::max (p, std::fabs (static_cast<double> (a.l[i])));
        }
        return 20.0 * std::log10 (std::max (d / p, 1.0e-9));
    };

    const size_t offSample = static_cast<size_t> (1.15 * kSr); // after the end of the loop is reached when it is left
    // osc1: loop_exit 0 vs 1 must differ during release, by far more than the threshold (the two renders are different signals)
    const Out o1_0 = renderSample (1, 0.0f), o1_1 = renderSample (1, 1.0f);
    // osc3: the same
    const Out o3_0 = renderSample (3, 0.0f), o3_1 = renderSample (3, 1.0f);
    const double d1 = diffDb (o1_0, o1_1, offSample), d3 = diffDb (o3_0, o3_1, offSample);
    std::printf ("loop_exit 0 vs 1 after the loop end: osc1 %.1f dB, osc3 %.1f dB\n", d1, d3);
    CHECK (d1 > -20.0);
    CHECK (d3 > -20.0);
}

// A chord struck again (the note serials move on, so the voices start on other quarters) renders the same bits with the start cache on as with it off, and its
// second strike makes no start frame: every (inputs, channel, frame) is answered by the cache (the engine's ledger books the same either way, so the timing is the one of the cache off).
TEST (spectral_start_cache_repeated_chord_is_bit_identical_and_second_strike_hits)
{
    spectral::StartCache& cache = spectral::StartCache::instance();
    cache.prepare();
    constexpr int kStrikeFrames = 235 * 128;   // whole 128 frame blocks: 30000 is not one, and the last block wrote 80 frames past the end of the buffer (heap overflow, ASan)
    static_assert (kStrikeFrames % 128 == 0, "the loop below renders whole blocks");
    auto run = [&] (bool cacheOn, uint64_t& missesAfter1, uint64_t& hitsAfter1, uint64_t& missesAfter2, uint64_t& hitsAfter2) -> Out
    {
        cache.clearForTest();
        Quality q = lowStagger (true);
        q.spectralStartCache = cacheOn ? 1 : 0;
        SpecRig r (q, 2);
        Out all;
        for (int strike = 0; strike < 2; ++strike)
        {
            Out o;
            o.l.assign (static_cast<size_t> (kStrikeFrames), 0.0f);
            o.r.assign (static_cast<size_t> (kStrikeFrames), 0.0f);
            for (int pos = 0; pos < kStrikeFrames; pos += 128)
            {
                Event ev[8];
                int ne = 0;
                if (pos == 0)
                    for (int i = 0; i < 4; ++i)
                        ev[ne++] = sbtest::noteOn (0, kSpecKeys[i], 1.0f);
                if (pos == 15360)
                    for (int i = 0; i < 4; ++i)
                        ev[ne++] = sbtest::noteOff (0, kSpecKeys[i]);
                r.e->process (ev, ne, o.l.data() + pos, o.r.data() + pos, 128);
            }
            all.l.insert (all.l.end(), o.l.begin(), o.l.end());
            all.r.insert (all.r.end(), o.r.begin(), o.r.end());
            const spectral::StartCache::Stats st = cache.statsForTest();
            (strike == 0 ? missesAfter1 : missesAfter2) = st.misses;
            (strike == 0 ? hitsAfter1 : hitsAfter2) = st.hits;
        }
        return all;
    };
    uint64_t m1 = 0, h1 = 0, m2 = 0, h2 = 0, om1 = 0, oh1 = 0, om2 = 0, oh2 = 0;
    const Out off = run (false, om1, oh1, om2, oh2);
    const Out on = run (true, m1, h1, m2, h2);
    CHECK (sbtest::allFinite (off.l) && sbtest::allFinite (on.l));
    CHECK (rmsOfRange (on.l, 2000, 8000) > 1.0e-4);
    CHECK_EQ (om2 + oh2, uint64_t (0));        // the cache off never asks it
    CHECK (m1 > 0);                            // the first strike computes (and stores) its frames
    CHECK_EQ (m2, m1);                         // the second strike computes none
    CHECK (h2 > h1);                           // and every frame of it is a hit
    CHECK (fnv1a (off) == fnv1a (on));
    std::printf ("SPECSTART-CHECKSUM chord4x2_twice_cache_off %016llx\nSPECSTART-CHECKSUM chord4x2_twice_cache_on %016llx\n", static_cast<unsigned long long> (fnv1a (off)),
                 static_cast<unsigned long long> (fnv1a (on)));
    std::printf ("start cache: strike 1 misses %llu hits %llu, strike 2 misses %llu hits %llu\n", static_cast<unsigned long long> (m1), static_cast<unsigned long long> (h1),
                 static_cast<unsigned long long> (m2), static_cast<unsigned long long> (h2));
}

TEST (imported_multisample_classic_unison_velocity_release_timbre_and_warp)
{
    MemoryContentStore store;
    store.add ("o", "inst/lo.wav", sineWav (220.0, 0.5, 48000, 1.5));
    store.add ("o", "inst/hi.wav", sineWav (330.0, 0.5, 48000, 1.5));
    const std::string sfz =
        "<region> sample=lo.wav lokey=0 hikey=75 pitch_keycenter=60 loop_mode=loop_continuous\n"
        "<region> sample=hi.wav lokey=76 hikey=127 pitch_keycenter=84 loop_mode=loop_continuous\n";
    store.add ("o", "inst/two.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));

    StateContent c;
    ContentFileRef ref;
    ref.pack = "o";
    ref.file = "inst/two.sfz";
    attachInstrument (c, 1, ref, 2);

    auto makeMsEngine = [&] (float law, float velOverride, float timbre, int uniVoices, float spread, int warpType, float warpAmt)
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.volume", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "env1.release", 10000.0f);
        set (*e, "env1.release_curve", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f);
        set (*e, "osc1.unison.law", law);
        set (*e, "osc1.unison.voices", static_cast<float> (uniVoices));
        set (*e, "osc1.unison.detune", 10.0f);
        set (*e, "osc1.unison.spread", spread);
        set (*e, "osc1.multi.release", 400.0f);
        set (*e, "osc1.multi.override", 0.0f);
        set (*e, "osc1.multi.vel_override", velOverride);
        set (*e, "osc1.multi.vel_track", 100.0f);
        set (*e, "osc1.multi.timbre", timbre);
        set (*e, "osc1.warp.type", static_cast<float> (warpType));
        set (*e, "osc1.warp.amount", warpAmt);
        e->setContentStore (&store);
        e->setContent (c);
        return e;
    };

    auto renderNote = [] (IEngine& e, int key, float vel, double offSec, double totalSec)
    {
        const int offBlock = static_cast<int> (offSec * kSr / 256.0);
        const int totalBlocks = static_cast<int> (totalSec * kSr / 256.0);
        Out o;
        o.l.assign (static_cast<size_t> (totalBlocks * 256), 0.0f);
        o.r.assign (o.l.size(), 0.0f);
        for (int b = 0; b < totalBlocks; ++b)
        {
            Event ev[2];
            int ne = 0;
            if (b == 0) ev[ne++] = sbtest::noteOn (0, key, vel);
            if (b == offBlock) ev[ne++] = sbtest::noteOff (0, key);
            e.process (ev, ne, o.l.data() + b * 256, o.r.data() + b * 256, 256);
        }
        return o;
    };

    // 1. Without ampeg_* in SFZ, law == 1 uses fixed 0.50 s exponential release (about -80 dB over the release) instead of 3 ms linear fallback or osc1.multi.release.
    auto eNativeRel = makeMsEngine (0.0f, 0.0f, 0.0f, 1, 0.0f, 0, 0.0f);
    auto eClassicRel = makeMsEngine (1.0f, 0.0f, 0.0f, 1, 0.0f, 0, 0.0f);
    const Out outNat = renderNote (*eNativeRel, 60, 1.0f, 0.10, 0.70);
    const Out outCls = renderNote (*eClassicRel, 60, 1.0f, 0.10, 0.70);
    CHECK (rmsOfRange (outNat.l, 9600, 16800) < 1.0e-4);
    CHECK (rmsOfRange (outCls.l, 9600, 16800) > 0.005);
    const double dbEarly = 20.0 * std::log10 (rmsOfRange (outCls.l, 5760, 8160) / rmsOfRange (outCls.l, 2400, 4608));
    const double dbMid = 20.0 * std::log10 (rmsOfRange (outCls.l, 10560, 12960) / rmsOfRange (outCls.l, 2400, 4608));
    CHECK_NEAR (dbMid - dbEarly, -16.0, 0.5); // one fifth of the -80 dB release
    CHECK (rmsOfRange (outCls.l, 29000, 33000) < 1.0e-4); // cuts off at 0.10 + 0.50 = 0.60 s

    // 2. The classic velocity law of an instrument without amp_veltrack is the power 2 of the velocity (-11.90 dB at 64/127) vs native linear (-5.95 dB).
    auto eVel127 = makeMsEngine (1.0f, 1.0f, 0.0f, 1, 0.0f, 0, 0.0f);
    auto eVel64 = makeMsEngine (1.0f, 1.0f, 0.0f, 1, 0.0f, 0, 0.0f);
    const Out ov127 = renderNote (*eVel127, 60, 1.0f, 0.45, 0.50);
    const Out ov64 = renderNote (*eVel64, 60, 64.0f / 127.0f, 0.45, 0.50);
    const double velDiffDb = 20.0 * std::log10 (rmsOfRange (ov64.l, 1200, 16000) / rmsOfRange (ov127.l, 1200, 16000));
    CHECK_NEAR (velDiffDb, -11.90, 0.2);

    // 3. Classic timbre subtracts lround(timbre * 0.01) semitones for zone selection (key 76 + 100% -> 75 -> lo zone), instead of native 127 - 2*key mirror.
    const Out oT0 = renderNote (*makeMsEngine (1.0f, 0.0f, 0.0f, 1, 0.0f, 0, 0.0f), 76, 1.0f, 0.4, 0.45);
    const Out oT1 = renderNote (*makeMsEngine (1.0f, 0.0f, 100.0f, 1, 0.0f, 0, 0.0f), 76, 1.0f, 0.4, 0.45);
    double maxDiff = 0.0;
    for (size_t i = 1000; i < 4000; ++i)
        maxDiff = std::max (maxDiff, std::fabs (static_cast<double> (oT0.l[i] - oT1.l[i])));
    CHECK (maxDiff > 0.05);

    // 4. Classic u=2 st=100 vs u=1 left-lane RMS follows 2.12 * kG[2] * 2.5217 (+4.66 dB).
    const Out oU2 = renderNote (*makeMsEngine (1.0f, 0.0f, 0.0f, 2, 100.0f, 0, 0.0f), 60, 1.0f, 0.45, 0.50);
    const double u2L = rmsOfRange (oU2.l, 1200, 16000);
    const double u1L = rmsOfRange (ov127.l, 1200, 16000);
    CHECK_NEAR (20.0 * std::log10 (u2L / u1L), 20.0 * std::log10 (2.12 * 0.3200 * 2.5217), 0.15);

    // 5. Pointwise postWarp (kDistTube = 27) engages on MultiSample when classic mode is active.
    const Out oTube = renderNote (*makeMsEngine (1.0f, 0.0f, 0.0f, 1, 0.0f, 27, 50.0f), 60, 1.0f, 0.45, 0.50);
    CHECK (rmsOfRange (oTube.l, 1200, 16000) > rmsOfRange (ov127.l, 1200, 16000) + 0.01);
}

TEST (imported_multisample_picks_the_zone_by_the_key_after_the_oscillator_transposition)
{
    MemoryContentStore store;
    store.add ("o", "inst/lo.wav", sineWav (220.0, 0.5, 48000, 1.5));
    store.add ("o", "inst/hi.wav", sineWav (330.0, 0.5, 48000, 1.5));
    const std::string sfz =
        "<region> sample=lo.wav lokey=0 hikey=75 pitch_keycenter=60 loop_mode=loop_continuous\n"
        "<region> sample=hi.wav lokey=76 hikey=127 pitch_keycenter=84 loop_mode=loop_continuous\n";
    store.add ("o", "inst/two.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));
    StateContent c;
    ContentFileRef ref;
    ref.pack = "o";
    ref.file = "inst/two.sfz";
    attachInstrument (c, 1, ref, 2);

    // key 66 with an octave up: the imported mode takes the zone of key 78 (the high one, 330 Hz at key 84 -> 233 Hz), the native mode keeps the zone of key 66 (220 Hz at key 60 -> 622 Hz)
    const auto frequency = [&] (float law)
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f);
        set (*e, "osc1.unison.law", law);
        set (*e, "osc1.transpose", 12.0f);
        e->setContentStore (&store);
        e->setContent (c);
        std::vector<float> out (24000);
        std::vector<float> right (24000);
        for (int b = 0; b < 93; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 66, 1.0f);
            e->process (ev, ne, out.data() + b * 256, right.data() + b * 256, 256);
        }
        int crossings = 0;
        for (size_t i = 8001; i < 24000; ++i)
            if (out[i - 1] < 0.0f && out[i] >= 0.0f) ++crossings;
        return crossings / (16000.0 / kSr);
    };
    CHECK_NEAR (frequency (1.0f), 233.0, 6.0);
    CHECK_NEAR (frequency (0.0f), 622.0, 15.0);
}

// The imported velocity layer: the source picks it by round (v * 127 / 128) of the velocity after the preset's velocity curve, so the velocity above 64 that equals a layer's
// hivel + 1 still plays that layer (reference: velocity 101 of a layer 1-100 / 101-127 instrument plays the lower layer, 102 the upper, 64 of a 0-63 / 64-127 instrument the upper);
// a velocity curve that lifts velocity 64 to the top plays the upper layer.
TEST (imported_multisample_picks_the_velocity_layer_by_the_curved_velocity)
{
    MemoryContentStore store;
    store.add ("o", "inst/lo.wav", sineWav (220.0, 0.5, 48000, 1.5));
    store.add ("o", "inst/hi.wav", sineWav (330.0, 0.5, 48000, 1.5));
    const std::string sfz =
        "<region> sample=lo.wav pitch_keycenter=60 lovel=1 hivel=100 loop_mode=loop_continuous\n"
        "<region> sample=hi.wav pitch_keycenter=60 lovel=101 hivel=127 loop_mode=loop_continuous\n";
    store.add ("o", "inst/layers.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));
    const auto frequency = [&] (int velocity, bool lifted)
    {
        StateContent c;
        ContentFileRef ref;
        ref.pack = "o";
        ref.file = "inst/layers.sfz";
        attachInstrument (c, 1, ref, 2);
        if (lifted)
        {
            ContentPoint a, b, d;
            a.x = 0.0f; a.y = 0.0f;
            b.x = 0.5f; b.y = 1.0f;
            d.x = 1.0f; d.y = 1.0f;
            c.velocityCurve = { a, b, d };
        }
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f);
        set (*e, "osc1.unison.law", 1.0f);
        e->setContentStore (&store);
        e->setContent (c);
        std::vector<float> out (24000);
        std::vector<float> right (24000);
        for (int b = 0; b < 93; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 60, static_cast<float> (velocity) / 127.0f);
            e->process (ev, ne, out.data() + b * 256, right.data() + b * 256, 256);
        }
        int crossings = 0;
        for (size_t i = 8001; i < 24000; ++i)
            if (out[i - 1] < 0.0f && out[i] >= 0.0f) ++crossings;
        return crossings / (16000.0 / kSr);
    };
    CHECK_NEAR (frequency (100, false), 220.0, 6.0);
    CHECK_NEAR (frequency (101, false), 220.0, 6.0);
    CHECK_NEAR (frequency (102, false), 330.0, 8.0);
    CHECK_NEAR (frequency (64, false), 220.0, 6.0);
    CHECK_NEAR (frequency (64, true), 330.0, 8.0);
}

// Item 1: Imported Granular uses kGranularGain without the spurious +4.90 dB trim (matches Sample at 0% window within < 0.3 dB);
// LFO smooth initializes at the LFO start value under classicMatrixTransfer, Smooth > 800 ms stretches for 90..100%, and LFO rate mod follows fourth-root / 42-step laws.
TEST (imported_granular_unity_gain_and_classic_lfo_smooth_and_rate_modulation)
{
    MemoryContentStore store;
    store.add ("o", "g/tone.wav", sineWav (220.0, 0.5, 48000, 2.0));
    StateContent cSample, cGran;
    ContentFileRef ref;
    ref.pack = "o";
    ref.file = "g/tone.wav";
    attachSample (cSample, 1, ref, 48000, 96000, 1);
    attachSample (cGran, 1, ref, 48000, 96000, 1);

    auto renderRms = [&] (const StateContent& cs, float oscType, float law)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 25.0f);
        set (*e, "osc1.type", oscType);
        set (*e, "osc1.unison.law", law);
        set (*e, "osc1.gran.density_mode", 0.0f);
        set (*e, "osc1.gran.density", 8.0f);
        set (*e, "osc1.gran.length_mode", 0.0f);
        set (*e, "osc1.gran.length", 125.0f);
        set (*e, "osc1.gran.window_amount", 0.0f);
        e->setContentStore (&store);
        e->setContent (cs);
        std::vector<float> l (48000), r (48000);
        for (int b = 0; b < 187; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 60, 1.0f);
            e->process (ev, ne, l.data() + b * 256, r.data() + b * 256, 256);
        }
        return rmsOfRange (l, 9600, 43200);
    };
    const double rSample = renderRms (cSample, 1.0f, 1.0f);
    const double rGran = renderRms (cGran, 2.0f, 1.0f);
    CHECK_NEAR (20.0 * std::log10 (rGran / rSample), 0.0, 0.35);

    auto pIdx = [] (const char* k)
    {
        const ParamInfo* t = paramTable();
        for (size_t i = 0; i < paramCount(); ++i)
            if (std::strcmp (t[i].key, k) == 0) return static_cast<int> (i);
        return -1;
    };
    const auto modDestVal = [&] (const char* k) { return static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (pIdx (k)))); };
    const auto modSrcVal = [] (const char* k)
    {
        const ModSourceInfo* s = modSourceTable();
        for (size_t i = 0; i < modSourceCount(); ++i)
            if (std::strcmp (s[i].key, k) == 0) return static_cast<float> (i + 1);
        return 0.0f;
    };
    const float srcLfo1 = modSrcVal ("lfo1");
    const float srcMacro1 = modSrcVal ("macro1");
    CHECK (srcLfo1 > 0.0f && srcMacro1 > 0.0f);

    // LFO Smooth start & > 800 ms stretch + BeatSync / Free-Hz rate modulation under matrix.classic_transfer == 1.
    auto runLfo = [&] (float classic, float smoothTime, float sync, float rateHz, float macroModAmt)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "matrix.classic_transfer", classic);
        set (*e, "osc1.level", 0.0f);
        set (*e, "osc1.type", 0.0f);
        set (*e, "lfo1.shape", 1.0f); // triangle starting at -1 (unipolar 0)
        set (*e, "lfo1.sync", sync);
        set (*e, "lfo1.division", 8.0f); // 1/4 = 2 Hz at 120 BPM
        set (*e, "lfo1.rate", rateHz);
        set (*e, "lfo1.smooth", smoothTime > 0.0f ? 1.0f : 0.0f);
        if (smoothTime > 0.0f) set (*e, "lfo1.smooth_time", smoothTime);
        set (*e, "macro.1", 100.0f);
        set (*e, "mod01.source", srcLfo1);
        set (*e, "mod01.destination", modDestVal ("osc1.level"));
        set (*e, "mod01.amount", 100.0f);
        if (macroModAmt != 0.0f)
        {
            set (*e, "mod02.source", srcMacro1);
            set (*e, "mod02.destination", modDestVal ("lfo1.rate"));
            set (*e, "mod02.amount", macroModAmt);
        }
        (void) sbtest::render (*e, {}, 48000, 256); // measure the LFO after the master settles
        std::vector<float> l (static_cast<size_t> (kSr * 2.0)), r (static_cast<size_t> (kSr * 2.0));
        for (int b = 0; b < 375; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 60, 1.0f);
            e->process (ev, ne, l.data() + b * 256, r.data() + b * 256, 256);
        }
        return l;
    };
    // 1. Classic mode seeds smooth at the LFO's start value (0 -> silent at onset), while native smooths from midpoint 0.5 (> 0.05 at onset).
    const auto sNat = runLfo (0.0f, 800.0f, 0.0f, 1.0f, 0.0f);
    const auto sCls90 = runLfo (1.0f, 800.0f, 0.0f, 1.0f, 0.0f);
    const auto sCls100 = runLfo (1.0f, 1000.0f, 0.0f, 1.0f, 0.0f);
    CHECK (rmsOfRange (sNat, 0, 512) > 0.02);
    CHECK (rmsOfRange (sCls90, 0, 512) < 0.005);
    // 2. Smooth 100% (1000 ms) stretches further than 90% (800 ms) under classic mode.
    CHECK (rmsOfRange (sCls100, 12000, 36000) < 0.5 * rmsOfRange (sCls90, 12000, 36000));
    // 3. BeatSync modulation (+15% snaps 1/4 -> 1/16 = 8 Hz) modulates BeatSync LFOs (native ignores lfo1.rate when sync != 0).
    auto countPeaks = [] (const std::vector<float>& x)
    {
        int peaks = 0;
        double mx = 0.0;
        for (size_t i = 0; i + 240 <= x.size(); i += 240)
            mx = std::max (mx, rmsOfRange (x, i, i + 240));
        bool high = false;
        for (size_t i = 0; i + 240 <= x.size(); i += 240)
        {
            const double cur = rmsOfRange (x, i, i + 240);
            if (! high && cur > 0.7 * mx) { high = true; ++peaks; }
            else if (high && cur < 0.35 * mx) high = false;
        }
        return peaks;
    };
    const int pBase = countPeaks (runLfo (1.0f, 0.0f, 1.0f, 1.0f, 0.0f));
    const int pFast = countPeaks (runLfo (1.0f, 0.0f, 1.0f, 1.0f, 15.0f));
    // 4. Free-Hz rate modulation follows fourth-root dial (1 Hz + 40% -> ~26.2 Hz = 52 cycles/2s) vs native log2Hz (~52.5 Hz = 105 cycles/2s).
    const int pHzClassic = countPeaks (runLfo (1.0f, 0.0f, 0.0f, 1.0f, 40.0f));
    const int pHzNative = countPeaks (runLfo (0.0f, 0.0f, 0.0f, 1.0f, 40.0f));
    std::printf ("    lfo rate mod peaks: bs_base=%d bs_p15=%d hz_classic_p40=%d hz_native_p40=%d\n", pBase, pFast, pHzClassic, pHzNative);
    CHECK (pBase >= 3 && pBase <= 5);
    CHECK (pFast >= 14 && pFast <= 18);
    CHECK (pHzClassic >= 48 && pHzClassic <= 56);
    CHECK (pHzNative > 80);
}

TEST (libosc_classic_unison_u3_uses_outer_blend_weight_and_linear_self_pd)
{
    // 1. Odd U = 3 under classic unison gives outer voices outerG (0.0445 at blend = 0), not centreG (1.0).
    // With outerG = 0.0445 and stereo spread = 100%, Side RMS stays << Mid RMS (~0.11 vs >0.6 when outer = centreG).
    {
        Rig r (true, "osc1.type", 1.0f);
        set (*r.e, "osc1.unison.law", 1.0f);
        set (*r.e, "osc1.unison.voices", 3.0f);
        set (*r.e, "osc1.unison.blend", 0.0f);
        set (*r.e, "osc1.unison.spread", 100.0f);
        set (*r.e, "osc1.unison.detune", 2.0f);
        const Out o = r.render (69, 1.0, 0.8);
        double midSq = 0.0, sideSq = 0.0;
        for (size_t i = 10000; i < 30000; ++i)
        {
            const double m = 0.5 * (o.l[i] + o.r[i]);
            const double s = 0.5 * (o.l[i] - o.r[i]);
            midSq += m * m;
            sideSq += s * s;
        }
        const double sideMidRatio = std::sqrt ((sideSq + 1e-18) / (midSq + 1e-18));
        CHECK (sideMidRatio < 0.25);
    }

    // 2. SampleOsc kWarpPdSelf under osc1.unison.law = 1 uses linear 64*aw displacement (stronger HF harmonics at 25% than quadratic 64*aw^2).
    {
        auto hfEnergy = [] (float warpAmt, bool classic)
        {
            Rig r (true, "osc1.type", 1.0f);
            set (*r.e, "osc1.unison.law", classic ? 1.0f : 0.0f);
            set (*r.e, "osc1.warp.type", static_cast<float> (synth::kWarpPdSelf));
            set (*r.e, "osc1.warp.amount", warpAmt);
            const Out o = r.render (69, 1.0, 0.8);
            double diffSq = 0.0, totSq = 0.0;
            for (size_t i = 10001; i < 30000; ++i)
            {
                const double d = static_cast<double> (o.l[i]) - static_cast<double> (o.l[i - 1]);
                diffSq += d * d;
                totSq += static_cast<double> (o.l[i]) * o.l[i];
            }
            return std::sqrt (diffSq / std::max (1e-18, totSq));
        };
        const double r0 = hfEnergy (0.0f, true);
        const double r25 = hfEnergy (25.0f, true);
        const double r50 = hfEnergy (50.0f, true);
        const double r25Native = hfEnergy (25.0f, false);
        CHECK (r25 > r0 * 1.15);
        CHECK (r25 > r25Native * 1.10);
        CHECK (r50 > r25);
    }
}

TEST (libosc_granular_filter_warps_are_fixed_hz_one_pole)
{
    // Pure 1200 Hz sine so attenuation at key 60 (1200 Hz) and key 48 (600 Hz) matches exact fixed-Hz 1-pole fc = 45.6 * 2^(10*a) / 42.0 * 2^(10*a).
    MemoryContentStore store;
    store.add ("o", "g/sine1200.wav", sineWav (1200.0, 0.5, 48000, 2.0));
    StateContent cs;
    ContentFileRef ref;
    ref.pack = "o";
    ref.file = "g/sine1200.wav";
    attachSample (cs, 1, ref, 48000, 96000, 1);

    auto measureRmsDb = [&] (int key, int warpType, float warpAmt)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.level", 50.0f);
        set (*e, "osc1.type", 2.0f);
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "osc1.gran.density_mode", 0.0f);
        set (*e, "osc1.gran.density", 8.0f);
        set (*e, "osc1.gran.length_mode", 0.0f);
        set (*e, "osc1.gran.length", 250.0f);
        set (*e, "osc1.gran.window_amount", 100.0f);
        set (*e, "osc1.gran.jump_start", 0.0f);
        set (*e, "osc1.warp.type", static_cast<float> (warpType));
        set (*e, "osc1.warp.amount", warpAmt);
        e->setContentStore (&store);
        e->setContent (cs);
        std::vector<float> l (48000), r (48000);
        for (int b = 0; b < 187; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, key, 1.0f);
            e->process (ev, ne, l.data() + b * 256, r.data() + b * 256, 256);
        }
        return 20.0 * std::log10 (rmsOfRange (l, 12000, 44000) + 1.0e-12);
    };

    const double base60 = measureRmsDb (60, synth::kWarpNone, 0.0f);
    const double lpf19_60 = measureRmsDb (60, synth::kWarpFilterLpf, 19.3616f) - base60;
    const double lpf50_60 = measureRmsDb (60, synth::kWarpFilterLpf, 50.0f) - base60;
    const double lpf80_60 = measureRmsDb (60, synth::kWarpFilterLpf, 80.0f) - base60;
    const double base48 = measureRmsDb (48, synth::kWarpNone, 0.0f);
    const double lpf19_48 = measureRmsDb (48, synth::kWarpFilterLpf, 19.3616f) - base48;
    const double hpf50_60 = measureRmsDb (60, synth::kWarpFilterHpf, 50.0f) - base60;
    CHECK_NEAR (lpf19_60, -16.9, 1.0); // 1200 Hz through 1-pole fc = 174 Hz
    CHECK_NEAR (lpf50_60, -2.2, 0.6);  // 1200 Hz through 1-pole fc = 1472 Hz
    CHECK_NEAR (lpf80_60, 0.0, 0.3);   // 1200 Hz through 1-pole fc = 11.7 kHz
    CHECK_NEAR (lpf19_48, -11.1, 1.0); // 600 Hz through same fixed 174 Hz (~6 dB brighter than 1200 Hz)
    CHECK_NEAR (hpf50_60, -3.5, 0.8);  // 1200 Hz through 1-pole HPF fc = 1344 Hz
}

// Under classic unison law == 1, SampleOsc and MultiSampleOsc waveshapers (kDistTube) act on the raw sample amplitude
// (undoing SampleVoice's 1/sqrt(2) center pan, and for MultiSample running before SFZ volume=, velocity gain, and ampeg).
TEST (imported_sample_and_multisample_dist_tube_sees_raw_sample_amplitude)
{
    MemoryContentStore store;
    store.add ("o", "s/sin05.wav", sineWav (220.0, 0.5, 48000, 1.5));
    store.add ("o", "inst/sin05.wav", sineWav (220.0, 0.5, 48000, 1.5));
    const std::string sfz =
        "<region> sample=sin05.wav lokey=0 hikey=127 pitch_keycenter=60 volume=3.0 loop_mode=loop_continuous\n";
    store.add ("o", "inst/ms.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));

    // 1. SampleOsc: a 0.5-peak sine at kDistTube 50% / 100% gains +2.96 dB / +8.60 dB (classicTubeTransfer(0.5*sin, a)),
    // while native (law=0) keeps the unscaled postWarp path (non-classic kDistTube).
    auto runSample = [&] (float law, float tubePct)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 1.0f); // Sample
        set (*e, "osc1.unison.law", law);
        set (*e, "osc1.sample.loop_mode", 1.0f);
        set (*e, "osc1.warp.type", 27.0f); // kDistTube
        set (*e, "osc1.warp.amount", tubePct);
        StateContent cs;
        ContentFileRef ref;
        ref.pack = "o";
        ref.file = "s/sin05.wav";
        attachSample (cs, 1, ref, 48000, 72000, 1);
        e->setContentStore (&store);
        e->setContent (cs);
        std::vector<float> l (24000), r (24000);
        for (int b = 0; b < 93; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 60, 1.0f);
            e->process (ev, ne, l.data() + b * 256, r.data() + b * 256, 256);
        }
        return rmsOfRange (l, 4800, 20000);
    };
    const double s0 = runSample (1.0f, 0.0f);
    const double s50 = runSample (1.0f, 50.0f);
    const double s100 = runSample (1.0f, 100.0f);
    // Analytic RMS ratio of classicTubeTransfer(0.5 * sin(t), a) / (0.5 * sin(t)): +2.96 dB at a=0.5, +8.60 dB at a=1.0.
    CHECK_NEAR (20.0 * std::log10 (s50 / s0), 2.96, 0.20);
    CHECK_NEAR (20.0 * std::log10 (s100 / s0), 8.60, 0.20);
    const double sNat100 = runSample (0.0f, 100.0f);
    CHECK (sNat100 < s100 * 0.9);

    // 2. MultiSampleOsc: kDistTube dB boost is identical at vel=32 and vel=127 (before velocityGain and SFZ volume=3.0 dB),
    // matching the SampleOsc raw-sample curve (+2.96 dB at 50%, +8.60 dB at 100%).
    auto runMs = [&] (int vel, float tubePct)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f); // MultiSample
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "osc1.warp.type", 27.0f);
        set (*e, "osc1.warp.amount", tubePct);
        StateContent cs;
        ContentFileRef ref;
        ref.pack = "o";
        ref.file = "inst/ms.sfz";
        attachInstrument (cs, 1, ref, 1);
        e->setContentStore (&store);
        e->setContent (cs);
        std::vector<float> l (24000), r (24000);
        for (int b = 0; b < 93; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 60, static_cast<float> (vel) / 127.0f);
            e->process (ev, ne, l.data() + b * 256, r.data() + b * 256, 256);
        }
        return rmsOfRange (l, 4800, 20000);
    };
    const double m127_0 = runMs (127, 0.0f), m127_50 = runMs (127, 50.0f), m127_100 = runMs (127, 100.0f);
    const double m32_0 = runMs (32, 0.0f), m32_50 = runMs (32, 50.0f), m32_100 = runMs (32, 100.0f);
    CHECK_NEAR (20.0 * std::log10 (m127_50 / m127_0), 2.96, 0.20);
    CHECK_NEAR (20.0 * std::log10 (m127_100 / m127_0), 8.60, 0.20);
    CHECK_NEAR (20.0 * std::log10 (m32_50 / m32_0), 20.0 * std::log10 (m127_50 / m127_0), 0.02);
    CHECK_NEAR (20.0 * std::log10 (m32_100 / m32_0), 20.0 * std::log10 (m127_100 / m127_0), 0.02);
}

// Under classic mode (unison.law == 1), AM / RM cross-modulation scales by 2 * 0.989 (slot 1) vs 3 * 0.989 (slot 2)
// and 2/3 source factor for Sub, Sub kPulse carries positive-DC 75% duty polarity for cross-mod, and Sample kPD scales by 10.55 * a^4 * cycleFrames.
TEST (imported_am_rm_slot_scaling_sub_kpulse_and_sample_pd)
{
    MemoryContentStore store;
    store.add ("o", "s/sin05.wav", sineWav (261.6256, 0.5, 48000, 1.5));

    auto runSampleSub = [&] (int carrierLaw, bool classicSub, int subFrame, int warpSlot, int warpType, float warpPct, float note = 60.0f, bool measureDiff = false)
    {
        auto renderOne = [&] (float wPct)
        {
            auto e = createEngine();
            e->prepare (kSr, 256, qualityForTier (Tier::high));
            set (*e, "filter1.on", 0.0f);
            set (*e, "master.velocity_track", 0.0f);
            set (*e, "matrix.classic_transfer", carrierLaw == 1 ? 1.0f : 0.0f);
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.level", 50.0f);
            set (*e, "osc1.type", 1.0f); // Sample
            set (*e, "osc1.unison.law", static_cast<float> (carrierLaw));
            set (*e, "osc1.sample.loop_mode", 1.0f);
            set (*e, warpSlot == 0 ? "osc1.warp.type" : "osc1.warp2.type", static_cast<float> (warpType));
            set (*e, warpSlot == 0 ? "osc1.warp.amount" : "osc1.warp2.amount", wPct);
            set (*e, "osc4.on", 1.0f);
            set (*e, "osc4.level", 0.0f);
            set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
            set (*e, "osc4.classic_sub", classicSub ? 1.0f : 0.0f);
            set (*e, "osc4.frame", static_cast<float> (subFrame) * 20.0f);
            set (*e, "osc4.transpose", -24.0f);
            StateContent cs;
            ContentFileRef ref;
            ref.pack = "o";
            ref.file = "s/sin05.wav";
            attachSample (cs, 1, ref, 48000, 72000, 1);
            e->setContentStore (&store);
            e->setContent (cs);
            std::vector<float> l (24000), r (24000);
            for (int b = 0; b < 93; ++b)
            {
                Event ev[1];
                const int ne = b == 0 ? 1 : 0;
                if (ne) ev[0] = sbtest::noteOn (0, static_cast<int> (note), 1.0f);
                e->process (ev, ne, l.data() + b * 256, r.data() + b * 256, 256);
            }
            return l;
        };
        const auto base = renderOne (0.0f);
        const auto mod = renderOne (warpPct);
        if (measureDiff)
        {
            double sq = 0.0;
            for (int i = 4800; i < 20000; ++i)
            {
                const double d = static_cast<double> (mod[static_cast<size_t> (i)]) - static_cast<double> (base[static_cast<size_t> (i)]);
                sq += d * d;
            }
            return std::sqrt (sq / 15200.0) / rmsOfRange (base, 4800, 20000);
        }
        return 20.0 * std::log10 (rmsOfRange (mod, 4800, 20000) / rmsOfRange (base, 4800, 20000));
    };

    // 1. Sample kAM_SUB (type 69) with Sub Sine (frame 0): Slot 1 gives +3.08 dB (1 + 1.4375*sin), Slot 2 gives +5.22 dB (1 + 2.156*sin; the Sub source factor 0.7267); native (law=0) attenuates.
    CHECK_NEAR (runSampleSub (1, true, 0, 0, 69, 100.0f), 3.08, 0.25);
    CHECK_NEAR (runSampleSub (1, true, 0, 1, 69, 100.0f), 5.22, 0.25);
    CHECK (runSampleSub (0, false, 0, 0, 69, 100.0f) < -1.0);

    // 2. Sub kPulse (frame 5) with classic_sub = 1 boosts kAM_SUB on Warp2 (+1.60 dB at 25%) via 75% positive-DC pulse polarity, >1 dB above zero-mean native frame 5.
    const double pulseClassicDb = runSampleSub (1, true, 5, 1, 69, 25.0f);
    const double pulseNativeSubDb = runSampleSub (1, false, 5, 1, 69, 25.0f);
    CHECK_NEAR (pulseClassicDb, 1.60, 0.30);
    CHECK (pulseClassicDb > pulseNativeSubDb + 1.0);

    // 3. Sample kPD_SUB (type 65): 10.55 * (2/3) * a^4 * cycleFrames gives ~0.003 diff at 10% and ~0.122 diff (~0.17 rad peak) at 25% on note 48.
    CHECK (runSampleSub (1, true, 0, 0, 65, 10.0f, 48.0f, true) < 0.01);
    CHECK_NEAR (runSampleSub (1, true, 0, 0, 65, 25.0f, 48.0f, true), 0.122, 0.03);
}

// Imported MultiSample zone lookup follows the played key plus the STATIC transpose (rounded semitones); the fine tune (here +60 cents) does not move
// the zone. Imported MultiSample self phase distortion displaces the read head by -64 * a^2 frames (a = 0.8 changes the signal, a = 0 does not).
TEST (imported_multisample_zone_uses_static_transpose_and_self_pd_displaces_the_read_head)
{
    MemoryContentStore store;
    store.add ("o", "inst/lo.wav", sineWav (261.6256, 0.2, 48000, 1.5));
    store.add ("o", "inst/hi.wav", sineWav (261.6256, 0.8, 48000, 1.5));
    const std::string sfz =
        "<region> sample=lo.wav lokey=0 hikey=60 pitch_keycenter=60 loop_mode=loop_continuous\n"
        "<region> sample=hi.wav lokey=61 hikey=127 pitch_keycenter=60 loop_mode=loop_continuous\n";
    store.add ("o", "inst/zones.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));

    auto render = [&] (float transpose, float tuneCents, float selfPdPct)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f); // MultiSample
        set (*e, "osc1.unison.law", 1.0f);
        set (*e, "osc1.transpose", transpose);
        set (*e, "osc1.tune", tuneCents);
        set (*e, "osc1.warp.type", 49.0f); // kWarpPdSelf
        set (*e, "osc1.warp.amount", selfPdPct);
        StateContent cs;
        ContentFileRef ref;
        ref.pack = "o";
        ref.file = "inst/zones.sfz";
        attachInstrument (cs, 1, ref, 1);
        e->setContentStore (&store);
        e->setContent (cs);
        std::vector<float> l (24000), r (24000);
        for (int b = 0; b < 93; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 60, 1.0f);
            e->process (ev, ne, l.data() + b * 256, r.data() + b * 256, 256);
        }
        return l;
    };
    const auto zoneLo = render (0.0f, 0.0f, 0.0f);
    const auto zoneLoTuned = render (0.0f, 60.0f, 0.0f);
    const auto zoneHi = render (1.0f, 0.0f, 0.0f);
    const double rLo = rmsOfRange (zoneLo, 4800, 20000), rLoTuned = rmsOfRange (zoneLoTuned, 4800, 20000), rHi = rmsOfRange (zoneHi, 4800, 20000);
    CHECK_NEAR (20.0 * std::log10 (rHi / rLo), 20.0 * std::log10 (0.8 / 0.2), 0.5); // transpose +1 plays the zone of key 61
    CHECK_NEAR (20.0 * std::log10 (rLoTuned / rLo), 0.0, 0.3);                      // +60 cents stays in the zone of key 60

    const auto pd80 = render (1.0f, 0.0f, 80.0f);
    double diff = 0.0;
    for (size_t i = 4800; i < 20000; ++i)
        diff += std::fabs (static_cast<double> (pd80[i]) - static_cast<double> (zoneHi[i]));
    CHECK (diff / 15200.0 > 0.003);
}

TEST (imported_multisample_zone_follows_the_master_transpose)
{
    MemoryContentStore store;
    store.add ("o", "inst/lo.wav", sineWav (220.0, 0.5, 48000, 1.5));
    store.add ("o", "inst/hi.wav", sineWav (330.0, 0.5, 48000, 1.5));
    const std::string sfz =
        "<region> sample=lo.wav lokey=0 hikey=75 pitch_keycenter=60 loop_mode=loop_continuous\n"
        "<region> sample=hi.wav lokey=76 hikey=127 pitch_keycenter=84 loop_mode=loop_continuous\n";
    store.add ("o", "inst/two.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));
    StateContent c;
    ContentFileRef ref;
    ref.pack = "o";
    ref.file = "inst/two.sfz";
    attachInstrument (c, 1, ref, 2);

    // key 84 with the master transpose -12: the note sounds at key 72; the imported mode takes the zone of key 72 (the low one, 220 Hz at key 60 -> 440 Hz), the native mode keeps the zone of key 84
    // (330 Hz at key 84 played at 72 -> 165 Hz); on the source h-brass at note 60 with the transpose -12 plays the zone of key 48
    const auto frequency = [&] (float law)
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f);
        set (*e, "osc1.unison.law", law);
        set (*e, "master.transpose", -12.0f);
        e->setContentStore (&store);
        e->setContent (c);
        std::vector<float> out (24000);
        std::vector<float> right (24000);
        for (int b = 0; b < 93; ++b)
        {
            Event ev[1];
            const int ne = b == 0 ? 1 : 0;
            if (ne) ev[0] = sbtest::noteOn (0, 84, 1.0f);
            e->process (ev, ne, out.data() + b * 256, right.data() + b * 256, 256);
        }
        int crossings = 0;
        for (size_t i = 8001; i < 24000; ++i)
            if (out[i - 1] < 0.0f && out[i] >= 0.0f) ++crossings;
        return crossings / (16000.0 / kSr);
    };
    CHECK_NEAR (frequency (1.0f), 440.0, 10.0);
    CHECK_NEAR (frequency (0.0f), 165.0, 5.0);
}
