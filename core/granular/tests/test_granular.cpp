// SynthyBoy - core/granular tests: windows, density, pitch, scan, randomisation, loops, determinism, bounds.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/granular/granular.h"
#include "synthyboy/sampleosc/sample_data.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "test_runner.h"

using namespace synthyboy::granular;
using synthyboy::sampleosc::SampleData;

namespace
{
constexpr double kPi = 3.14159265358979323846;

/** A 2 s stereo-less sine at `hz` (44.1 kHz), as SampleData (with the mip levels). */
struct Tone
{
    SampleData data;
    explicit Tone (double hz, double seconds = 2.0)
    {
        std::vector<float> s (static_cast<size_t> (44100.0 * seconds));
        for (size_t i = 0; i < s.size(); ++i)
            s[i] = static_cast<float> (0.5 * std::sin (2.0 * kPi * hz * static_cast<double> (i) / 44100.0));
        data.loadFromFrames (s.data(), nullptr, static_cast<int64_t> (s.size()), 44100.0);
    }
};

std::vector<float> render (GranularVoice& v, const GrainParams& p, int frames, int block = 256, std::vector<float>* right = nullptr)
{
    std::vector<float> out, l (static_cast<size_t> (block)), r (static_cast<size_t> (block));
    for (int done = 0; done < frames; done += block)
    {
        v.process (p, l.data(), r.data(), block, nullptr);
        out.insert (out.end(), l.begin(), l.end());
        if (right != nullptr)
            right->insert (right->end(), r.begin(), r.end());
    }
    return out;
}

double rms (const std::vector<float>& x, size_t from = 0)
{
    double s = 0.0;
    for (size_t i = from; i < x.size(); ++i)
        s += static_cast<double> (x[i]) * x[i];
    return std::sqrt (s / static_cast<double> (std::max<size_t> (1, x.size() - from)));
}

/** Frequency of the strongest component by counting zero crossings. */
double crossingHz (const std::vector<float>& x, size_t from, size_t to)
{
    int n = 0;
    for (size_t i = from + 1; i < to; ++i)
        n += (x[i - 1] < 0.0f) != (x[i] < 0.0f) ? 1 : 0;
    return 0.5 * n * 44100.0 / static_cast<double> (to - from);
}
} // namespace

TEST (granular_windows_are_bounded_and_shaped)
{
    for (int s = 0; s < kNumWindowShapes; ++s)
        for (float amount : { 0.0f, 0.5f, 1.0f })
            for (float skew : { -1.0f, 0.0f, 1.0f })
                for (int i = 0; i <= 64; ++i)
                {
                    const float w = windowValue (static_cast<WindowShape> (s), static_cast<float> (i) / 64.0f, amount, skew);
                    CHECK (std::isfinite (w));
                    CHECK (w >= -0.3f && w <= 1.0001f);
                }
    CHECK_NEAR (windowValue (WindowShape::hann, 0.0f, 1.0f, 0.0f), 0.0, 1.0e-6);
    CHECK_NEAR (windowValue (WindowShape::hann, 0.5f, 1.0f, 0.0f), 1.0, 1.0e-3);
    CHECK_NEAR (windowValue (WindowShape::hann, 0.5f, 0.0f, 0.0f), 1.0, 1.0e-6); // amount 0: a rectangle
    CHECK (windowValue (WindowShape::hann, 0.25f, 1.0f, 0.0f) > 0.4f);
    // skew moves the peak: at x = 0.2 a window skewed to the start is louder than one skewed to the end
    CHECK (windowValue (WindowShape::hann, 0.2f, 1.0f, -1.0f) > windowValue (WindowShape::hann, 0.2f, 1.0f, 1.0f));
    CHECK (windowValue (WindowShape::expDec, 0.1f, 1.0f, 0.0f) > windowValue (WindowShape::expDec, 0.9f, 1.0f, 0.0f));
    CHECK (windowValue (WindowShape::expDecRev, 0.9f, 1.0f, 0.0f) > windowValue (WindowShape::expDecRev, 0.1f, 1.0f, 0.0f));
}

TEST (granular_plays_the_sample_at_the_pitch_ratio)
{
    Tone tone (440.0);
    const auto view = tone.data.view();
    for (double ratio : { 0.5, 1.0, 2.0 })
    {
        GranularVoice v;
        v.prepare (44100.0);
        GrainParams p;
        p.pitchRatio = static_cast<float> (ratio);
        p.densityHz = 60.0f;
        p.lengthSec = 0.08f;
        p.scanSpeed = 0.2f;
        v.noteOn (&view, p, 7u, 0.0f, true, 0.0f);
        const auto out = render (v, p, 22050);
        CHECK (rms (out, 4000) > 0.05);
        CHECK_NEAR (crossingHz (out, 4000, out.size() - 1000) / (440.0 * ratio), 1.0, 0.06);
    }
}

TEST (granular_scan_moves_the_play_head_and_zero_freezes_it)
{
    Tone tone (440.0, 4.0);
    const auto view = tone.data.view();
    GranularVoice v;
    v.prepare (44100.0);
    GrainParams p;
    p.scanSpeed = 1.0f;
    v.noteOn (&view, p, 3u, 0.0f, true, 0.0f);
    render (v, p, 44100);
    CHECK_NEAR (v.playhead(), 0.25, 0.01); // 1 s of 4 s
    p.scanSpeed = 0.0f;
    const double frozen = v.playhead();
    render (v, p, 8192);
    CHECK_NEAR (v.playhead(), frozen, 1.0e-9);
    p.scanSpeed = -1.0f;
    render (v, p, 22050);
    CHECK_NEAR (v.playhead(), frozen - 0.125, 0.01); // a negative rate reverses the head
}

TEST (granular_manual_mode_places_the_head)
{
    Tone tone (440.0, 4.0);
    const auto view = tone.data.view();
    GranularVoice v;
    v.prepare (44100.0);
    GrainParams p;
    p.manual = true;
    p.position = 0.5f;
    p.regionLo = 0.25f;
    p.regionHi = 0.75f;
    v.noteOn (&view, p, 3u, 0.0f, true, 0.0f);
    render (v, p, 4096);
    CHECK_NEAR (v.playhead(), 0.5, 1.0e-6);
    p.position = 1.0f;
    render (v, p, 256);
    CHECK_NEAR (v.playhead(), 0.75, 1.0e-6);
}

TEST (granular_density_sets_the_overlap_and_the_pool_limit)
{
    Tone tone (440.0);
    const auto view = tone.data.view();
    GranularVoice v;
    v.prepare (44100.0);
    GrainParams p;
    p.densityHz = 100.0f;
    p.lengthSec = 0.1f; // 10 grains overlap
    p.maxGrains = kMaxGrains;
    v.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
    render (v, p, 8192);
    const int full = v.activeGrains();
    CHECK (full >= 8 && full <= 12);
    GranularVoice limited;
    limited.prepare (44100.0);
    p.maxGrains = 3;
    limited.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
    render (limited, p, 8192);
    CHECK (limited.activeGrains() <= 3);
    // without jump start the first block has only a single grain
    GranularVoice soft;
    soft.prepare (44100.0);
    p.maxGrains = kMaxGrains;
    soft.noteOn (&view, p, 5u, 0.0f, false, 0.0f);
    std::vector<float> l (16), r (16);
    soft.process (p, l.data(), r.data(), 16, nullptr);
    CHECK_EQ (soft.activeGrains(), 1);
}

