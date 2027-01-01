// SynthyBoy - core: the additive `content` section of the state / preset document
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Everything that is not a parameter key: references to wavetables, samples and impulses (never their data), custom LFO shapes,
// velocity / note curves, a tuning file, drawable filter curves. The section is part of the state document (the host state and
// the .sbpreset share one schema, ARCHITECTURE 5.2), bounded on load (the caps below) and written in a fixed order.
#pragma once

#include <cstddef>
#include <array>
#include <string>
#include <tuple>
#include <vector>

#include "params.h"

namespace synthyboy
{
constexpr size_t kMaxContentStringBytes = 255;   // name, author, pack, file, filter, source
constexpr int kMaxContentWavetables = 4;         // one per oscillator (oscN.wavetable = Preset table)
constexpr int kNoiseSampleOsc = 5;               // content.samples[].osc of the noise source (noise.type = Sample)
constexpr int kMaxContentSamples = 5;            // one per oscillator (oscN.type = Sample) and one for the noise source (osc 5)
constexpr int kMaxSampleSlices = 128;
constexpr int kMaxContentLfoShapes = 10;         // one per LFO (lfoN.shape = Custom)
constexpr int kMaxLfoShapePoints = 128;
constexpr int kMaxCurvePoints = 64;              // per velocity / note curve
constexpr int kMaxContentImpulses = 4;           // convolve.ir = Preset IR n plays content.impulses[n - 1]; every Convolve chooses its own
constexpr int kMaxContentFilterDrawings = 3;     // filter1, filter2, fxfilter (filterN.model = PZ SVF)
constexpr int kFilterDrawingGraphs = 4;          // the corners A (0, 0), B (1, 0), C (0, 1), D (1, 1) of the X / Y pad
constexpr int kFilterDrawingSections = 8;        // pole and zero pairs of one graph
constexpr int kMaxContentRemaps = 16;            // 4 oscillators x 4 slots (oscN.remap.slot)
constexpr int kNumRemapSlots = 4;
constexpr int kMaxRemapPoints = 64;
constexpr int kMaxContentSpectralFilters = 4;    // one drawn spectral filter curve per oscillator (oscN.type = Spectral)
constexpr int kMaxContentInstruments = 4;        // one multisample instrument per oscillator (oscN.type = Multisample)
constexpr int kMaxContentInstrumentZones = 4096;
constexpr int kMaxContentModCurves = 64;         // one per modulation matrix slot (modNN, G2)
constexpr int kMaxModCurvePoints = 100;
constexpr int kMaxMacroNameChars = 16;           // the longest macro name, in characters (Unicode code points); see sanitizeMacroName
constexpr size_t kMaxMacroNameBytes = 4 * kMaxMacroNameChars;   // its UTF-8 bytes (a code point takes at most four)
constexpr size_t kMaxTuningSclBytes = 64 * 1024;
constexpr size_t kMaxTuningKbmBytes = 4 * 1024;
constexpr double kMaxPointModAmount = 1.0;       // |amount| of the point modulation of a custom LFO point
constexpr double kMaxPointModOffset = 1.5;       // |offset| of it: a stored value of 1 and half a full amount
constexpr double kMaxPointPower = 55.27;         // |power| of a curve segment (env_curve.h, kMaxSegmentBend)
constexpr int kMaxArpPatternNotes = 128;         // max pattern steps in content.arp.notes
constexpr int kMaxClipContentNotes = 512;        // max notes in content.clip.notes
constexpr int kMaxSequencerSteps = 128;          // the steps of the arpeggiator pattern and of the step sequencer
constexpr int kMaxStepNotes = 512;               // max notes in content.arp_steps and content.seq_steps
constexpr float kMaxStepLength = 128.0f;         // of one step note, in steps
constexpr int kStepAllKeys = -1;                 // ContentStepNote::note of the arpeggiator pattern: every held key
constexpr int kStepFixedKey = 256;               // from here on ContentStepNote::note is a fixed key (note - 256)

/** Reference to a file of a ContentPack: pack id, relative path, SHA-256 (64 lower case hex digits, or empty = unknown). */
struct ContentFileRef
{
    std::string pack, file, sha256, name;
    auto tie() const { return std::tie (pack, file, sha256, name); }
};

struct ContentWavetable
{
    int osc = 0; // 1..4
    ContentFileRef ref;
    std::string author;
    int frames = 0;
};

struct ContentSample
{
    int osc = 0; // 1..4 = the oscillator, 5 = the noise source (kNoiseSampleOsc)
    ContentFileRef ref;
    int sampleRate = 0, frames = 0, channels = 0;
    std::vector<float> slices; // 0..1, ascending
    std::string origin; // the path the file was picked from on this machine ("" = unknown): where the source list opens; the sound never depends on it
};

/** A multisample instrument of an oscillator: `ref` is the SFZ file of a content pack (or of the user library); the samples its regions name
    are files of the same pack, relative to the folder of the SFZ file. `zones` is the number of regions the SFZ has (display only, 0 = unknown). */
struct ContentInstrument
{
    int osc = 0; // 1..4
    ContentFileRef ref;
    int zones = 0;
    std::string origin; // as ContentSample::origin
};

/** Point modulation of a custom LFO point (G65): a modulation source key and an amount. */
/** The point moves by amount * source + offset; a source that swings around its middle has the offset -amount / 2. */
struct ContentModRef
{
    bool present = false;
    std::string source;
    float amount = 0.0f;
    float offset = 0.0f; // -kMaxPointModOffset .. kMaxPointModOffset
    std::string aux;     // a second source that scales the movement: offset + amount * aux * (source - center); empty = none
    float center = 0.0f; // 0 .. 1, read only with aux
};

struct ContentPoint
{
    float x = 0.0f, y = 0.0f, power = 0.0f;
    ContentModRef modX, modY; // only on LFO shape points
    ContentModRef modCurve;   // REMAINDER item 4 (S13): the curve of the segment after the point; amount 1 = 10 power units (A457)

