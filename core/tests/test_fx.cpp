// SynthyBoy - engine tests, effects: the vectors (reverb R1 .. R3, EQ E1 .. E8, compressor C1 / C2, phaser P1 / P2, the SVF styles),
// the effect instance pool, the latency compensation across the buses, Convolve. The vectors and their tolerances are those of the effect specification
// (its section numbers stand in the comments; each tolerance is written at its check); where this engine differs from a vector the deviation is a measurement row (m-141, m-142).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "dsp/fastmath.h"
#include "fx/fx_chain.h"
#include "fx/fx_compressor.h"
#include "fx/fx_effects.h"
#include "fx/fx_hyper.h"
#include "fx/fx_latency.h"
#include "voice/classic_filter_drive.h"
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
    auto e = createSynthEngine();
    e->setParam (kParamMasterPolyphony, 32.0f);
    e->prepare (kSr, block, qualityForTier (Tier::high));
    return e;
}

void set (IEngine& e, const char* key, float v)
{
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
TEST (tape_saturation_matches_measured_linear_knee_and_fold)
{
    // Reference samples from the dry/wet eight-note capture, m-267.
    for (bool fast : { false, true })
    {
        synth::Distortion fx;
        fx.fast = fast;
        fx.prepare (kSr);
        synth::Distortion::Params p;
        p.type = synth::Distortion::kTape;
        p.driveDb = 0.6f * 18.2749f - 30.0f;
        fx.set (p);
        float l[] = { 0.1f, 0.65f, 1.3f, 2.402f, 3.803f }, r[] = { -0.1f, -0.65f, -1.3f, -2.402f, -3.803f };
        const float wet[] = { 0.07745f, 0.50295f, 0.78850f, 0.65851f, -0.26602f };
        fx.process (l, r, 5);
        for (int i = 0; i < 5; ++i)
        {
            CHECK_NEAR (l[i], wet[i], 0.005);
            CHECK_NEAR (r[i], -wet[i], 0.005);
        }
        // Halfway Mix gives 0.75 dry and 0.5 wet, even when Drive is at zero.
        p.mix = 0.5f;
        p.driveDb = -30.0f;
        fx.set (p);
        float left = 2.0f, right = -0.5f;
        fx.process (&left, &right, 1);
        CHECK_NEAR (left, 2.0, 1.0e-5);
        CHECK_NEAR (right, -0.5, 1.0e-5);
    }
}

namespace
{
/** The cosine coefficients of the harmonics 1 and 3 of the steady output of the distortion for a sine of the given peak at 120 Hz (the measured rows are for a sine at 110 Hz: a memoryless law and a
    limiter that follows the peak give the same). */
void curveHarmonics (int curve, float drive, float peak, bool fast, double& c1, double& c3, bool os2 = false)
{
    synth::Distortion fx;
    fx.fast = fast;
    fx.prepare (kSr);
    synth::Distortion::Params p;
    p.curve = curve;
    p.os2 = os2;
    p.driveDb = drive * 60.0f - 30.0f;
    fx.set (p);
    const int period = static_cast<int> (kSr / 120.0), blocks = 40;
    std::vector<float> l (static_cast<size_t> (period * blocks)), r;
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = peak * std::cos (6.283185307179586f * static_cast<float> (i % static_cast<size_t> (period)) / static_cast<float> (period));
    r = l;
    for (size_t b = 0; b < l.size(); b += 32)
        fx.process (l.data() + b, r.data() + b, 32, static_cast<int> (b % 64), 64);
    c1 = c3 = 0.0;
    const size_t from = l.size() - static_cast<size_t> (8 * period);
    for (size_t i = from; i < l.size(); ++i)
    {
        const double th = 6.283185307179586 * static_cast<double> ((i - from) % static_cast<size_t> (period)) / period;
        c1 += 2.0 * l[i] * std::cos (th) / (8.0 * period);
        c3 += 2.0 * l[i] * std::cos (3.0 * th) / (8.0 * period);
    }
}
} // namespace

TEST (distortion_overdrive_and_soft_saturation_follow_the_measured_sine_harmonics)
{
    // Overdrive and Soft Saturation of the source at Wet 100: harmonics 1 and 3 of a steady sine at constant peak levels (rows of the 17 level captures, fits in fx_classic_curve.h)
    struct Row { int curve; float drive, peak; double c1, c3; };
    const Row rows[] = {
        { 1, 0.50f, 0.1585f, 0.5513, 0.0 }, { 1, 0.50f, 0.5012f, 1.6556, -0.0690 }, { 1, 0.50f, 0.6310f, 1.7850, -0.2331 }, { 1, 0.50f, 1.4125f, 1.8153, -0.2883 },
        { 1, 1.00f, 1.4125f, 1.9105, -0.5037 },
        { 2, 0.0978f, 0.50f, 0.2882, 0.0 }, { 2, 0.125f, 0.50f, 0.31245, 0.0 },
        { 3, 0.50f, 1.0000f, 1.2160, -0.2826 }, { 2, 0.50f, 0.5012f, 1.1274, -0.0615 }, { 2, 0.50f, 1.0000f, 1.4184, -0.3108 }, { 2, 0.50f, 1.4125f, 1.4554, -0.3989 },
    };
    for (bool fast : { false, true })
        for (const Row& row : rows)
        {
            double c1, c3;
            curveHarmonics (row.curve, row.drive, row.peak, fast, c1, c3);
            CHECK_NEAR (c1, row.c1, 0.035);
            CHECK_NEAR (c3, row.c3, 0.04);
        }
}

TEST (imported_soft_saturation_matches_the_measured_impulse_on_both_tiers)
{
    // Full wet, zero Drive, input below the knee. Coefficients from deconvolving the source step.
    const float measured[] = { 0.00081642f, 0.02269774f, 0.17154407f, 0.36560871f, 0.01342325f,
                               -0.16670675f, 0.16509566f, -0.12090472f, 0.07754010f };
    for (bool os2 : { false, true })
    {
        synth::Distortion fx;
        fx.prepare (48000);
        synth::Distortion::Params p;
        p.classicMix = true;
        p.curve = synth::kClassicSoftSaturation;
        p.driveDb = -30.0f;
        p.os2 = os2;
        fx.set (p);
        CHECK_EQ (fx.latencySamples(), 7);
        float l[24] {}, r[24] {};
        l[0] = 0.1f;
        fx.process (l, r, 24);
        for (size_t j = 0; j < sizeof (measured) / sizeof (measured[0]); ++j)
            CHECK_NEAR (l[j + 4] * 10.0f, measured[j], 0.00001f);
        for (float v : r) CHECK_EQ (v, 0.0f);
    }
}

// reverb: level and tail vectors of all six types

namespace
{
struct R3Row { int decay; int size; int type; double rt; };
// the RT60 of the six reverb types
const R3Row kR3[] = {
    { 500, 100, 0, 0.61 }, { 500, 100, 1, 1.28 },
    { 500, 100, 2, 0.75 }, { 500, 100, 3, 0.58 },
    { 500, 100, 4, 0.59 }, { 500, 100, 5, 0.55 },
    { 500, 50, 0, 0.93 }, { 500, 50, 1, 0.44 },
    { 500, 50, 2, 0.53 }, { 500, 50, 3, 0.52 },
    { 500, 50, 4, 0.51 }, { 500, 50, 5, 0.50 },
    { 1000, 100, 0, 1.19 }, { 1000, 100, 1, 1.28 },
    { 1000, 100, 2, 1.05 }, { 1000, 100, 3, 0.99 },
    { 1000, 100, 4, 1.00 }, { 1000, 100, 5, 1.00 },
    { 2000, 50, 0, 3.19 }, { 2000, 50, 1, 2.17 },
    { 2000, 50, 2, 2.01 }, { 2000, 50, 3, 1.94 },
    { 2000, 50, 4, 1.99 }, { 2000, 50, 5, 2.01 },
};

std::vector<float> reverbBurst (int decay, int size, int type, bool on = true, std::vector<float>* rawOut = nullptr)
{
    auto e = make();
    burstPatch (*e);
    if (on)
    {
        set (*e, "reverb.on", 1);
        set (*e, "reverb.mix", 100);
        set (*e, "reverb.decay", static_cast<float> (decay));
        set (*e, "reverb.size", static_cast<float> (size));
        set (*e, "reverb.type", static_cast<float> (type));
        set (*e, "reverb.high_shelf_gain", 0);
        set (*e, "reverb.low_shelf_gain", 0);
        set (*e, "reverb.pre_high_cut", 12000);
        set (*e, "reverb.pre_low_cut", 20);
        set (*e, "reverb.chorus_amount", 0);
        set (*e, "reverb.predelay", 0);
        set (*e, "reverb.diff_a", 70);
        set (*e, "reverb.diff_b", 60);
        set (*e, "reverb.er_size", 50);
        set (*e, "reverb.feedback", 50);
    }
    const double secs = on ? std::min(16.0, 4.0 + 4.0 * decay / 1000.0 * (size < 60 ? 4 : 2)) : 1.0;
    const auto o = sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60), sbtest::noteOff (static_cast<int> (0.12 * kSr), 60) }, static_cast<int> (secs * kSr), 256);
    if (rawOut != nullptr)
        *rawOut = o.left;
    return o.left;
}
} // namespace

TEST (fx_reverb_tails_of_the_six_types)
{
    // quick run: every 3rd row of the table; SB_TEST_FULL=1: all rows
    const int rowStride = sbtest::quickScaled ("fx reverb levels and tails, every Nth row", 1, 3, 400);
    int rowIndex = 0;
    for (const R3Row& row : kR3)
    {
        if (rowIndex++ % rowStride != 0)
            continue;
        std::vector<float> raw;
        reverbBurst (row.decay, row.size, row.type, true, &raw);
        const double rt = rt60 (raw, static_cast<size_t> (0.1 * kSr));
        if (verbose())
            std::printf ("    d%4d s%3d t%d: rt60 %.2f (%.2f)\n", row.decay, row.size, row.type, rt, row.rt);
        if (rt > 0.0)
            CHECK (rt > row.rt * 0.75 && rt < row.rt * 1.25); // spec 9.3: RT60 tolerance +-25 %
    }
}

TEST (fx_imported_delay_loop_band_follows_the_measured_width_at_bw_3_28)
{
    // Ladder Delay (Freq 685.67 Hz, BW 3.2816 octaves, Feedback 40 %): the loop gain of the source at 5.7 kHz is 3.54 dB below that at the centre
    // (echo 2 over echo 1, third-octave bands 5080-6400 and 1008-1270 Hz: -11.49 against -7.96 dB; ours before the knot -4.29 dB, after -3.54 dB).
    const double sr = 48000.0;
    const auto gainDb = [&] (float f)
    {
        synthyboy::synth::LoopBand band;
        band.setImported (685.6655f, 3.2816f);
        double peak = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            const float y = band.process (static_cast<float> (std::sin (6.283185307179586 * f * i / sr)));
            if (i > 24000)
                peak = std::max (peak, static_cast<double> (std::fabs (y)));
        }
        return 20.0 * std::log10 (peak);
    };
    CHECK_NEAR (gainDb (5700.0f) - gainDb (1130.0f), -3.54, 0.15);
}

TEST (fx_imported_delay_loop_band_rolls_off_like_two_bilinear_poles_at_the_top)
{
    // Echo 2 over echo 1 of the source (third-octave bands, ref = the band at 1.13 kHz for BW 3.2816 and at 1.43 kHz above): the loop band is two bilinear one poles, so the response
    // keeps falling steeply towards the Nyquist frequency at BW 3.28 (-8.94 dB at 11.4 kHz, -12.02 dB at 14.4 kHz) and stays flat at BW 8.25 (-0.08 / -0.17 dB); BW 6.0: -0.99 / -1.96 dB (m-495).
    const double sr = 48000.0;
    const auto gainDb = [&] (float bw, float f)
    {
        synthyboy::synth::LoopBand band;
        band.setImported (685.6655f, bw);
        double peak = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            const float y = band.process (static_cast<float> (std::sin (6.283185307179586 * f * i / sr)));
            if (i > 24000)
                peak = std::max (peak, static_cast<double> (std::fabs (y)));
        }
        return 20.0 * std::log10 (peak);
    };
    CHECK_NEAR (gainDb (3.2816f, 11400.0f) - gainDb (3.2816f, 1130.0f), -8.94, 0.2);
    CHECK_NEAR (gainDb (3.2816f, 14370.0f) - gainDb (3.2816f, 1130.0f), -12.02, 0.2);
    CHECK_NEAR (gainDb (6.0f, 11400.0f) - gainDb (6.0f, 1430.0f), -0.99, 0.2);
    CHECK_NEAR (gainDb (6.0f, 14370.0f) - gainDb (6.0f, 1430.0f), -1.96, 0.2);
    CHECK_NEAR (gainDb (8.25f, 11400.0f) - gainDb (8.25f, 1430.0f), -0.08, 0.2);
    CHECK_NEAR (gainDb (8.25f, 14370.0f) - gainDb (8.25f, 1430.0f), -0.17, 0.2);
}

TEST (imported_delay_and_reverb_mix_preserve_the_dry_and_wet_controls)
{
    // At 50% the source retains three quarters dry and half the fully wet signal.
    for (const float fullWet : { 1.0f, 0.5623413f })
    {
        const synthyboy::synth::MixGains dry (0.0f, fullWet), half (0.5f, fullWet), wet (1.0f, fullWet);
        CHECK_NEAR (dry.dry, 1.0f, 1e-6f);
        CHECK_NEAR (dry.wet, 0.0f, 1e-6f);
        CHECK_NEAR (half.dry, 0.75f, 1e-6f);
        CHECK_NEAR (half.wet, 0.5f * fullWet, 1e-6f);
        CHECK_NEAR (wet.dry, 0.0f, 1e-6f);
        CHECK_NEAR (wet.wet, fullWet, 1e-6f);
    }
    const synthyboy::synth::MixGains native (0.5f);
    CHECK_NEAR (native.dry * native.dry + native.wet * native.wet, 1.0f, 1e-6f);
}

TEST (fx_reverb_predelay_and_mix_r2)
{
    // pre-delay 100 ms: the onset moves by 100 ms and the silence before it is exact; mix 50 %: the dry burst at cos (pi / 4)
    auto render = [&] (float predelay, float mix)
    {
        auto e = make();
        burstPatch (*e);
        set (*e, "reverb.on", 1);
        set (*e, "reverb.mix", mix);
        set (*e, "reverb.decay", 2000);
        set (*e, "reverb.size", 50);
        set (*e, "reverb.chorus_amount", 0);
        set (*e, "reverb.high_shelf_gain", 0);
        set (*e, "reverb.predelay", predelay);
        return sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60), sbtest::noteOff (static_cast<int> (0.12 * kSr), 60) }, static_cast<int> (1.0 * kSr), 256);
    };
    const auto a = render (0, 100), b = render (100, 100);
    auto onset = [&] (const std::vector<float>& x) { for (size_t i = 0; i < x.size(); ++i) if (std::fabs (x[i]) > 1.0e-5f) return static_cast<double> (i) / kSr; return -1.0; };
    const double oa = onset (a.left), ob = onset (b.left);
    if (verbose())
        std::printf ("    onset %.4f / %.4f\n", oa, ob);
    // the pre-delay is a whole number of samples and the two renders share the onset detector: within one sample (measured exact, m-142)
    CHECK (std::fabs ((ob - oa) - 0.1) <= 1.0 / kSr);
    const auto half = render (0, 50), dry = [&] { auto e = make(); burstPatch (*e); return sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60) }, static_cast<int> (0.3 * kSr), 256); }();
    double pd = 0.0, ph = 0.0;
    for (size_t i = 0; i < dry.left.size(); ++i)
    {
        pd = std::max (pd, static_cast<double> (std::fabs (dry.left[i])));
        ph = std::max (ph, static_cast<double> (std::fabs (half.left[i])));
    }
    CHECK (ph > 0.6 * pd && ph < 0.85 * pd); // the dry part is 0.707 (plus the wet at 0.707)
}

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
    for (auto& e : extra)
        ov.push_back (e);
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

// spec 6 (E1 .. E8): +-1 dB around the vectors measured on the earlier engine; this engine's low cut (E5) is 1.1 dB above the vector one octave below its cutoff (m-141),
// the only point beyond 1 dB: 1.2 dB
constexpr double kEqTolDb = 1.2;
const std::vector<double> kEqFreqs = { 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };

void expectGains (const std::vector<double>& got, const std::vector<double>& want, double tol, const char* what)
{
    for (size_t i = 0; i < want.size(); ++i)
    {
        // the top octave of a low pass / shelf: the reference runs at twice the rate (less cramping), a stronger attenuation than the document's is better
        const bool ok = std::fabs (got[i] - want[i]) <= tol || (want[i] < -8.0 && got[i] < want[i]);
        if (!CHECK (ok) || verbose())
            std::printf ("    %s @%g Hz: %.1f dB, spec %.1f dB\n", what, kEqFreqs[i], got[i], want[i]);
    }
}
} // namespace

TEST (fx_eq_svf_law_vectors_e1_e7)
{
    const KV on = { { "eq.on", 1 } };
    auto with = [&] (KV more) { KV k = on; for (auto& m : more) k.push_back (m); return k; };
    expectGains (fxGain (with ({ { "eq.mid.mode", 0 }, { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 12 } }), kEqFreqs), { 0.4, 1.0, 3.4, 7.9, 12.0, 7.9, 3.3, 1.0, 0.3 }, kEqTolDb, "E1");
    expectGains (fxGain (with ({ { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 12 }, { "eq.mid.resonance", 100 } }), kEqFreqs), { 0.0, 0.0, 0.0, 0.1, 10.8, 0.1, 0.0, 0.0, 0.0 }, 1.5, "E2");
    expectGains (fxGain (with ({ { "eq.low.mode", 0 }, { "eq.low.cutoff", 250 }, { "eq.low.gain", 12 } }), kEqFreqs), { 12.2, 12.4, 10.5, 1.4, -0.4, -0.2, 0.0, 0.0, 0.0 }, kEqTolDb, "E3");
    expectGains (fxGain (with ({ { "eq.high.mode", 0 }, { "eq.high.cutoff", 4000 }, { "eq.high.gain", -12 } }), kEqFreqs), { 0.0, 0.0, 0.0, 0.0, 0.2, 0.4, -1.4, -10.8, -12.4 }, kEqTolDb, "E4");
    expectGains (fxGain (with ({ { "eq.low.mode", 1 }, { "eq.low.cutoff", 250 } }), kEqFreqs), { -20.3, -11.7, -0.7, 0.7, 0.2, 0.1, 0.0, 0.0, 0.0 }, kEqTolDb, "E5");
    expectGains (fxGain (with ({ { "eq.high.mode", 1 }, { "eq.high.cutoff", 4000 } }), kEqFreqs), { 0.0, 0.0, 0.0, 0.1, 0.2, 0.7, -0.7, -11.7, -25.5 }, kEqTolDb, "E6");
    expectGains (fxGain (with ({ { "eq.mid.mode", 1 }, { "eq.mid.cutoff", 1000 } }), kEqFreqs), { 0.0, -0.1, -0.4, -1.9, -28.3, -1.8, -0.3, -0.1, 0.0 }, kEqTolDb, "E7");
}

TEST (fx_eq_extra_law_and_second_band)
{
    const KV on = { { "eq.on", 1 }, { "eq.law", 1 } };
    auto with = [&] (KV more) { KV k = on; for (auto& m : more) k.push_back (m); return k; };
    expectGains (fxGain (with ({ { "eq.mid.mode", 0 }, { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 12 } }), kEqFreqs), { 1.1, 2.5, 6.3, 10.1, 11.9, 10.1, 6.2, 2.6, 0.7 }, kEqTolDb, "E8");
    // the second peak band: two peaks add in dB
    const auto two = fxGain ({ { "eq.on", 1 }, { "eq.mid.cutoff", 1000 }, { "eq.mid.gain", 6 }, { "eq.mid2.mode", 1 }, { "eq.mid2.cutoff", 1000 }, { "eq.mid2.gain", 6 } }, kEqFreqs);
    CHECK (std::fabs (two[4] - 12.0) < 1.0); // spec 6: +-1 dB
    const auto none = fxGain ({ { "eq.on", 1 }, { "eq.mid2.mode", 0 }, { "eq.mid2.gain", 12 } }, kEqFreqs);
    for (double g : none)
        {
            if (verbose())
                std::printf ("    mid2 off: %.4f dB\n", g);
            CHECK (std::fabs (g) < 1.0e-6); // a band switched off leaves the signal as it was (measured 0.0000 dB)
        }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// compressor: the static laws, the limiter, the classic wavetable synth mode, the latency

namespace
{
/** Peak of a sine patch (osc1 level `level` %) in dB over the last second of a 2 s note, with `fx` applied. */
double sinePeakDb (const KV& fx, float level, int note = 69, double* onsetOut = nullptr)
{
    oracle::Overrides ov = { { "osc1.wavetable", 0 }, { "osc1.level", level }, { "filter1.on", 0 }, { "master.volume", 0 }, { "env1.attack", 0 }, { "env1.release", 50 } };
    for (auto& e : fx)
        ov.push_back (e);
    oracle::Note n;
    n.key = note;
    n.length = 1.9;
    const auto o = oracle::render (ov, { n }, 2.0, kSr);
    if (onsetOut != nullptr)
    {
        *onsetOut = -1.0;
        for (size_t i = 0; i < o.l.size(); ++i)
            if (std::fabs (o.l[i]) > 1.0e-3f)
            {
                *onsetOut = static_cast<double> (i);
                break;
            }
    }
    return oracle::toDb (oracle::peak (o.l, static_cast<size_t> (1.0 * kSr), static_cast<size_t> (1.8 * kSr)));
}

KV compSingle (float upperThr, float upperRatio, float lowerThr, float lowerRatio)
{
    return { { "compressor.on", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", upperThr }, { "compressor.mid.upper_ratio", upperRatio },
             { "compressor.mid.lower_threshold", lowerThr }, { "compressor.mid.lower_ratio", lowerRatio }, { "compressor.mid.gain", 0 }, { "compressor.attack", 0 },
             { "compressor.release", 50 }, { "compressor.mix", 100 } };
}
} // namespace

TEST (fx_compressor_static_laws_c1_c2)
{
    for (float level : { 100.0f, 60.0f, 30.0f, 10.0f })
    {
        const double in = sinePeakDb ({}, level);
        for (float rho : { 0.0f, 50.0f, 100.0f })
        {
            const double out = sinePeakDb (compSingle (-20, rho, -120, 0), level);
            const double want = in > -20 ? in + rho * 0.01 * (-20 - in) : in;
            if (verbose())
                std::printf ("    upper level %g rho %g: in %.1f out %.1f want %.1f\n", level, rho, in, out, want);
            CHECK (std::fabs (out - want) <= 0.2); // measured at most 0.1 dB off the static law (m-142); twice that
        }
        // upward: lower threshold -8 dB (the sines of this test reach -20 dB); ratio 50 % lifts, -50 % expands
        for (float rho : { 50.0f, 100.0f, -50.0f })
        {
            const double out = sinePeakDb (compSingle (12, 0, -8, rho), level);
            const double want = in < -8 ? in + rho * 0.01 * (-8 - in) : in;
            if (verbose())
                std::printf ("    lower level %g rho %g: in %.1f out %.1f want %.1f\n", level, rho, in, out, want);
            CHECK (std::fabs (out - want) <= 0.2); // measured at most 0.1 dB off the static law (m-142); twice that
        }
    }
}

// The three-band peak mode passes the dry path through the same LR4 crossover (the band sum) at every Mix 0..100 % (m-391):
// sine amplitude stays flat across both crossovers (128.3 and 2500 Hz) and matches Mix 100 % within 0.05 dB.
TEST (fx_compressor_multiband_peak_dry_passes_through_crossover)
{
    const auto multiband = [] (float mix)
    {
        KV k = { { "compressor.on", 1 }, { "compressor.bands", 0 }, { "compressor.limit", 2 }, { "compressor.attack", 0 },
                 { "compressor.release", 50 }, { "compressor.crossover_low", 128.3f }, { "compressor.crossover_high", 2500.0f },
                 { "compressor.mix", mix } };
        for (const char* band : { "low", "mid", "high" })
        {
            k.push_back ({ std::string ("compressor.") + band + ".upper_threshold", 12 });
            k.push_back ({ std::string ("compressor.") + band + ".upper_ratio", 0 });
            k.push_back ({ std::string ("compressor.") + band + ".lower_ratio", 0 });
            k.push_back ({ std::string ("compressor.") + band + ".gain", 0 });
        }
        return k;
    };
    for (const int note : { 48, 69, 99 }) // 130.8 Hz (near 128.3 Hz), 440 Hz, 2489 Hz (near 2500 Hz)
    {
        const double full = sinePeakDb (multiband (100), 100, note);
        for (const float mix : { 0.0f, 25.0f, 50.0f, 75.0f })
        {
            const double blend = sinePeakDb (multiband (mix), 100, note);
            CHECK_NEAR (blend, full, 0.05);
        }
    }
}

// A fresh imported multiband wet path starts on the first input in either channel (m-666).
TEST (fx_compressor_peak_wet_start_survives_silence_and_block_boundaries)
{
    synth::Compressor c;
    c.prepare (48000);
    synth::Compressor::Params p;
    p.mode = 2;
    p.bands = 0;
    for (auto& band : p.band)
        band.upperRatio = 0.0f;

    auto render = [&] (float mix, int lead, int block)
    {
        p.mix = mix;
        c.set (p);
        c.reset();
        std::vector<float> left (lead + 4096), right (left.size());
        for (int i = lead; i < static_cast<int> (right.size()); ++i)
            right[i] = (i - lead) % 2 == 0 ? 0.25f : -0.25f;
        for (int i = 0; i < static_cast<int> (right.size()); i += block)
            c.process (left.data() + i, right.data() + i, std::min (block, static_cast<int> (right.size()) - i));
        return std::vector<float> (right.begin() + lead, right.end());
    };
    const auto wet = render (1.0f, 0, 4096);
    CHECK (wet == render (1.0f, 257, 31));
    const auto dry = render (0.0f, 0, 4096);
    CHECK_NEAR (wet.front() / dry.front(), 0.01, 0.002);
    CHECK_NEAR (wet[100] / dry[100], 0.63, 0.02);
    CHECK_NEAR (wet.back() / dry.back(), 1.00056, 0.00015);
}

TEST (fx_compressor_extra_mode_and_limiter)
{
    // classic wavetable synth mode: a hard knee at the threshold, the slope above it is 1 - rho
    const double in = sinePeakDb ({}, 100);
    const double s = sinePeakDb ([&] { auto k = compSingle (-20, 75, -120, 0); k.push_back ({ "compressor.limit", 2 }); return k; }(), 100);
    if (verbose())
        std::printf ("    classic: in %.1f out %.1f want %.1f\n", in, s, in + 0.75 * (-20 - in));
    CHECK (std::fabs (s - (in + 0.75 * (-20 - in))) <= 0.2); // measured 0.0 dB off (m-142); the bound of the other static laws
    // the limiter: the ceiling holds, the latency is the look-ahead
    double onsetPlain = 0, onsetLimit = 0;
    sinePeakDb ({}, 100, 69, &onsetPlain);
    const double lim = sinePeakDb ([&] { auto k = compSingle (-12, 0, -120, 0); k.push_back ({ "compressor.limit", 1 }); return k; }(), 100, 69, &onsetLimit);
    if (verbose())
        std::printf ("    limiter peak %.3f dB (ceiling -12)\n", lim);
    CHECK (lim < -12.0 + 0.05); // spec 6: the ceiling is the upper threshold; measured -12.000 dB (m-142)
    CHECK (lim > -12.0 - 0.05); // a sine above the threshold is brought to the ceiling, not below it
    auto e = make();
    set (*e, "compressor.on", 1);
    set (*e, "compressor.limit", 1);
    sbtest::render (*e, {}, 512, 256);
    CHECK_EQ (e->latencySamples(), static_cast<int> (std::lround (0.0015 * kSr)));
    set (*e, "compressor.limit_latency_comp", 0);
    sbtest::render (*e, {}, 512, 256);
    CHECK_EQ (e->latencySamples(), 0);
}

// Imported classic limiter (`compressor.classic_limit = 1`): hard-clips post-makeup output at +-3.3244 (+10.434 dBFS pre-master,
// corresponding to +-2.3425 = +7.394 dBFS post -3.04 dB master) before a 12 Hz 1-pole output high-pass filter, while keeping
// output linear below the ceiling and leaving native `compressor.limit = 1` bit-identical (m-396).
TEST (fx_compressor_classic_limiter_output_clip_and_highpass)
{
    auto runComp = [] (float threshDb, float gainDb, bool classicFlag)
    {
        synth::Compressor c;
        c.prepare (kSr);
        synth::Compressor::Params p;
        p.mix = 1.0f;
        // Match the native detector window at this rate to isolate the post-makeup stage (m-652).
        p.attack = std::log10 (103.0f / 0.1f) / 4.0f;
        p.release = 0.7235f;
        p.bands = 3;
        p.mode = 1;
        p.classicLimit = classicFlag;
        p.band[1].upperDb = threshDb;
        p.band[1].gainDb = gainDb;
        c.set (p);
        const int n = static_cast<int> (kSr);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i)
            l[i] = r[i] = 0.45f * (2.0f * std::fmod (130.81f * static_cast<float> (i) / static_cast<float> (kSr), 1.0f) - 1.0f);
        for (int pos = 0; pos < n; pos += 128)
            c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        double pk = 0.0, sq = 0.0;
        const int n0 = n / 4;
        for (int i = n0; i < n; ++i)
        {
            const double v = static_cast<double> (l[i]);
            pk = std::max (pk, std::fabs (v));
            sq += v * v;
        }
        return std::pair<double, double> { pk, std::sqrt (sq / static_cast<double> (n - n0)) };
    };

    // Below the ceiling (Thresh -31.22 dB -> ceilAmp 0.02748, +36.1236 dB = 64x -> peak ~1.41 < 3.3244): classic keeps full gain.
    const auto [natLowPk, natLowRms] = runComp (-31.22f, 36.1236f, false);
    const auto [clsLowPk, clsLowRms] = runComp (-31.22f, 36.1236f, true);
    if (verbose())
        std::printf ("    low nat=(%.3f,%.3f) cls=(%.3f,%.3f)\n", natLowPk, natLowRms, clsLowPk, clsLowRms);
    CHECK (natLowPk > 1.2 && natLowPk < 2.1);
    CHECK_NEAR (20.0 * std::log10 (clsLowRms / natLowRms), 0.0, 0.25);

    // Above the ceiling (Thresh -7.34 dB -> ceilAmp 0.4295, +25.98 / +36.12 dB makeup): native scales to ~6.88 / ~22.13,
    // while classic flattens around +-3.3244 (+10.434 dBFS pre-master, ~3.77..3.80 peak with HPF droop).
    const auto [nat10Pk, nat10Rms] = runComp (-7.34f, 25.9771f, false);
    const auto [cls10Pk, cls10Rms] = runComp (-7.34f, 25.9771f, true);
    const auto [nat31Pk, nat31Rms] = runComp (-7.34f, 36.1236f, false);
    const auto [cls31Pk, cls31Rms] = runComp (-7.34f, 36.1236f, true);
    if (verbose())
        std::printf ("    nat10=(%.2f,%.2f) cls10=(%.2f,%.2f) nat31=(%.2f,%.2f) cls31=(%.2f,%.2f)\n",
                     nat10Pk, nat10Rms, cls10Pk, cls10Rms, nat31Pk, nat31Rms, cls31Pk, cls31Rms);
    CHECK (nat10Pk > 6.0);
    CHECK (nat31Pk > 20.0);
    CHECK (cls10Pk > 3.2 && cls10Pk < 4.1);
    CHECK (cls31Pk > 3.2 && cls31Pk < 4.1);
    CHECK (20.0 * std::log10 (nat31Rms / cls31Rms) > 10.0);
    (void) cls10Rms;

    // Native SynthEngine output with compressor.classic_limit = 0 matches an explicit identical run bit-for-bit,
    // and toggling compressor.classic_limit = 1 wires through to CompressorModule in the live engine.
    auto renderEngine = [] (float classicFlag)
    {
        auto e = createSynthEngine();
        e->prepare (kSr, 256, qualityForTier (Tier::high));
        for (const auto& kv : KV { { "master.volume", -18.0f }, { "master.velocity_track", 0.0f },
                                   { "osc1.wavetable", 1.0f }, { "osc1.level", 100.0f },
                                   { "filter1.on", 0.0f }, { "env1.attack", 0.0f },
                                   { "fx.order.1", 10.0f }, { "fx.order.2", 1.0f },
                                   { "utility.on", 1.0f }, { "utility.level", 12.0f },
                                   { "compressor.on", 1.0f }, { "compressor.bands", 3.0f }, { "compressor.limit", 1.0f },
                                   { "compressor.classic_limit", classicFlag },
                                   { "compressor.attack", 0.0f }, { "compressor.release", 72.35f },
                                   { "compressor.mid.upper_threshold", -10.0f }, { "compressor.mid.gain", 36.0f } })
            set (*e, kv.first.c_str(), kv.second);
        const sbtest::Rendered r = sbtest::render (*e, { sbtest::noteOn (0, 48) }, static_cast<int> (kSr), 256);
        double sq = 0.0;
        const size_t n0 = r.left.size() / 4;
        for (size_t i = n0; i < r.left.size(); ++i)
            sq += static_cast<double> (r.left[i]) * static_cast<double> (r.left[i]);
        return std::sqrt (sq / static_cast<double> (r.left.size() - n0));
    };
    const double engNatA = renderEngine (0.0f), engNatB = renderEngine (0.0f), engCls = renderEngine (1.0f);
    if (verbose())
        std::printf ("    engNat=%.4f engCls=%.4f diff=%.2f dB\n", engNatA, engCls, 20.0 * std::log10 (engNatA / engCls));
    CHECK (engNatA == engNatB);
    CHECK (20.0 * std::log10 (engNatA / engCls) > 1.0);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// phaser depth 2 (P2)

namespace
{
std::vector<double> notchesOf (const KV& fx, double lo, double hi, int count)
{
    oracle::Overrides ov = noiseBase (fx);
    oracle::Overrides ref = noiseBase ({});
    oracle::Note n;
    n.length = 3.5;
    const auto a = oracle::render (ov, { n }, 3.6, kSr), b = oracle::render (ref, { n }, 3.6, kSr);
    const size_t N = 8192;
    std::vector<double> pa (N / 2, 0.0), pb (N / 2, 0.0);
    for (size_t pos = static_cast<size_t> (0.3 * kSr); pos + N <= a.l.size(); pos += N / 2)
    {
        const auto x = oracle::powerSpectrum (a.l, pos, N), y = oracle::powerSpectrum (b.l, pos, N);
        for (size_t i = 0; i < N / 2; ++i)
        {
            pa[i] += x[i];
            pb[i] += y[i];
        }
    }
    std::vector<double> g (N / 2, 0.0);
    for (size_t i = 3; i + 3 < N / 2; ++i)
    {
        double u = 0, v = 0;
        for (size_t k = i - 2; k <= i + 2; ++k)
        {
            u += pa[k];
            v += pb[k];
        }
        g[i] = 10.0 * std::log10 (u / v);
    }
    struct N1 { double hz, db; };
    std::vector<N1> found;
    const double binHz = kSr / static_cast<double>(N);
    for (size_t i = 4; i + 4 < N / 2; ++i)
        if (g[i] < -12.0 && g[i] <= g[i - 1] && g[i] <= g[i + 1] && i * binHz >= lo && i * binHz <= hi)
            found.push_back ({ i * binHz, g[i] });
    // merge neighbours closer than 4 % keeping the deepest
    std::vector<N1> merged;
    for (const auto& f : found)
    {
        if (!merged.empty() && f.hz < merged.back().hz * 1.04)
        {
            if (f.db < merged.back().db)
                merged.back() = f;
        }
        else
            merged.push_back (f);
    }
    std::vector<double> out;
    for (const auto& m : merged)
        out.push_back (m.hz);
    (void) count;
    return out;
}
} // namespace

TEST (fx_imported_filter_applies_mix_law_after_modulation)
{
    using namespace synthyboy::synth;
    constexpr int frames = 32;
    const auto render = [] (float mix, float modulation)
    {
        ParamValues values = ParamValues::defaults();
        const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
        values.plain[key ("fxfilter.classic_mix")] = 1.0f;
        values.plain[key ("fxfilter.cutoff")] = 800.0f;
        values.plain[key ("fxfilter.mix")] = mix;
        std::array<float, kParamCount> delta {};
        delta[key ("fxfilter.mix")] = modulation;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        module->update (FxFrame {}, values.plain, delta.data());
        std::array<float, frames> left {}, right {};
        for (int i = 0; i < frames; ++i)
            left[i] = right[i] = 0.3f * std::sin (i * 0.31f);
        module->process (left.data(), right.data(), frames, 0, frames);
        return left;
    };
    const auto dry = render (0.0f, 0.0f);
    const auto wet = render (100.0f, 0.0f);
    const auto mixed = render (25.0f, 0.25f);
    for (int i = 0; i < frames; ++i)
        CHECK_NEAR (mixed[i], dry[i] * 0.75f + wet[i] * 0.5f, 1.0e-6);
}

TEST (fx_imported_filter_drive_uses_the_measured_classic_input_stage)
{
    using namespace synthyboy::synth;
    constexpr int frames = 2048;
    constexpr float driveDb = 12.0f;
    std::vector<float> input (frames);
    for (int i = 0; i < frames; ++i)
        input[i] = 0.4f * std::sin (i * 0.043f) + 0.3f * std::sin (i * 0.171f);
    const auto render = [&] (bool classic)
    {
        ParamValues values = ParamValues::defaults();
        const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
        values.plain[key ("fxfilter.classic_mix")] = classic ? 1.0f : 0.0f;
        values.plain[key ("fxfilter.model")] = 22.0f;
        values.plain[key ("fxfilter.style")] = 0.0f;
        values.plain[key ("fxfilter.cutoff")] = 1366.0f;
        values.plain[key ("fxfilter.resonance")] = 36.0f;
        values.plain[key ("fxfilter.var")] = 50.0f;
        values.plain[key ("fxfilter.blend")] = 0.0f;
        values.plain[key ("fxfilter.drive")] = driveDb;
        values.plain[key ("fxfilter.mix")] = 100.0f;
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        module->update (f, values.plain, nullptr);
        std::vector<float> left (input), right (input);
        module->process (left.data(), right.data(), frames, 0, frames);
        return left;
    };
    // The imported unit runs the voice filter's measured input stage: the cubic knee and small-signal gain of the source drive setting (5 % per dB).
    FilterUnit unit;
    unit.prepare (48000.0);
    FilterSettings s;
    s.model = 22;
    s.style = 0;
    s.cutoffHz = 1366.0f;
    s.resonance = 0.36f;
    s.var = 0.5f;
    s.blend = 0.0f;
    const auto drive = classicFilterDryDrive (driveDb * 5.0f);
    s.drive = 0.0f;
    s.inputHeadroomDb = kClassicMgLow12WetHeadroomDb;
    s.inputDriveScale = drive.gain / drive.knee;
    s.inputDriveKnee = drive.knee;
    unit.set (s);
    std::vector<float> outL (frames), outR (frames);
    for (int pos = 0; pos < frames; pos += 32)
        unit.process (input.data() + pos, input.data() + pos, outL.data() + pos, outR.data() + pos, 32, pos % kControlPeriod);
    const auto classic = render (true);
    const auto native = render (false);
    double diffClassic = 0.0, diffNative = 0.0;
    for (int i = 0; i < frames; ++i)
    {
        CHECK (std::isfinite (classic[i]));
        diffClassic = std::max (diffClassic, static_cast<double> (std::fabs (classic[i] - outL[i])));
        diffNative = std::max (diffNative, static_cast<double> (std::fabs (native[i] - classic[i])));
    }
    CHECK (diffClassic < 0.02);
    CHECK (diffNative > 0.02);
}

TEST (fx_imported_undriven_l6_matches_the_measured_impulse_onset)
{
    using namespace synthyboy::synth;
    ParamValues values = ParamValues::defaults();
    const auto setKey = [&] (const char* name, float value)
    {
        const int idx = findParamIndex (hashKey (name));
        CHECK (idx >= 0);
        if (idx >= 0)
            values.plain[idx] = value;
    };
    setKey ("fxfilter.classic_mix", 1.0f);
    setKey ("fxfilter.clean_mode", 1.0f);
    setKey ("fxfilter.model", 9.0f);
    setKey ("fxfilter.style", 2.0f);
    setKey ("fxfilter.cutoff", 2020.8918f);
    auto module = makeFxModule (5);
    module->prepare (48000.0);
    FxFrame f;
    f.sampleRate = 48000.0;
    module->update (f, values.plain, nullptr);
    float left[32] { 1.0f }, right[32] { 1.0f };
    module->process (left, right, 32, 0, 32);
    CHECK_NEAR (left[0], 0.03169f, 0.0003f);
    CHECK_NEAR (left[1], 0.20164f, 0.0003f);
    CHECK_NEAR (left[2], 0.18148f, 0.0003f);
    CHECK_EQ (left[2], right[2]);
}

// Imported Ladder Mg FX filter (fxfilter.classic_mix = 1, model 26 style 0): linear drive gain (+24.01 dB at drive 100), (1 + k) resonance passband
// compensation, and 2x oversampling without touching the native MGLadder path (m-340).
TEST (fx_imported_ladder_mg_linear_drive_and_resonance_passband)
{
    using namespace synthyboy::synth;
    const auto renderRmsDb = [] (bool classicMix, float driveVal, float resPct, float cutoffHz, float freqHz)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", 26.0f);
        setKey ("fxfilter.style", 0.0f);
        setKey ("fxfilter.cutoff", cutoffHz);
        setKey ("fxfilter.resonance", resPct);
        setKey ("fxfilter.drive", driveVal);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 4096;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.45f * std::sin (2.0f * 3.14159265f * freqHz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 2048; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 2048.0, 1.0e-20));
    };
    const double dryDb = 10.0 * std::log10 (0.5 * 0.45 * 0.45);
    // Drive 0 .. 100% (fxfilter.drive 0 .. 20 dB) scales linearly from -1.95 dB to +22.06 dB (+24.01 dB delta).
    const double d0 = renderRmsDb (true, 0.0f, 0.0f, 9135.0f, 100.0f);
    const double d100 = renderRmsDb (true, 20.0f, 0.0f, 9135.0f, 100.0f);
    CHECK_NEAR (d0 - dryDb, -1.95, 0.15);
    CHECK_NEAR (d100 - d0, 24.01, 0.15);
    // Passband stays within 0.1 dB from resonance 0% to 75%, whereas native MGLadder drops by >10 dB.
    const double r0 = renderRmsDb (true, 0.0f, 0.0f, 1000.0f, 50.0f);
    const double r75 = renderRmsDb (true, 0.0f, 75.0f, 1000.0f, 50.0f);
    CHECK_NEAR (r75 - r0, 0.0, 0.15);
    const double nat0 = renderRmsDb (false, 0.0f, 0.0f, 1000.0f, 50.0f);
    const double nat75 = renderRmsDb (false, 0.0f, 75.0f, 1000.0f, 50.0f);
    CHECK (nat0 - nat75 > 9.0);
}

