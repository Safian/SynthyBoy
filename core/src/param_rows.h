// SynthyBoy - core: how a row of the parameter table and of the effect schema is written (constructors and shared lists).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "synthyboy/modulation.h"
#include "synthyboy/notes.h"
#include "synthyboy/params.h"

namespace synthyboy
{
namespace rows
{
constexpr const char* const kOffOn[] = { "Off", "On" };
// D dotted, T triplet, from the longest note to the shortest (notes::at gives the place)
constexpr const char* const kNotes[] = { "Freeze", "32 bars D", "32 bars", "16 bars D", "32 bars T", "16 bars", "8 bars D", "16 bars T", "8 bars", "4 bars D", "8 bars T", "4 bars",
                                         "2 bars D", "4 bars T", "2 bars", "1 bar D", "2 bars T", "1 bar", "1/2D", "1 bar T", "1/2", "1/4D", "1/2T", "1/4", "1/8D", "1/4T", "1/8",
                                         "1/16D", "1/8T", "1/16", "1/32D", "1/16T", "1/32", "1/64D", "1/32T", "1/64", "1/128D", "1/64T", "1/128", "1/256D", "1/128T", "1/256",
                                         "1/512D", "1/256T", "1/512", "1/512T" };
static_assert (sizeof kNotes / sizeof *kNotes == notes::kCount);
constexpr const char* const kFilterModels[] = { "Analog", "Dirty", "Ladder", "Digital", "Diode", "Formant", "Comb", "Phaser", "Multi SVF",
                                                "Slope", "EQ 6 dB", "Ring Mod", "Sample Hold", "Smear", "French LP", "Add Bass", "Scream",
                                                "New Wsp", "DJ Mixer", "Diffusor", "EMS Ladder", "PZ SVF",
                                                "Normal", "Multi Morph", "Comb +/-", "Misc", "New", "Flange +/-", "Phase +/-" };
constexpr const char* const kFilterStyles[] = { "Style A (12 dB)", "Style B (24 dB)", "Style C (notch swap)", "Style D (dual notch)",
                                                "Style E (band peak notch)", "Style F (shelf)", "Style G", "Style H", "Style I", "Style J",
                                                "Style K", "Style L", "Style M", "Style N", "Style O", "Style P" };

// ---------------------------------------------------------------------------------------------------------------------
// constructors of table entries
// ---------------------------------------------------------------------------------------------------------------------
constexpr uint32_t kAuto = kParamAutomatable;
constexpr uint32_t kMod = kParamAutomatable | kParamModulatable;

/** Continuous parameter (exp skew if skew != 1). */
constexpr ParamInfo cont (const char* key, const char* name, const char* group, float mn, float mx, float def, Unit unit, uint32_t flags,
                          int decimals = 1, float skew = 1.0f)
{
    return { hashKey (key), key, name, group, mn, mx, def, skew, 0.0f, skew != 1.0f ? Scale::exp_skew : Scale::linear, unit, flags,
             nullptr, 0, ChoiceSet::none, static_cast<uint8_t> (decimals), 0 };
}

/** Continuous parameter on a logarithmic scale (Scale::log). */
constexpr ParamInfo logc (const char* key, const char* name, const char* group, float mn, float mx, float def, Unit unit, uint32_t flags, int decimals = 1)
{
    return { hashKey (key), key, name, group, mn, mx, def, 1.0f, 0.0f, Scale::log, unit, flags, nullptr, 0, ChoiceSet::none, static_cast<uint8_t> (decimals), 0 };
}

/** The output level of an effect: the gain is (2 v)^2 of the knob v = 0 .. 1, 0 dB in the middle, +12.04 dB at the top, silence at 0 (Scale::level). */
constexpr ParamInfo fxLevel (const char* key, const char* name, const char* group)
{
    return { hashKey (key), key, name, group, -120.0f, 12.0412f, 0.0f, 1.0f, 0.0f, Scale::level, Unit::dB, kMod, nullptr, 0, ChoiceSet::none, 1, 0 };
}

/** Integer valued parameter on a grid of 1 (voices, semitones). */
constexpr ParamInfo whole (const char* key, const char* name, const char* group, float mn, float mx, float def, Unit unit, uint32_t flags)
{
    return { hashKey (key), key, name, group, mn, mx, def, 1.0f, 1.0f, Scale::linear, unit, flags, nullptr, 0, ChoiceSet::none, 0, 0 };
}

/** Choice parameter over a list of names. */
template <size_t N>
constexpr ParamInfo pick (const char* key, const char* name, const char* group, const char* const (&list)[N], int def)
{
    return { hashKey (key), key, name, group, 0.0f, static_cast<float> (N - 1), static_cast<float> (def), 1.0f, 1.0f, Scale::stepped, Unit::none,
             kParamAutomatable | kParamStepped, list, static_cast<uint16_t> (N), ChoiceSet::list, 0, 0 };
}

/** Choice parameter that a modulation can move along its list. */
template <size_t N>
constexpr ParamInfo modPick (const char* key, const char* name, const char* group, const char* const (&list)[N], int def)
{
    ParamInfo p = pick (key, name, group, list, def);
    p.flags |= kParamModulatable;
    return p;
}

/** Choice parameter over the first n names of a list, starting at the entry `first` (a window into a longer list). */
constexpr ParamInfo window (const char* key, const char* name, const char* group, const char* const* list, int first, int n, int def)
{
    return { hashKey (key), key, name, group, 0.0f, static_cast<float> (n - 1), static_cast<float> (def), 1.0f, 1.0f, Scale::stepped, Unit::none,
             kParamAutomatable | kParamStepped, list + first, static_cast<uint16_t> (n), ChoiceSet::list, 0, 0 };
}

/** A note value: the window of kNotes, with a straight division as the default. */
constexpr ParamInfo note (const char* key, const char* name, const char* group, notes::Window w, int division)
{
    return window (key, name, group, kNotes, w.first, w.count, notes::at (division) - w.first);
}

constexpr ParamInfo onOff (const char* key, const char* name, const char* group, bool def)
{
    return pick (key, name, group, kOffOn, def ? 1 : 0);
}

constexpr ParamInfo modSource (const char* key, const char* name, const char* group)
{
    return { hashKey (key), key, name, group, 0.0f, static_cast<float> (kNumModSources), 0.0f, 1.0f, 1.0f, Scale::stepped, Unit::none,
             kParamAutomatable | kParamStepped, nullptr, 0, ChoiceSet::modSource, 0, 0 };
}

/** The destination choice: 0 = none, then every modulatable parameter. kNumModDestinations (modulation.h) is checked against the table below. */
constexpr ParamInfo modDestination (const char* key, const char* name, const char* group)
{
    return { hashKey (key), key, name, group, 0.0f, static_cast<float> (kNumModDestinations - 1), 0.0f, 1.0f, 1.0f, Scale::stepped, Unit::none,
             kParamAutomatable | kParamStepped, nullptr, 0, ChoiceSet::modDestination, 0, 0 };
}

// percent shorthand: 0..100 unless stated
#define SB_PCT(key, name, group, def, flags) cont (key, name, group, 0.0f, 100.0f, def, Unit::percent, flags)
#define SB_PCT_RANGE(key, name, group, mn, mx, def, flags) cont (key, name, group, mn, mx, def, Unit::percent, flags)

constexpr float kVoiceCutoffMin = 8.1758f, kVoiceCutoffMax = 22094.6f;   // Hz, of every filter: 11.4 octaves
/** A filter: the two of the voice and the one of the effect racks have the same rows. */
#define SB_FILTER(KEY, NAME, GROUP, MINHZ, MAXHZ, HZ, RES) \
    pick (KEY ".model", NAME " Model", GROUP, kFilterModels, 22), \
    pick (KEY ".style", NAME " Style", GROUP, kFilterStyles, 0), \
    logc (KEY ".cutoff", NAME " Cutoff", GROUP, MINHZ, MAXHZ, HZ, Unit::Hz, kMod), \
    SB_PCT (KEY ".resonance", NAME " Resonance", GROUP, RES, kMod), \
    SB_PCT (KEY ".drive", NAME " Drive", GROUP, 0.0f, kMod), \
    SB_PCT (KEY ".blend", NAME " Blend", GROUP, 0.0f, kMod), \
    SB_PCT (KEY ".mix", NAME " Mix", GROUP, 100.0f, kMod), \
    SB_PCT_RANGE (KEY ".keytrack", NAME " Key Tracking", GROUP, -100.0f, 100.0f, 0.0f, kMod), \
    cont (KEY ".comb_offset", NAME " Comb Blend Offset", GROUP " / Model Settings", 0.0f, 84.0f, 42.0f, Unit::semitone, kMod), \
    SB_PCT (KEY ".formant.x", NAME " Formant X", GROUP " / Model Settings", 0.0f, kMod), \
    SB_PCT (KEY ".formant.y", NAME " Formant Y", GROUP " / Model Settings", 0.0f, kMod), \
    SB_PCT_RANGE (KEY ".formant.resonance", NAME " Formant Resonance", GROUP " / Model Settings", 30.0f, 100.0f, 85.0f, kMod), \
    SB_PCT_RANGE (KEY ".formant.spread", NAME " Formant Spread", GROUP " / Model Settings", -100.0f, 100.0f, 0.0f, kMod), \
    cont (KEY ".formant.transpose", NAME " Formant Transpose", GROUP " / Model Settings", -12.0f, 12.0f, 0.0f, Unit::semitone, kMod, 2), \
    SB_PCT (KEY ".var", NAME " Var", GROUP, 0.0f, kMod), \
    SB_PCT_RANGE (KEY ".pan", NAME " Pan", GROUP, -100.0f, 100.0f, 0.0f, kMod), \
    fxLevel (KEY ".level", NAME " Level", GROUP), \
    onOff (KEY ".clean_mode", NAME " Clean Mode", GROUP, false)
} // namespace rows
} // namespace synthyboy
