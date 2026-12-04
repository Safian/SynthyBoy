// SynthyBoy - own engine tests: the exact 4x decimator of the wavetable oscillator in two stages (WtOsc::kPre, the half band of 19 taps from 4x to 2x, then WtOsc::kPost, 64 taps
// from 2x to the output rate; T-019) against the one stage filter of 128 taps it replaced (the frozen core/tests/ref/wt_decimator_before.h; the product still runs that filter in
// the 4x form of the Math economy group). Not bit identical by nature (other coefficients): the tests state the difference as numbers (response, alias level and sample difference
// of renders) and pin them at the measured values.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "alias_measure.h"
#include "osc/wavetable_bank.h"
#include "osc/wt_osc.h"
#include "ref/wt_decimator_before.h"
#include "test_runner.h"

using namespace synthyboy;
using namespace synthyboy::own;

namespace
{
constexpr double kFs = 44100.0;
constexpr double kTwoPi = 6.283185307179586;

/** |H| of the taps h at f cycles per sample. */
double magnitude (const std::vector<double>& h, double f)
{
    std::complex<double> sum (0.0, 0.0);
    for (size_t i = 0; i < h.size(); ++i)
        sum += h[i] * std::polar (1.0, -kTwoPi * f * static_cast<double> (i));
    return std::abs (sum);
}

/** The impulse response of the two stages at the 4x rate: the half band convolved with the second stage's taps spaced two samples apart. */
std::vector<double> twoStageResponse()
{
    std::vector<double> pre (WtOsc::kPreTaps, 0.0);
    for (int e = 0; e < WtOsc::kPreNonZero; ++e)
        pre[static_cast<size_t> (WtOsc::kPreOffset[e])] = static_cast<double> (WtOsc::kPre.c[e]);
    std::vector<double> h (static_cast<size_t> (WtOsc::kPreTaps + 2 * (WtOsc::kPostTaps - 1)), 0.0);
    for (int a = 0; a < WtOsc::kPreTaps; ++a)
        for (int b = 0; b < WtOsc::kPostTaps; ++b)
            h[static_cast<size_t> (a + 2 * b)] += pre[static_cast<size_t> (a)] * static_cast<double> (WtOsc::kPost.c[b]);
    return h;
}

Wavetable makeSawTable()
{
    std::vector<std::vector<float>> cc (1, std::vector<float> (Wavetable::kCycle / 2 + 1, 0.0f));
    std::vector<std::vector<float>> ss = cc;
    for (int h = 1; h < Wavetable::kHarmonics; ++h)
        ss[0][static_cast<size_t> (h)] = 1.0f / static_cast<float> (h);
    Wavetable wt;
    wt.build (cc, ss, true);
    return wt;
}

/** A held note of one voice at 4x. `oneStage`: the Math economy form (the filter of 128 taps; for the warps used here the Math group changes nothing else, see the test).
    `advance4x`: the start phase is moved on by that many samples of the 4x signal (the output is then the same signal earlier in time). */
std::vector<float> renderNote (const Wavetable& wt, int note, int warpType, float amount, bool oneStage, double advance4x, size_t total)
{
    WtOsc osc;
    osc.prepareMorph();
    Rng rng;
    osc.start (0.0f, 0.0f, rng);
    OscTick t;
    t.wt = &wt;
    t.semis = static_cast<float> (note);
    t.voices = 1;
    t.level = 1.0f;
    t.warp[0] = warpType;
    t.warpAmount[0] = amount;
    t.active = true;
    t.fastMath = oneStage;
    t.jump = true;
    std::vector<float> outL (total, 0.0f), outR (total, 0.0f);
    for (size_t pos = 0; pos < total; pos += kControlPeriod)
    {
        osc.update (t, kFs, rng);
        if (pos == 0 && advance4x != 0.0)
        {
            // the increment of a sample of the 4x signal as render () makes it from the voice's increment (update (): float (f / rate))
            const double f = 440.0 * std::exp2 ((static_cast<double> (t.semis) - 69.0) / 12.0);
            const float inc = static_cast<float> (f / kFs);
            const uint32_t incO = static_cast<uint32_t> (inc * (4294967296.0f / 4.0f));
            uint32_t ph[WtOsc::kMaxVoices];
            osc.getPhases (ph);
            ph[0] += static_cast<uint32_t> (static_cast<double> (incO) * advance4x);
            osc.setPhases (ph);
        }
        osc.render (0, kControlPeriod, outL.data() + pos, outR.data() + pos, nullptr, kFs);
        t.jump = false;
    }
    return outL;
}
} // namespace