TEST (granular_randomisation_changes_the_sound_and_is_deterministic)
{
    Tone tone (440.0);
    const auto view = tone.data.view();
    GrainParams base;
    base.densityHz = 50.0f;
    base.lengthSec = 0.05f;
    base.scanSpeed = 0.1f;
    auto run = [&] (const GrainParams& p, uint32_t seed)
    {
        GranularVoice v;
        v.prepare (44100.0);
        v.noteOn (&view, p, seed, 0.0f, true, 0.0f);
        return render (v, p, 8192);
    };
    const auto a = run (base, 11u), b = run (base, 11u), c = run (base, 12u);
    CHECK (a == b); // same seed, same grains
    GrainParams pitch = base;
    pitch.randPitch = 7.0f;
    GrainParams pan = base;
    pan.randPan = 1.0f;
    GrainParams gain = base;
    gain.randGain = 1.0f;
    GrainParams offset = base;
    offset.randOffset = 1.0f;
    GrainParams dir = base;
    dir.randDir = 1.0f;
    GrainParams length = base;
    length.randLength = 0.8f;
    GrainParams win = base;
    win.randWindow = 1.0f;
    for (const GrainParams* p : { &pitch, &pan, &gain, &offset, &dir, &length, &win })
    {
        const auto x = run (*p, 11u);
        CHECK (x != a);
        for (float s : x)
            CHECK (std::isfinite (s));
    }
    (void) c;
    // random pan: the two channels differ; no pan: they are equal on a mono sample
    GranularVoice v;
    v.prepare (44100.0);
    v.noteOn (&view, pan, 1u, 0.0f, true, 0.0f);
    std::vector<float> right;
    const auto left = render (v, pan, 4096, 256, &right);
    CHECK (left != right);
    GranularVoice w;
    w.prepare (44100.0);
    w.noteOn (&view, base, 1u, 0.0f, true, 0.0f);
    std::vector<float> right2;
    const auto left2 = render (w, base, 4096, 256, &right2);
    CHECK (left2 == right2);
}

