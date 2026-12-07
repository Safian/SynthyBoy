// SynthyBoy - engine tests: a state whose content is built on another thread (IEngine::contentReadyFor / prepareStateContent, then setPresetParams + setPreparedContent + readyContent) sounds
// bit-identical to the state applied the usual way (setPresetParams, setContent, readyContent); contentReadyFor says "not ready" exactly when the usual way would decode or build on the caller.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "osc/content_set.h"
#include "osc/wavetable_registry.h"
#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/engine.h"
#include "synthyboy/state.h"
#include "synthyboy/user_content.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
constexpr double kSr = 48000.0;

std::vector<uint8_t> toneWav()
{
    const size_t n = static_cast<size_t> (44100 * 1.0);
    std::vector<float> x (n);
    for (size_t i = 0; i < n; ++i)
        x[i] = static_cast<float> (0.5 * std::sin (6.283185307179586 * 220.0 * static_cast<double> (i) / 44100.0) + 0.2 * std::sin (6.283185307179586 * 331.0 * static_cast<double> (i) / 44100.0));
    return encodeWav (x.data(), nullptr, n, 44100, 16);
}

std::vector<uint8_t> tableWav (int seed)
{
    std::vector<float> x (static_cast<size_t> (8) * 2048);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = static_cast<float> (0.4 * std::sin (6.283185307179586 * static_cast<double> ((seed % 7) + 1) * static_cast<double> (i % 2048) / 2048.0 + static_cast<double> (i / 2048) * 0.3));
    return encodeWav (x.data(), nullptr, x.size(), 44100, 16);
}

std::unique_ptr<IEngine> makeEngine()
{
    auto e = createSynthEngine();
    Quality q = qualityForTier (Tier::low);
    q.realtime = false;
    e->prepare (kSr, 256, q);
    return e;
}

float& at (ParamValues& v, const char* key)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    return v.plain[p - paramTable()];
}

bool same (const sbtest::Rendered& a, const sbtest::Rendered& b)
{
    return a.left.size() == b.left.size() && std::memcmp (a.left.data(), b.left.data(), a.left.size() * sizeof (float)) == 0
        && std::memcmp (a.right.data(), b.right.data(), a.right.size() * sizeof (float)) == 0;
}
} // namespace

TEST (content_prepare_off_thread_equals_the_usual_load)
{
    MemoryContentStore store;
    store.add ("test", "tone.wav", toneWav());
    ContentFileRef ref;
    ref.pack = "test";
    ref.file = "tone.wav";
    ref.name = "tone";
    StateContent content;
    attachSample (content, 1, ref, 44100, 44100, 1);
    ParamValues values = ParamValues::defaults();
    at (values, "osc1.type") = static_cast<float> (3);   // Spectral: the analysis of the sample is what sounds, and it is built only when the mask names the oscillator
    at (values, "osc1.sample.root") = 57.0f;
    at (values, "env1.attack") = 0.0f;
    const size_t count = paramCount();

    auto usual = makeEngine();
    usual->setContentStore (&store);
    usual->setPresetParams (values);
    usual->beginPreset();
    usual->setContent (content);
    usual->readyContent();

    auto offThread = makeEngine();
    offThread->setContentStore (&store);
    CHECK (! offThread->contentReadyFor (content, values.plain, count));   // a sample is decoded and analysed on every set: never ready
    const auto set = offThread->prepareStateContent (content, values.plain, count, &store);
    CHECK (set != nullptr && set->sample[0].valid && set->sample[0].analysis.valid());
    offThread->setPresetParams (values);
    offThread->beginPreset();
    offThread->setPreparedContent (content, set);
    offThread->readyContent();

    const std::vector<Event> notes { sbtest::noteOn (0, 57), sbtest::noteOn (0, 64) };
    const sbtest::Rendered a = sbtest::render (*usual, notes, 12000, 256), b = sbtest::render (*offThread, notes, 12000, 256);
    double energy = 0.0;
    for (float v : a.left)
        energy += static_cast<double> (v) * v;
    CHECK (energy > 1.0e-3);   // it sounds (the analysis was built)
    CHECK (same (a, b));
    std::printf ("    %zu frames bit-identical, energy %.3f\n", a.left.size(), energy);
}

TEST (content_ready_for_says_not_ready_for_content_the_caller_would_build)
{
    MemoryContentStore store;
    ContentFileRef ref;
    store.add ("test", "t.wav", tableWav (3));
    ref.pack = "test";
    ref.file = "t.wav";
    ref.name = "t";
    ref.sha256 = "0000000000000000000000000000000000000000000000000000000000000000";
    StateContent none, withTable;
    attachWavetable (withTable, 1, ref, "test", 8);
    ParamValues values = ParamValues::defaults();
    const size_t count = paramCount();

    auto e = makeEngine();
    e->setContentStore (&store);
    CHECK (e->contentReadyFor (none, values.plain, count));   // no file content, every built-in table built by the offline prepare
    CHECK (! e->contentReadyFor (withTable, values.plain, count));   // a file table that is not in memory (a reference without a checksum is never resident)

    StateContent withInstrument;
    attachInstrument (withInstrument, 1, ref, 1);
    CHECK (! e->contentReadyFor (withInstrument, values.plain, count));
    StateContent withImpulse;
    attachImpulse (withImpulse, ref);
    CHECK (! e->contentReadyFor (withImpulse, values.plain, count));
    CHECK (! e->contentReadyFor (none, nullptr, count));   // no values: nothing can be said, so the caller must not build inline
}
