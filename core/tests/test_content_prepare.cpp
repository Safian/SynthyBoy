// SynthyBoy - engine tests: a state whose content is built on another thread (IEngine::contentReadyFor / prepareStateContent, then setPresetParams + setPreparedContent + readyContent) sounds
// bit-identical to the state applied the usual way (setPresetParams, setContent, readyContent); contentReadyFor says "not ready" exactly when the usual way would decode or build on the caller.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "sha256.h"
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
    auto e = createEngine();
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

TEST (content_set_build_reuses_unchanged_from_previous)
{
    struct CountingStore final : IContentStore
    {
        MemoryContentStore inner;
        mutable int reads = 0;
        mutable int boundedReads = 0;
        bool readFile (const ContentFileRef& ref, std::vector<uint8_t>& out) const override
        {
            ++reads;
            return inner.readFile (ref, out);
        }
        bool readFileBounded (const ContentFileRef& ref, std::vector<uint8_t>& out, size_t maxBytes, bool* tooLarge) const override
        {
            ++boundedReads;
            return inner.readFileBounded (ref, out, maxBytes, tooLarge);
        }
    };

    CountingStore store;
    store.inner.add ("test", "imp.wav", toneWav());
    store.inner.add ("test", "t1.wav", tableWav (1));
    store.inner.add ("test", "t2.wav", tableWav (2));
    const std::string sfzText = "<region> sample=tone.wav\n";
    store.inner.add ("test", "inst.sfz", std::vector<uint8_t> (sfzText.begin(), sfzText.end()));
    store.inner.add ("test", "tone.wav", toneWav());

    const auto sha = [&store] (const char* file)
    {
        std::vector<uint8_t> bytes;
        store.inner.readFile (ContentFileRef { "test", file, "", "" }, bytes);
        return Sha256::hashBufferHex (bytes.data(), bytes.size());
    };
    ContentFileRef impRef { "test", "imp.wav", sha ("imp.wav"), "imp" };
    ContentFileRef instRef { "test", "inst.sfz", sha ("inst.sfz"), "inst" };
    ContentFileRef smpRef { "test", "tone.wav", sha ("tone.wav"), "tone" };
    ContentFileRef t1Ref { "test", "t1.wav", sha ("t1.wav"), "t1" };
    ContentFileRef t2Ref { "test", "t2.wav", sha ("t2.wav"), "t2" };

    StateContent c1;
    attachImpulse (c1, impRef);
    attachInstrument (c1, 1, instRef, 1);
    attachSample (c1, 2, smpRef, 44100, 44100, 1);
    attachWavetable (c1, 1, t1Ref, "t1", 8);

    const auto set1 = synth::ContentSet::build (c1, &store, 0u);
    CHECK (set1 != nullptr);
    CHECK (set1->impulse[0] != nullptr);
    CHECK (set1->instrument[0] != nullptr);
    CHECK (set1->userTable[0] != nullptr);
    CHECK (store.reads == 4);         // imp.wav, inst.sfz and its tone.wav, tone.wav of the sample
    CHECK (store.boundedReads == 1);  // t1.wav

    store.reads = 0;
    store.boundedReads = 0;

    StateContent c2;
    attachImpulse (c2, impRef);
    attachInstrument (c2, 1, instRef, 1);
    attachSample (c2, 2, smpRef, 44100, 44100, 1);
    attachWavetable (c2, 1, t2Ref, "t2", 8);

    const auto set2 = synth::ContentSet::build (c2, &store, 0u, set1.get());
    CHECK (set2 != nullptr);
    CHECK (set2->impulse[0].get() == set1->impulse[0].get());
    CHECK (set2->instrument[0].get() == set1->instrument[0].get());
    CHECK (set2->userTable[0] != nullptr && set2->userTable[0].get() != set1->userTable[0].get());
    CHECK (set2->sample[1].valid && &set2->sample[1] == &set1->sample[1]);
    CHECK (store.reads == 0);         // unchanged impulse, instrument and sample were not re-read or re-decoded
    CHECK (store.boundedReads == 1);  // only the changed wavetable was read

    // an oscillator that turns to Spectral needs the analysis: that sample is decoded again, once
    const auto set3 = synth::ContentSet::build (c2, &store, 0xFu, set2.get());
    CHECK (store.reads == 1 && set3->sample[1].analysis.valid());
    const auto set4 = synth::ContentSet::build (c2, &store, 0xFu, set3.get());
    CHECK (store.reads == 1 && &set4->sample[1] == &set3->sample[1]);
}