TEST (granular_reverse_grains_play_backwards_and_loop_modes_keep_the_head_in_range)
{
    // a rising ramp: forward grains rise, reversed grains fall
    std::vector<float> ramp (44100);
    for (size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = static_cast<float> (i) / static_cast<float> (ramp.size());
    SampleData data;
    data.loadFromFrames (ramp.data(), nullptr, static_cast<int64_t> (ramp.size()), 44100.0);
    const auto view = data.view();
    GrainParams p;
    p.densityHz = 2.0f;
    p.lengthSec = 0.4f;
    p.scanSpeed = 0.0f;
    p.manual = true;
    p.position = 0.5f;
    p.windowAmount = 0.0f;
    GranularVoice fw, bw;
    fw.prepare (44100.0);
    bw.prepare (44100.0);
    fw.noteOn (&view, p, 1u, 0.0f, false, 0.0f);
    p.randDir = 1.0f;
    bw.noteOn (&view, p, 1u, 0.0f, false, 0.0f);
    GrainParams pf = p;
    pf.randDir = 0.0f;
    const auto f = render (fw, pf, 8192), b = render (bw, p, 8192);
    CHECK (f[6000] > f[1000]);
    CHECK (b[6000] < b[1000]);

    for (auto mode : { synthyboy::sampleosc::LoopMode::forward, synthyboy::sampleosc::LoopMode::pingPong, synthyboy::sampleosc::LoopMode::reverse,
                       synthyboy::sampleosc::LoopMode::tailed })
    {
        GrainParams q;
        q.loopMode = mode;
        q.loopLo = 0.25f;
        q.loopHi = 0.75f;
        q.scanSpeed = 3.0f;
        q.loopGrains = true;
        q.loopCrossfade = 0.1f;
        GranularVoice v;
        v.prepare (44100.0);
        v.noteOn (&view, q, 9u, 0.0f, true, 0.0f);
        double lo = 1.0, hi = 0.0;
        for (int i = 0; i < 40; ++i)
        {
            std::vector<float> l (512), r (512);
            v.process (q, l.data(), r.data(), 512, nullptr);
            for (float s : l)
                CHECK (std::isfinite (s));
            if (i == 20 && mode == synthyboy::sampleosc::LoopMode::tailed)
                v.releaseLoop();
            if (i >= 10 && (mode != synthyboy::sampleosc::LoopMode::tailed || i < 20))
            {
                lo = std::min (lo, v.playhead());
                hi = std::max (hi, v.playhead());
            }
        }
        CHECK (lo >= 0.25 - 1.0e-6);
        CHECK (hi <= 0.75 + 1.0e-6);
    }
    // one shot: the cloud ends after the head ran out and the grains are over
    GrainParams o;
    o.scanSpeed = 8.0f;
    o.lengthSec = 0.02f;
    GranularVoice v;
    v.prepare (44100.0);
    v.noteOn (&view, o, 1u, 0.0f, true, 0.0f);
    render (v, o, 44100);
    CHECK (! v.isActive());
}

TEST (granular_extreme_settings_stay_finite_and_bounded)
{
    Tone tone (1000.0, 1.0);
    const auto view = tone.data.view();
    GrainParams p;
    p.densityHz = 1000.0f;
    p.lengthSec = 4.0f;
    p.maxGrains = kMaxGrains;
    p.pitchRatio = 8.0f;
    p.randPitch = 24.0f;
    p.randOffset = p.randDir = p.randLength = p.randPan = p.randGain = p.randWindow = p.randSkew = 1.0f;
    p.scanSpeed = 8.0f;
    p.windowAmount = 1.0f;
    p.windowSkew = 1.0f;
    p.loopMode = synthyboy::sampleosc::LoopMode::forward;
    p.loopGrains = true;
    for (int shape = 0; shape < kNumWindowShapes; ++shape)
    {
        p.shape = static_cast<WindowShape> (shape);
        GranularVoice v;
        v.prepare (48000.0);
        v.noteOn (&view, p, 77u, 0.5f, true, 1.0f);
        std::vector<float> l (333), r (333);
        for (int i = 0; i < 40; ++i)
        {
            v.process (p, l.data(), r.data(), 333, nullptr);
            for (int k = 0; k < 333; ++k)
            {
                CHECK (std::isfinite (l[k]) && std::isfinite (r[k]));
                CHECK (std::fabs (l[k]) <= 16.0f && std::fabs (r[k]) <= 16.0f);
            }
        }
    }
    // tiny region, zero density, no sample
    GrainParams q;
    q.densityHz = 0.0f;
    q.regionLo = q.regionHi = 0.5f;
    GranularVoice v;
    v.prepare (44100.0);
    v.noteOn (&view, q, 1u, 0.0f, true, 0.0f);
    std::vector<float> l (64), r (64);
    v.process (q, l.data(), r.data(), 64, nullptr);
    GranularVoice none;
    none.prepare (44100.0);
    none.noteOn (nullptr, q, 1u, 0.0f, true, 0.0f);
    none.process (q, l.data(), r.data(), 64, nullptr);
    CHECK (! none.isActive());
    CHECK_EQ (l[10], 0.0f);
}

TEST (granular_block_size_does_not_change_the_sound)
{
    Tone tone (330.0);
    const auto view = tone.data.view();
    GrainParams p;
    p.densityHz = 40.0f;
    p.lengthSec = 0.06f;
    p.randPitch = 2.0f;
    p.randPan = 0.5f;
    p.scanSpeed = 0.5f;
    auto run = [&] (int block)
    {
        GranularVoice v;
        v.prepare (44100.0);
        v.noteOn (&view, p, 21u, 0.25f, true, 0.0f);
        return render (v, p, 4096, block);
    };
    const auto a = run (64), b = run (512);
    double worst = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        worst = std::max (worst, static_cast<double> (std::fabs (a[i] - b[i])));
    CHECK (worst < 1.0e-4);
}

// The grain kernels against the reference loop (setReferenceKernels (true)) and against each other: over every window shape, pitch ratios that use the mip levels, loop grains with the
// crossfade, reversed and randomised grains, pointwise warps, a rate modulation, and stereo. The vector form (setVectorKernels) reads
// at positions counted in integers and agrees with the scalar form to rounding; the kernel and the reference loop agree to rounding.
namespace
{
/** Equal to rounding: 2e-5, about the last bits of a sum of some tens of grains read at fractions of 24 bits. */
bool nearlyEqual (const std::vector<float>& a, const std::vector<float>& b)
{
    for (size_t i = 0; i < a.size(); ++i)
        if (! (std::fabs (a[i] - b[i]) < 2.0e-5f))
            return false;
    return true;
}
float testShape (int type, float x, float amount) { return type == 0 ? std::tanh (x * (1.0f + 4.0f * amount)) : std::round (x * (2.0f + 30.0f * amount)) / (2.0f + 30.0f * amount); }
}
TEST (granular_kernels_agree_with_each_other_and_with_the_reference_loop)
{
    Tone mono (220.0, 1.5);
    SampleData stereo;
    {
        std::vector<float> l (66000), r (66000);
        for (size_t i = 0; i < l.size(); ++i)
        {
            l[i] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 330.0 * static_cast<double> (i) / 44100.0));
            r[i] = static_cast<float> (0.4 * std::sin (2.0 * kPi * 551.0 * static_cast<double> (i) / 44100.0) + 0.1 * std::sin (0.37 * static_cast<double> (i)));
        }
        stereo.loadFromFrames (l.data(), r.data(), static_cast<int64_t> (l.size()), 44100.0);
    }
    int blocks = 0, vectorDifferent = 0;
    double worstRelative = 0.0;
    for (int variant = 0; variant < 4; ++variant)
        for (int shape = 0; shape < kNumWindowShapes; ++shape)
            for (float pitch : { 0.7f, 1.0f, 2.9f, 9.5f })
            {
                const auto view = variant % 2 == 0 ? mono.data.view() : stereo.view();
                GrainParams p;
                p.shape = static_cast<WindowShape> (shape);
                p.windowAmount = 0.8f;
                p.windowSkew = variant == 1 ? 0.6f : -0.3f;
                p.pitchRatio = pitch;
                p.densityHz = 70.0f;
                p.lengthSec = 0.09f;
                p.maxGrains = 24;
                p.scanSpeed = 0.5f;
                p.loopMode = variant >= 2 ? LoopMode::forward : LoopMode::none;
                p.loopLo = 0.2f;
                p.loopHi = 0.7f;
                p.loopGrains = variant >= 2;
                p.loopCrossfade = 0.3f;
                p.randOffset = 0.3f;
                p.randDir = variant == 3 ? 0.5f : 0.0f;
                p.randPitch = 2.0f;
                p.randLength = 0.3f;
                p.randPan = 0.6f;
                p.randGain = 0.3f;
                p.randWindow = 0.2f;
                p.randSkew = 0.2f;
                p.manual = variant == 0 && shape % 2 == 0;   // the head placed: the spawns come from the timer (the reference tests every sample)
                p.position = 0.4f;
                if (variant == 1 || variant == 3)
                {
                    p.shapeFn = &testShape;
                    p.shapeType[0] = 0;
                    p.shapeType[1] = 1;
                    p.shapeAmount[0] = 0.5f;
                    p.shapeAmount[1] = 0.4f;
                    p.randWarp[0] = 0.2f;
                }
                // variant 0 and 2 plain (the vector form runs; 2 is looped, so it does not), 1 and 3 with the warps (it does not): the plain ones need a second set with nothing but the read
                GranularVoice vec, scalar, reference;
                for (GranularVoice* v : { &vec, &scalar, &reference })
                    v->prepare (44100.0);
                scalar.setVectorKernels (false);
                reference.setReferenceKernels (true);
                for (GranularVoice* v : { &vec, &scalar, &reference })
                    v->noteOn (&view, p, 99u + static_cast<uint32_t> (shape), 0.3f, true, 0.1f);
                std::vector<float> rate (128);
                for (size_t i = 0; i < 128; ++i)
                    rate[i] = 1.0f + 0.5f * static_cast<float> (std::sin (0.2 * static_cast<double> (i)));
                for (int block = 0; block < 60; ++block)
                {
                    const int n = block % 2 == 0 ? 128 : 53;
                    std::vector<float> aL (128), aR (128), bL (128), bR (128), cL (128), cR (128);
                    const float* rm = variant == 2 && block % 3 == 0 ? rate.data() : nullptr;
                    vec.process (p, aL.data(), aR.data(), n, rm);
                    scalar.process (p, bL.data(), bR.data(), n, rm);
                    reference.process (p, cL.data(), cR.data(), n, rm);
                    ++blocks;
                    if (! nearlyEqual (aL, bL) || ! nearlyEqual (aR, bR) || vec.activeGrains() != reference.activeGrains())
                        ++vectorDifferent;
                    double peak = 0.1, worst = 0.0;   // (a nearly silent block counts against -20 dB)
                    for (size_t i = 0; i < 128; ++i)
                    {
                        peak = std::max ({ peak, static_cast<double> (std::fabs (cL[i])), static_cast<double> (std::fabs (cR[i])) });
                        worst = std::max ({ worst, static_cast<double> (std::fabs (aL[i] - cL[i])), static_cast<double> (std::fabs (aR[i] - cR[i])) });
                    }
                    worstRelative = std::max (worstRelative, worst / peak);
                }
            }
    CHECK (blocks > 1000);
    CHECK_EQ (vectorDifferent, 0);
    CHECK (worstRelative < 2.0e-4);
    std::printf ("    grain kernels: vector against scalar %d of %d blocks differ; kernel against reference: largest difference %.3g of the block's peak\n", vectorDifferent, blocks, worstRelative);
}

// Plain grains (no warp, no loop wrap, no rate modulation) so that the vector form really runs: it must agree with the scalar form over a long play.
TEST (granular_vector_form_agrees_with_the_scalar_form_on_plain_grains)
{
    Tone mono (220.0, 2.0);
    int different = 0, blocks = 0;
    for (float pitch : { 0.5f, 1.0f, 1.7f, 5.0f })
        for (int skewed = 0; skewed < 2; ++skewed)
        {
            const auto view = mono.data.view();
            GrainParams p;
            p.pitchRatio = pitch;
            p.densityHz = 90.0f;
            p.lengthSec = 0.12f;
            p.maxGrains = 32;
            p.scanSpeed = 0.3f;
            p.windowSkew = skewed != 0 ? 0.5f : 0.0f;
            p.randOffset = 0.5f;
            p.randDir = 0.3f;
            p.randPan = 0.5f;
            p.shapeFn = &testShape;   // the engine always hands the function over; no slot has a type, so no warp plays and the vector form may run
            GranularVoice vec, scalar;
            vec.prepare (44100.0);
            scalar.prepare (44100.0);
            scalar.setVectorKernels (false);
            vec.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
            scalar.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
            for (int block = 0; block < 400; ++block)
            {
                std::vector<float> aL (128), aR (128), bL (128), bR (128);
                vec.process (p, aL.data(), aR.data(), 128, nullptr);
                scalar.process (p, bL.data(), bR.data(), 128, nullptr);
                ++blocks;
                if (! nearlyEqual (aL, bL) || ! nearlyEqual (aR, bR))
                    ++different;
            }
        }
    CHECK (blocks == 3200);
    CHECK_EQ (different, 0);
}

