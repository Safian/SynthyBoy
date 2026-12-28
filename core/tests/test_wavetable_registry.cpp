// SynthyBoy - engine tests: shared wavetable registry (Task 1) and atomic on-disk cache (Task 2).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <sys/resource.h>

#include "dsp/util.h"
#include "osc/content_set.h"
#include "osc/morph.h"
#include "osc/wavetable_bank.h"
#include "osc/wavetable_registry.h"
#include "synthyboy/content_state.h"
#include "synthyboy/content_store.h"
#include "synthyboy/user_content.h"
#include "synthyboy/wavetable_catalogue.h"
#include "test_runner.h"

using namespace synthyboy;
using namespace synthyboy::synth;

namespace
{
constexpr int kCyc = Wavetable::kCycle;

std::vector<float> makeSmoothSweep (int frames, double harmScale = 1.0)
{
    std::vector<float> s (static_cast<size_t> (frames) * kCyc, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        const double t = frames > 1 ? static_cast<double> (f) / static_cast<double> (frames - 1) : 0.0;
        const double count = 1.0 + 299.0 * t;
        for (int i = 0; i < kCyc; ++i)
        {
            const double ph = kTwoPi * static_cast<double> (i) / static_cast<double> (kCyc);
            double y = 0.0;
            for (int h = 1; h <= 300; ++h)
            {
                const double w = std::clamp (count - h + 1.0, 0.0, 1.0);
                if (w > 0.0)
                    y += w * std::sin (h * ph) / static_cast<double> (h);
            }
            s[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)] = static_cast<float> (y * 0.5 * harmScale);
        }
    }
    return s;
}

std::vector<float> makeTwoHarmonic (int frames, int h1, int h2)
{
    std::vector<float> s (static_cast<size_t> (frames) * kCyc, 0.0f);
    for (int f = 0; f < frames; ++f)
    {
        const float mix = frames > 1 ? static_cast<float> (f) / static_cast<float> (frames - 1) : 0.0f;
        for (int i = 0; i < kCyc; ++i)
        {
            const double ph = kTwoPi * static_cast<double> (i) / static_cast<double> (kCyc);
            s[static_cast<size_t> (f) * kCyc + static_cast<size_t> (i)] =
                static_cast<float> ((1.0f - mix) * std::sin (h1 * ph) + mix * std::sin (h2 * ph)) * 0.5f;
        }
    }
    return s;
}

struct TempDir
{
    std::filesystem::path path;
    explicit TempDir (const char* tag)
    {
        path = sbtest::uniqueTempPath ("sb-wt-reg-test-" + std::string (tag));
        std::error_code ec;
        std::filesystem::remove_all (path, ec);
        std::filesystem::create_directories (path, ec);
    }
    ~TempDir()
    {
        std::error_code ec;
        std::filesystem::remove_all (path, ec);
    }
};

bool tablesBitIdentical (const Wavetable& a, const Wavetable& b)
{
    if (a.numFrames() != b.numFrames() || a.numKeys() != b.numKeys())
        return false;
    const float sa = a.scale(), sb = b.scale();
    if (std::memcmp (&sa, &sb, sizeof (float)) != 0)
        return false;
    for (float ratio = 1.0f; ratio <= Wavetable::kHarmonics; ratio += 0.5f)
    {
        const int nominal = Wavetable::levelFor (ratio);
        const int level = a.classicLevel (nominal, ratio);
        if (level != b.classicLevel (nominal, ratio) || a.classicLevelBlend (level, ratio) != b.classicLevelBlend (level, ratio))
            return false;
    }
    for (int k = 0; k < a.numKeys(); ++k)
    {
        if (a.keyFrame (k) != b.keyFrame (k))
            return false;
        for (int m = 0; m < Wavetable::kNumLevels; ++m)
        {
            const int n = Wavetable::size (m);
            const int16_t* ca = a.cycle (k, m) - 1;
            const int16_t* cb = b.cycle (k, m) - 1;
            if (std::memcmp (ca, cb, static_cast<size_t> (n + 4) * sizeof (int16_t)) != 0)
                return false;
        }
    }
    for (int f = 0; f < a.numFrames(); ++f)
    {
        for (float frac : { 0.0f, 0.1f, 0.25f, 0.5f, 0.75f, 0.9f })
        {
            const float pos = static_cast<float> (f) + frac;
            const auto ka = a.locate (pos);
            const auto kb = b.locate (pos);
            if (ka.a != kb.a || std::memcmp (&ka.w, &kb.w, sizeof (float)) != 0)
                return false;
        }
    }
    for (float edge : { -1.0f, static_cast<float> (a.numFrames() - 1), static_cast<float> (a.numFrames() + 2) })
    {
        const auto ka = a.locate (edge);
        const auto kb = b.locate (edge);
        if (ka.a != kb.a || std::memcmp (&ka.w, &kb.w, sizeof (float)) != 0)
            return false;
    }
    return true;
}

