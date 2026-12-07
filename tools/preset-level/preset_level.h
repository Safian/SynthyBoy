// SynthyBoy - preset-level: the raw render of a preset and the single-note peak the level rule measures, in one header so the test
// (core/tests/test_output_stage_presets.cpp) and the levelling tool (tools/preset-level/preset_level.cpp) run the very same code.
// The rule: a preset's single-note peak (key 48, velocity 127, held 3 s, 0.3 s of silence before it, the stage at kMakeupGainDb plus the key 61 trim, the limiter off)
// sits at kTargetNoteDb on both device profiles.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/engine.h"
#include "synthyboy/output_stage.h"
#include "synthyboy/params.h"
#include "synthyboy/preset.h"

namespace synthyboy
{
namespace presetlevel
{
constexpr double kSr = 48000.0;
constexpr int kBlock = 128;
constexpr double kHold = 2.0, kTail = 0.5;

constexpr double kTargetNoteDb = -10.0;   // the level rule: the single-note peak target in dBFS; the test's window is -12.0 .. -9.5
constexpr int kNoteKey = 48;
constexpr double kNoteHold = 3.0;

struct Preset
{
    std::string name, category;
    float tierTrimDb = 0.0f;
    ParamValues values;
    StateContent content;
};

/** The raw engine output: keys at velocity 1.0 held `hold`, then `tail` of release.
    When tailEndsOut is non-null, also verifies the preset_sanity tail gate (< -90 dBFS for 250 ms within 12 s after note-off) without growing L/R past hold + tail. */
inline void renderRaw (const Preset& p, const Quality& q, const IContentStore* store, const std::vector<int>& keys, std::vector<float>& L, std::vector<float>& R, double hold = kHold, double tail = kTail,
                       bool* tailEndsOut = nullptr)
{
    auto engine = createEngine();
    engine->prepare (kSr, kBlock, q);
    engine->setContentStore (store);
    for (size_t i = 0; i < paramCount(); ++i)
        engine->setParam (paramTable()[i].id, p.values.plain[i]);
    engine->setContent (p.content);
    {
        // 0.3 s of silence: the engine smooths master.volume from its default after a state is loaded (on the device the plugin has run before a note comes)
        std::vector<float> zl (kBlock), zr (kBlock);
        for (int b = 0; b < static_cast<int> (0.3 * kSr / kBlock); ++b)
            engine->process (nullptr, 0, zl.data(), zr.data(), kBlock);
    }
    const int blocks = static_cast<int> ((hold + tail) * kSr / kBlock), holdBlocks = static_cast<int> (hold * kSr / kBlock);
    const int silentBlocksNeeded = static_cast<int> (std::ceil (0.25 * kSr / kBlock));
    const int capTailBlocks = static_cast<int> (std::ceil (12.0 * kSr / kBlock));
    const double silentLinear = std::pow (10.0, -90.0 / 20.0);
    int silentRun = 0;
    L.assign (static_cast<size_t> (blocks * kBlock), 0.0f);
    R.assign (L.size(), 0.0f);
    for (int b = 0; b < blocks; ++b)
    {
        std::vector<Event> ev;
        if (b == 0 || b == holdBlocks)
            for (int k : keys)
            {
                Event e;
                e.frame = 0;
                e.type = b == 0 ? Event::NoteOn : Event::NoteOff;
                e.channel = 0;
                e.key = static_cast<int16_t> (k);
                e.value = b == 0 ? 1.0f : 0.0f;
                e.noteId = b == 0 ? k : -1;
                ev.push_back (e);
            }
        float* outL = L.data() + b * kBlock;
        float* outR = R.data() + b * kBlock;
        engine->process (ev.empty() ? nullptr : ev.data(), static_cast<int> (ev.size()), outL, outR, kBlock);
        if (tailEndsOut != nullptr && b >= holdBlocks)
        {
            double blockPeak = 0.0;
            for (int i = 0; i < kBlock; ++i)
                blockPeak = std::max ({ blockPeak, static_cast<double> (std::fabs (outL[i])), static_cast<double> (std::fabs (outR[i])) });
            silentRun = (std::isfinite (blockPeak) && blockPeak < silentLinear) ? silentRun + 1 : 0;
        }
    }
    if (tailEndsOut != nullptr)
    {
        std::vector<float> tl (kBlock), tr (kBlock);
        for (int b = blocks; silentRun < silentBlocksNeeded && (b - holdBlocks) < capTailBlocks; ++b)
        {
            engine->process (nullptr, 0, tl.data(), tr.data(), kBlock);
            double blockPeak = 0.0;
            for (int i = 0; i < kBlock; ++i)
                blockPeak = std::max ({ blockPeak, static_cast<double> (std::fabs (tl[i])), static_cast<double> (std::fabs (tr[i])) });
            silentRun = (std::isfinite (blockPeak) && blockPeak < silentLinear) ? silentRun + 1 : 0;
        }
        *tailEndsOut = (silentRun >= silentBlocksNeeded);
    }
}

/** The sample peak in dBFS after the shells' output stage (unity make-up gain plus trimDb, the limiter off) of `keys` held `hold` seconds at velocity 127. */
inline double playPeakDb (const Preset& p, const Quality& q, const IContentStore* store, const std::vector<int>& keys, float trimDb, double hold = kNoteHold)
{
    std::vector<float> L, R;
    renderRaw (p, q, store, keys, L, R, hold, 0.0);
    OutputStage st;   // the default: the limiter off
    st.prepare (kSr);
    st.setGainDb (kMakeupGainDb + trimDb);
    st.reset();
    double pk = 0;
    for (size_t o = 0; o + kBlock <= L.size(); o += kBlock)
    {
        st.process (L.data() + o, R.data() + o, kBlock);
        for (size_t i = o; i < o + kBlock; ++i)
            pk = std::max ({ pk, static_cast<double> (std::fabs (L[i])), static_cast<double> (std::fabs (R[i])) });
    }
    return 20.0 * std::log10 (std::max (pk, 1e-10));
}

/** The single-note peak the level rule measures. */
inline double notePeakDb (const Preset& p, const Quality& q, const IContentStore* store, float trimDb)
{
    return playPeakDb (p, q, store, { kNoteKey }, trimDb);
}
} // namespace presetlevel
} // namespace synthyboy
