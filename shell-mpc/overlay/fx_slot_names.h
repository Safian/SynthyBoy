// SynthyBoy - MPC overlay: the names of the parameters of the effect slots as modulation targets. A slot parameter ("FX Slot 02 P05") has no name of its own: it is what the effect in the slot makes of it
// ("EQ Low Gain", for the second EQ of the instrument "EQ 2 Low Gain"). Pure: no OS headers.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>

#include "synthyboy/fx_types.h"
#include "synthyboy/params.h"

namespace synthyboy_mpc { namespace overlay {

/** What the effect slots of one instance hold: the type, and the place among the effects of the same type in reading order (Main, Bus 1, Bus 2, each in chain order). */
class FxSlots
{
public:
    /** `plain (index)` is the plain value of a parameter. Returns true when something changed. */
    template <class Plain>
    bool load (const Plain& plain) noexcept
    {
        std::array<int8_t, synthyboy::kNumFxInstances> type {}, place {};
        std::array<int, synthyboy::kNumFxInstances> at {};
        for (int s = 0; s < synthyboy::kNumFxInstances; ++s)
        {
            const auto& keys = synthyboy::fxInstanceKeys (s);
            const int t = whole (plain (keys.type));
            type[idx (s)] = static_cast<int8_t> (t > 0 && t < synthyboy::kNumFxInstanceTypes ? t : 0);
            if (type[idx (s)] != 0)
                at[idx (s)] = (whole (plain (keys.rack)) * (synthyboy::kFxOrderMax + 1) + whole (plain (keys.order))) * synthyboy::kNumFxInstances + s;
        }
        for (int s = 0; s < synthyboy::kNumFxInstances; ++s)
            for (int other = 0; other < synthyboy::kNumFxInstances; ++other)
                if (type[idx (s)] != 0 && type[idx (other)] == type[idx (s)] && at[idx (other)] < at[idx (s)])
                    ++place[idx (s)];
        const bool changed = type != type_ || place != place_;
        type_ = type;
        place_ = place;
        return changed;
    }

    /** Equal slots have equal keys (lists and reports made with the names). */
    uint64_t key() const noexcept
    {
        uint64_t h = 14695981039346656037ull;
        for (size_t s = 0; s < type_.size(); ++s)
            h = ((h ^ static_cast<uint8_t> (type_[s])) * 1099511628211ull ^ static_cast<uint8_t> (place_[s])) * 1099511628211ull;
        return h;
    }

    /** The parameter is one of an effect slot. */
    static bool isSlotValue (int param) noexcept
    {
        int slot = 0, number = -1;
        return param >= 0 && synthyboy::fxInstanceOfParam (static_cast<size_t> (param), slot, number) && number >= 0;
    }

    /** The slot parameter has a function in the effect the slot holds, one a modulation may move. */
    bool used (int param) const noexcept
    {
        int slot = 0, number = -1;
        if (param < 0 || ! synthyboy::fxInstanceOfParam (static_cast<size_t> (param), slot, number) || number < 0 || type_[idx (slot)] == 0)
            return false;
        const auto* source = synthyboy::fxInstanceSource (type_[idx (slot)], number);
        return source != nullptr && (source->flags & synthyboy::kParamModulatable) != 0;
    }

    /** The name of the slot parameter, nullptr for any other parameter and for a slot without the effect. The text stays valid (each one is made once). */
    const char* name (int param) const
    {
        int slot = 0, number = -1;
        if (param < 0 || ! synthyboy::fxInstanceOfParam (static_cast<size_t> (param), slot, number) || number < 0 || type_[idx (slot)] == 0)
            return nullptr;
        const int type = type_[idx (slot)], place = place_[idx (slot)];
        const auto* source = synthyboy::fxInstanceSource (type, number);
        if (source == nullptr)
            return nullptr;
        if (place == 0)
            return source->name;
        static std::array<std::atomic<const std::string*>, static_cast<size_t> (synthyboy::kNumFxInstanceTypes) * synthyboy::kFxInstanceParams * synthyboy::kNumFxInstances> texts {};
        auto& text = texts[static_cast<size_t> ((type * synthyboy::kFxInstanceParams + number) * synthyboy::kNumFxInstances + place)];
        const std::string* made = text.load (std::memory_order_acquire);
        if (made == nullptr)
        {
            auto fresh = std::make_unique<const std::string> (numbered (source->name, synthyboy::fxTypeName (type), place + 1));
            if (text.compare_exchange_strong (made, fresh.get(), std::memory_order_acq_rel, std::memory_order_acquire))
                made = fresh.release();
        }
        return made->c_str();
    }

private:
    static size_t idx (int s) noexcept { return static_cast<size_t> (s); }
    static int whole (float v) noexcept { return static_cast<int> (v + 0.5f); }
    /** "EQ Low Gain", "EQ", 2 -> "EQ 2 Low Gain": the number follows the name of the effect, else its first word ("Hyper Rate" of "Hyper/Dimension"). */
    static std::string numbered (const char* name, const char* effect, int number)
    {
        std::string s = name;
        const size_t whole = std::strlen (effect);
        const bool starts = s.size() > whole && s.compare (0, whole, effect) == 0 && s[whole] == ' ';
        const size_t cut = starts ? whole : std::min (s.find (' '), s.size());
        return s.insert (cut, " " + std::to_string (number));
    }

    std::array<int8_t, synthyboy::kNumFxInstances> type_ {}, place_ {};
};

}} // namespace synthyboy_mpc::overlay
