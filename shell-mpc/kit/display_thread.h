// MpcKit - the DISPLAY THREAD of a plugin: a normal-priority thread (never the audio thread) that tells the host what changed since the last look - a parameter a overlay page wrote, a Q proxy whose
// target moved, the instance frame of "Overlay Instance", a live display value - with audioMasterAutomate / audioMasterUpdateDisplay. The plugin REGISTERS its features; the class runs them in order once
// a tick, each inside a PollGuard (shell-mpc/poll_guard.h): an exception is caught, counted, written to the status file and, five times in a row, switches that feature off - it never leaves the thread
// (std::terminate would end the MPC application). The thread sleeps on a fixed grid of kPeriod.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
//     mpckit::DisplayThread display (this, "my-display");
//     display.add ("overlay report", [&] { ... audioMasterAutomate ... });
//     display.add ("Q proxies", [&] { qBank.poll (reportQ, reportReal, groupChanged); });
//     thread = std::thread ([&] { display.run ([&] { return stop.load(); }, [&] { return hostKnows.load(); }); });
//
// WHY THE TWO CALLBACKS OF run (): `stop` ends the thread (checked after every sleep, so a stop is answered within one period); `ready` says the host has called the plugin at least once (before that the host may
// not hold the effect's pointer yet: no callback into it): while it is false the tick is skipped and the grid goes on.
//
// THREADS. add / addUnguarded before run (); run () on the display thread only.
//
// NO DEPENDENCY on the synthesizer engine of SynthyBoy.
#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

#include "../poll_guard.h"
#include "../thread_policy.h"

namespace mpckit {

class DisplayThread
{
public:
    /** The period of the tick grid: the only one the plugin uses (the LFO cursor feature, which asked for a short period while a voice sounded, is gone). */
    static constexpr std::chrono::milliseconds kPeriod { 100 };

    /** `owner` tells the instances apart in the status file, `threadName` is the name of the thread (at most 15 characters on Linux). */
    DisplayThread (const void* owner, const char* threadName) : owner_ (owner), name_ (threadName) {}

    /** A feature: `tick` runs inside a PollGuard named `name` once per tick, in the order the features were added. */
    void add (const char* name, std::function<void()> tick)
    {
        features_.push_back (std::make_unique<Feature> (name, owner_, std::move (tick)));
    }
    /** A step that is not guarded (it cannot throw, or catches for itself): runs in its place in the order. */
    void addUnguarded (std::function<void()> tick) { features_.push_back (std::make_unique<Feature> (nullptr, owner_, std::move (tick))); }


    /** The thread's whole life: own scheduling (normal policy, nice 0: not lower than normal, because this thread holds host locks while it is inside a callback), then the grid of ticks until `stop` returns true. */
    void run (const std::function<bool()>& stop, const std::function<bool()>& ready)
    {
        synthyboy_mpc::useNormalScheduling (0, name_);
        auto next = std::chrono::steady_clock::now();
        while (! stop())
        {
            next += kPeriod;
            const auto now = std::chrono::steady_clock::now();
            if (next < now)
                next = now;   // a tick that was late (a host call blocked): no catch-up burst of calls, one tick now and the grid goes on from here
            std::this_thread::sleep_until (next);
            if (stop())
                break;
            if (! ready())
                continue;
            tick();
        }
    }

    /** One tick: every feature once, in order (run () does it; the tests do it without a thread). */
    void tick()
    {
        for (const std::unique_ptr<Feature>& f : features_)
        {
            if (f->guarded)
                f->guard.run (f->fn);
            else
                f->fn();
        }
    }

    /** How often feature `index` (in the order added) failed, and whether it is switched off (for the tests and the status). */
    long failures (size_t index) const noexcept { return index < features_.size() ? features_[index]->guard.failures : 0; }
    bool off (size_t index) const noexcept { return index < features_.size() && features_[index]->guard.off; }

private:
    struct Feature
    {
        Feature (const char* featureName, const void* owner, std::function<void()> tickFn) : guarded (featureName != nullptr), guard (featureName != nullptr ? featureName : "", owner), fn (std::move (tickFn)) {}
        bool guarded;
        synthyboy_mpc::PollGuard guard;
        std::function<void()> fn;
    };

    const void* owner_;
    const char* name_;
    std::vector<std::unique_ptr<Feature>> features_;
};

} // namespace mpckit
