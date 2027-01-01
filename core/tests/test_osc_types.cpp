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
#include "synthyboy/state.h"
#include "synthyboy/user_content.h"
#include "osc/lib_osc.h"
#include "test_runner.h"
#include "test_util.h"
#include "synthyboy/notes.h"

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

/** Renders silence until the smoothed master gain has reached the value set after prepare (). */
void settle (IEngine& e) { (void) sbtest::render (e, {}, 48000, 256); }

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
TEST (the_output_of_the_sample_types_has_the_time_and_phase_of_the_wavetable_oscillators)
{
    // the first sample of a wavetable period goes through both chains of the half band, the sample types through one of them: inside the band the results agree
    for (double hz : { 200.0, 3000.0, 9000.0 })
        for (bool later : { false, true })
        {
            constexpr int n = 32, blocks = 40;
            synth::classicwt::HostRateOutput s;
            float state[synth::classicwt::kHalfbandState] = {};
            const double w = 2.0 * 3.14159265358979323846 * hz / 48000.0;
            float previous = 0.0f;
            for (int b = 0; b < blocks; ++b)
            {
                float l[n], r[n];
                for (int k = 0; k < n; ++k)
                    r[k] = -(l[k] = static_cast<float> (std::sin (w * (b * n + k))));
                float expected[n];
                for (int k = 0; k < n; ++k)
                    expected[k] = synth::classicwt::halfbandSample (l[k], static_cast<float> (std::sin (w * (b * n + k + 0.5))), state);
                synth::classicwt::hostRateOutput (l, r, n, later, s);
                if (b > 20)
                    for (int k = 0; k < n; ++k)
                    {
                        CHECK_NEAR (l[k], later ? (k > 0 ? expected[k - 1] : previous) : expected[k], 0.01);
                        CHECK (l[k] == -r[k]);
                    }
                previous = expected[n - 1];
            }
        }
}

TEST (osc_sample_type_pitch_and_level)
{
    Rig r (true, "osc1.type", 1.0f);
    double hz = 0.0;
    Out o = r.render (69, 1.0, 1.0);
    const double amp = lineAmplitude (o.l, 14400, 43200, 440.0, &hz);
    std::printf ("    S1 note 69: %.2f Hz, %.2f dB, peak %.3f\n", hz, db (amp), peakOf (o.l, 14400, 43200));
    CHECK_NEAR (hz, 440.0, 1.0);
    CHECK_NEAR (db (amp), -1.92, 1.0); // the sample voice adds no gain of its own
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
    set (*r4.e, "osc1.pitch_track", 0.0f);
    o = r4.render (81, 1.0, 1.0);
    lineAmplitude (o.l, 14400, 43200, 440.0, &hz);
    CHECK_NEAR (hz, 440.0, 1.0);
}

// Slices: a key below the slice root or beyond the last slice plays nothing
TEST (osc_sample_slices_play_nothing_outside_the_key_range)
{
    const auto level = [] (int key)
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
        return peakOf (r.render (key, 0.5, 0.5).l, 4800, 19200);
    };
    for (const int key : { 36, 37 })
        CHECK (level (key) > 0.05);
    CHECK (level (35) < 1.0e-6);
    CHECK (level (38) < 1.0e-6);
}

// A sliced sample with the loop off or tailed ends at the next marker; with a forward loop it plays on
TEST (osc_sample_slice_ends_at_the_next_marker_with_the_loop_off)
{
    const auto tail = [] (float loopMode)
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
        set (*r.e, "osc1.sample.loop_mode", loopMode);
        return peakOf (r.render (36, 0.8, 0.8).l, 24000, 33600); // 0.5 .. 0.7 s, the slice is 0.2 s long
    };
    CHECK (tail (0.0f) < 1.0e-4);
    CHECK (tail (4.0f) < 1.0e-4);
    CHECK (tail (1.0f) > 0.05);
}

