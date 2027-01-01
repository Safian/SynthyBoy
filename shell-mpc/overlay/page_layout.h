// SynthyBoy - MPC overlay: the one row layout helper of the pages' native-cell geometry (a row of cells, some of a fixed width, the rest sharing the free width by weight). Pure arithmetic on rectangles: no control, no drawing.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>

#include "../ui/model.h"

namespace synthyboy_mpc { namespace overlay { namespace pagegeo {

constexpr int kGap = 4;   // the gap between two cells of a row

/** Lays out `n` cells in the row `r` with `gap` between them: a cell with fixed[i] > 0 has exactly that width, the others share the rest in proportion to weight[i]. */
inline void layoutRow (const ui::Rect& r, const int* fixed, const int* weight, int n, int gap, ui::Rect* out) noexcept
{
    int fixedSum = 0, weightSum = 0;
    for (int i = 0; i < n; ++i)
    {
        fixedSum += fixed[i] > 0 ? fixed[i] : 0;
        weightSum += fixed[i] > 0 ? 0 : weight[i];
    }
    const int free = std::max (0, r.w - fixedSum - gap * (n - 1));
    int x = r.x, usedWeight = 0;
    for (int i = 0; i < n; ++i)
    {
        int w;
        if (fixed[i] > 0)
            w = fixed[i];
        else
        {
            const int before = weightSum > 0 ? free * usedWeight / weightSum : 0;
            usedWeight += weight[i];
            w = (weightSum > 0 ? free * usedWeight / weightSum : 0) - before;
        }
        out[i] = { x, r.y, std::max (0, std::min (w, r.right() - x)), r.h };
        x += w + gap;
    }
}

}}} // namespace synthyboy_mpc::overlay::pagegeo