// The grains the plain kernel does not take (pointwise warp, rate modulation, phase distortion, loop wrap and crossfade, both directions) run four samples at a time: the bits of the
// per sample loop. The times printed are those of the two forms on this machine.
TEST (granular_four_wide_form_gives_the_bits_of_the_per_sample_loop)
{
    std::vector<float> l (66000), r (66000);
    for (size_t i = 0; i < l.size(); ++i)
    {
        l[i] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 330.0 * static_cast<double> (i) / 44100.0));
        r[i] = static_cast<float> (0.4 * std::sin (2.0 * kPi * 551.0 * static_cast<double> (i) / 44100.0) + 0.1 * std::sin (0.37 * static_cast<double> (i)));
    }
    SampleData stereo;
    stereo.loadFromFrames (l.data(), r.data(), static_cast<int64_t> (l.size()), 44100.0);
    const auto view = stereo.view();
    constexpr int kBlocks = 1500;
    std::vector<double> shift (128);
    std::vector<float> rate (128);
    for (size_t i = 0; i < 128; ++i)
    {
        shift[i] = 40.0 * std::sin (0.11 * static_cast<double> (i));
        rate[i] = 1.6f * static_cast<float> (std::sin (0.07 * static_cast<double> (i)));   // passes a mip level and turns the read round
    }
    const char* const names[] = { "pointwise warp", "rate modulation", "phase distortion", "loop crossfade" };
    for (int variant = 0; variant < 4; ++variant)
    {
        GrainParams p;
        p.densityHz = 60.0f;
        p.lengthSec = 0.3f;
        p.pitchRatio = 1.3f;
        p.randDir = 0.5f;
        p.randPitch = 1.0f;
        p.randOffset = 0.4f;
        p.windowSkew = 0.3f;
        if (variant == 0)
        {
            p.shapeFn = &testShape;
            p.shapeType[0] = 0;
            p.shapeAmount[0] = 0.5f;
        }
        if (variant == 2)
            p.shift = shift.data();
        if (variant == 3)
        {
            p.loopMode = LoopMode::forward;
            p.loopGrains = true;
            p.loopLo = 0.3f;
            p.loopHi = 0.5f;
            p.loopCrossfade = 0.4f;
        }
        const std::vector<float> still (128, 0.0f);   // (a modulation of nothing: the plain kernel, which agrees to rounding only, stays out)
        const float* mod = variant == 1 ? rate.data() : (variant == 3 ? still.data() : nullptr);
        std::vector<float> out[2];
        double ms[2] = { 1.0e9, 1.0e9 };
        for (int take = 0; take < 10; ++take)   // the best of five takes per form
        {
            const int form = take % 2;
            GranularVoice v;
            v.prepare (44100.0);
            v.setVectorKernels (form == 0);
            v.noteOn (&view, p, 11u, 0.0f, true, 0.3f);
            out[form].resize (2 * 128 * kBlocks);
            const auto from = std::chrono::steady_clock::now();
            for (int b = 0; b < kBlocks; ++b)
                v.process (p, out[form].data() + 256 * b, out[form].data() + 256 * b + 128, b % 3 == 0 ? 127 : 128, mod);
            ms[form] = std::min (ms[form], std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count());
        }
        int different = 0;
        for (size_t i = 0; i < out[0].size(); ++i)
            different += out[0][i] != out[1][i] ? 1 : 0;
        CHECK_EQ (different, 0);
        CHECK (rms (out[0]) > 0.01);
        std::printf ("    %-16s four wide %6.1f ms, per sample %6.1f ms (%.2f x)\n", names[variant], ms[0], ms[1], ms[1] / ms[0]);
    }
}

// A long grain takes its window from a line between two values eight samples apart: against the value of every sample, for every shape at its steepest usual setting.
TEST (granular_window_ramps_of_long_grains_stay_below_hearing)
{
    Tone mono (220.0, 2.0);
    const auto view = mono.data.view();
    for (int shape = 0; shape < kNumWindowShapes; ++shape)
        for (float amount : { 0.5f, 1.0f })
        {
            GrainParams p;
            p.shape = static_cast<WindowShape> (shape);
            p.windowAmount = amount;
            p.densityHz = 20.0f;
            p.lengthSec = shape % 2 == 0 ? 0.4f : 1.5f;
            p.scanSpeed = 0.2f;
            GranularVoice vec, scalar;
            vec.prepare (44100.0);
            scalar.prepare (44100.0);
            scalar.setVectorKernels (false);
            vec.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
            scalar.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
            double error = 0.0, power = 0.0;
            for (int block = 0; block < 1500; ++block)
            {
                std::vector<float> aL (32), aR (32), bL (32), bR (32);
                vec.process (p, aL.data(), aR.data(), 32, nullptr);
                scalar.process (p, bL.data(), bR.data(), 32, nullptr);
                for (size_t i = 0; i < 32; ++i)
                {
                    error += static_cast<double> ((aL[i] - bL[i]) * (aL[i] - bL[i]));
                    power += static_cast<double> (bL[i] * bL[i]);
                }
            }
            const double db = 10.0 * std::log10 (error / power + 1.0e-30);
            std::printf ("    shape %d amount %.1f: %.0f dB\n", shape, static_cast<double> (amount), db);
            CHECK (power > 0.0 && db < -72.0);
        }
}

