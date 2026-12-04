// SynthyBoy - the Data handle of every choice list opener slot (the table of shell-mpc/native_choice_list.h's slots).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A slot is the index of an opener of the skin: its `ListOpen` Button writes the handle `Choice List <slot>` (slotParameter), the plugin opens the list of the Data handle the
// slot names (slotHandle) and applies a final tap to it. Append only: a new opener takes the next slot (and the late block grows). Retired slots keep their place.
// A handle is named, never counted: an engine parameter by its key, a native UI handle by a constant of shell-mpc/native_ui_params.h plus its place in that bank.
#pragma once

#include "host_param_map.h"

namespace synthyboy_mpc::nativeui::choicelist
{
struct SlotHandle
{
    const char* engineKey;   // an engine parameter (its place on the host list: hostmap::engineToInternal), else nullptr
    int offset;              // the native UI handle offset when engineKey is nullptr
};

inline constexpr SlotHandle kSlotTable[] = {
    { "osc1.destination", 0 },
    { "osc2.destination", 0 },
    { "osc3.destination", 0 },
    { "noise.destination", 0 },
    { "master.scale.key", 0 },
    { "master.scale.type", 0 },
    { "master.scale.mode", 0 },
    { "master.tuning.scale", 0 },
    { "filter1.destination", 0 },
    { "filter2.destination", 0 },
    { "bus1.destination", 0 },
    { "bus2.destination", 0 },
    { "osc4.destination", 0 },
    { "master.voice.same_note", 0 },
    { "master.voice.steal_priority", 0 },
    { "master.voice_override", 0 },
    { "master.mpe.xyz_macro", 0 },
    { "voicectl.scale.lfo_mode", 0 },
    { nullptr, kFxDomainBase },
    { nullptr, kFxDomainBase + 1 },
    { nullptr, kFxDomainBase + 2 },
    { nullptr, kFxDomainBase + 3 },
    { nullptr, kFxDomainBase + 4 },
    { nullptr, kFxDomainBase + 5 },
    { nullptr, kFxDomainBase + 6 },
    { nullptr, kFxDomainBase + 7 },
    { nullptr, kFxDomainBase + 8 },
    { nullptr, kFxDomainBase + 9 },
    { nullptr, kFxDomainBase + 10 },
    { nullptr, kFxDomainBase + 11 },
    { nullptr, kFxDomainBase + 12 },
    { nullptr, kFxDomainBase + 13 },
    { nullptr, kFxDomainBase + 14 },
    { nullptr, kFxDomainBase + 15 },
    { nullptr, kFxDomainBase + 16 },
    { nullptr, kFxDomainBase + 17 },
    { nullptr, kFxDomainBase + 20 },
    { nullptr, kFxDomainBase + 21 },
    { nullptr, kFxDomainBase + 22 },
    { nullptr, kFxDomainBase + 23 },
    { nullptr, kFxDomainBase + 24 },
    { nullptr, kFxDomainBase + 25 },
    { nullptr, kFxDomainBase + 26 },
    { nullptr, kFxDomainBase + 27 },
    { nullptr, kFxDomainBase + 28 },
    { nullptr, kFxDomainBase + 29 },
    { nullptr, kFxDomainBase + 30 },
    { nullptr, kFxDomainBase + 31 },
    { nullptr, kFxDomainBase + 32 },
    { nullptr, kFxDomainBase + 33 },
    { nullptr, kFxDomainBase + 34 },
    { nullptr, kFxDomainBase + 37 },
    { nullptr, kFxDomainBase + 43 },
    { nullptr, kFxDomainBase + 44 },
    { nullptr, kFxDomainBase + 45 },
    { nullptr, kFxDomainBase + 46 },
    { nullptr, kFxDomainBase + 47 },
    { nullptr, kModNavigation + 1 },
    { nullptr, kModNavigation + 2 },
    { nullptr, kVoiceSequence + 1 },
    { nullptr, kOscRoutingBySource },
    { nullptr, kOscRoutingBySource + 1 },
    { nullptr, kOscRoutingBySource + 4 },
    { nullptr, kLfoEditor + 22 },
    { nullptr, kLfoDetail + 2 },
    { nullptr, kOscDetail + 100 },
    { nullptr, kOscDetail + 101 },
    { nullptr, kOscDetail + 102 },
    { nullptr, kOscDetail + 103 },
    { nullptr, kOscDetail + 104 },
    { nullptr, kOscDetail + 105 },
    { nullptr, kOscDetail + 106 },
    { nullptr, kOscDetail + 107 },
    { nullptr, kOscDetail + 109 },
    { nullptr, kLfoPick + 1 },
    { nullptr, kLfoPick + 2 },
    { nullptr, kLfoPick + 3 },
    { nullptr, kLfoPick + 4 },
    { nullptr, kLfoPick + 5 },
    { nullptr, kLfoPick + 6 },
    { nullptr, kLfoPick + 7 },
    { nullptr, kLfoPick + 8 },
    { nullptr, kLfoPick + 9 },
    { nullptr, kLfoPick + 10 },
    { nullptr, kLfoPick + 11 },
    { nullptr, kLfoPick + 12 },
    { nullptr, kLfoPick + 13 },
    { nullptr, kLfoPick + 14 },
    { nullptr, kLfoPick + 15 },
    { nullptr, kLfoPick + 16 },
    { nullptr, kLfoPick + 17 },
    { nullptr, kLfoPick + 18 },
    { nullptr, kLfoPick + 19 },
    { nullptr, kLfoPick + 20 },
    { nullptr, kLfoPick + 21 },
    { nullptr, kLfoPick + 22 },
    { nullptr, kLfoPick + 23 },
    { nullptr, kLfoPick + 24 },
    { nullptr, kLfoPick + 25 },
    { nullptr, kLfoPick + 26 },
    { nullptr, kLfoPick + 27 },
    { nullptr, kLfoPick + 28 },
    { nullptr, kLfoPick + 29 },
    { nullptr, kLfoPick + 30 },
    { nullptr, kLfoPick + 31 },
    { nullptr, kLfoPick + 32 },
    { nullptr, kLfoPick + 33 },
    { nullptr, kLfoPick + 34 },
    { nullptr, kLfoPick + 35 },
    { nullptr, kLfoPick + 36 },
    { nullptr, kLfoPick + 37 },
    { nullptr, kLfoPick + 38 },
    { nullptr, kLfoPick + 39 },
    { nullptr, kOscAbcSettings + 8 },
    { nullptr, kOscAbcSettings + 10 },
    { nullptr, kOscDetail + 108 },
    { nullptr, kOscAbcSettings },
    { nullptr, kOscSettings },
    { nullptr, kOscSettings + 7 },
    { nullptr, kOscSettings + 8 },
    { nullptr, kLfoBase },
    { nullptr, kLfoBase + 1 },
    { nullptr, kLfoBase + 7 },
    { nullptr, kLfoBase + 10 },
    { nullptr, kLfoBase + 11 },
    { nullptr, kLfoBase + 15 },
    { nullptr, kFilterChainMenu },
    { nullptr, kFilterChainMenu + 1 },
    { nullptr, kFilterChainMenu + 2 },
    { nullptr, kFxChain + 50 },
    { nullptr, kFxHeader + 3 },
    { nullptr, kFxHeader + 7 },
    { nullptr, kFxHeader + 11 },
    { nullptr, kFxHeader + 15 },
    { nullptr, kFxHeader + 19 },
    { nullptr, kFxHeader + 23 },
    { nullptr, kFxHeader + 27 },
    { nullptr, kFxHeader + 31 },
    { nullptr, kFxHeader + 35 },
    { nullptr, kFxHeader + 39 },
    { nullptr, kFxHeader + 43 },
    { nullptr, kFxHeader + 47 },
    { nullptr, kFxHeader + 51 },
    { nullptr, kFxHeader + 55 },
    { nullptr, kFxHeader + 59 },
    { nullptr, kFxHeader + 63 },
    { nullptr, kFxHeader + 67 },
    { nullptr, kFxHeader + 71 },
    { nullptr, kFxHeader + 75 },
    { nullptr, kFxHeader + 79 },
    { nullptr, kFxHeader + 83 },
    { nullptr, kFxHeader + 87 },
    { nullptr, kFxHeader + 91 },
    { nullptr, kFxHeader + 95 },
    { nullptr, kFxHeader + 99 },
    { nullptr, kFxHeader + 103 },
    { nullptr, kFxHeader + 107 },
    { nullptr, kFxHeader + 111 },
    { nullptr, kFxHeader + 115 },
    { nullptr, kFxHeader + 119 },
    { nullptr, kFxHeader + 123 },
    { nullptr, kFxHeader + 127 },
    { nullptr, kOscAbcSettings + 6 },
    { nullptr, kOscDetailExtraMenus },
    { nullptr, kOscDetailExtraMenus + 1 },
    { nullptr, kOscDetailExtraMenus + 2 },
    { nullptr, kOscDetailExtraMenus + 3 },
    { nullptr, kOscDetailExtraMenus + 4 }
};
static_assert (sizeof (kSlotTable) / sizeof (kSlotTable[0]) == kSlots, "the slot table and the slot blocks of native_choice_list.h list the same slots");

/** The place on the host list of the Data handle slot `slot` opens the list of, -1 when the key names no parameter (a probe without the engine table). */
inline int slotHandle (int slot) noexcept
{
    const SlotHandle& entry = kSlotTable[slot];
    if (entry.engineKey == nullptr)
        return hostmap::kNativeUiBase + entry.offset;
    const int engine = synthyboy::findParamIndex (synthyboy::hashKey (entry.engineKey));
    return engine >= 0 ? hostmap::engineToInternal (engine) : -1;
}

/** The place on the host list of the handle "Choice List <slot>" the skin's opener writes (the skin's Parameter N of ListOpen). */
constexpr int slotParameter (int slot) noexcept
{
    if (slot < kFirstBlockSlots) return hostmap::kNativeUiBase + kChoiceList + slot;
    if (slot < kFirstBlockSlots + kTailBlockSlots) return hostmap::kNativeUiBase + kChoiceListTail + (slot - kFirstBlockSlots);
    return hostmap::kNativeUiBase + kChoiceListLate + (slot - kFirstBlockSlots - kTailBlockSlots);
}

/** The slot of host index `handle`, -1 when no opener lists it. */
inline int slotOfHandle (int handle) noexcept
{
    for (int s = 0; s < kSlots; ++s)
        if (slotHandle (s) == handle)
            return s;
    return -1;
}
}
