// SynthyBoy - core: the settings of the arpeggiator / step sequencer and the adoption of an imported arpeggiator.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/sequencer.h"

#include "synthyboy/params.h"
#include "synthyboy/state.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace synthyboy
{
namespace
{
struct Indices
{
    int on, engine, mode, motion, hold, sync, start, rate, note, gate, chance, range, shift, transpose, keyLow, keyHigh, steps, retrig, beatRetrig, stepAction, wrap, fold, foldKey, velRamp, velTime, velTarget;
};

const Indices& indices() noexcept
{
    static const auto at = [] (const char* key) { return findParamIndex (hashKey (key)); };
    static const Indices ix { at ("seq.on"), at ("seq.engine"), at ("seq.mode"), at ("seq.motion"), at ("seq.hold"), at ("seq.sync"), at ("seq.start"),
                              at ("seq.rate"), at ("seq.rate_beat"), at ("seq.gate"), at ("seq.chance"), at ("seq.range"), at ("seq.shift"),
                              at ("seq.transpose"), at ("seq.key_low"), at ("seq.key_high"), at ("seq.steps"), at ("seq.retrig"),
                              at ("seq.beat_retrig"), at ("seq.step_action"), at ("seq.wrap"), at ("seq.fold"), at ("seq.fold_key"), at ("seq.vel_ramp"),
                              at ("seq.vel_time"), at ("seq.vel_target") };
    return ix;
}
} // namespace

/** The rate knob without the beat, 0 .. 1: the step takes 1000 ms at the left end and 100 ms in the middle, both halves follow a square. */
static double hzOfRateKnob (double knob) noexcept
{
    const double r = std::clamp (knob, 0.0, 1.0), left = 1.0 - 2.0 * r, right = 2.0 - 2.0 * r;
    return 1000.0 / std::max (0.01, r < 0.5 ? 100.0 + 900.0 * left * left : 100.0 * right * right);
}

static double rateKnobOfHz (double hz) noexcept
{
    const double ms = std::clamp (1000.0 / std::max (0.001, hz), 0.0, 1000.0);
    return ms > 100.0 ? 0.5 - 0.5 * std::sqrt ((ms - 100.0) / 900.0) : 1.0 - 0.5 * std::sqrt (ms / 100.0);
}

const int* seq::modulatedParams() noexcept
{
    const Indices& ix = indices();
    static const int list[kNumModulated] = { ix.rate, ix.note, ix.gate, ix.chance, ix.range, ix.shift, ix.transpose, ix.wrap, ix.foldKey, ix.velTarget };
    return list;
}

seq::Config seq::configOf (const float* plain, const float* modulation) noexcept
{
    const Indices& ix = indices();
    const auto whole = [plain] (int i) { return static_cast<int> (std::lround (plain[i])); };
    Config c;
    c.on = plain[ix.on] >= 0.5f;
    c.hold = plain[ix.hold] >= 0.5f;
    c.engine = whole (ix.engine);
    c.mode = whole (ix.mode);
    c.motion = whole (ix.motion);
    c.sync = plain[ix.sync] >= 0.5f;
    c.start = whole (ix.start);
    c.note = whole (ix.note);
    c.rateHz = plain[ix.rate];
    c.gate = plain[ix.gate];
    c.chance = plain[ix.chance];
    c.range = whole (ix.range);
    c.shift = whole (ix.shift);
    c.transpose = whole (ix.transpose);
    c.keyLow = whole (ix.keyLow);
    c.keyHigh = whole (ix.keyHigh);
    c.steps = std::clamp (whole (ix.steps), 1, kMaxSequencerSteps);
    c.retrig = plain[ix.retrig] >= 0.5f;
    c.beatRetrig = kBeatRetrigs[std::clamp (whole (ix.beatRetrig), 0, static_cast<int> (std::size (kBeatRetrigs)) - 1)];
    c.chordSteps = plain[ix.stepAction] >= 0.5f;
    c.wrap = whole (ix.wrap);
    c.fold = plain[ix.fold] >= 0.5f;
    c.foldKey = whole (ix.foldKey);
    c.velRamp = plain[ix.velRamp] >= 0.5f;
    c.velRetrig = plain[ix.velRamp] >= 1.5f;
    c.velSeconds = plain[ix.velTime] * 0.001f;
    c.velTarget = plain[ix.velTarget];
    if (modulation == nullptr)
        return c;
    const auto held = [] (int i, float v) { return std::clamp (v, paramTable()[i].min, paramTable()[i].max); };
    // a whole number under modulation: its range is cut into equal parts, one for each value (measured on RANGE: 9 parts for 0 .. 8)
    const auto part = [plain] (int i, float d)
    {
        const ParamInfo& p = paramTable()[i];
        const float width = p.max - p.min;
        return static_cast<int> (std::clamp (p.min + std::floor ((plain[i] - p.min + d) * (width + 1.0f) / width), p.min, p.max));
    };
    const float* d = modulation;
    if (d[0] != 0.0f)   // the law gives octaves of the whole range: the share of it moves the rate knob
        c.rateHz = held (ix.rate, static_cast<float> (hzOfRateKnob (rateKnobOfHz (c.rateHz) + d[0] / std::log2 (paramTable()[ix.rate].max / paramTable()[ix.rate].min))));
    if (d[1] != 0.0f)   // the full depth is nine divisions, counted from the middle of the one that is set; a dotted or triplet rate stays one
        c.note = noteOf (divisionOf (c.note) + static_cast<int> (std::lround (d[1] * static_cast<float> (kNumDivisions - 1) / static_cast<float> (kNumNotes - 1))), feelOf (c.note));
    if (d[2] != 0.0f) c.gate = held (ix.gate, c.gate + 100.0f * d[2]);
    if (d[3] != 0.0f) c.chance = held (ix.chance, c.chance + 100.0f * d[3]);
    if (d[4] != 0.0f) c.range = part (ix.range, d[4]);
    if (d[5] != 0.0f) c.shift = part (ix.shift, d[5]);
    if (d[6] != 0.0f) c.transpose = part (ix.transpose, d[6]);
    if (d[7] != 0.0f) c.wrap = part (ix.wrap, d[7]);
    if (d[8] != 0.0f) c.foldKey = part (ix.foldKey, d[8]);
    if (d[9] != 0.0f) c.velTarget = held (ix.velTarget, c.velTarget + d[9]);
    return c;
}

/** The speed of an imported pattern at its rate knob: 1 around the middle, twice or half as fast for every further fourteenth of the knob. 2 to the power of this. */
static int importedPatternSpeed (float rate) noexcept
{
    return static_cast<int> (std::floor (14.0 * std::clamp (static_cast<double> (rate), 0.0, 1.0) + 0.16)) - 7;
}

/** Can a pattern of `loop` beats be written in steps of `step` beats without an offset? */
static bool onGrid (const std::vector<ContentClipNote>& notes, double loop, double step) noexcept
{
    const auto whole = [step] (double beat) { return std::abs (beat / step - std::round (beat / step)) < 1.0e-3; };
    return whole (loop) && loop / step <= kMaxSequencerSteps + 1.0e-3
        && std::all_of (notes.begin(), notes.end(), [&] (const ContentClipNote& n) { return static_cast<double> (n.beat) >= loop || whole (static_cast<double> (n.beat)); });
}

bool adoptImportedArp (StateContent& content, ParamValues& values)
{
    const ContentArp a = content.arp;
    content.arp = ContentArp {};
    if (! a.enabled && a.pattern.empty())
        return false;
    const Indices& ix = indices();
    const auto put = [&values] (int index, double v) { values.plain[index] = constrainValue (paramTable()[index], static_cast<float> (v)); };
    const bool pattern = a.mode == static_cast<int> (ContentArpMode::pattern) && ! a.pattern.empty();
    put (ix.on, a.enabled ? 1.0 : 0.0);
    put (ix.engine, seq::kArp);
    put (ix.mode, pattern || a.mode != static_cast<int> (ContentArpMode::pattern) ? a.mode : 0);
    put (ix.motion, seq::kForward);
    put (ix.hold, 0.0);
    put (ix.start, ! a.launchRetrig ? seq::kStartSong : pattern && a.noteRetrig ? seq::kStartKey : seq::kStartGrid);
    put (ix.retrig, a.noteRetrig && ! a.firstNoteRetrig ? 1.0 : 0.0);
    put (ix.rate, hzOfRateKnob (a.rate));
    put (ix.gate, a.gatePercent);
    put (ix.chance, a.chancePercent);
    put (ix.range, a.transposeRange);
    put (ix.shift, pattern ? a.wrapTranspose : a.transposeShift);
    put (ix.transpose, a.transpose);
    put (ix.keyLow, a.keyZoneMin);
    put (ix.keyHigh, a.keyZoneMax);
    put (ix.wrap, a.wrapRange);
    put (ix.fold, a.wrapPhantom ? 1.0 : 0.0);
    put (ix.foldKey, a.wrapPhantomNote);
    put (ix.stepAction, a.stepChord ? 1.0 : 0.0);
    put (ix.velRamp, ! a.velocityDecay ? 0.0 : a.velocityRetrig ? 2.0 : 1.0);
    put (ix.velTime, 1000.0 * static_cast<double> (a.velocityDecaySeconds));
    put (ix.velTarget, a.velocityTarget);
    int beatRetrig = 0;
    for (int i = 1; i < static_cast<int> (std::size (seq::kBeatRetrigs)); ++i)
        if (a.beatRetrigBeats > 0.0f && (beatRetrig == 0 || std::abs (seq::kBeatRetrigs[i] - a.beatRetrigBeats) < std::abs (seq::kBeatRetrigs[beatRetrig] - a.beatRetrigBeats)))
            beatRetrig = i;
    put (ix.beatRetrig, beatRetrig);

    if (! pattern)
    {
        const int k = std::clamp (static_cast<int> (std::lround (9.0 * static_cast<double> (a.rate) + 0.5)), 0, seq::kNumDivisions - 1);
        put (ix.sync, a.beatSync ? 1.0 : 0.0);
        put (ix.note, a.dotted ? seq::noteOf (k + 1, seq::kDotted) : seq::noteOf (k, seq::kStraight));   // the import counts a dotted step as 3/4 of the longer division
        return true;
    }

    // The import places its notes freely in beats of the pattern. The steps are 1/16 of the pattern, or as much finer as every note needs to lie on one; what lies on none keeps its offset.
    const double loop = a.regionEndBeats > 0.0f ? std::max (0.03125, static_cast<double> (a.regionEndBeats)) : 4.0;
    const int speed = a.beatSync ? importedPatternSpeed (a.rate) : 0;
    const int coarsest = std::clamp (5 + speed, 0, seq::kNumDivisions - 1);
    const auto stepAt = [speed] (int division) { return 0.25 * std::exp2 (5 + speed - division); };   // in beats of the pattern
    int division = coarsest;
    while (division < seq::kNumDivisions && ! onGrid (a.pattern, loop, stepAt (division)))
        ++division;
    if (division == seq::kNumDivisions)
    {
        division = coarsest;
        if (! a.beatSync)
        {
            while (division > 0 && ! onGrid (a.pattern, loop, stepAt (division)))
                --division;
            if (! onGrid (a.pattern, loop, stepAt (division)))
            {
                division = coarsest;
                while (division > 0 && loop / stepAt (division) > kMaxSequencerSteps + 1.0e-3)
                    --division;
            }
        }
    }
    const double step = stepAt (division);
    const int steps = std::clamp (static_cast<int> (std::ceil (loop / step - 1.0e-3)), 1, kMaxSequencerSteps);
    put (ix.sync, a.beatSync ? 1.0 : 0.0);
    if (! a.beatSync)
        put (ix.rate, hzOfRateKnob (a.rate) * (0.25 / step));
    put (ix.note, seq::noteOf (division, seq::kStraight));
    put (ix.steps, steps);
    std::vector<ContentStepNote> out;
    for (const auto& n : a.pattern)
    {
        const double at = static_cast<double> (n.beat) / step;
        ContentStepNote s;
        s.step = static_cast<int> (std::floor (at + 1.0e-3));
        if (n.note == kArpStrumNote || static_cast<double> (n.beat) >= loop || s.step >= steps || static_cast<int> (out.size()) >= kMaxStepNotes)
            continue;
        s.offset = at - s.step > 1.0e-3 ? static_cast<float> (at - s.step) : 0.0f;
        s.note = seq::chordNote (std::clamp (n.note, -127, 127));
        s.velocity = n.velocity;
        s.length = std::clamp (static_cast<float> (static_cast<double> (n.length) / step), 0.001f, kMaxStepLength);
        s.chance = n.chance;
        s.random = n.random;
        for (const auto& strum : a.pattern)   // a strum note spreads the notes that begin while it lasts
            if (strum.note == kArpStrumNote && strum.strum != 0 && n.beat > strum.beat - 1.0e-4f && n.beat < strum.beat + strum.length - 1.0e-4f)
            {
                s.strum = std::clamp (static_cast<float> (0.25 * strum.velocity * strum.length / step), 0.0f, kMaxStepLength) * (strum.strum > 0 ? 1.0f : -1.0f);
                s.strumRandom = strum.random;
            }
        out.push_back (s);
    }
    std::stable_sort (out.begin(), out.end(), [] (const ContentStepNote& x, const ContentStepNote& y) { return x.step < y.step; });
    content.arpSteps = std::move (out);
    return true;
}
} // namespace synthyboy
