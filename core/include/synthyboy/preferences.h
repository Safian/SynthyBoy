// SynthyBoy - core: the MIDI CC map files (GROUPA2 WP-02) and the transport stop watch. No engine, no parameter keys.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace synthyboy
{
// ---- MIDI CC map files (S p.325, GROUPA2 WP-02) ----------------------------------------------------------------------------------------

/** {"format":"synthyboy-midi-map","version":1,"midi_cc":[{"cc":21,"key":"filter1.cutoff"}]} */
std::string serializeMidiMap (const std::vector<std::pair<int, std::string>>& bindings);
/** Reads a map file of ours (a classic wavetable synth `.SerumMIDIMap` is CBOR: the classic wavetable synth importer reads it). Entries with an unknown key or a CC that cannot be learned are
    skipped. Returns the number of entries taken, -1 when the text is not a map document (`bindings` unchanged). */
int parseMidiMap (const char* data, size_t size, std::vector<std::pair<int, std::string>>& bindings) noexcept;

/** The default MIDI CC map (S p.325, "Default.SerumMIDIMap"): <dir>/midimap/Default.sbmidimap */
std::string defaultMidiMapPath (const std::string& dir);
bool hasDefaultMidiMap (const std::string& dir);
bool saveDefaultMidiMap (const std::string& dir, const std::vector<std::pair<int, std::string>>& bindings);
bool loadDefaultMidiMap (const std::string& dir, std::vector<std::pair<int, std::string>>& bindings);
bool clearDefaultMidiMap (const std::string& dir);

/** The key a classic wavetable synth parameter id (`module * 1,000,000 + index * 1,000 + parameter`) of a MIDI CC map stands for: only the macros (module 7, "Macros CC14-21") are known, "" for
    every other id. */
std::string legacyMidiParamKey (long long paramId);

// ---- the transport (S p.315) ----------------------------------------------------------------------------------------------------------

/** Detects the moment the host transport stops. A host that gives no transport information at all never stops (`known` false). Audio thread safe (no state beyond two bools). */
class TransportStopWatch
{
public:
    /** Returns true exactly once per running -> stopped change. */
    bool update (bool known, bool playing) noexcept
    {
        const bool stopped = known && ! playing && wasPlaying;
        wasPlaying = known && playing;
        return stopped;
    }
    void reset() noexcept { wasPlaying = false; }

private:
    bool wasPlaying = false;
};
} // namespace synthyboy