// The response of the two stages against the one stage filter, from the taps (double sums over a grid of 8001 frequencies from 0 to the Nyquist of the 4x signal, the output
// rate taken as 44.1 kHz for the readings in Hz). Printed as DECIM-RESPONSE lines; the checks pin the measured values (2026-12-04) with the margins written next to them.
TEST (own_alias_decimator_two_stage_response_against_the_one_stage_filter)
{
    std::vector<double> one (decref::kTaps);
    for (int i = 0; i < decref::kTaps; ++i)
        one[static_cast<size_t> (i)] = static_cast<double> (decref::kDecimator4.c[i]);
    const std::vector<double> two = twoStageResponse();
    CHECK_EQ (static_cast<int> (two.size()), 145);
    // linear phase: symmetric about its centre, 72 samples of the 4x signal behind the newest one (the one stage filter: 63.5)
    double asym = 0.0;
    for (size_t i = 0; i < two.size(); ++i)
        asym = std::max (asym, std::fabs (two[i] - two[two.size() - 1 - i]));
    CHECK (asym < 1.0e-9);
    CHECK_EQ ((static_cast<int> (two.size()) - 1) / 2 % 4, 0);

    constexpr int kGrid = 8000;
    double passDev = 0.0, passRipOne = 0.0, passRipTwo = 0.0, stopOne = 0.0, stopTwo = 0.0, worstLin = 0.0, worstLinHz = 0.0;
    for (int g = 0; g <= kGrid; ++g)
    {
        const double f = 0.5 * g / kGrid, hz = f * 4.0 * kFs;
        const double a = magnitude (one, f), b = magnitude (two, f);
        if (hz <= 15000.0)
        {
            passDev = std::max (passDev, std::fabs (20.0 * std::log10 (b / a)));
            passRipOne = std::max (passRipOne, std::fabs (20.0 * std::log10 (a)));
            passRipTwo = std::max (passRipTwo, std::fabs (20.0 * std::log10 (b)));
        }
        if (hz >= 0.5 * kFs) // everything from the Nyquist of the output rate up folds into the output band
        {
            stopOne = std::max (stopOne, a);
            stopTwo = std::max (stopTwo, b);
        }
        if (std::fabs (b - a) > worstLin)
        {
            worstLin = std::fabs (b - a);
            worstLinHz = hz;
        }
    }
    const auto db = [] (double x) { return 20.0 * std::log10 (std::max (x, 1.0e-12)); };
    const auto at = [&] (const std::vector<double>& h, double hz) { return db (magnitude (h, hz / (4.0 * kFs))); };
    std::printf ("DECIM-RESPONSE one stage (128 taps): ripple to 15 kHz %.4f dB; 16 kHz %+.3f, 18 kHz %+.3f, 20 kHz %+.3f dB; largest gain from 22.05 kHz up %.2f dB; DC %.9f\n", passRipOne, at (one, 16000.0),
                 at (one, 18000.0), at (one, 20000.0), db (stopOne), magnitude (one, 0.0));
    std::printf ("DECIM-RESPONSE two stages (19 + 64 taps): ripple to 15 kHz %.4f dB; 16 kHz %+.3f, 18 kHz %+.3f, 20 kHz %+.3f dB; largest gain from 22.05 kHz up %.2f dB; DC %.9f\n", passRipTwo, at (two, 16000.0),
                 at (two, 18000.0), at (two, 20000.0), db (stopTwo), magnitude (two, 0.0));
    std::printf ("DECIM-RESPONSE difference: to 15 kHz at most %.5f dB; largest difference of the two gains (linear) %.5f at %.0f Hz\n", passDev, worstLin, worstLinHz);
    // measured: ripple 0.0014 (one stage) / 0.0016 dB (two stages), difference of the two at most 0.0016 dB (the pins: twice the measured values, rounded up)
    CHECK (passRipTwo < 0.004);
    CHECK (passDev < 0.004);
    // measured: -76.38 dB (one stage), -75.84 dB (two stages): 0.54 dB less attenuation at the worst frequency of each; pin: 1 dB
    CHECK (db (stopTwo) < db (stopOne) + 1.0);
    // measured: 0.00201 (at 19.8 kHz, inside the transition band, where both gains are near -18 dB); pin 0.0025
    CHECK (worstLin < 0.0025);
    CHECK (std::fabs (magnitude (two, 0.0) - 1.0) < 1.0e-6);
}