std::vector<uint8_t> readRawBytes (const std::filesystem::path& p)
{
    std::ifstream in (p, std::ios::binary);
    return std::vector<uint8_t> ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
}

void writeRawBytes (const std::filesystem::path& p, const std::vector<uint8_t>& b)
{
    std::ofstream out (p, std::ios::binary | std::ios::trunc);
    out.write (reinterpret_cast<const char*> (b.data()), static_cast<std::streamsize> (b.size()));
}
} // namespace

TEST (wavetable_registry_shares_identical_and_releases_on_drop)
{
    WavetableRegistry::instance().clearForTests();
    WavetableRegistry::instance().setCacheDirectory ("");

    const std::vector<float> sampA = makeTwoHarmonic (4, 1, 3);
    const std::vector<float> sampB = makeTwoHarmonic (4, 2, 5);
    const std::vector<uint8_t> wavA = encodeWav (sampA.data(), nullptr, sampA.size(), 44100, 16);
    const std::vector<uint8_t> wavB = encodeWav (sampB.data(), nullptr, sampB.size(), 44100, 16);

    MemoryContentStore store;
    store.add (kUserWavetablePack, "A.wav", wavA);
    store.add (kUserWavetablePack, "A_copy.wav", wavA);
    store.add (kUserWavetablePack, "B.wav", wavB);

    ContentFileRef refA1 { kUserWavetablePack, "A.wav", "", "A" };
    ContentFileRef refA2 { kUserWavetablePack, "A_copy.wav", "", "A_copy" };
    ContentFileRef refB  { kUserWavetablePack, "B.wav", "", "B" };
    int fr = 0;
    std::string why;
    CHECK (prepareWavetableRef (store, refA1, fr, why));
    CHECK (prepareWavetableRef (store, refA2, fr, why));
    CHECK (prepareWavetableRef (store, refB, fr, why));

    // Empty sha256 vs filled sha256 cases: two ContentSets with the same table share one Wavetable object
    StateContent c1;
    attachWavetable (c1, 1, refA1, "", 4);
    attachWavetable (c1, 2, refA2, "", 4); // same table on osc 1 and osc 2 in the same ContentSet
    StateContent c2;
    attachWavetable (c2, 1, refA1, "", 4);
    StateContent c3;
    attachWavetable (c3, 1, refB, "", 4);

    auto set1 = ContentSet::build (c1, &store);
    auto set2 = ContentSet::build (c2, &store);
    auto set3 = ContentSet::build (c3, &store);
    CHECK (set1 && set1->userTable[0] && set1->userTable[1]);
    CHECK (set2 && set2->userTable[0]);
    CHECK (set3 && set3->userTable[0]);

    // Same table across osc1/osc2 in one ContentSet AND across two ContentSets shares exact pointer
    CHECK (set1->userTable[0].get() == set1->userTable[1].get());
    CHECK (set1->userTable[0].get() == set2->userTable[0].get());
    // Different table does not share
    CHECK (set1->userTable[0].get() != set3->userTable[0].get());

    // ContentSet::bytes must not double count shared tables (same-set or cross-set)
    const size_t tableABytes = set1->userTable[0]->memoryBytes();
    const size_t tableBBytes = set3->userTable[0]->memoryBytes();
    CHECK_EQ (set1->bytes, tableABytes);
    CHECK_EQ (set2->bytes, static_cast<size_t> (0u));
    CHECK_EQ (set3->bytes, tableBBytes);
    CHECK_EQ (WavetableRegistry::instance().liveCount(), static_cast<size_t> (2u));
    CHECK_EQ (WavetableRegistry::instance().totalMemoryBytes(), tableABytes + tableBBytes);

    // On-demand spectrum lives inside the shared object and is visible to all holders
    CHECK (! set2->userTable[0]->spectrumReady());
    set1->userTable[0]->buildSpectrum();
    CHECK (set2->userTable[0]->spectrumReady());
    CHECK (set2->userTable[0]->spectrum (0) == set1->userTable[0]->spectrum (0));

    // Release frees (weak_ptr expires)
    std::weak_ptr<const Wavetable> weakA = set1->userTable[0];
    std::weak_ptr<const Wavetable> weakB = set3->userTable[0];
    set1.reset();
    CHECK (! weakA.expired()); // set2 still holds A
    set2.reset();
    CHECK (weakA.expired());   // last holder gone -> freed
    CHECK (! weakB.expired());
    set3.reset();
    CHECK (weakB.expired());
    CHECK_EQ (WavetableRegistry::instance().liveCount(), static_cast<size_t> (0u));

    // Also verify sample-keyed ContentSet (empty ref.sha256) shares across two ContentSets
    ContentFileRef refNoSha { kUserWavetablePack, "A.wav", "", "A" };
    StateContent cNoSha1, cNoSha2;
    attachWavetable (cNoSha1, 1, refNoSha, "", 4);
    attachWavetable (cNoSha2, 1, refNoSha, "", 4);
    auto sNo1 = ContentSet::build (cNoSha1, &store);
    auto sNo2 = ContentSet::build (cNoSha2, &store);
    CHECK (sNo1->userTable[0] && sNo1->userTable[0].get() == sNo2->userTable[0].get());
    CHECK_EQ (sNo1->bytes, sNo1->userTable[0]->memoryBytes());
    CHECK_EQ (sNo2->bytes, static_cast<size_t> (0u));
}

