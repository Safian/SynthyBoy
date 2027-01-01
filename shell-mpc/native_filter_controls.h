// SynthyBoy - the native standalone Filter editor's skin handles.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "native_fx_cells.h"

namespace synthyboy_mpc::nativeui
{
enum FilterSlot
{
    FilterPower, FilterCutoff, FilterResonance, FilterDrive, FilterMix,
    FilterKeytrack, FilterEnv1, FilterVar, FilterCombOffset, FilterBlend, FilterRouting,
    FilterFormantX, FilterFormantY, FilterFormantTranspose, FilterFormantResonance, FilterFormantSpread, FilterClean,
    FilterModel, FilterStyle,
    FilterPoint, FilterX, FilterY, FilterCurve, FilterGridX, FilterGridY, FilterSnap, FilterLegato,
    FilterAction, FilterSlots
};
enum FilterActionId
{
    FilterF1 = 1, FilterF2, FilterNote, FilterVelo, FilterBoth, FilterEditPz,
    FilterInit = 8, FilterUndo, FilterDelete, FilterTargets,
    FilterLastAction = FilterTargets
};
constexpr int kFilterLastViewFrame = 4;
constexpr int kFilterIndicators = 1;  // the dual-response toggle
constexpr int kFilterIndicatorLastFrame = 3;
constexpr int kFilterDualAvailableBit = 4;  // an internal bit, published on a skin gate of its own (kFilterDualAvailable)
constexpr int kFilterCurveFields = FilterLegato - FilterPoint;
constexpr int kFilterCurvePoints = 2 * kFilterCurveFields;   // the state value with the number of points
constexpr int kFilterCurveStateValues = kFilterCurvePoints + 1;   // normalised, then plain, then the number of points
constexpr const char* kFilterNames[FilterSlots] = {
    "Filter Power", "Filter Cutoff", "Filter Resonance", "Filter Drive", "Filter Mix",
    "Filter Keytrack", "Filter Env 1", "Filter Var", "Filter Comb Offset", "Filter Blend", "Filter Routing",
    "Filter Cutoff or X Caption", "Filter Reso or Y Caption", "Filter Formant Transpose", "Filter Formant Resonance", "Filter Formant Spread", "Filter Clean",
    "Filter Model", "Filter Style", "Curve Point", "Curve X", "Curve Y", "Curve Bend", "Curve Grid X", "Curve Grid Y", "Curve Snap", "Curve Legato",
    "Filter Native Action"
};
using FilterCellBank = PresetCellBank<FilterSlots>;

// The two physical dials keep the same slots when their logical rows change.
// The Formant X/Y handles expose read-only captions and a two-frame picture index.
constexpr bool filterAxisCaption (int slot) noexcept { return slot == FilterFormantX || slot == FilterFormantY; }
constexpr int filterDialSlot (int row) noexcept
{
    return row == FilterFormantX ? FilterCutoff : row == FilterFormantY ? FilterResonance : row;
}
constexpr int filterDialRow (int slot, bool formant) noexcept
{
    if (! formant)
        return slot;
    return slot == FilterCutoff ? FilterFormantX : slot == FilterResonance ? FilterFormantY : slot;
}

// Numeric curve cells carry point coordinates, never parameter indices.
inline const synthyboy::ParamInfo* filterFormat (int slot, FxCell cell) noexcept
{
    if (filterAxisCaption (slot) || cell.source < 0 || cell.source >= static_cast<int> (synthyboy::paramCount()) || slot < 0 || (slot >= FilterPoint && slot != FilterLegato)
        || (slot == FilterStyle && cell.target < 0))
        return nullptr;
    return synthyboy::paramTable() + cell.source;
}
}
