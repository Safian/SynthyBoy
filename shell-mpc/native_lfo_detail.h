// SynthyBoy - native Point Mod controls of the Shape Editor.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "native_lfo_editor.h"

namespace synthyboy_mpc::nativeui::lfodetail
{
enum View { Hidden, PointMod, LastView = PointMod };
// Contiguous skin ranges: REMOVE starts at MixedSources, AMOUNT starts at Assigned.
enum PointState { NoPoints, NoMod, MixedSources, Assigned, MixedAmounts, LastPointState = MixedAmounts };
enum Field { Target, Amount, Remove, Offset, kCount };
constexpr int kViewHandle = 0, kPointBase = 1, kPointState = 4, kOffsetHandle = 5, kHandles = 6;
constexpr int fieldHandle (int field) noexcept { return field == Offset ? kOffsetHandle : kPointBase + field; }
constexpr int handleField (int handle) noexcept
{
    return handle == kOffsetHandle ? Offset : handle >= kPointBase && handle < kPointState ? handle - kPointBase : -1;
}
constexpr const char* kPointNames[] { "MODULATE", "AMOUNT", "REMOVE", "OFFSET" };
constexpr const char* kPointTargets[] { "TIME", "LEVEL", "CURVE" };

struct Context
{
    View view = Hidden;
    lfoeditor::Context editor {};
    int pointTarget = 0, pointSource = 0;

    bool operator== (const Context& other) const noexcept
    {
        return view == other.view && editor == other.editor && pointTarget == other.pointTarget && pointSource == other.pointSource;
    }
};

struct State
{
    Context context;
    PointState point = NoPoints;
    uint16_t fields = 0;
    std::array<float, kCount> values {};

    bool allows (int field) const noexcept
    {
        return field >= 0 && field < kCount && (fields & (1 << field)) != 0;
    }
    FxCell cell (int field) const noexcept
    {
        return allows (field) ? FxCell { field, context.editor.owner, kFxDial } : FxCell {};
    }
};

inline lfoeditor::Range rangeOf (int field) noexcept
{
    if (field == Target)
        return { 0, 2 };
    if (field == Amount)
        return { -101, 100 };  // -101 is the displayed mixed/empty sentinel
    if (field == Offset)
        return { -151, 150 };  // percent (kMaxPointModOffset); -151 likewise
    return {};
}

class Bank : public NativeCellBank<kCount>
{
public:
    struct Display
    {
        View view = Hidden;
        PointState point = NoPoints;
    };

    void publish (const State& next) noexcept
    {
        if (! (context_ == next.context))
            invalidate();
        context_ = next.context;
        std::array<FxCell, kCount> cells {};
        for (int field = 0; field < kCount; ++field)
        {
            values_[field].store (next.values[field], std::memory_order_relaxed);
            cells[field] = next.cell (field);
        }
        NativeCellBank<kCount>::publish (context_.view, cells.data());
        display_.store (static_cast<unsigned> (context_.view | (next.point << 2)), std::memory_order_release);
    }

    Display display() const noexcept
    {
        const auto bits = display_.load (std::memory_order_acquire);
        return { static_cast<View> (bits & 3u), static_cast<PointState> ((bits >> 2) & 7u) };
    }

    float value (int field) const noexcept { return values_[field].load (std::memory_order_relaxed); }
    float displayValue (int field) const noexcept
    {
        float pending = 0.0f;
        if (field >= 0 && field < kCount && field != Remove && peekPending (at (field), pending))
            return pending;
        return value (field);
    }

    bool take (const State& expected, int field, float& value) noexcept
    {
        return NativeCellBank<kCount>::take (field, context_ == expected.context ? expected.cell (field) : FxCell {}, value);
    }

private:
    Context context_; // the overlay thread owns the binding context
    std::atomic<unsigned> display_ { 0 };
    std::atomic<float> values_[kCount] {};
};
}