    ContentPoint() = default;
    ContentPoint (float xIn, float yIn, float powerIn = 0.0f) : x (xIn), y (yIn), power (powerIn) {}
};

struct ContentLfoShape
{
    int lfo = 0; // 1..10
    std::string name;
    bool smooth = false;
    int loopPoint = -1; // -1: none
    std::vector<ContentPoint> points;
    /** The grid of the shape editor, in divisions of the cycle (gridX, the time axis) and of the height (gridY), kMinLfoGrid .. kMaxLfoGrid; 0 = not stored (a state of version 4 or older, or a shape
        that was never edited): the editor then takes its default grid (the coarsest of 4, 8, 12, 16, 24, 32 the points of the shape lie on, else 8). Stored from state version 5 as "grid_x" / "grid_y"
        of the entry in "lfo_shapes"; a reader of version 4 does not know the keys and skips them. */
    int gridX = 0, gridY = 0;
    // Editor choices for the full cycle and for an interior loop seam.
    bool linkCycleEnds = false, linkLoopEnds = false;
    float envelopeEndPhase = 1.0f; // Phase sampled after an envelope has completed its cycle.
    /** A path: corners in the x / y plane, `power` the bend of the segment after the corner (0 .. 1, 0.5 straight, an arc of pi * (2 power - 1)). When not empty the LFO walks the
        path, every segment in the same time: its output is x and its Y output y; `points` then holds x over the cycle for the display. Editing the shape replaces it. */
    std::vector<ContentPoint> path;
    bool pathClosed = false;
};
constexpr int kMinLfoGrid = 2, kMaxLfoGrid = 32;

/** A drawn remap curve of the wavetable position of one oscillator (G69): input position 0..1 (frame / last frame) to
    output position 0..1. `slot` is the Remap 1..4 preset of oscN.remap.slot; a slot without an entry is the identity. */
struct ContentRemap
{
    int osc = 0;  // 1..4
    int slot = 0; // 1..4
    std::string name;
    std::vector<ContentPoint> points; // 2 .. kMaxRemapPoints, ascending x in 0..1 (the engine clamps the ends)
};

/** A drawn per-connection modulation curve (G2): remaps source value before applying amount.
    `slot` is the modulation slot index (1..64). */
struct ContentModCurve
{
    int slot = 0; // 1..64
    std::vector<ContentPoint> points, auxPoints; // Either input can carry a curve of 2 .. kMaxModCurvePoints.
};

/** A pole pair with its zero pair: frequencies and resonances 0 .. 1 (0.5 = the cutoff of the filter, its resonance at 50 %), the kind as filters::PoleZeroKind. */
struct ContentFilterSection
{
    int kind = 2; // 0 high pass, 1 low pass, 2 off, 3 all pass, 4 band cut, 5 notch, 6 soft notch, 7 zeros (the only kind that uses the zero pair)
    float poleFreq = 0.5f, poleReso = 0.5f, zeroFreq = 0.5f, zeroReso = 0.5f;
    bool operator== (const ContentFilterSection& o) const noexcept
    {
        return kind == o.kind && poleFreq == o.poleFreq && poleReso == o.poleReso && zeroFreq == o.zeroFreq && zeroReso == o.zeroReso;
    }
};

struct ContentFilterGraph
{
    float gain = 0.5f; // 0 .. 1, 0.5 = 0 dB
    std::array<ContentFilterSection, kFilterDrawingSections> sections;
    bool operator== (const ContentFilterGraph& o) const noexcept { return gain == o.gain && sections == o.sections; }
};

struct ContentFilterDrawing
{
    std::string filter; // "filter1" / "filter2" / "fxfilter"
    std::array<ContentFilterGraph, kFilterDrawingGraphs> graphs;
};

/** 0 = filter1, 1 = filter2, 2 = fxfilter, -1 = none of them. */
inline int filterDrawingIndex (const std::string& filter) noexcept
{
    return filter == "filter1" ? 0 : filter == "filter2" ? 1 : filter == "fxfilter" ? 2 : -1;
}

struct ContentTuning
{
    bool present = false;
    std::string scl;
    bool hasKbm = false;
    std::string kbm;
};

enum class ContentArpMode { up = 0, down = 1, upDown = 2, played = 3, randNoDup = 4, randOnce = 5, randDrift = 6, pattern = 7 };
enum class ContentClipPlayback { staticMode = 0, oneShot = 1, pendulum = 2, random = 3, loop = 4 };
enum class ContentClipSpan { mono = 0, poly = 1, offset = 2 };

struct ContentClipNote
{
    float beat = 0.0f, length = 0.25f, velocity = 0.8f;
    int note = 0;
    // the pattern of the arpeggiator only
    float chance = 1.0f;     // 0 .. 1: how often the note plays
    float random = 0.0f;     // 0 .. 1: how far the velocity is drawn up or down (1 = the whole range)
    int strum = 0;           // of the strum note (kArpStrumNote): 1 up, -1 down, 0 none
};

/** The note number of the strum row in a pattern: it spreads the keys that begin together while it lasts by velocity x length / 4 a key, `random` draws that time up or down. */
constexpr int kArpStrumNote = -26;

/** One note of a step pattern. Arpeggiator: `note` counts through the held chord (kStepAllKeys, kStepFixedKey). Step sequencer: semitones from the held key.
    A step without a note is a rest; a step that is switched off keeps its notes with on = false. In the arpeggiator the numbers below kStepAllKeys count down from the lowest key (chordIndex). */
struct ContentStepNote
{
    int step = 0, note = 0;
    float velocity = 0.5f;        // times 2 times the played velocity: 0.5 leaves it as played
    float length = 1.0f;          // in steps, times the gate
    bool on = true;
    float offset = 0.0f;          // 0 .. 1: how far behind the start of the step it plays, in steps
    float chance = 1.0f;          // 0 .. 1: how often it plays
    float random = 0.0f;          // 0 .. 1: how far the velocity is drawn up or down (1 = the whole range)
    float strum = 0.0f;           // arpeggiator: steps from one key to the next among the notes that begin together, below 0 from the top key down
    float strumRandom = 0.0f;     // 0 .. 1: how far that time is drawn up or down
    bool operator== (const ContentStepNote& x) const noexcept
    { return step == x.step && note == x.note && velocity == x.velocity && length == x.length && on == x.on
        && offset == x.offset && chance == x.chance && random == x.random && strum == x.strum && strumRandom == x.strumRandom; }
};

/** Arpeggiator of an imported preset (Arp0 + ArpClip<id>). Only a transport: adoptImportedArp (sequencer.h) turns it into the parameters seq.* and arpSteps when a state is loaded. */
struct ContentArp
{
    bool enabled = false;
    int mode = 0;                 // ContentArpMode
    bool beatSync = true;
    bool dotted = false;
    float rate = 0.5f;            // 0..1 normalized rate
    float gatePercent = 100.0f;   // 0..400 %
    int transposeRange = 0;       // 0..8
    int transposeShift = 0;       // -48..48 semitones per pass of the range
    int transpose = 0;            // -48..48 semitones
    int keyZoneMin = 0;           // 0..127
    int keyZoneMax = 127;         // 0..127
    float chancePercent = 100.0f; // 0..100 %
    int wrapRange = 0;            // 0..24
    int wrapTranspose = 12;       // -48..48
    bool wrapPhantom = false;
    int wrapPhantomNote = 60;     // 0..127
    bool stepChord = false;
    float regionEndBeats = 0.0f;  // the loop of the pattern, 0 = 4 beats
    bool noteRetrig = false;      // the pattern starts with the note, else it follows the song position
    bool firstNoteRetrig = false; // only the first key of a chord starts it
    bool launchRetrig = true;     // false: waits for the song grid instead of starting on the first key
    float beatRetrigBeats = 0.0f; // > 0: it also starts again on every multiple of this many beats of the song position
    bool velocityDecay = false;   // the velocity moves from the played one to velocityTarget (0..127) in velocityDecaySeconds
    float velocityDecaySeconds = 0.0f, velocityTarget = 1.0f;
    bool velocityRetrig = false;  // the beat retrigger starts the velocity again too
    std::vector<ContentClipNote> pattern;
};

/** The key clip player: a key plays the notes of the clip transposed to it. */
struct ContentClip
{
    bool enabled = false;
    int playbackMode = 0;         // ContentClipPlayback
    int spanMode = 0;             // ContentClipSpan
    int root = 60;                // transposition root key (C3 = 60)
    int transpose = 0;            // -48..48 semitones
    bool beatSync = true;
    float rate = 0.5f;            // 0..1 normalized rate
    bool noteGate = true;         // release notes on key-up (false in OneShot unless overridden)
    float regionEndBeats = 0.0f;  // 0 = auto from notes end
    float quantize = 0.0f;        // the launch grid in beats 0..4: a clip starts and ends on it, 0 = off
    float quantizePhase = 0.0f;   // the offset of the grid 0..1000 ms
    std::vector<ContentClipNote> notes;
};

/** A control-rate host destination owned by a Mod Matrix slot with destination NONE.
    Track and parameter names are saved for identity checks; the runtime arm is never saved. */
struct ContentExternalTarget
{
    int slot = -1, track = 0, parameter = -1;
    std::string target, trackName, parameterName;
    bool operator== (const ContentExternalTarget& x) const noexcept
    { return slot == x.slot && track == x.track && parameter == x.parameter && target == x.target && trackName == x.trackName && parameterName == x.parameterName; }
    bool valid() const noexcept
    {
        const bool pad = target.size() == 3 && target[0] >= 'A' && target[0] <= 'H' && target[1] >= '0' && target[1] <= '1' && target[2] >= '0' && target[2] <= '9' && (target[1]-'0')*10+target[2]-'0' >= 1 && (target[1]-'0')*10+target[2]-'0' <= 16;
        const auto clean = [] (const std::string& s) { if (s.empty() || s.size() > 255) return false; for (unsigned char c : s) if (c < 32 || c == 127) return false; return true; };
        return slot >= 0 && slot < 64 && parameter >= 0 && parameter <= 65535 && ((track >= 1 && track <= 128 && (target == "plug" || target == "prog" || pad)) || (track > 128 && target == "local")) && clean(trackName) && clean(parameterName);
    }
};

struct StateContent
{
    std::vector<ContentWavetable> wavetables;
    std::vector<ContentSample> samples;
    std::vector<ContentLfoShape> lfoShapes;
    std::vector<ContentPoint> velocityCurve, noteCurve; // empty = the identity [(0,0),(1,1)]
    /** The two drawn transfer curves of distortion.type X-Shaper / X-Shaper (Asym): input magnitude (x) against
        output magnitude (y), both 0..1, the curve shape of the velocity curve. Empty = the identity [(0,0),(1,1)]. */
    std::vector<ContentPoint> shaperA, shaperB;
    ContentTuning tuning;
    std::vector<ContentFileRef> impulses;
    std::vector<ContentFilterDrawing> filterDrawings;
    std::vector<ContentRemap> remaps;
    /** The drawn mask of the spectral filter of oscillator `osc`: x = position on the frequency axis (log, 20 Hz .. 20 kHz) 0..1, y = 0..1 with 0.5 = unity gain; `slot` is 1. */
    std::vector<ContentRemap> spectralFilters;
    std::vector<ContentInstrument> instruments;
    std::vector<ContentModCurve> modCurves;
    std::vector<ContentExternalTarget> externalTargets;
    const ContentExternalTarget* externalTarget (int slot) const noexcept
    { for (const auto& t : externalTargets) if (t.slot == slot) return &t; return nullptr; }
    /** The names of the sixteen macros: "" = the default name "Macro n". A stored name is always in the form sanitizeMacroName makes of it
        (the loader and the writer both clean it), never equal to the default of its own macro. The member of the document is `content.macro_names`. */
    std::string macroNames[kNumMacros];
    ContentArp arp;
    ContentClip clip;
    std::vector<ContentStepNote> arpSteps, seqSteps;   // sorted by step

