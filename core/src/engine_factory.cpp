// SynthyBoy - core: engine factory (the engine).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "synthyboy/engine.h"

namespace synthyboy
{
std::unique_ptr<IEngine> createEngine()
{
    return createSynthEngine();
}
} // namespace synthyboy
