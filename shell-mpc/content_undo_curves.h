// The members the curve and step editors write (LFO shapes, NOTE / VELO curves, PZ filter drawings, the ARP / SEQ steps) and the only part
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
// UNDO / REDO of the kContentUndoRev handle restores, so a sample, a wavetable or a macro name changed between two curve edits stays.
#pragma once
#include "synthyboy/content_state.h"
#include <vector>
namespace synthyboy_mpc
{
struct ContentCurves
{
    std::vector<synthyboy::ContentLfoShape> lfoShapes;
    std::vector<synthyboy::ContentPoint> velocityCurve, noteCurve;
    std::vector<synthyboy::ContentFilterDrawing> filterDrawings;
    std::vector<synthyboy::ContentStepNote> arpSteps, seqSteps;
};
inline ContentCurves curvesOf (const synthyboy::StateContent& content)
{
    return ContentCurves { content.lfoShapes, content.velocityCurve, content.noteCurve, content.filterDrawings, content.arpSteps, content.seqSteps };
}
inline void applyCurves (synthyboy::StateContent& content, const ContentCurves& curves)
{
    content.lfoShapes = curves.lfoShapes;
    content.velocityCurve = curves.velocityCurve;
    content.noteCurve = curves.noteCurve;
    content.filterDrawings = curves.filterDrawings;
    content.arpSteps = curves.arpSteps;
    content.seqSteps = curves.seqSteps;
}
} // namespace synthyboy_mpc