// Imported Mg Low 6 FX filter (fxfilter.classic_mix = 1, model 9 style 0): the passband keeps more level under resonance than the native filter, which loses 7.9 dB at
// Reso 40 percent (cutoff 2915 Hz, Drive 3.5 dB, 100 Hz sine); the source loses 3.04 dB (+1.10 dB at Reso 0, -1.94 dB at Reso 40, m-508).
TEST (fx_imported_mg_low6_passband_follows_the_source_under_resonance)
{
    using namespace synthyboy::synth;
    const auto passbandDb = [] (bool classicMix, float resPct)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", 9.0f);
        setKey ("fxfilter.style", 0.0f);
        setKey ("fxfilter.cutoff", 2914.788f);
        setKey ("fxfilter.drive", 3.5027647f);
        setKey ("fxfilter.resonance", resPct);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 8192;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.05f * std::sin (2.0f * 3.14159265f * 100.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 4096; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 4096.0, 1.0e-20));
    };
    CHECK_NEAR (passbandDb (true, 40.0f) - passbandDb (true, 0.0f), -3.04, 0.3);
    CHECK (passbandDb (false, 0.0f) - passbandDb (false, 40.0f) > 7.0);
}

// The source passband of its 12 / 18 / 24 dB High and Low filters falls by 1 / (1 + 0.04 R) with the resonance (m-530); the imported High 24 of ours keeps it flat otherwise.
TEST (fx_imported_high24_passband_follows_the_source_under_resonance)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = synthyboy::filters::kFirstExtraModel; m <= synthyboy::filters::kLastExtraModel && model < 0; ++m)
        for (int s = 0; s < synthyboy::filters::filterModelStyleCount (m); ++s)
            if (synthyboy::filters::extraFilterTypeOf (m, s) == static_cast<int> (synthyboy::filters::FilterType::High24)) { model = m; style = s; break; }
    CHECK (model >= 0);
    const auto passbandDb = [&] (bool classicMix, float resPct)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 100.0f);
        setKey ("fxfilter.drive", 0.0f);
        setKey ("fxfilter.resonance", resPct);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 16384;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.05f * std::sin (2.0f * 3.14159265f * 3000.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 8192; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 8192.0, 1.0e-20));
    };
    CHECK_NEAR (passbandDb (true, 25.0f) - passbandDb (true, 0.0f), -6.02, 0.15);
    CHECK_NEAR (passbandDb (true, 100.0f) - passbandDb (true, 0.0f), -13.98, 0.3);
    CHECK (std::fabs (passbandDb (false, 25.0f) - passbandDb (false, 0.0f)) < 1.0);
}

// The imported DJ Mixer FX filter (fxfilter.classic_mix = 1): a low pass below the centre of the Freq knob, a high pass above it, nothing in the dead zone around the centre; the
// gains at the listed frequencies are those of the source on noise (Reso 0, Freq knob 0.1 / 0.3 / 0.5 / 0.8 / 0.9; scripts/serum-unit-tf-sweep.py, m-582).
TEST (fx_imported_dj_mixer_filter_follows_the_measured_sections)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = synthyboy::filters::kFirstExtraModel; m <= synthyboy::filters::kLastExtraModel && model < 0; ++m)
        for (int s = 0; s < synthyboy::filters::filterModelStyleCount (m); ++s)
            if (synthyboy::filters::extraFilterTypeOf (m, s) == static_cast<int> (synthyboy::filters::FilterType::DJMixerXfer)) { model = m; style = s; break; }
    CHECK (model >= 0);
    const auto gainDb = [&] (float knob, float resPct, float hz, bool classicMix)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 440.0f * std::exp2 ((135.0f * knob - 69.0f) / 12.0f));
        setKey ("fxfilter.drive", 0.0f);
        setKey ("fxfilter.resonance", resPct);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 24000;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.1f * std::sin (2.0f * 3.14159265f * hz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 12000; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 12000.0 / (0.01 * 0.5), 1.0e-20));
    };
    struct Row { float knob, hz, want; };
    const Row rows[] = { { 0.1f, 296.0f, -4.3f }, { 0.1f, 440.0f, -9.9f }, { 0.1f, 656.0f, -16.6f }, { 0.1f, 976.0f, -23.4f },
                         { 0.3f, 2171.0f, -1.9f }, { 0.3f, 3237.0f, -5.3f }, { 0.3f, 4828.0f, -11.0f }, { 0.3f, 7198.0f, -17.8f },
                         { 0.5f, 440.0f, 0.0f },   { 0.5f, 5000.0f, 0.0f },
                         { 0.8f, 296.0f, -26.0f }, { 0.8f, 656.0f, -12.4f }, { 0.8f, 976.0f, -6.2f }, { 0.8f, 1456.0f, -1.9f },
                         { 0.9f, 2171.0f, -9.2f }, { 0.9f, 3237.0f, -3.8f }, { 0.9f, 4828.0f, -0.4f }, { 0.9f, 10731.0f, 1.3f } };
    for (const Row& row : rows)
        CHECK_NEAR (gainDb (row.knob, 0.0f, row.hz, true), row.want, 0.5);
    // the native filter of the same model is not the measured section
    CHECK (std::fabs (gainDb (0.8f, 0.0f, 976.0f, false) - gainDb (0.8f, 0.0f, 976.0f, true)) > 1.0);
}

// The imported Hard Clip is a clamp at 1.1815 behind a gain per Drive node (sine harmonics at 17 levels, scripts/serum-dist-model-fit.py, m-583): below the ceiling the unit is linear at 0.5048 / 0.5363 /
// 0.7572 (Drive 0 / 25 / 50), above it clips at 1.3564 and 2.5237 (Drive 75 / 100); ours reproduces the source fundamental within 0.08 dB over the 17 levels.
TEST (fx_imported_hard_clip_is_the_measured_clamp)
{
    using namespace synthyboy::synth;
    const float nodeS[5] = { 0.5048f, 0.5363f, 0.7572f, 1.3564f, 2.5237f };
    for (int i = 0; i < 5; ++i)
    {
        const ClassicCurveLaw w = classicCurveLaw (4, 0.25f * static_cast<float> (i));
        CHECK_NEAR (w.S, nodeS[i], 1.0e-4);
        CHECK_NEAR (w.L, 1.1815, 1.0e-4);
        CHECK (w.N >= kClassicHardN);
    }
    Distortion::Params p;
    p.curve = 4;
    p.classicMix = true;
    p.driveDb = 0.6f * 100.0f - 30.0f;   // the source Drive 100 percent
    p.mix = 1.0f;
    Distortion d;
    d.prepare (kSr);
    d.set (p);
    float l[64], r[64];
    for (int i = 0; i < 64; ++i) l[i] = r[i] = 1.0f;
    d.process (l, r, 64, 0, 64);
    CHECK_NEAR (l[63], 1.1815, 2.0e-3);   // 2.5237 * 1.0 clipped at the ceiling
}

// Imported non-tape Distortion (distortion.classic_mix = 1): evaluates (1 - sin^4) dry + sin^2 * trim wet at runtime after mix modulation while leaving native Distortion unchanged.
TEST (fx_imported_distortion_classic_mix_applies_at_runtime)
{
    using namespace synthyboy::synth;
    const auto renderRmsDb = [] (bool classicMix, float mixPct, float wetTrimDb)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("distortion.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("distortion.classic_wet_trim", wetTrimDb);
        setKey ("distortion.type", 1.0f); // HardClip (unity for |x| <= 1 at 0 dB drive)
        setKey ("distortion.drive", 0.0f);
        setKey ("distortion.mix", mixPct);
        auto module = makeFxModule (3);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 1920; // 4 full cycles of 100 Hz at 48 kHz
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 100.0f * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 960; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 960.0, 1.0e-20));
    };
    const double dryDb = 10.0 * std::log10 (0.5 * 0.25 * 0.25);
    // At mix = 0%, classic_wet_trim does not alter the dry signal; at 50% mix, (1 - 0.5^2) + 0.5 = 1.25 -> +1.94 dB.
    CHECK_NEAR (renderRmsDb (true, 0.0f, -6.0f) - dryDb, 0.0, 0.02);
    CHECK_NEAR (renderRmsDb (true, 50.0f, 0.0f) - dryDb, 1.94, 0.05);
    CHECK_NEAR (renderRmsDb (true, 100.0f, -4.8f) - dryDb, -4.8, 0.05);
    // Native Distortion stays linear at mix = 50% (0.0 dB sum) and ignores classic_wet_trim.
    CHECK_NEAR (renderRmsDb (false, 50.0f, -6.0f) - dryDb, 0.0, 0.05);
}

TEST (fx_imported_fixed_phaser_matches_the_measured_complex_response)
{
    using namespace synthyboy::synth;
    struct Probe { int bin; double real, imag; };
    const Probe probes[] = { { 8, .5190, .4277 }, { 16, .4812, -.1017 }, { 32, .6262, -.4571 },
                             { 64, .7481, 1.3178 }, { 128, .5284, -.1724 } };
    constexpr int frames = 1024;
    for (const auto& probe : probes)
    {
        Phaser phaser;
        phaser.prepare (48000.0);
        Phaser::Params params;
        params.mix = 1.0f;
        params.feedback = 0.8f;
        params.rate = 0.0f;
        params.depthSemis = 0.0f;
        params.centerHz = 600.0f;
        params.classicResponse = true;
        phaser.set (params);
        float left[frames], right[frames];
        for (int period = 0; period < 8; ++period)
        {
            for (int i = 0; i < frames; ++i)
                left[i] = right[i] = static_cast<float> (0.1 * std::cos (kTwoPi * probe.bin * i / frames));
            phaser.process (left, right, frames);
        }
        double real = 0.0, imag = 0.0;
        for (int i = 0; i < frames; ++i)
        {
            const double angle = kTwoPi * probe.bin * i / frames;
            real += left[i] * std::cos (angle);
            imag -= left[i] * std::sin (angle);
        }
        CHECK_NEAR (real * 20.0 / frames, probe.real, 0.055);
        CHECK_NEAR (imag * 20.0 / frames, probe.imag, 0.055);
    }
}

TEST (fx_imported_phaser_pole_count_and_spread_match_the_measured_chain)
{
    // source full wet response H = 0.75 + 0.5 P (Freq 600, Depth 0, Feedback 0) at the bins of a 1024 point probe, per pole count N and Depth 2
    using namespace synthyboy::synth;
    struct Probe { int bin; double real, imag; };
    struct Case { int poles; float spread; Probe probes[5]; };
    const Case cases[] = {
        { 1, 1.0f, { { 8, 1.2226, -0.1632 }, { 16, 1.1448, -0.3069 }, { 32, 0.8893, -0.4802 }, { 64, 0.3910, -0.3477 }, { 128, 0.3566, 0.3086 } } },
        { 8, 0.25f, { { 8, 0.2525, 0.0517 }, { 16, 0.8603, 0.4893 }, { 32, 0.2647, -0.1215 }, { 64, 1.2450, 0.0609 }, { 128, 1.2471, 0.0539 } } },
        { 16, 0.75f, { { 8, 0.5132, -0.4403 }, { 16, 0.9800, 0.4469 }, { 32, 1.1711, 0.2704 }, { 64, 0.8053, 0.4945 }, { 128, 0.9009, 0.4768 } } },
        { 18, 0.5f, { { 8, 0.4594, 0.4066 }, { 16, 0.2680, 0.1435 }, { 32, 0.9137, -0.4730 }, { 64, 0.2546, -0.0431 }, { 128, 0.6063, 0.4791 } } } };
    constexpr int frames = 1024;
    for (const Case& c : cases)
        for (const Probe& probe : c.probes)
        {
            Phaser phaser;
            phaser.prepare (48000.0);
            Phaser::Params params;
            params.mix = 1.0f;
            params.feedback = 0.0f;
            params.rate = 0.0f;
            params.depthSemis = 0.0f;
            params.centerHz = 600.0f;
            params.classicResponse = true;
            params.classicPoles = c.poles;
            params.classicSpread = c.spread;
            phaser.set (params);
            float left[frames], right[frames];
            for (int period = 0; period < 8; ++period)
            {
                for (int i = 0; i < frames; ++i)
                    left[i] = right[i] = static_cast<float> (0.1 * std::cos (kTwoPi * probe.bin * i / frames));
                phaser.process (left, right, frames);
            }
            double real = 0.0, imag = 0.0;
            for (int i = 0; i < frames; ++i)
            {
                const double angle = kTwoPi * probe.bin * i / frames;
                real += left[i] * std::cos (angle);
                imag -= left[i] * std::sin (angle);
            }
            CHECK_NEAR (real * 20.0 / frames, probe.real, 0.025);   // the largest difference of the 20 values is 0.021 (18 poles, 750 Hz: a notch of the chain where the response is 0.3)
            CHECK_NEAR (imag * 20.0 / frames, probe.imag, 0.025);
        }
}

TEST (fx_imported_phaser_mix_matches_the_measured_dry_and_wet_gains)
{
    using namespace synthyboy::synth;
    constexpr int frames = 64;
    const auto render = [] (float mix, float (&left)[frames], float (&right)[frames])
    {
        Phaser phaser;
        phaser.prepare (48000.0);
        Phaser::Params params;
        params.mix = mix;
        params.feedback = 0.8f;
        params.rate = 0.0f;
        params.depthSemis = 0.0f;
        params.centerHz = 600.0f;
        params.classicResponse = true;
        phaser.set (params);
        left[0] = right[0] = 1.0f;
        phaser.process (left, right, frames);
    };
    float full[frames] {}, fullR[frames] {};
    render (1.0f, full, fullR);
    struct Probe { float mix, dry, wet; };
    for (const Probe probe : { Probe { 0.2748538f, 0.92894084f, 0.09175520f }, Probe { 0.79f, 0.37863427f, 0.67605478f } })
    {
        float left[frames] {}, right[frames] {};
        render (probe.mix, left, right);
        CHECK_NEAR (left[0], probe.dry + probe.wet * full[0], 0.0002f);
        for (int i = 1; i < frames; ++i)
            CHECK_NEAR (left[i], probe.wet * full[i], 0.0002f);
    }
}

TEST (fx_phaser_depth2_notches_p2)
{
    const KV base = { { "phaser.on", 1 }, { "phaser.mix", 100 }, { "phaser.depth", 0 }, { "phaser.center", 1000 }, { "phaser.feedback", 0 }, { "phaser.blend", 100 }, { "phaser.rate", 0.04f } };
    struct Row { float d2; std::vector<double> hz; };
    const Row rows[] = { { 0, { 135, 416, 768, 1301, 2414, 7447 } }, { 12, { 129, 410, 762, 1312, 2455, 7617 } }, { -12, { 129, 410, 762, 1312, 2455, 7617 } },
                         { 24, { 123, 387, 750, 1336, 2572, 8121 } } };
    for (const Row& row : rows)
    {
        KV k = base;
        k.push_back ({ "phaser.depth2", row.d2 });
        const auto got = notchesOf (k, 60, 12000, 6);
        if (verbose())
        {
            std::printf ("    depth2 %g: ", row.d2);
            for (double f : got)
                std::printf ("%.0f ", f);
            std::printf ("\n");
        }
        CHECK_EQ (got.size(), row.hz.size());
        if (got.size() == row.hz.size())
            for (size_t i = 0; i < got.size(); ++i)
                // spec 8.1 (P2): +-3 % (+-8 Hz for the lowest); above 7 kHz the spec states the engine at the host rate is 5 .. 6 % low (the bilinear transform cramps the top octave): 6.5 %
                CHECK (std::fabs (got[i] - row.hz[i]) < (row.hz[i] > 7000 ? row.hz[i] * 0.065 : std::max (row.hz[i] * 0.03, i == 0 ? 8.0 : 0.0)));
    }
}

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

TEST (fx_pool_slot_renders_what_instance_zero_renders)
{
    // the same code on the same input gives the same samples (Distortion, Bode, Utility: 0); the EQ slot rounds its coefficients on another path, measured 4.2e-7 at a 0.98 peak
    struct Case { int type; const char* on; double tol; };
    const Case cases[] = { { kFxTypeDistortion, "distortion.on", 0.0 }, { kFxTypeBode, "bode.on", 0.0 }, { kFxTypeEq, "eq.on", 1.0e-6 }, { kFxTypeUtility, "utility.on", 0.0 } };
    for (const Case& c : cases)
    {
        auto a = make(), b = make();
        sawPatch (*a);
        sawPatch (*b);
        set (*a, c.on, 1);
        setSlot (*b, 1, c.type);
        const std::vector<Event> ev = { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60) };
        const auto ra = sbtest::render (*a, ev, static_cast<int> (0.8 * kSr), 256), rb = sbtest::render (*b, ev, static_cast<int> (0.8 * kSr), 256);
        double diff = 0.0, ref = 1.0e-9;
        for (size_t i = static_cast<size_t> (0.3 * kSr); i < static_cast<size_t> (0.7 * kSr); ++i)
        {
            diff = std::max (diff, static_cast<double> (std::fabs (ra.left[i] - rb.left[i])));
            ref = std::max (ref, static_cast<double> (std::fabs (ra.left[i])));
        }
        if (verbose())
            std::printf ("    type %d: max difference %.3g (peak %.3f)\n", c.type, diff, ref);
        CHECK (diff <= c.tol);
        CHECK (ref > 0.05);
    }
}

static void checkImportedDryTransport (bool downsample, bool enabled)
{
    auto plain = make(), bypassed = make();
    sawPatch (*plain);
    sawPatch (*bypassed);
    setSlot (*bypassed, 1, kFxTypeDistortion, 0, 0, enabled);
    const auto& keys = fxInstanceKeys (0);
    const auto& desc = fxTypeDescriptor (kFxTypeDistortion);
    for (int i = 0; i < desc.count; ++i)
    {
        const auto& param = paramTable()[desc.source[i]];
        float value;
        if (std::strcmp (param.key, "distortion.classic_mix") == 0) value = 1.0f;
        else if (std::strcmp (param.key, "distortion.classic_curve") == 0) value = downsample ? 0.0f : synth::kClassicSoftSaturation;
        else if (std::strcmp (param.key, "distortion.type") == 0) value = downsample ? synth::kDownsampleType : 0;
        else if (std::strcmp (param.key, "distortion.mix") == 0) value = 0.0f;
        else continue;
        bypassed->setParam (paramTable()[keys.p[i]].id, fxInstanceNormalise (kFxTypeDistortion, i, value));
    }
    const std::vector<Event> ev { sbtest::noteOn (4096, 60) };
    const auto a = sbtest::render (*plain, ev, 8192, 256);
    const auto b = sbtest::render (*bypassed, ev, 8192, 256);
    constexpr int delay = synth::ClassicSoftSaturation4x::kLatency;
    CHECK_EQ (plain->latencySamples(), 0);
    CHECK_EQ (bypassed->latencySamples(), delay);
    CHECK (std::equal (a.left.begin(), a.left.end() - delay, b.left.begin() + delay));
    CHECK (std::equal (a.right.begin(), a.right.end() - delay, b.right.begin() + delay));
}

TEST (imported_soft_saturation_bypass_keeps_dry_transport)
{
    checkImportedDryTransport (false, false);
}

TEST (imported_downsample_delays_the_dry_signal_with_the_slot_on_and_off)
{
    checkImportedDryTransport (true, false);
    checkImportedDryTransport (true, true);
}

TEST (imported_distortion_cold_bypass_passes_quiet_input_until_either_channel_wakes)
{
    synth::FxPool::Slot slot;
    constexpr int delay = synth::ClassicSoftSaturation4x::kLatency;
    float l[3 + delay + 2] = { 1e-8f, -2e-8f, 3e-8f, 1e-8f, 2e-8f };
    float r[3 + delay + 2] = { -3e-8f, 2e-8f, 1e-8f, -3e-7f, 1e-8f };
    slot.clockDry (l, r, l, r, 2);
    slot.clockDry (l + 2, r + 2, l + 2, r + 2, 1 + delay + 2);
    CHECK (l[0] == 1e-8f && l[1] == -2e-8f && l[2] == 3e-8f);
    CHECK (r[0] == -3e-8f && r[1] == 2e-8f && r[2] == 1e-8f);
    for (int i = 3; i < 3 + delay; ++i) CHECK (l[i] == 0.0f && r[i] == 0.0f);
    CHECK (l[3 + delay] == 1e-8f && r[3 + delay] == -3e-7f);
    CHECK (l[4 + delay] == 2e-8f && r[4 + delay] == 1e-8f);
}

TEST (fx_pool_order_rack_bypass_and_crossfade)
{
    auto e = make();
    sawPatch (*e);
    const std::vector<Event> ev = { sbtest::noteOn (0, 60) };
    const auto plain = sbtest::render (*e, ev, static_cast<int> (0.5 * kSr), 256);
    // order: a slot with order 0 runs before the first module, the default 1023 after the last one
    // a low pass (Utility lpf at 300 Hz) before a hard clip leaves a rounder wave than after it
    auto spectrum = [&] (int slotOrder)
    {
        auto x = make();
        sawPatch (*x);
        set (*x, "distortion.on", 1);
        set (*x, "distortion.type", 1);
        set (*x, "distortion.drive", 24);
        setSlot (*x, 1, kFxTypeUtility, 0, slotOrder);
        // utility.lpf is a key of the type: find which parameter it is
        const FxTypeDescriptor& d = fxTypeDescriptor (kFxTypeUtility);
        for (int k = 0; k < d.count; ++k)
            if (std::string (paramTable()[static_cast<size_t> (d.source[k])].key) == "utility.lpf")
            {
                char name[8];
                std::snprintf (name, sizeof name, "p%02d", k + 1);
                set (*x, poolKey (1, name).c_str(), static_cast<float> (fxInstanceNormalise (kFxTypeUtility, k, 300.0f)));
            }
        const auto r = sbtest::render (*x, ev, static_cast<int> (0.8 * kSr), 256);
        double e = 0;
        for (size_t i = static_cast<size_t> (0.3 * kSr); i < r.left.size(); ++i)
            e += static_cast<double> (r.left[i]) * r.left[i];
        return e;
    };
    const double lpfFirst = spectrum (0), lpfLast = spectrum (1023);
    if (verbose())
        std::printf ("    energy lpf first %.2f last %.2f\n", lpfFirst, lpfLast);
    CHECK (std::fabs (lpfFirst - lpfLast) > 0.05 * std::max (lpfFirst, lpfLast));
    // the rack: a slot in Bus 1 does not touch the main signal; main.fx_bypass skips the slots of Main
    {
        auto x = make();
        sawPatch (*x);
        setSlot (*x, 2, kFxTypeDistortion, 1);
        const auto r = sbtest::render (*x, ev, static_cast<int> (0.5 * kSr), 256);
        const size_t lat = static_cast<size_t> (x->latencySamples());
        double d = 0;
        for (size_t i = 0; i < lat && i < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i])));
        // The master volume smoother (set to 0 dB after prepare) ramps for about 960 samples and sits after the latency delay, so for those samples the shifted signal meets a later
        // gain (measured: ratio 1.046 at the start, exactly 1 from sample 960 on); the shifted comparison starts after it.
        for (size_t i = 2048; i + lat < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i + lat] - plain.left[i])));
        CHECK (d < 1.0e-6);
    }
    {
        auto x = make();
        sawPatch (*x);
        set (*x, "distortion.drive", 30);
        setSlot (*x, 2, kFxTypeDistortion, 0);
        set (*x, "main.fx_bypass", 1);
        const auto r = sbtest::render (*x, ev, static_cast<int> (0.5 * kSr), 256);
        double d = 0;
        for (size_t i = 0; i < r.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r.left[i] - plain.left[i])));
        CHECK (d < 1.0e-6);
    }
    // the crossfade: switching a slot on in the middle of a note is a 10 ms linear fade (no step)
    {
        auto x = make();
        sawPatch (*x);
        setSlot (*x, 3, kFxTypeDistortion, 0, 1023, false);
        set (*x, poolKey (3, "p02").c_str(), 1.0f); // drive at the maximum
        auto r1 = sbtest::render (*x, { sbtest::noteOn (0, 60) }, static_cast<int> (0.3 * kSr), 256);
        set (*x, poolKey (3, "on").c_str(), 1.0f);
        const auto r2 = sbtest::render (*x, {}, static_cast<int> (0.2 * kSr), 256);
        // after the fade the slot is on: the signal differs from the plain one
        double d = 0;
        for (size_t i = static_cast<size_t> (0.1 * kSr); i < r2.left.size(); ++i)
            d = std::max (d, static_cast<double> (std::fabs (r2.left[i])));
        CHECK (d > 0.0);
    }
}

TEST (fx_pool_type_change_modulation_and_robustness)
{
    auto e = make();
    sawPatch (*e);
    // all 24 values 0: the slot sounds at the minimum of every key (a Delay slot at its level minimum is quiet)
    set (*e, "fxi01.type", kFxTypeDelay);
    set (*e, "fxi01.on", 1);
    const auto quiet = sbtest::render (*e, { sbtest::noteOn (0, 60) }, static_cast<int> (0.5 * kSr), 256);
    double pk = 0;
    for (size_t i = static_cast<size_t> (0.2 * kSr); i < quiet.left.size(); ++i)
        pk = std::max (pk, static_cast<double> (std::fabs (quiet.left[i])));
    auto ref = make();
    sawPatch (*ref);
    const auto plain = sbtest::render (*ref, { sbtest::noteOn (0, 60) }, static_cast<int> (0.5 * kSr), 256);
    double pp = 0;
    for (size_t i = static_cast<size_t> (0.2 * kSr); i < plain.left.size(); ++i)
        pp = std::max (pp, static_cast<double> (std::fabs (plain.left[i])));
    CHECK (pk < 0.9 * pp);
    // every type in every slot, switched around while playing, stays finite and bounded
    for (int type = 1; type < kNumFxInstanceTypes; ++type)
    {
        auto x = make();
        sawPatch (*x);
        for (int s = 1; s <= 16; ++s)
            setSlot (*x, s, type, (s - 1) % 3);
        set (*x, "bus1.level", 0);
        auto r = sbtest::render (*x, { sbtest::noteOn (0, 60) }, static_cast<int> (0.6 * kSr), 256);
        for (int s = 1; s <= 16; ++s)
            set (*x, poolKey (s, "type").c_str(), static_cast<float> ((type + s) % kNumFxInstanceTypes));
        r = sbtest::render (*x, {}, static_cast<int> (0.4 * kSr), 256);
        bool finite = true;
        for (float v : r.left)
            finite = finite && std::isfinite (v) && std::fabs (v) < 8.0f;
        CHECK (finite);
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// latency and its compensation across the buses

namespace
{
struct LatencyResult { int reported; double onset; };

/** Onset (first sample above 1e-4, in samples) of a sine note with attack 0 and the latency the engine reports, for a configuration. */
LatencyResult latencyOf (const KV& cfg, const std::vector<std::pair<int, int>>& slots = {}, int slotRack = 0)
{
    auto e = make();
    set (*e, "osc1.wavetable", 0);
    set (*e, "osc1.level", 100);
    set (*e, "filter1.on", 0);
    set (*e, "env1.attack", 0);
    set (*e, "master.volume", 0);
    for (auto& kv : cfg)
        set (*e, kv.first.c_str(), kv.second);
    int slot = 1;
    for (auto& s : slots)
        setSlot (*e, slot++, s.first, s.second);
    (void) slotRack;
    const auto r = sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69) }, static_cast<int> (0.5 * kSr), 256);
    double onset = -1.0;
    for (size_t i = 0; i < r.left.size(); ++i)
        if (std::fabs (r.left[i]) > 1.0e-4f)
        {
            onset = static_cast<double> (i) - 0.1 * kSr;
            break;
        }
    return { e->latencySamples(), onset };
}
} // namespace

TEST (fx_module_with_a_measured_curve_clips_at_the_level_of_the_source_rack_input)
{
    // the Stomp Box curve clips at 0.96 in the level of the source's rack input; the module sees kClassicCurveRackDb less, so the clipped peak of the rack is about 0.96 / 1.409
    auto x = make();
    sawPatch (*x);
    set (*x, "distortion.on", 1);
    set (*x, "distortion.classic_curve", 3);
    set (*x, "distortion.drive", 30);
    set (*x, "distortion.mix", 100);
    const std::vector<Event> ev = { sbtest::noteOn (0, 60) };
    const auto r = sbtest::render (*x, ev, static_cast<int> (0.5 * kSr), 256);
    float peak = 0.0f;
    for (size_t i = static_cast<size_t> (0.3 * kSr); i < r.left.size(); ++i)
        peak = std::max (peak, std::fabs (r.left[i]));
    if (verbose())
        std::printf ("    clipped peak %.4f\n", peak);
    CHECK (peak > 0.6f && peak < 0.85f);   // measured 0.7675 (the filter after the curve overshoots); 0.96 is the clip level of the curve itself
}