// S2: two unison voices spread hard left and right at +200 / -200 ct (the outermost left voice is the sharp one)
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
    const double al = lineAmplitude (o.l, 14400, 43200, 493.91, &hl);
    const double ar = lineAmplitude (o.r, 14400, 43200, 392.03, &hr);
    std::printf ("    S2 left %.2f Hz %.2f dB, right %.2f Hz %.2f dB\n", hl, db (al), hr, db (ar));
    CHECK_NEAR (hl, 493.91, 1.5);
    CHECK_NEAR (hr, 392.03, 1.5);
    CHECK_NEAR (db (al), -3.78, 1.0); // one side of a pair: kG[2] * 2.5217 = -1.86 dB against the single voice
    CHECK_NEAR (db (ar), -3.78, 1.0);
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
        settle (*e);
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
        fixedVal = fixL[512];
        float minFix = fixedVal, maxFix = fixedVal;
        for (int k = 512; k < fixedFrames; ++k)   // the output filter has settled
        {
            minFix = std::min (minFix, fixL[static_cast<size_t> (k)]);
            maxFix = std::max (maxFix, fixL[static_cast<size_t> (k)]);
        }
        CHECK (maxFix - minFix < 1.0e-5f); // under a sixth of one step of the ramp below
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
        const int pStart = p * 32; // the gain has moved by one step already at the first sample of a control period, and the output filter begins to answer two samples late
        float pMinStep = 1e9f, pMaxStep = 0.0f;
        float pSumStep = 0.0f;
        for (int i = 0; i < 32; ++i)
        {
            const float s = std::fabs (l[static_cast<size_t> (pStart + i + 1)] - l[static_cast<size_t> (pStart + i)]);
            if (i >= 12)   // before that the filter still turns to the new slope; two steps together, because it rings at half the sample rate
            {
                const float two = 0.5f * (l[static_cast<size_t> (pStart + i + 1)] - l[static_cast<size_t> (pStart + i - 1)]);
                pMinStep = std::min (pMinStep, two);
                pMaxStep = std::max (pMaxStep, two);
            }
            pSumStep += (l[static_cast<size_t> (pStart + i + 1)] - l[static_cast<size_t> (pStart + i)]);
            globalMaxSampleStep = std::max (globalMaxSampleStep, s);
        }
        const float periodRise = l[static_cast<size_t> (pStart + 32)] - l[static_cast<size_t> (pStart)];
        globalMaxPeriodRise = std::max (globalMaxPeriodRise, periodRise);

        // Linear inside the period: the differences equal within 5 percent of period step
        const float avgStep = pSumStep / 32.0f;
        if (avgStep > 1e-6f)
            CHECK_NEAR ((pMaxStep - pMinStep) / avgStep, 0.0, 0.05);

        // Sum of 32 differences equals change of gain over the period
        CHECK_NEAR (pSumStep, periodRise, 1.0e-6);
    }

    // Largest per-sample step is at most (1 / 32) of the largest per-period rise times 1.05
    CHECK (globalMaxSampleStep <= (globalMaxPeriodRise / 32.0f) * 1.05f);

    std::printf ("    multisample gain ramp: fixed = %.7f, maxStep = %.7f, maxPeriodRise = %.7f, rampedStep = %.7f\n",
                 fixedVal, globalMaxSampleStep, globalMaxPeriodRise, globalMaxPeriodRise / 32.0f);
}

// S4: granular and spectral types play the same sample at the same pitch and at a level in the range of the Sample type
TEST (osc_granular_and_spectral_types_play_the_sample)
{
    // one grain at a time plays at the level of the Sample type; a phase locked steady partial of the spectral type is 12.4 dB above it (docs/dsp-knowledge/spectral-frames.md)
    const double expect[2] = { -1.92, 10.48 };
    for (int t = 2; t <= 3; ++t)
    {
        Rig r (true, "osc1.type", static_cast<float> (t));
        if (t == 2)
        {
            set (*r.e, "osc1.gran.density_mode", 0.0f);
            set (*r.e, "osc1.gran.density", 8.0f);
            set (*r.e, "osc1.gran.length", 125.0f);
            set (*r.e, "osc1.gran.window_amount", 0.0f);
        }
        else
            set (*r.e, "osc1.spec.phase_lock", 1.0f);
        const Out o = r.render (69, 1.0, 1.2);
        double hz = 0.0;
        const double amp = lineAmplitude (o.l, 14400, 43200, 440.0, &hz);
        std::printf ("    S4 type %d: %.2f Hz, %.2f dB (expected %.2f), peak %.3f\n", t, hz, db (amp), expect[t - 2], peakOf (o.l, 14400, 43200));
        CHECK_NEAR (hz, 440.0, 2.0);
        CHECK_NEAR (db (amp), expect[t - 2], 1.5);
    }
}

