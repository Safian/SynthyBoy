// SynthyBoy - core tests: native reverb decay targets, onset and wet mix in the FX display.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <vector>
#include "fx/fx_reverb.h"
#include "test_runner.h"
#include "../../shell-mpc/ui/fx_displays/reverb.h"

using namespace synthyboy::synth;
namespace disp = synthyboy_mpc::ui::fxdisp;

namespace
{
std::vector<float> impulsePower (const disp::ReverbState& s, float seconds)
{
    Reverb fx;
    fx.prepare (s.sampleRate);
    Reverb::Params p;
    p.type = s.type;
    p.room = s.room;
    p.mix = s.mix;
    p.size = s.size;
    p.erSize = s.erSize;
    p.feedback = s.feedback;
    p.decay = s.decayMs * 0.001f;
    p.predelay = s.predelayMs * 0.001f;
    p.highShelfDb = s.dampDb;
    p.lowShelfDb = s.lowDampDb;
    p.lowCut = s.lowCutHz;
    p.highCut = 12000.0f;
    p.chorusAmount = 0.0f;
    if (s.classic) p.classicWetGain = 1.0f;
    fx.set (p);
    const int n = static_cast<int> (seconds * s.sampleRate);
    std::vector<float> l (n), r (n);
    l[0] = r[0] = 0.1f;
    for (int i = 0; i < n; i += 256)
        fx.process (l.data() + i, r.data() + i, std::min (256, n - i));
    for (int i = 0; i < n; ++i)
        l[i] = l[i] * l[i] + r[i] * r[i];
    return l;
}

int firstWet (const std::vector<float>& p)
{
    // At full wet the float cosine of pi/2 leaves a negligible dry residual.
    return static_cast<int> (std::find_if (p.begin(), p.end(), [] (float x) { return x > 1e-12f; }) - p.begin());
}
double tailEnergy (const std::vector<float>& p, int start)
{
    double sum = 0.0;
    for (int i = start; i < static_cast<int> (p.size()); ++i) sum += p[i];
    return sum;
}
}

TEST (reverb_display_fdn_onset_predelay_and_relative_mix_follow_native_impulse)
{
    for (float sr : { 44100.0f, 48000.0f })
    {
        disp::ReverbState s;
        s.sampleRate = sr;
        s.mix = 1.0f;
        s.predelayMs = 0.0f;
        const auto dryDelay = impulsePower (s, 0.7f);
        const disp::ReverbTailTarget noPre (s);
        CHECK (std::abs (firstWet (dryDelay) - noPre.tailStartMs() * sr * 0.001f) <= 2.0f);
        s.predelayMs = 80.0f;
        const disp::ReverbTailTarget pre (s);
        const auto delayed = impulsePower (s, 0.8f);
        CHECK (std::abs (firstWet (delayed) - firstWet (dryDelay) - 0.08f * sr) <= 2.0f);
        CHECK (std::abs (pre.tailStartMs() - noPre.tailStartMs() - 80.0f) < 0.001f);
        CHECK (pre.db (pre.tailStartMs() - 1.0f) < -100.0f);
        for (bool classic : { false, true })
        {
            s.classic = classic;
            s.mix = 1.0f;
            const auto full = impulsePower (s, 0.8f);
            s.mix = 0.4f;
            const auto partial = impulsePower (s, 0.8f);
            const disp::ReverbTailTarget mix (s);
            const double actual = std::sqrt (tailEnergy (partial, 1) / tailEnergy (full, 1));
            CHECK (std::abs (actual - mix.wet) < 0.0001);
        }
    }
}