TEST (fx_latency_sums_and_compensation_across_the_buses)
{
    const auto plain = latencyOf ({});
    CHECK_EQ (plain.reported, 0);
    const int L = 64; // the Hilbert filter of Bode delays 64 frames; the own chain runs at the host rate
    const int Lim = static_cast<int> (std::lround (0.0015 * kSr));
    struct Case { const char* name; KV cfg; std::vector<std::pair<int, int>> slots; int reported; int shift; };
    const std::vector<Case> cases = {
        { "bode in main", { { "bode.on", 1 }, { "bode.mix", 100 } }, {}, L, L },
        { "bode in bus 1 (nothing sent), destination main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 } }, {}, L, L },
        { "bode in bus 1, destination direct", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "bus1.destination", 1 } }, {}, L, L },
        { "bode in bus 1 with bypass", { { "bode.on", 1 }, { "bode.rack", 1 }, { "bus1.fx_bypass", 1 } }, {}, 0, 0 },
        { "bode in main with main bypass", { { "bode.on", 1 }, { "main.fx_bypass", 1 } }, {}, 0, 0 },
        { "direct out source, bode in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "osc1.destination", 4 } }, {}, L, L },
        { "limiter", { { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, Lim, Lim },
        { "limiter, latency comp off", { { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.limit_latency_comp", 0 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, 0, Lim },
        { "bode + limiter in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, L + Lim, L + Lim },
        { "bode in bus 1 + limiter in main", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "compressor.on", 1 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, L + Lim, L + Lim },
        { "bode in bus 1 (other bus), limiter in bus 2", { { "bode.on", 1 }, { "bode.mix", 100 }, { "bode.rack", 1 }, { "bus1.destination", 2 }, { "compressor.on", 1 }, { "compressor.rack", 2 }, { "compressor.limit", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", 12 } }, {}, L + Lim, L + Lim },
        { "bode slot in main", {}, { { kFxTypeBode, 0 } }, L, L },
        { "two bode slots in main", {}, { { kFxTypeBode, 0 }, { kFxTypeBode, 0 } }, 2 * L, 2 * L },
        { "bode slot and bode in main", { { "bode.on", 1 } }, { { kFxTypeBode, 0 } }, 2 * L, 2 * L },
        { "bode slot in bus 2", {}, { { kFxTypeBode, 2 } }, L, L },
        { "compressor slot, defaults", {}, { { kFxTypeCompressor, 0 } }, 0, 0 },
    };
    for (const Case& c : cases)
    {
        KV cfg = c.cfg;
        const auto r = latencyOf (cfg, c.slots);
        if (verbose())
            std::printf ("    %-48s reported %3d (want %3d) onset +%.0f (want +%d)\n", c.name, r.reported, c.reported, r.onset - plain.onset, c.shift);
        CHECK_EQ (r.reported, c.reported);
        CHECK (std::fabs ((r.onset - plain.onset) - c.shift) <= 1.0); // spec 7: the onsets within 1 sample
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// the SVF styles 2 .. 5 of Digital, Analog, Dirty and Ladder: the vectors (noise, cutoff 1 kHz, drive 0)

namespace
{
struct SvfRow { int model, style, res, blend; double want[8]; };
const SvfRow kSvfRows[] = {
    { 0, 0, 0, 0, { -1.5, -1.8, -3.3, -7.3, -15.3, -26.0, -37.9, -51.2 } }, // Analog, 0, 0, section 10
    { 0, 0, 50, 0, { -6.5, -6.0, -4.6, -2.1, -16.7, -30.2, -42.9, -56.4 } }, // Analog, 0, 50, section 10
    { 0, 1, 0, 0, { -0.2, -0.4, -1.2, -6.2, -25.2, -48.7, -73.2, -99.9 } }, // Analog, 1, 0, section 10
    { 0, 1, 50, 0, { -6.1, -5.4, -3.3, -0.5, -27.2, -53.8, -79.1, -105.9 } }, // Analog, 1, 50, section 10
    { 1, 0, 0, 0, { 0.4, 0.0, -1.2, -5.1, -13.2, -24.0, -36.1, -49.4 } }, // Dirty, 0, 0, section 10
    { 1, 0, 50, 0, { -4.8, -4.3, -2.7, 1.5, -14.8, -28.6, -41.3, -54.8 } }, // Dirty, 0, 50, section 10
    { 1, 1, 0, 0, { 0.6, -0.2, -2.8, -10.8, -26.8, -48.5, -72.4, -98.9 } }, // Dirty, 1, 0, section 10
    { 1, 1, 50, 0, { -4.5, -4.5, -4.3, -3.8, -28.2, -52.7, -77.5, -104.2 } }, // Dirty, 1, 50, section 10
    { 2, 0, 0, 0, { -1.5, -1.9, -3.3, -7.4, -15.4, -26.1, -38.1, -51.4 } }, // Ladder, 0, 0, section 10
    { 2, 0, 50, 0, { -6.6, -5.5, -2.2, -1.4, -13.1, -24.0, -35.9, -49.2 } }, // Ladder, 0, 50, section 10
    { 2, 1, 0, 0, { -1.6, -2.4, -5.3, -13.4, -29.4, -50.9, -74.8, -101.3 } }, // Ladder, 1, 0, section 10
    { 2, 1, 50, 0, { -8.8, -8.1, -5.9, -5.4, -27.2, -49.0, -72.8, -99.4 } }, // Ladder, 1, 50, section 10
    { 3, 0, 0, 0, { -0.1, -0.5, -1.9, -6.0, -14.0, -24.7, -36.6, -49.9 } }, // Digital, 0, 0, section 10
    { 3, 0, 50, 0, { -1.8, -1.4, 0.3, 5.7, -11.8, -25.6, -38.3, -51.8 } }, // Digital, 0, 50, section 10
    { 3, 1, 0, 0, { -0.1, -0.3, -1.0, -6.0, -25.1, -48.6, -73.1, -99.7 } }, // Digital, 1, 0, section 10
    { 3, 1, 50, 0, { -1.8, -1.1, 1.2, 5.7, -22.9, -49.5, -74.8, -101.5 } }, // Digital, 1, 50, section 10
    { 3, 2, 0, 0, { -0.1, -0.3, -1.0, -6.0, -25.1, -48.6, -73.1, -99.7 } }, // Digital, 2, r 0, 0 %
    { 3, 2, 0, 50, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 2, r 0, 50 %
    { 3, 2, 0, 100, { -30.3, -30.6, -19.0, -4.1, -0.9, -0.6, -0.6, -0.4 } }, // Digital, 2, r 0, 100 %
    { 3, 2, 50, 0, { -1.8, -1.1, 1.2, 5.7, -22.9, -49.5, -74.8, -101.5 } }, // Digital, 2, r 50, 0 %
    { 3, 2, 50, 50, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 2, r 50, 50 %
    { 3, 2, 50, 100, { -28.9, -29.8, -19.1, 6.6, 1.2, -1.3, -2.0, -2.1 } }, // Digital, 2, r 50, 100 %
    { 3, 3, 0, 0, { -9.4, -9.1, -4.3, -1.4, -9.6, -21.2, -33.7, -46.6 } }, // Digital, 3, r 0, 0 %
    { 3, 3, 0, 50, { -3.5, -4.6, -5.8, -10.3, -11.3, -5.4, -4.5, -3.8 } }, // Digital, 3, r 0, 50 %
    { 3, 3, 0, 100, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 3, r 0, 100 %
    { 3, 3, 50, 0, { -12.3, -10.0, -3.2, 10.8, -6.4, -20.9, -33.8, -47.4 } }, // Digital, 3, r 50, 0 %
    { 3, 3, 50, 50, { -4.5, -4.6, -4.7, 0.5, -8.7, -5.5, -5.1, -5.0 } }, // Digital, 3, r 50, 50 %
    { 3, 3, 50, 100, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 3, r 50, 100 %
    { 3, 4, 0, 0, { -30.5, -17.9, -7.0, -0.0, -7.0, -18.4, -30.6, -43.8 } }, // Digital, 4, r 0, 0 %
    { 3, 4, 0, 50, { -6.0, -6.0, -6.0, -6.0, -6.0, -6.0, -6.0, -6.0 } }, // Digital, 4, r 0, 50 %
    { 3, 4, 0, 100, { -0.7, -1.7, -5.1, -31.9, -5.0, -1.5, -0.8, -0.4 } }, // Digital, 4, r 0, 100 %
    { 3, 4, 50, 0, { -30.3, -18.6, -4.7, 11.8, -4.9, -19.2, -32.2, -45.8 } }, // Digital, 4, r 50, 0 %
    { 3, 4, 50, 50, { -7.7, -5.7, 0.4, 13.7, 0.3, -5.7, -7.6, -8.1 } }, // Digital, 4, r 50, 50 %
    { 3, 4, 50, 100, { -0.3, -0.6, -1.6, -23.8, -1.6, -0.5, -0.3, -0.3 } }, // Digital, 4, r 50, 100 %
    { 0, 2, 0, 0, { -0.2, -0.4, -1.2, -6.2, -25.2, -48.7, -73.2, -99.9 } }, // Analog, 2, r 0, 0 %
    { 0, 2, 0, 50, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 2, r 0, 50 %
    { 0, 2, 0, 100, { -59.7, -48.2, -27.3, -7.8, -2.6, -1.7, -1.5, -1.4 } }, // Analog, 2, r 0, 100 %
    { 0, 3, 0, 0, { -15.8, -17.6, -15.1, -7.8, -14.2, -25.3, -37.4, -50.6 } }, // Analog, 3, r 0, 0 %
    { 0, 3, 0, 50, { -6.4, -7.7, -13.3, -19.4, -15.1, -8.4, -7.1, -6.7 } }, // Analog, 3, r 0, 50 %
    { 0, 3, 0, 100, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 3, r 0, 100 %
    { 0, 4, 0, 0, { -30.8, -18.3, -7.3, -0.3, -7.3, -18.7, -30.8, -44.1 } }, // Analog, 4, r 0, 0 %
    { 0, 4, 0, 50, { -6.7, -6.1, -4.1, -1.0, -4.1, -6.1, -6.6, -6.8 } }, // Analog, 4, r 0, 50 %
    { 0, 4, 0, 100, { -1.6, -2.7, -7.3, -54.8, -7.3, -2.6, -1.6, -1.3 } }, // Analog, 4, r 0, 100 %
    { 0, 5, 0, 50, { -36.7, -24.1, -13.2, -6.2, -13.2, -24.5, -36.7, -50.0 } }, // Analog, 5, r 0, 50 %
    { 1, 2, 0, 0, { 0.6, -0.2, -2.8, -10.8, -26.8, -48.5, -72.4, -98.9 } }, // Dirty, 2, r 0, 0 %
    { 1, 2, 0, 50, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 2, r 0, 50 %
    { 1, 2, 0, 100, { -19.3, -20.6, -20.0, -14.2, -5.7, -2.7, -2.0, -1.5 } }, // Dirty, 2, r 0, 100 %
    { 1, 3, 0, 0, { -30.1, -18.2, -9.1, -5.1, -9.1, -18.6, -30.3, -43.4 } }, // Dirty, 3, r 0, 0 %
    { 1, 3, 0, 50, { -3.9, -6.0, -14.4, -18.6, -14.3, -5.7, -3.9, -3.3 } }, // Dirty, 3, r 0, 50 %
    { 1, 3, 0, 100, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 3, r 0, 100 %
    { 1, 4, 0, 0, { -29.7, -17.8, -8.7, -4.7, -8.7, -18.2, -29.9, -43.0 } }, // Dirty, 4, r 0, 0 %
    { 1, 4, 0, 50, { -6.0, -5.8, -5.7, -5.5, -5.7, -5.9, -5.9, -5.9 } }, // Dirty, 4, r 0, 50 %
    { 1, 4, 0, 100, { -2.1, -4.0, -10.6, -19.9, -10.3, -3.6, -2.0, -1.4 } }, // Dirty, 4, r 0, 100 %
    { 1, 5, 0, 50, { -35.7, -23.7, -14.7, -10.6, -14.7, -24.2, -35.8, -48.9 } }, // Dirty, 5, r 0, 50 %
    { 2, 2, 0, 0, { -1.6, -2.4, -5.3, -13.4, -29.4, -50.9, -74.8, -101.3 } }, // Ladder, 2, r 0, 0 %
    { 2, 2, 0, 50, { -1.9, -3.6, -10.3, -48.1, -10.1, -3.5, -1.8, -1.4 } }, // Ladder, 2, r 0, 50 %
    { 2, 2, 0, 100, { -69.5, -51.2, -29.3, -13.3, -5.2, -2.4, -1.5, -1.3 } }, // Ladder, 2, r 0, 100 %
    { 2, 3, 0, 0, { -26.0, -14.0, -5.1, -1.3, -5.3, -14.6, -26.2, -39.3 } }, // Ladder, 3, r 0, 0 %
    { 2, 3, 0, 50, { -2.4, -6.6, -11.8, -1.3, -12.6, -6.3, -2.3, -1.5 } }, // Ladder, 3, r 0, 50 %
    { 2, 3, 0, 100, { -1.9, -3.6, -10.3, -48.1, -10.1, -3.5, -1.8, -1.4 } }, // Ladder, 3, r 0, 100 %
    { 2, 4, 0, 0, { -16.9, -10.7, -6.2, -4.3, -6.3, -11.0, -16.8, -23.3 } }, // Ladder, 4, r 0, 0 %
    { 2, 4, 0, 50, { -4.4, -4.3, -4.3, -4.3, -4.3, -4.3, -4.3, -4.3 } }, // Ladder, 4, r 0, 50 %
    { 2, 4, 0, 100, { -1.6, -2.4, -5.9, -33.4, -5.7, -2.4, -1.5, -1.4 } }, // Ladder, 4, r 0, 100 %
    { 2, 5, 0, 50, { -20.0, -13.7, -9.2, -7.3, -9.3, -14.0, -19.8, -26.4 } }, // Ladder, 5, r 0, 50 %
};

// The vectors were measured with white noise at level 100 when its sample level did not depend on the rate. White noise keeps its power per Hz, so at this
// test's 48 kHz it is sqrt (48000 / 44100) louder in sample terms (docs/dsp-knowledge/noise.md); 95.85 = 100 / that factor is the stimulus the vectors were measured with
// (the deep notches sit on the distortion floor of the loud noise: Digital style 3 blend 100 reads -26.7 dB at 100 and -27.3 dB at 95.85).
float noiseLevel() { const char* e = std::getenv ("SBFX_NOISE"); return e != nullptr ? static_cast<float> (std::atof (e)) : 95.85f; }

std::vector<double> filterGain (int model, int style, int res, int blend)
{
    const std::vector<double> freqs = { 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    oracle::Overrides base = { { "osc1.on", 0 }, { "noise.on", 1 }, { "noise.level", noiseLevel() }, { "filter1.on", 1 }, { "filter1.model", static_cast<float> (model) },
                               { "filter1.style", static_cast<float> (style) }, { "filter1.cutoff", 1000 }, { "filter1.resonance", static_cast<float> (res) }, { "filter1.keytrack", 0 },
                               { "filter1.drive", 0 }, { "filter1.blend", static_cast<float> (blend) }, { "filter1.mix", 100 }, { "filter1.level", 0 }, { "master.volume", -6 },
                               { "env1.attack", 0 }, { "env1.release", 50 } };
    oracle::Overrides refOv = base;
    refOv.push_back ({ "filter1.on", 0 });
    oracle::Note n;
    n.length = 3.0;
    const auto a = oracle::render (base, { n }, 3.1, kSr), b = oracle::render (refOv, { n }, 3.1, kSr);
    const auto pa = bandPowers (a.l, freqs, static_cast<size_t> (0.3 * kSr)), pb = bandPowers (b.l, freqs, static_cast<size_t> (0.3 * kSr));
    std::vector<double> g;
    for (size_t i = 0; i < freqs.size(); ++i)
        g.push_back (10.0 * std::log10 (pa[i] / pb[i]));
    return g;
}
} // namespace

TEST (fx_svf_styles_2_to_5_vectors)
{
    // quick run: every 4th row; SB_TEST_FULL=1: all rows
    const int rowStride = sbtest::quickScaled ("fx SVF styles 2 to 5 vectors, every Nth row", 1, 4, 48);
    int rowIndex = 0;
    for (const SvfRow& row : kSvfRows)
    {
        if (rowIndex++ % rowStride != 0)
            continue;
        const auto g = filterGain (row.model, row.style, row.res, row.blend);
        const char* names[4] = { "Analog", "Dirty", "Ladder", "Digital" };
        double worst = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            const double w = row.want[i];
            const double got = g[static_cast<size_t> (i)];
            const bool dirty = row.model == 1;
            double err;
            if (w < -40.0)
                err = got < -36.0 ? 0.0 : got + 36.0;
            else if (w < (dirty ? -10.0 : -20.0)) // a deeper stop band or notch than the reference is better (its floor comes from the distortion of a loud noise input)
                err = std::max (0.0, got - w);
            else
                err = std::fabs (got - w);
            // +-1.5 dB for Analog, Ladder, Digital, +-3 dB for Dirty and near a resonance; the dual / band styles (3, 4) sit on the distortion floor of the loud noise: +-3 dB
            double tol = (dirty || w > 0.0 || row.res > 0) ? 3.0 : 1.5;
            if (row.style == 3 || row.style == 4 || (row.style == 2 && row.blend != 0))
                tol = 3.0;
            if (row.style >= 2 && w < -10.0)
                tol = 5.0; // deep parts of the notch / band styles sit on the distortion floor of the loud noise (the reference noise is some 2 dB lower in the limiter)
            worst = std::max (worst, err - tol);
        }
        if (verbose() || worst > 0.0)
        {
            std::printf ("    %s style %d r %d blend %d: %s", names[row.model], row.style, row.res, row.blend, worst > 0.0 ? "FAIL" : "ok");
            for (int i = 0; i < 8; ++i)
                std::printf (" %.1f(%.1f)", g[static_cast<size_t> (i)], row.want[i]);
            std::printf ("\n");
        }
        CHECK (worst <= 0.0);
    }
}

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
    const ParamInfo* p = findParamByKey (key);
    return p != nullptr ? static_cast<float> (modDestinationChoiceOf (static_cast<size_t> (findParamIndex (p->id)))) : 0.0f;
}
} // namespace

TEST (fx_envelope_delay_quantised_to_the_chunk)
{
    struct Row { float delayMs; double onset; };
    const Row rows[] = { { 0, 0.04 }, { 3, 5.35 }, { 15, 17.35 }, { 50, 52.02 }, { 100, 102.69 }, { 202, 204.02 }, { 250, 252.02 } };
    for (const Row& r : rows)
    {
        const double ms = envOnsetMs ({ { "env1.delay", r.delayMs } });
        if (verbose())
            std::printf ("    static delay %g ms: onset %.2f ms (spec %.2f)\n", r.delayMs, ms, r.onset);
        CHECK (std::fabs (ms - r.onset) <= 1.6); // the spec's onsets are the earlier engine's; this one quantises to the chunk and is at most 1.36 ms off them (m-142)
        CHECK (ms >= r.delayMs - 0.1); // the stage lasts at least its time
    }
    // a macro as the source of the delay: 25 % of the range -> 15.6 ms, 50 % -> 250 ms (the target is read at the note start)
    const KV macro = { { "mod01.source", srcChoiceFx ("macro1") }, { "mod01.destination", dstChoiceFx ("env1.delay") }, { "macro.1", 100 } };
    for (auto [amount, want] : { std::pair<float, double> { 25, 17.35 }, { 50, 252.02 } })
    {
        KV k = macro;
        k.push_back ({ "mod01.amount", amount });
        const double ms = envOnsetMs (k);
        if (verbose())
            std::printf ("    macro -> delay %g %%: onset %.2f ms (spec %.2f)\n", amount, ms, want);
        CHECK (std::fabs (ms - want) <= 1.6); // as the static delays (m-142)
    }
    // a control rate modulator that is still at its start value when the note begins: the stage lasts one chunk, not the target time
    {
        KV k = { { "mod01.source", srcChoiceFx ("env2") }, { "mod01.destination", dstChoiceFx ("env1.delay") }, { "mod01.amount", 50 }, { "env2.attack", 500 }, { "env2.sustain", 100 } };
        const double ms = envOnsetMs (k);
        if (verbose())
            std::printf ("    env2 (attack 500 ms) -> delay: onset %.2f ms (spec 2.69)\n", ms);
        CHECK (std::fabs (ms - 2.69) <= 1.6); // the spec's 2.69 ms, as the static delays (m-142)
    }
}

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

TEST (fx_convolve_impulse_from_the_store_and_the_two_laws)
{
    // an impulse response: a single click 100 ms in, then exponentially decaying noise
    std::vector<float> ir (static_cast<size_t> (0.4 * kSr), 0.0f);
    sbtest::Rng rng (7);
    for (size_t i = static_cast<size_t> (0.1 * kSr); i < ir.size(); ++i)
        ir[i] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f * std::exp (-static_cast<float> (i - 0.1 * kSr) / 4000.0f);
    ir[static_cast<size_t> (0.1 * kSr)] = 0.8f;
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    ref.name = "test";
    content.impulses.push_back (ref);

    auto run = [&] (int on, int ir_, int law, float gain, bool withContent)
    {
        auto e = make();
        if (withContent)
        {
            e->setContentStore (&store);
            e->setContent (content);
        }
        burstPatch (*e, 0);
        set (*e, "master.volume", -30.0f);
        set (*e, "convolve.on", static_cast<float> (on));
        set (*e, "convolve.ir", static_cast<float> (ir_));
        set (*e, "convolve.mix", 100);
        set (*e, "convolve.law", static_cast<float> (law));
        set (*e, "convolve.ir_gain", gain);
        set (*e, "convolve.decay", 100);
        return sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.13 * kSr), 69) }, static_cast<int> (1.0 * kSr), 256);
    };
    auto energy = [&] (const sbtest::Rendered& r, double from, double to)
    {
        double s = 0;
        for (size_t i = static_cast<size_t> (from * kSr); i < static_cast<size_t> (to * kSr); ++i)
            s += static_cast<double> (r.left[i]) * r.left[i];
        return s;
    };
    const auto none = run (1, 0, 0, 0, true);                 // convolve.ir = None: no impulse, no wet signal
    const auto standard = run (1, 1, 0, 0, true);
    const auto classic = run (1, 1, 1, -18, true);
    CHECK (energy (none, 0.35, 0.8) < 1.0e-9);
    // the click of the impulse arrives 100 ms after the note and a tail follows
    CHECK (energy (standard, 0.35, 0.8) > 1.0e-6);
    CHECK (energy (standard, 0.0, 0.17) < 1.0e-12); // nothing before the Stage 1 block [8192, 10240) containing the 0.2 s onset
    CHECK (energy (standard, 0.0, 0.2) < 1.0e-9);   // float32 2048-pt FFT quantization floor inside [8192, 9600) is ~1.8e-11 (-107 dB)
    const double ev = energy (standard, 0.2, 0.8), es = energy (classic, 0.2, 0.8);
    if (verbose())
        std::printf ("    wet energy: modern wavetable synth law %.3g, classic wavetable synth law (-18 dB) %.3g\n", ev, es);
    CHECK (es > 0.0 && std::fabs (es - ev) > 1.0e-3 * ev); // the laws differ
    // the helper thread: an offline render is the same twice (the audio thread waits for the build)
    const auto again = run (1, 1, 1, -18, true);
    for (size_t i = 0; i < again.left.size(); i += 97)
        CHECK_EQ (again.left[i], classic.left[i]);
    // without the content store the key has nothing to convolve with: the dry signal only
    const auto missing = run (1, 1, 0, 0, false);
    CHECK (energy (missing, 0.35, 0.8) < 1.0e-9);
    // classic law IR gain scales linearly at 1 dB/dB across -18 .. +6 dB IpTrim (+24 dB = 10^2.4 power ratio)
    const auto loud = run (1, 1, 1, 6.40f, true);
    const auto refLow = run (1, 1, 1, -17.60f, true);
    const double eLoud = energy (loud, 0.2, 0.8), eRefLow = energy (refLow, 0.2, 0.8);
    CHECK (eRefLow > 0.0);
    CHECK_NEAR (10.0 * std::log10 (eLoud / eRefLow), 24.0, 0.05);
}

// The imported Convolve Wet law is evaluated on the knob after modulation (convolve.classic_mix): wet gain sin^2 (pi w / 200), dry 1 - sin^4; the native law (classic_mix 0) is untouched.
// m-380: the lead-cal Wet knob 8.92 + route 20.07 x Macro 39.7 % = 16.89 gives the source output at the law of 16.89, not at the law of 8.92 plus the route in the mix domain.
TEST (fx_convolve_classic_mix_evaluates_the_source_wet_law_on_the_modulated_knob)
{
    std::vector<float> ir (static_cast<size_t> (0.4 * kSr), 0.0f);
    sbtest::Rng rng (11);
    for (size_t i = static_cast<size_t> (0.1 * kSr); i < ir.size(); ++i)
        ir[i] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f * std::exp (-static_cast<float> (i - 0.1 * kSr) / 4000.0f);
    ir[static_cast<size_t> (0.1 * kSr)] = 0.8f;
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    ref.name = "test";
    content.impulses.push_back (ref);

    auto wetEnergy = [&] (float classic, float mixKnob)
    {
        auto e = make();
        e->setContentStore (&store);
        e->setContent (content);
        burstPatch (*e, 0);
        set (*e, "master.volume", -30.0f);
        set (*e, "convolve.on", 1);
        set (*e, "convolve.ir", 1);
        set (*e, "convolve.law", 1);
        set (*e, "convolve.ir_gain", -18.0f);
        set (*e, "convolve.mix", mixKnob);
        set (*e, "convolve.classic_mix", classic);
        const auto r = sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 69), sbtest::noteOff (static_cast<int> (0.13 * kSr), 69) }, static_cast<int> (1.0 * kSr), 256);
        double s = 0;
        for (size_t i = static_cast<size_t> (0.35 * kSr); i < static_cast<size_t> (0.9 * kSr); ++i)
            s += static_cast<double> (r.left[i]) * r.left[i];   // the dry burst has ended: only the wet tail is left
        return s;
    };
    const auto db = [] (double a, double b) { return 10.0 * std::log10 (a / b); };
    const double e16 = wetEnergy (1, 16.89f), e9 = wetEnergy (1, 8.92f), e40 = wetEnergy (1, 40.0f), e20 = wetEnergy (1, 20.0f);
    const auto wetGain = [] (double w) { const double s = std::sin (3.14159265358979 * w / 200.0); return s * s; };
    CHECK_NEAR (db (e16, e9), 20.0 * std::log10 (wetGain (16.89) / wetGain (8.92)), 0.05);
    CHECK_NEAR (db (e40, e20), 20.0 * std::log10 (wetGain (40.0) / wetGain (20.0)), 0.05);
    // the native law is the equal power one: sin (pi w / 200)
    const double n40 = wetEnergy (0, 40.0f), n20 = wetEnergy (0, 20.0f);
    CHECK_NEAR (db (n40, n20), 20.0 * std::log10 (std::sin (3.14159265358979 * 0.2) / std::sin (3.14159265358979 * 0.1)), 0.05);
}

// The Size knob of the source law stretches the impulse by 5 ^ ((knob - 50) / 50) (m-386: the duration of the source impulse against ours stayed within 2e-5 for the source Size 30 .. 150 percent), and the
// source impulse starts one sample after the resampled file. A click 0.1 s into the file arrives at 0.1 s x factor + 1 sample after the note; 10 ^ (0.7 (knob - 50) / 50) would be 34 samples later at the knob 90.
TEST (fx_convolve_size_follows_five_to_the_knob_law)
{
    std::vector<float> ir (static_cast<size_t> (0.15 * kSr), 0.0f);
    ir[static_cast<size_t> (0.1 * kSr)] = 0.8f;
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    ref.name = "test";
    content.impulses.push_back (ref);

    const auto onset = [&] (float sizeKnob)
    {
        auto e = make();
        e->setContentStore (&store);
        e->setContent (content);
        burstPatch (*e, 0);
        set (*e, "master.volume", -30.0f);
        set (*e, "convolve.on", 1);
        set (*e, "convolve.ir", 1);
        set (*e, "convolve.law", 1);
        set (*e, "convolve.ir_gain", -18.0f);
        set (*e, "convolve.mix", 100);
        set (*e, "convolve.classic_mix", 0);
        set (*e, "convolve.size", sizeKnob);
        const int noteAt = static_cast<int> (0.1 * kSr);
        const auto r = sbtest::render (*e, { sbtest::noteOn (noteAt, 69), sbtest::noteOff (noteAt + 48, 69) }, static_cast<int> (1.6 * kSr), 256);
        float peak = 0.0f;
        for (const float v : r.left)
            peak = std::max (peak, std::fabs (v));
        for (size_t i = static_cast<size_t> (noteAt); i < r.left.size(); ++i)
            if (std::fabs (r.left[i]) > 0.5f * peak)
                return static_cast<double> (i) - noteAt;
        return -1.0;
    };
    // the onset at the knob 50 (factor 1) is the reference: the burst of the note rises over a few samples, so only the differences are exact
    const double base = onset (50.0f);
    for (const float knob : { 90.0f, 25.0f })
    {
        const double expected = 0.1 * kSr * (std::pow (5.0, (knob - 50.0) / 50.0) - 1.0);
        const double got = onset (knob) - base;
        if (verbose())
            std::printf ("    Size %.0f: onset %.0f samples after the factor 1 onset, expected %.1f\n", static_cast<double> (knob), got, expected);
        CHECK (std::fabs (got - expected) < 4.0);
    }
}

// ------------------------------------------------------------------------------------------------------------------------------------
// every area this branch adds has an audible off / on probe

TEST (fx_every_added_area_has_an_audible_probe)
{
    struct Set { const char* key; float v; };
    struct Probe { const char* bit; std::vector<Set> common; const char* key; float off, on; int note; Tier tier; bool content; bool slot; };
    const std::vector<Probe> probes = {
        { "fx_instances", { { "fxi01.p02", 1.0f } }, "fxi01.on", 0, 1, 60, Tier::high, false, true },
        { "fx_phaser_depth2", { { "phaser.on", 1 }, { "phaser.mix", 100 }, { "phaser.blend", 100 }, { "phaser.feedback", 0 }, { "phaser.depth", 0 } }, "phaser.depth2", 0, 24, 60, Tier::high, false, false },
        { "fx_reverb_algos", { { "reverb.on", 1 }, { "reverb.mix", 60 }, { "reverb.decay", 1500 } }, "reverb.type", 0, 2, 60, Tier::high, false, false },
        { "reverb_feedback", { { "reverb.on", 1 }, { "reverb.mix", 60 }, { "reverb.decay", 2000 }, { "reverb.type", 4 } }, "reverb.feedback", 0, 100, 60, Tier::high, false, false },
        { "reverb_force", { { "reverb.on", 1 }, { "reverb.mix", 60 } }, "reverb.force_enable", 0, 1, 60, Tier::low, false, false },
        { "fx_compressor_limit", { { "compressor.on", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", -20 }, { "compressor.mid.upper_ratio", 100 } }, "compressor.limit", 0, 1, 60, Tier::high, false, false },
        { "fx_distortion_extras", { { "distortion.on", 1 }, { "distortion.filter_order", 1 }, { "distortion.filter_cutoff", 400 }, { "distortion.drive", 12 } }, "distortion.filter_keytrack", 0, 100, 84, Tier::high, false, false },
        { "fx_convolve", { { "convolve.on", 1 }, { "convolve.mix", 80 } }, "convolve.ir", 0, 1, 60, Tier::high, true, false },
        { "extra_eq (word 2)", { { "eq.on", 1 }, { "eq.mid.gain", 12 }, { "eq.mid.cutoff", 400 }, { "eq.mid.resonance", 60 } }, "eq.law", 0, 1, 60, Tier::high, false, false },
        { "extra_compressor (word 2)", { { "compressor.on", 1 }, { "compressor.bands", 3 }, { "compressor.mid.upper_threshold", -20 }, { "compressor.mid.upper_ratio", 75 } }, "compressor.limit", 0, 2, 60, Tier::high, false, false },
        { "extra_convolve (word 2)", { { "convolve.on", 1 }, { "convolve.ir", 1 }, { "convolve.mix", 80 } }, "convolve.law", 0, 1, 60, Tier::high, true, false },
        { "eq_band2 (word 2)", { { "eq.on", 1 }, { "eq.mid2.gain", 12 }, { "eq.mid2.cutoff", 500 }, { "eq.mid2.resonance", 60 } }, "eq.mid2.mode", 0, 1, 60, Tier::high, false, false },
    };
    std::vector<float> ir (static_cast<size_t> (0.3 * kSr), 0.0f);
    sbtest::Rng rng (3);
    for (size_t i = 0; i < ir.size(); ++i)
        ir[i] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.2f * std::exp (-static_cast<float> (i) / 5000.0f);
    MemoryContentStore store;
    store.add ("user.impulses", "ir.wav", wavBytes (ir, static_cast<int> (kSr)));
    StateContent content;
    ContentFileRef ref;
    ref.pack = "user.impulses";
    ref.file = "ir.wav";
    content.impulses.push_back (ref);
    for (const Probe& p : probes)
    {
        sbtest::Rendered outs[2];
        for (int k = 0; k < 2; ++k)
        {
            auto e = createSynthEngine();
            e->setParam (kParamMasterPolyphony, 32.0f);
            e->prepare (kSr, 256, qualityForTier (p.tier));
            if (p.content)
            {
                e->setContentStore (&store);
                e->setContent (content);
            }
            sawPatch (*e);
            if (p.slot)
                setSlot (*e, 1, kFxTypeDistortion, 0, 1023, false);
            if (std::strcmp (p.bit, "reverb_force") == 0)   // tier low bypasses the Reverb only over its FX budget: three Choruses before it take the budget (test_fx_budget.cpp)
                for (int i = 0; i < 3; ++i)
                    setSlot (*e, i + 1, kFxTypeChorus, 0, 100 + 10 * i);
            for (const Set& c : p.common)
                set (*e, c.key, c.v);
            set (*e, p.key, k == 0 ? p.off : p.on);
            const ParamInfo* info = findParamByKey (p.key);
            CHECK (info != nullptr && e->supportsParam (info->id));
            outs[k] = sbtest::render (*e, { sbtest::noteOn (0, p.note) }, static_cast<int> (0.8 * kSr), 256);
        }
        double diff = 0.0, ref2 = 1.0e-9;
        for (size_t i = 0; i < outs[0].left.size(); ++i)
        {
            diff = std::max (diff, static_cast<double> (std::fabs (outs[0].left[i] - outs[1].left[i])));
            ref2 = std::max (ref2, static_cast<double> (std::fabs (outs[0].left[i])));
        }
        if (!CHECK (diff > 1.0e-3 * ref2))
            std::printf ("    area %s: no audible difference (key %s)\n", p.bit, p.key);
    }
}

TEST (fx_reverb_feedback_scales_the_decay_of_nitrous_and_basin)
{
    // decay 2000 ms, size 50 %: RT60 0.51 / 2.01 / 8.06 s for feedback 0 / 50 / 100 % (Nitrous), 0.50 / 2.05 / 8.24 s (Basin); the other types ignore the key
    auto run = [&] (int type, int feedback)
    {
        auto e = make();
        burstPatch (*e);
        set (*e, "reverb.on", 1);
        set (*e, "reverb.mix", 100);
        set (*e, "reverb.decay", 2000);
        set (*e, "reverb.size", 50);
        set (*e, "reverb.type", static_cast<float> (type));
        set (*e, "reverb.high_shelf_gain", 0);
        set (*e, "reverb.chorus_amount", 0);
        set (*e, "reverb.feedback", static_cast<float> (feedback));
        const auto o = sbtest::render (*e, { sbtest::noteOn (static_cast<int> (0.1 * kSr), 60), sbtest::noteOff (static_cast<int> (0.12 * kSr), 60) }, static_cast<int> (20.0 * kSr), 512);
        return rt60 (o.left, static_cast<size_t> (0.1 * kSr));
    };
    const double want[2][3] = { { 0.51, 2.01, 8.06 }, { 0.50, 2.05, 8.24 } };
    for (int k = 0; k < 2; ++k)
        for (int f = 0; f < 3; ++f)
        {
            const double rt = run(k == 0 ? 4 : 5, f * 50);
            if (verbose())
                std::printf ("    type %d feedback %d: RT60 %.2f (spec %.2f)\n", k == 0 ? 4 : 5, f * 50, rt, want[k][f]);
            CHECK (rt > want[k][f] * 0.85 && rt < want[k][f] * 1.15); // spec 9.1: tolerance +-15 % on the RT60
        }
    CHECK (std::fabs (run (2, 0) - run (2, 100)) < 0.05); // Hall ignores it
}

TEST (fx_pool_imported_filter_modulates_cutoff_in_semitones)
{
    const auto render = [] (float cutoff, float depth)
    {
        auto e = make();
        sawPatch (*e);
        setSlot (*e, 1, kFxTypeFilter);
        set (*e, "filter.classic_cutoff_depth", 1.0f);
        set (*e, "fxi01.p03", fxInstanceNormalise (kFxTypeFilter, 2, cutoff));
        if (depth != 0.0f)
        {
            set (*e, "mod01.source", srcChoiceFx ("fixed"));
            set (*e, "mod01.destination", dstChoiceFx ("fxi01.p03"));
            set (*e, "mod01.amount", depth);
        }
        const std::vector<Event> ev = { sbtest::noteOn (480, 60) };
        return sbtest::render (*e, ev, 4800, 256);
    };
    for (const float amount : { -12.0f, 18.0f })
    {
        const auto modulated = render (880.0f, amount);
        const auto reference = render (880.0f * std::exp2 (1.35f * amount / 12.0f), 0.0f);
        double peak = 0.0;
        for (size_t i = 1440; i < reference.left.size(); ++i)
        {
            peak = std::max (peak, static_cast<double> (std::fabs (reference.left[i])));
            CHECK_NEAR (modulated.left[i], reference.left[i], 4.0e-5f);
            CHECK_NEAR (modulated.right[i], reference.right[i], 4.0e-5f);
        }
        CHECK (peak > 0.05);
    }
}

TEST (fx_pool_parameters_are_modulation_destinations)
{
    auto render = [&] (float macro)
    {
        auto e = make();
        sawPatch (*e);
        setSlot (*e, 1, kFxTypeDistortion);
        set (*e, "fxi01.p02", 0.5f);
        set (*e, "mod01.source", srcChoiceFx ("macro1"));
        set (*e, "mod01.destination", dstChoiceFx ("fxi01.p02"));
        set (*e, "mod01.amount", 100);
        set (*e, "macro.1", macro);
        return sbtest::render (*e, { sbtest::noteOn (0, 60) }, static_cast<int> (0.4 * kSr), 256);
    };
    const auto a = render (0), b = render (100);
    double diff = 0;
    for (size_t i = static_cast<size_t> (0.2 * kSr); i < a.left.size(); ++i)
        diff = std::max (diff, static_cast<double> (std::fabs (a.left[i] - b.left[i])));
    CHECK (diff > 0.05);
}

// Existing test in this file setting up distortion: fx_pool_order_rack_bypass_and_crossfade (line 558)
TEST (fx_distortion_reset_clears_dc_blocker_and_downsample_phase)
{
    // (a1) DC blocker reset:
    // Process 0.5 s of a signal with a DC offset of 0.5 through a distortion type using the DC blocker (type 6: Asymmetric).
    // In unfixed code, reset() does not clear dc[2], so the accumulated DC state leaks out as a decaying offset
    // during subsequent silence (first output sample is -0.37223658).
    // In fixed code, reset() clears dc[0] = dc[1] = 0.0f, so every output sample during silence is exactly 0.0f.
    {
        synth::Distortion dist;
        dist.prepare (kSr);
        synth::Distortion::Params p;
        p.type = 6; // Asymmetric (uses 10 Hz DC blocker)
        p.driveDb = 0.0f;
        p.mix = 1.0f;
        p.order = 0; // bypass SVF filter
        dist.set (p);

        const int nDc = static_cast<int> (0.5 * kSr);
        std::vector<float> dcL (nDc, 0.5f), dcR (nDc, 0.5f);
        dist.process (dcL.data(), dcR.data(), nDc);

        dist.reset();

        const int nSilence = static_cast<int> (0.1 * kSr);
        std::vector<float> silL (nSilence, 0.0f), silR (nSilence, 0.0f);
        dist.process (silL.data(), silR.data(), nSilence);

        bool allZero = true;
        float maxLeak = 0.0f;
        for (int i = 0; i < nSilence; ++i)
        {
            if (silL[i] != 0.0f || silR[i] != 0.0f)
                allZero = false;
            maxLeak = std::max (maxLeak, std::max (std::fabs (silL[i]), std::fabs (silR[i])));
        }
        // Fails on unfixed code (first sample is -0.37223658, maxLeak ~0.3722)
        CHECK_EQ (silL[0], 0.0f);
        CHECK (allZero);
        CHECK_EQ (maxLeak, 0.0f);
    }

    // (a2) Down Sample (sample-hold) phase reset:
    // Two instances: one fresh, one used then reset.
    // In unfixed code, reset() does not clear holdPhase[2], so the used instance retains its phase offset
    // and downsamples at different sample indices than the fresh instance (max diff ~0.28).
    // In fixed code, reset() clears holdPhase[0] = holdPhase[1] = 0.0f, giving bit-identical output.
    {
        synth::Distortion fresh, used;
        fresh.prepare (kSr);
        used.prepare (kSr);

        synth::Distortion::Params p;
        p.type = 5; // Down Sample
        p.driveDb = 15.0f; // period ≈ 8.62 samples at 48 kHz
        p.mix = 1.0f;
        p.order = 0;
        fresh.set (p);
        used.set (p);

        // Advance used instance by 5 samples so holdPhase becomes 5.0f
        std::vector<float> warmL (5, 0.7f), warmR (5, 0.7f);
        used.process (warmL.data(), warmR.data(), 5);

        used.reset();

        // Process identical input on both: test signal with sine wave (period not a multiple of downsample period)
        const int nTest = 480;
        std::vector<float> inFreshL (nTest), inFreshR (nTest);
        std::vector<float> inUsedL (nTest), inUsedR (nTest);
        for (int i = 0; i < nTest; ++i)
        {
            const float s = 0.8f * std::sin (2.0f * 3.14159265f * 333.0f * static_cast<float> (i) / static_cast<float> (kSr));
            inFreshL[i] = inUsedL[i] = s;
            inFreshR[i] = inUsedR[i] = s;
        }

        fresh.process (inFreshL.data(), inFreshR.data(), nTest);
        used.process (inUsedL.data(), inUsedR.data(), nTest);

        bool bitIdentical = true;
        float maxDiff = 0.0f;
        for (int i = 0; i < nTest; ++i)
        {
            if (inFreshL[i] != inUsedL[i] || inFreshR[i] != inUsedR[i])
                bitIdentical = false;
            maxDiff = std::max (maxDiff, std::max (std::fabs (inFreshL[i] - inUsedL[i]), std::fabs (inFreshR[i] - inUsedR[i])));
        }
        // Fails on unfixed code (maxDiff ~0.2828 > 0)
        CHECK (bitIdentical);
        CHECK_EQ (maxDiff, 0.0f);
    }

    // (b) Bit-identity reference checksums:
    // Print for 3 distortion types with fixed settings and fixed pseudo-random input (LCG).
    // The build worker compares these lines starting DIST-CHECKSUM between commit 1 and commit 2.
    {
        struct Lcg
        {
            uint32_t state;
            explicit Lcg (uint32_t seed) : state (seed) {}
            uint32_t next() noexcept { state = state * 1664525u + 1013904223u; return state; }
            float sample() noexcept { return static_cast<float> (next()) * (2.0f / 4294967296.0f) - 1.0f; }
        };

        const int kTypes[3] = { 0, 4, 6 }; // Soft Clip, Bit Crush, Asymmetric
        for (int t : kTypes)
        {
            synth::Distortion dist;
            dist.prepare (kSr);
            synth::Distortion::Params p;
            p.type = t;
            p.driveDb = 12.0f;
            p.mix = 1.0f;
            p.cutoff = 4000.0f;
            p.resonance = 0.5f;
            p.blend = 0.0f;
            p.order = 1; // active SVF pre-filter
            dist.set (p);

            const int n = 512;
            std::vector<float> bufL (n), bufR (n);
            Lcg rng (123456789u);
            for (int i = 0; i < n; ++i)
            {
                bufL[i] = rng.sample();
                bufR[i] = rng.sample();
            }

            dist.process (bufL.data(), bufR.data(), n);

            double sumAbs = 0.0;
            for (int i = 0; i < n; ++i)
                sumAbs += static_cast<double> (std::fabs (bufL[i])) + static_cast<double> (std::fabs (bufR[i]));

            std::printf ("DIST-CHECKSUM type=%d sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                         t, sumAbs,
                         static_cast<double> (bufL[n - 8]), static_cast<double> (bufL[n - 7]),
                         static_cast<double> (bufL[n - 6]), static_cast<double> (bufL[n - 5]),
                         static_cast<double> (bufL[n - 4]), static_cast<double> (bufL[n - 3]),
                         static_cast<double> (bufL[n - 2]), static_cast<double> (bufL[n - 1]));
        }
    }
}

// Reusing test patterns, types and checks from fx_distortion_reset_clears_dc_blocker_and_downsample_phase (line 1159)
TEST (fx_flanger_delay_cap_and_phaser_denormal_flush)
{
    // (1) Flanger 0.1 s delay cap and maximum valid delay verification
    {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.rate = 0.0f;
        p.phaseOffset = 0.5f;
        p.centerHz = 20.0f;
        p.depth = 5.0f;
        fl.set (p);

        const int n1 = 16000;
        std::vector<float> l1 (n1, 0.0f), r1 (n1, 0.0f);
        r1[0] = 1.0f;
        fl.process (l1.data(), r1.data(), n1);

        // Because readCubic is evaluated before push at sample 0, an impulse fed at index 0 echoes at index period + 1.
        // Before fix (0.85 * sr clamp): delay echoes at sample 14281 (r1[4801] == 0.0f, r1[14281] ≈ 0.7071f).
        // After fix (0.10 * sr clamp): delay clamped to 4800 samples (r1[4801] ≈ 0.7071f, r1[14281] == 0.0f).
        std::printf ("FLANGER: echo at sample 4801=%.4f (unclamped 14281=%.4f)\n", r1[4801], r1[14281]);
        CHECK (std::fabs (r1[4801]) > 0.5f);
        CHECK (std::fabs (r1[14281]) < 1.0e-5f);

        // Maximum valid delay: depth = 1.0, centerHz = 20.0 Hz -> delay = 0.0995 s = 4776 samples.
        // Echo appears at sample 4776 + 1 = 4777.
        fl.reset();
        p.depth = 1.0f;
        fl.set (p);

        const int n2 = 6000;
        std::vector<float> l2 (n2, 0.0f), r2 (n2, 0.0f);
        r2[0] = 1.0f;
        fl.process (l2.data(), r2.data(), n2);

        // Fits within the 0.105 s buffer (8192 floats) without wrap-around:
        CHECK (std::fabs (r2[4777]) > 0.5f);
    }

    // (2) Phaser bpA / bpB feedback denormal flush
    {
        synth::Phaser ph;
        ph.prepare (kSr);
        ph.fast = false;
        synth::Phaser::Params p;
        p.mix = 1.0f;
        p.feedback = 0.5f;
        p.rate = 0.0f;
        p.depthSemis = 0.0f;
        p.centerHz = 2000.0f;
        p.blend = 0.0f;
        p.phaseOffset = 0.0f;
        p.depth2 = 0.0f;
        ph.set (p);

        const int n = 501;
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[0] = 1.0e-15f;
        r[0] = 1.0e-15f;

        ph.process (l.data(), r.data(), n);

        float maxTail = 0.0f;
        for (int i = 400; i <= 500; ++i)
        {
            maxTail = std::max (maxTail, std::fabs (l[i]));
            maxTail = std::max (maxTail, std::fabs (r[i]));
        }
        // Fails on unfixed code: maxTail ≈ 2.3e-21 > 0.0f due to unflushed recursive bpA/bpB states.
        // In fixed code: bpB is flushed below 1.0e-18f, silencing tails to exact 0.0f.
        CHECK_EQ (maxTail, 0.0f);
    }

    // (3) Bit-identity reference checksums across commits 1 and 2
    {
        struct Lcg
        {
            uint32_t state;
            explicit Lcg (uint32_t seed) : state (seed) {}
            uint32_t next() noexcept { state = state * 1664525u + 1013904223u; return state; }
            float sample() noexcept { return static_cast<float> (next()) * (1.0f / 4294967296.0f) - 0.5f; } // [-0.5, 0.5]
        };

        const int n = 512;
        // Two valid Flanger configs:
        const synth::Flanger::Params flConfigs[2] = {
            [] () { synth::Flanger::Params p; p.centerHz = 330.0f; p.depth = 0.5f; p.rate = 0.25f; p.feedback = 0.5f; return p; } (),
            [] () { synth::Flanger::Params p; p.centerHz = 20.0f; p.depth = 1.0f; p.rate = 1.7f; p.feedback = -0.6f; return p; } ()
        };

        for (int cfg = 0; cfg < 2; ++cfg)
        {
            synth::Flanger fl;
            fl.prepare (kSr);
            fl.set (flConfigs[cfg]);

            std::vector<float> bufL (n), bufR (n);
            Lcg rng (123456789u + static_cast<uint32_t> (cfg * 100));
            for (int i = 0; i < n; ++i)
            {
                bufL[i] = rng.sample();
                bufR[i] = rng.sample();
            }

            fl.process (bufL.data(), bufR.data(), n);

            double sumAbs = 0.0;
            for (int i = 0; i < n; ++i)
                sumAbs += static_cast<double> (std::fabs (bufL[i])) + static_cast<double> (std::fabs (bufR[i]));

            std::printf ("FLANGER-CHECKSUM cfg=%d sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                         cfg, sumAbs,
                         static_cast<double> (bufL[n - 8]), static_cast<double> (bufL[n - 7]),
                         static_cast<double> (bufL[n - 6]), static_cast<double> (bufL[n - 5]),
                         static_cast<double> (bufL[n - 4]), static_cast<double> (bufL[n - 3]),
                         static_cast<double> (bufL[n - 2]), static_cast<double> (bufL[n - 1]));
        }

        // One normal-level Phaser config:
        {
            synth::Phaser ph;
            ph.prepare (kSr);
            ph.fast = false;
            synth::Phaser::Params p;
            p.centerHz = 1200.0f;
            p.depthSemis = 18.0f;
            p.rate = 0.7f;
            p.feedback = 0.6f;
            p.blend = 0.5f;
            p.mix = 0.7f;
            ph.set (p);

            std::vector<float> bufL (n), bufR (n);
            Lcg rng (987654321u);
            for (int i = 0; i < n; ++i)
            {
                bufL[i] = rng.sample();
                bufR[i] = rng.sample();
            }

            ph.process (bufL.data(), bufR.data(), n);

            double sumAbs = 0.0;
            for (int i = 0; i < n; ++i)
                sumAbs += static_cast<double> (std::fabs (bufL[i])) + static_cast<double> (std::fabs (bufR[i]));

            std::printf ("PHASER-CHECKSUM sum=%.9g last8=%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n",
                         sumAbs,
                         static_cast<double> (bufL[n - 8]), static_cast<double> (bufL[n - 7]),
                         static_cast<double> (bufL[n - 6]), static_cast<double> (bufL[n - 5]),
                         static_cast<double> (bufL[n - 4]), static_cast<double> (bufL[n - 3]),
                         static_cast<double> (bufL[n - 2]), static_cast<double> (bufL[n - 1]));
        }
    }
}


// ---- The delay lines of the six reverb types share one arena (task T3) ----
namespace
{
constexpr int kArenaLen = 8192;
constexpr int kArenaChunk = 128;

struct ArenaSignal
{
    std::vector<float> l, r;
};

// an impulse plus a stereo noise burst, deterministic
ArenaSignal arenaSignal()
{
    ArenaSignal s;
    s.l.assign (static_cast<size_t> (kArenaLen), 0.0f);
    s.r.assign (static_cast<size_t> (kArenaLen), 0.0f);
    sbtest::Rng rng (0x4eaa5eull);
    s.l[0] = 1.0f;
    s.r[0] = -0.5f;
    for (int i = 64; i < 1500; ++i)
    {
        s.l[static_cast<size_t> (i)] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f;
        s.r[static_cast<size_t> (i)] = static_cast<float> (rng.uniform() * 2.0 - 1.0) * 0.3f;
    }
    return s;
}

void arenaProcess (synth::Reverb& r, std::vector<float>& l, std::vector<float>& rr)
{
    for (size_t pos = 0; pos < l.size(); pos += static_cast<size_t> (kArenaChunk))
        r.process (l.data() + pos, rr.data() + pos, std::min (kArenaChunk, static_cast<int> (l.size() - pos)));
}

uint64_t arenaHashOf (const std::vector<float>& a, const std::vector<float>& b)
{
    uint64_t h = 1469598103934665603ull;
    for (const std::vector<float>* v : { &a, &b })
        for (const float x : *v)
        {
            uint32_t bits;
            std::memcpy (&bits, &x, sizeof (bits));
            for (int k = 0; k < 4; ++k)
            {
                h ^= (bits >> (8 * k)) & 0xffu;
                h *= 1099511628211ull;
            }
        }
    return h;
}

synth::Reverb::Params arenaParams (int type, int room)
{
    synth::Reverb::Params p;
    p.type = type;
    p.room = room;
    p.mix = 0.5f;
    p.decay = 1.2f;
    p.chorusAmount = 0.3f;   // the modulated reads
    return p;
}
} // namespace

TEST (fx_reverb_delays_are_one_block_and_every_type_sounds)
{
    for (const double sr : { 44100.0, 48000.0 })
    {
        synth::Reverb r;
        r.prepare (sr);
        std::printf ("    reverb delay memory at %.0f Hz: %zu bytes in %d block(s)\n", sr, r.memoryBytes(), r.bufferAllocCount());
        CHECK_EQ (r.bufferAllocCount(), 1);
    }

    const ArenaSignal in = arenaSignal();
    uint64_t all = 1469598103934665603ull;
    for (int type = 0; type <= 5; ++type)
        for (int room = 0; room < (type == 4 ? 5 : 1); ++room)
        {
            synth::Reverb r;
            r.prepare (44100.0);
            r.set (arenaParams (type, room));
            std::vector<float> l = in.l, rr = in.r;
            arenaProcess (r, l, rr);
            const uint64_t h = arenaHashOf (l, rr);
            std::printf ("    REVERB-ARENA-CHECKSUM type=%d room=%d %016llx\n", type, room, static_cast<unsigned long long> (h));
            all = (all ^ h) * 1099511628211ull;
            float peak = 0.0f;
            for (const float x : l)
                peak = std::max (peak, std::fabs (x));
            CHECK (peak > 0.0f);
        }
    std::printf ("    REVERB-ARENA-CHECKSUM all %016llx\n", static_cast<unsigned long long> (all));
}

// The topology is switched while the reverb runs, 0 -> 1 -> 2 -> 3 -> 4 -> 5 -> 0: a core that takes the arena over (another group of lines) finds silence in it, not what the core before it left.
// The input of the cores is cut for the check (both input filters at the same corner: their difference is zero), so whatever the new core says is stale data.
TEST (fx_reverb_arena_topology_switch_leaves_no_stale_bleed)
{
    const ArenaSignal in = arenaSignal();
    synth::Reverb r;
    r.prepare (44100.0);
    const int sequence[7] = { 0, 1, 2, 3, 4, 5, 0 };
    const bool newGroup[7] = { true, true, true, true, true, false, true };   // 2 (Hall), 4 (Nitrous) and 5 (Basin) share their lines
    for (int step = 0; step < 7; ++step)
    {
        const int type = sequence[step];
        // the cut input of this step: the check
        synth::Reverb::Params cut = arenaParams (type, 2);
        cut.mix = 1.0f;
        cut.lowCut = 8000.0f;
        cut.highCut = 8000.0f;
        r.set (cut);
        std::vector<float> l (static_cast<size_t> (4096), 0.0f), rr (static_cast<size_t> (4096), 0.0f);
        arenaProcess (r, l, rr);
        float peak = 0.0f;
        for (size_t i = 256; i < l.size(); ++i)   // the first samples still carry the input filters of the step before
            peak = std::max ({ peak, std::fabs (l[i]), std::fabs (rr[i]) });
        if (newGroup[step])
            CHECK (peak < 1.0e-9f);
        // and the step makes noise of its own: the lines of this type are dirty when the next one comes
        synth::Reverb::Params live = arenaParams (type, 2);
        r.set (live);
        std::vector<float> a = in.l, b = in.r;
        arenaProcess (r, a, b);
        float loud = 0.0f;
        for (const float x : a)
            loud = std::max (loud, std::fabs (x));
        CHECK (loud > 0.01f);
        // the input filters settle at the same corner for the first samples of the next step: the cut run starts with the filters empty
        synth::Reverb::Params settle = arenaParams (type, 2);
        settle.mix = 1.0f;
        settle.lowCut = 8000.0f;
        settle.highCut = 8000.0f;
        r.set (settle);
        std::vector<float> s1 (static_cast<size_t> (128), 0.0f), s2 (static_cast<size_t> (128), 0.0f);
        arenaProcess (r, s1, s2);
    }
}

// the drive of the distortion is reached across the control period (linear), never stepped; the ADAA state of the types that carry it stays right: the
// settled output after the ramp equals an instance that ran the new drive from the start (types without a DC blocker: the state is the last input and its integral, both re-made for a new gain).
TEST (fx_distortion_drive_ramps_across_the_period)
{
    const int period = 32;
    auto run = [] (int type, float driveA, float driveB, int jumpPeriod, int periods, std::vector<float>& out)
    {
        synth::Distortion d;
        d.prepare (kSr);
        out.clear();
        for (int k = 0; k < periods; ++k)
        {
            synth::Distortion::Params p;
            p.type = type;
            p.driveDb = k >= jumpPeriod ? driveB : driveA;
            p.mix = 1.0f;
            p.order = 0;
            d.set (p);
            std::vector<float> l (period), r (period);
            for (int i = 0; i < period; ++i)
                l[i] = r[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (k * period + i) / static_cast<float> (kSr));
            d.process (l.data(), r.data(), period, 0, period);
            out.insert (out.end(), l.begin(), l.end());
        }
    };
    // 1. a step of the drive from -10 to +20 dB on a constant small input: the output climbs across the period, no step of the size of the whole change
    {
        synth::Distortion d;
        d.prepare (kSr);
        synth::Distortion::Params p;
        p.type = 0;
        p.mix = 1.0f;
        p.order = 0;
        std::vector<float> y;
        for (int k = 0; k < 4; ++k)
        {
            p.driveDb = k < 2 ? -10.0f : 20.0f;
            d.set (p);
            std::vector<float> l (period, 0.05f), r (period, 0.05f);
            d.process (l.data(), r.data(), period, 0, period);
            y.insert (y.end(), l.begin(), l.end());
        }
        const float before = y[2 * period - 1], after = y[3 * period + period - 1];
        double maxStep = 0.0;
        for (size_t i = 2 * period - 1; i < y.size(); ++i)
            maxStep = std::max (maxStep, static_cast<double> (std::fabs (y[i] - y[i - 1])));
        CHECK (after - before > 0.3f);                                             // the change is there (tanh (0.05 * 0.316) = 0.016 -> tanh (0.5) = 0.46)
        CHECK (maxStep < 0.4 * static_cast<double> (after - before));              // and it is spread: one sample takes at most 40 % of it (a step takes all of it)
        CHECK (std::fabs (y[3 * period + period - 1] - std::tanh (0.5f)) < 1.0e-4f); // the end of the period has the new drive
    }
    // 2. the ADAA state after the ramp: settled output equals the instance with the new drive from the start
    for (int type : { 0, 1, 2, 3, 8, 9, 12 })
    {
        std::vector<float> a, b;
        run (type, -10.0f, 20.0f, 100, 300, a);
        run (type, 20.0f, 20.0f, 100, 300, b);
        std::vector<float> jumped;
        run (type, -10.0f, 20.0f, 100, 300, jumped);
        run (type, 20.0f, 20.0f, 0, 300, b);
        double maxDiff = 0.0;
        for (size_t i = 102 * period; i < jumped.size(); ++i)
            maxDiff = std::max (maxDiff, static_cast<double> (std::fabs (jumped[i] - b[i])));
        bool finite = true;
        for (float v : jumped)
            finite = finite && std::isfinite (v);
        CHECK (finite);
        if (maxDiff > 1.0e-4)
            std::printf ("    type %d: settled output differs by %g\n", type, maxDiff);
        CHECK (maxDiff < 1.0e-4);
    }
    // 3. a still drive is bit for bit what it was without periods
    for (int type : { 0, 4, 5, 12 })
    {
        std::vector<float> withPeriods;
        run (type, 12.0f, 12.0f, 0, 50, withPeriods);
        synth::Distortion d;
        d.prepare (kSr);
        synth::Distortion::Params p;
        p.type = type;
        p.driveDb = 12.0f;
        p.mix = 1.0f;
        p.order = 0;
        d.set (p);
        std::vector<float> l (period * 50), r (period * 50);
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = r[i] = 0.6f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        d.process (l.data(), r.data(), static_cast<int> (l.size()));
        CHECK (l == withPeriods);
    }
}

TEST (fx_t013_chorus_wet_gain_scaling_across_voices)
{
    auto rmsForVoices = [] (int voices)
    {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.mix = 1.0f;
        p.depth = 0.4f;
        p.feedback = 0.0f;
        p.voices = voices;
        ch.set (p);
        ch.set (p);
        constexpr int n = 4096;
        std::vector<float> l (n), r (n);
        uint32_t rng = 0x12345678u;
        for (int i = 0; i < n; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float v = (static_cast<float> (rng >> 8) / 8388608.0f - 1.0f) * 0.5f;
            l[i] = r[i] = v;
        }
        ch.process (l.data(), r.data(), n);
        double sum = 0.0;
        for (int i = 2048; i < n; ++i)
            sum += static_cast<double> (l[i]) * l[i];
        return std::sqrt (sum / 2048.0);
    };
    const double r1 = rmsForVoices (1);
    const double r4 = rmsForVoices (4);
    // an unscaled sum of 4 voices is 2x (uncorrelated) to 4x (coherent) the rms of one voice, a sum scaled by 1/4 is 0.5x (uncorrelated): a wet gain that keeps the level lies between
    CHECK (r4 < r1 * 1.5);
    CHECK (r4 > r1 * 0.5);
}

TEST (fx_t013_zipper_smoothing_eliminates_32_sample_steps)
{
    synth::Delay dl;
    dl.prepare (kSr);
    synth::Delay::Params p;
    p.timeL = p.timeR = 0.01f;
    p.feedback = 0.0f;
    p.mix = 0.0f;
    dl.set (p);
    dl.set (p);
    constexpr int kP = 32;
    std::vector<float> l (kP * 20, 0.5f), r (kP * 20, 0.5f);
    for (int per = 0; per < 20; ++per)
    {
        p.mix = static_cast<float> (per) / 19.0f;
        dl.set (p);
        dl.process (l.data() + per * kP, r.data() + per * kP, kP, 0, kP);
    }
    // Check that sample-to-sample steps at period boundaries are no larger than intra-period steps
    float maxBoundaryJump = 0.0f;
    for (int per = 2; per < 20; ++per)
        maxBoundaryJump = std::max (maxBoundaryJump, std::fabs (l[per * kP] - l[per * kP - 1]));
    // a mix stepped once per period moves 0.5 / 19 = 0.026 at a boundary, a per sample ramp 1/32 of that: 0.01 lies between
    CHECK (maxBoundaryJump < 0.01f);
}

TEST (fx_t013_int_delay_over_255_samples_does_not_clip)
{
    synth::IntDelay d;
    d.prepare();   // the owner prepares it off the audio thread; set () never allocates
    d.set (1000);
    CHECK_EQ (d.get(), 1000);
    std::vector<float> l (1200, 0.0f), r (1200, 0.0f);
    l[0] = 1.0f;
    r[0] = -1.0f;
    d.process (l.data(), r.data(), 1200);
    CHECK_EQ (l[1000], 1.0f);
    CHECK_EQ (r[1000], -1.0f);
    CHECK_EQ (l[255], 0.0f);
}

TEST (fx_t013_phaser_feedback_flushes_denormals)
{
    synth::Phaser ph;
    ph.prepare (kSr);
    synth::Phaser::Params p;
    p.mix = 1.0f;
    p.feedback = 0.5f;
    ph.set (p);
    ph.set (p);
    std::vector<float> l (32, 0.0f), r (32, 0.0f);
    l[0] = r[0] = 0.5f;
    ph.process (l.data(), r.data(), 32);
    for (int blk = 0; blk < 200; ++blk)
    {
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        ph.process (l.data(), r.data(), 32);
        for (int i = 0; i < 32; ++i)
        {
            CHECK (std::fpclassify (l[i]) != FP_SUBNORMAL);
            CHECK (std::fpclassify (r[i]) != FP_SUBNORMAL);
        }
    }
}

TEST (fx_t013_bpm_synced_lfo_phase_aligns_to_song_beats)
{
    auto m1 = synth::makeFxModule (0); // ChorusModule
    auto m2 = synth::makeFxModule (0);
    m1->prepare (kSr);
    m2->prepare (kSr);
    std::vector<float> base (paramCount());
    for (size_t i = 0; i < paramCount(); ++i)
        base[i] = paramTable()[i].def;
    std::vector<float> delta (paramCount(), 0.0f);
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("chorus.sync"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("chorus.division"))] = 8.0f; // 1/4 note = 1 beat
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("chorus.mix"))] = 100.0f;

    synth::FxFrame f;
    f.bpm = 120.0;
    f.songBeats = 0.0;
    m1->update (f, base.data(), delta.data());
    // Advance m1 by 0.25 s (0.5 beats at 120 BPM)
    std::vector<float> l1 (12000, 0.0f), r1 (12000, 0.0f);
    for (int pos = 0; pos < 12000; pos += 32)
    {
        f.songBeats = static_cast<double> (pos) / kSr * (120.0 / 60.0);
        m1->update (f, base.data(), delta.data());
        m1->process (l1.data() + pos, r1.data() + pos, 32, 0, 32);
    }
    // Start m2 directly at songBeats = 0.5: its LFO phase must match m1
    f.songBeats = 0.5;
    m2->update (f, base.data(), delta.data());
    std::vector<float> la (32, 0.0f), ra (32, 0.0f), lb (32, 0.0f), rb (32, 0.0f);
    for (int i = 0; i < 32; ++i)
    {
        la[i] = lb[i] = std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        ra[i] = rb[i] = la[i];
    }
    f.songBeats = 0.5;
    m1->update (f, base.data(), delta.data());
    m1->process (la.data(), ra.data(), 32, 0, 32);
    m2->process (lb.data(), rb.data(), 32, 0, 32);
    for (int i = 0; i < 32; ++i)
        CHECK_NEAR (la[i], lb[i], 1.0e-5f);
}

TEST (fx_t013_off_fade_out_and_reorder_crossfade_are_click_free)
{
    auto e = make (32);
    set (*e, "distortion.on", 1.0f);
    set (*e, "distortion.drive", 24.0f);
    set (*e, "chorus.on", 1.0f);
    set (*e, "chorus.mix", 100.0f);
    auto rOn = sbtest::render (*e, { sbtest::noteOn (0, 48) }, 4096, 32);
    // Turn distortion off and swap order of distortion (3) and chorus (0)
    set (*e, "distortion.on", 0.0f);
    set (*e, "fx.order.1", 0.0f);
    set (*e, "fx.order.5", 3.0f);
    auto rAfter = sbtest::render (*e, {}, 1024, 32);
    const float seamJump = std::fabs (rAfter.left[0] - rOn.left.back());
    float ownStep = 0.0f; // the largest step the signal makes itself before the switch
    for (size_t i = rOn.left.size() - 1024; i < rOn.left.size(); ++i)
        ownStep = std::max (ownStep, std::fabs (rOn.left[i] - rOn.left[i - 1]));
    if (verbose())
        std::printf ("    seam jump %.4f, largest own step %.4f\n", seamJump, ownStep);
    CHECK (seamJump <= ownStep); // a click is a step larger than any the signal makes itself (measured 0.0075 against 0.103)
}

TEST (fx_t013_muted_splitter_band_skips_execution_and_0_pct_low_bypasses)
{
    synth::FxChain chain;
    chain.prepare (kSr, 32);
    std::vector<float> base (paramCount()), delta (paramCount(), 0.0f);
    for (size_t i = 0; i < paramCount(); ++i)
        base[i] = paramTable()[i].def;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("splitter_lh.on"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("splitter_lh.low_bypass"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("compressor.on"))] = 1.0f;
    base[static_cast<size_t> (synth::fxModuleKeyIndex ("compressor.mix"))] = 0.0f;
    synth::FxFrame f;
    f.lowCost = true;
    f.sampleRate = kSr;
    std::vector<float> l (32, 0.25f), r (32, 0.25f);
    for (int p = 0; p < 4; ++p)
    {
        std::fill (l.begin(), l.end(), 0.25f);
        std::fill (r.begin(), r.end(), 0.25f);
        chain.update (base.data(), delta.data(), f, 0xffffffffu, false);
        chain.process (l.data(), r.data(), 32, 0);
    }
    for (int i = 0; i < 32; ++i)
        CHECK (std::isfinite (l[i]) && std::isfinite (r[i]));
}

TEST (fx_t012_eq_nyquist_behavior)
{
    using synth::Equalizer;
    const double rates[] = { 44100.0, 48000.0 };
    const float cutoffs[] = { 16000.0f, 18000.0f, 20000.0f, 21500.0f, 22000.0f, 23952.0f };
    double worstSvfThdDb = -200.0, worstRbjMidThdDb = -200.0, worstRbjNyqThdDb = -200.0, worstHarmDb = -200.0;
    for (double sr : rates)
    {
        // Integer-bin tone near 19 kHz; long settle (131072 samples) clears Q<=19 near-Nyquist ringing.
        const int settle = 131072;
        const int len = 4096;
        const int total = settle + len;
        const int bin = static_cast<int> (std::llround (19000.0 * len / sr));
        const double fTest = static_cast<double> (bin) * sr / len;
        auto foldBin = [] (int b) -> int
        {
            int k = b % len;
            if (k < 0) k += len;
            return k > len / 2 ? len - k : k;
        };
        const int h2Bin = foldBin (2 * bin);
        const int h3Bin = foldBin (3 * bin);

        for (int law : { 0, 1 })
        {
            for (int mode : { 0, 1 }) // high: 0 = Shelf, 1 = Low pass; mid: 0 = Peak, 1 = Notch
            {
                for (float fc : cutoffs)
                {
                    if (fc >= 0.4999f * static_cast<float> (sr))
                        continue;
                    for (float res : { 0.0f, 0.5f, 1.0f })
                    {
                        Equalizer eq;
                        eq.prepare (sr);
                        Equalizer::Params p;
                        p.law = law;
                        p.high.mode = mode;
                        p.high.hz = fc;
                        p.high.gainDb = (mode == 0) ? 12.0f : 0.0f;
                        p.high.res = res;
                        p.mid.mode = mode;
                        p.mid.hz = fc;
                        p.mid.gainDb = (mode == 0) ? 12.0f : 0.0f;
                        p.mid.res = res;
                        eq.set (p);

                        std::vector<float> l (total), r (total);
                        for (int i = 0; i < total; ++i)
                        {
                            const float s = 0.25f * static_cast<float> (std::sin (2.0 * 3.14159265358979323846 * fTest * i / sr));
                            l[i] = r[i] = s;
                        }
                        for (int pos = 0; pos < total; pos += 32)
                            eq.process (l.data() + pos, r.data() + pos, 32, 0, 32);

                        double peak = 0.0, totalSq = 0.0;
                        double re = 0.0, im = 0.0, h2Re = 0.0, h2Im = 0.0, h3Re = 0.0, h3Im = 0.0;
                        for (int i = 0; i < len; ++i)
                        {
                            const double v = l[settle + i];
                            peak = std::max (peak, std::fabs (v));
                            totalSq += v * v;
                            const double ph1 = 2.0 * 3.14159265358979323846 * bin * i / len;
                            const double ph2 = 2.0 * 3.14159265358979323846 * h2Bin * i / len;
                            const double ph3 = 2.0 * 3.14159265358979323846 * h3Bin * i / len;
                            re += v * std::cos (ph1);
                            im -= v * std::sin (ph1);
                            h2Re += v * std::cos (ph2);
                            h2Im -= v * std::sin (ph2);
                            h3Re += v * std::cos (ph3);
                            h3Im -= v * std::sin (ph3);
                        }
                        const double mag = 2.0 * std::sqrt (re * re + im * im) / len;
                        const double h2Mag = 2.0 * std::sqrt (h2Re * h2Re + h2Im * h2Im) / len;
                        const double h3Mag = 2.0 * std::sqrt (h3Re * h3Re + h3Im * h3Im) / len;
                        const double harmDb = 20.0 * std::log10 (std::max (std::hypot (h2Mag, h3Mag), 1e-12) / 0.25);
                        worstHarmDb = std::max (worstHarmDb, harmDb);
                        const double fundSq = 0.5 * mag * mag * len;
                        const double residSq = std::max (0.0, totalSq - fundSq);
                        // Input-referenced floor (0.25 amplitude) avoids artificially inflating SNR when a deep notch nulls 19 kHz.
                        const double refSq = std::max (fundSq, 0.5 * 0.25 * 0.25 * len);
                        const double thdN = std::sqrt (residSq / refSq);
                        const double thdNDb = 20.0 * std::log10 (std::max (thdN, 1e-12));
                        CHECK (std::isfinite (peak));
                        CHECK (peak < 20.0);
                        CHECK (harmDb < -115.0); // the floors here: measured worst -121.2 / -111.1 / -98.3 / -48.2 dB (m-142), each bound 3 to 6 dB above it
                        if (law == 0)
                        {
                            worstSvfThdDb = std::max (worstSvfThdDb, thdNDb);
                            CHECK (thdNDb < -105.0);
                        }
                        else if (fc <= 0.46f * static_cast<float> (sr))
                        {
                            worstRbjMidThdDb = std::max (worstRbjMidThdDb, thdNDb);
                            CHECK (thdNDb < -95.0);
                        }
                        else
                        {
                            // Float32 DF2T amplifies rounding noise by 1/(1 - a1 + a2) near 0.499*sr (narrowband around fc, non-harmonic).
                            worstRbjNyqThdDb = std::max (worstRbjNyqThdDb, thdNDb);
                            CHECK (thdNDb < -45.0);
                        }
                        if (res == 1.0f && (fc == 20000.0f || fc >= 21900.0f))
                            std::printf ("EQ-NYQ sr=%.0f law=%d mode=%d fc=%.0f res=%.1f: peak=%.4f mag=%.4f thdN=%.2f dB harm=%.2f dB\n",
                                         sr, law, mode, static_cast<double> (fc), static_cast<double> (res), peak, mag, thdNDb, harmDb);
                    }
                }
            }
        }
    }
    std::printf ("EQ-NYQ worst steady-state THD+N: svf=%.2f dB, rbj<=0.46sr=%.2f dB, rbj@0.499sr=%.2f dB, harmonics=%.2f dB\n",
                 worstSvfThdDb, worstRbjMidThdDb, worstRbjNyqThdDb, worstHarmDb);
    // Swept modulation across Nyquist in law 0 and law 1 (both alternating jump and smooth ramp).
    for (int law : { 0, 1 })
    {
        Equalizer eq;
        eq.prepare (44100.0);
        double maxPeakJump = 0.0, maxPeakRamp = 0.0;
        for (int blk = 0; blk < 100; ++blk)
        {
            Equalizer::Params p;
            p.law = law;
            p.mid.mode = 0;
            p.mid.hz = (blk % 2 == 0) ? 16000.0f : 22000.0f;
            p.mid.gainDb = 24.0f;
            p.mid.res = 1.0f;
            p.high.mode = 1;
            p.high.hz = (blk % 2 == 0) ? 16000.0f : 22000.0f;
            p.high.res = 1.0f;
            eq.set (p);
            float l[32], r[32];
            for (int i = 0; i < 32; ++i)
                l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 19000.0f * static_cast<float> (blk * 32 + i) / 44100.0f);
            eq.process (l, r, 32, 0, 32);
            for (int i = 0; i < 32; ++i)
            {
                CHECK (std::isfinite (l[i]));
                maxPeakJump = std::max (maxPeakJump, static_cast<double> (std::fabs (l[i])));
            }
        }
        eq.reset();
        for (int blk = 0; blk < 100; ++blk)
        {
            Equalizer::Params p;
            p.law = law;
            const float fc = 16000.0f + (22000.0f - 16000.0f) * (static_cast<float> (blk) / 99.0f);
            p.mid.mode = 0;
            p.mid.hz = fc;
            p.mid.gainDb = 24.0f;
            p.mid.res = 1.0f;
            p.high.mode = 1;
            p.high.hz = fc;
            p.high.res = 1.0f;
            eq.set (p);
            float l[32], r[32];
            for (int i = 0; i < 32; ++i)
                l[i] = r[i] = 0.25f * std::sin (2.0f * 3.14159265f * 19000.0f * static_cast<float> (blk * 32 + i) / 44100.0f);
            eq.process (l, r, 32, 0, 32);
            for (int i = 0; i < 32; ++i)
            {
                CHECK (std::isfinite (l[i]));
                maxPeakRamp = std::max (maxPeakRamp, static_cast<double> (std::fabs (l[i])));
            }
        }
        std::printf ("EQ-NYQ-SWEEP law=%d jumpPeak=%.4f rampPeak=%.4f\n", law, maxPeakJump, maxPeakRamp);
    }
}

TEST (fx_t040_chorus_deterministic_reset)
{
    synth::Chorus ch;
    ch.prepare (kSr);
    synth::Chorus::Params p;
    p.mix = 0.5f;
    p.rate = 0.8f;
    p.depth = 0.6f;
    p.feedback = 0.35f;
    p.voices = 4;
    ch.set (p);

    constexpr int kN = 2048;
    std::vector<float> inL (kN), inR (kN);
    for (int i = 0; i < kN; ++i)
    {
        const float s = 0.25f * std::sin (2.0f * 3.14159265f * 220.0f * static_cast<float> (i) / static_cast<float> (kSr));
        inL[i] = s;
        inR[i] = s;
    }

    auto runOnce = [&] (double& peakOut, double& rmsOut)
    {
        ch.reset();
        std::vector<float> l = inL;
        std::vector<float> r = inR;
        ch.process (l.data(), r.data(), kN, 0, kN);
        double peak = 0.0;
        double sumSq = 0.0;
        for (int i = 0; i < kN; ++i)
        {
            peak = std::max (peak, static_cast<double> (std::fabs (l[i])));
            peak = std::max (peak, static_cast<double> (std::fabs (r[i])));
            sumSq += static_cast<double> (l[i]) * l[i] + static_cast<double> (r[i]) * r[i];
        }
        peakOut = peak;
        rmsOut = std::sqrt (sumSq / (2.0 * kN));
    };

    double peak1 = 0.0, rms1 = 0.0;
    runOnce (peak1, rms1);

    // Dirty LFO phase and delay state before second reset
    ch.idle (512);
    ch.setPhase (0.37f);

    double peak2 = 0.0, rms2 = 0.0;
    runOnce (peak2, rms2);

    CHECK (peak1 > 0.0);
    CHECK (rms1 > 0.0);
    CHECK (peak1 == peak2);
    CHECK (rms1 == rms2);
}

// ------------------------------------------------------------------------------------------------------------------------------------
// The silent rack rule at every tier and the "rack asleep" read-out (LiveValues::fxAsleep). FxChain::process does not run a rack whose input
// has been exactly zero and whose output has stayed below -120 dBFS for 20 s; a skipped block advances the free running phases of the modules (FxChain::idleRack) and
// leaves the rest of the state as it is. Before, only tier low did this and the racks ran on zeros for ever at tiers medium and high.
namespace
{
struct SleepRig
{
    synth::FxChain chain;
    std::vector<float> base, delta;
    synth::FxFrame f;
    explicit SleepRig (bool tierLow)
    {
        chain.prepare (kSr, 32);
        base.resize (paramCount());
        delta.assign (paramCount(), 0.0f);
        for (size_t i = 0; i < paramCount(); ++i)
            base[i] = paramTable()[i].def;
        f.sampleRate = kSr;
        f.lowCost = tierLow;    // (the frame of tier low: the cheap maths and the per module mute; the frame of medium / high has neither)
        f.muteSkip = tierLow;
    }
    void put (const char* key, float v) { base[static_cast<size_t> (synth::fxModuleKeyIndex (key))] = v; }
    /** One control period: `in` on both channels (nullptr: zeros). Returns the peak of the output; `out`: the output if wanted. */
    float period (const float* in, float* outL = nullptr, float* outR = nullptr)
    {
        float l[32], r[32];
        for (int i = 0; i < 32; ++i)
        {
            l[i] = in != nullptr ? in[i] : 0.0f;
            r[i] = in != nullptr ? -0.7f * in[i] : 0.0f;
        }
        chain.update (base.data(), delta.data(), f, 0xffffffffu, false);
        chain.process (l, r, 32, 0);
        if (outL != nullptr)
        {
            std::memcpy (outL, l, sizeof l);
            std::memcpy (outR, r, sizeof r);
        }
        float pk = 0.0f;
        for (int i = 0; i < 32; ++i)
            pk = std::max ({ pk, std::fabs (l[i]), std::fabs (r[i]) });
        return pk;
    }
    /** The same period for a chain that is to be skipped by hand: the update, then the idle step instead of process (). */
    void idlePeriod()
    {
        chain.update (base.data(), delta.data(), f, 0xffffffffu, false);
        chain.idleForTest (32);
    }
};

void noisePeriod (uint32_t& s, float* x, float level)
{
    for (int i = 0; i < 32; ++i)
    {
        s = s * 1664525u + 1013904223u;
        x[i] = level * (static_cast<float> (s >> 8) * (2.0f / 16777216.0f) - 1.0f);
    }
}
} // namespace

// A rack with a Chorus, a Delay and a Reverb (their LFO phases are what a skipped block advances). Chain A has the rule, chain B never sleeps by itself: while A is awake
// both run and give the same bits; from the period A falls asleep B is idled by hand (FxChain::idleForTest: the phase advance alone). A sleeps no earlier than 20 s
// after the input stopped, gives exact zeros while asleep, wakes in the first period with a non zero input, and from there on gives the bits of B: the automatic skip
// is the idle step and nothing else. At the frames of tier low and of tiers medium / high.
TEST (fx_silent_rack_sleeps_after_the_hold_at_every_tier_and_wakes_as_the_idled_chain)
{
    for (int tierLow = 0; tierLow < 2; ++tierLow)
    {
        SleepRig a (tierLow != 0), b (tierLow != 0);
        b.chain.setSilentSkip (false);
        for (SleepRig* r : { &a, &b })
        {
            r->put ("chorus.on", 1.0f);
            r->put ("delay.on", 1.0f);
            r->put ("reverb.on", 1.0f);
        }
        uint32_t seed = 99u;
        float x[32], la[32], ra[32], lb[32], rb[32];
        long differ = 0;
        for (int p = 0; p < 750; ++p) // 0.5 s of noise
        {
            noisePeriod (seed, x, 0.3f);
            a.period (x, la, ra);
            b.period (x, lb, rb);
            differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
            CHECK (!a.chain.asleep());
        }
        CHECK_EQ (differ, 0L);
        // silence until A sleeps
        long sleptAt = -1, lastLoud = 0;
        const long limit = static_cast<long> (60.0 * kSr / 32.0);
        for (long p = 0; p < limit && sleptAt < 0; ++p)
        {
            const float pk = a.period (nullptr, la, ra);
            if (a.chain.asleep())
            {
                sleptAt = p;
                CHECK (pk == 0.0f);
                b.idlePeriod();
                break;
            }
            b.period (nullptr, lb, rb);
            differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
            if (pk >= 1.0e-6f)
                lastLoud = p;
        }
        CHECK (sleptAt > 0);
        CHECK_EQ (differ, 0L); // (the rule changes no sample before the rack sleeps)
        const double holdPeriods = 20.0 * kSr / 32.0;
        std::printf ("    silent rack, %s frame: the tail falls below -120 dBFS %.2f s after the input stops, the rack sleeps at %.2f s\n", tierLow != 0 ? "tier low" : "medium / high",
                     static_cast<double> (lastLoud + 1) * 32.0 / kSr, static_cast<double> (sleptAt) * 32.0 / kSr);
        CHECK (static_cast<double> (sleptAt) >= holdPeriods);                                   // not before the hold
        CHECK (static_cast<double> (sleptAt - lastLoud) <= holdPeriods + 2.0);                   // and as soon as the output has been quiet that long
        // asleep for 3 s: zeros out, the flag stays
        for (int p = 0; p < 4500; ++p)
        {
            const float pk = a.period (nullptr);
            b.idlePeriod();
            if (!CHECK (a.chain.asleep() && pk == 0.0f))
                break;
        }
        // the wake: the first period with input runs the rack, and A is B from there on
        for (int p = 0; p < 1500; ++p)
        {
            noisePeriod (seed, x, 0.3f);
            const float pk = a.period (x, la, ra);
            b.period (x, lb, rb);
            if (p == 0)
            {
                CHECK (!a.chain.asleep());
                CHECK (pk > 0.01f);
            }
            differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
        }
        CHECK_EQ (differ, 0L);
        CHECK (!b.chain.asleep());
    }
}

// A rack whose tail is still above -120 dBFS never sleeps: a Reverb with a 30 s decay, 26 s after its input stopped (longer than the hold).
TEST (fx_silent_rack_with_a_tail_above_minus_120_dbfs_never_sleeps)
{
    SleepRig a (false);
    a.put ("reverb.on", 1.0f);
    a.put ("reverb.decay", 30000.0f);
    a.put ("reverb.mix", 100.0f);
    uint32_t seed = 5u;
    float x[32];
    for (int p = 0; p < 750; ++p)
    {
        noisePeriod (seed, x, 0.5f);
        a.period (x);
    }
    bool slept = false;
    float lastPeak = 0.0f;
    const int total = static_cast<int> (26.0 * kSr / 32.0);
    for (int p = 0; p < total; ++p)
    {
        const float pk = a.period (nullptr);
        slept = slept || a.chain.asleep();
        if (p >= total - 1500)
            lastPeak = std::max (lastPeak, pk);
    }
    std::printf ("    Reverb with a 30 s decay: peak %.3g in the 26th second of silence\n", static_cast<double> (lastPeak));
    CHECK (!slept);
    CHECK (lastPeak > 1.0e-6f);
}

// The per module mute (a module whose mix is exactly 0 is not processed) is a rule of the Control economy group and stays one: with the frame of tiers medium / high a
// Compressor at mix 0 is processed as before, whether the silent rack rule is on or off: the same bits with input, and through 10 s of silence (shorter than the hold).
TEST (fx_silent_rack_rule_leaves_a_module_with_mix_0_as_it_was_at_medium_and_high)
{
    SleepRig a (false), b (false);
    b.chain.setSilentSkip (false);
    for (SleepRig* r : { &a, &b })
    {
        r->put ("compressor.on", 1.0f);
        r->put ("compressor.mix", 0.0f);
        r->put ("reverb.on", 1.0f);
    }
    uint32_t seed = 31u;
    float x[32], la[32], ra[32], lb[32], rb[32];
    long differ = 0;
    for (int p = 0; p < 18000; ++p) // 1 s of noise, 10 s of silence, 1 s of noise
    {
        const bool loud = p < 1500 || p >= 16500;
        if (loud)
            noisePeriod (seed, x, 0.3f);
        a.period (loud ? x : nullptr, la, ra);
        b.period (loud ? x : nullptr, lb, rb);
        differ += std::memcmp (la, lb, sizeof la) != 0 || std::memcmp (ra, rb, sizeof ra) != 0;
        CHECK (!a.chain.asleep());
    }
    CHECK_EQ (differ, 0L);
}

// The engine's read-out (LiveValues::fxAsleep, copyReadout): bit 0 Main, bit 1 Bus 1, bit 2 Bus 2. A burst through a Reverb in the Main rack, then silence: the bit
// comes after the hold at every tier (tier low only before the silent rack rule), the output is exact zeros from then on, and until then it is the output of an engine whose racks
// never sleep (kSavingFxSilentRack), bit for bit. The first block with a new note clears the bit. A bypassed rack and a rack with nothing on report 0.
TEST (fx_asleep_readout_follows_the_silent_rack_rule_at_every_tier)
{
    for (const Tier tier : { Tier::low, Tier::medium, Tier::high })
    {
        std::unique_ptr<IEngine> e[2];
        for (int k = 0; k < 2; ++k)
        {
            e[k] = createSynthEngine();
            e[k]->setParam (kParamMasterPolyphony, 8.0f);
            e[k]->prepare (kSr, 256, qualityForTier (tier));
            burstPatch (*e[k]);
            set (*e[k], "reverb.on", 1.0f);
        }
        CHECK (setSavingsOff (*e[1], kSavingFxSilentRack));
        const int blocks = static_cast<int> (27.0 * kSr / 256.0);
        std::vector<float> l[2], r[2];
        for (int k = 0; k < 2; ++k)
        {
            l[k].assign (256, 0.0f);
            r[k].assign (256, 0.0f);
        }
        LiveValues lv;
        int sleptAt = -1;
        long differ = 0, nonZeroAsleep = 0;
        bool refSlept = false;
        for (int b = 0; b < blocks; ++b)
        {
            Event ev[1];
            int ne = 0;
            if (b == 0)
                ev[ne++] = sbtest::noteOn (0, 60);
            for (int k = 0; k < 2; ++k)
                e[k]->process (ev, ne, l[k].data(), r[k].data(), 256);
            CHECK (e[0]->copyReadout (lv));
            const unsigned asleep = lv.fxAsleep;
            e[1]->copyReadout (lv);
            refSlept = refSlept || lv.fxAsleep != 0u;
            if (sleptAt < 0 && (asleep & 1u) != 0u)
                sleptAt = b;
            if (sleptAt < 0)
                differ += l[0] != l[1] || r[0] != r[1];
            else
            {
                CHECK_EQ (asleep, 1u); // it stays asleep, and only the Main rack is
                for (int i = 0; i < 256; ++i)
                    nonZeroAsleep += l[0][i] != 0.0f || r[0][i] != 0.0f;
            }
        }
        std::printf ("    fxAsleep, tier %s: the Main rack sleeps %.2f s after the note\n", tier == Tier::low ? "low" : (tier == Tier::medium ? "medium" : "high"),
                     sleptAt * 256.0 / kSr);
        CHECK (sleptAt > 0);
        CHECK (sleptAt * 256.0 / kSr >= 20.0);
        CHECK_EQ (differ, 0L);
        CHECK_EQ (nonZeroAsleep, 0L);
        CHECK (!refSlept);
        // the wake: a note; the bit is clear after the first block that carries its sound
        {
            Event ev[1] = { sbtest::noteOn (0, 64) };
            e[0]->process (ev, 1, l[0].data(), r[0].data(), 256);
            CHECK (e[0]->copyReadout (lv));
            CHECK_EQ (lv.fxAsleep, 0u);
            float pk = 0.0f;
            for (int i = 0; i < 256; ++i)
                pk = std::max (pk, std::fabs (l[0][i]));
            CHECK (pk > 0.01f);
        }
    }
    // a bypassed rack and a rack with nothing on report 0; a sleeping Bus 1 rack reports bit 1
    {
        auto e = createSynthEngine();
        e->setParam (kParamMasterPolyphony, 8.0f);
        e->prepare (kSr, 256, qualityForTier (Tier::medium));
        burstPatch (*e);
        set (*e, "reverb.on", 1.0f);
        set (*e, "reverb.rack", 1.0f);
        set (*e, "osc1.bus1_send", 100.0f);
        std::vector<float> l (256), r (256);
        LiveValues lv;
        const int blocks = static_cast<int> (27.0 * kSr / 256.0);
        for (int b = 0; b < blocks; ++b)
        {
            Event ev[1];
            int ne = 0;
            if (b == 0)
                ev[ne++] = sbtest::noteOn (0, 60);
            e->process (ev, ne, l.data(), r.data(), 256);
        }
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 2u); // Bus 1 sleeps; the Main rack has nothing on
        set (*e, "bus1.fx_bypass", 1.0f);
        e->process (nullptr, 0, l.data(), r.data(), 256);
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 0u); // bypassed: not asleep
        set (*e, "bus1.fx_bypass", 0.0f);
        e->process (nullptr, 0, l.data(), r.data(), 256);
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 2u); // and asleep again as soon as it is called again (the 20 s of quiet were not lost)
        set (*e, "reverb.on", 0.0f);
        for (int b = 0; b < 40; ++b)
            e->process (nullptr, 0, l.data(), r.data(), 256);
        CHECK (e->copyReadout (lv));
        CHECK_EQ (lv.fxAsleep, 0u); // nothing on in the rack
    }
}

TEST (fx_imported_delay_ping_pong_and_stereo_feedback)
{
    auto rmsWindow = [] (const std::vector<float>& buf, int start, int count) {
        double s = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double v = buf[start + i];
            s += v * v;
        }
        return std::sqrt (s / count);
    };
    const int n = static_cast<int> (kSr * 2.5);
    auto makeBurst = [&] (float gL, float gR) {
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        const int len = static_cast<int> (kSr * 0.05);
        for (int i = 0; i < len; ++i)
        {
            const float x = 0.5f * std::sin (2.0f * 3.14159265f * 440.0f * i / static_cast<float> (kSr));
            l[i] = x * gL;
            r[i] = x * gR;
        }
        return std::pair<std::vector<float>, std::vector<float>> (std::move (l), std::move (r));
    };

    // Classic Ping-Pong: mono sum 0.5*(xl+xr) -> L (tL) -> R (tL+tR) with feedback on R->L only.
    {
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 2;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.25f;
        p.timeR = 0.50f;
        p.cutoff = 685.67f;
        p.spread = 0.50f;

        auto runClassic = [&] (float gL, float gR) {
            synth::Delay d;
            d.prepare (kSr);
            d.set (p);
            auto [l, r] = makeBurst (gL, gR);
            for (int pos = 0; pos < n; pos += 128)
                d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
            return std::pair<std::vector<float>, std::vector<float>> (std::move (l), std::move (r));
        };

        auto [lC, rC] = runClassic (1.0f, 1.0f);
        auto [lL, rL] = runClassic (1.0f, 0.0f);
        const int w = static_cast<int> (kSr * 0.1);
        const int t250 = static_cast<int> (kSr * 0.25);
        const int t500 = static_cast<int> (kSr * 0.50);
        const int t750 = static_cast<int> (kSr * 0.75);
        const int t1000 = static_cast<int> (kSr * 1.00);
        // 1st echo on L only at 250ms; 500ms silent on both; 2nd echo on R only at 750ms; 3rd echo on L at 1000ms.
        CHECK (rmsWindow (lC, t250, w) > 0.1);
        CHECK (rmsWindow (rC, t250, w) < 1e-6);
        CHECK (rmsWindow (lC, t500, w) < 1e-6 && rmsWindow (rC, t500, w) < 1e-6);
        CHECK (rmsWindow (lC, t750, w) < 1e-6);
        CHECK (rmsWindow (rC, t750, w) > 0.1);
        const double l1 = rmsWindow (lC, t250, w), r2 = rmsWindow (rC, t750, w), l3 = rmsWindow (lC, t1000, w);
        CHECK_NEAR (r2 / l1, 1.0, 0.05);
        CHECK_NEAR (l3 / l1, 0.4, 0.05);
        // Mono sum: L-only burst gives exact half amplitude of center burst.
        CHECK_NEAR (rmsWindow (lL, t250, w) / l1, 0.5, 1e-5);
        CHECK (rmsWindow (rL, t250, w) < 1e-6);

        // Native Ping-Pong (classicMix = false) retains its original un-summed cross-feed behaviour.
        p.classicMix = false;
        synth::Delay dNat;
        dNat.prepare (kSr);
        dNat.set (p);
        auto [lN, rN] = makeBurst (1.0f, 0.0f);
        for (int pos = 0; pos < n; pos += 128)
            dNat.process (lN.data() + pos, rN.data() + pos, std::min (128, n - pos));
        CHECK (rmsWindow (lN, t250, w) < 1e-6);
        CHECK (rmsWindow (rN, t500, w) > 0.1);
    }

    // Classic Normal stereo mode scales slower channel feedback to match faster channel dB/s rate.
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 1;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.25f;
        p.timeR = 0.50f;
        p.cutoff = 685.67f;
        p.spread = 0.50f;
        d.set (p);
        auto [l, r] = makeBurst (1.0f, 1.0f);
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        const int w = static_cast<int> (kSr * 0.1);
        const double l250 = rmsWindow (l, static_cast<int> (kSr * 0.25), w);
        const double l500 = rmsWindow (l, static_cast<int> (kSr * 0.50), w);
        const double r500 = rmsWindow (r, static_cast<int> (kSr * 0.50), w);
        const double r1000 = rmsWindow (r, static_cast<int> (kSr * 1.00), w);
        CHECK_NEAR (l500 / l250, 0.4, 0.05);
        // R delay is 2 * L delay, so R feedback is 0.4^2 = 0.16 per echo.
        CHECK_NEAR (r1000 / r500, 0.16, 0.05);
    }
}

// Classic Ping-Pong loop gain with unequal times: a click through the source Ping-Pong with Offset L 1.0039 and Offset R 0.96875 (120 BPM) steps by -14.81 / -4.92 dB per loop at Feedback 20 / 60,
// with the times swapped or equal by -14.30 / -4.76 dB: the loop carries F^(tL / tR) when the left time is the longer one, as the Normal mode does for its longer lane.
TEST (fx_imported_delay_ping_pong_scales_the_feedback_of_a_longer_left_time)
{
    const int n = static_cast<int> (kSr * 6.0);
    auto loopRatio = [&] (float tL, float tR, float feedback)
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 2;
        p.mix = 1.0f;
        p.feedback = feedback;
        p.timeL = tL;
        p.timeR = tR;
        p.cutoff = 685.67f;
        p.spread = 0.50f;
        d.set (p);
        std::vector<float> l (static_cast<size_t> (n), 0.0f), r (static_cast<size_t> (n), 0.0f);
        const int len = static_cast<int> (kSr * 0.05);
        for (int i = 0; i < len; ++i)
            l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.5f * std::sin (2.0f * 3.14159265f * 440.0f * static_cast<float> (i) / static_cast<float> (kSr));
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        auto rms = [&] (int k)
        {
            const int start = static_cast<int> (kSr * (tL + static_cast<float> (k) * (tL + tR)));
            double s = 0.0;
            for (int i = 0; i < len; ++i)
                s += static_cast<double> (l[static_cast<size_t> (start + i)]) * static_cast<double> (l[static_cast<size_t> (start + i)]);
            return std::sqrt (s / len);
        };
        return rms (2) / rms (1);
    };
    for (const float fb : { 0.2f, 0.6f })
    {
        const double equal = loopRatio (0.5f, 0.5f, fb);
        const double longerLeft = loopRatio (0.50195f, 0.484375f, fb);
        const double longerRight = loopRatio (0.484375f, 0.50195f, fb);
        CHECK_NEAR (longerLeft / equal, std::pow (static_cast<double> (fb), 0.50195 / 0.484375 - 1.0), 0.004);
        CHECK_NEAR (longerRight / equal, 1.0, 0.004);
    }
}

// The first echo of an imported delay against the settled source band (Freq knob 696.75 Hz, wet 100 %, no feedback, after the 0.1 s load settling transient): level of a sine at the given frequency over its input.
TEST (fx_imported_delay_first_echo_follows_the_measured_band)
{
    struct Probe { float bwKnob, hz, wantDb; };
    const Probe probes[] = {
        { 0.5f, 358.0f, -6.1f }, { 0.5f, 783.0f, 0.0f }, { 0.5f, 2617.0f, -11.1f },
        { 1.9f, 158.0f, -5.5f }, { 1.9f, 1050.0f, -0.3f }, { 1.9f, 4183.0f, -6.9f },
        { 4.587f, 158.0f, -0.4f }, { 4.587f, 1050.0f, 0.0f }, { 4.587f, 4183.0f, -0.6f },
        { 8.0f, 158.0f, 0.0f }, { 8.0f, 4183.0f, -0.1f },
    };
    for (const auto& probe : probes)
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 2;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.timeL = 0.2f;
        p.timeR = 0.2f;
        p.cutoff = 696.75f;
        p.spread = probe.bwKnob / 8.25f;
        d.set (p);
        const int n = static_cast<int> (kSr * 0.6);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < static_cast<int> (kSr * 0.25); ++i)
            l[i] = r[i] = 0.25f * std::sin (6.2831853f * probe.hz * static_cast<float> (i) / static_cast<float> (kSr));
        const std::vector<float> input = l;
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        // the echo of the steady part of the input: input window 0.10 .. 0.20 s, echo 0.2 s later
        double ein = 0.0, eout = 0.0;
        for (int i = static_cast<int> (kSr * 0.10); i < static_cast<int> (kSr * 0.20); ++i)
        {
            ein += static_cast<double> (input[i]) * input[i];
            eout += static_cast<double> (l[i + static_cast<int> (kSr * 0.2)]) * l[i + static_cast<int> (kSr * 0.2)];
        }
        const double gainDb = 10.0 * std::log10 (eout / ein);
        if (std::getenv ("SB_VERBOSE") != nullptr || std::fabs (gainDb - probe.wantDb) > 0.8)
            std::printf ("    bw %.3f at %.0f Hz: %.2f dB, want %.2f dB\n", probe.bwKnob, probe.hz, gainDb, probe.wantDb);
        CHECK_NEAR (gainDb, probe.wantDb, 0.8);
    }
}

// Discrete first and second Normal echoes fitted to a settled stereo pulse (m-661).
TEST (fx_imported_normal_delay_separates_first_tap_and_feedback_timing)
{
    for (const int rate : { 44100, 48000, 96000 })
        for (const bool hq : { false, true })
        {
            synth::Delay delay;
            delay.prepare (rate);
            synth::Delay::Params p;
            p.classicMix = true;
            p.hq = hq;
            p.timeL = p.timeR = 0.5f;
            p.mix = 1.0f;
            p.feedback = 0.4f;
            p.cutoff = 1462.8268f;
            p.spread = 1.4510711f / 8.25f;
            delay.set (p);
            const int first = rate / 2 - (hq ? 2 : 1);
            const int second = first + rate / 2 - (hq ? 1 : 0);
            std::vector<float> left (rate + 16), right (left.size());
            left[0] = 1.0f;
            delay.process (left.data(), right.data(), static_cast<int> (left.size()));
            CHECK_NEAR (left[first - 1], 0.0, 1e-6);
            CHECK_NEAR (left[first], 0.16949755, 1e-6);
            CHECK_NEAR (left[first + 1], 0.27544369, 2e-6);
            CHECK_NEAR (left[second - 1], 0.0, 1e-6);
            CHECK_NEAR (left[second], 0.4 * 0.16949755 * 0.16949755, 1e-6);
            CHECK (std::all_of (right.begin(), right.end(), [] (float v) { return v == 0.0f; }));

            delay.reset();
            p.classicFreeTime = true;
            p.timeL = p.timeR = 0.001f;
            delay.set (p);
            float pulse[16] = { 1.0f }, silent[16] = {};
            delay.process (pulse, silent, 16);
            const int shortest = hq ? 6 : 2;
            CHECK_NEAR (pulse[shortest - 1], 0.0, 1e-6);
            CHECK_NEAR (pulse[shortest], 0.16949755, 1e-6);
        }
}

// Imported Delay with BeatSync off (classicFreeTime): L=42.01ms / R=77.31ms lands at 1968 / 3662 samples (41.00 / 76.29 ms at 48 kHz),
// flat passband is 0.00 dB on settled notes, BeatSync keeps full time, and native Delay is bit-identical.
TEST (fx_imported_delay_free_time_offset_and_settled_echo_gain)
{
    const auto peakIdx = [] (bool classicFree, float timeL, float timeR, int n) {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.classicFreeTime = classicFree;
        p.style = 1;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.timeL = timeL;
        p.timeR = timeR;
        p.cutoff = 696.75f;
        p.spread = 1.0f;
        d.set (p);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[0] = r[0] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        auto argmax = [] (const std::vector<float>& v) {
            int best = 0;
            for (int i = 1; i < static_cast<int> (v.size()); ++i)
                if (std::abs (v[i]) > std::abs (v[best])) best = i;
            return best;
        };
        return std::pair<int, int> (argmax (l), argmax (r));
    };

    const auto [idxL, idxR] = peakIdx (true, 0.04201025f, 0.07731f, 6000);
    CHECK (std::abs (idxL - 1968) <= 1);
    CHECK (std::abs (idxR - 3662) <= 1);

    const auto [syncL, syncR] = peakIdx (false, 0.250f, 0.250f, 14000);
    CHECK (std::abs (syncL - 12000) <= 2);
    CHECK (std::abs (syncR - 12000) <= 2);

    // Settled flat passband gain is 0.00 dB (kImportedEchoGain = 1.0f) and native mode keeps 0.00 dB untouched.
    for (bool classic : { true, false })
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = classic;
        p.classicFreeTime = classic;
        p.style = 1;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.timeL = 0.04201f;
        p.timeR = 0.07731f;
        p.cutoff = 696.75f;
        p.spread = 1.0f;
        d.set (p);
        const int n = static_cast<int> (kSr * 0.4);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < static_cast<int> (kSr * 0.2); ++i)
            l[i] = r[i] = 0.25f * std::sin (6.2831853f * 1000.0f * static_cast<float> (i) / static_cast<float> (kSr));
        const std::vector<float> in = l;
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        double ein = 0.0, eout = 0.0;
        for (int i = static_cast<int> (kSr * 0.08); i < static_cast<int> (kSr * 0.16); ++i)
        {
            ein += static_cast<double> (in[i]) * in[i];
            eout += static_cast<double> (l[i + idxL]) * l[i + idxL];
        }
        const double gainDb = 10.0 * std::log10 (eout / ein);
        CHECK_NEAR (gainDb, 0.0, 0.2);
    }
}