// Renders of a held saw note at 4x through the two stage decimator and through the one stage filter of 128 taps (the Math economy form of the oscillator, which for these warps
// differs from the exact form in the decimator only: no sine, cosine or tanh in their phase maps or kernels). The two stage render starts 6.5 samples of the 4x signal later
// in phase: its centre lies 72 samples behind the newest sample an output reads, which is the fourth of the output's four; the one stage filter's centre lies 63.5 behind
// its newest sample, which is the second of the four (17.25 against 15.625 output samples behind the oscillator's phase). So the two outputs are the same signal at the
// same time and are compared sample by sample (measured 2026-12-04: the difference is smallest at 6.5 and grows the same way on both sides, scanned from 5.5 to 7.5). The
// half sample of the 4x signal in that shift cannot be taken out: the two forms sample the warped wave at grid points half a 4x sample apart, so the folding products of
// the 4x sampling itself (and the residues of the ADAA / BLEP corrections) come out with another phase. That, not the filter, is what the sample difference shows: it is
// largest where the alias level is highest (Linear Fold, note 108: alias -28.0 dB, difference power -23.1 dB), while the filters' own gains differ by 0.002 at most (the
// response test above). The numbers that compare the two filters are the alias level and the level of the harmonics. Printed as DECIM-RENDER lines; the checks pin the
// measured values.
TEST (own_alias_decimator_renders_against_the_one_stage_filter)
{
    const Wavetable wt = makeSawTable();
    struct Case { int type; float amount; const char* name; };
    const Case cases[] = { { kWarpSync, 0.35f, "Sync 35 %" }, { kWarpQuantize, 0.5f, "Quantize 50 %" }, { kWarpDistHardClip, 0.5f, "Hard Clip 50 %" }, { kWarpDistLinearFold, 0.5f, "Linear Fold 50 %" },
                           { kWarpDistZeroSquare, 0.5f, "Zero Square 50 %" }, { kWarpMirror, 0.8f, "Mirror 80 %" }, { kWarpFlip, 0.5f, "Flip 50 %" }, { kWarpPulse, 0.5f, "Pulse 50 %" } };
    constexpr size_t kN = 65536, kSkip = 4096;
    double worstDiff = 0.0, worstRelDb = -300.0, worstAlias = -300.0, worstHarm = 0.0;
    for (const Case& c : cases)
        for (const int note : { 36, 60, 84, 96, 108 })
        {
            const std::vector<float> one = renderNote (wt, note, c.type, c.amount, true, 0.0, kN + kSkip);
            const std::vector<float> two = renderNote (wt, note, c.type, c.amount, false, 6.5, kN + kSkip);
            double maxDiff = 0.0, sumDiff = 0.0, sumRef = 0.0, peak = 0.0;
            for (size_t i = kSkip; i < kSkip + kN; ++i)
            {
                const double d = static_cast<double> (two[i]) - static_cast<double> (one[i]);
                maxDiff = std::max (maxDiff, std::fabs (d));
                sumDiff += d * d;
                sumRef += static_cast<double> (one[i]) * static_cast<double> (one[i]);
                peak = std::max (peak, std::fabs (static_cast<double> (one[i])));
            }
            const double f0 = 440.0 * std::exp2 ((static_cast<double> (note) - 69.0) / 12.0);
            const aliasm::Result a = aliasm::measure (one.data() + kSkip, kN, f0, kFs), b = aliasm::measure (two.data() + kSkip, kN, f0, kFs);
            const double relDb = 10.0 * std::log10 (std::max (sumDiff, 1.0e-300) / std::max (sumRef, 1.0e-300));
            std::printf ("DECIM-RENDER %-17s note %3d: alias one stage %7.2f dB, two stages %7.2f dB (%+.2f); harmonics %+.3f dB; largest sample difference %.3g (peak %.3f), difference power %.1f dB re the signal\n",
                         c.name, note, a.aliasDb, b.aliasDb, b.aliasDb - a.aliasDb, b.harmDb - a.harmDb, maxDiff, peak, relDb);
            worstDiff = std::max (worstDiff, maxDiff / std::max (peak, 1.0e-30));
            worstRelDb = std::max (worstRelDb, relDb);
            worstAlias = std::max (worstAlias, b.aliasDb - a.aliasDb);
            worstHarm = std::max (worstHarm, std::fabs (b.harmDb - a.harmDb));
        }
    std::printf ("DECIM-RENDER worst of %d renders: sample difference %.3g of the peak, difference power %.1f dB re the signal, alias level %+.2f dB, harmonic level %.4f dB\n",
                 static_cast<int> (sizeof (cases) / sizeof (cases[0])) * 5, worstDiff, worstRelDb, worstAlias, worstHarm);
    // measured over the 40 renders: the level of the harmonics moves by 0.0059 dB at most (note 108, where harmonics lie in the transition band); pin 0.01 dB
    CHECK (worstHarm < 0.01);
    // measured: the alias level rises by 0.01 dB at most (it falls by up to 7.8 dB at note 36, where the one stage filter's products sit at its stopband level); pin 0.05 dB
    CHECK (worstAlias < 0.05);
    // measured: the largest sample difference is 0.143 of the peak and the difference power -23.1 dB re the signal (both Linear Fold at note 108, see above); pins: 0.2, -20 dB
    CHECK (worstDiff < 0.2);
    CHECK (worstRelDb < -20.0);
}
