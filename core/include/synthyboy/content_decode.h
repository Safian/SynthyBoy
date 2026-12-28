// SynthyBoy - core: decoding of a state's content off the audio thread, and the process-wide cache of the decoded user wavetables (the shell's view of the engine's content set).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace synthyboy
{
struct StateContent;
class IContentStore;

namespace synth { struct ContentSet; }

/** What one slot of a decoded content set holds: of an oscillator, or a place of the impulses. */
enum class ContentSlotKind { wavetable, sample, multisample, impulse };

/** Decodes `content` with `store` (null store: only what needs no file) into the immutable set that `IEngine::setPreparedContent` takes over. What `previous` holds of the same files is
    shared, not decoded again (a Convolve whose impulse stays keeps its tail). Not real time. */
std::shared_ptr<const synth::ContentSet> decodeContent (const StateContent& content, const IContentStore* store, const synth::ContentSet* previous = nullptr);

/** True when oscillator slot `slot` (0 .. 3, also 4 for the noise sample; an impulse: its place 0 .. kMaxContentImpulses - 1) of `set` holds a usable item of `kind` (a multisample: every zone file present). */
bool contentSlotUsable (const synth::ContentSet& set, ContentSlotKind kind, int slot);

/** The drawn curve A (0) or B (1) of the X-Shaper held by `set`: 513 points, null = a straight line. */
const float* contentShaper (const synth::ContentSet& set, int curve);

/** The memory `set` holds, in bytes. */
std::size_t contentBytes (const synth::ContentSet& set);

/** Sets the directory of the process-wide on-disk wavetable cache (empty disables it), whether writes and startup maintenance run on a worker thread, and the LRU byte cap (`0` = no cap).
    `retainedBytes`: how much RAM the tables used last may keep after nothing plays them any more, so that going back to one is immediate (`0` = none). Not real time. */
void configureWavetableCache (const std::string& directory, bool asyncWrites, uint64_t maxBytes = 0, std::size_t retainedBytes = 0);
} // namespace synthyboy