// Rank 17: loop grains crossfade is continuous for non-periodic material (decisive test from analysis Q7)
TEST (granular_loop_grains_crossfade_boundary)
{
    // Q7.1: Non-periodic FM cosine + linear DC ramp, 2.0 s at 44.1 kHz
    const double sampleRate = 44100.0;
    const int totalFrames = static_cast<int> (sampleRate * 2.0); // 88200 frames
    std::vector<float> sampleData (static_cast<size_t> (totalFrames));
    for (size_t i = 0; i < sampleData.size(); ++i)
    {
        const double t = static_cast<double> (i) / sampleRate;
        const double phase = 2.0 * kPi * (173.3 * t + 241.7 * t * t);
        sampleData[i] = static_cast<float> (0.25 * std::cos (phase) + 0.30 * (1.0 - 1.5 * t));
    }

    SampleData sample;
    sample.loadFromFrames (sampleData.data(), nullptr, totalFrames, sampleRate);
    const auto view = sample.view();

    float maxSampleStep = 0.0f;
    for (size_t i = 1; i < sampleData.size(); ++i)
        maxSampleStep = std::max (maxSampleStep, std::fabs (sampleData[i] - sampleData[i - 1]));

    const float wrapLimit = 1.15f * maxSampleStep;
    const float regionLimit = 1.25f * maxSampleStep;

    struct TestCase
    {
        const char* name;
        float loopLo;
        float loopHi;
        bool isBitIdentityCase;
    };

    const TestCase cases[] = {
        { "A (loopLo = 0.0, loopHi = 0.5: no pre-roll, post-roll exists: F2/R1)", 0.0f, 0.5f, false },
        { "B (loopLo = 0.25, loopHi = 0.75: both exist: F1/R1)", 0.25f, 0.75f, true },
        { "C (loopLo = 0.5, loopHi = 0.9999: pre-roll exists, no post-roll: F1/R2)", 0.5f, 0.9999f, false }
    };

    for (const auto& tc : cases)
    {
        // Q7.2: Grain parameters
        GrainParams p;
        p.loopMode = LoopMode::forward;
        p.loopLo = tc.loopLo;
        p.loopHi = tc.loopHi;
        p.loopGrains = true;
        p.loopCrossfade = 0.1f;
        p.densityHz = 0.5f;
        p.maxGrains = 1;
        p.lengthSec = 1.0f;
        p.gain = 1.0f;
        p.windowAmount = 0.0f;
        p.manual = true;
        p.scanSpeed = 0.0f;
        p.pitchRatio = 1.0f;
        p.regionLo = 0.0f;
        p.regionHi = 1.0f;

        // Forward grains: start just before loopHi, crossing into loopLo at i_wrap = 4410
        p.randDir = 0.0f;
        p.position = tc.loopHi - 0.05f;
        GranularVoice vf;
        vf.prepare (sampleRate);
        vf.noteOn (&view, p, 1u, 0.0f, true, 0.0f);
        std::vector<float> rightFwd;
        auto outFwd = render (vf, p, 12000, 256, &rightFwd);
        outFwd.resize (12000);
        rightFwd.resize (12000);

        // Q7.3: Tight wrap window [i_wrap - 8, i_wrap + 8] = [4402, 4418]
        const int iWrapFwd = 4410;
        float maxJumpWrapFwd = 0.0f;
        for (int i = iWrapFwd - 8; i <= iWrapFwd + 8; ++i)
            maxJumpWrapFwd = std::max (maxJumpWrapFwd, std::fabs (outFwd[static_cast<size_t> (i)] - outFwd[static_cast<size_t> (i - 1)]));

        // Full crossfade + wrap region [1000, 9000]
        float maxJumpRegionFwd = 0.0f;
        for (size_t i = 1000; i <= 9000; ++i)
            maxJumpRegionFwd = std::max (maxJumpRegionFwd, std::fabs (outFwd[i] - outFwd[i - 1]));

        // Q7.5: Bit-identity case for B-Fwd (F1): compare kernel and reference, print checksum
        double f1SumKernel = 0.0;
        double f1SumRef = 0.0;
        if (tc.isBitIdentityCase)
        {
            GranularVoice vfRef;
            vfRef.prepare (sampleRate);
            vfRef.setReferenceKernels (true);
            vfRef.noteOn (&view, p, 1u, 0.0f, true, 0.0f);
            std::vector<float> rightRef;
            auto outFwdRef = render (vfRef, p, 12000, 256, &rightRef);
            outFwdRef.resize (12000);
            rightRef.resize (12000);

            for (float s : outFwd)
                f1SumKernel += static_cast<double> (s);

            for (float s : outFwdRef)
                f1SumRef += static_cast<double> (s);
        }

        // Reverse grains: start just after loopLo, crossing into loopHi at i_wrap = 4411
        p.randDir = 1.0f;
        p.position = tc.loopLo + 0.05f;
        GranularVoice vr;
        vr.prepare (sampleRate);
        vr.noteOn (&view, p, 1u, 0.0f, true, 0.0f);
        std::vector<float> rightRev;
        auto outRev = render (vr, p, 12000, 256, &rightRev);
        outRev.resize (12000);
        rightRev.resize (12000);

        // Q7.3: Tight wrap window [i_wrap - 8, i_wrap + 8] = [4403, 4419]
        const int iWrapRev = 4411;
        float maxJumpWrapRev = 0.0f;
        for (int i = iWrapRev - 8; i <= iWrapRev + 8; ++i)
            maxJumpWrapRev = std::max (maxJumpWrapRev, std::fabs (outRev[static_cast<size_t> (i)] - outRev[static_cast<size_t> (i - 1)]));

        // Full crossfade + wrap region [1000, 9000]
        float maxJumpRegionRev = 0.0f;
        for (size_t i = 1000; i <= 9000; ++i)
            maxJumpRegionRev = std::max (maxJumpRegionRev, std::fabs (outRev[i] - outRev[i - 1]));

        std::printf ("    case %s:\n", tc.name);
        if (tc.isBitIdentityCase)
            std::printf ("F1-CHECKSUM: %#.9g (ref: %#.9g)\n", f1SumKernel, f1SumRef);
        std::printf ("      sample max step: %f, wrap limit: %f, region limit: %f\n",
                     maxSampleStep, wrapLimit, regionLimit);
        std::printf ("      forward wrap jump: %f (ratio: %.3fx), region jump: %f (ratio: %.3fx)\n",
                     maxJumpWrapFwd, maxJumpWrapFwd / maxSampleStep,
                     maxJumpRegionFwd, maxJumpRegionFwd / maxSampleStep);
        std::printf ("      reverse wrap jump: %f (ratio: %.3fx), region jump: %f (ratio: %.3fx)\n",
                     maxJumpWrapRev, maxJumpWrapRev / maxSampleStep,
                     maxJumpRegionRev, maxJumpRegionRev / maxSampleStep);

        CHECK (maxJumpWrapFwd <= wrapLimit);
        CHECK (maxJumpRegionFwd <= regionLimit);
        CHECK (maxJumpWrapRev <= wrapLimit);
        CHECK (maxJumpRegionRev <= regionLimit);
    }
}

// granular_mip_selection_blocks_fractional_octave_aliasing
// Reuses helper types, includes, set-up calls and check macros from granular_loop_grains_crossfade_boundary (lines 691-765)
TEST (granular_mip_selection_blocks_fractional_octave_aliasing)
{
    const double sampleRate = 44100.0;
    constexpr int kFrames = 8192;
    std::vector<float> sineData (kFrames);
    for (int i = 0; i < kFrames; ++i)
        sineData[static_cast<size_t> (i)] = static_cast<float> (std::sin (2.0 * kPi * 18000.0 * static_cast<double> (i) / sampleRate));

    SampleData sample;
    CHECK (sample.loadFromFrames (sineData.data(), nullptr, kFrames, sampleRate));
    CHECK (sample.numMipLevels() >= 2);
    const auto view = sample.view();

    GrainParams p;
    p.pitchRatio = 1.8f;
    p.densityHz = 4.0f;
    p.lengthSec = 0.5f;
    p.maxGrains = 1;
    p.windowAmount = 0.0f;
    p.manual = true;
    p.position = 0.1f;
    p.loopMode = LoopMode::forward;
    p.loopGrains = true;
    p.loopLo = 0.0f;
    p.loopHi = 1.0f;
    p.gain = 1.0f;

    GranularVoice voice;
    voice.prepare (sampleRate);
    voice.noteOn (&view, p, 1u, 0.0f, true, 0.0f);

    constexpr int kRenderLen = 4096;
    auto rendered = render (voice, p, kRenderLen, 256);
    rendered.resize (kRenderLen);

    const double measuredRms = rms (rendered, 512);
    const double unattenuatedRms = 0.7071;
    const double rejectionDb = 20.0 * std::log10 (std::max (measuredRms / unattenuatedRms, 1e-12));

    // BEFORE FIX: floor(log2(1.8)) = floor(0.848) = 0 (mip 0) -> rejectionDb ≈ 0 dB (rms ≈ 0.707).
    // AFTER FIX:  ceil(0.848) = 1 (mip 1) -> rejectionDb < -40 dB (rms < 0.007).
    CHECK (rejectionDb < -35.0);

    // Also render at pitchRatio = 1.0f and print GRANMIP-CHECKSUM (sum of abs + last 8 samples, %.9g) for unity bit-identity.
    GrainParams pUnity = p;
    pUnity.pitchRatio = 1.0f;

    GranularVoice voiceUnity;
    voiceUnity.prepare (sampleRate);
    voiceUnity.noteOn (&view, pUnity, 1u, 0.0f, true, 0.0f);

    auto renderedUnity = render (voiceUnity, pUnity, kRenderLen, 256);
    renderedUnity.resize (kRenderLen);

    double sumAbs = 0.0;
    for (float s : renderedUnity)
        sumAbs += static_cast<double> (std::fabs (s));
    std::printf ("GRANMIP-CHECKSUM: %.9g", sumAbs);
    for (int i = kRenderLen - 8; i < kRenderLen; ++i)
        std::printf (" [%d]=%.9g", i, static_cast<double> (renderedUnity[static_cast<size_t> (i)]));
    std::printf ("\n");
}