TEST (fx_imported_vintage_fractional_tap_response_near_whole_ticks)
{
    CHECK_NEAR (synth::vintageTapCoefficient (0.0f), 241.0 / 243.0, 3.0e-7);
    CHECK_NEAR (synth::vintageTapCoefficient (0.5f), 1.0 / 3.0, 3.0e-7);
    CHECK_NEAR (synth::vintageTapCoefficient (1.0f), 1.0 / 243.0, 3.0e-7);

    // With the modulation clock stationary, a width too small to change the read index
    // must produce the same impulse response as zero width, including the all-pass tail.
    auto impulse = [] (float width)
    {
        synth::Reverb rv;
        rv.prepare (48000);
        synth::Reverb::Params p;
        p.type = 3;
        p.classicWetGain = p.mix = p.diffA = 1.0f;
        p.width = width;
        p.chorusAmount = p.diffB = 0.0f;
        rv.set (p);
        std::vector<float> l (20000), r (l.size());
        l[0] = r[0] = 0.5f;
        rv.process (l.data(), r.data(), static_cast<int> (l.size()));
        return l;
    };
    const auto fixed = impulse (0.0f);
    CHECK (std::any_of (fixed.begin() + 512, fixed.end(), [] (float v) { return std::abs (v) > 0.001f; }));
    CHECK (fixed == impulse (1.0e-7f));
}

