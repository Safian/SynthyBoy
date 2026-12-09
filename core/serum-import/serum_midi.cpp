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
/** Phase of the launch grid (1/16 note) of the source clip player against the start of the render: every clip launch of the reference capture lands on this phase plus a multiple of the grid. */
constexpr double kClipGridPhaseMs = 39.7;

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
void Importer::arp()
{
    const int arpNode = get (0, "Arp0");
    const int plain = get (arpNode, "plainParams");
    if (! isMap (plain)) return;
    const int enabled = get (plain, "kParamEnabled");
    if (! isNumber (enabled) || num (enabled) < 0.5) return;

    R.arp = ContentArp {};
    R.arp.enabled = true;
    entry (ItemKind::imported, Reason::exact, "arp", "Arp0/plainParams/kParamEnabled", "1", "content.arp.enabled", "true", "arp_enabled");
    consume (enabled);

    int slot = 0;
    const int cidNode = get (plain, "kParamActiveClipID");
    if (isNumber (cidNode))
    {
        slot = std::clamp (static_cast<int> (std::llround (num (cidNode))), 0, 127);
        entry (ItemKind::imported, Reason::exact, "arp", "Arp0/plainParams/kParamActiveClipID", valueText (cidNode), "content.arp.clip", std::to_string (slot), "arp_active_clip");
        consume (cidNode);
    }
    const int kzMin = get (plain, "kParamKeyZoneMin");
    if (isNumber (kzMin))
    {
        R.arp.keyZoneMin = std::clamp (static_cast<int> (std::llround (num (kzMin))), 0, 127);
        entry (ItemKind::imported, Reason::exact, "arp", "Arp0/plainParams/kParamKeyZoneMin", valueText (kzMin), "content.arp.key_zone_min", std::to_string (R.arp.keyZoneMin), "arp_key_zone");
        consume (kzMin);
    }
    const int kzMax = get (plain, "kParamKeyZoneMax");
    if (isNumber (kzMax))
    {
        R.arp.keyZoneMax = std::clamp (static_cast<int> (std::llround (num (kzMax))), 0, 127);
        entry (ItemKind::imported, Reason::exact, "arp", "Arp0/plainParams/kParamKeyZoneMax", valueText (kzMax), "content.arp.key_zone_max", std::to_string (R.arp.keyZoneMax), "arp_key_zone");
        consume (kzMax);
    }
    if (R.arp.keyZoneMin > R.arp.keyZoneMax) std::swap (R.arp.keyZoneMin, R.arp.keyZoneMax);

    const std::string clipName = "ArpClip" + std::to_string (slot);
    const int clipNode = get (0, clipName.c_str());
    const int cp = get (clipNode, "plainParams");
    if (isMap (cp))
    {
        const auto consumeInt = [&] (const char* pname, int& dst, int lo, int hi, const char* key, const char* detail)
        {
            const int n = get (cp, pname);
            if (! isNumber (n)) return;
            dst = std::clamp (static_cast<int> (std::llround (num (n))), lo, hi);
            entry (ItemKind::imported, Reason::exact, "arp", clipName + "/plainParams/" + pname, valueText (n), key, std::to_string (dst), detail);
            consume (n);
        };
        const auto consumeBool = [&] (const char* pname, bool& dst, const char* key, const char* detail)
        {
            const int n = get (cp, pname);
            if (! isNumber (n)) return;
            dst = num (n) >= 0.5;
            entry (ItemKind::imported, Reason::exact, "arp", clipName + "/plainParams/" + pname, valueText (n), key, dst ? "true" : "false", detail);
            consume (n);
        };
        const auto consumeFloat = [&] (const char* pname, float& dst, double lo, double hi, const char* key, const char* detail)
        {
            const int n = get (cp, pname);
            if (! isNumber (n)) return;
            dst = static_cast<float> (std::clamp (num (n), lo, hi));
            entry (ItemKind::imported, Reason::exact, "arp", clipName + "/plainParams/" + pname, valueText (n), key, fmt (dst), detail);
            consume (n);
        };

        const int shapeNode = get (cp, "kParamShape");
        if (isText (shapeNode))
        {
            const std::string shp = str (shapeNode);
            ContentArpMode mode = ContentArpMode::up;
            if (shp == "Down") mode = ContentArpMode::down;
            else if (shp == "UpDown") mode = ContentArpMode::upDown;
            else if (shp == "Played") mode = ContentArpMode::played;
            else if (shp == "RandNoDup") mode = ContentArpMode::randNoDup;
            else if (shp == "RandOnce") mode = ContentArpMode::randOnce;
            else if (shp == "RandDrift") mode = ContentArpMode::randDrift;
            else if (shp == "Pattern") mode = ContentArpMode::pattern;
            R.arp.mode = static_cast<int> (mode);
            entry (ItemKind::imported, Reason::exact, "arp", clipName + "/plainParams/kParamShape", shp, "content.arp.mode", shp, "arp_mode");
            consume (shapeNode);
        }
        consumeFloat ("kParamRate", R.arp.rate, 0.0, 1.0, "content.arp.rate", "arp_rate");
        consumeBool ("kParamBeatSync", R.arp.beatSync, "content.arp.beat_sync", "arp_beat_sync");
        consumeBool ("kParamDotted", R.arp.dotted, "content.arp.dotted", "arp_dotted");
        consumeFloat ("kParamGate", R.arp.gatePercent, 0.0, 400.0, "content.arp.gate_pct", "arp_gate");
        consumeInt ("kParamTransposeRange", R.arp.transposeRange, 0, 8, "content.arp.transpose_range", "arp_octaves");
        consumeInt ("kParamTransposeShift", R.arp.transposeShift, -48, 48, "content.arp.transpose_shift", "arp_octave_shift");
        consumeInt ("kParamTranspose", R.arp.transpose, -48, 48, "content.arp.transpose", "arp_transpose");
        consumeFloat ("kParamChance", R.arp.chancePercent, 0.0, 100.0, "content.arp.chance_pct", "arp_chance");
        consumeInt ("kParamWrapRange", R.arp.wrapRange, 0, 48, "content.arp.wrap_range", "arp_wrap");
        consumeInt ("kParamWrapTranspose", R.arp.wrapTranspose, -48, 48, "content.arp.wrap_transpose", "arp_wrap_transpose");
        consumeInt ("kParamWrapPhantomNote", R.arp.wrapPhantomNote, 0, 127, "content.arp.wrap_phantom_note", "arp_phantom_note");

        const int wrapModeNode = get (cp, "kParamRangeWrapMode");
        if (isText (wrapModeNode))
        {
            const std::string wm = str (wrapModeNode);
            R.arp.wrapPhantom = (wm == "Phantom");
            entry (ItemKind::imported, Reason::exact, "arp", clipName + "/plainParams/kParamRangeWrapMode", wm, "content.arp.wrap_phantom", R.arp.wrapPhantom ? "true" : "false", "arp_wrap_mode");
            consume (wrapModeNode);
        }
        const int stepActionNode = get (cp, "kParamStepAction");
        if (isText (stepActionNode))
        {
            const std::string sa = str (stepActionNode);
            R.arp.stepChord = (sa == "Chord");
            entry (ItemKind::imported, Reason::exact, "arp", clipName + "/plainParams/kParamStepAction", sa, "content.arp.step_chord", R.arp.stepChord ? "true" : "false", "arp_step_action");
            consume (stepActionNode);
        }
    }

    const int clipSub = get (clipNode, "clip");
    const int endBeat = get (clipSub, "regionEndBeats");
    if (isNumber (endBeat) && num (endBeat) >= 0.0 && num (endBeat) <= 1024.0)
    {
        R.arp.regionEndBeats = static_cast<float> (num (endBeat));
        entry (ItemKind::imported, Reason::exact, "arp", clipName + "/clip/regionEndBeats", valueText (endBeat), "content.arp.region_end_beats", fmt (R.arp.regionEndBeats), "arp_region_end");
        consume (endBeat);
    }
    const int notesNode = get (clipSub, "notes");
    if (notesNode >= 0 && N (notesNode).type == cbor::Type::array && ! N (notesNode).floatArray)
    {
        for (uint32_t i = 0; i < N (notesNode).count && R.arp.pattern.size() < static_cast<size_t> (kMaxArpPatternNotes); ++i)
        {
            const int note = static_cast<int> (d.kids[N (notesNode).first + i]);
            const int start = get (note, "timeStamp"), len = get (note, "length"), key = get (note, "noteNum"), attrs = get (note, "attributes");
            if (! isNumber (start) || ! isNumber (len) || ! isNumber (key)) continue;
            const double b = num (start), l = num (len), nn = num (key);
            double vel = 0.8;
            if (attrs >= 0 && N (attrs).type == cbor::Type::array && N (attrs).count > 0)
            {
                const int vn = N (attrs).floatArray ? -1 : static_cast<int> (d.kids[N (attrs).first]);
                vel = vn < 0 ? d.arrayNumber (static_cast<uint32_t> (attrs), 0) : (isNumber (vn) ? num (vn) : 0.8);
            }
            if (b >= 0.0 && b <= 1024.0 && l > 1e-4 && l <= 1024.0 && nn >= -128.0 && nn <= 127.0)
            {
                R.arp.pattern.push_back ({ static_cast<float> (b), static_cast<float> (l),
                                           static_cast<float> (std::clamp (vel, 0.0, 1.0)),
                                           static_cast<int> (std::llround (nn)) });
                const std::string wp = clipName + "/clip/notes/" + std::to_string (i);
                entry (ItemKind::imported, Reason::exact, "arp", wp, "", "content.arp.notes", "", "arp_pattern_note", 3);
                consume (start); consume (len); consume (key);
                if (attrs >= 0) { entry (ItemKind::ignored, Reason::exact, "arp", wp + "/attributes", "", "", "", "arp_note_attrs", leavesUnder (d, attrs)); consume (attrs); }
                const int ch = get (note, "channel");
                if (ch >= 0) { entry (ItemKind::ignored, Reason::exact, "arp", wp + "/channel", "", "", "", "arp_note_channel", leavesUnder (d, ch)); consume (ch); }
            }
        }
        std::stable_sort (R.arp.pattern.begin(), R.arp.pattern.end(), [] (const ContentClipNote& a, const ContentClipNote& b)
        {
            if (a.beat != b.beat) return a.beat < b.beat;
            return a.note < b.note;
        });
    }
    for (const char* uiKey : { "name", "gridYOffset_Rows", "gridHeight_Rows", "gridWidth_Beats", "gridXOffset_Beats", "gridDivision", "displayLength_Beats", "laneTabs", "selectedLane" })
    {
        const int u = get (clipNode, uiKey);
        if (u >= 0 && ! used[static_cast<size_t> (u)])
        {
            entry (ItemKind::ignored, Reason::exact, "ui", clipName + "/" + uiKey, "", "", "", "interface_state", leavesUnder (d, u));
            consume (u);
        }
    }
}