// A pitch change across a mip boundary (ratio 2: level 1 below, level 2 above) does not switch the level inside a sounding grain: a grain keeps the rate and the level it was
// spawned with (Grain::mip), so the new level only enters with the next grain, under that grain's window, from zero. Two clouds with the same seed, one stays at ratio 1.9, the
// other goes to 2.1 at a block boundary: they are the same bits until the first grain spawned after the change, and from there the difference grows as that grain's window opens.
// (With per sample rate modulation, `rateMod`, the level is picked per sample and does switch inside a grain; see docs/dsp-knowledge/antialiasing.md "Mip level blend".)
TEST (granular_pitch_change_across_a_mip_boundary_enters_with_new_grains_only)
{
    Tone tone (9000.0); // level 1 keeps it (band 11 kHz), level 2 does not (5.5 kHz)
    const auto view = tone.data.view();
    CHECK (tone.data.numMipLevels() >= 3);
    GrainParams p;
    p.pitchRatio = 1.9f;
    p.densityHz = 20.0f;
    p.lengthSec = 0.1f;
    p.windowAmount = 1.0f;
    p.manual = true;
    p.position = 0.3f;
    GranularVoice a, b;
    a.prepare (44100.0);
    b.prepare (44100.0);
    a.noteOn (&view, p, 7u, 0.0f, true, 0.0f);
    b.noteOn (&view, p, 7u, 0.0f, true, 0.0f);
    constexpr int kBlock = 64, kBlocks = 400, kChange = 150;
    std::vector<float> ya, yb, l (kBlock), r (kBlock);
    for (int blk = 0; blk < kBlocks; ++blk)
    {
        GrainParams pb = p;
        pb.pitchRatio = blk >= kChange ? 2.1f : 1.9f;
        a.process (p, l.data(), r.data(), kBlock, nullptr);
        ya.insert (ya.end(), l.begin(), l.end());
        b.process (pb, l.data(), r.data(), kBlock, nullptr);
        yb.insert (yb.end(), l.begin(), l.end());
    }
    size_t firstDiff = ya.size();
    for (size_t i = 0; i < ya.size(); ++i)
        if (std::memcmp (&ya[i], &yb[i], 4) != 0)
        {
            firstDiff = i;
            break;
        }
    double early = 0.0, late = 0.0, peak = 0.0;
    for (size_t i = firstDiff; i < ya.size(); ++i)
    {
        const double d = std::fabs (static_cast<double> (ya[i]) - yb[i]);
        if (i < firstDiff + 64)
            early = std::max (early, d);
        late = std::max (late, d);
        peak = std::max (peak, std::fabs (static_cast<double> (ya[i])));
    }
    std::printf ("GRANMIP-BOUNDARY change at sample %d, first difference at %zu, largest difference in its first 64 samples %.3g, later %.3g (output peak %.3g)\n", kChange * kBlock,
                 firstDiff, early, late, peak);
    CHECK (firstDiff >= static_cast<size_t> (kChange * kBlock)); // nothing that sounded at the change was touched
    CHECK (firstDiff < ya.size());
    CHECK (peak > 0.1);
    CHECK (early < 0.01 * peak);  // the first grain of the new level starts under its window (Hann, 4410 samples: 0.002 after 64 samples)
    CHECK (late > 0.2 * peak);    // and the two clouds do become different sounds
}

TEST (granular_ping_pong_scans_forward_into_loop_when_start_is_below_loop_start)
{
    Tone tone (440.0, 2.0);
    const auto view = tone.data.view();
    GrainParams q;
    q.loopMode = synthyboy::sampleosc::LoopMode::pingPong;
    q.loopLo = 0.25f;
    q.loopHi = 0.75f;
    q.scanSpeed = 1.0f;
    GranularVoice v;
    v.prepare (44100.0);
    v.noteOn (&view, q, 3u, 0.0f, false, 0.0f);
    std::vector<float> l (512), r (512);
    v.process (q, l.data(), r.data(), 512, nullptr);
    // Head started at 0.0 and must move gradually forward toward 0.25 rather than reflecting to 0.50 on block 0.
    CHECK (v.playhead() < 0.05);
    double maxHead = 0.0;
    for (int b = 0; b < 140; ++b)
    {
        v.process (q, l.data(), r.data(), 512, nullptr);
        maxHead = std::max (maxHead, v.playhead());
    }
    CHECK (maxHead > 0.70 && maxHead <= 0.75 + 1.0e-5);
}

TEST (granular_overlap_level_follows_the_measured_curve)
{
    std::vector<float> buf (48000, 0.0f);
    for (int i = 0; i < 48000; ++i)
        buf[i] = static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * 220.0 * static_cast<double> (i) / 48000.0));
    SampleData sd;
    CHECK (sd.loadFromFrames (buf.data(), nullptr, 48000, 48000.0, 60));
    const SampleView view = sd.view();

    auto singleGrainPeakDb = [&] (float densityHz)
    {
        GranularVoice gv;
        gv.prepare (48000.0);
        GrainParams p;
        p.densityHz = densityHz;
        p.lengthSec = 0.25f;
        p.windowAmount = 1.0f;
        p.shape = WindowShape::hann;
        gv.noteOn (&view, p, 1u, 0.0f, false, 0.0f);
        std::vector<float> l (1024, 0.0f), r (1024, 0.0f);
        gv.process (p, l.data(), r.data(), 1024, nullptr);
        double sq = 0.0;
        for (int i = 200; i < 1024; ++i)
            sq += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (sq / 824.0 + 1.0e-18);
    };
    const double dbOv1 = singleGrainPeakDb (4.0f);   // overlap = 1.0 -> 0.00 dB
    const double dbOv2 = singleGrainPeakDb (8.0f);   // overlap = 2.0 -> -4.50 dB
    const double dbOv4 = singleGrainPeakDb (16.0f);  // overlap = 4.0 -> ~ -5.25 dB
    const double dbOv8 = singleGrainPeakDb (32.0f);  // overlap = 8.0 -> -6.00 dB
    CHECK_NEAR (dbOv2 - dbOv1, -4.50, 0.05);
    CHECK_NEAR (dbOv4 - dbOv1, -5.25, 0.15);
    CHECK_NEAR (dbOv8 - dbOv1, -6.00, 0.05);
}

