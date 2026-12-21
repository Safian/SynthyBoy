// SynthyBoy - MPC overlay: shared helpers for overlay views (ParamGroup, ComputeBudget, msSince).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>
#include <vector>

#include "instance_view.h"

namespace synthyboy_mpc { namespace overlay {

/** The share of one core a view's own computations may use while its data moves, and the least gap between two of them. */
constexpr double kViewBudget = 0.08;
constexpr double kViewMinGapMs = 15.0;

/** What the LFO and the oscillator views share: the parameters of one group (every key that starts with `prefix`), their change detection and the budget of recomputes. */
class ParamGroup
{
public:
    explicit ParamGroup (const std::string& prefix)
    {
        const synthyboy::ParamInfo* table = synthyboy::paramTable();
        for (size_t i = 0; i < synthyboy::paramCount(); ++i)
            if (std::strncmp (table[i].key, prefix.c_str(), prefix.size()) == 0)
                idx_.push_back (static_cast<int> (i));
        values_ = synthyboy::ParamValues::defaults();
        seen_.assign (idx_.size(), 0.0f);
    }
    /** Reads the group from the instance; true when any value differs from the one of the last accepted () call. */
    bool read (const IInstanceView& v)
    {
        bool changed = ! accepted_;
        for (size_t k = 0; k < idx_.size(); ++k)
        {
            const float x = v.param (idx_[k]);
            values_.plain[idx_[k]] = x;
            changed = changed || x != seen_[k];
        }
        return changed;
    }
    /** Changes in the last read, excluding one parameter that the consumer overrides. */
    bool changedExcept (int ignoredIndex) const noexcept
    {
        if (! accepted_)
            return true;
        for (size_t k = 0; k < idx_.size(); ++k)
            if (idx_[k] != ignoredIndex && values_.plain[idx_[k]] != seen_[k])
                return true;
        return false;
    }
    void accept() noexcept
    {
        for (size_t k = 0; k < idx_.size(); ++k)
            seen_[k] = values_.plain[idx_[k]];
        accepted_ = true;
    }
    const synthyboy::ParamValues& values() const noexcept { return values_; }
    synthyboy::ParamValues& values() noexcept { return values_; }
    float value (const char* key) const
    {
        const synthyboy::ParamInfo* p = synthyboy::findParamByKey (key);
        return p ? values_.plain[synthyboy::findParamIndex (p->id)] : 0.0f;
    }

private:
    std::vector<int> idx_;
    synthyboy::ParamValues values_;
    std::vector<float> seen_;
    bool accepted_ = false;
};

/** The gap rule of the full computations of a view: at least kViewMinGapMs and cost / kViewBudget after the last one. */
struct ComputeBudget
{
    double costMs = 0.0, lastMs = -1.0e9, fixedCostMs = -1.0;
    bool due (double nowMs) const noexcept { return nowMs - lastMs >= std::max (kViewMinGapMs, (fixedCostMs >= 0.0 ? fixedCostMs : costMs) / kViewBudget); }
    void spent (double nowMs, double ms) noexcept { costMs = lastMs < -1.0e8 ? ms : 0.7 * costMs + 0.3 * ms; lastMs = nowMs; }
};

inline double msSince (std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); }

}} // namespace synthyboy_mpc::overlay
