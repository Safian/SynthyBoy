// SynthyBoy - the drawing of a PZ SVF filter as the content section keeps it, made ready for the filter and for the displays.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "synthyboy/content_state.h"
#include "synthyboy/filters/pole_zero.h"

namespace synthyboy
{
inline void poleZeroGraphsOf (const ContentFilterDrawing& drawing, filters::PoleZeroGraphs& out) noexcept
{
    static_assert (kFilterDrawingGraphs == filters::PoleZeroGraphs::kGraphs && kFilterDrawingSections == filters::PoleZeroGraph::kSections);
    for (int g = 0; g < kFilterDrawingGraphs; ++g)
    {
        const ContentFilterGraph& from = drawing.graphs[static_cast<size_t> (g)];
        out.graph[g].gain = from.gain;
        for (int s = 0; s < kFilterDrawingSections; ++s)
        {
            const ContentFilterSection& x = from.sections[static_cast<size_t> (s)];
            out.graph[g].section[s] = { static_cast<filters::PoleZeroKind> (x.kind), x.poleFreq, x.poleReso, x.zeroFreq, x.zeroReso };
        }
    }
    out.stamp();
}
} // namespace synthyboy