TEST (granular_jump_start_continues_a_running_cloud)
{
    // a grain that sounds at the start of the note reads where it would read had the cloud run before: age samples back, forward and backward
    Tone tone (440.0);
    const auto view = tone.data.view();
    GrainParams p;
    p.densityHz = 4.0f;
    p.lengthSec = 0.5f; // two grains, the second one 0.25 s old
    p.regionLo = 0.5f;
    for (const bool backwards : { false, true })
    {
        p.randDir = backwards ? 1.0f : 0.0f;
        GranularVoice v;
        v.prepare (view.sampleRate);
        v.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
        float pos[4], life[4];
        CHECK_EQ (v.snapshot (pos, life, 4), 2);
        const double age = 0.25 * view.sampleRate / static_cast<double> (view.numFrames);
        CHECK_NEAR (pos[0], 0.5, 1.0e-4);
        CHECK_NEAR (pos[1], backwards ? 0.5 - 2.0 * age : 0.5, 1.0e-4);
        CHECK_NEAR (life[1], 0.5, 1.0e-3);
    }
    // the head's past is taken at the scan speed whatever its direction, and before the start of the file it runs round to the end
    const double age = 0.25 * view.sampleRate / static_cast<double> (view.numFrames);
    for (const bool scanBack : { false, true })
    {
        GrainParams q = p;
        q.regionLo = 0.0f;
        q.regionHi = 0.5f;
        q.scanSpeed = scanBack ? -1.0f : 1.0f;
        q.randDir = 1.0f;
        GranularVoice v;
        v.prepare (view.sampleRate);
        v.noteOn (&view, q, 5u, 0.0f, true, 0.0f);
        float pos[4], life[4];
        CHECK_EQ (v.snapshot (pos, life, 4), 2);
        CHECK_NEAR (pos[1], scanBack ? 0.5 - 2.0 * age : 1.0 - 2.0 * age, 1.0e-4);
        // a forward grain from there is past the end of the file: it has ended and takes no place among the grains that may sound
        q.randDir = 0.0f;
        q.regionHi = 1.0f;
        q.scanSpeed = 1.0f;
        v.noteOn (&view, q, 5u, 0.0f, true, 0.0f);
        CHECK_EQ (v.activeGrains(), 1);
    }
}

TEST (granular_modulator_follows_one_grain)
{
    Tone tone (440.0);
    const auto view = tone.data.view();
    GrainParams p;
    p.densityHz = 20.0f;
    p.lengthSec = 0.2f; // four grains at a time
    p.scanSpeed = 0.37f;
    GrainParams one = p;
    one.maxGrains = 1;       // a cloud of one grain: the first until it ends, then the next one that starts
    one.densityHz = 5.0f;
    p.randPan = 0.0f;
    GranularVoice cloud, single;
    cloud.prepare (44100.0);
    single.prepare (44100.0);
    cloud.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
    single.noteOn (&view, one, 5u, 0.0f, true, 0.0f);
    float l[64], r[64], tl[64], tr[64], sl[64], sr[64];
    float worst = 0.0f;
    for (int at = 0; at + 64 <= 8192; at += 64) // inside the first grain
    {
        cloud.process (p, l, r, 64, nullptr, tl, tr);
        single.process (one, sl, sr, 64, nullptr);
        for (int k = 0; k < 64; ++k)
            worst = std::max ({ worst, std::fabs (tl[k] - sl[k]), std::fabs (tr[k] - sr[k]) });
    }
    CHECK (worst < 1.0e-5f);

    // a random pan reaches the modulator: the grain's two sides at its pan gains, without what the density does
    p.randPan = 1.0f;
    GranularVoice panned;
    panned.prepare (44100.0);
    panned.noteOn (&view, p, 5u, 0.0f, true, 0.0f);
    float peakL = 0.0f, peakR = 0.0f;
    for (int at = 0; at + 64 <= 4096; at += 64)
    {
        panned.process (p, l, r, 64, nullptr, tl, tr);
        for (int k = 0; k < 64; ++k)
        {
            peakL = std::max (peakL, std::fabs (tl[k]));
            peakR = std::max (peakR, std::fabs (tr[k]));
        }
    }
    CHECK (std::fabs (peakL - peakR) > 0.01f * (peakL + peakR));
}

TEST (granular_level_counts_at_most_the_grains_that_may_sound)
{
    Tone tone (440.0);
    const auto view = tone.data.view();
    GrainParams p;
    p.densityHz = 80.0f;
    p.lengthSec = 0.2f; // 16 together
    auto first = [&] (int together)
    {
        p.maxTogether = p.maxGrains = together;
        GranularVoice v;
        v.prepare (44100.0);
        v.noteOn (&view, p, 5u, 0.0f, false, 0.0f);
        float l[256], r[256];
        v.process (p, l, r, 256, nullptr); // the first grain alone
        return l[200];
    };
    CHECK_NEAR (first (4) / first (16), std::exp (0.122 * (4.0 - 2.0)), 1.0e-3);
    CHECK_NEAR (first (40) / first (16), 1.0, 1.0e-6);
}

TEST (granular_reverse_mode_scans_forward_to_loop_end_then_loops_backwards)
{
    Tone tone (440.0, 2.0);
    const auto view = tone.data.view();
    GrainParams p;
    p.loopMode = LoopMode::reverse;
    p.loopLo = 0.25f;
    p.loopHi = 0.75f;
    p.scanSpeed = 1.0f;

    GranularVoice v;
    v.prepare (44100.0);
    v.noteOn (&view, p, 3u, 0.0f, false, 0.0f);
    CHECK_NEAR (v.playhead(), 0.0, 1.0e-6);

    // 0.2 s: head scans forward from 0.0 toward 0.25 (still below loopLo).
    render (v, p, 8820, 256);
    CHECK_NEAR (v.playhead(), 0.10, 0.01);

    // +1.4 s (1.6 s total): reaches 0.75 at 1.5 s, flips to reverse, now near 0.70.
    render (v, p, 61740, 256);
    const double afterFlip = v.playhead();
    CHECK (afterFlip >= 0.65 && afterFlip < 0.75);

    // +0.2 s: continues moving backwards inside [0.25, 0.75].
    render (v, p, 8820, 256);
    CHECK (v.playhead() < afterFlip && v.playhead() >= 0.25);

    // +1.0 s: crosses 0.25 and wraps back down from 0.75.
    render (v, p, 44100, 256);
    CHECK (v.playhead() >= 0.25 && v.playhead() <= 0.75);
}

TEST (granular_loop_grains_is_gated_on_active_loop_mode)
{
    // [0.10, 0.30] is silent; [0.50, 1.0] carries a 440 Hz tone.
    constexpr double kSr = 44100.0;
    std::vector<float> buf (static_cast<size_t> (kSr * 2.0), 0.0f);
    for (size_t i = buf.size() / 2; i < buf.size(); ++i)
        buf[i] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 440.0 * static_cast<double> (i) / kSr));
    SampleData sd;
    CHECK (sd.loadFromFrames (buf.data(), nullptr, static_cast<int64_t> (buf.size()), kSr));
    const auto view = sd.view();

    GrainParams p;
    p.loopLo = 0.10f;
    p.loopHi = 0.30f;
    p.loopGrains = true;
    p.manual = true;
    p.position = 0.60f;
    p.densityHz = 4.0f;
    p.lengthSec = 0.3f;
    p.windowAmount = 0.0f;

    auto runMode = [&] (LoopMode mode, bool release, bool reference)
    {
        GranularVoice v;
        v.prepare (kSr);
        v.setReferenceKernels (reference);
        p.loopMode = mode;
        v.noteOn (&view, p, 5u, 0.0f, false, 0.0f);
        if (release)
            v.releaseLoop();
        return rms (render (v, p, 4096, 256), 256);
    };

    for (bool ref : { false, true })
    {
        // LoopMode::none: loopGrains does not wrap grains into silent [0.10, 0.30].
        CHECK (runMode (LoopMode::none, false, ref) > 0.2);
        // LoopMode::tailed before release: loopGrains wraps grains into silent [0.10, 0.30].
        CHECK (runMode (LoopMode::tailed, false, ref) < 1.0e-5);
        // LoopMode::tailed after releaseLoop(): loopGrains stops wrapping.
        CHECK (runMode (LoopMode::tailed, true, ref) > 0.2);
    }
}