TEST (wavetable_registry_retains_the_tables_used_last_within_the_cap)
{
    auto& reg = WavetableRegistry::instance();
    reg.clearForTests();
    reg.setCacheDirectory ("");
    const std::vector<float> a = makeTwoHarmonic (4, 1, 3), b = makeTwoHarmonic (4, 2, 5), c = makeTwoHarmonic (4, 1, 7);
    const size_t one = reg.getOrBuildFromSamples (a.data(), 4)->memoryBytes();
    CHECK_EQ (reg.liveCount(), static_cast<size_t> (0u));   // the default keeps nothing
    reg.setRetainedBytes (one * 2 + one / 2);               // room for two of the three
    const uint64_t before = reg.buildCount();
    (void) reg.getOrBuildFromSamples (a.data(), 4);
    (void) reg.getOrBuildFromSamples (b.data(), 4);
    (void) reg.getOrBuildFromSamples (a.data(), 4);         // back to the one before: from RAM, and now the newest
    CHECK_EQ (reg.buildCount(), before + 2u);
    (void) reg.getOrBuildFromSamples (c.data(), 4);         // pushes out b, not a
    CHECK (reg.retainedBytes() <= one * 2 + one / 2);
    CHECK_EQ (reg.liveCount(), static_cast<size_t> (2u));
    (void) reg.getOrBuildFromSamples (a.data(), 4);
    CHECK_EQ (reg.buildCount(), before + 3u);
    reg.setRetainedBytes (0);
    CHECK_EQ (reg.liveCount(), static_cast<size_t> (0u));
}

TEST (wavetable_registry_concurrent_build_4_threads_builds_once)
{
    WavetableRegistry reg;
    const std::vector<float> samp = makeSmoothSweep (64);
    const std::string key = WavetableRegistry::keyForSamples (samp.data(), 64);

    std::atomic<int> ready { 0 };
    std::atomic<int> buildCalls { 0 };
    std::atomic<int> creators { 0 };
    std::shared_ptr<const Wavetable> results[4];
    std::vector<std::thread> threads;

    for (int t = 0; t < 4; ++t)
    {
        threads.emplace_back ([&, t]
        {
            ready.fetch_add (1, std::memory_order_release);
            while (ready.load (std::memory_order_acquire) < 4)
                std::this_thread::yield();

            bool created = false;
            results[t] = reg.getOrBuildWith (key, [&]
            {
                buildCalls.fetch_add (1, std::memory_order_relaxed);
                std::this_thread::sleep_for (std::chrono::milliseconds (15));
                return makeWavetableFromSamples (samp.data(), 64);
            }, &created);
            if (created)
                creators.fetch_add (1, std::memory_order_relaxed);
        });
    }
    for (auto& th : threads)
        th.join();

    CHECK_EQ (buildCalls.load(), 1);
    CHECK_EQ (reg.buildCount(), static_cast<uint64_t> (1u));
    CHECK_EQ (creators.load(), 1);
    for (int t = 0; t < 4; ++t)
    {
        CHECK (results[t] != nullptr);
        CHECK (results[t].get() == results[0].get());
    }

    // Concurrent buildSpectrum on the shared object
    std::atomic<int> specReady { 0 };
    std::vector<std::thread> specThreads;
    for (int t = 0; t < 4; ++t)
    {
        specThreads.emplace_back ([&, t]
        {
            specReady.fetch_add (1, std::memory_order_release);
            while (specReady.load (std::memory_order_acquire) < 4)
                std::this_thread::yield();
            results[t]->buildSpectrum();
        });
    }
    for (auto& th : specThreads)
        th.join();
    CHECK (results[0]->spectrumReady());
    CHECK (results[0]->spectrum (0) != nullptr);
}