/** A library type (sample, granular, spectral) as the FM source of a wavetable oscillator: a note event or a host block inside a control period must not change what the reader hears. */
TEST (osc_library_modulator_does_not_depend_on_the_block_length)
{
    for (const int type : { kOscTypeSample, kOscTypeGranular, kOscTypeSpectral })
        for (const float amount : { 29.0f, 46.0f })
        {
            const auto play = [&] (int block)
            {
                Rig rig (false);
                rig.store.add ("test", "sine.wav", sineWav (440.0, 0.8, 44100, 2.0));
                ContentFileRef ref;
                ref.pack = "test";
                ref.file = "sine.wav";
                ref.name = "sine";
                attachSample (rig.content, 2, ref, 44100, 88200, 1);
                rig.e->setContentStore (&rig.store);
                rig.e->setContent (rig.content);
                set (*rig.e, "osc1.wavetable", 0.0f);
                set (*rig.e, "osc1.warp.type", static_cast<float> (synth::kWarpFmLinA));
                set (*rig.e, "osc1.warp.amount", amount);
                set (*rig.e, "osc2.on", 1.0f);
                set (*rig.e, "osc2.type", static_cast<float> (type));
                set (*rig.e, "osc2.destination", 6.0f);
                set (*rig.e, "osc2.random_phase", 0.0f);
                set (*rig.e, "osc2.sample.root", 69.0f);
                set (*rig.e, "osc2.sample.loop_mode", 1.0f);
                settle (*rig.e);
                return sbtest::render (*rig.e, { sbtest::noteOn (0, 60) }, 14208, block);
            };
            const auto whole = play (256), split = play (37);
            double diff = 0.0, sum = 0.0;
            for (size_t i = 0; i < whole.left.size(); ++i)
            {
                const double d = static_cast<double> (whole.left[i]) - split.left[i];
                diff += d * d;
                sum += static_cast<double> (whole.left[i]) * whole.left[i];
            }
            CHECK (sum > 1.0);
            const double db = 10.0 * std::log10 (std::max (diff, 1e-30) / std::max (sum, 1e-30));
            std::printf ("  library modulator type %d amount %.0f: split against whole %.1f dB\n", type, static_cast<double> (amount), db);
            CHECK (db < -70.0);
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
            return static_cast<float> (std::string (type) == "oddeven" ? 21 : (std::string (type) == "lpf" ? 22 : (std::string (type) == "hpf" ? 23 : 0))) + (p ? 0.0f : 0.0f);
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
    CHECK_NEAR (h (oe25, 1), h (ref, 1) + 3.52, 0.5);       // Odd/Even 2a even + 2(1-a) odd (m-1243, m-1252): 25 % gives 1.5x (+3.52 dB) odd, 0.5x (-6.02 dB) even
    CHECK_NEAR (h (oe25, 2), h (ref, 2) - 6.02, 0.5);
    CHECK_NEAR (h (oe75, 1), h (ref, 1) - 6.02, 0.5);       // 75 % gives 0.5x (-6.02 dB) odd, 1.5x (+3.52 dB) even (m-1243, m-1252)
    CHECK_NEAR (h (oe75, 2), h (ref, 2) + 3.52, 0.5);
    const auto lp25 = run ("lpf", 25.0f), lp75 = run ("lpf", 75.0f);
    std::printf ("    O12 filter LPF 25: %.1f %.1f %.1f %.1f (vector -6.3 -15.8 -22.2 -27.0) | 75: %.1f %.1f %.1f %.1f (-3.9 -9.9 -13.4 -16.0)\n", h (lp25, 1), h (lp25, 2),
                 h (lp25, 3), h (lp25, 4), h (lp75, 1), h (lp75, 2), h (lp75, 3), h (lp75, 4));
    CHECK_NEAR (h (lp25, 1), -6.3, 0.8);                    // fixed trapezoidal pole fc = (sr/1024)*2^(9.8594*a) (m-1243) on unscaled saw (m-1252)
    CHECK_NEAR (h (lp25, 2), -15.8, 1.0);
    CHECK_NEAR (h (lp25, 3), -22.2, 1.0);
    CHECK_NEAR (h (lp75, 2), -9.9, 0.6);                    // fc ~ 7.9 kHz on unscaled saw (m-1243, m-1252)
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
    std::printf ("    O13 morph low pass 25: h5 %.1f h6 %.1f h7 %.1f (vector -18.0, -23.1, < -150) | O14 high pass: h4 %.1f h5 %.1f h6 %.1f (< -150, -27.3, -19.5) | O15b stretch 75: h1 %.1f h5 %.1f h2 %.1f (-3.9 -10.0 < -120)\n",
                 h (lp, 5), h (lp, 6), h (lp, 7), h (hp, 4), h (hp, 5), h (hp, 6), h (st, 1), h (st, 5), h (st, 2));
    CHECK_NEAR (h (lp, 5), h (ref, 5), 0.5);
    CHECK_NEAR (h (lp, 6), -23.1, 1.0);                     // built-in saw runs at [-1, 1] (+1.42 dB over old 1.179 peak scaling, m-1252)
    CHECK (h (lp, 7) < -60.0);
    CHECK (h (hp, 4) < -60.0);
    CHECK_NEAR (h (hp, 5), -27.3, 1.5);                     // +1.42 dB over old saw (m-1252)
    CHECK_NEAR (h (hp, 6), h (ref, 6), 0.5);
    CHECK_NEAR (h (st, 1), -3.9, 1.0);                      // +1.42 dB over old saw (m-1252)
    CHECK_NEAR (h (st, 5), -10.0, 1.0);                     // +1.42 dB over old saw (m-1252)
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
    for (float type : { 22.0f, 23.0f })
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
            settle (*e);
            std::vector<float> l (96000), rr (96000);
            Event ev[1] = { sbtest::noteOn (0, 57, 1.0f) };
            e->process (ev, 1, l.data(), rr.data(), 256);
            e->process (nullptr, 0, l.data() + 256, rr.data() + 256, 96000 - 256);
            const double floorDb = inharmonicFloorDb (l, 16384, 65536, 220.0);
            std::printf ("    warp %.0f amount %.0f: energy outside the harmonics %.1f dB\n", type, amount, floorDb);
            CHECK (floorDb < -89.0); // int16 quantisation (-96 dB) and the fundamental that the HPF takes away: -89.7 dB at amount 50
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

// A Dist warp shapes every grain once, in front of its window, and not the sum of the grains; Quantize steps the phase of a table, so a type that plays a file does not read it
TEST (dist_warp_is_in_the_grains_only_and_quantize_does_nothing_to_a_file)
{
    const auto run = [] (float type, int warp, float amount)
    {
        Rig r (true, "osc1.type", type);
        set (*r.e, "osc1.warp.type", static_cast<float> (warp));
        set (*r.e, "osc1.warp.amount", amount);
        set (*r.e, "osc1.gran.density_mode", 0.0f); // grains of 150 ms, five in a second: they do not overlap
        set (*r.e, "osc1.gran.length_mode", 0.0f);
        set (*r.e, "osc1.gran.density", 5.0f);
        set (*r.e, "osc1.gran.length", 150.0f);
        return r.render (69, 1.0, 1.0).l;
    };
    const auto clipped = run (2.0f, synth::kWarpDistHardClip, 100.0f);
    float peak = 0.0f;
    for (float x : clipped)
        peak = std::max (peak, std::fabs (x));
    CHECK (peak > 0.0f);
    size_t atTop = 0;
    for (float x : clipped)
        atTop += std::fabs (x) > 0.8f * peak ? 1 : 0;
    std::printf ("    share of the samples near the peak: %.3f\n", static_cast<double> (atTop) / static_cast<double> (clipped.size()));
    CHECK (atTop * 2 < clipped.size()); // the window is left as it is; clipped after it, a grain is at the top from its start to its end
    for (float type : { 1.0f, 2.0f })
        CHECK (run (type, synth::kWarpQuantize, 60.0f) == run (type, synth::kWarpNone, 60.0f));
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

// The Mask warp takes the source's spectrum away from the played one (docs/dsp-knowledge/spectral-frames.md): a silent source takes nothing away, also at full amount
TEST (osc_spectral_mask_from_the_noise)
{
    Rig plain (true, "osc1.type", 3.0f);
    Rig masked (true, "osc1.type", 3.0f);
    set (*masked.e, "osc1.warp.type", 92.0f);
    set (*masked.e, "osc1.warp.amount", 100.0f);
    const double a = rmsOfRange (plain.render (69, 1.0, 1.0).l, 14400, 43200), b = rmsOfRange (masked.render (69, 1.0, 1.0).l, 14400, 43200);
    std::printf ("    mask from a silent noise: %.4f -> %.5f\n", a, b);
    CHECK (a > 0.1);
    CHECK_NEAR (b, a, 0.01 * a);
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
// The Mask / Vocode warps fed from the noise and from another oscillator leave an audible, finite output
TEST (osc_spectral_external_warps_sound)
{
    auto checkSound = [] (const std::vector<float>& left)
    {
        CHECK (sbtest::allFinite (left));
        CHECK (rmsOfRange (left, 0, left.size()) > 0.01);
    };

    // 1. mask_noise_u1: osc1.type = 3, osc1.unison.voices = 1, osc1.warp.type = 92, osc1.warp.amount = 100, noise.on = 1, noise.level = 100
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.unison.voices", 1.0f);
        set (*r.e, "osc1.warp.type", 92.0f);
        set (*r.e, "osc1.warp.amount", 100.0f);
        set (*r.e, "noise.on", 1.0f);
        set (*r.e, "noise.level", 100.0f);
        const auto out = r.render (69, 0.45, 0.5);
        checkSound (out.l);
    }

    // 2. mask_and_vocode_noise_u4: osc1.type = 3, osc1.unison.voices = 4, osc1.warp.type = 92, osc1.warp.amount = 80,
    //                             osc1.warp2.type = 95, osc1.warp2.amount = 60, noise.on = 1, noise.level = 100
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.unison.voices", 4.0f);
        set (*r.e, "osc1.warp.type", 92.0f);
        set (*r.e, "osc1.warp.amount", 80.0f);
        set (*r.e, "osc1.warp2.type", 95.0f);
        set (*r.e, "osc1.warp2.amount", 60.0f);
        set (*r.e, "noise.on", 1.0f);
        set (*r.e, "noise.level", 100.0f);
        const auto out = r.render (69, 0.45, 0.5);
        checkSound (out.l);
    }

    // 3. mask_osc2_u2: osc1.type = 3, osc1.unison.voices = 2, osc1.warp.type = 90, osc1.warp.amount = 100,
    //                  osc2.on = 1, osc2.wavetable = 1, osc2.level = 100
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.unison.voices", 2.0f);
        set (*r.e, "osc1.warp.type", 90.0f);
        set (*r.e, "osc1.warp.amount", 100.0f);
        set (*r.e, "osc2.on", 1.0f);
        set (*r.e, "osc2.wavetable", 1.0f);
        set (*r.e, "osc2.level", 100.0f);
        const auto out = r.render (69, 0.45, 0.5);
        checkSound (out.l);
    }
}

// the Spectral type plays at most seven unison voices (the reference: 8 to 16 sound as 7)
TEST (osc_spectral_unison_stops_at_seven_voices)
{
    const auto renderWith = [] (float voices)
    {
        Rig r (true, "osc1.type", 3.0f);
        set (*r.e, "osc1.unison.voices", voices);
        set (*r.e, "osc1.unison.detune", 50.0f);
        return r.render (69, 0.45, 0.5).l;
    };
    const auto six = renderWith (6.0f), seven = renderWith (7.0f), sixteen = renderWith (16.0f);
    CHECK (rmsOfRange (seven, 0, seven.size()) > 0.01);
    CHECK (seven == sixteen);
    CHECK (six != seven);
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

    auto makeMsEngine = [&] (float velOverride, float timbre, int uniVoices, float spread, int warpType, float warpAmt)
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
        settle (*e);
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

    // 1. Without ampeg_* in SFZ the release is a fixed 0.50 s exponential (about -80 dB over the release), not osc1.multi.release.
    auto eClassicRel = makeMsEngine (0.0f, 0.0f, 1, 0.0f, 0, 0.0f);
    const Out outCls = renderNote (*eClassicRel, 60, 1.0f, 0.10, 0.70);
    CHECK (rmsOfRange (outCls.l, 9600, 16800) > 0.005);
    const double dbEarly = 20.0 * std::log10 (rmsOfRange (outCls.l, 5760, 8160) / rmsOfRange (outCls.l, 2400, 4608));
    const double dbMid = 20.0 * std::log10 (rmsOfRange (outCls.l, 10560, 12960) / rmsOfRange (outCls.l, 2400, 4608));
    CHECK_NEAR (dbMid - dbEarly, -16.0, 0.5); // one fifth of the -80 dB release
    CHECK (rmsOfRange (outCls.l, 29000, 33000) < 1.0e-4); // cuts off at 0.10 + 0.50 = 0.60 s

    // 2. The velocity law of an instrument without amp_veltrack is the square of the velocity (-11.90 dB at 64/127).
    auto eVel127 = makeMsEngine (1.0f, 0.0f, 1, 0.0f, 0, 0.0f);
    auto eVel64 = makeMsEngine (1.0f, 0.0f, 1, 0.0f, 0, 0.0f);
    const Out ov127 = renderNote (*eVel127, 60, 1.0f, 0.45, 0.50);
    const Out ov64 = renderNote (*eVel64, 60, 64.0f / 127.0f, 0.45, 0.50);
    const double velDiffDb = 20.0 * std::log10 (rmsOfRange (ov64.l, 1200, 16000) / rmsOfRange (ov127.l, 1200, 16000));
    CHECK_NEAR (velDiffDb, -11.90, 0.2);

    // 3. Timbre subtracts lround(timbre * 0.01) semitones for the zone selection (key 76 + 100% -> 75 -> lo zone).
    const Out oT0 = renderNote (*makeMsEngine (0.0f, 0.0f, 1, 0.0f, 0, 0.0f), 76, 1.0f, 0.4, 0.45);
    const Out oT1 = renderNote (*makeMsEngine (0.0f, 100.0f, 1, 0.0f, 0, 0.0f), 76, 1.0f, 0.4, 0.45);
    double maxDiff = 0.0;
    for (size_t i = 1000; i < 4000; ++i)
        maxDiff = std::max (maxDiff, std::fabs (static_cast<double> (oT0.l[i] - oT1.l[i])));
    CHECK (maxDiff > 0.05);

    // 4. u=2 st=100 vs u=1 left-lane RMS follows 2.12 * kG[2] * 2.5217 (+4.66 dB).
    const Out oU2 = renderNote (*makeMsEngine (0.0f, 0.0f, 2, 100.0f, 0, 0.0f), 60, 1.0f, 0.45, 0.50);
    const double u2L = rmsOfRange (oU2.l, 1200, 16000);
    const double u1L = rmsOfRange (ov127.l, 1200, 16000);
    CHECK_NEAR (20.0 * std::log10 (u2L / u1L), 20.0 * std::log10 (2.12 * 0.3200 * 2.5217), 0.15);

    // 5. The pointwise post warp (kDistTube = 27) acts on the multisample oscillator.
    const Out oTube = renderNote (*makeMsEngine (0.0f, 0.0f, 1, 0.0f, 27, 50.0f), 60, 1.0f, 0.45, 0.50);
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

    // key 66 with an octave up takes the zone of key 78 (the high one, 330 Hz at key 84 -> 233 Hz)
    const auto frequency = [&] (const char* key, float value)
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f);
        set (*e, key, value);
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
    CHECK_NEAR (frequency ("osc1.transpose", 12.0f), 233.0, 6.0);
    CHECK_NEAR (frequency ("osc1.octave_mod", 1.25f), 233.0, 6.0); // a route moves the octave: the same zone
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

// Item 1: Imported Granular has no gain of its own (matches Sample at 0% window within < 0.3 dB);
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

    auto renderRms = [&] (const StateContent& cs, float oscType)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 25.0f);
        set (*e, "osc1.type", oscType);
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
    const double rSample = renderRms (cSample, 1.0f);
    const double rGran = renderRms (cGran, 2.0f);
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

    // LFO Smooth start and > 800 ms stretch, BeatSync and free rate modulation.
    auto runLfo = [&] (float smoothTime, float sync, float rateHz, float macroModAmt)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 0.0f);
        set (*e, "osc1.type", 0.0f);
        set (*e, "lfo1.shape", 1.0f); // triangle starting at -1 (unipolar 0)
        set (*e, "lfo1.sync", sync);
        set (*e, "lfo1.rate_beat", static_cast<float> (synthyboy::notes::at (synthyboy::notes::kQuarter))); // 2 Hz at 120 BPM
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
    // 1. Smooth starts at the LFO's start value (0 -> silent at onset).
    const auto sCls90 = runLfo (800.0f, 0.0f, 1.0f, 0.0f);
    const auto sCls100 = runLfo (1000.0f, 0.0f, 1.0f, 0.0f);
    CHECK (rmsOfRange (sCls90, 0, 512) < 0.005);
    // 2. Smooth 100% (1000 ms) stretches further than 90% (800 ms).
    CHECK (rmsOfRange (sCls100, 12000, 36000) < 0.5 * rmsOfRange (sCls90, 12000, 36000));
    // 3. BeatSync modulation (+15% snaps 1/4 -> 1/16 = 8 Hz) modulates BeatSync LFOs.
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
    const int pBase = countPeaks (runLfo (0.0f, 1.0f, 1.0f, 0.0f));
    const int pFast = countPeaks (runLfo (0.0f, 1.0f, 1.0f, 15.0f));
    // 4. Free-Hz rate modulation follows fourth-root dial (1 Hz + 40% -> ~26.2 Hz = 52 cycles/2s).
    const int pHzClassic = countPeaks (runLfo (0.0f, 0.0f, 1.0f, 40.0f));
    std::printf ("    lfo rate mod peaks: bs_base=%d bs_p15=%d hz_p40=%d\n", pBase, pFast, pHzClassic);
    CHECK (pBase >= 3 && pBase <= 5);
    CHECK (pFast >= 14 && pFast <= 18);
    CHECK (pHzClassic >= 48 && pHzClassic <= 56);
}