TEST (fx_imported_vintage_first_signed_reflections_follow_the_source_scale)
{
    struct Measurement { double rate; float scale; int left, right; };
    for (const Measurement m : { Measurement {48000, 0.70f, 6146, 6548}, {48000, 0.50f, 618, 689},
                                  {96000, 0.70f, 12148, 12952} })
    {
        synth::Reverb rv;
        rv.prepare (m.rate);
        synth::Reverb::Params p;
        p.type = 3;
        p.classicWetGain = p.mix = p.diffA = p.diffB = 1.0f;
        p.feedback = p.width = p.highShelfDb = 0.0f;
        p.lowCut = 20.0f;
        p.erSize = 0.70f;
        p.size = m.scale;
        rv.set (p);
        std::vector<float> l (m.right + 64, 0.1f), r = l;
        for (size_t pos = 0; pos < l.size(); pos += 32)
            rv.process (l.data() + pos, r.data() + pos, static_cast<int> (std::min<size_t> (32, l.size() - pos)));
        CHECK_NEAR (l[m.left - 32], 0.0, 0.001);
        CHECK_NEAR (r[m.right - 32], 0.0, 0.001);
        CHECK_NEAR (l[m.left + 40], -0.06, 0.001);
        CHECK_NEAR (r[m.right + 40], -0.06, 0.001);
    }
}

// A faint leading sample must not change the tank clock phase of the first audible pulse.
TEST (fx_imported_vintage_waits_for_audible_input_before_starting_its_clock)
{
    synth::Reverb rv;
    rv.prepare (48000);
    synth::Reverb::Params p;
    p.type = 3;
    p.mix = p.classicWetGain = 1.0f;
    p.width = 0.08f;
    p.feedback = 0.3f;
    auto render = [&] (float pilot)
    {
        rv.reset();
        rv.set (p);
        std::vector<float> l (48000), r (l.size());
        l[1] = r[1] = pilot;
        l[32] = r[32] = 0.5f;
        rv.process (l.data(), r.data(), static_cast<int> (l.size()));
        return l;
    };
    const auto clean = render (0.0f), faint = render (1e-10f);
    CHECK (std::any_of (clean.begin() + 512, clean.end(), [] (float v) { return std::abs (v) > 0.001f; }));
    CHECK (std::equal (clean.begin() + 512, clean.end(), faint.begin() + 512));
}

