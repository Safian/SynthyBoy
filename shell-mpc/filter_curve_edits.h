// SynthyBoy - generation-bound edits of the drawings of the two PZ SVF voice filters.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>

#include "synthyboy/content_state.h"

namespace synthyboy_mpc
{
class FilterCurveEdits
{
public:
    using Graphs = decltype (synthyboy::ContentFilterDrawing::graphs);
    struct Edit
    {
        std::optional<Graphs> graphs;
        uint64_t generation = 0;
    };
    using Batch = std::array<Edit, 2>;

    void post (int filter, const Graphs& graphs, uint64_t generation)
    {
        if (filter < 1 || filter > 2)
            return;
        std::lock_guard<std::mutex> guard (mutex_);
        pending_[static_cast<size_t> (filter - 1)] = { graphs, generation };
    }

    bool read (bool consume, Batch& out)
    {
        std::lock_guard<std::mutex> guard (mutex_);
        if (! pending_[0].graphs && ! pending_[1].graphs)
            return false;
        out = consume ? std::exchange (pending_, {}) : pending_;
        return true;
    }

    template <class Editable>
    static bool apply (synthyboy::StateContent& content, Batch&& queued, uint64_t generation, Editable&& editable)
    {
        bool changed = false;
        for (int i = 0; i < 2; ++i)
        {
            auto& edit = queued[i];
            if (! edit.graphs || edit.generation != generation || ! editable (i + 1))
                continue;
            const char* key = i == 0 ? "filter1" : "filter2";
            const auto found = std::find_if (content.filterDrawings.begin(), content.filterDrawings.end(),
                                             [key] (const auto& old) { return old.filter == key; });
            if (found == content.filterDrawings.end())
                content.filterDrawings.push_back ({ key, *edit.graphs });
            else
                found->graphs = *edit.graphs;
            changed = true;
        }
        return changed;
    }

private:
    std::mutex mutex_;
    Batch pending_;
};
} // namespace synthyboy_mpc