TEST (reverb_display_native_targets_follow_decay_size_damping_and_feedback)
{
    for (int type = 0; type < 6; ++type)
    {
        disp::ReverbState s;
        s.type = type;
        s.mix = 1.0f;
        s.dampDb = s.lowDampDb = 0.0f;
        s.decayMs = 350.0f;
        const disp::ReverbTailTarget shortTail (s);
        const auto shortImpulse = impulsePower (s, 2.5f);
        s.decayMs = 1000.0f;
        const disp::ReverbTailTarget longTail (s);
        const auto longImpulse = impulsePower (s, 2.5f);
        CHECK (shortTail.supported && longTail.supported);
        CHECK (longTail.db (longTail.tailStartMs() + 200.0f) > shortTail.db (shortTail.tailStartMs() + 200.0f));
        CHECK (std::abs (longTail.db (longTail.tailStartMs() + longTail.decayMs) + 60.0f) < 0.001f);
        CHECK (tailEnergy (longImpulse, 24000) > tailEnergy (shortImpulse, 24000));
        s.size = 0.9f;
        const disp::ReverbTailTarget big (s);
        CHECK (big.loopMs > longTail.loopMs);
        s.dampDb = -6.0f;
        s.lowDampDb = -3.0f;
        const disp::ReverbTailTarget damp (s);
        CHECK (damp.db (damp.tailStartMs() + 100.0f, 1) < damp.db (damp.tailStartMs() + 100.0f, 0));
        CHECK (damp.db (damp.tailStartMs() + 100.0f, -1) < damp.db (damp.tailStartMs() + 100.0f, 0));
        s.mix = 0.0f;
        const disp::ReverbTailTarget dry (s);
        CHECK (dry.db (dry.tailStartMs()) == -120.0f);
    }

    for (int type : { 4, 5 })
    {
        disp::ReverbState s;
        s.type = type;
        s.mix = 1.0f;
        s.dampDb = 0.0f;
        s.decayMs = 600.0f;
        s.feedback = 0.2f;
        const disp::ReverbTailTarget low (s);
        const auto shortImpulse = impulsePower (s, 2.0f);
        s.feedback = 0.8f;
        const disp::ReverbTailTarget high (s);
        const auto longImpulse = impulsePower (s, 2.0f);
        CHECK (high.decayMs > low.decayMs * 4.0f);
        CHECK (tailEnergy (longImpulse, 24000) > tailEnergy (shortImpulse, 24000));
    }
}

TEST (reverb_display_early_reflection_timing_and_imported_scope)
{
    disp::ReverbState s;
    s.type = 2; // native Hall; the early bank precedes the large tank
    s.size = 0.9f;
    s.mix = 1.0f;
    for (float erSize : { 0.25f, 0.75f })
    {
        s.erSize = erSize;
        const disp::ReverbTailTarget target (s);
        CHECK (target.erLevel > 0.0f);
        const auto p = impulsePower (s, 0.4f);
        CHECK (std::abs (firstWet (p) - target.earlyMs (0, 0) * s.sampleRate * 0.001f) < 3.0f);
    }
    s.type = 0;
    CHECK (disp::ReverbTailTarget (s).erLevel == 0.0f);
    s.type = 2;
    s.classic = true;
    const disp::ReverbTailTarget hall (s);
    CHECK (hall.hallClassic && hall.supported && hall.erLevel == 0.0f);
    CHECK (std::abs (hall.db (hall.tailStartMs() + hall.decayMs * 0.5f) + 30.0f) < 0.001f);
    s.type = 3;
    CHECK (!disp::ReverbTailTarget (s).supported);
}

TEST (reverb_display_extreme_parameters_are_finite)
{
    for (int type = 0; type < 6; ++type)
        for (bool classic : { false, true })
            for (float x : { 0.0f, 1.0f })
            {
                disp::ReverbState s;
                s.type = type;
                s.classic = classic;
                s.size = s.erSize = s.feedback = s.mix = x;
                s.predelayMs = x * 300.0f;
                s.decayMs = x == 0.0f ? 20.0f : 30000.0f;
                s.dampDb = s.lowDampDb = -6.0f;
                const disp::ReverbTailTarget target (s);
                CHECK (std::isfinite (target.spanMs()) && target.spanMs() > 0.0f);
                CHECK (std::isfinite (target.db (target.spanMs(), 1)));
                CHECK (std::isfinite (target.db (target.spanMs(), -1)));
            }
}