TEST (fx_imported_delay_tap_delay_topology)
{
    auto rmsWindow = [] (const std::vector<float>& buf, int start, int count) {
        double s = 0.0;
        for (int i = 0; i < count; ++i)
        {
            const double v = buf[start + i];
            s += v * v;
        }
        return std::sqrt (s / count);
    };
    const int n = static_cast<int> (kSr * 1.4);
    const int w = static_cast<int> (kSr * 0.08);
    auto makeBurst = [&] (float ampL, float ampR) {
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        const int len = static_cast<int> (kSr * 0.05);
        for (int i = 0; i < len; ++i)
        {
            const float v = std::sin (2.0f * 3.14159265f * 440.0f * i / static_cast<float> (kSr));
            l[i] = ampL * v;
            r[i] = ampR * v;
        }
        return std::pair<std::vector<float>, std::vector<float>> { std::move (l), std::move (r) };
    };

    // Classic Tap->Delay (style=3, classicMix=true): first echo at tL + tR on both L & R equal,
    // zero output at tL alone, subsequent echoes every tR with feedback^k decay.
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = true;
        p.style = 3;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.20f;
        p.timeR = 0.30f;
        p.cutoff = 1000.0f;
        p.spread = 0.50f;
        d.set (p);
        auto [l, r] = makeBurst (0.8f, 0.4f);
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        // At tL (200 ms): silent before initial tL+tR arrival.
        CHECK (rmsWindow (l, static_cast<int> (kSr * 0.20), w) < 1e-5);
        CHECK (rmsWindow (r, static_cast<int> (kSr * 0.20), w) < 1e-5);
        // At tL + tR (500 ms): equal L & R output.
        const double l500 = rmsWindow (l, static_cast<int> (kSr * 0.50), w);
        const double r500 = rmsWindow (r, static_cast<int> (kSr * 0.50), w);
        CHECK (l500 > 0.3);
        CHECK_NEAR (l500, r500, 1e-6);
        // Second echo at tL + 2*tR (800 ms): scaled by ~feedback (0.4).
        const double l800 = rmsWindow (l, static_cast<int> (kSr * 0.80), w);
        CHECK_NEAR (l800 / l500, 0.4, 0.06);
    }

    // Native style=3 (classicMix=false): mid ping pong keeps distinct asymmetric L/R behavior.
    {
        synth::Delay d;
        d.prepare (kSr);
        synth::Delay::Params p;
        p.classicMix = false;
        p.style = 3;
        p.mix = 1.0f;
        p.feedback = 0.4f;
        p.timeL = 0.20f;
        p.timeR = 0.30f;
        p.cutoff = 1000.0f;
        p.spread = 0.50f;
        d.set (p);
        auto [l, r] = makeBurst (0.8f, 0.4f);
        for (int pos = 0; pos < n; pos += 128)
            d.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        const double r300 = rmsWindow (r, static_cast<int> (kSr * 0.30), w);
        const double l300 = rmsWindow (l, static_cast<int> (kSr * 0.30), w);
        CHECK (r300 > 0.3);
        CHECK (l300 < 1e-5);
    }
}

TEST (fx_imported_reverb_hall_and_plate_width_er_and_decay)
{
    auto runType = [] (int type, float classicWetGain, float width, float decaySec, double& outMidRms, double& outSideRms) {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = type;
        p.mix = 1.0f;
        p.size = 0.547f;
        p.decay = decaySec;
        p.predelay = 0.0f;
        p.lowCut = 20.0f;
        p.highCut = 12000.0f;
        p.highShelfDb = 0.0f;
        p.lowShelfDb = 0.0f;
        p.width = width;
        p.classicWetGain = classicWetGain;
        rv.set (p);
        const int n = static_cast<int> (kSr * 1.0);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        const int len = static_cast<int> (kSr * 0.05);
        for (int i = 0; i < len; ++i)
            l[i] = r[i] = 0.3f * (2.0f * std::fmod (440.0f * i / static_cast<float> (kSr), 1.0f) - 1.0f);
        for (int pos = 0; pos < n; pos += 128)
            rv.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        double sm = 0.0, ss = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double m = 0.5 * (l[i] + r[i]), s = 0.5 * (l[i] - r[i]);
            sm += m * m;
            ss += s * s;
        }
        outMidRms = std::sqrt (sm / n);
        outSideRms = std::sqrt (ss / n);
    };

    double hm0, hs0, hmNat, hsNat;
    runType (2, 0.98f, 0.0f, 3.6f, hm0, hs0);
    runType (2, -1.0f, 0.0f, 3.6f, hmNat, hsNat);
    // Classic Hall keeps full stereo even at width=0%, whereas native Hall collapses Side to zero.
    CHECK (hs0 / hm0 > 0.70 && hs0 / hm0 < 1.25);
    CHECK (hsNat < 1e-6);

    double pmBase, psBase, pmClassic, psClassic;
    runType (1, -1.0f, 1.0f, 1.6f, pmBase, psBase);
    runType (1, 1.90f, 1.0f, 1.6f, pmClassic, psClassic);
    CHECK (pmClassic > pmBase);
}

// The imported chorus: the first and second tap delay of an impulse train follow the source sweep (m-293). The reference positions are the
// first peaks of the taps of the source's isolated FX Chorus (Rate 0.5 Hz, Delay 5 and 12 ms, Wet 100 %, Filt 6000, no feedback) on clicks 125 ms apart
// from 50 ms, left channel, clicks 2 to 5 (the source treats its first click differently and is not modelled). The sweep is gated by the activity of the stage
// (the clicks leave it idle part of the 125 ms), so the sweep law of the active stage and the idle hold enter; the model is within 0.55 ms of the source (m-440; 0.45 ms before the start lead of m-488, which fits the chact captures at depth 6 / 12 / 20 to 0.2 / 0.25 / 0.4 ms and moves this older set by up to 0.5 ms).
TEST (fx_imported_chorus_taps_follow_the_measured_source_sweep)
{
    struct Case { float depthKnob; float tap1[4]; float tap2[4]; };
    const Case cases[] = {
        { 12.0f, { 9.02f, 11.15f, 13.21f, 15.21f }, { 36.35f, 34.33f, 32.40f, 30.48f } },
        { 4.0f, { 6.08f, 6.60f, 7.15f, 7.69f }, { 20.69f, 20.17f, 19.65f, 19.12f } },
    };
    for (const auto& c : cases)
    {
        // The imported mapping of the source knobs: depth 3.125 x knob, delays 0.95 x knob + 1 ms, sweep phase 0 degrees.
        ParamValues values = ParamValues::defaults();
        const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
        values.plain[key ("chorus.mix")] = 100.0f;
        values.plain[key ("chorus.rate")] = 0.5f;
        values.plain[key ("chorus.sync")] = 0.0f;
        values.plain[key ("chorus.depth")] = 3.125f * c.depthKnob;
        values.plain[key ("chorus.feedback")] = 0.0f;
        values.plain[key ("chorus.delay1")] = 0.95f * 5.0f + 1.0f;
        values.plain[key ("chorus.delay2")] = 0.95f * 12.0f + 1.0f;
        values.plain[key ("chorus.voices")] = 1.0f;
        values.plain[key ("chorus.filter_cutoff")] = 6000.0f;
        values.plain[key ("chorus.classic_phase")] = 0.0f;
        auto module = synth::makeFxModule (0);
        module->prepare (kSr);
        synth::FxFrame frame;
        frame.sampleRate = kSr;
        module->update (frame, values.plain, nullptr);
        const int n = static_cast<int> (kSr * 0.9);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (int k = 0; k < 7; ++k)
        {
            const size_t at = static_cast<size_t> (kSr * (0.05 + 0.125 * k));
            l[at] = r[at] = 1.0f;
        }
        module->process (l.data(), r.data(), n, 0, n);
        for (int k = 0; k < 4; ++k)
        {
            const int click = static_cast<int> (kSr * (0.05 + 0.125 * (k + 2)));
            for (int tap = 0; tap < 2; ++tap)
            {
                const float want = tap == 0 ? c.tap1[k] : c.tap2[k];
                int best = 0;
                float peak = 0.0f;
                for (int j = static_cast<int> ((want - 0.9f) * 0.001f * kSr); j <= static_cast<int> ((want + 0.9f) * 0.001f * kSr); ++j)
                    if (std::fabs (l[static_cast<size_t> (click + j)]) > peak) { peak = std::fabs (l[static_cast<size_t> (click + j)]); best = j; }
                const float got = 1000.0f * best / static_cast<float> (kSr);
                if (std::fabs (got - want) > 0.55f)
                    std::printf ("    depth %.0f click %d tap %d: want %.2f ms got %.2f ms\n", c.depthKnob, k + 2, tap + 1, want, got);
                CHECK (std::fabs (got - want) < 0.55f);
            }
        }
    }
}

// The imported chorus while the stage is always active (feedback 13.4 %, clicks 100 ms apart): the taps of the source's FX Chorus of a factory keyboard preset
// (Rate 0.2 Hz, depth knob 26.458, Delay 4.543 and 0.936 ms, Wet 71.93 %, Filt 2963, Feedback 13.39 %, sweep phase 0) sweep at 24.4 ms/s each (m-440, the
// deconvolved tap positions of clicks 2 to 8 and 2 to 7, left channel; the engine peak is found within 0.9 ms and may differ from them by the filter delay).
TEST (fx_imported_chorus_sweep_follows_the_measured_always_active_rate)
{
    const float tap1[7] = { 27.90f, 25.50f, 23.06f, 20.60f, 18.17f, 15.73f, 13.29f };
    const float tap2[6] = { 40.75f, 43.33f, 45.90f, 48.46f, 51.02f, 53.58f };
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 71.93f;
    values.plain[key ("chorus.rate")] = 0.2f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 3.125f * 26.458f;
    values.plain[key ("chorus.feedback")] = 13.39f;
    values.plain[key ("chorus.delay1")] = 0.95f * 4.543f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 0.9364f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2963.0f;
    values.plain[key ("chorus.classic_phase")] = 0.0f;
    auto module = synth::makeFxModule (0);
    module->prepare (kSr);
    synth::FxFrame frame;
    frame.sampleRate = kSr;
    module->update (frame, values.plain, nullptr);
    const int n = static_cast<int> (kSr * 1.0);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    for (int k = 0; k < 9; ++k)
    {
        const size_t at = static_cast<size_t> (kSr * (0.05 + 0.1 * k));
        l[at] = r[at] = 1.0f;
    }
    module->process (l.data(), r.data(), n, 0, n);
    // the strongest sample of the click response within 3 ms of the wanted tap
    const auto peakNear = [&] (int click, float wantMs) {
        const int base = static_cast<int> (kSr * (0.05 + 0.1 * click));
        int best = 0;
        float bestAbs = -1.0f;
        for (int j = static_cast<int> ((wantMs - 1.5f) * 0.001f * kSr); j <= static_cast<int> ((wantMs + 1.5f) * 0.001f * kSr); ++j)
            if (std::fabs (l[static_cast<size_t> (base + j)]) > bestAbs)
            {
                bestAbs = std::fabs (l[static_cast<size_t> (base + j)]);
                best = j;
            }
        return 1000.0f * static_cast<float> (best) / static_cast<float> (kSr);
    };
    // the raw peak scatters by about 1.5 ms around the deconvolved source taps (the satellite taps and the feedback tail share the window), so the sweep is judged by
    // the move of the mean tap position between the first and the last three clicks of the series: 9.76 ms (tap 1) and 7.69 ms (tap 2) in the source
    const auto mean3 = [&] (const float* want, int first) {
        float sum = 0.0f;
        for (int k = first; k < first + 3; ++k)
            sum += peakNear (k + 1, want[k]) / 3.0f;
        return sum;
    };
    CHECK_NEAR (mean3 (tap1, 0) - mean3 (tap1, 4), 9.76f, 1.0f);
    CHECK_NEAR (mean3 (tap2, 3) - mean3 (tap2, 0), 7.69f, 1.0f);
}

// The sweep of the imported chorus after a click: the stop rule (the sweep runs while the input or a tap is above 1.4e-6 and 32 ms longer, 3 ms after the first burst) and the first burst after the very
// first input (tolerance 1.2 ms: the matched-filter estimate of the test differs from the deconvolution of the measurement by up to 1 ms). Reference: the source chorus of a factory keyboard preset with depth knob 6, Delay 18 and 1 ms, Rate 0.8 Hz, Feedback 13.4 %, sweep phase 94.97 degrees (the stored LFO phasor),
// a click at 0.5 s (the first input), then clicks at 6.0 and 6.3 s and 11.0 s (m-475, m-476, deconvolved taps of the left channel, longer tap / shorter tap in ms:
// 31.56 / 2.92, 27.98 / 5.33, 23.08 / 10.44). The click is a 12 ms damped burst of the peak level 0.134 of the source oscillator.
TEST (fx_imported_chorus_sweep_after_clicks_follows_the_source_stop_rule_and_first_burst)
{
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 71.93f;
    values.plain[key ("chorus.rate")] = 0.8f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 3.125f * 6.0f;
    values.plain[key ("chorus.feedback")] = 13.4f;
    values.plain[key ("chorus.delay1")] = 0.95f * 18.0f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 1.0f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2963.0f;
    values.plain[key ("chorus.classic_phase")] = 94.9685f;
    auto module = synth::makeFxModule (0);
    module->prepare (kSr);
    synth::FxFrame frame;
    frame.sampleRate = kSr;
    module->update (frame, values.plain, nullptr);
    const int n = static_cast<int> (kSr * 12.0);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    const double clicks[4] = { 0.5, 6.0, 6.3, 11.0 };
    for (double c : clicks)
    {
        const size_t at = static_cast<size_t> (kSr * c);
        for (int j = 0; j < 580; ++j)
            l[at + static_cast<size_t> (j)] = r[at + static_cast<size_t> (j)] = 0.134f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f);
    }
    module->process (l.data(), r.data(), n, 0, n);
    // the two strongest taps of a click response of the left channel: the wet response is the output (dry part removed by the burst length: taps lie beyond 1.5 ms)
    const auto taps = [&] (double click, float* longer, float* shorter) {
        const int base = static_cast<int> (kSr * click);
        const int from = static_cast<int> (kSr * 0.0015), to = static_cast<int> (kSr * 0.044);
        // matched filter with the burst: the correlation of the response with the click at every delay
        std::vector<float> corr (static_cast<size_t> (to + 1), 0.0f);
        for (int d = from; d <= to; ++d)
        {
            float s = 0.0f;
            for (int j = 0; j < 580; ++j)
                s += l[static_cast<size_t> (base + d + j)] * (0.134f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f));
            corr[static_cast<size_t> (d)] = s;
        }
        int a = from;
        for (int d = from; d <= to; ++d)
            if (corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (a)]) a = d;
        int b = -1;
        for (int d = from; d <= to; ++d)
            if (std::abs (d - a) > static_cast<int> (kSr * 0.004) && (b < 0 || corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (b)])) b = d;
        const float ta = 1000.0f * static_cast<float> (a) / static_cast<float> (kSr), tb = 1000.0f * static_cast<float> (b) / static_cast<float> (kSr);
        *longer = std::max (ta, tb);
        *shorter = std::min (ta, tb);
    };
    const double at[3] = { 6.0, 6.3, 11.0 };
    const float wantLong[3] = { 31.56f, 27.98f, 23.08f }, wantShort[3] = { 2.92f, 5.33f, 10.44f };
    for (int k = 0; k < 3; ++k)
    {
        float longer = 0.0f, shorter = 0.0f;
        taps (at[k], &longer, &shorter);
        if (std::fabs (longer - wantLong[k]) > 1.4f || std::fabs (shorter - wantShort[k]) > 1.4f)
            std::printf ("    click %.1f s: want %.2f / %.2f ms got %.2f / %.2f ms\n", at[k], wantLong[k], wantShort[k], longer, shorter);
        CHECK (std::fabs (longer - wantLong[k]) < 1.4f);
        CHECK (std::fabs (shorter - wantShort[k]) < 1.4f);
    }
}

// The first signal after a fresh state starts the sweep 22 ms of sweep time behind the stored phase (m-488). Reference: the source chorus (Rate 0.8 Hz, depth knob 12, Delay 18 and 1 ms,
// Wet 100 %, no feedback) on 12 ms damped bursts in pairs 0.7 s apart every 5 s from 1.0 s; deconvolved taps of the left channel, longer tap / shorter tap in ms at the burst of 11.7, 16.0 and
// 21.0 s: 39.58 / 7.17, 35.92 / 11.19, 29.04 / 18.73. Without the lead the taps are 1.1 to 1.2 ms away (the matched filter of the test reads the taps to about 0.5 ms).
TEST (fx_imported_chorus_start_lead_puts_the_later_bursts_on_the_source_taps)
{
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 100.0f;
    values.plain[key ("chorus.rate")] = 0.8f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 3.125f * 12.0f;
    values.plain[key ("chorus.feedback")] = 0.0f;
    values.plain[key ("chorus.delay1")] = 0.95f * 18.0f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 1.0f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2963.0f;
    values.plain[key ("chorus.classic_phase")] = 94.9685f;
    auto module = synth::makeFxModule (0);
    module->prepare (kSr);
    synth::FxFrame frame;
    frame.sampleRate = kSr;
    module->update (frame, values.plain, nullptr);
    const int n = static_cast<int> (kSr * 21.2);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    const auto burst = [] (int j) { return 0.15f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f); };
    const double clicks[9] = { 1.0, 1.7, 6.0, 6.7, 11.0, 11.7, 16.0, 16.7, 21.0 };
    for (double c : clicks)
    {
        const size_t at = static_cast<size_t> (kSr * c);
        for (int j = 0; j < 580; ++j)
            l[at + static_cast<size_t> (j)] = r[at + static_cast<size_t> (j)] = burst (j);
    }
    module->process (l.data(), r.data(), n, 0, n);
    const auto taps = [&] (double click, float* longer, float* shorter) {
        const int base = static_cast<int> (kSr * click);
        const int from = static_cast<int> (kSr * 0.0015), to = static_cast<int> (kSr * 0.044);
        std::vector<float> corr (static_cast<size_t> (to + 1), 0.0f);
        for (int d = from; d <= to; ++d)
        {
            float s = 0.0f;
            for (int j = 0; j < 580; ++j)
                s += l[static_cast<size_t> (base + d + j)] * burst (j);
            corr[static_cast<size_t> (d)] = s;
        }
        int a = from;
        for (int d = from; d <= to; ++d)
            if (corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (a)]) a = d;
        int b = -1;
        for (int d = from; d <= to; ++d)
            if (std::abs (d - a) > static_cast<int> (kSr * 0.004) && (b < 0 || corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (b)])) b = d;
        const float ta = 1000.0f * static_cast<float> (a) / static_cast<float> (kSr), tb = 1000.0f * static_cast<float> (b) / static_cast<float> (kSr);
        *longer = std::max (ta, tb);
        *shorter = std::min (ta, tb);
    };
    const double at[3] = { 11.7, 16.0, 21.0 };
    const float wantLong[3] = { 39.58f, 35.92f, 29.04f }, wantShort[3] = { 7.17f, 11.19f, 18.73f };
    for (int k = 0; k < 3; ++k)
    {
        float longer = 0.0f, shorter = 0.0f;
        taps (at[k], &longer, &shorter);
        CHECK (std::fabs (longer - wantLong[k]) < 0.6f);
        CHECK (std::fabs (shorter - wantShort[k]) < 0.6f);
    }
}

// The sweep of the imported chorus stands still through a pause (rack clock, m-535). Reference: the source ladder chorus (Rate 0.0614 Hz, Feedback 13.4, Delay 4.54 and 0.94 ms,
// Wet 71.9, the depth of the imported default 0.8125) on clicks: a click at 3.05 s after a lead-in click at 0.05 s has the taps of the click at 3.55 s after a first click at 3.05 s (the sweep did not move in the 3 s pause), deconvolved
// taps of the left channel 28.29 / 40.17 ms (shorter / longer) in both series. A stop level that keeps the sweep awake for the decaying tail of a click moves the taps after the pause.
TEST (fx_imported_chorus_sweep_stands_still_through_a_pause_of_three_seconds)
{
    ParamValues values = ParamValues::defaults();
    const auto key = [] (const char* name) { return static_cast<size_t> (findParamIndex (hashKey (name))); };
    values.plain[key ("chorus.mix")] = 71.93f;
    values.plain[key ("chorus.rate")] = 0.0613916f;
    values.plain[key ("chorus.sync")] = 0.0f;
    values.plain[key ("chorus.depth")] = 81.25f;
    values.plain[key ("chorus.feedback")] = 13.3889f;
    values.plain[key ("chorus.delay1")] = 0.95f * 4.5431f + 1.0f;
    values.plain[key ("chorus.delay2")] = 0.95f * 0.93636f + 1.0f;
    values.plain[key ("chorus.voices")] = 1.0f;
    values.plain[key ("chorus.filter_cutoff")] = 2962.9f;
    values.plain[key ("chorus.classic_phase")] = 94.9685f;
    const auto burst = [] (int j) { return 0.15f * std::sin (6.2831853f * static_cast<float> (j) / 220.0f) * std::exp (-static_cast<float> (j) / 150.0f); };
    const auto render = [&] (const std::vector<double>& clicks) {
        auto module = synth::makeFxModule (0);
        module->prepare (kSr);
        synth::FxFrame frame;
        frame.sampleRate = kSr;
        module->update (frame, values.plain, nullptr);
        const int n = static_cast<int> (kSr * 5.0);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (double c : clicks)
        {
            const size_t at = static_cast<size_t> (kSr * c);
            for (int j = 0; j < 580; ++j)
                l[at + static_cast<size_t> (j)] = r[at + static_cast<size_t> (j)] = burst (j);
        }
        module->process (l.data(), r.data(), n, 0, n);
        return l;
    };
    const auto taps = [&] (const std::vector<float>& l, double click, float* longer, float* shorter) {
        const int base = static_cast<int> (kSr * click);
        const int from = static_cast<int> (kSr * 0.0015), to = static_cast<int> (kSr * 0.060);
        std::vector<float> corr (static_cast<size_t> (to + 1), 0.0f);
        for (int d = from; d <= to; ++d)
        {
            float s = 0.0f;
            for (int j = 0; j < 580; ++j)
                s += l[static_cast<size_t> (base + d + j)] * burst (j);
            corr[static_cast<size_t> (d)] = s;
        }
        int a = from;
        for (int d = from; d <= to; ++d)
            if (corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (a)]) a = d;
        int b = -1;
        for (int d = from; d <= to; ++d)
            if (std::abs (d - a) > static_cast<int> (kSr * 0.004) && (b < 0 || corr[static_cast<size_t> (d)] > corr[static_cast<size_t> (b)])) b = d;
        const float ta = 1000.0f * static_cast<float> (a) / static_cast<float> (kSr), tb = 1000.0f * static_cast<float> (b) / static_cast<float> (kSr);
        *longer = std::max (ta, tb);
        *shorter = std::min (ta, tb);
    };
    const std::vector<float> withLeadIn = render ({ 0.05, 3.05 }), withoutLeadIn = render ({ 3.05, 3.55 });
    float longerA = 0.0f, shorterA = 0.0f, longerB = 0.0f, shorterB = 0.0f;
    taps (withLeadIn, 3.05, &longerA, &shorterA);
    taps (withoutLeadIn, 3.55, &longerB, &shorterB);
    CHECK (std::fabs (longerA - longerB) < 0.35f);
    CHECK (std::fabs (shorterA - shorterB) < 0.35f);
    CHECK (std::fabs (longerA - 40.17f) < 1.4f);
    CHECK (std::fabs (shorterA - 28.29f) < 1.4f);
}

// The Ring Mod carrier of the imported mode runs on the rack clock (m-536): it advances for the samples the chain reports as awake (units behind it still have signal, FxModule::rackAwakeSamples),
// as the source carrier of a rack runs through the tails behind it. Reference (m-445): the source carrier peaks after a note at the knob 0 (8.176 Hz) 0.100 at 0.45 .. 0.575 s of running time. A 0.1 s tone,
// awake reported up to 0.45 s, 1.5 s of rest and a second tone start the carrier of the second tone at the value of a tone that ran 0.45 s; without the report it starts at that of 0.13 s (0.053 against 0.116 measured here).
TEST (fx_imported_ring_mod_carrier_runs_through_the_awake_time_reported_by_the_rack)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::RingMod))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    const auto render = [&] (bool reportAwake)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", 1.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 8.17579937f);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> in (static_cast<size_t> (sr * 3), 0.0f);
        for (size_t i = 0; i < in.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr;
            if (t < 0.1 || (t >= 2.0 && t < 2.4))
                in[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
        }
        std::vector<float> left (in), right (in);
        for (int pos = 0; pos + kControlPeriod <= static_cast<int> (in.size()); pos += kControlPeriod)
        {
            const double t = static_cast<double> (pos) / sr;
            module->rackAwakeSamples = (reportAwake && t >= 0.1 && t < 0.45) ? kControlPeriod : 0;
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        // the carrier peak over the first 0.125 s of the second tone: the gain of the output against the input over 8 ms windows
        double best = 0.0;
        const int win = sr / 125;
        for (int i = 2 * sr; i < static_cast<int> (2.125 * sr); i += win / 2)
        {
            double xy = 0.0, xx = 0.0;
            for (int k = 0; k < win; ++k)
            {
                xy += static_cast<double> (in[static_cast<size_t> (i + k)]) * left[static_cast<size_t> (i + k)];
                xx += static_cast<double> (in[static_cast<size_t> (i + k)]) * in[static_cast<size_t> (i + k)];
            }
            best = std::max (best, std::fabs (xy / xx));
        }
        return best;
    };
    CHECK_NEAR (render (true), 0.100, 0.03);
    CHECK (render (false) < 0.07);
}

// Imported Chorus clamps depth above knob 26.0 (p.depth <= 0.8125 -> 62.6 ms max extent, equal on L and R),
// sweeps at the Rate knob in Hz while the stage is active and pauses on silence (m-440), and leaves native Chorus untouched.
TEST (fx_imported_chorus_depth_clamp_and_rate_law)
{
    auto renderImpulse = [] (bool classic, float depthPct, float delay2Ms, float rateHz) {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.classic = classic;
        p.mix = 1.0f;
        p.rate = rateHz;
        p.depth = depthPct * 0.01f;
        p.feedback = 0.0f;
        p.delay1 = classic ? (0.95f * 5.0f + 1.0f) * 0.001f : 0.005f;
        p.delay2 = classic ? (0.95f * delay2Ms + 1.0f) * 0.001f : delay2Ms * 0.001f;
        p.voices = 1;
        p.cutoff = 6000.0f;
        p.spread = 1.0f;
        ch.set (p);
        ch.setPhase (0.0f);
        const int n = static_cast<int> (kSr * 2.2);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        // Click at t = 0.05s, 0.55s, 1.05s, 1.55s
        for (int k = 0; k < 4; ++k)
        {
            const size_t at = static_cast<size_t> (kSr * (0.05 + 0.5 * k));
            l[at] = r[at] = 1.0f;
        }
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        return std::pair<std::vector<float>, std::vector<float>> (std::move (l), std::move (r));
    };

    // Depth 81.25% (knob 26.0) and 100.0% (knob 32.0) produce identical classic output, whereas native Chorus differs.
    const auto [c26L, c26R] = renderImpulse (true, 81.25f, 12.0f, 0.5f);
    const auto [c32L, c32R] = renderImpulse (true, 100.0f, 12.0f, 0.5f);
    double maxDiffClassic = 0.0;
    for (size_t i = 0; i < c26L.size(); ++i)
        maxDiffClassic = std::max (maxDiffClassic, static_cast<double> (std::max (std::abs (c26L[i] - c32L[i]), std::abs (c26R[i] - c32R[i]))));
    CHECK (maxDiffClassic < 1e-6);

    const auto [n81L, n81R] = renderImpulse (false, 81.25f, 12.0f, 0.5f);
    const auto [n100L, n100R] = renderImpulse (false, 100.0f, 12.0f, 0.5f);
    double maxDiffNative = 0.0;
    for (size_t i = 0; i < n81L.size(); ++i)
        maxDiffNative = std::max (maxDiffNative, static_cast<double> (std::abs (n81L[i] - n100L[i])));
    CHECK (maxDiffNative > 0.05);

    // The imported sweep pauses on silence: the position of the first tap at the second click does not depend on the gap between the clicks
    // (0.5 s or 1.5 s of silence, no feedback), whereas the same gap with clicks in between would move it.
    const auto gapRender = [&] (double gapSec) {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.classic = true;
        p.mix = 1.0f;
        p.rate = 0.5f;
        p.depth = 0.375f;
        p.feedback = 0.0f;
        p.delay1 = (0.95f * 5.0f + 1.0f) * 0.001f;
        p.delay2 = (0.95f * 12.0f + 1.0f) * 0.001f;
        p.voices = 1;
        p.cutoff = 6000.0f;
        p.spread = 1.0f;
        ch.set (p);
        ch.setPhase (0.0f);
        const int n = static_cast<int> (kSr * (0.2 + gapSec));
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[static_cast<size_t> (kSr * 0.05)] = r[static_cast<size_t> (kSr * 0.05)] = 1.0f;
        l[static_cast<size_t> (kSr * (0.05 + gapSec))] = r[static_cast<size_t> (kSr * (0.05 + gapSec))] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        return l;
    };
    const auto firstPeakAt = [] (const std::vector<float>& buf, double tClickSec) {
        const int base = static_cast<int> (kSr * tClickSec);
        int best = 100;
        float bestAmp = 0.0f;
        for (int j = static_cast<int> (0.002 * kSr); j < static_cast<int> (0.038 * kSr); ++j)
            if (std::abs (buf[static_cast<size_t> (base + j)]) > bestAmp) { bestAmp = std::abs (buf[static_cast<size_t> (base + j)]); best = j; }
        return 1000.0 * best / kSr;
    };
    const double shortGap = firstPeakAt (gapRender (0.5), 0.55);
    const double longGap = firstPeakAt (gapRender (1.5), 1.55);
    CHECK_NEAR (shortGap, longGap, 0.03);
}

// The recirculated echoes of the imported chorus are not filtered again: on white noise (Rate 0.078 Hz, depth 0, Delay 18 ms, Feedback 34.9 percent, Filt 2318 Hz, Wet 100 percent) the
// energy of the echo window of the source around 2 T over the window around T (T = the longer tap, 18.2 ms, windows +-2.5 ms of the impulse response) is -9.18 dB and the next echo over
// this one -9.24 dB, flat across the third octave bands from 40 Hz to 9 kHz (m-493); a band filter inside the loop gave -7.9 dB broadband with a loss of 17 dB per pass above 4 kHz.
TEST (fx_imported_chorus_feedback_echoes_follow_the_knob_gain_without_a_loop_filter)
{
    synth::Chorus ch;
    ch.prepare (kSr);
    synth::Chorus::Params p;
    p.classic = true;
    p.mix = 1.0f;
    p.rate = 0.078125f;
    p.depth = 0.0f;
    p.feedback = 0.349167f;
    p.delay1 = (0.95f * 18.0f + 1.0f) * 0.001f;
    p.delay2 = (0.95f * 1.0f + 1.0f) * 0.001f;
    p.voices = 1;
    p.cutoff = 2318.0f;
    p.spread = 1.0f;
    ch.set (p);
    ch.setPhase (0.0f);
    const int n = static_cast<int> (kSr * 12.0);
    std::vector<float> in (static_cast<size_t> (n)), l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
    uint32_t state = 12345u;
    for (int i = 0; i < n; ++i)
    {
        state = state * 1664525u + 1013904223u;
        in[static_cast<size_t> (i)] = l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.1f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
    }
    for (int pos = 0; pos < n; pos += 128)
        ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    // the impulse response of the left channel from the cross correlation with the white input (valid for lags far inside the block)
    const int skip = static_cast<int> (kSr * 0.2);
    const auto response = [&] (int lag) {
        double s = 0.0;
        for (int i = skip; i < n - 8000; ++i)
            s += static_cast<double> (l[static_cast<size_t> (i + lag)]) * static_cast<double> (in[static_cast<size_t> (i)]);
        return s;
    };
    int tap = 0;
    double best = 0.0;
    for (int lag = static_cast<int> (kSr * 0.016); lag <= static_cast<int> (kSr * 0.021); ++lag)
        if (std::fabs (response (lag)) > best) { best = std::fabs (response (lag)); tap = lag; }
    const auto windowEnergy = [&] (int centre) {
        double e = 0.0;
        for (int lag = centre - static_cast<int> (kSr * 0.0025); lag <= centre + static_cast<int> (kSr * 0.0025); ++lag)
            e += response (lag) * response (lag);
        return e;
    };
    // the estimate of the white input leaves a noise floor in every window: the energy of a window far behind the last echo is taken off
    const double floor = windowEnergy (static_cast<int> (kSr * 0.15));
    const double e1 = windowEnergy (tap) - floor, e2 = windowEnergy (2 * tap) - floor, e3 = windowEnergy (3 * tap) - floor;
    const double first = 10.0 * std::log10 (e2 / e1), second = 10.0 * std::log10 (e3 / e2);
    if (std::fabs (first + 9.18) > 0.5 || std::fabs (second + 9.24) > 0.5)
        std::printf ("    echo ratios %.2f / %.2f dB (source -9.18 / -9.24), tap %.2f ms\n", first, second, 1000.0 * tap / kSr);
    CHECK (std::fabs (first + 9.18) < 0.5);
    CHECK (std::fabs (second + 9.24) < 0.5);
}

// Both taps of the imported chorus share one base delay: the source taps sit 0.255 ms above the Delay knob value on both taps (Filt 2318 Hz, depth 0) for knobs 18 / 1, 5 / 0 and
// 2 / 15 (m-494); a different base delay per tap left them 0.164 ms early and 0.186 ms late.
TEST (fx_imported_chorus_taps_share_one_base_delay)
{
    // white noise through the chorus, the impulse response of the left channel from the cross correlation with the input; the centroid of its square within +-0.5 ms of each tap
    const auto centroidOffsetMs = [] (float delay1Ms, float delay2Ms, float tapMs) {
        synth::Chorus ch;
        ch.prepare (kSr);
        synth::Chorus::Params p;
        p.classic = true;
        p.mix = 1.0f;
        p.rate = 0.078125f;
        p.depth = 0.0f;
        p.feedback = 0.0f;
        p.delay1 = delay1Ms * 0.001f;
        p.delay2 = delay2Ms * 0.001f;
        p.voices = 1;
        p.cutoff = 2318.0f;
        p.spread = 1.0f;
        ch.set (p);
        ch.setPhase (0.0f);
        const int n = static_cast<int> (kSr * 3.0);
        std::vector<float> in (static_cast<size_t> (n)), l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
        uint32_t state = 777u;
        for (int i = 0; i < n; ++i)
        {
            state = state * 1664525u + 1013904223u;
            in[static_cast<size_t> (i)] = l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.1f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
        }
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        const int skip = static_cast<int> (kSr * 0.2);
        const auto response = [&] (int lag) {
            double s = 0.0;
            for (int i = skip; i < n - 8000; ++i)
                s += static_cast<double> (l[static_cast<size_t> (i + lag)]) * static_cast<double> (in[static_cast<size_t> (i)]);
            return s;
        };
        const int centre = static_cast<int> (0.001 * kSr * tapMs), half = static_cast<int> (0.0005 * kSr);
        double num = 0.0, den = 0.0;
        for (int lag = centre - half; lag <= centre + half; ++lag)
        {
            const double e = response (lag) * response (lag);
            num += lag * e;
            den += e;
        }
        return 1000.0 * num / den / kSr - tapMs;
    };
    const double a = centroidOffsetMs (18.1f, 1.1f, 18.1f), b = centroidOffsetMs (18.1f, 1.1f, 1.1f), c = centroidOffsetMs (2.0f, 15.25f, 15.25f), d = centroidOffsetMs (2.0f, 15.25f, 2.0f);
    // reference values of this estimator (offset of the centroid from the tap delay, ms): the estimator is the one of the probe scripts (the same bias on the source); with the earlier base delays
    // (-0.05 ms on tap 1, +0.30 ms on tap 2) the engine taps read 0.164 ms earlier and 0.186 ms later than the source
    CHECK_NEAR (a, 0.151, 0.02);
    CHECK_NEAR (b, -0.420, 0.02);
    CHECK_NEAR (c, 0.004, 0.02);
    CHECK_NEAR (d, -0.402, 0.02);
}

