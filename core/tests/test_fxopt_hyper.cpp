// SynthyBoy - own engine tests: Hyper / Dimension keeps one delay buffer (memory bound).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdio>

#include "synthyboy/fx/hyper_dimension.h"
#include "test_runner.h"

TEST (fxopt_hyper_memory)
{
    synthyboy::fx::HyperDimension effect;
    effect.prepare (44100.0, 128);
    std::printf ("    Hyper / Dimension memory %zu bytes\n", effect.memoryBytes());
    CHECK (effect.memoryBytes() <= 17000u);
}
