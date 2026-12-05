// SynthyBoy - core: engine factory (the own engine).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/engine.h"

namespace synthyboy
{
std::unique_ptr<IEngine> createEngine()
{
    return createOwnEngine();
}
} // namespace synthyboy
