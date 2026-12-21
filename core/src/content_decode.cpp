// SynthyBoy - core: decoding of a state's content and the wavetable cache setup (see content_decode.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/content_decode.h"

#include <iterator>

#include "osc/content_set.h"
#include "osc/wavetable_registry.h"

namespace synthyboy
{
std::shared_ptr<const synth::ContentSet> decodeContent (const StateContent& content, const IContentStore* store)
{
    return std::shared_ptr<const synth::ContentSet> (synth::ContentSet::build (content, store));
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
    }
    return false;
}

bool contentImpulse (const synth::ContentSet& set, int& frames, double& rate)
{
    if (! set.impulse)
        return false;
    frames = set.impulse->frames;
    rate = set.impulse->rate;
    return true;
}

std::size_t contentBytes (const synth::ContentSet& set)
{
    return set.bytes;
}

void configureWavetableCache (const std::string& directory, bool asyncWrites, uint64_t maxBytes)
{
    auto& reg = synth::WavetableRegistry::instance();
    reg.setCacheMaxBytes (maxBytes);
    reg.setAsyncCacheWrites (asyncWrites);
    reg.setCacheDirectory (directory);
}
} // namespace synthyboy
