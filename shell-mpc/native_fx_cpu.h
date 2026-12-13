// SynthyBoy - the FX CPU marker flags of the skin: exact 0/1 handles that gate the marker pictures of the FX tab.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>

namespace synthyboy_mpc::nativeui::fxcpu
{
/** Handle `i` < kTiles: the effect in chain tile `i` (the eight visible tiles of the chain row) is bypassed by the FX CPU budget; handle kDisplay: the effect of the open panel is. Each one is exactly 0 or 1;
    the skin gates a picture on it with `IndexedEnabling/1/2/Parameter N` (components/native/fx_chain_tile, fx_panel). Read-only for the host. */
constexpr int kTiles = 8, kDisplay = kTiles, kHandles = kTiles + 1;

class Flags
{
public:
    /** `bits`: bit i = handle i. Called from the overlay thread. */
    void publish (uint32_t bits) noexcept { bits_.store (bits & ((1u << kHandles) - 1u), std::memory_order_release); }
    float value (int handle) const noexcept
    {
        return handle >= 0 && handle < kHandles && ((bits_.load (std::memory_order_acquire) >> handle) & 1u) != 0 ? 1.0f : 0.0f;
    }
    template <class Report>
    void poll (Report&& report) const
    {
        for (int handle = 0; handle < kHandles; ++handle)
            report (handle, value (handle));
    }

private:
    std::atomic<uint32_t> bits_ {};
};
}
