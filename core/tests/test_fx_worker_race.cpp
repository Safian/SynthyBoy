// SynthyBoy - engine test: the effect module builder thread against the audio thread (the race itself is seen by ThreadSanitizer, scripts/test-sanitizers.sh tsan; every build checks that the note sounds, finite, through the slot while the threads run).
// The builder thread (SynthEngine::startFxWorker -> FxPool::typeChanged) must not read what only the audio thread owns (FxPool::Slot::cur, written by FxChain::configureSlot when it takes a
// fresh module over). A TSan run of shell-mpc/tests/stub_host reported exactly this pair (fx_chain.cpp:134 read on the builder thread against fx_chain.cpp:254 write on the audio thread).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <atomic>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

#include "synthyboy/engine.h"
#include "synthyboy/params.h"
#include <new>
#include "fx/fx_module.h"
#include "synthyboy/quality.h"
#include "test_runner.h"
#include "test_util.h"

using namespace synthyboy;

namespace
{
void setKey (IEngine& e, const char* key, float v)
{
    const ParamInfo* p = findParamByKey (key);
    CHECK (p != nullptr);
    if (p != nullptr)
        e.setParam (p->id, v);
}
} // namespace

// A control thread sets the same type key again and again (every set wakes the builder thread, which asks typeChanged () whether the slot has its module yet) while the audio thread
// processes and takes the freshly built module over. Without a handoff between the two the builder's read of the slot's current module races with the audio thread's write.
TEST (fx_builder_thread_and_audio_thread_do_not_race_on_the_slot_module)
{
    for (int round = 0; round < sbtest::scaled (20, 6); ++round)
    {
        auto e = createEngine();
        setKey (*e, "osc2.on", 0.0f);
        setKey (*e, "filter1.on", 0.0f);
        Quality q;
        q.realtime = true;
        e->prepare (48000.0, 128, q);   // starts the builder thread
        e->readyContent();
        setKey (*e, "fxi01.on", 1.0f);
        setKey (*e, "fxi01.p01", 1.0f);
        setKey (*e, "fxi01.p02", 1.0f);

        std::atomic<bool> done { false };
        std::thread control ([&]
        {
            while (! done.load (std::memory_order_acquire))
            {
                setKey (*e, "fxi01.type", 4.0f);   // Distortion; the same value again: the builder finds the type already seen and looks at the slot
                std::this_thread::sleep_for (std::chrono::microseconds (100));
            }
        });

        std::vector<float> l (128), r (128);
        bool finite = true;
        float peak = 0.0f;
        for (int blk = 0; blk < 300; ++blk)
        {
            std::vector<Event> ev;
            if (blk == 0)
                ev.push_back (sbtest::noteOn (0, 48));
            e->process (ev.data(), static_cast<int> (ev.size()), l.data(), r.data(), 128);
            for (int i = 0; i < 128; ++i)
            {
                finite = finite && std::isfinite (l[static_cast<size_t> (i)]);
                peak = std::max (peak, std::fabs (l[static_cast<size_t> (i)]));
            }
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
        done.store (true, std::memory_order_release);
        control.join();
        CHECK (finite);
        CHECK (peak > 0.0f); // the note sounds through the slot while the two threads run: the audio path was not starved or reset
    }
}

namespace
{
std::atomic<int> gThrowingJobs { 0 };
std::atomic<int> gLaterJobs { 0 };
void throwingJob (void*) { gThrowingJobs.fetch_add (1); throw std::bad_alloc(); }
void laterJob (void*) { gLaterJobs.fetch_add (1); }
} // namespace

// A job that throws (an allocation failure while a Convolve is built) must not end the helper thread or the process: the jobs queued after it still run.
TEST (fx_worker_survives_a_throwing_job)
{
    auto& w = synth::FxWorker::instance();
    CHECK (w.submit (&throwingJob, nullptr));
    CHECK (w.submit (&laterJob, nullptr));
    for (int i = 0; i < 500 && gLaterJobs.load() == 0; ++i)
        std::this_thread::sleep_for (std::chrono::milliseconds (10));
    CHECK (gThrowingJobs.load() == 1);
    CHECK (gLaterJobs.load() == 1);
}