TEST (float_wavetable_exact_band_keeps_source_harmonics_on_cold_and_cached_load)
{
    TempDir dir ("float-spectrum");
    auto& reg = WavetableRegistry::instance();
    reg.clearForTests();
    reg.setCacheDirectory (dir.path.string());
    std::vector<float> samples (3 * kCyc);
    for (int frame = 0; frame < 3; ++frame)
        for (int i = 0; i < kCyc; ++i)
        {
            // DC, an in-band tone below one int16 step, and a signed Nyquist component.
            const double level = frame == 1 ? -0x1p-20 : 0x1p-19;
            const double endpoint = frame == 1 ? 0.375 : 0.125;
            samples[frame * kCyc + i] = static_cast<float> (0.25 + level * std::sin (kTwoPi * i / kCyc)
                                                            + ((i & 1) != 0 ? endpoint : -endpoint));
        }
    float peak = 0.0f;
    for (const float v : samples)
        peak = std::max (peak, std::abs (v));
    const double scale = 1.0 / static_cast<double> (peak); // kUserWavetablePack tables are scaled to peak 1, see ContentSet::build
    MemoryContentStore store;
    store.add (kUserWavetablePack, "precise.wav", encodeWav (samples.data(), nullptr, samples.size(), 48000, 32));
    ContentFileRef ref { kUserWavetablePack, "precise.wav", "", "precise" };
    int frames = 0;
    std::string why;
    CHECK (prepareWavetableRef (store, ref, frames, why));
    for (bool sampleKey : { false, true })
    {
        if (sampleKey) ref.sha256.clear();
        StateContent content;
        attachWavetable (content, 1, ref, "", frames);
        std::vector<float> cold;
        for (bool cached : { false, true })
        {
            reg.clearForTests();
            auto set = ContentSet::build (content, &store);
            const auto& wt = set->userTable[0];
            CHECK (wt && wt->hasSourceSpectrum());
            if (! wt) continue;
            CHECK_EQ (wt->numKeys(), 3);  // the middle frame differs from the endpoints chiefly in Nyquist
            CHECK_EQ (reg.cacheHitCount(), cached ? 1u : 0u);
            std::vector<float> cycle (kCyc + 4);
            MorphScratch scratch;
            buildBandCycle (*wt, 0.5f, 1, cycle.data() + 1, scratch);
            double maxError = 0.0;
            for (int i = 0; i < kCyc; ++i)
            {
                const double expected = scale * (0.25 + 0x1p-21 * std::sin (kTwoPi * i / kCyc));
                maxError = std::max (maxError, std::abs (cycle[i + 1] - expected));
            }
            CHECK (maxError < 4.0e-8);
            // a cycle of all harmonics leaves the Nyquist cosine out, the octave table keeps it
            for (bool octaveTable : { false, true })
            {
                std::vector<float> full (kCyc + 4);
                if (octaveTable)
                    buildOctaveTable (*wt, 0.5f, Wavetable::kHarmonics, full.data() + 1, scratch, nullptr);
                else
                    buildBandCycle (*wt, 0.5f, Wavetable::kHarmonics, full.data() + 1, scratch);
                double nyquist = 0.0;
                for (int i = 0; i < kCyc; ++i)
                    nyquist += ((i & 1) != 0 ? -1.0 : 1.0) * full[i + 1];
                CHECK_NEAR (nyquist / kCyc, octaveTable ? -0.25 * scale : 0.0, 1.0e-7);
            }
            if (cached)
                CHECK (std::memcmp (cold.data(), cycle.data(), cycle.size() * sizeof (float)) == 0);
            else
                cold = std::move (cycle);
        }
    }
    reg.setCacheDirectory ("");
    reg.clearForTests();
}

