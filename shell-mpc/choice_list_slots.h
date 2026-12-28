// SynthyBoy - the Data handle of every choice list opener slot (the table of shell-mpc/native_choice_list.h's slots).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A slot is the index of an opener of the skin: its `ListOpen` Button writes the handle `Choice List <slot>` (slotParameter), the plugin opens the list of the Data handle the
// slot names (slotHandle) and applies a final tap to it. A new opener takes the next slot; the shared Add button opens the LFO source and target slots internally.
// A handle is named, never counted: an engine parameter by its key, a native UI handle by a constant of shell-mpc/native_ui_params.h plus its place in that bank.
#pragma once

#include "native_filter_controls.h"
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
    { "master.scale.type", 0 },
    { "filter1.destination", 0 },
    { "filter2.destination", 0 },
    { "bus1.destination", 0 },
    { "bus2.destination", 0 },
    { "osc4.destination", 0 },
    { nullptr, kFilterStyleMenu },
    { nullptr, kModNavigation + 1 },
    { nullptr, kModNavigation + 2 },
    { nullptr, kOscRoutingBySource + 1 },
    { nullptr, kOscRoutingBySource + 4 },
    { nullptr, kLfoPick + 1 },
    { nullptr, kLfoPick + 2 },
    { nullptr, kLfoPick + 4 },
    { nullptr, kOscAbcSettings + osc::AbcWarp1Type },
    { nullptr, kOscAbcSettings + osc::AbcWarp2Type },
    { nullptr, kOscSettings + 8 },
    { nullptr, kLfoBase },
    { nullptr, kLfoBase + lfo::kStyle },
    { nullptr, kFilterChainMenu },
    { nullptr, kFxChain + 34 },
    { nullptr, kFxHeader + 3 },
    { nullptr, kFxHeader + 7 },
    { nullptr, kFxHeader + 11 },
    { nullptr, kFxHeader + 15 },
    { nullptr, kFxHeader + 19 },
    { nullptr, kOscDetail + 2 },    // a list of the detail pages: slot 1
    { nullptr, kOscDetail + 15 },   // slot 14
    { nullptr, kSeqEditor + 8 },   // seqeditor::kMore
    { nullptr, kFxBandLanes + fxbands::Add },
    { nullptr, kFxBandLanes + fxbands::kLaneHandles + fxbands::Add },
    { nullptr, kFxBandLanes + 2 * fxbands::kLaneHandles + fxbands::Add },
};
static_assert (sizeof (kSlotTable) / sizeof (kSlotTable[0]) == kSlots, "the slot table and the slot blocks of native_choice_list.h list the same slots");

/** The place on the host list of the Data handle slot `slot` opens the list of, -1 when the key names no parameter (a probe without the engine table). */
inline int slotHandle (int slot) noexcept
{
    if (slot < 0 || slot >= kSlots)
        return -1;
    const SlotHandle& entry = kSlotTable[slot];
    if (entry.engineKey == nullptr)
        return entry.offset >= 0 ? hostmap::kNativeUiBase + entry.offset : -1;
    const int engine = synthyboy::findParamIndex (synthyboy::hashKey (entry.engineKey));
    return engine >= 0 ? hostmap::engineToInternal (engine) : -1;
}

/** The place on the host list of the handle "Choice List <slot>" the skin's opener writes (the skin's Parameter N of ListOpen). */
constexpr int slotParameter (int slot) noexcept
{
    return hostmap::kNativeUiBase + kChoiceList + slot;
}

/** The slot of an internal handle. Native entries are also available at compile time. */
constexpr int slotOfHandle (int handle) noexcept
{
    if (handle < 0)
        return -1;
    if (handle >= hostmap::kNativeUiBase)
    {
        for (int s = 0; s < kSlots; ++s)
            if (! kSlotTable[s].engineKey && kSlotTable[s].offset == handle - hostmap::kNativeUiBase)
                return s;
        return -1;
    }
    for (int s = 0; s < kSlots; ++s)
        if (slotHandle (s) == handle)
            return s;
    return -1;
}

/** The handle (host list place) that opens the list of the Data handle `handle`: the opener of its slot, or of a list a page owns (nativeui::screenlist); -1 when it opens none. */
constexpr int openerParameter (int handle) noexcept
{
    static_assert (screenlist::kPlayCodes == ChoiceList::kLastPlayCode);
    if (const int slot = slotOfHandle (handle); slot >= 0)
        return slotParameter (slot);
    const int opener = stepperOf (handle - hostmap::kNativeUiBase);
    return opener >= 0 ? hostmap::kNativeUiBase + kScreenOpener + opener : -1;
}
}
