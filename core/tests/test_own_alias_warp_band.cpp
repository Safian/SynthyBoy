// SynthyBoy - own engine tests: the band limit of the table read under the warps of the 4x form (T-020, the item O5 of the oscillator anti-aliasing plan). The 4x form reads
// the wavetable level that keeps every harmonic below 3.2 times the host rate. The stream runs at 4 times the host rate, so its Nyquist is 2.0: the harmonics between 2.0 and
// 3.2 fold to 0.8 .. 2.0 inside the stream. Read through a phase warp that is harmless (the decimator removes everything from 0.5 up). A warp that acts on the table sample
// (Quantize and the Dist family) is a nonlinearity after the read: it mixes the folded harmonics with the true ones, and some of the products land in the audible band. The
// hypothesis of the plan: a band limit of 2.0 (nothing folds before the nonlinearity) lowers the alias level of those warps. This file measures it: WARP-BAND lines, the alias
// level and the level of the harmonics of every such warp, and of the phase warps with jumps for comparison, at 3.2 and at 2.0.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "alias_measure.h"
#include "osc/wavetable_bank.h"
#include "osc/wt_osc.h"
#include "synthyboy/aa_switch.h"
#include "test_runner.h"

using namespace synthyboy;
using namespace synthyboy::own;

namespace
{
constexpr double kFs = 44100.0;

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

/** A held note of one voice in the exact 4x form. `factor`: the band limit of the table read as a factor of the host rate (0: the product's). */
std::vector<float> renderNote (const Wavetable& wt, double semis, int warpType, float amount, double factor, size_t total)
{
    WtOsc osc;
    osc.prepareMorph();
    osc.setBandLimitFactorForTest (factor);
    Rng rng;
    osc.start (0.0f, 0.0f, rng);
    OscTick t;
    t.wt = &wt;
    t.semis = static_cast<float> (semis);
    t.voices = 1;
    t.level = 1.0f;
    t.warp[0] = warpType;
    t.warpAmount[0] = amount;
    t.active = true;
    t.jump = true;
    std::vector<float> outL (total, 0.0f), outR (total, 0.0f);
    for (size_t pos = 0; pos < total; pos += kControlPeriod)
    {
        osc.update (t, kFs, rng);
        osc.render (0, kControlPeriod, outL.data() + pos, outR.data() + pos, nullptr, kFs);
        t.jump = false;
    }
    return outL;
}

struct Warp { int type; const char* name; };
const Warp kSampleDomain[] = { { kWarpQuantize, "Quantize" }, { kWarpDistTube, "Tube" }, { kWarpDistSoftClip, "Soft Clip" }, { kWarpDistHardClip, "Hard Clip" }, { kWarpDistDiode1, "Diode 1" },
                               { kWarpDistDiode2, "Diode 2" }, { kWarpDistLinearFold, "Linear Fold" }, { kWarpDistSineFold, "Sine Fold" }, { kWarpDistZeroSquare, "Zero Square" },
                               { kWarpDistAsym, "Asym" }, { kWarpDistRectify, "Rectify" }, { kWarpDistSineShaper, "Sine Shaper" }, { kWarpDistStomp, "Stomp" }, { kWarpDistTape, "Tape" },
                               { kWarpDistSoftSat, "Soft Sat" } };
const Warp kPhaseJump[] = { { kWarpSync, "Sync" }, { kWarpSyncVar, "Sync Var" }, { kWarpFlip, "Flip" }, { kWarpMirror, "Mirror" }, { kWarpPulse, "Pulse" } };
// the notes: every third semitone from 36 to 108, so that every position of the pitch inside a table level's octave is met (the level, and with it the highest harmonic
// read, changes with the pitch in steps)
constexpr int kFirstNote = 36, kLastNote = 108, kNoteStep = 3;
constexpr size_t kN = 65536, kSkip = 8192;

struct Summary
{
    double meanA = 0.0, meanB = 0.0;     // the mean alias level over the notes, dB
    double best = 0.0, worst = -300.0;   // the largest fall and the largest rise of the alias level of a note, dB (B - A)
    int bestNote = 0, worstNote = 0;
    double harm = 0.0;                   // the largest change of the level of the harmonics, dB (and its note)
    int harmNote = 0;
    int notes = 0, lower = 0, moved = 0; // notes measured; with a lower alias level at B; with another render at B
};

Summary sweep (const Wavetable& wt, const Warp& w, float amount, double factorA, double factorB)
{
    Summary s;
    for (int note = kFirstNote; note <= kLastNote; note += kNoteStep)
    {
        const double f0 = 440.0 * std::exp2 ((note - 69.0) / 12.0);
        const std::vector<float> a = renderNote (wt, note, w.type, amount, factorA, kN + kSkip), b = renderNote (wt, note, w.type, amount, factorB, kN + kSkip);
        const aliasm::Result ra = aliasm::measure (a.data() + kSkip, kN, f0, kFs), rb = aliasm::measure (b.data() + kSkip, kN, f0, kFs);
        const double d = rb.aliasDb - ra.aliasDb;
        s.meanA += ra.aliasDb;
        s.meanB += rb.aliasDb;
        if (d < s.best)
            s.best = d, s.bestNote = note;
        if (d > s.worst)
            s.worst = d, s.worstNote = note;
        if (std::fabs (rb.harmDb - ra.harmDb) > s.harm)
            s.harm = std::fabs (rb.harmDb - ra.harmDb), s.harmNote = note;
        ++s.notes;
        s.lower += d < -0.05 ? 1 : 0; // (0.05 dB: only to count; nothing is decided by it)
        s.moved += a != b ? 1 : 0;
    }
    s.meanA /= s.notes;
    s.meanB /= s.notes;
    return s;
}
} // namespace