TEST (wavetable_cache_round_trip_bit_identical)
{
    TempDir dir ("roundtrip");
    WavetableRegistry reg;
    reg.setCacheDirectory (dir.path.string());
    CHECK_EQ (reg.cacheMaxBytes(), static_cast<uint64_t> (0u));

    for (int frames : { 1, 256 })
    {
        const std::vector<float> samp = makeSmoothSweep (frames);
        const std::string key = WavetableRegistry::keyForSamples (samp.data(), frames);
        const std::filesystem::path cacheFile = dir.path / (key + ".sbwt");

        bool created1 = false, cached1 = true;
        auto wt1 = reg.getOrBuildFromSamples (samp.data(), frames, &created1, &cached1);
        CHECK (wt1 != nullptr);
        CHECK (created1);
        CHECK (! cached1);
        CHECK (std::filesystem::is_regular_file (cacheFile));

        // Keep reference copy of built table, then drop shared_ptr so RAM weak_ptr expires
        std::unique_ptr<Wavetable> reference = makeWavetableFromSamples (samp.data(), frames);
        CHECK (tablesBitIdentical (*wt1, *reference));
        std::weak_ptr<const Wavetable> wp = wt1;
        wt1.reset();
        CHECK (wp.expired());

        bool created2 = false, cached2 = false;
        auto wt2 = reg.getOrBuildFromSamples (samp.data(), frames, &created2, &cached2);
        CHECK (wt2 != nullptr);
        CHECK (created2);
        CHECK (cached2);
        CHECK (! wt2->spectrumReady()); // spectrum is not cached on disk
        CHECK (tablesBitIdentical (*wt2, *reference));

        // On-demand spectrum builds cleanly from cached table
        wt2->buildSpectrum();
        CHECK (wt2->spectrumReady());
        CHECK (wt2->spectrum (0) != nullptr);
    }
    CHECK_EQ (reg.buildCount(), static_cast<uint64_t> (2u));
    CHECK_EQ (reg.cacheWriteCount(), static_cast<uint64_t> (2u));
    CHECK_EQ (reg.cacheHitCount(), static_cast<uint64_t> (2u));
}

TEST (wavetable_cache_file_survives_a_failed_open)
{
    TempDir dir ("emfile");
    WavetableRegistry reg;
    reg.setCacheDirectory (dir.path.string());
    const std::vector<float> samp = makeTwoHarmonic (4, 1, 3);
    const std::filesystem::path cacheFile = dir.path / (WavetableRegistry::keyForSamples (samp.data(), 4) + ".sbwt");
    reg.getOrBuildFromSamples (samp.data(), 4).reset();
    const std::vector<uint8_t> written = readRawBytes (cacheFile);
    if (! CHECK (written.size() > 148u)) return;

    // no descriptor is free: every open () fails with EMFILE
    struct rlimit saved {};
    if (! CHECK_EQ (::getrlimit (RLIMIT_NOFILE, &saved), 0)) return;
    struct rlimit none = saved;
    none.rlim_cur = 0;
    if (! CHECK_EQ (::setrlimit (RLIMIT_NOFILE, &none), 0)) return;
    bool hit = true;
    auto built = reg.getOrBuildFromSamples (samp.data(), 4, nullptr, &hit);
    const int restored = ::setrlimit (RLIMIT_NOFILE, &saved);
    CHECK_EQ (restored, 0);
    CHECK (built != nullptr && ! hit);
    CHECK (readRawBytes (cacheFile) == written);
    built.reset();
    auto cached = reg.getOrBuildFromSamples (samp.data(), 4, nullptr, &hit);
    CHECK (cached != nullptr && hit);
}

TEST (wavetable_cache_stays_under_its_cap_with_writers_side_by_side)
{
    TempDir dir ("parallel");
    WavetableRegistry reg;
    reg.setCacheDirectory (dir.path.string());
    const std::vector<float> probe = makeTwoHarmonic (2, 1, 40);
    reg.getOrBuildFromSamples (probe.data(), 2).reset();
    const uint64_t cap = reg.cacheBytesOnDisk() * 5u;
    reg.setCacheMaxBytes (cap);
    std::vector<std::thread> writers;
    for (int w = 0; w < 4; ++w)
        writers.emplace_back ([&reg, w]
        {
            for (int i = 0; i < 6; ++i)
            {
                const std::vector<float> samp = makeTwoHarmonic (2, 2 + w, 10 + i);
                reg.getOrBuildFromSamples (samp.data(), 2).reset();
            }
        });
    for (std::thread& t : writers)
        t.join();
    CHECK_EQ (reg.cacheWriteCount(), static_cast<uint64_t> (25u));
    CHECK (reg.cacheBytesOnDisk() > 0u);
    CHECK (reg.cacheBytesOnDisk() <= cap);
}