    bool empty() const noexcept
    {
        return wavetables.empty() && samples.empty() && lfoShapes.empty() && velocityCurve.empty() && noteCurve.empty() && shaperA.empty() && shaperB.empty()
            && ! tuning.present && impulses.empty() && filterDrawings.empty() && remaps.empty() && spectralFilters.empty() && instruments.empty() && modCurves.empty() && externalTargets.empty() && noMacroNames()
            && ! arp.enabled && arp.pattern.empty() && ! clip.enabled && clip.notes.empty() && arpSteps.empty() && seqSteps.empty();
    }
    bool noMacroNames() const noexcept
    {
        for (const std::string& n : macroNames)
            if (! n.empty())
                return false;
        return true;
    }
    void clear() noexcept { *this = StateContent {}; }
};

bool operator== (const ContentModRef& a, const ContentModRef& b) noexcept;
bool operator== (const ContentPoint& a, const ContentPoint& b) noexcept;
bool operator== (const StateContent& a, const StateContent& b) noexcept;
inline bool operator!= (const StateContent& a, const StateContent& b) noexcept { return ! (a == b); }

/** True if every entry is inside the caps and ranges above (counts, string lengths, path safety, ascending x, finite numbers, known
    mod sources). loadStateWithContent rejects a section that fails this; saveState omits it. */
bool validateContent (const StateContent& content) noexcept;

/** The default name of macro `index` (0 .. 15): "Macro 1" .. "Macro 16" (what the engine's parameter table calls them). "" for an index outside. */
std::string defaultMacroName (int index);

/** The form a macro name is kept in, whatever came in (a typed text, a document of another version, a hand-edited preset): invalid UTF-8 sequences (stray, overlong, surrogate, beyond U+10FFFF) are dropped;
    control characters (C0, DEL, C1) and the invisible format characters (U+200B .. U+200F, U+2028 .. U+202E, U+2060 .. U+2064, U+2066 .. U+2069, U+FEFF) become a space; runs of spaces become one; leading and
    trailing spaces go; the text is cut after kMaxMacroNameChars characters (never inside a UTF-8 sequence) and trimmed again. An empty result, or the default name of macro `index` (0 .. 15), is "".
    Idempotent. Pure, allocates only for the result. */
std::string sanitizeMacroName (const std::string& text, int index);

/** The name to show for macro `index`: the stored name, or the default when there is none. */
std::string macroDisplayName (const StateContent& content, int index);
} // namespace synthyboy