// The measurement (2026-12-04, before any change of the product: the product reads at 3.2 for every warp). One line per warp and amount; the checks only pin that the hook
// at 3.2 is the product, so that the lines are the product's numbers.
TEST (own_alias_warp_band_limit_3_2_against_2_0_at_4x)
{
    const Wavetable wt = makeSawTable();
    // the hook at 3.2 and the product give the same samples
    for (const int type : { kWarpDistHardClip, kWarpSync, kWarpQuantize })
        CHECK (renderNote (wt, 81.0, type, 0.5f, 0.0, 4096) == renderNote (wt, 81.0, type, 0.5f, 3.2, 4096));
    double sumMean = 0.0, sumBest = 0.0;
    int rows = 0;
    for (const float amount : { 0.5f, 0.9f })
    {
        for (const Warp& w : kSampleDomain)
        {
            const Summary s = sweep (wt, w, amount, 3.2, 2.0);
            std::printf ("WARP-BAND sample domain %-12s %2.0f %%: alias mean of %d notes %7.2f dB at 3.2, %7.2f dB at 2.0 (%+.2f); per note from %+.2f (note %d) to %+.2f (note %d); lower at %d, "
                         "another render at %d; harmonics within %.3f dB (note %d)\n", w.name, 100.0 * static_cast<double> (amount), s.notes, s.meanA, s.meanB, s.meanB - s.meanA, s.best, s.bestNote,
                         s.worst, s.worstNote, s.lower, s.moved, s.harm, s.harmNote);
            sumMean += s.meanB - s.meanA;
            sumBest += s.best;
            ++rows;
        }
        for (const Warp& w : kPhaseJump)
        {
            const Summary s = sweep (wt, w, amount, 3.2, 2.0);
            std::printf ("WARP-BAND phase warp    %-12s %2.0f %%: alias mean of %d notes %7.2f dB at 3.2, %7.2f dB at 2.0 (%+.2f); per note from %+.2f (note %d) to %+.2f (note %d); lower at %d, "
                         "another render at %d; harmonics within %.3f dB (note %d)\n", w.name, 100.0 * static_cast<double> (amount), s.notes, s.meanA, s.meanB, s.meanB - s.meanA, s.best, s.bestNote,
                         s.worst, s.worstNote, s.lower, s.moved, s.harm, s.harmNote);
        }
    }
    std::printf ("WARP-BAND the %d sample domain rows: mean change of the mean alias level %+.2f dB, mean of the best note %+.2f dB\n", rows, sumMean / rows, sumBest / rows);
}