TEST (wavetable_cache_corrupt_truncated_and_version_mismatch_rebuilt)
{
    TempDir dir ("corrupt");
    WavetableRegistry reg;
    reg.setCacheDirectory (dir.path.string());

    const std::vector<float> samp = makeTwoHarmonic (16, 1, 4);
    const std::string key = WavetableRegistry::keyForSamples (samp.data(), 16);
    const std::filesystem::path cacheFile = dir.path / (key + ".sbwt");

    bool fromCache = false;
    auto wt = reg.getOrBuildFromSamples (samp.data(), 16, nullptr, &fromCache);
    CHECK (wt && ! fromCache);
    const std::vector<uint8_t> goodBytes = readRawBytes (cacheFile);
    if (! CHECK (goodBytes.size() > 148u)) return;
    wt.reset();

    auto verifyRefusedAndRebuilt = [&] (const char* label, std::vector<uint8_t> badBytes)
    {
        writeRawBytes (cacheFile, badBytes);
        bool hit = true;
        auto rebuilt = reg.getOrBuildFromSamples (samp.data(), 16, nullptr, &hit);
        if (! CHECK (rebuilt != nullptr && ! hit))
            std::printf ("    failed corruption case: %s\n", label);
        // After rebuild, valid file is back on disk and hits next time
        rebuilt.reset();
        bool hitAfter = false;
        auto cachedAgain = reg.getOrBuildFromSamples (samp.data(), 16, nullptr, &hitAfter);
        if (! CHECK (cachedAgain != nullptr && hitAfter))
            std::printf ("    failed re-hit after rebuild: %s\n", label);
    };

    // 1. Magic mismatch
    {
        auto b = goodBytes;
        b[0] = 'X';
        verifyRefusedAndRebuilt ("bad_magic", std::move (b));
    }
    // 2. Format version mismatch
    {
        auto b = goodBytes;
        b[4] = 99;
        verifyRefusedAndRebuilt ("wrong_version", std::move (b));
    }
    // 3. Key hex mismatch in header
    {
        auto b = goodBytes;
        b[8] = (b[8] == '0') ? '1' : '0';
        verifyRefusedAndRebuilt ("wrong_key", std::move (b));
    }
    // 4. Truncated file
    {
        auto b = goodBytes;
        b.resize (b.size() / 2u);
        verifyRefusedAndRebuilt ("truncated", std::move (b));
    }
    // 5. Trailing garbage bytes
    {
        auto b = goodBytes;
        b.push_back (0xAA);
        verifyRefusedAndRebuilt ("trailing_bytes", std::move (b));
    }
    {
        auto b = goodBytes;
        b[144] = 1u; // a stored source spectrum has exactly kCycle coefficients per kept key
        verifyRefusedAndRebuilt ("invalid_spectrum_count", std::move (b));
    }
    // 6. Payload bit flip (SHA-256 mismatch)
    {
        auto b = goodBytes;
        b.back() ^= 0x01u;
        verifyRefusedAndRebuilt ("payload_sha_mismatch", std::move (b));
    }
}

