// SynthyBoy - the edits of a step pattern (content.arp_steps / .seq_steps): pure functions over the notes, which stay sorted by step.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "synthyboy/content_state.h"
#include "synthyboy/sequencer.h"

namespace synthyboy_mpc::ui::steps
{
using Note = synthyboy::ContentStepNote;
using Pattern = std::vector<Note>;

/** The notes of `step`: [first, last). */
inline std::pair<int, int> notesOf (const Pattern& p, int step) noexcept
{
    const auto lo = std::lower_bound (p.begin(), p.end(), step, [] (const Note& n, int s) { return n.step < s; });
    const auto hi = std::upper_bound (lo, p.end(), step, [] (int s, const Note& n) { return s < n.step; });
    return { static_cast<int> (lo - p.begin()), static_cast<int> (hi - p.begin()) };
}
inline bool plays (const Pattern& p, int step) noexcept
{
    const auto [a, b] = notesOf (p, step);
    return std::any_of (p.begin() + a, p.begin() + b, [] (const Note& n) { return n.on; });
}
/** Adds a note behind the others of its step; its place, -1 when the pattern is full. */
inline int add (Pattern& p, const Note& n)
{
    if (static_cast<int> (p.size()) >= synthyboy::kMaxStepNotes || n.step < 0 || n.step >= synthyboy::kMaxSequencerSteps)
        return -1;
    const int at = notesOf (p, n.step).second;
    p.insert (p.begin() + at, n);
    return at;
}
/** The button of a step: its notes on or off, a rest gets `fresh`. */
inline void setOn (Pattern& p, int step, bool on, int fresh)
{
    const auto [a, b] = notesOf (p, step);
    for (int i = a; i < b; ++i)
        p[static_cast<size_t> (i)].on = on;
    if (on && a == b)
        add (p, { step, fresh });
}
inline void eraseSteps (Pattern& p, int first, int last)
{
    p.erase (p.begin() + notesOf (p, first).first, p.begin() + notesOf (p, last - 1).second);
}
/** Copies the notes of [first, first + count) over the `count` steps behind them; false when they do not fit (then nothing changed). */
inline bool copyForward (Pattern& p, int first, int count, int steps)
{
    const int to = first + count, end = std::min (steps, to + count);
    if (to >= steps)
        return false;
    Pattern next = p;
    eraseSteps (next, to, end);
    for (const Note& n : p)
        if (n.step >= first && n.step + count < end)
        {
            Note copy = n;
            copy.step += count;
            if (add (next, copy) < 0)
                return false;
        }
    p = std::move (next);
    return true;
}

/** The step sequencer pattern of a clip, as loud as the clip when the key is played at full velocity: the grid of `c`, key 60 (C3) is the held key. Returns the number of steps the clip needs (more than kMaxSequencerSteps: the rest is left out). */
inline int fromClip (const synthyboy::seq::Config& c, const std::vector<synthyboy::ContentClipNote>& notes, double beats, Pattern& out)
{
    out.clear();
    const double step = c.stepBeats(), gate = std::max (0.01, c.gate * 0.01);
    for (const auto& n : notes)
    {
        const int s = static_cast<int> (std::floor (n.beat / step + 0.5));
        const int note = n.note - 60;
        if (s >= synthyboy::kMaxSequencerSteps)
            continue;
        const auto [a, b] = notesOf (out, s);
        if (std::any_of (out.begin() + a, out.begin() + b, [note] (const Note& x) { return x.note == note; }))
            continue;
        add (out, { s, note, std::clamp (0.5f * n.velocity, 1.0f / 127.0f, 1.0f), static_cast<float> (std::clamp (n.length / step / gate, 0.01, static_cast<double> (synthyboy::kMaxStepLength))) });
    }
    return std::max (1, static_cast<int> (std::ceil (beats / step - 1.0e-6)));
}
/** One pass of the step sequencer as clip notes, played from key 60 (C3) at full velocity. A note ends with the pass. */
inline std::vector<synthyboy::ContentClipNote> toClip (const synthyboy::seq::Config& c, const Pattern& p)
{
    std::vector<synthyboy::ContentClipNote> out;
    const double step = c.stepBeats(), end = c.steps * step;
    const int motion = c.motion == synthyboy::seq::kRandom ? static_cast<int> (synthyboy::seq::kForward) : c.motion;
    for (int k = 0; k < c.steps; ++k)
    {
        const auto [a, b] = notesOf (p, synthyboy::seq::patternStep (motion, c.inCycle (k), c.steps));
        for (int i = a; i < b; ++i)
        {
            const Note& n = p[static_cast<size_t> (i)];
            const double beat = (c.stepTime (k) + n.offset) * step;
            if (n.on && beat < end)
                out.push_back ({ static_cast<float> (beat), static_cast<float> (std::min (n.length * c.gate * 0.01 * step, end - beat)), std::min (1.0f, 2.0f * n.velocity), std::clamp (60 + c.transpose + n.note, 0, 127) });
        }
    }
    return out;
}
}
