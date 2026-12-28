// SynthyBoy - MPC overlay tests: the GEOMETRY of the LFO page and of the shape editor as DATA (lfo_layout.h `lfolayout::full`, shape_editor.h `ShapeEditorModel::place`): the curve of the page is the rectangle of the editor's
// canvas in PLAY (956 x 384; 956 x 452 in EDIT), the controls of the page lie inside the tab and do not overlap, the controls of the editor lie inside the tab and do not overlap the canvas or each other.
// Build: c++ -std=c++17 -I shell-mpc/overlay -I shell-mpc/ui -I shell-mpc -I core/include (and the other core/*/include) lfo_layout_host.cpp
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "../lfo_layout.h"
#include "../../ui/shape_editor.h"

using namespace synthyboy_mpc;
using ui::Rect;

namespace
{
int g_fails = 0;
void check (bool ok, const std::string& what)
{
    if (! ok)
    {
        std::printf ("FAIL  %s\n", what.c_str());
        ++g_fails;
    }
}
const Rect kTab { 0, 110, 1280, 628 };
// PAGE GRID (components/AGENTS.md): a 956 px window, the columns beside it at 976 and 1132, the content ends at 1272
constexpr int kCanvasW = 956, kPlayCanvasH = 384, kEditCanvasH = 452, kColumnX = 976, kOuterColumnX = 1132, kPageRight = 1272;
constexpr int kTouch = 56;    // the smallest touch cell
constexpr int kSwitchH = 40;  // SONG SYNC and MONO: the 160 x 40 switch cells of the MOTION group (components/sizes.json)

bool overlaps (const Rect& a, const Rect& b)
{
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

void noOverlap (const std::vector<std::pair<std::string, Rect>>& cells, const std::string& page)
{
    for (size_t i = 0; i < cells.size(); ++i)
    {
        check (! cells[i].second.empty (), page + ": " + cells[i].first + " has a rectangle");
        check (cells[i].second.x >= kTab.x && cells[i].second.right() <= kTab.right() && cells[i].second.y >= kTab.y && cells[i].second.bottom() <= kTab.bottom(),
               page + ": " + cells[i].first + " lies inside the tab");
        for (size_t j = i + 1; j < cells.size(); ++j)
            check (! overlaps (cells[i].second, cells[j].second), page + ": " + cells[i].first + " and " + cells[j].first + " do not overlap");
    }
}

void testPage (bool key)
{
    const auto f = overlay::lfolayout::full (kTab, false, key);
    ui::ShapeEditorModel editor;
    editor.place (kTab);
    check (f.display == editor.canvas.rect (), "the page's curve is the rectangle of the editor's canvas");
    check (f.display.w == kCanvasW && f.display.h == kPlayCanvasH, "the curve is 956 x 384");
    std::vector<std::pair<std::string, Rect>> cells {
        { "display", f.display }, { "targets", f.targets }, { "view", f.view }, { "waveform", f.namedPicker }, { "syncMode", f.syncMode }, { "mode", f.mode },
        { "rate", f.rate }, { "phase", f.phase }, { "delay", f.delay }, { "rise", f.rise }, { "direction", f.direction }, { "swing", f.swing }, { "stereo", f.stereo }, { "mono", f.mono },
        { "smooth", f.smoothArea }, { "smooth time", f.smoothTime } };
    if (key)
    {
        cells.push_back ({ "transpose", f.keyTranspose });
        cells.push_back ({ "tune", f.keyTune });
    }
    else
    {
        cells.push_back ({ "host", f.host });
    }
    noOverlap (cells, key ? "page (key)" : "page");
    check (f.view.right() < f.targets.x && f.namedPicker.right() < f.view.x, "the toggle stands between the waveform choice and TARGETS in the header row");
    check (f.smoothArea.x >= f.smoothTime.x && f.smoothArea.right() <= f.smoothTime.right()
           && f.smoothArea.bottom() + 2 == f.smoothTime.y && f.smoothTime.bottom() == f.stereo.bottom(),
           "the SMOOTH switch fits above its time dial, aligned with the bottom row");
    check (f.rate.h >= kTouch && f.phase.h >= kTouch, "the dial touch targets are at least 56 px");
    check (f.mono.h == kSwitchH && f.host.h == kSwitchH, "the SONG SYNC and MONO switches are 40 px high");
}

void testEditor()
{
    ui::ShapeEditorModel e;
    e.place (kTab);
    e.showEdit (true);   // the editor's controls stand around the EDIT canvas
    std::vector<std::pair<std::string, Rect>> cells { { "canvas", e.canvas.rect() } };
    static const char* const names[ui::ShapeEditorModel::kFields] = { "BACK", "TOOL", "SHAPES", "MORE", "UNDO", "REDO", "DELETE", "MOD", "SNAP", "LOOP", "SMOOTH",
                                                                      "CYCLE LINK", "LOOP LINK", "POINT", "X", "Y", "CURVE", "GRID X", "GRID Y", "PHASE", "BEND ALL", "MODE" };
    for (int f = 0; f < ui::ShapeEditorModel::kFields; ++f)
        if (f != ui::ShapeEditorModel::kMod)   // reserved: the MODULATION column follows the selection, there is no MOD button
            cells.push_back ({ names[f], e.rect (f) });
    noOverlap (cells, "editor");
    const Rect c = e.canvas.rect();
    check (c.w == kCanvasW && c.h == kEditCanvasH, "the editor canvas is 956 x 452");
    check (e.rect (ui::ShapeEditorModel::kMode).x == kTab.x + kColumnX && e.rect (ui::ShapeEditorModel::kGridX).x == kTab.x + kOuterColumnX
           && e.rect (ui::ShapeEditorModel::kGridX).right() == kTab.x + kPageRight, "the right columns stand at x 976 and 1132 and end at 1272");
}
}

int main()
{
    testPage (false);
    testPage (true);
    testEditor();
    if (g_fails == 0)
        std::printf ("lfo_layout_host: all checks passed\n");
    return g_fails == 0 ? 0 : 1;
}