TEST (granular_forward_loop_first_500ms_jump_start_and_loop_grains)
{
    // 2.0 s sample: [0.0, 0.10) = 220 Hz, [0.10, 0.30] = 880 Hz, (0.30, 1.0] = silence.
    constexpr double kSr = 44100.0;
    constexpr int kFrames = 88200;
    std::vector<float> buf (kFrames, 0.0f);
    for (int i = 0; i < kFrames; ++i)
    {
        const double frac = static_cast<double> (i) / static_cast<double> (kFrames);
        if (frac < 0.10)
            buf[static_cast<size_t> (i)] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 220.0 * static_cast<double> (i) / kSr));
        else if (frac <= 0.30)
            buf[static_cast<size_t> (i)] = static_cast<float> (0.5 * std::sin (2.0 * kPi * 880.0 * static_cast<double> (i) / kSr));
    }
    SampleData sd;
    CHECK (sd.loadFromFrames (buf.data(), nullptr, kFrames, kSr));
    const auto view = sd.view();

    GrainParams base;
    base.loopMode = LoopMode::forward;
    base.loopLo = 0.10f;
    base.loopHi = 0.30f;
    base.scanSpeed = 0.3f;
    base.densityHz = 20.0f;
    base.lengthSec = 0.4f;
    base.pitchRatio = 1.0f;
    base.windowAmount = 0.5f;

    auto runCase = [&] (bool loopGrains, bool jumpStart, bool vector, bool reference, int& noteOnGrains, int& firstBlockGrains, float scanSpeed = 0.3f)
    {
        GrainParams p = base;
        p.loopGrains = loopGrains;
        p.scanSpeed = scanSpeed;
        GranularVoice v;
        v.prepare (kSr);
        v.setVectorKernels (vector);
        v.setReferenceKernels (reference);
        v.noteOn (&view, p, 7u, 0.0f, jumpStart, 0.0f);
        noteOnGrains = v.activeGrains();
        std::vector<float> out = render (v, p, 256, 256);
        firstBlockGrains = v.activeGrains();
        auto rest = render (v, p, 22050 - 256, 256); // remainder of first 500 ms
        out.insert (out.end(), rest.begin(), rest.end());
        return out;
    };

    for (bool jumpStart : { false, true })
    {
        int onNoLoop = 0, onLoopVec = 0, onLoopScalar = 0, onLoopRef = 0;
        int grainsNoLoop = 0, grainsLoopVec = 0, grainsLoopScalar = 0, grainsLoopRef = 0;
        const auto noLoop = runCase (false, jumpStart, true, false, onNoLoop, grainsNoLoop);
        const auto loopVec = runCase (true, jumpStart, true, false, onLoopVec, grainsLoopVec);
        const auto loopScalar = runCase (true, jumpStart, false, false, onLoopScalar, grainsLoopScalar);
        const auto loopRef = runCase (true, jumpStart, true, true, onLoopRef, grainsLoopRef);

        // The pre-roll grains from before 0.0 have read past the end of the file: without loopGrains they are not started, with it they fold into the loop.
        CHECK_EQ (onNoLoop, jumpStart ? 1 : 0);
        CHECK_EQ (onLoopVec, jumpStart ? 8 : 0);
        CHECK_EQ (onLoopScalar, onLoopVec);
        CHECK_EQ (onLoopRef, onLoopVec);
        CHECK_EQ (grainsNoLoop, 1);
        CHECK_EQ (grainsLoopVec, jumpStart ? 8 : 1);
        CHECK_EQ (grainsLoopScalar, grainsLoopVec);
        CHECK_EQ (grainsLoopRef, grainsLoopVec);

        // A new grain in front of the loop plays the file there ([0.0, 0.10) at 220 Hz) in both cases; the folded pre-roll grains add the loop (880 Hz).
        CHECK_NEAR (crossingHz (noLoop, 1000, 6000) / 220.0, 1.0, 0.15);
        if (jumpStart)
            CHECK (crossingHz (loopVec, 1000, 6000) > 500.0);
        else
            CHECK_NEAR (crossingHz (loopVec, 1000, 6000) / 220.0, 1.0, 0.15);
        CHECK (rms (noLoop, 512) > 0.05);
        CHECK (rms (loopVec, 512) > 0.05);
        CHECK (nearlyEqual (loopVec, loopScalar));
        CHECK (nearlyEqual (loopVec, loopRef));
    }

}

// The markers of a looped grain: Ping-pong turns it at both ends, Reverse turns a forward grain at the end, Forward turns a backward grain at the start. The sample is its own position.
TEST (granular_loop_grains_turn_at_the_markers)
{
    std::vector<float> ramp (44100);
    for (size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = static_cast<float> (i) / static_cast<float> (ramp.size());
    SampleData sample;
    sample.loadFromFrames (ramp.data(), nullptr, static_cast<int> (ramp.size()), 44100.0);
    const auto view = sample.view();

    struct Case { synthyboy::sampleosc::LoopMode mode; float position, randDir, at4410, at17640; };
    const Case cases[] = {
        { synthyboy::sampleosc::LoopMode::forward,  0.45f, 0.0f, 0.30f, 0.35f },   // wraps at the end
        { synthyboy::sampleosc::LoopMode::forward,  0.30f, 1.0f, 0.30f, 0.35f },   // turns at the start, then wraps at the end
        { synthyboy::sampleosc::LoopMode::pingPong, 0.45f, 0.0f, 0.45f, 0.35f },   // turns at both ends
        { synthyboy::sampleosc::LoopMode::reverse,  0.45f, 0.0f, 0.45f, 0.40f },   // turns at the end, then wraps backwards
        { synthyboy::sampleosc::LoopMode::reverse,  0.30f, 1.0f, 0.45f, 0.40f },   // wraps backwards at the start
    };
    for (const auto& c : cases)
    {
        GrainParams p;
        p.loopMode = c.mode;
        p.loopLo = 0.25f;
        p.loopHi = 0.5f;
        p.loopGrains = true;
        p.manual = true;
        p.position = c.position;
        p.randDir = c.randDir;
        p.densityHz = 0.5f;
        p.maxGrains = 1;
        p.lengthSec = 1.0f;
        p.windowAmount = 0.0f;
        p.gain = 1.0f;
        GranularVoice v;
        v.prepare (44100.0);
        v.noteOn (&view, p, 1u, 0.0f, false, 0.0f);
        const auto out = render (v, p, 20000);
        CHECK_NEAR (out[4410], c.at4410, 1.0e-3);
        CHECK_NEAR (out[17640], c.at17640, 1.0e-3);
    }
}
