// SynthyBoy - engine tests: the X-Shaper curve tables of the ContentSet.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>

#include "osc/content_set.h"
#include "synthyboy/content_state.h"
#include "test_runner.h"

using namespace synthyboy;

TEST (alias_shaper_tables_sample_the_drawn_curves)
{
    StateContent c;
    c.shaperA = { ContentPoint (0.0f, 0.0f), ContentPoint (0.5f, 0.8f), ContentPoint (1.0f, 1.0f) };
    const auto set = synth::ContentSet::build (c, nullptr);
    CHECK_EQ (set->shaper[0].size(), 513u);
    CHECK_EQ (set->shaper[0][0], 0.0f);
    CHECK_EQ (set->shaper[0][256], 0.8f);
    CHECK_EQ (set->shaper[0][512], 1.0f);
    CHECK_NEAR (set->shaper[0][128], 0.4, 1e-6);
    // B is not drawn: the identity (empty)
    CHECK (set->shaper[1].empty());
}

TEST (alias_shaper_tables_one_point_curve_is_the_identity)
{
    StateContent c;
    c.shaperB = { ContentPoint (0.5f, 0.5f) };
    const auto set = synth::ContentSet::build (c, nullptr);
    CHECK (set->shaper[1].empty());
}