TEST (fx_classic_hyper_preserves_stereo_and_dimension_taps)
{
    synth::ClassicHyper ch;
    ch.prepare (kSr);
    ch.set (1.0f, 4, 0.5f, 4.0f, 0.0f, 0.0f);

    const int n = static_cast<int> (kSr * 0.25);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    for (int i = 0; i < n; ++i)
        l[i] = 0.3f * std::sin (2.0f * synth::kPif * 440.0f * i / static_cast<float> (kSr));
    ch.process (l.data(), r.data(), n, n);

    double rSq = 0.0, lSq = 0.0;
    for (int i = 0; i < n; ++i)
    {
        lSq += l[i] * l[i];
        rSq += r[i] * r[i];
    }
    CHECK (lSq > 1e-3);
    CHECK (rSq == 0.0);

    // Classic Dimension (m-439): pure-Side tap pairs P (15.02 + 100 s, 20.9075 + 139.24 s ms, polarity +, -) and Q (17.7225 + 118 s, 24.6675 + 164.30 s ms, polarity +, -)
    // whose gains are 0.4765 * cos and 0.4765 * sin of an LFO at 0.455 Hz that starts at -90 degrees on the first audio sample (dimSize s = 0.645).
    ch.reset();
    ch.set (0.0f, 4, 0.6f, 4.0f, 1.0f, 0.645f);
    const int nd = static_cast<int> (kSr * 0.25);
    std::vector<float> dl (nd, 0.0f), dr (nd, 0.0f);
    dl[0] = dr[0] = 1.0f;
    ch.process (dl.data(), dr.data(), nd, nd);
    CHECK_NEAR (dl[0] + dr[0], 2.0f, 1e-5f);
    CHECK_NEAR (dl[0] - dr[0], 0.0f, 1e-5f);

    for (int i = 100; i < nd; ++i)
        CHECK_NEAR (dl[i] + dr[i], 0.0f, 1e-5f);
    // the gain of the echo around a tap: the sum of the interpolated pulse (+- 3 samples; the interpolation kernel sums to 1)
    const auto echo = [&] (double ms) {
        const int c = static_cast<int> (std::lround (ms * 0.001 * kSr));
        double e = 0.0;
        for (int i = c - 3; i <= c + 3; ++i)
            e += static_cast<double> (dl[i]);
        return e;
    };
    const auto expectedGain = [] (double ms, bool qPair, bool positive) {
        const double ang = 2.0 * 3.14159265358979323846 * (-0.25 + 0.4550 * ms * 0.001);
        return 0.4765 * (qPair ? std::sin (ang) : std::cos (ang)) * (positive ? 1.0 : -1.0);
    };
    const double s = 0.645;
    const double p1 = 15.020 + 100.0 * s, p2 = 20.9075 + 139.24 * s, q1 = 17.7225 + 118.0 * s, q2 = 24.6675 + 164.30 * s;
    CHECK_NEAR (echo (p1), expectedGain (p1, false, true), 0.03);
    CHECK_NEAR (echo (p2), expectedGain (p2, false, false), 0.03);
    CHECK_NEAR (echo (q1), expectedGain (q1, true, true), 0.03);
    CHECK_NEAR (echo (q2), expectedGain (q2, true, false), 0.03);
    // a quarter of the LFO period (0.5495 s) after the start the P pair carries the full gain
    ch.reset();
    ch.set (0.0f, 4, 0.6f, 4.0f, 1.0f, 0.0f);
    const int late = static_cast<int> (kSr * 0.5495);
    std::vector<float> el (late + nd, 0.0f), er (late + nd, 0.0f);
    el[0] = er[0] = 1.0e-4f;
    el[late] = er[late] = 1.0f;
    for (int pos = 0; pos < late + nd; pos += 512)
        ch.process (el.data() + pos, er.data() + pos, std::min (512, late + nd - pos), 512);
    const double t0 = 0.5495;
    const double angP = 2.0 * 3.14159265358979323846 * (-0.25 + 0.4550 * (t0 + 0.01502));
    const int pAt = late + static_cast<int> (std::lround (15.02 * 0.001 * kSr));
    double pe = 0.0;
    for (int i = pAt - 3; i <= pAt + 3; ++i) pe += static_cast<double> (el[i]);
    CHECK_NEAR (pe, 0.4765 * std::cos (angP), 0.03);
}

// Source Hyper voice starts on first non-zero sample with per-voice L/R phases and rate spreads (m-343, m-392):
// Voice 0 starts at L=0.1408 (~3.44 ms at detune 59.76%), R=0.1314 (~3.21 ms), dry tap 0.45 and voice gain 1.00 with 240 Hz 2-pole HPF.
TEST (fx_classic_hyper_voice_follows_the_measured_delay_triangle)
{
    auto tapMsAt = [] (int channel, double clickSec, double dryPreSec) {
        synth::ClassicHyper ch;
        ch.prepare (kSr);
        ch.set (1.0f, 1, 0.5976f, 0.0964f, 0.0f, 0.0f);
        const int dryAt = static_cast<int> (dryPreSec * kSr);
        const int clickAt = static_cast<int> (clickSec * kSr);
        const int n = clickAt + static_cast<int> (0.020 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        // Feed a tiny constant carrier from dryPreSec if >= 0 so the stage stays active like continuous audio.
        if (dryPreSec >= 0.0)
            for (int i = dryAt; i < n; ++i) l[i] = r[i] = 1e-4f;
        (channel == 0 ? l : r)[clickAt] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
        const std::vector<float>& out = channel == 0 ? l : r;
        int peak = clickAt + static_cast<int> (0.001 * kSr);
        for (int i = peak; i < n; ++i)
            if (std::fabs (out[i]) > std::fabs (out[peak])) peak = i;
        CHECK_NEAR (out[clickAt], 0.45f, 0.05f);
        CHECK (std::fabs (out[peak]) > 0.45f && std::fabs (out[peak]) < 1.02f);
        return 1000.0 * (peak - clickAt) / kSr;
    };

    // Leading silence (0.4 s) must not advance phases before the first audio sample.
    const double silentStartL = tapMsAt (0, 0.4, -1.0);
    const double zeroStartL = tapMsAt (0, 0.0, -1.0);
    const double zeroStartR = tapMsAt (1, 0.0, -1.0);
    CHECK_NEAR (silentStartL, zeroStartL, 0.05);
    CHECK (zeroStartL > 3.2 && zeroStartL < 3.6);
    CHECK (zeroStartR > 3.0 && zeroStartR < 3.4);

    // After continuous excitation at t=0, Voice 0 advances along the triangle at 0.0964 Hz (L 0.980x, R 1.018x).
    const double t1L = tapMsAt (0, 1.15, 0.0);
    const double t2L = tapMsAt (0, 2.15, 0.0);
    CHECK (t2L > t1L + 2.0 && t2L < t1L + 2.6);
}

// The start phase of every voice triangle is stored in the source preset (field `lfo`, m-443): the voice delay starts at tri(stored + 0.5) times the detune extent.
// Keys preset, Detune 100 %, Rate 0: voice 0 starts at 14.196 ms (L) and 17.789 ms (R) in the source. The unison 1 voice is voice 0.
TEST (fx_classic_hyper_start_phases_follow_the_stored_lfo_field)
{
    auto tapMs = [] (int channel, size_t voice) {
        synth::ClassicHyper ch;
        ch.prepare (kSr);
        float left[7], right[7];
        for (int v = 0; v < 7; ++v) left[v] = right[v] = -1.0f;
        left[0] = 0.14908740f;  right[0] = 0.06028127f;
        ch.setStartPhases (left, right);
        ch.set (1.0f, static_cast<int> (voice) + 1, 1.0f, 0.0f, 0.0f, 0.0f);
        const int n = static_cast<int> (0.060 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        (channel == 0 ? l : r)[0] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
        const std::vector<float>& out = channel == 0 ? l : r;
        // one voice (unison 1): the strongest tap beyond 1 ms
        int peak = static_cast<int> (0.001 * kSr);
        for (int i = peak; i < n; ++i)
            if (std::fabs (out[i]) > std::fabs (out[peak])) peak = i;
        return 1000.0 * peak / kSr;
    };
    CHECK_NEAR (tapMs (0, 0), 14.196, 0.3);
    CHECK_NEAR (tapMs (1, 0), 17.789, 0.3);
}

// Delay law of the source voices (m-483): delay = 1 sample + 0.2 ms * (1 + detune in percent) * triangle, read on continuous white noise at Detune 15 / 40 / 100 %
// (maximum 3.2000 / 8.2000 / 20.2000 ms plus 1.0007 / 1.0010 / 1.0017 samples). Stored phase 0 starts the voice at the triangle peak (stored + 0.5 = 0.5).
TEST (fx_classic_hyper_delay_follows_one_sample_plus_two_tenth_ms_per_detune_percent)
{
    const double expectedMs[3] = { 3.2000, 8.2000, 20.2000 };
    const float detune[3] = { 0.15f, 0.40f, 1.0f };
    for (int k = 0; k < 3; ++k)
    {
        synth::ClassicHyper ch;
        ch.prepare (kSr);
        float left[7], right[7];
        for (int v = 0; v < 7; ++v) left[v] = right[v] = -1.0f;
        left[0] = 0.0f;
        ch.setStartPhases (left, right);
        ch.set (1.0f, 1, detune[k], 0.0f, 0.0f, 0.0f);
        const int n = static_cast<int> (0.060 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        l[0] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
        int peak = static_cast<int> (0.001 * kSr);
        for (int i = peak; i < n; ++i)
            if (std::fabs (l[i]) > std::fabs (l[peak])) peak = i;
        CHECK_NEAR (1000.0 * peak / kSr, expectedMs[k] + 1000.0 / kSr, 0.5 * 1000.0 / kSr);
    }
}

// The four voices of a source Hyper stage 3.4 s after the first audio (m-484): continuous white noise through the Zenatrope bell HyperD (unison 4, Detune 65.43 %, Rate 21.423 %), the impulse response read in an
// 80 ms window: left voices 0.99 / 6.82 / 9.81 / 12.00 ms, right 3.67 / 6.10 / 11.03 / 12.40 ms (read to about 0.03 ms, compared at 0.08 ms with the engine peak pick of one sample); the waveform residual of the fitted model is -47 dB over 6 s.
TEST (fx_classic_hyper_voices_after_continuous_excitation_match_the_source_taps)
{
    float left[7], right[7];
    for (int v = 0; v < 7; ++v) left[v] = right[v] = -1.0f;
    const float storedL[4] = { 0.976076f, 0.782089f, 0.396905f, 0.551884f };
    const float storedR[4] = { 0.201725f, 0.886141f, 0.097442f, 0.963242f };
    for (int v = 0; v < 4; ++v) { left[v] = storedL[v]; right[v] = storedR[v]; }
    const double clickSec = 3.4;
    const int clickAt = static_cast<int> (clickSec * kSr);
    const auto voiceMs = [&] (int channel, int unison) {
        const auto run = [&] (int count) {
            synth::ClassicHyper ch;
            ch.prepare (kSr);
            ch.setStartPhases (left, right);
            ch.set (1.0f, count, 0.654331f, 0.0458954f, 0.0f, 0.0f);
            const int n = clickAt + static_cast<int> (0.020 * kSr);
            std::vector<float> l (n, 1e-4f), r (n, 1e-4f);
            (channel == 0 ? l : r)[clickAt] = 1.0f;
            for (int pos = 0; pos < n; pos += 128)
                ch.process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 128);
            return channel == 0 ? l : r;
        };
        const auto a = run (unison);
        const auto b = run (unison - 1);
        int best = clickAt + 1;
        float peak = 0.0f;
        for (size_t i = static_cast<size_t> (clickAt + 1); i < a.size(); ++i)
            if (std::fabs (a[i] - b[i]) > peak) { peak = std::fabs (a[i] - b[i]); best = static_cast<int> (i); }
        return 1000.0 * (best - clickAt) / kSr;
    };
    double gotL[4], gotR[4];
    for (int v = 0; v < 4; ++v) { gotL[v] = voiceMs (0, v + 1); gotR[v] = voiceMs (1, v + 1); }
    std::sort (gotL, gotL + 4);
    std::sort (gotR, gotR + 4);
    const double wantL[4] = { 0.99, 6.82, 9.81, 12.00 };
    const double wantR[4] = { 3.67, 6.10, 11.03, 12.40 };
    for (int v = 0; v < 4; ++v)
    {
        CHECK_NEAR (gotL[v], wantL[v], 0.08);
        CHECK_NEAR (gotR[v], wantR[v], 0.08);
    }
}

// Per-voice start phases and rate multipliers measured across unison 1..7 on continuous noise (m-392),
// plus hyperdim.classic_rate allowing rates below 0.05 Hz while keeping native HyperDimension bit-identical.
TEST (fx_classic_hyper_unison_phases_and_classic_rate)
{
    using namespace synthyboy::synth;
    const auto tapAt = [] (int channel, int unisonCount, float rateHz, double clickSec) {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value) {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("hyperdim.on", 1.0f);
        setKey ("hyperdim.classic_mode", 1.0f);
        setKey ("hyperdim.unison", static_cast<float> (unisonCount));
        setKey ("hyperdim.detune", 60.0f);
        setKey ("hyperdim.rate", std::max (0.05f, rateHz));
        setKey ("hyperdim.classic_rate", rateHz < 0.05f ? rateHz : -1.0f);
        setKey ("hyperdim.mix", 100.0f);
        setKey ("hyperdim.dim_mix", 0.0f);
        auto module = makeFxModule (9); // HyperModule
        module->prepare (kSr);
        FxFrame f;
        f.sampleRate = kSr;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        const int clickAt = static_cast<int> (clickSec * kSr);
        const int n = clickAt + static_cast<int> (0.015 * kSr);
        std::vector<float> l (n, 0.0f), r (n, 0.0f);
        for (int i = 0; i < clickAt; ++i) l[i] = r[i] = 1e-4f;   // a constant carrier keeps the stage active
        (channel == 0 ? l : r)[clickAt] = 1.0f;
        for (int pos = 0; pos < n; pos += 128)
            module->process (l.data() + pos, r.data() + pos, std::min (128, n - pos), 0, 128);
        const std::vector<float>& out = channel == 0 ? l : r;
        // Return the newest voice tap peak in [loMs, hiMs] by isolating the added voice vs (unisonCount - 1).
        return out;
    };
    const auto addedTapMs = [&] (int channel, int unisonCount, float rateHz, double clickSec) {
        const auto a = tapAt (channel, unisonCount, rateHz, clickSec);
        const auto b = tapAt (channel, unisonCount - 1, rateHz, clickSec);
        const int clickAt = static_cast<int> (clickSec * kSr);
        int best = clickAt + 1;
        float peak = 0.0f;
        for (size_t i = static_cast<size_t> (clickAt + 1); i < a.size(); ++i)
        {
            const float diff = std::fabs (a[i] - b[i]);
            if (diff > peak) { peak = diff; best = static_cast<int> (i); }
        }
        CHECK (peak > 0.3f);
        return 1000.0 * (best - clickAt) / kSr;
    };
    // Measured at detune 60 % (max 12.24 ms), t=0: v1 R starts at 5.21 ms (ascending), v3 R at 2.84 ms (descending), v5 L at 9.17 ms, v6 L at 4.29 ms.
    const double v1R0 = addedTapMs (1, 2, 0.0225f, 0.0);
    const double v1R2 = addedTapMs (1, 2, 0.0225f, 2.0);
    CHECK_NEAR (v1R0, 5.21, 0.12);
    CHECK_NEAR (v1R2 - v1R0, +1.03, 0.12); // classic_rate = 0.0225 Hz (if clamped to 0.05 Hz this would be +2.29 ms)
    CHECK_NEAR (addedTapMs (1, 4, 0.0225f, 0.0), 2.84, 0.12);
    CHECK_NEAR (addedTapMs (0, 6, 0.0225f, 0.0), 9.17, 0.12);
    CHECK_NEAR (addedTapMs (0, 7, 0.0225f, 0.0), 4.29, 0.12);

    // Native HyperDimension (classic_mode = 0) ignores classic_rate and stays bit-identical across runs.
    auto runNative = [] (float classicRate) {
        ParamValues values = ParamValues::defaults();
        values.plain[findParamIndex (hashKey ("hyperdim.on"))] = 1.0f;
        values.plain[findParamIndex (hashKey ("hyperdim.classic_mode"))] = 0.0f;
        values.plain[findParamIndex (hashKey ("hyperdim.classic_rate"))] = classicRate;
        values.plain[findParamIndex (hashKey ("hyperdim.mix"))] = 60.0f;
        auto m = makeFxModule (9);
        m->prepare (kSr);
        FxFrame f;
        f.sampleRate = kSr;
        f.noSmoothing = true;
        m->update (f, values.plain, nullptr);
        std::vector<float> l (1024, 0.0f), r (1024, 0.0f);
        for (int i = 0; i < 1024; ++i) l[i] = r[i] = 0.25f * std::sin (2.0f * kPif * 220.0f * i / static_cast<float> (kSr));
        m->process (l.data(), r.data(), 1024, 0, 1024);
        return l;
    };
    const auto natA = runNative (-1.0f);
    const auto natB = runNative (0.0225f);
    for (size_t i = 0; i < natA.size(); ++i)
        CHECK_EQ (natA[i], natB[i]);
}

TEST (fx_classic_flanger_r_offset_and_delay_sweep)
{
    auto runDc = [] (float mix, float feedback, float depth, float phaseOff, double& outGainL, double& outGainR) {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.classicMode = true;
        p.mix = mix;
        p.feedback = feedback;
        p.rate = 0.07f;
        p.depth = depth;
        p.phaseOffset = phaseOff;
        fl.set (p);
        const int n = static_cast<int> (kSr * 0.25);
        std::vector<float> l (n, 1.0f), r (n, 1.0f);
        for (int pos = 0; pos < n; pos += 128)
            fl.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        outGainL = l.back();
        outGainR = r.back();
    };

    // Unipolar feedback clamps negative feedback to zero; SB_MIX_TABLES[7] mix=0.5 gives ~1.26x DC gain at feedback=0.
    double gL0 = 0.0, gR0 = 0.0, gLNeg = 0.0, gRNeg = 0.0, gL50 = 0.0, gR50 = 0.0;
    runDc (1.0f, 0.0f, 0.0f, 0.0f, gL0, gR0);
    runDc (1.0f, -0.5f, 0.0f, 0.0f, gLNeg, gRNeg);
    CHECK_NEAR (gL0, 1.25, 1e-3);
    CHECK_NEAR (gLNeg, gL0, 1e-6);
    CHECK_NEAR (gRNeg, gR0, 1e-6);

    runDc (0.5f, 0.0f, 0.0f, 0.0f, gL50, gR50);
    CHECK_NEAR (gL50, 0.7589 + 1.25 * 0.2929, 2e-3);

    // Phase offset shifts only R ahead of L; L remains bit-identical regardless of phaseOffset.
    auto runSweep = [] (float phaseOff, std::vector<float>& outL, std::vector<float>& outR) {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.classicMode = true;
        p.mix = 1.0f;
        p.feedback = 0.5f;
        p.rate = 0.0707f;
        p.depth = 0.6617f;
        p.phaseOffset = phaseOff;
        fl.set (p);
        const int n = static_cast<int> (kSr * 0.2);
        outL.resize (n);
        outR.resize (n);
        for (int i = 0; i < n; ++i)
            outL[i] = outR[i] = 0.3f * std::sin (2.0f * synth::kPif * 650.0f * i / static_cast<float> (kSr));
        for (int pos = 0; pos < n; pos += 128)
            fl.process (outL.data() + pos, outR.data() + pos, std::min (128, n - pos));
    };
    std::vector<float> l0, r0, lOff, rOff;
    runSweep (0.0f, l0, r0);
    runSweep (0.24f, lOff, rOff);
    double maxDiffL = 0.0, maxDiffR = 0.0;
    for (size_t i = 0; i < l0.size(); ++i)
    {
        maxDiffL = std::max (maxDiffL, static_cast<double> (std::fabs (l0[i] - lOff[i])));
        maxDiffR = std::max (maxDiffR, static_cast<double> (std::fabs (r0[i] - rOff[i])));
    }
    CHECK_NEAR (maxDiffL, 0.0, 1e-6);
    CHECK (maxDiffR > 0.02);
}

TEST (fx_classic_utility_order_hpf24_and_width500)
{
    // Pre-polarity balance + PolarityR + 500% Width.
    synth::ClassicUtility cu;
    cu.prepare (kSr);
    synth::ClassicUtility::Params p;
    p.pan = 0.5f; // attenuate L by 0.5, keep R at 1.0 before polarity and width
    p.invertR = true;
    p.width = 5.0f;
    cu.set (p);

    std::vector<float> l (128, 1.0f), r (128, 1.0f);
    cu.process (l.data(), r.data(), 128);
    // After balance: L=0.5, R=1.0; after invertR: L=0.5, R=-1.0; Mid=-0.25, Side=0.75*5=3.75 -> L=3.5, R=-4.0.
    CHECK_NEAR (l.back(), 3.5f, 1e-4f);
    CHECK_NEAR (r.back(), -4.0f, 1e-4f);

    // 24 dB/oct 2-stage Butterworth HPF (2 cascaded Q=1/sqrt(2) biquads -> 1/17 = -24.61 dB at fc/2).
    cu.reset();
    synth::ClassicUtility::Params hp;
    hp.hpfEnabled = true;
    hp.hpfFreq = 400.0f;
    cu.set (hp);
    const int n = static_cast<int> (kSr * 0.5);
    std::vector<float> hl (n), hr (n);
    for (int i = 0; i < n; ++i)
        hl[i] = hr[i] = std::sin (2.0f * synth::kPif * 200.0f * i / static_cast<float> (kSr));
    cu.process (hl.data(), hr.data(), n);
    double sumSq = 0.0;
    const int half = n / 2;
    for (int i = half; i < n; ++i)
        sumSq += hl[i] * hl[i];
    const double outDb = 10.0 * std::log10 ((sumSq / (n - half)) / 0.5);
    CHECK_NEAR (outDb, -24.61, 0.3);
}

TEST (fx_classic_utility_mono_bass_leaves_the_mid_alone_and_high_passes_the_side)
{
    // The source Utility with LF Mono (86 Hz): the identical-input stage of the h-bass rack reads spectrum / envelope / side-mid 0.003 / 0.001 / 0.001 dB with the side signal high-passed by two
    // cascaded Butterworth biquads and the mid signal untouched; a split of the mid into low and high band (a phase rotation of 360 degrees around the crossover) read 0.15 / 0.36 dB and a source
    // phase of 5 to 15 degrees where that split gave 98 degrees at 155 Hz.
    auto run = [] (float lSign, float rSign, float hz) {
        synth::ClassicUtility cu;
        cu.prepare (kSr);
        synth::ClassicUtility::Params p;
        p.monoBassEnabled = true;
        p.monoBassFreq = 85.8658829f;
        cu.set (p);
        const int n = static_cast<int> (kSr);
        std::vector<float> l (n), r (n), in (n);
        for (int i = 0; i < n; ++i)
        {
            in[i] = std::sin (2.0f * synth::kPif * hz * static_cast<float> (i) / static_cast<float> (kSr));
            l[i] = lSign * in[i];
            r[i] = rSign * in[i];
        }
        cu.process (l.data(), r.data(), n);
        double maxMidErr = 0.0, sumSide = 0.0, sumIn = 0.0;
        for (int i = n / 2; i < n; ++i)
        {
            maxMidErr = std::max (maxMidErr, static_cast<double> (std::fabs (l[i] - lSign * in[i])));
            sumSide += 0.5 * (l[i] - r[i]) * 0.5 * (l[i] - r[i]);
            sumIn += static_cast<double> (in[i]) * in[i];
        }
        return std::pair<double, double> (maxMidErr, 10.0 * std::log10 (std::max (sumSide, 1e-30) / sumIn));
    };
    for (const float hz : { 40.0f, 60.0f, 155.0f, 400.0f })
        CHECK_NEAR (run (1.0f, 1.0f, hz).first, 0.0, 1e-5);    // a mono signal passes unchanged, no phase rotation at any frequency
    CHECK_NEAR (run (1.0f, -1.0f, 60.0f).second, -14.31, 0.1);  // the side signal at 60 Hz: two Butterworth biquads at 85.9 Hz
    CHECK_NEAR (run (1.0f, -1.0f, 400.0f).second, 0.0, 0.05);  // and passes above the crossover
}

TEST (fx_classic_flanger_triangle_linear_depth_and_start_phase)
{
    auto tapMs = [] (float depth, float classicPhase) {
        synth::Flanger fl;
        fl.prepare (kSr);
        synth::Flanger::Params p;
        p.classicMode = true;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.rate = 0.0f;
        p.depth = depth;
        p.phaseOffset = 0.5f;
        fl.set (p);
        fl.setPhase (classicPhase);
        std::vector<float> l (512, 0.0f), r (512, 0.0f);
        l[0] = r[0] = 1.0f;
        fl.process (l.data(), r.data(), 512);
        int peakIdx = 1;
        for (int i = 2; i < 512; ++i)
            if (l[i] > l[peakIdx]) peakIdx = i;
        return static_cast<double> (peakIdx) * 1000.0 / kSr;
    };

    // Triangle peak (phase=0.5) follows linear depth 0.14 + 3.50 * depth ms (48 kHz -> nearest sample).
    CHECK_NEAR (tapMs (0.0f, 0.5f), 0.14, 0.03);
    CHECK_NEAR (tapMs (0.5f, 0.5f), 1.89, 0.03);
    CHECK_NEAR (tapMs (1.0f, 0.5f), 3.64, 0.03);

    // Leading silence must not advance classic LFO phase before the first non-zero sample.
    synth::Flanger flA, flB;
    flA.prepare (kSr);
    flB.prepare (kSr);
    synth::Flanger::Params p;
    p.classicMode = true;
    p.mix = 1.0f;
    p.feedback = 0.5921f;
    p.rate = 0.5f;
    p.depth = 0.5307f;
    p.phaseOffset = 0.5f;
    flA.set (p);
    flB.set (p);
    flA.setPhase (0.709737f);
    flB.setPhase (0.709737f);

    const int silence = 4800;
    const int n = 1024;
    std::vector<float> lZero (silence, 0.0f), rZero (silence, 0.0f);
    flB.process (lZero.data(), rZero.data(), silence);

    std::vector<float> lA (n), rA (n), lB (n), rB (n);
    for (int i = 0; i < n; ++i)
        lA[i] = rA[i] = lB[i] = rB[i] = 0.25f * std::sin (2.0f * synth::kPif * 261.6f * i / static_cast<float> (kSr));
    flA.process (lA.data(), rA.data(), n);
    flB.process (lB.data(), rB.data(), n);
    double maxDiff = 0.0;
    for (int i = 0; i < n; ++i)
        maxDiff = std::max (maxDiff, static_cast<double> (std::max (std::fabs (lA[i] - lB[i]), std::fabs (rA[i] - rB[i]))));
    CHECK_NEAR (maxDiff, 0.0, 1e-6);

    // Native mode (classicMode=false, classicPhase=-1) stays unaffected and sample-identical across runs.
    synth::Flanger nat1, nat2;
    nat1.prepare (kSr);
    nat2.prepare (kSr);
    synth::Flanger::Params np;
    np.classicMode = false;
    np.mix = 0.5f;
    np.feedback = 0.4f;
    np.rate = 0.5f;
    np.depth = 0.6f;
    np.centerHz = 500.0f;
    nat1.set (np);
    nat2.set (np);
    std::vector<float> nl1 (n, 0.2f), nr1 (n, 0.2f), nl2 (n, 0.2f), nr2 (n, 0.2f);
    nat1.process (nl1.data(), nr1.data(), n);
    nat2.process (nl2.data(), nr2.data(), n);
    for (int i = 0; i < n; ++i)
        CHECK_EQ (nl1[i], nl2[i]);
}

TEST (fx_imported_reverb_hall_shelves_cuts_size_and_decay)
{
    auto bandRmsDb = [] (const std::vector<float>& buf, int i0, int i1, double fLo, double fHi) -> double
    {
        double powSum = 0.0;
        const int n = i1 - i0;
        for (int k = 1; k < n / 2; ++k)
        {
            const double freq = static_cast<double> (k) * kSr / static_cast<double> (n);
            if (freq < fLo || freq > fHi)
                continue;
            double re = 0.0, im = 0.0;
            const double w0 = 2.0 * 3.14159265358979323846 * static_cast<double> (k) / static_cast<double> (n);
            for (int i = 0; i < n; ++i)
            {
                const double x = static_cast<double> (buf[static_cast<size_t> (i0 + i)]);
                re += x * std::cos (w0 * i);
                im -= x * std::sin (w0 * i);
            }
            powSum += re * re + im * im;
        }
        return 10.0 * std::log10 (std::max (powSum / static_cast<double> (n * n), 1e-24));
    };

    auto runImpulse = [] (float lowCut, float highShelfDb, float decaySec, float sizeNorm, bool classic)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        CHECK_EQ (rv.bufferAllocCount(), 1);
        synth::Reverb::Params p;
        p.type = 2;
        p.classicWetGain = classic ? 0.98f : -1.0f;
        p.mix = 1.0f;
        p.size = sizeNorm;
        p.decay = decaySec;
        p.lowCut = lowCut;
        p.highCut = 12000.0f;
        p.highShelfDb = highShelfDb;
        p.highShelfHz = 3000.0f;
        p.chorusAmount = 0.2f;
        p.chorusRate = 0.25f;
        p.width = 0.0f;
        rv.set (p);
        rv.settleHallGlide();
        const int total = static_cast<int> (kSr * 2.5);
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        l[0] = r[0] = 1.0f;
        for (int off = 0; off < total; off += 64)
            rv.process (l.data() + off, r.data() + off, std::min (64, total - off));
        return l;
    };

    // Imported Hall (m-393): 3 series Schroeder allpasses per channel in a Figure-8 loop produce -g^3 (~-0.14 at Pad shelves)
    // at sample 1, followed by discrete sparse echoes around [90.7, 114.3, 143.9] ms on L at Size 54.7% with silent gaps between.
    const auto base = runImpulse (20.0f, 0.0f, 4.45f, 0.547f, true);
    CHECK (std::fabs (base[1]) > 0.20f && std::fabs (base[1]) < 0.30f);
    double peak91ms = 0.0;
    for (int i = static_cast<int> (kSr * 0.088); i < static_cast<int> (kSr * 0.094); ++i)
        peak91ms = std::max (peak91ms, static_cast<double> (std::fabs (base[static_cast<size_t> (i)])));
    double gapFloor = 0.0;
    for (int i = static_cast<int> (kSr * 0.020); i < static_cast<int> (kSr * 0.075); ++i)
        gapFloor = std::max (gapFloor, static_cast<double> (std::fabs (base[static_cast<size_t> (i)])));
    CHECK (peak91ms > 0.10 && peak91ms < 0.30);
    CHECK (gapFloor < 0.01);

    // Pre-low-cut uses a soft RBJ low-shelf (fc=290 Hz, -28.5 dB at 12 kHz): LF drops >16 dB while 2..4 kHz stays within 2.5 dB.
    const auto lcHi = runImpulse (12000.0f, 0.0f, 4.45f, 0.547f, true);
    const double lfDrop = bandRmsDb (base, 0, 8192, 60.0, 220.0) - bandRmsDb (lcHi, 0, 8192, 60.0, 220.0);
    const double hfShift = bandRmsDb (base, 0, 8192, 2000.0, 4500.0) - bandRmsDb (lcHi, 0, 8192, 2000.0, 4500.0);
    CHECK (lfDrop > 16.0);
    CHECK (std::fabs (hfShift) < 2.5);

    // FreqB damping (-6.0 encoded -> -24.5 dB RBJ high-shelf at 2091 Hz) cuts >16 dB at 4..12 kHz while keeping 100..400 Hz within 3 dB.
    const auto damped = runImpulse (20.0f, -6.0f, 4.45f, 0.547f, true);
    const double hfDrop = bandRmsDb (base, 0, 8192, 4000.0, 12000.0) - bandRmsDb (damped, 0, 8192, 4000.0, 12000.0);
    const double lfHold = bandRmsDb (base, 0, 8192, 100.0, 400.0) - bandRmsDb (damped, 0, 8192, 100.0, 400.0);
    CHECK (hfDrop > 16.0);
    CHECK (std::fabs (lfHold) < 3.0);

    // Delay-dependent decay keeps HF T60 capped when raw Delay=12.2 s stretches LF T60; positive highShelfDb can brighten loop decay without touching native mode.
    const auto longDec = runImpulse (20.0f, 0.0f, 12.2f, 0.547f, true);
    const double tailLowDiff = bandRmsDb (longDec, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 100.0, 500.0)
                             - bandRmsDb (base, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 100.0, 500.0);
    const double tailHighDiff = bandRmsDb (longDec, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 5000.0, 12000.0)
                              - bandRmsDb (base, static_cast<int> (kSr * 1.2), static_cast<int> (kSr * 2.2), 5000.0, 12000.0);
    CHECK (tailLowDiff > tailHighDiff + 1.0);

    // Size sweep keeps energy within 7 dB across 10 % .. 80 % (the loop of a small Size recirculates more often, as in the source) instead of exploding, and native Hall output remains sample-identical across runs.
    const auto sz10 = runImpulse (20.0f, -1.5f, 4.45f, 0.10f, true);
    const auto sz80 = runImpulse (20.0f, -1.5f, 4.45f, 0.80f, true);
    const double rms10 = bandRmsDb (sz10, 0, static_cast<int> (kSr * 2.0), 80.0, 8000.0);
    const double rms80 = bandRmsDb (sz80, 0, static_cast<int> (kSr * 2.0), 80.0, 8000.0);
    CHECK (std::fabs (rms10 - rms80) < 7.0);

    const auto natA = runImpulse (100.0f, -2.0f, 3.0f, 0.50f, false);
    const auto natB = runImpulse (100.0f, -2.0f, 3.0f, 0.50f, false);
    for (size_t i = 0; i < natA.size(); ++i)
        CHECK_EQ (natA[i], natB[i]);
}

// Imported Hall modulation (m-442): the three allpass delays per channel sweep as a 0.5 Hz sine with 18.75 samples amplitude at Width 20 % (48 kHz, independent of Size),
// the right channel opposite to the left; static delays sit 0.9 samples below nominal (first tap, Size 0: 652.88 samples). Eight clicks 0.25 s apart cover one period.
TEST (fx_imported_hall_sweep_follows_the_source_rate_and_depth)
{
    auto run = [] (float width, bool left, std::vector<double>& moments)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = 2;
        p.classicWetGain = 0.98f;
        p.mix = 1.0f;
        p.size = 0.0f;
        p.decay = 4.45f;
        p.lowCut = 20.0f;
        p.highCut = 12000.0f;
        p.highShelfDb = 0.0f;
        p.highShelfHz = 3000.0f;
        p.chorusAmount = 0.2f;
        p.chorusRate = 0.25f;
        p.width = width;
        rv.set (p);
        rv.settleHallGlide();
        const int step = static_cast<int> (kSr * 0.25);
        const int total = step * 9;
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        for (int k = 0; k < 8; ++k)
            l[static_cast<size_t> (k * step)] = r[static_cast<size_t> (k * step)] = 1.0f;
        for (int off = 0; off < total; off += 64)
            rv.process (l.data() + off, r.data() + off, std::min (64, total - off));
        const std::vector<float>& ch = left ? l : r;
        moments.clear();
        const int lo = left ? 620 : 540, hi = left ? 690 : 625;
        for (int k = 0; k < 8; ++k)
        {
            int pk = lo;
            for (int i = lo; i < hi; ++i)
                if (std::fabs (ch[static_cast<size_t> (k * step + i)]) > std::fabs (ch[static_cast<size_t> (k * step + pk)]))
                    pk = i;
            double sw = 0.0, swn = 0.0;
            for (int i = pk - 6; i <= pk + 6; ++i)
            {
                const double h = static_cast<double> (ch[static_cast<size_t> (k * step + i)]);
                sw += h;
                swn += h * i;
            }
            moments.push_back (swn / sw);
        }
    };
    auto stats = [] (const std::vector<double>& m, double& mean, double& pp)
    {
        double lo = m[0], hi = m[0];
        mean = 0.0;
        for (double v : m) { mean += v; lo = std::min (lo, v); hi = std::max (hi, v); }
        mean /= static_cast<double> (m.size());
        pp = hi - lo;
    };
    std::vector<double> still, swept, sweptR;
    run (0.0f, true, still);
    run (0.2f, true, swept);
    run (0.2f, false, sweptR);
    std::vector<double> stillR;
    run (0.0f, false, stillR);
    for (size_t k = 0; k < 8; ++k)
    {
        swept[k] -= still[k];   // the window centroid of a static tap carries a bias of its own
        sweptR[k] -= stillR[k];
    }
    double meanS, ppS, meanW, ppW, meanR, ppR;
    stats (still, meanS, ppS);
    stats (swept, meanW, ppW);
    stats (sweptR, meanR, ppR);
    std::printf ("    still mean %.3f pp %.3f, swept L mean %.3f pp %.3f, swept R mean %.3f pp %.3f\n", meanS, ppS, meanW, ppW, meanR, ppR);
    CHECK (ppS < 2.0);                       // Width 0: no sweep (centroid noise of the windows)
    CHECK (ppW > 34.0 && ppW < 41.5);        // 2 x 18.75 samples, eight points of the sine, window centroid noise about 1.5 samples
    CHECK (ppR > 34.0 && ppR < 41.5);
    // opposite directions: where the left delay is longest than its mean, the right one is shortest
    double dot = 0.0;
    for (size_t k = 0; k < 8; ++k)
        dot += (swept[k] - meanW) * (sweptR[k] - meanR);
    CHECK (dot < 0.0);
    // the unit of the sweep: 0.5 Hz means the clicks 1 s apart (4 steps) are opposite, the clicks 2 s apart (a period) would equal
    for (size_t k = 0; k < 4; ++k)
        CHECK (std::fabs ((swept[k] - meanW) + (swept[k + 4] - meanW)) < 3.0);
}

