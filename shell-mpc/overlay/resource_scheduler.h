// SynthyBoy - MPC overlay: adaptive frame-budget and resource scheduler (`ResourceScheduler`).
// Distributes display-thread scene-build work across Active, Loading, and Idle phases so
// static pages do not waste CPU rebuilding and hashing identical scenes every 12-33 ms, and
// heavy background work (wavetable build / content load) gets priority.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstdint>

namespace synthyboy_mpc { namespace overlay {

class ResourceScheduler
{
public:
    enum class Mode : uint8_t
    {
        Active = 0,   // user touch or recent scene change -> full rate
        Loading = 1,  // background build/decode active -> throttle non-critical rebuilds
        Idle = 2,     // steady static screen -> probe at reduced cadence
    };

    static constexpr double kActiveHoldMs = 250.0;
    static constexpr double kIdleProbeMs = 80.0;
    static constexpr double kLoadingProbeMs = 95.0;

    struct Stats
    {
        uint64_t rebuilds = 0;
        uint64_t skipped = 0;
        Mode mode = Mode::Active;
    };

    /** Decide whether the view should rebuild and hash its scene on this tick.
        Always rebuilds when `force` is true (first frame, gesture down, loader state changed,
        panelEdgeX changed, or explicit invalidation). */
    bool shouldRebuild (double nowMs, bool force, bool fingerDown, bool loading) noexcept
    {
        if (force || fingerDown || ! hasBuilt_)
        {
            mode_ = loading ? Mode::Loading : Mode::Active;
            lastBuildMs_ = nowMs;
            if (fingerDown || force)
                lastActivityMs_ = nowMs;
            hasBuilt_ = true;
            ++stats_.rebuilds;
            stats_.mode = mode_;
            return true;
        }

        const double sinceActivity = nowMs - lastActivityMs_;
        if (loading)
            mode_ = Mode::Loading;
        else if (sinceActivity < kActiveHoldMs)
            mode_ = Mode::Active;
        else
            mode_ = Mode::Idle;

        stats_.mode = mode_;
        const double minInterval = (mode_ == Mode::Active)  ? 0.0
                                 : (mode_ == Mode::Loading) ? kLoadingProbeMs
                                                            : kIdleProbeMs;
        if (minInterval > 0.0 && (nowMs - lastBuildMs_) < minInterval)
        {
            ++stats_.skipped;
            return false;
        }

        lastBuildMs_ = nowMs;
        ++stats_.rebuilds;
        return true;
    }

    /** Notify the scheduler that the scene hash actually changed (keeps Active cadence). */
    void noteChange (double nowMs) noexcept
    {
        lastActivityMs_ = nowMs;
    }

    void reset() noexcept
    {
        hasBuilt_ = false;
        lastBuildMs_ = -1.0e9;
        lastActivityMs_ = -1.0e9;
        mode_ = Mode::Active;
        stats_.mode = mode_;
    }

    Mode mode() const noexcept { return mode_; }
    Stats stats() const noexcept { return stats_; }

private:
    bool hasBuilt_ = false;
    double lastBuildMs_ = -1.0e9;
    double lastActivityMs_ = -1.0e9;
    Mode mode_ = Mode::Active;
    Stats stats_ {};
};

}} // namespace synthyboy_mpc::overlay