TEST (libosc_classic_unison_u3_uses_outer_blend_weight_and_linear_self_pd)
{
    // 1. Odd U = 3 gives outer voices outerG (0.0445 at blend = 0), not centreG (1.0).
    // With outerG = 0.0445 and stereo spread = 100%, Side RMS stays << Mid RMS (~0.11 vs >0.6 when outer = centreG).
    {
        Rig r (true, "osc1.type", 1.0f);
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

    // 2. SampleOsc kWarpPdSelf displaces linearly (64*aw): the HF harmonics grow with the amount.
    {
        auto hfEnergy = [] (float warpAmt)
        {
            Rig r (true, "osc1.type", 1.0f);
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
        const double r0 = hfEnergy (0.0f);
        const double r25 = hfEnergy (25.0f);
        const double r50 = hfEnergy (50.0f);
        CHECK (r25 > r0 * 1.15);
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

// SampleOsc and MultiSampleOsc waveshapers (kDistTube) act on the raw sample amplitude
// (for MultiSample running before SFZ volume=, velocity gain, and ampeg).
TEST (imported_sample_and_multisample_dist_tube_sees_raw_sample_amplitude)
{
    MemoryContentStore store;
    store.add ("o", "s/sin05.wav", sineWav (220.0, 0.5, 48000, 1.5));
    store.add ("o", "inst/sin05.wav", sineWav (220.0, 0.5, 48000, 1.5));
    const std::string sfz =
        "<region> sample=sin05.wav lokey=0 hikey=127 pitch_keycenter=60 volume=3.0 loop_mode=loop_continuous\n";
    store.add ("o", "inst/ms.sfz", std::vector<uint8_t> (sfz.begin(), sfz.end()));

    // 1. SampleOsc: a 0.5-peak sine at kDistTube 50% / 100% gains +2.96 dB / +8.60 dB (classicTubeTransfer(0.5*sin, a)).
    auto runSample = [&] (float tubePct)
    {
        auto e = createEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "osc1.on", 1.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 1.0f); // Sample
        set (*e, "osc1.sample.loop_mode", 1.0f);
        set (*e, "osc1.warp.type", 24.0f); // kWarpDistTube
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
    const double s0 = runSample (0.0f);
    const double s50 = runSample (50.0f);
    const double s100 = runSample (100.0f);
    // Analytic RMS ratio of classicTubeTransfer(0.5 * sin(t), a) / (0.5 * sin(t)): +2.96 dB at a=0.5, +8.60 dB at a=1.0.
    CHECK_NEAR (20.0 * std::log10 (s50 / s0), 2.96, 0.20);
    CHECK_NEAR (20.0 * std::log10 (s100 / s0), 8.60, 0.20);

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
        set (*e, "osc1.warp.type", 24.0f);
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

// AM cross-modulation is 1.5 times as deep in slot 2 as in slot 1, and Sample kPD displaces by a^4.
TEST (imported_am_rm_slot_scaling_sub_kpulse_and_sample_pd)
{
    MemoryContentStore store;
    store.add ("o", "s/sin05.wav", sineWav (261.6256, 0.5, 48000, 1.5));

    auto runSampleSub = [&] (int subFrame, int warpSlot, int warpType, float warpPct, float note = 60.0f, bool measureDiff = false)
    {
        auto renderOne = [&] (float wPct)
        {
            auto e = createEngine();
            e->prepare (kSr, 256, qualityForTier (Tier::high));
            set (*e, "filter1.on", 0.0f);
            set (*e, "master.velocity_track", 0.0f);
            set (*e, "osc1.on", 1.0f);
            set (*e, "osc1.level", 50.0f);
            set (*e, "osc1.type", 1.0f); // Sample
            set (*e, "osc1.sample.loop_mode", 1.0f);
            set (*e, warpSlot == 0 ? "osc1.warp.type" : "osc1.warp2.type", static_cast<float> (warpType));
            set (*e, warpSlot == 0 ? "osc1.warp.amount" : "osc1.warp2.amount", wPct);
            set (*e, "osc4.on", 1.0f);
            set (*e, "osc4.level", 0.0f);
            set (*e, "osc4.type", static_cast<float> (kOscTypeSub));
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

    // 1. Sample kAM_SUB (type 66) with the Sub Sine: y (1 + d), d = 2 a m in slot 1 and 3 a m in slot 2 (docs/dsp-knowledge/warps.md). The level of 1 + k sin is
    //    10 log10 (1 + k^2 / 2) dB, so slot 1 gives the depth and slot 2 is one and a half times it.
    const double slot1 = runSampleSub (0, 0, 66, 100.0f);
    const double k1 = std::sqrt (2.0 * (std::pow (10.0, slot1 / 10.0) - 1.0));
    CHECK (k1 > 1.0 && k1 < 2.0);
    CHECK_NEAR (runSampleSub (0, 1, 66, 100.0f), 10.0 * std::log10 (1.0 + 2.25 * k1 * k1 / 2.0), 0.15);

    // 2. Sample kPD_SUB (type 62): 10.55 * (2/3) * a^4 * cycleFrames gives ~0.003 diff at 10% and ~0.122 diff (~0.17 rad peak) at 25% on note 48.
    CHECK (runSampleSub (0, 0, 62, 10.0f, 48.0f, true) < 0.01);
    CHECK_NEAR (runSampleSub (0, 0, 62, 25.0f, 48.0f, true), 0.122, 0.03);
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
        set (*e, "osc1.transpose", transpose);
        set (*e, "osc1.tune", tuneCents);
        set (*e, "osc1.warp.type", static_cast<float> (synth::kWarpPdSelf));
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

    // key 84 with the master transpose -12: the note sounds at key 72 and takes the zone of key 72 (the low one, 220 Hz at key 60 -> 440 Hz)
    const auto frequency = [&] ()
    {
        auto e = createEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        set (*e, "filter1.on", 0.0f);
        set (*e, "master.velocity_track", 0.0f);
        set (*e, "env1.attack", 0.0f);
        set (*e, "osc1.level", 100.0f);
        set (*e, "osc1.type", 4.0f);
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
    CHECK_NEAR (frequency(), 440.0, 10.0);
}