TEST (wavetable_cache_lru_eviction)
{
    TempDir dir ("lru");
    WavetableRegistry reg;
    reg.setCacheDirectory (dir.path.string());

    const std::vector<float> s1 = makeTwoHarmonic (4, 1, 2);
    const std::vector<float> s2 = makeTwoHarmonic (4, 1, 3);
    const std::vector<float> s3 = makeTwoHarmonic (4, 1, 4);
    const std::string k1 = WavetableRegistry::keyForSamples (s1.data(), 4);
    const std::string k2 = WavetableRegistry::keyForSamples (s2.data(), 4);
    const std::string k3 = WavetableRegistry::keyForSamples (s3.data(), 4);
    const auto p1 = dir.path / (k1 + ".sbwt");
    const auto p2 = dir.path / (k2 + ".sbwt");
    const auto p3 = dir.path / (k3 + ".sbwt");

    // Build 1 and 2 uncapped first to measure exact file size
    auto w1 = reg.getOrBuildFromSamples (s1.data(), 4);
    auto w2 = reg.getOrBuildFromSamples (s2.data(), 4);
    CHECK (w1 && w2);
    const uint64_t sz1 = std::filesystem::file_size (p1);
    const uint64_t sz2 = std::filesystem::file_size (p2);
    w1.reset();
    w2.reset();

    // Give p1 an older mtime than p2, then hit p1 so p1 becomes newer than p2 (LRU order: p2 oldest, p1 newer)
    const auto now = std::filesystem::file_time_type::clock::now();
    std::filesystem::last_write_time (p1, now - std::chrono::seconds (60));
    std::filesystem::last_write_time (p2, now - std::chrono::seconds (30));

    bool hit1 = false;
    w1 = reg.getOrBuildFromSamples (s1.data(), 4, nullptr, &hit1);
    CHECK (w1 && hit1);
    w1.reset();

    // Set cap to fit 2 tables (p1 + p3), not 3
    const uint64_t cap = sz1 + sz2 + 128u;
    reg.setCacheMaxBytes (cap);
    CHECK_EQ (reg.cacheMaxBytes(), cap);

    // Ensure p1 mtime is strictly newer than p2 even on coarse filesystems
    std::filesystem::last_write_time (p2, now - std::chrono::seconds (30));
    std::filesystem::last_write_time (p1, now - std::chrono::seconds (5));

    auto w3 = reg.getOrBuildFromSamples (s3.data(), 4);
    CHECK (w3);
    w3.reset();

    // p2 (oldest unused) must be evicted; p1 (recently hit) and p3 (just written) must remain
    CHECK (! std::filesystem::exists (p2));
    CHECK (std::filesystem::exists (p1));
    CHECK (std::filesystem::exists (p3));
    CHECK (reg.cacheBytesOnDisk() <= cap);
}

TEST (wavetable_cache_256f_build_vs_load_timing)
{
    TempDir dir ("bench256");
    WavetableRegistry reg;
    reg.setCacheDirectory (dir.path.string());

    const std::vector<float> sweep256 = makeSmoothSweep (256);
    const std::string key = WavetableRegistry::keyForSamples (sweep256.data(), 256);
    const std::filesystem::path cacheFile = dir.path / (key + ".sbwt");

    double buildBest = 1.0e9, buildSum = 0.0;
    size_t ramBytes = 0;
    int keptKeys = 0;
    for (int r = 0; r < 5; ++r)
    {
        std::error_code ec;
        std::filesystem::remove (cacheFile, ec);
        reg.clearForTests();

        const auto t0 = std::chrono::steady_clock::now();
        bool cached = true;
        auto wt = reg.getOrBuildFromSamples (sweep256.data(), 256, nullptr, &cached);
        const auto t1 = std::chrono::steady_clock::now();
        CHECK (wt != nullptr && ! cached);
        ramBytes = wt->memoryBytes();
        keptKeys = wt->numKeys();
        const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
        buildBest = std::min (buildBest, ms);
        buildSum += ms;
    }

    const uint64_t diskBytes = std::filesystem::file_size (cacheFile);

    double loadBest = 1.0e9, loadSum = 0.0;
    for (int r = 0; r < 5; ++r)
    {
        reg.clearForTests(); // drops RAM weak_ptr entry without deleting disk cache file
        const auto t0 = std::chrono::steady_clock::now();
        bool cached = false;
        auto wt = reg.getOrBuildFromSamples (sweep256.data(), 256, nullptr, &cached);
        const auto t1 = std::chrono::steady_clock::now();
        CHECK (wt != nullptr && cached);
        const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
        loadBest = std::min (loadBest, ms);
        loadSum += ms;
    }

    std::printf ("INFO 256f smooth sweep cache: keys=%d ram_bytes=%zu disk_bytes=%llu "
                 "build_best_ms=%.2f build_mean_ms=%.2f cache_load_best_ms=%.2f cache_load_mean_ms=%.2f speedup=%.1fx\n",
                 keptKeys, ramBytes, static_cast<unsigned long long> (diskBytes),
                 buildBest, buildSum / 5.0, loadBest, loadSum / 5.0,
                 buildBest / std::max (loadBest, 0.001));
    CHECK (loadBest < buildBest);
}
