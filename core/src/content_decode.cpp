// SynthyBoy - core: decoding of a state's content and the wavetable cache setup (see content_decode.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/content_decode.h"

#include <iterator>

#include "osc/content_set.h"
#include "osc/wavetable_registry.h"

namespace synthyboy
{
std::shared_ptr<const synth::ContentSet> decodeContent (const StateContent& content, const IContentStore* store, const synth::ContentSet* previous)
{
    return std::shared_ptr<const synth::ContentSet> (synth::ContentSet::build (content, store, 0xFu, previous));
}

bool contentSlotUsable (const synth::ContentSet& set, ContentSlotKind kind, int slot)
{
    if (slot < 0)
        return false;
    const auto index = static_cast<std::size_t> (slot);
    switch (kind)
    {
        case ContentSlotKind::wavetable: return index < std::size (set.userTable) && set.userTable[index] != nullptr;
        case ContentSlotKind::sample: return index < std::size (set.sample) && set.sample[index].valid;
        case ContentSlotKind::multisample: return index < std::size (set.instrument) && set.instrument[index] && set.instrument[index]->numMissing() == 0;
        case ContentSlotKind::impulse: return index < std::size (set.impulse) && set.impulse[index] != nullptr;
    }
    return false;
}

const float* contentShaper (const synth::ContentSet& set, int curve)
{
    const auto& points = set.shaper[curve == 0 ? 0 : 1];
    return points.empty() ? nullptr : points.data();
}

std::size_t contentBytes (const synth::ContentSet& set)
{
    return set.bytes;
}

void configureWavetableCache (const std::string& directory, bool asyncWrites, uint64_t maxBytes, std::size_t retainedBytes)
{
    auto& reg = synth::WavetableRegistry::instance();
    reg.setCacheMaxBytes (maxBytes);
    reg.setAsyncCacheWrites (asyncWrites);
    reg.setCacheDirectory (directory);
    reg.setRetainedBytes (retainedBytes);
}
} // namespace synthyboy
