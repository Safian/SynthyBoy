// Edit this file directly.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>

#include "native_play_osc.h"

namespace synthyboy_mpc::nativeui::playoscui
{
struct ContractRect { int x, y, w, h; };

inline constexpr ContractRect kOutput { 222, 450, 200, 168 }, kLevel { 14, 450, 200, 168 };
inline constexpr std::array<ContractRect, kFields> kAbcContractRects {{ { 6, 10, 56, 56 }, { 350, 10, 72, 56 }, {}, { 14, 382, 408, 60 }, kOutput, kLevel }};
inline constexpr std::array<ContractRect, kFields> kNoiseContractRects {{ { 6, 10, 56, 56 }, { 350, 10, 72, 56 }, {}, kOutput, {}, kLevel }};

constexpr ContractRect contractRect (int layout, int field) noexcept
{
    if (field < 0 || field >= kFields)
        return {};
    return layout == Noise ? kNoiseContractRects[field] : kAbcContractRects[field];
}
} // namespace synthyboy_mpc::nativeui::playoscui