/** The clip player of the source plays the notes of the selected clip (kParamSpanKeyboardClip) when a key goes down, transposed by the distance of the key from C3 (48), at the
    velocity of the clip notes, until the key is up; the last key held plays and the one before returns when it is released (m-319). Static / Mono simultaneous clips up to 16 notes
    import to clip.*; other modes (Poly, OneShot, Pendulum, Random, Offset, or multi-step sequences) import to content.clip. */
void Importer::clipPlayer()
{
    const int plain = get (get (0, "ClipPlayer0"), "plainParams");
    if (! isMap (plain)) return;
    const int enabled = get (plain, "kParamEnabled");
    if (! isNumber (enabled) || num (enabled) < 0.5) return;
    bool measured = true;
    forMap (plain, [&] (const std::string& name, int, int)
    {
        if (name != "kParamEnabled" && name != "kParamSpanKeyboardClip" && name != "kParamMetronomeEnabled") measured = false;
    });
    const int arp = get (get (get (0, "Arp0"), "plainParams"), "kParamEnabled");
    if (isNumber (arp) && num (arp) >= 0.5) measured = false;
    const int select = get (plain, "kParamSpanKeyboardClip");
    const int slot = select >= 0 ? static_cast<int> (num (select)) : 0;
    const int clipNode = get (0, ("MidiClip" + std::to_string (slot)).c_str());
    const int modes = get (clipNode, "plainParams");
    const int playback = get (modes, "kParamPlaybackMode"), span = get (modes, "kParamSpanKeyboardMode");
    if (select < 0 || ! isText (span))
    {
        // The player plays a clip under the keyboard only when the patch stores which clip it is (kParamSpanKeyboardClip) and that clip's span mode (m-559): without either the
        // reference output is identical with the player on and off, so the key plays itself.
        entry (ItemKind::ignored, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamEnabled", "1", "", "", "clip_player_without_a_stored_keyboard_clip_is_inert");
        consume (enabled);
        if (select >= 0) { entry (ItemKind::ignored, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamSpanKeyboardClip", valueText (select), "", "", "clip_player_without_a_stored_keyboard_clip_is_inert"); consume (select); }
        const int metronome = get (plain, "kParamMetronomeEnabled");
        if (metronome >= 0) { entry (ItemKind::ignored, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamMetronomeEnabled", "", "", "", "interface_state"); consume (metronome); }
        return;
    }
    if (! isMap (modes) || ! isText (playback) || str (playback) != "Static" || ! isText (span) || str (span) != "Mono") measured = false;
    forMap (modes, [&] (const std::string& name, int, int) { if (name != "kParamPlaybackMode" && name != "kParamSpanKeyboardMode") measured = false; });
    const int notes = get (get (clipNode, "clip"), "notes");
    if (measured && notes >= 0 && N (notes).type == cbor::Type::array && ! N (notes).floatArray && N (notes).count >= 1 && N (notes).count <= 16)
    {
        struct ClipNote { int key, velocity; };
        std::vector<ClipNote> list;
        bool allZero = true;
        for (uint32_t i = 0; i < N (notes).count; ++i)
        {
            const int note = static_cast<int> (d.kids[N (notes).first + i]);
            const int stamp = get (note, "timeStamp"), key = get (note, "noteNum"), attrs = get (note, "attributes");
            if (! isNumber (stamp) || num (stamp) != 0.0 || ! isNumber (key) || num (key) < 0 || num (key) > 127 || num (key) != std::floor (num (key)) ||
                attrs < 0 || N (attrs).type != cbor::Type::array || N (attrs).count == 0) { allZero = false; break; }
            const double vel = d.arrayNumber (static_cast<uint32_t> (attrs), 0);
            if (! (vel > 0.0 && vel <= 1.0)) { allZero = false; break; }
            list.push_back ({ static_cast<int> (num (key)), static_cast<int> (std::max (1L, std::lround (vel * 127.0))) });
        }
        if (allZero && ! list.empty())
        {
            store ("clip.on", 1);
            store ("clip.root", 60);
            store ("clip.count", static_cast<double> (list.size()));
            store ("clip.quantize", 0.25);
            store ("clip.quantize_phase", kClipGridPhaseMs);
            for (size_t i = 0; i < list.size(); ++i)
            {
                store (keyOf ("clip.n#.note", static_cast<int> (i) + 1), list[i].key);
                store (keyOf ("clip.n#.velocity", static_cast<int> (i) + 1), list[i].velocity);
            }
            entry (ItemKind::imported, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamEnabled", "1", "clip.on", "1", "key_clip_player");
            consume (enabled);
            if (select >= 0)
            {
                entry (ItemKind::imported, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamSpanKeyboardClip", fmt (num (select)), "clip.count", fmt (static_cast<double> (list.size())), "key_clip_player_notes");
                consume (select);
            }
            const int metronome = get (plain, "kParamMetronomeEnabled");
            if (metronome >= 0)
            {
                entry (ItemKind::ignored, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamMetronomeEnabled", "", "", "", "interface_state");
                consume (metronome);
            }
            return;
        }
    }

    // Extended ClipPlayer modes beyond Static/Mono (Poly, OneShot, Pendulum, Random, Loop, Offset, or multi-step note lists)
    if (isNumber (arp) && num (arp) >= 0.5) return;
    if (notes < 0 || N (notes).type != cbor::Type::array || N (notes).floatArray || N (notes).count == 0) return;
    R.clip = ContentClip {};
    R.clip.enabled = true;
    // the extended clips launch on the same grid as the key clip (m-565)
    store ("clip.quantize", 0.25);
    store ("clip.quantize_phase", kClipGridPhaseMs);
    const int octShift = get (plain, "kParamMidiSelectOctave");
    R.clip.root = 60 + (isNumber (octShift) ? std::clamp (static_cast<int> (std::llround (num (octShift))), -4, 4) * 12 : 0);
    if (isText (playback))
    {
        const std::string pb = str (playback);
        if (pb == "OneShot") R.clip.playbackMode = static_cast<int> (ContentClipPlayback::oneShot);
        else if (pb == "Pendulum") R.clip.playbackMode = static_cast<int> (ContentClipPlayback::pendulum);
        else if (pb == "Random") R.clip.playbackMode = static_cast<int> (ContentClipPlayback::random);
        else if (pb == "Loop") R.clip.playbackMode = static_cast<int> (ContentClipPlayback::loop);
    }
    if (isText (span))
    {
        const std::string sp = str (span);
        if (sp == "Poly") R.clip.spanMode = static_cast<int> (ContentClipSpan::poly);
        else if (sp == "Offset") R.clip.spanMode = static_cast<int> (ContentClipSpan::offset);
    }
    const int trNode = get (modes, "kParamTranspose");
    if (isNumber (trNode)) R.clip.transpose = std::clamp (static_cast<int> (std::llround (num (trNode))), -48, 48);
    const int bsNode = get (modes, "kParamBeatSync");
    if (isNumber (bsNode)) R.clip.beatSync = num (bsNode) >= 0.5;
    const int rNode = get (modes, "kParamRate");
    if (isNumber (rNode)) R.clip.rate = static_cast<float> (std::clamp (num (rNode), 0.0, 1.0));
    const int ngNode = get (modes, "kParamNoteGate");
    R.clip.noteGate = isNumber (ngNode) ? (num (ngNode) >= 0.5) : (R.clip.playbackMode != static_cast<int> (ContentClipPlayback::oneShot));
    const int endBeat = get (get (clipNode, "clip"), "regionEndBeats");
    if (isNumber (endBeat) && num (endBeat) > 0.0 && num (endBeat) <= 1024.0)
        R.clip.regionEndBeats = static_cast<float> (num (endBeat));

    for (uint32_t i = 0; i < N (notes).count && R.clip.notes.size() < static_cast<size_t> (kMaxClipContentNotes); ++i)
    {
        const int note = static_cast<int> (d.kids[N (notes).first + i]);
        const int stamp = get (note, "timeStamp"), len = get (note, "length"), key = get (note, "noteNum"), attrs = get (note, "attributes");
        if (! isNumber (stamp) || ! isNumber (key) || num (key) < 0 || num (key) > 127) continue;
        const double b = std::clamp (num (stamp), 0.0, 1024.0);
        const double l = isNumber (len) && num (len) > 1e-4 ? std::clamp (num (len), 1e-4, 1024.0) : 0.25;
        double vel = 0.8;
        if (attrs >= 0 && N (attrs).type == cbor::Type::array && N (attrs).count > 0)
        {
            const int vn = N (attrs).floatArray ? -1 : static_cast<int> (d.kids[N (attrs).first]);
            vel = vn < 0 ? d.arrayNumber (static_cast<uint32_t> (attrs), 0) : (isNumber (vn) ? num (vn) : 0.8);
        }
        R.clip.notes.push_back ({ static_cast<float> (b), static_cast<float> (l),
                                  static_cast<float> (std::clamp (vel, 0.0, 1.0)),
                                  static_cast<int> (std::llround (num (key))) });
    }
    std::stable_sort (R.clip.notes.begin(), R.clip.notes.end(), [] (const ContentClipNote& a, const ContentClipNote& b)
    {
        if (a.beat != b.beat) return a.beat < b.beat;
        return a.note < b.note;
    });
    if (R.clip.notes.empty()) { R.clip.enabled = false; return; }
    entry (ItemKind::imported, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamEnabled", "1", "content.clip.enabled", "true", "extended_clip_player");
    consume (enabled);
    if (select >= 0) { entry (ItemKind::imported, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamSpanKeyboardClip", valueText (select), "content.clip", "", "extended_clip_player_slot"); consume (select); }
    if (isNumber (octShift)) { entry (ItemKind::imported, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamMidiSelectOctave", valueText (octShift), "content.clip.root", std::to_string (R.clip.root), "extended_clip_player_octave"); consume (octShift); }
    const int metronome = get (plain, "kParamMetronomeEnabled");
    if (metronome >= 0) { entry (ItemKind::ignored, Reason::exact, "clip", "ClipPlayer0/plainParams/kParamMetronomeEnabled", "", "", "", "interface_state"); consume (metronome); }
}
} // namespace synthyboy::serumimport