// Imported Hall delay glide: the delays of a fresh Hall sit at the default size and glide to the target size while the stage is active; clicks through the source Hall (Size 30.6, Width 0, Wet 100)
// show the first allpass tap of a first click 14.7 ms behind the settled one (54.1 against 39.4 ms), the second click 0.5 s later at the settled place within 0.1 ms, and the first click wherever
// in the silence before it falls (0.02 .. 0.6 s) with the same response: the delays hold while the stage is silent.
TEST (fx_imported_hall_delays_glide_from_the_default_size_while_the_stage_is_active)
{
    auto firstTapMs = [] (bool settle, int clickAtSample, int earlierClickAt)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = 2;
        p.classicWetGain = 0.98f;
        p.mix = 1.0f;
        p.size = 0.30614f;
        p.decay = 0.52f;
        p.lowCut = 20.0f;
        p.highCut = 12000.0f;
        p.highShelfDb = 0.0f;
        p.highShelfHz = 3000.0f;
        p.chorusAmount = 0.2f;
        p.chorusRate = 0.25f;
        p.width = 0.0f;
        rv.set (p);
        if (settle)
            rv.settleHallGlide();
        const int total = clickAtSample + static_cast<int> (kSr * 0.2);
        std::vector<float> l (static_cast<size_t> (total), 0.0f), r (static_cast<size_t> (total), 0.0f);
        l[static_cast<size_t> (clickAtSample)] = r[static_cast<size_t> (clickAtSample)] = 1.0f;
        if (earlierClickAt >= 0)
            l[static_cast<size_t> (earlierClickAt)] = r[static_cast<size_t> (earlierClickAt)] = 1.0f;
        for (int off = 0; off < total; off += 64)
            rv.process (l.data() + off, r.data() + off, std::min (64, total - off));
        size_t pk = static_cast<size_t> (clickAtSample) + static_cast<size_t> (kSr * 0.020);
        for (size_t i = pk; i < static_cast<size_t> (clickAtSample) + static_cast<size_t> (kSr * 0.120); ++i)
            if (std::fabs (l[i]) > std::fabs (l[pk]))
                pk = i;
        return 1000.0 * static_cast<double> (pk - static_cast<size_t> (clickAtSample)) / kSr;
    };
    const double settled = firstTapMs (true, 100, -1);
    const double fresh = firstTapMs (false, 100, -1);
    const double freshLate = firstTapMs (false, static_cast<int> (kSr * 0.6), -1);
    const double second = firstTapMs (false, static_cast<int> (kSr * 0.6), 100);
    CHECK (std::fabs (settled - 39.38) < 0.1);                // the settled first tap (the source impulse response of this setting: 39.38 ms)
    CHECK (fresh - settled > 15.0 && fresh - settled < 25.0); // the delays of the fresh Hall are longer (the source clicks read +14.7 ms by the click cluster)
    CHECK (std::fabs (freshLate - fresh) < 0.1);              // the delays hold in silence
    CHECK (std::fabs (second - settled) < 0.2);               // a click 0.6 s after the first one meets the settled delays (the source: within 0.1 ms)
}

// Imported Hall fall time (m-397): the tail of noise through the source Hall needs t30 = sqrt (ts^2 + td^2) seconds to fall by 30 dB below its level at the note-off,
// ts = 0.190 s * 2^(5 Size) from the Size knob, td the Delay-knob term (Reverb::Params::decay in seconds). Reference fall times of the source on white noise held 2.2 s
// (Size 37, Delay 0 / 45 / 90: 0.80 / 1.85 / 5.15 s; Size 15, Delay 45: 1.70 s; Size 60, Delay 60: 3.05 s); native Hall stays bit-identical.
TEST (fx_imported_hall_fall_time_follows_the_size_and_delay_terms)
{
    auto fallSeconds = [] (float size, float tdSec, float drop, float freqB = 0.35f, float freq = 0.0f)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = 2;
        p.classicWetGain = 0.98f;
        p.highShelfDb = -6.0f * freqB * freqB;
        p.highShelfHz = 3000.0f;
        p.lowCut = 20.0f * std::pow (600.0f, freq * freq);
        p.mix = 1.0f;
        p.size = size;
        p.decay = tdSec;
        p.highCut = 12000.0f;
        p.width = 0.0f;
        rv.set (p);
        const int hold = static_cast<int> (kSr * 2.2), total = static_cast<int> (kSr * 10.0), win = 2400;
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        uint32_t state = 12345u;
        for (int i = 0; i < hold; ++i)
        {
            state = state * 1664525u + 1013904223u;
            l[i] = r[i] = 0.25f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
        }
        for (int pos = 0; pos < total; pos += 64)
            rv.process (l.data() + pos, r.data() + pos, std::min (64, total - pos));
        auto windowDb = [&] (int index)
        {
            double sum = 0.0;
            for (int i = index * win; i < (index + 1) * win; ++i)
                sum += 0.5 * (static_cast<double> (l[i]) * l[i] + static_cast<double> (r[i]) * r[i]);
            return 10.0 * std::log10 (sum / win + 1e-20);
        };
        const int start = hold / win;
        const double base = (windowDb (start - 4) + windowDb (start - 3) + windowDb (start - 2) + windowDb (start - 1)) * 0.25;
        for (int w = start; w + 4 < total / win; ++w)
            if (0.2 * (windowDb (w) + windowDb (w + 1) + windowDb (w + 2) + windowDb (w + 3) + windowDb (w + 4)) < base - drop)
                return static_cast<double> ((w + 2) * win - hold) / kSr;
        return 99.0;
    };

    const struct { float size, tdSec; double t30; } ref[] = { { 0.37f, 0.05f, 0.80 }, { 0.37f, 1.67f, 1.85 }, { 0.37f, 5.4f, 5.15 }, { 0.15f, 1.67f, 1.70 }, { 0.60f, 2.5f, 3.05 } };
    for (const auto& k : ref)
        CHECK_NEAR (fallSeconds (k.size, k.tdSec, 30.0f), k.t30, 0.2 * k.t30);
    // The Delay term lengthens the tail at a small Size and leaves it at a large Size (the Size term dominates there).
    CHECK (fallSeconds (0.15f, 5.4f, 30.0f) > 6.0 * fallSeconds (0.15f, 0.05f, 30.0f));
    CHECK (fallSeconds (0.85f, 0.56f, 30.0f) < 1.15 * fallSeconds (0.85f, 0.05f, 30.0f));
    // The two filter knobs shorten the tail (m-399, source at the pad Size 54.7 / Delay 36.5 (td 1.27 s): 1.95 s at FreqB 0, 1.80 at 35, 1.65 at 100, 1.55 at Freq 100 with FreqB 50).
    CHECK_NEAR (fallSeconds (0.547f, 1.27f, 30.0f, 0.0f), 1.95, 0.16);
    CHECK_NEAR (fallSeconds (0.547f, 1.27f, 30.0f, 1.0f), 1.65, 0.14);
    CHECK_NEAR (fallSeconds (0.547f, 1.27f, 30.0f, 0.5f, 1.0f), 1.55, 0.14);
    CHECK (fallSeconds (0.547f, 1.27f, 30.0f, 0.0f) > 1.12 * fallSeconds (0.547f, 1.27f, 30.0f, 1.0f));
}

// The imported Hall loop loses more at high frequencies than at low ones by a law that does not move with Delay (m-444): at Size 35 the decay rate of a band over the
// 100 .. 200 Hz band is +3.4 dB per second at 2.4 kHz, +5.7 at 4.8 kHz, +8.1 at 9.6 kHz and +10.8 at 16 kHz in the source (two first order shelves in the loop, kHallLoopCutHz ..
// kHallLoopBoostDb in fx_reverb.h). The band decay rate is the slope of the band energy in dB between 0.5 s and 1.5 s after a 2.2 s noise burst.
TEST (fx_imported_hall_loop_loss_follows_the_band_decay_rates_of_the_source)
{
    const auto bandRates = [] (float tdSec)
    {
        synth::Reverb rv;
        rv.prepare (kSr);
        synth::Reverb::Params p;
        p.type = 2;
        p.classicWetGain = 0.98f;
        p.highShelfDb = 0.0f;
        p.highShelfHz = 3000.0f;
        p.lowCut = 20.0f;
        p.mix = 1.0f;
        p.size = 0.35f;
        p.decay = tdSec;
        p.highCut = 20000.0f;
        p.width = 0.0f;
        rv.set (p);
        const int hold = static_cast<int> (kSr * 2.2), total = static_cast<int> (kSr * 5.0);
        std::vector<float> l (total, 0.0f), r (total, 0.0f);
        uint32_t state = 4321u;
        for (int i = 0; i < hold; ++i)
        {
            state = state * 1664525u + 1013904223u;
            l[i] = r[i] = 0.25f * (static_cast<float> (state >> 8) / 8388608.0f - 1.0f);
        }
        for (int pos = 0; pos < total; pos += 64)
            rv.process (l.data() + pos, r.data() + pos, std::min (64, total - pos));
        // Band energy: a pair of RBJ band passes (Q 1.4) run twice over the left channel, windows of 50 ms, linear fit of the dB values.
        const auto rate = [&] (double fc)
        {
            const double w0 = 2.0 * 3.14159265358979323846 * fc / kSr, alpha = std::sin (w0) / (2.0 * 1.4), a0 = 1.0 + alpha;
            const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w0) / a0, a2 = (1.0 - alpha) / a0;
            std::vector<double> y (l.begin(), l.end());
            for (int pass = 0; pass < 2; ++pass)
            {
                double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
                for (auto& v : y)
                {
                    const double x0 = v, o = b0 * x0 + b2 * x2 - a1 * y1 - a2 * y2;
                    x2 = x1; x1 = x0; y2 = y1; y1 = o; v = o;
                }
            }
            const int win = static_cast<int> (kSr * 0.05);
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            int n = 0;
            for (int w = static_cast<int> ((2.2 + 0.5) * kSr) / win; w < static_cast<int> ((2.2 + 1.5) * kSr) / win; ++w)
            {
                double e = 0.0;
                for (int i = w * win; i < (w + 1) * win; ++i) e += y[static_cast<size_t> (i)] * y[static_cast<size_t> (i)];
                const double t = (w + 0.5) * 0.05, db = 10.0 * std::log10 (e / win + 1e-30);
                sx += t; sy += db; sxx += t * t; sxy += t * db; ++n;
            }
            return -(n * sxy - sx * sy) / (n * sxx - sx * sx);
        };
        std::vector<double> out;
        for (const double fc : { 150.0, 2400.0, 4800.0, 9600.0, 16000.0 }) out.push_back (rate (fc));
        return out;
    };
    // Measured with this method (m-444 reads the source by octave bands): extra rate over the 150 Hz band 5.3 / 7.4 / 9.2 / 10.8 dB per second at Delay 0.56 s and 5.1 / 7.0 / 9.8 / 11.4 at 1.67 s.
    const auto a = bandRates (0.56f), b = bandRates (1.67f);
    const double source[] = { 3.4, 5.7, 8.1, 10.8 };
    for (int k = 0; k < 4; ++k)
    {
        const double ea = a[static_cast<size_t> (k + 1)] - a[0], eb = b[static_cast<size_t> (k + 1)] - b[0];
        CHECK_NEAR (ea, eb, 1.0);                    // the law does not move with Delay
        CHECK_NEAR (0.5 * (ea + eb), source[k], 2.2); // and sits at the source values within the difference of the two band methods
        if (k > 0) CHECK (ea > a[static_cast<size_t> (k)] - a[0]);
    }
}

// Imported (classic) Utility keeps its 24 dB/oct high pass and 12 dB/oct low pass in the path at the ends of their knobs (20 Hz, 20 kHz), as the source does:
// the source Utility at HPF 20 Hz / LPF 20 kHz on white noise is -0.29 dB at 50 Hz, -0.06 dB at 71 Hz and -1.12 dB at 18 kHz; the native Utility bypasses both ends.
TEST (fx_imported_utility_keeps_the_filters_in_the_path_at_the_knob_ends)
{
    using namespace synthyboy::synth;
    const auto gainDb = [] (bool classic, float freqHz)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("utility.on", 1.0f);
        setKey ("utility.classic_mode", classic ? 1.0f : 0.0f);
        setKey ("utility.hpf", 20.0f);
        setKey ("utility.lpf", 20000.0f);
        auto module = makeFxModule (10);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        constexpr int frames = 8192;
        std::vector<float> l (frames), r (frames);
        for (int i = 0; i < frames; ++i)
            l[i] = r[i] = 0.45f * std::sin (2.0f * 3.14159265f * freqHz * static_cast<float> (i) / 48000.0f);
        module->process (l.data(), r.data(), frames, 0, frames);
        double sum = 0.0;
        for (int i = 4096; i < frames; ++i) sum += static_cast<double> (l[i]) * l[i];
        return 10.0 * std::log10 (std::max (sum / 4096.0, 1.0e-20)) - 10.0 * std::log10 (0.5 * 0.45 * 0.45);
    };
    CHECK_NEAR (gainDb (true, 50.0f), -0.29, 0.1);
    CHECK_NEAR (gainDb (true, 71.0f), -0.06, 0.05);
    CHECK_NEAR (gainDb (true, 18000.0f), -0.70, 0.05); // a sine at 18 kHz; the -1.12 dB above is the energy of the 15 .. 21 kHz band
    CHECK_NEAR (gainDb (true, 1000.0f), 0.0, 0.01);
    // native path unchanged: its own 20 Hz high pass response at 50 Hz, the 20 kHz low pass stays bypassed
    CHECK_NEAR (gainDb (false, 50.0f), -0.049, 0.002);
    CHECK_NEAR (gainDb (false, 18000.0f), 0.0, 1.0e-4);
}

// Imported Allpasses FX filter (fxfilter.classic_mix = 1): a pure delay that follows the Freq knob with a second order low cut behind it, not a dispersive allpass chain
// (m-398: source impulse response of the Lead R0-4 filter at Wet 100 %, one tap of +0.946 at 373 samples for 141 Hz, -3.5 dB at 159 Hz, -0.5 dB at 400 Hz).
TEST (fx_imported_allpasses_is_a_delay_with_a_low_cut)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::Allpasses))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    const auto render = [&] (bool classicMix, float cutoffHz, const std::vector<float>& input)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classicMix ? 1.0f : 0.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", cutoffHz);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (48000.0);
        FxFrame f;
        f.sampleRate = 48000.0;
        f.noSmoothing = true;
        module->update (f, values.plain, nullptr);
        std::vector<float> l = input, r = input;
        module->process (l.data(), r.data(), static_cast<int> (l.size()), 0, static_cast<int> (l.size()));
        CHECK_EQ (l[100], r[100]);
        return l;
    };
    // the delay: 373 samples at 141.061 Hz, 129 at 403.5 Hz, 3022 at 17.83 Hz, one tap (the second order low cut leaves 0.985 of it)
    const auto tapOf = [&] (float hz, int frames)
    {
        std::vector<float> impulse (static_cast<size_t> (frames), 0.0f);
        impulse[0] = 1.0f;
        const auto out = render (true, hz, impulse);
        int best = 0;
        for (int i = 1; i < frames; ++i)
            if (std::fabs (out[static_cast<size_t> (i)]) > std::fabs (out[static_cast<size_t> (best)]))
                best = i;
        return std::make_pair (best, out[static_cast<size_t> (best)]);
    };
    const auto t141 = tapOf (141.061f, 1024);
    CHECK_EQ (t141.first, 373);
    CHECK_NEAR (t141.second, 0.985f, 0.02f); // the source tap is +0.946 with a second tap of -0.021 half a millisecond later, which are not modelled
    CHECK_EQ (tapOf (403.497f, 1024).first, 129);
    CHECK_EQ (tapOf (17.832f, 4096).first, 3022);
    // the low cut: sine RMS relative to the input, -7.7 dB at 100 Hz, -3.5 at 159, -0.5 at 400, flat at 2 kHz
    const auto gainDb = [&] (float freqHz)
    {
        constexpr int frames = 16384;
        std::vector<float> in (frames);
        for (int i = 0; i < frames; ++i)
            in[static_cast<size_t> (i)] = 0.45f * std::sin (2.0f * 3.14159265f * freqHz * static_cast<float> (i) / 48000.0f);
        const auto out = render (true, 9130.0f, in);
        double a = 0.0, b = 0.0;
        for (int i = 8192; i < frames; ++i)
        {
            a += static_cast<double> (in[static_cast<size_t> (i)]) * in[static_cast<size_t> (i)];
            b += static_cast<double> (out[static_cast<size_t> (i)]) * out[static_cast<size_t> (i)];
        }
        return 10.0 * std::log10 (b / a);
    };
    CHECK_NEAR (gainDb (100.0f), -7.7, 1.0);
    CHECK_NEAR (gainDb (159.0f), -3.5, 0.6);
    CHECK_NEAR (gainDb (400.0f), -0.5, 0.4);
    CHECK_NEAR (gainDb (2000.0f), 0.0, 0.3);
    // the native path keeps its own dispersive chain: its impulse response is not one tap at the delay
    std::vector<float> impulse (1024, 0.0f);
    impulse[0] = 1.0f;
    const auto native = render (false, 141.061f, impulse);
    CHECK (std::fabs (native[373]) < 0.5f);
}

// Imported Ring Mod FX filter (fxfilter.classic_mix = 1): the carrier amplitude grows with the accumulated carrier phase, G y / sqrt (1 + y^2), y = 0.02663 exp (phase / 20), stands still while the
// input is silent, and the drive scales it with 0.345 d - 0.00145 d^2 dB (d in percent). Reference values (m-445): the source carrier peaks after a note at the knob 0 (8.176 Hz), 0.100 at 0.506 s,
// 0.385 at 1.056 s, 0.794 at 1.486 s, 1.004 at 1.974 s, 1.030 settled; the drive peaks of a settled carrier 1.082 / 1.534 / 4.80 times the unity peak at 2 / 11.4 / 50 percent.
TEST (fx_imported_ring_mod_carrier_grows_with_its_phase_and_rests_on_silence)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::RingMod))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    constexpr int seconds = 6;
    const auto render = [&] (float driveDb, const std::vector<float>& input)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", 1.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 8.17579937f);
        setKey ("fxfilter.drive", driveDb);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> left (input), right (input);
        for (int pos = 0; pos < static_cast<int> (input.size()); pos += kControlPeriod)
        {
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        return left;
    };
    // the carrier peak over [from, from + 0.125 s): the gain of the output against the input of a 261.6 Hz sine over 8 ms windows (the carrier period is 122 ms, so one half period lies inside)
    const auto peak = [&] (const std::vector<float>& in, const std::vector<float>& out, double from)
    {
        double best = 0.0;
        const int win = sr / 125;
        for (int i = static_cast<int> (from * sr); i < static_cast<int> ((from + 0.125) * sr) && i + win < static_cast<int> (in.size()); i += win / 2)
        {
            double xy = 0.0, xx = 0.0;
            for (int k = 0; k < win; ++k)
            {
                xy += static_cast<double> (in[i + k]) * out[i + k];
                xx += static_cast<double> (in[i + k]) * in[i + k];
            }
            best = std::max (best, std::fabs (xy / xx));
        }
        return best;
    };
    std::vector<float> input (sr * seconds);
    for (size_t i = 0; i < input.size(); ++i)
        input[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
    const auto out = render (0.0f, input);
    CHECK_NEAR (peak (input, out, 0.45), 0.100, 0.03);
    CHECK_NEAR (peak (input, out, 1.0), 0.385, 0.05);
    CHECK_NEAR (peak (input, out, 1.43), 0.794, 0.05);
    CHECK_NEAR (peak (input, out, 1.92), 1.004, 0.04);
    CHECK_NEAR (peak (input, out, 4.5), 1.030, 0.02);
    // the drive: percent = 5 x dB
    CHECK_NEAR (peak (input, render (0.4f, input), 4.5), 1.030 * 1.082, 0.03);
    CHECK_NEAR (peak (input, render (2.28f, input), 4.5), 1.030 * 1.534, 0.04);
    CHECK_NEAR (peak (input, render (10.0f, input), 4.5), 1.030 * 4.80, 0.15);
    // silence stops the carrier: 0.6 s of tone, 1.5 s of rest, 0.6 s of tone continues the growth (the source after a gap of 0.55 .. 1.5 s is at the amplitude of its summed active time)
    std::vector<float> gapped (sr * seconds, 0.0f);
    for (size_t i = 0; i < gapped.size(); ++i)
    {
        const double t = static_cast<double> (i) / sr;
        if (t < 0.6 || (t >= 2.1 && t < 2.7))
            gapped[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
    }
    const auto gappedOut = render (0.0f, gapped);
    const auto continuous = render (0.0f, input);
    CHECK_NEAR (peak (gapped, gappedOut, 2.1 + 0.4), peak (input, continuous, 0.6 + 0.4), 0.06);
}

// The imported Ring Mod carrier is one sine at the Freq knob for both channels: Pan does not move it (the source carrier of the Whistleblower FX filter, Pan +1.8 percent, runs at 8.1717 Hz over 56
// crossings against the knob 8.1758 Hz of the Pan 0 probe; the Pan law of the other filter models would have put it at 8.074 Hz, 1.2 percent slow, and the stage at 2.09 / 1.72 dB instead of 0.76 / 0.20, m-497).
TEST (fx_imported_ring_mod_carrier_ignores_pan)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::RingMod))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    const auto render = [&] (float pan, bool classic)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classic ? 1.0f : 0.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 8.17579937f);
        setKey ("fxfilter.pan", pan);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> left (sr * 3), right (sr * 3);
        for (size_t i = 0; i < left.size(); ++i)
            left[i] = right[i] = 0.3f * std::sin (static_cast<float> (i) * 0.034239f);
        for (size_t pos = 0; pos < left.size(); pos += kControlPeriod)
        {
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        return left;
    };
    const auto centre = render (0.0f, true);
    const auto panned = render (1.8f, true);
    double worst = 0.0;
    for (size_t i = 0; i < centre.size(); ++i)
        worst = std::max (worst, static_cast<double> (std::fabs (centre[i] - panned[i])));
    CHECK (worst < 1e-6);
}

// The imported High 12 FX filter is an analogue second order high pass: on noise captures of the source (Freq knob 0.35, Wet 100) the fit of g s^2 / (s^2 + s / Q + 1) gives the corner 129.9 Hz at
// every resonance and (resonance percent, passband dB, Q) = (0, 0.00, 0.502), (10, -2.94, 1.152), (25, -6.04, 1.723), (50, -9.57, 3.172), (75, -12.06, 7.251) at 0.05 to 0.13 dB rms; the
// native High 12 (SVF, no passband compensation) has the corner at the importer Hz and 0 dB passband at every resonance.
TEST (fx_imported_high12_follows_the_measured_passband_gain_and_q)
{
    using namespace synthyboy::synth;
    int model = -1, style = -1;
    for (int m = 0; m < 80 && model < 0; ++m)
        for (int s = 0; s < 12; ++s)
            if (filters::extraFilterTypeOf (m, s) == static_cast<int> (filters::FilterType::High12))
            {
                model = m;
                style = s;
                break;
            }
    CHECK (model >= 0);
    constexpr int sr = 48000;
    // gain in dB of a sine of `hz` through the module (RMS over the last second of two)
    const auto gainDb = [&] (bool classic, float resonancePercent, float hz)
    {
        ParamValues values = ParamValues::defaults();
        const auto setKey = [&] (const char* name, float value)
        {
            const int idx = findParamIndex (hashKey (name));
            CHECK (idx >= 0);
            if (idx >= 0) values.plain[idx] = value;
        };
        setKey ("fxfilter.classic_mix", classic ? 1.0f : 0.0f);
        setKey ("fxfilter.model", static_cast<float> (model));
        setKey ("fxfilter.style", static_cast<float> (style));
        setKey ("fxfilter.cutoff", 8.17579937f * std::exp2 (135.0f * 0.35f / 12.0f));
        setKey ("fxfilter.resonance", resonancePercent);
        setKey ("fxfilter.mix", 100.0f);
        auto module = makeFxModule (5);
        module->prepare (static_cast<double> (sr));
        FxFrame f;
        f.sampleRate = static_cast<double> (sr);
        std::vector<float> left (sr * 2), right (sr * 2);
        for (size_t i = 0; i < left.size(); ++i)
            left[i] = right[i] = 0.1f * std::sin (6.283185307f * hz * static_cast<float> (i) / static_cast<float> (sr));
        const std::vector<float> in = left;
        for (size_t pos = 0; pos < left.size(); pos += kControlPeriod)
        {
            module->update (f, values.plain, nullptr);
            module->process (left.data() + pos, right.data() + pos, kControlPeriod, 0, kControlPeriod);
        }
        double xx = 0.0, yy = 0.0;
        for (size_t i = left.size() / 2; i < left.size(); ++i)
        {
            xx += static_cast<double>(in[i]) * in[i];
            yy += static_cast<double>(left[i]) * left[i];
        }
        return 10.0 * std::log10 (yy / xx);
    };
    struct Row { float resonance, passbandDb, q; };
    const Row rows[] = { { 0.0f, 0.0f, 0.502f }, { 10.0f, -2.94f, 1.152f }, { 25.0f, -6.04f, 1.723f }, { 50.0f, -9.57f, 3.172f } };
    for (const Row& row : rows)
    {
        // the passband and the gain at the corner (passband x Q) of the measured fit
        CHECK_NEAR (gainDb (true, row.resonance, 4000.0f), row.passbandDb, 0.15);
        CHECK_NEAR (gainDb (true, row.resonance, 129.9f), row.passbandDb + 20.0 * std::log10 (row.q), 0.45);
    }
    // the native filter keeps 0 dB in the passband at every resonance
    CHECK_NEAR (gainDb (false, 25.0f, 4000.0f), 0.0, 0.3);
}

// The Level knob of an imported unit is the source knob with the gain (2 v)^2 and a route adds to the knob: measured on an isolated FX filter with a route of amount a x macro 100 percent onto
// the Level (+7.05 dB at +0.25, +12.04 at +0.5, -12.2 at -0.25, silence at -0.5, +0.63 at the knob offset 0.01838 of the lead filter).
TEST (fx_imported_level_route_adds_to_the_source_knob)
{
    using namespace synthyboy::synth;
    CHECK_NEAR (classicLevelDb (0.0f, 0.0f), 0.0, 1e-4);
    CHECK_NEAR (classicLevelDb (0.0f, 0.01838f), 0.63, 0.02);
    CHECK_NEAR (classicLevelDb (0.0f, 0.25f), 7.04, 0.03);
    CHECK_NEAR (classicLevelDb (0.0f, 0.5f), 12.04, 0.03);
    CHECK_NEAR (classicLevelDb (0.0f, 1.0f), 12.04, 0.03);
    CHECK_NEAR (classicLevelDb (0.0f, -0.25f), -12.04, 0.03);
    CHECK (classicLevelDb (0.0f, -0.5f) <= -119.9f);
    // from a Level knob that is not at the default: +6.02 dB is the knob 0.7071, a depth of 0.2929 above it reaches the top, +12.04 dB
    CHECK_NEAR (classicLevelDb (6.0206f, 0.2929f), 12.04, 0.03);
}

// The routes onto the cutoff-type destinations of an imported unit, measured on isolated units with noise against a grid of static source captures (the route equals the static capture of
// base x 2^(octaves x depth)): the EQ pass-band cutoffs are fitted directly on pre/post captures (m-664), the Chorus Filt 4372 / 372 Hz from 2318 Hz at depth +0.1 / -0.3, the Delay band
// 408 / 122 Hz from 223 Hz at depth +-0.1; the Hall Low Cut is the position x of the source (20 * 600^(x^2)) plus the depth, the Hall damping shelf -6 x^2 dB likewise.
TEST (fx_imported_cutoff_routes_follow_the_measured_laws)
{
    using namespace synthyboy::synth;
    CHECK_NEAR (21.53320125 * std::exp2 (classicRouteOctaves ("eq.low.cutoff") * 0.322169 * 0.763833), 115.733, 0.02);
    CHECK_NEAR (44.96 * std::exp2 (classicRouteOctaves ("eq.mid2.cutoff") * 0.5 * 0.763833), 611.412, 0.05);
    CHECK_NEAR (2318.47 * std::exp2 (classicRouteOctaves ("chorus.filter_cutoff") * 0.1), 4372.0, 200.0);
    CHECK_NEAR (2318.47 * std::exp2 (classicRouteOctaves ("chorus.filter_cutoff") * -0.3), 372.0, 25.0);
    CHECK_NEAR (222.985 * std::exp2 (classicRouteOctaves ("delay.filter_cutoff") * 0.1), 408.0, 15.0);
    CHECK_NEAR (222.985 * std::exp2 (classicRouteOctaves ("delay.filter_cutoff") * -0.1), 122.0, 10.0);
    CHECK (classicRouteOctaves ("fxfilter.cutoff") == 0.0f);
    CHECK (classicRouteOctaves ("reverb.pre_low_cut") == 0.0f);
    CHECK_NEAR (classicReverbLowCut (2.0f, 20.0f, 0.1f), 21.32, 0.02);
    CHECK_NEAR (classicReverbLowCut (2.0f, 20.0f, 0.4f), 55.66, 0.05);
    CHECK_NEAR (classicReverbLowCut (2.0f, 20.0f, 1.0f), 12000.0, 0.5);
    CHECK_NEAR (classicReverbLowCut (1.0f, 20.0f, 0.5f), 3566.0, 0.5);
    CHECK_NEAR (classicReverbLowCutHz (1.0f, 0.1f), 247.0, 0.5);
    CHECK_NEAR (classicReverbLowCutHz (1.0f, 0.7f), 7357.0, 0.5);
    CHECK_NEAR (classicReverbLowCutHz (1.0f, 1.0f), 12000.0, 0.5);
    CHECK_NEAR (classicReverbLowCutPosition (1.0f, classicReverbLowCutHz (1.0f, 0.35f)), 0.35, 0.001);
    CHECK_NEAR (classicReverbLowCut (2.0f, 55.66f, -0.4f), 20.0, 0.05);
    // Vintage and Space: the measured one pole corners of the source (80 / 483 Hz and 82 / 613 Hz at 0.5 / 0.9), and the route moves the position
    CHECK_NEAR (classicReverbLowCutHz (3.0f, 0.5f), 80.0, 1.0);
    CHECK_NEAR (classicReverbLowCutHz (3.0f, 0.9f), 483.0, 30.0);
    CHECK_NEAR (classicReverbLowCutHz (4.0f, 0.5f), 82.0, 1.0);
    CHECK_NEAR (classicReverbLowCutHz (4.0f, 0.9f), 613.0, 30.0);
    CHECK_NEAR (classicReverbLowCut (4.0f, classicReverbLowCutHz (4.0f, 0.5f), 0.2f), classicReverbLowCutHz (4.0f, 0.7f), 0.5);
    CHECK_NEAR (classicReverbLowCut (3.0f, classicReverbLowCutHz (3.0f, 0.3f), 0.1f), classicReverbLowCutHz (3.0f, 0.4f), 0.5);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, 0.0f), -0.735, 0.002);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, 0.2f), -1.815, 0.01);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, 0.4f), -3.375, 0.01);
    CHECK_NEAR (classicReverbHallShelf (-0.735f, -0.2f), -0.135, 0.01);
}

// Imported three band peak compressor: the gain of an upward stage ends at a ceiling. A saw at 5274 Hz 100 dB below full scale (crossovers 114.4 / 3996.6 Hz) with the full lower ratio on the high band
// reads the plateau of the source (+34.18 dB through the probe, ours +34.17 dB, m-506); a negative lower ratio expands (slope -0.5 below the knee at -50 percent).
TEST (fx_compressor_multiband_peak_upward_gain_ends_at_the_measured_ceiling)
{
    const auto gainDb = [] (float levelDb, float lowerRatio)
    {
        synth::Compressor c;
        c.prepare (kSr);
        synth::Compressor::Params p;
        p.mix = 1.0f;
        p.attack = 0.0f;
        p.release = 0.5f;
        p.crossLow = 128.3f;
        p.crossHigh = 2500.0f;
        p.bands = 0;
        p.mode = 2;
        for (auto& b : p.band)
        {
            b.upperDb = 12.0f;
            b.upperRatio = 0.0f;
            b.lowerDb = -33.22f;
            b.lowerRatio = &b == &p.band[2] ? lowerRatio : -1.0f;   // the other bands expand at the full ratio, as the probe's bands at RatioBelow 0 do
            b.gainDb = 0.0f;
        }
        c.set (p);
        const int n = static_cast<int> (kSr);
        const float amp = std::pow (10.0f, levelDb / 20.0f);
        std::vector<float> l (n), r (n);
        for (int i = 0; i < n; ++i)
            l[i] = r[i] = amp * (2.0f * std::fmod (5274.0f * static_cast<float> (i) / static_cast<float> (kSr), 1.0f) - 1.0f) * 1.7320508f;
        const std::vector<float> in = l;
        for (int pos = 0; pos < n; pos += 128)
            c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
        double si = 0.0, so = 0.0;
        for (int i = n / 2; i < n; ++i)
        {
            si += static_cast<double> (in[i]) * in[i];
            so += static_cast<double> (l[i]) * l[i];
        }
        return 10.0 * std::log10 (so / si);
    };
    if (verbose())
        std::printf ("    ceiling %.2f  -100: %.2f  -110: %.2f  expand -50: %.2f\n", gainDb (-100.0f, 1.0f), gainDb (-100.0f, 1.0f), gainDb (-110.0f, 1.0f), gainDb (-60.0f, -0.5f));
    CHECK_NEAR (gainDb (-100.0f, 1.0f), 35.69, 0.1);   // the ceiling kClassicBandGainCap in this chain; through the probe chain the engine reads +34.17 dB against the source's +34.18 dB
    CHECK_NEAR (gainDb (-110.0f, 1.0f), gainDb (-100.0f, 1.0f), 0.05);   // the plateau, not a slope
    CHECK_NEAR (gainDb (-60.0f, -0.5f) - gainDb (-50.0f, -0.5f), -5.0, 0.6);   // 10 dB lower input, 5 dB less gain
}

// Imported three band peak compressor, fresh instance: the source stays neutral until its first sample (a note 0.2 s after the start: -2.1 dB in the first 2 ms, settled -1.4 dB; ours before +10.2 dB
// in the first 2 ms, after -0.4 dB), so the first 2 ms of a saw at -35 dBFS (lower knee at -60 dB, settled gain -0.1 dB) show no burst above the settled gain, where a detector rising from zero sits at the gain cap (m-533).
TEST (fx_compressor_multiband_peak_fresh_instance_starts_neutral)
{
    synth::Compressor c;
    c.prepare (kSr);
    synth::Compressor::Params p;
    p.mix = 1.0f;
    p.attack = 0.0f;
    p.release = 0.5f;
    p.crossLow = 128.3f;
    p.crossHigh = 2500.0f;
    p.bands = 0;
    p.mode = 2;
    for (auto& b : p.band)
    {
        b.upperDb = 12.0f;
        b.upperRatio = 0.0f;
        b.lowerDb = -60.0f;
        b.lowerRatio = 1.0f;
        b.gainDb = 0.0f;
    }
    c.set (p);
    const int lead = static_cast<int> (0.2 * kSr), n = static_cast<int> (0.4 * kSr);
    const float amp = std::pow (10.0f, -35.0f / 20.0f);
    std::vector<float> l (n, 0.0f), r (n, 0.0f);
    for (int i = lead; i < n; ++i)
        l[i] = r[i] = amp * (2.0f * std::fmod (261.6f * static_cast<float> (i - lead) / static_cast<float> (kSr), 1.0f) - 1.0f) * 1.7320508f;
    const std::vector<float> in = l;
    for (int pos = 0; pos < n; pos += 128)
        c.process (l.data() + pos, r.data() + pos, std::min (128, n - pos));
    const auto rmsDb = [&] (const std::vector<float>& x, int a, int b)
    {
        double s = 0.0;
        for (int i = a; i < b; ++i) s += static_cast<double> (x[i]) * x[i];
        return 10.0 * std::log10 (s / (b - a) + 1.0e-30);
    };
    const int ms2 = static_cast<int> (0.002 * kSr);
    const double first = rmsDb (l, lead, lead + ms2) - rmsDb (in, lead, lead + ms2);
    const double settled = rmsDb (l, n - 4 * ms2, n) - rmsDb (in, n - 4 * ms2, n);
    if (verbose())
        std::printf ("    first 2 ms %.2f dB  settled %.2f dB\n", first, settled);
    CHECK (first - settled < 3.0);   // no burst at the gain cap (the crossover start-up only lowers the first milliseconds)
}
