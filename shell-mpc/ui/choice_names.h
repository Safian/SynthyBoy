// SynthyBoy - MPC plugin-drawn layer: the names of the choices and laws on the screen. The engine's choice lists carry internal names ("Classic", "Modern");
// the screen never shows a name of another product: every page that shows one of these parameters asks this file for the name by what the choice DOES (read from the code of the engine, core/engine):
//   oscN.sample.loop_mode 3  the loop plays forward, then backward, and on                                                         -> "Ping pong" (the engine's "Forward/reverse loop" is 20 characters: it did not fit its box)
//   oscN.sample.slice_play 0 / 1  the slice plays on to the end of the sample / only the slice                                          -> "Slice to end" / "One slice"
//   lfoN.sync_type 3 / 5  the names of the MODE radio of the LFO page                                                                   -> "Sustain env" / "Loop + hold"
//   delay / bode / convolve .sync 0  the free time of a delay is in milliseconds                                                        -> "Free (ms)"
// and the label of the parameter where the engine's name says nothing to a player (Reverb Type -> ALGORITHM).
//   every choice that names an oscillator ("FM from Osc 2")  the tabs letter the oscillators (osc_names.h)                              -> "FM from Osc B"
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "osc_names.h"

#include <cstring>

namespace synthyboy_mpc { namespace ui {

namespace choicenames {
/** Which law the key is: 0 none, 4 reverb.type, 6 oscN.sample.loop_mode, 7 oscN.sample.slice_play, 8 lfoN.sync_type, 10 the sync of a delay time. */
inline int lawOf (const char* key) noexcept
{
    if (key == nullptr)
        return 0;
    if (std::strcmp (key, "reverb.type") == 0)
        return 4;
    if (std::strstr (key, ".sample.loop_mode") != nullptr)
        return 6;
    if (std::strstr (key, ".sample.slice_play") != nullptr)
        return 7;
    if (std::strncmp (key, "lfo", 3) == 0 && std::strstr (key, ".sync_type") != nullptr)
        return 8;
    if (std::strcmp (key, "delay.sync") == 0 || std::strcmp (key, "bode.sync") == 0 || std::strcmp (key, "convolve.sync") == 0)
        return 10;
    return 0;
}
}

/** The name of choice `index` of the parameter `key` as the screen writes it; `engineName` (the name in the engine's list) for every choice that needs no other name. */
inline const char* shownChoice (const char* key, int index, const char* engineName) noexcept
{
    switch (choicenames::lawOf (key))
    {
        case 6: return index == 3 ? "Ping pong" : engineName;
        case 7: return index == 0 ? "Slice to end" : (index == 1 ? "One slice" : engineName);
        case 8: return index == 3 ? "Sustain env" : (index == 5 ? "Loop + hold" : engineName);
        case 10: return index == 0 ? "Free (ms)" : engineName;
        default: return engineName != nullptr ? shownOscName (engineName) : "---";
    }
}

/** The label of the parameter where it differs from the engine's name (capitals, at most 15 characters); nullptr: none, the page derives it from the engine's name. */
inline const char* shownLabel (const char* key) noexcept
{
    switch (choicenames::lawOf (key))
    {
        case 4: return "ALGORITHM";
        default: return nullptr;
    }
}

/** The names of the styles of the eight classic filter models (0 Analog, 1 Dirty, 2 Ladder, 3 Digital, 4 Diode, 5 Formant, 6 Comb, 7 Phaser) by what each style DOES (nothing is invented, a name is
    the documented behaviour in a few words); every name is at most 16 characters so that it fits the style stepper and the list. The array has as many names as the model has styles. nullptr for the collection models from 8 on: their
    names are the engine's own (real type names such as "MG Low 12") and are used as they are. */
inline const char* const* filterStyleNames (int model) noexcept
{
    static const char* const kAnalog[6] = { "12 dB", "24 dB", "Notch swap", "Dual notch", "Band peak notch", "24 dB plain" };
    static const char* const kLadder[6] = { "12 dB", "24 dB", "Taps C", "Taps D", "Taps E", "Same as A" };
    static const char* const kDigital[6] = { "12 dB", "24 dB", "Notch swap", "Dual notch", "Band peak notch", "Shelf" };
    static const char* const kDiode[2] = { "12 dB", "24 dB" };
    static const char* const kFormant[3] = { "A-E-I-O-U", "I-E-A-O", "Vocal tract" };
    static const char* const kComb[6] = { "Comb", "Positive flange", "Negative flange", "Band comb", "Band pos. flange", "Band neg. flange" };
    static const char* const kPhaser[2] = { "Feedback", "Inverted" };
    switch (model)
    {
        case 0: case 1: return kAnalog;
        case 2: return kLadder;
        case 3: return kDigital;
        case 4: return kDiode;
        case 5: return kFormant;
        case 6: return kComb;
        case 7: return kPhaser;
        default: return nullptr;
    }
}
/** The names to show for `model`: the classic table above, else the engine's list (`engineNames`, which may be nullptr). */
inline const char* const* shownFilterStyleNames (int model, const char* const* engineNames) noexcept
{
    const char* const* n = filterStyleNames (model);
    return n != nullptr ? n : engineNames;
}

}} // namespace synthyboy_mpc::ui
