// SynthyBoy - Export embedded preset notes to Standard MIDI Files.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "serum_importer.h"

#include <algorithm>
#include <charconv>
#include <cmath>

namespace synthyboy::serumimport
{
namespace
{
constexpr int kTicksPerBeat = 960;
constexpr uint32_t kMaxMidiDelta = 0x0FFFFFFF;
constexpr uint32_t kMaxClipNotes = 100000;

struct MidiEvent
{
    uint32_t tick;
    unsigned char status, key, velocity;
};

void appendDelta (std::vector<uint8_t>& out, uint32_t value)
{
    uint8_t bytes[4];
    int count = 0;
    bytes[count++] = static_cast<uint8_t> (value & 127);
    while ((value >>= 7) != 0)
        bytes[count++] = static_cast<uint8_t> (128 | (value & 127));
    while (count != 0) out.push_back (bytes[--count]);
}

std::vector<uint8_t> makeMidi (std::vector<MidiEvent>& events, uint32_t lastTick)
{
    std::stable_sort (events.begin(), events.end(), [] (const MidiEvent& a, const MidiEvent& b)
    {
        if (a.tick != b.tick) return a.tick < b.tick;
        return (a.status & 0xF0) < (b.status & 0xF0); // note-off before a new note-on at the same tick
    });
    std::vector<uint8_t> out { 'M','T','h','d', 0,0,0,6, 0,0, 0,1, kTicksPerBeat >> 8, kTicksPerBeat & 0xFF,
                               'M','T','r','k', 0,0,0,0 };
    uint32_t previous = 0;
    for (const MidiEvent& e : events)
    {
        appendDelta (out, e.tick - previous);
        out.insert (out.end(), { e.status, e.key, e.velocity });
        previous = e.tick;
    }
    appendDelta (out, std::max (lastTick, previous) - previous);
    out.insert (out.end(), { 0xFF, 0x2F, 0 });
    const auto size = static_cast<uint32_t> (out.size() - 22);
    for (int i = 0; i < 4; ++i) out[18 + i] = static_cast<uint8_t> (size >> (8 * (3 - i)));
    return out;
}

bool validBeat (double beat)
{
    return std::isfinite (beat) && beat >= 0.0 && beat <= static_cast<double> (kMaxMidiDelta) / kTicksPerBeat;
}

uint32_t ticks (double beat) { return static_cast<uint32_t> (std::llround (beat * kTicksPerBeat)); }
} // namespace

void Importer::exportMidiClips()
{
    forMap (0, [&] (const std::string& path, int node, int)
    {
        if (path.rfind ("MidiClip", 0) != 0 || cancelled()) return;
        int slot = -1;
        const char* end = path.data() + path.size();
        const auto parsed = std::from_chars (path.data() + 8, end, slot);
        if (parsed.ec != std::errc {} || parsed.ptr != end || slot < 0 || slot > 127) return;
        const int clip = get (node, "clip");
        const int notes = get (clip, "notes");
        if (notes < 0 || N (notes).type != cbor::Type::array || N (notes).floatArray ||
            N (notes).count == 0 || N (notes).count > kMaxClipNotes) return;

        std::vector<MidiEvent> events;
        events.reserve (N (notes).count * 2);
        for (uint32_t i = 0; i < N (notes).count; ++i)
        {
            if ((i & 255) == 0 && cancelled()) return;
            const int note = static_cast<int> (d.kids[N (notes).first + i]);
            const int start = get (note, "timeStamp"), length = get (note, "length");
            const int key = get (note, "noteNum"), channel = get (note, "channel"), attributes = get (note, "attributes");
            if (! isNumber (start) || ! isNumber (length) || ! isNumber (key) || ! isNumber (channel) ||
                attributes < 0 || N (attributes).type != cbor::Type::array || N (attributes).count == 0) continue;
            const double beat = num (start), duration = num (length), pitch = num (key), ch = num (channel);
            const int velocityNode = N (attributes).floatArray ? -1 : static_cast<int> (d.kids[N (attributes).first]);
            if (velocityNode >= 0 && ! isNumber (velocityNode)) continue;
            const double vel = velocityNode < 0 ? d.arrayNumber (static_cast<uint32_t> (attributes), 0) : num (velocityNode);
            if (! validBeat (beat) || duration <= 0.0 || ! validBeat (beat + duration) ||
                pitch < 0 || pitch > 127 || pitch != std::floor (pitch) ||
                ch < 0 || ch > 15 || ch != std::floor (ch) || ! std::isfinite (vel) || vel < 0 || vel > 1)
                continue;
            const uint32_t on = ticks (beat), off = ticks (beat + duration);
            if (off <= on) continue;
            events.push_back ({ on, static_cast<uint8_t> (0x90 | static_cast<int> (ch)), static_cast<uint8_t> (pitch),
                                static_cast<uint8_t> (std::max (1L, std::lround (vel * 127))) });
            events.push_back ({ off, static_cast<uint8_t> (0x80 | static_cast<int> (ch)), static_cast<uint8_t> (pitch), 0 });
            for (int field : { start, length, key, channel }) consume (field);
            const std::string where = path + "/clip/notes/" + std::to_string (i);
            entry (ItemKind::imported, Reason::exact, "midi", where, "", "", "", "midi_note_exported", 5);
            if (velocityNode >= 0) consume (velocityNode);
            else
            {
                const int rest = static_cast<int> (N (attributes).count) - 1;
                if (rest > 0) entry (ItemKind::dropped, Reason::noEngineEquivalent, "midi", where + "/attributes",
                                     "", "", "", "clip_player_not_modelled", rest);
                consume (attributes);
            }
        }
        if (events.empty()) return;
        const int endBeat = get (clip, "regionEndBeats");
        uint32_t lastTick = 0;
        if (isNumber (endBeat) && validBeat (num (endBeat)))
        {
            lastTick = ticks (num (endBeat));
            acctRest (endBeat, ItemKind::imported, Reason::exact, "midi", path + "/clip/regionEndBeats", "", "", "midi_track_end");
        }
        R.midiClips.push_back ({ slot, makeMidi (events, lastTick) });
    });
}
} // namespace synthyboy::serumimport
