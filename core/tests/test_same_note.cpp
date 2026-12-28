// SynthyBoy - engine tests: two notes on one key. Stack (the default) lets both sound, Steal ends the older one early, and a note of the arpeggiator ends only itself.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstring>
#include <memory>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/sequencer.h"
#include "synthyboy/state.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;

void set (IEngine& e, const char* key, float v)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}

std::unique_ptr<IEngine> make()
{
    auto e = createEngine();
    e->prepare (kSr, 64, qualityForTier (Tier::high));
    set (*e, "osc1.wavetable", 1);
    set (*e, "env1.attack", 0);
    set (*e, "env1.sustain", 100);
    set (*e, "env1.release", 2000);
    return e;
}

/** Plays `seconds`, the event first; returns the voices that sound at the end. */
int play (IEngine& e, double seconds, const Event* ev = nullptr)
{
    std::vector<float> l (64), r (64);
    for (int i = 0; i < static_cast<int> (seconds * kSr / 64.0); ++i)
        e.process (i == 0 ? ev : nullptr, i == 0 && ev != nullptr ? 1 : 0, l.data(), r.data(), 64);
    VoiceStats s;
    e.voiceStats (s); // the engine writes the numbers only while somebody asks
    for (int i = 0; i < 2; ++i)
        e.process (nullptr, 0, l.data(), r.data(), 64);
    CHECK (e.voiceStats (s));
    return s.active;
}
} // namespace

TEST (same_note_stack_is_the_default_and_steal_ends_the_released_voice)
{
    for (const bool steal : { false, true })
    {
        auto e = make();
        if (steal)
            set (*e, "master.same_note", 0);
        const Event on = sbtest::noteOn (0, 60), off = sbtest::noteOff (0, 60);
        CHECK_EQ (play (*e, 0.1, &on), 1);
        CHECK_EQ (play (*e, 0.1, &off), 1);              // the release of 2 s runs
        play (*e, 0.005, &on);
        CHECK_EQ (play (*e, 0.15), steal ? 1 : 2);       // 5 % of the release had passed: the rest runs in 95 % of 0.12 s
        CHECK_EQ (play (*e, 0.2, &off), steal ? 1 : 2);  // both in their release
    }
}

TEST (arp_notes_on_one_key_sound_together_and_end_one_by_one)
{
    // a long and a short note of the pattern on the same key, both from the first step
    auto e = make();
    set (*e, "env1.release", 1);
    StateContent c;
    c.arp.enabled = true;
    c.arp.mode = static_cast<int> (ContentArpMode::pattern);
    c.arp.beatSync = true;
    c.arp.rate = 0.5f;
    c.arp.gatePercent = 100.0f;
    c.arp.regionEndBeats = 4.0f;
    c.arp.pattern = { { 0.0f, 2.0f, 0.5f, 0 }, { 0.0f, 0.5f, 0.5f, 0 } };
    ParamValues values = ParamValues::defaults();
    CHECK (adoptImportedArp (c, values));
    for (size_t i = 0; i < paramCount(); ++i)
        if (std::strncmp (paramTable()[i].key, "seq.", 4) == 0)
            set (*e, paramTable()[i].key, values.plain[i]);
    e->setContent (c);
    const Event on = sbtest::noteOn (0, 60);
    CHECK_EQ (play (*e, 0.1, &on), 2);
    CHECK_EQ (play (*e, 0.4), 1);    // the short one (half a beat = 0.25 s at 120 BPM) is over
    CHECK_EQ (play (*e, 0.8), 0);
}
