// SynthyBoy - MPC overlay tests: the LAYOUT of the oscillator page as DATA (osc_model.h `abcpage`, `layoutFull`, OscFullView): on the page of A / B / C (wavetable, sample, granular, spectral, multisample) no two cells
// overlap and every cell lies in its zone (left column, display, rows under the display, right column, header), the display is 640 wide; the Sub, the Noise and the old (not a page of a tab) screens keep the rectangles
// they had before the 2026-11-29 layout (embedded below, taken from origin/develop 394c25ce). Build: c++ -std=c++17 -I shell-mpc/overlay -I shell-mpc/ui -I shell-mpc -I core/include (and the other core/*/include) osc_layout_host.cpp
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdio>
#include <string>
#include <vector>

#include "../osc_ui.h"

using namespace synthyboy_mpc;
using namespace synthyboy_mpc::overlay;
using oscmodel::Instance;
using oscmodel::Kind;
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
const Rect kTab { 0, 110, 1280, 628 };   // the rectangle of the tab body in canvas coordinates (kTabY 110)

// ---- the rectangles of the old layout (the fields of dumpOf, 42 rects each): instance, kind, noise sample, native page
struct Old { int inst, kind, noiseSample, native; int v[168]; };
const Old kOld[] = {
    { 0, 0, 0, 0, {
        8, 218, 1264, 340, 12, 226, 64, 56, 8, 566, 1136, 172,
        1152, 604, 120, 72, 1152, 604, 120, 128, 164, 135, 790, 72,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        958, 135, 160, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 566, 448, 172,
        464, 566, 676, 172, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 604, 216, 128, 234, 604, 216, 128, 470, 604, 218, 128,
        692, 604, 218, 128, 914, 604, 218, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 0, 0, 0, 1, {
        8, 218, 1264, 292, 12, 226, 64, 56, 8, 518, 1136, 172,
        1152, 556, 120, 72, 1152, 556, 120, 128, 280, 135, 693, 72,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        977, 135, 141, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 147, 150, 48, 0, 0, 0, 0,
        280, 132, 838, 78, 1122, 139, 150, 64, 8, 518, 448, 172,
        464, 518, 676, 172, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 556, 216, 128, 234, 556, 216, 128, 470, 556, 218, 128,
        692, 556, 218, 128, 914, 556, 218, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 4, 0, 0, 0, {
        8, 218, 1264, 340, 12, 226, 64, 56, 8, 566, 1264, 172,
        1152, 604, 120, 72, 1152, 604, 120, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        164, 135, 475, 72, 643, 135, 475, 72, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 566, 535, 172,
        551, 566, 716, 172, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 604, 171, 128, 189, 604, 171, 128, 364, 604, 171, 128,
        557, 604, 173, 128, 734, 604, 173, 128, 911, 604, 173, 128,
        1088, 604, 173, 128, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 4, 0, 0, 1, {
        8, 218, 1264, 292, 12, 226, 64, 56, 8, 518, 1264, 172,
        1152, 556, 120, 72, 1152, 556, 120, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        280, 135, 417, 72, 701, 135, 417, 72, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 147, 150, 48, 0, 0, 0, 0,
        280, 132, 838, 78, 1122, 139, 150, 64, 8, 518, 535, 172,
        551, 518, 716, 172, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 556, 171, 128, 189, 556, 171, 128, 364, 556, 171, 128,
        557, 556, 173, 128, 734, 556, 173, 128, 911, 556, 173, 128,
        1088, 556, 173, 128, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 4, 0, 1, 0, {
        8, 218, 1264, 340, 12, 226, 64, 56, 8, 566, 1264, 172,
        1152, 604, 120, 72, 1152, 604, 120, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        164, 135, 954, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 566, 337, 172,
        353, 566, 452, 172, 813, 566, 452, 172, 0, 0, 0, 0,
        14, 604, 105, 128, 123, 604, 105, 128, 232, 604, 105, 128,
        359, 604, 107, 128, 470, 604, 107, 128, 581, 604, 107, 128,
        692, 604, 107, 128, 819, 604, 107, 128, 930, 604, 107, 128,
        1041, 604, 107, 128, 1152, 604, 107, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 4, 0, 1, 1, {
        8, 218, 1264, 292, 12, 226, 64, 56, 8, 518, 1264, 172,
        1152, 556, 120, 72, 1152, 556, 120, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        280, 135, 838, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 147, 150, 48, 0, 0, 0, 0,
        280, 132, 838, 78, 1122, 139, 150, 64, 8, 518, 337, 172,
        353, 518, 452, 172, 813, 518, 452, 172, 0, 0, 0, 0,
        14, 556, 105, 128, 123, 556, 105, 128, 232, 556, 105, 128,
        359, 556, 107, 128, 470, 556, 107, 128, 581, 556, 107, 128,
        692, 556, 107, 128, 819, 556, 107, 128, 930, 556, 107, 128,
        1041, 556, 107, 128, 1152, 556, 107, 128, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 1, 0, 0, 0, {
        8, 218, 1264, 296, 12, 226, 64, 56, 8, 522, 1136, 216,
        1152, 560, 120, 72, 1152, 560, 120, 172, 164, 135, 400, 72,
        568, 135, 279, 72, 568, 135, 219, 72, 791, 135, 56, 72,
        0, 0, 0, 0, 0, 0, 0, 0, 851, 132, 179, 78,
        1034, 135, 84, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 522, 564, 216,
        580, 522, 564, 216, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 560, 181, 172, 199, 560, 181, 172, 384, 560, 181, 78,
        586, 560, 552, 172, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 676, 181, 56, 14, 560, 181, 112, 806, 567, 300, 64,
        618, 560, 184, 78, 806, 661, 300, 64, 618, 654, 184, 78,
    } },
    { 1, 1, 0, 0, {
        8, 218, 1264, 296, 12, 226, 64, 56, 8, 522, 1136, 216,
        1152, 560, 120, 72, 1152, 560, 120, 172, 164, 135, 400, 72,
        568, 135, 279, 72, 568, 135, 219, 72, 791, 135, 56, 72,
        0, 0, 0, 0, 0, 0, 0, 0, 851, 132, 179, 78,
        1034, 135, 84, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 522, 564, 216,
        580, 522, 564, 216, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 560, 181, 172, 199, 560, 181, 172, 384, 560, 181, 78,
        586, 560, 552, 172, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 676, 181, 56, 14, 560, 181, 112, 806, 586, 300, 120,
        618, 560, 184, 172, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 1, 2, 0, 0, {
        8, 218, 1264, 296, 12, 226, 64, 56, 8, 522, 1136, 216,
        1152, 560, 120, 72, 1152, 560, 120, 172, 164, 135, 400, 72,
        568, 135, 279, 72, 568, 135, 219, 72, 791, 135, 56, 72,
        0, 0, 0, 0, 0, 0, 0, 0, 851, 132, 179, 78,
        1034, 135, 84, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 522, 481, 216,
        497, 522, 644, 216, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 582, 153, 128, 171, 582, 153, 128, 328, 582, 153, 128,
        503, 582, 155, 128, 662, 582, 155, 128, 821, 582, 155, 128,
        980, 582, 155, 128, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 1, 3, 0, 0, {
        8, 218, 1264, 296, 12, 226, 64, 56, 8, 522, 1136, 216,
        1152, 560, 120, 72, 1152, 560, 120, 172, 164, 135, 400, 72,
        568, 135, 279, 72, 568, 135, 219, 72, 791, 135, 56, 72,
        0, 0, 0, 0, 0, 0, 0, 0, 851, 132, 179, 78,
        1034, 135, 84, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 522, 564, 216,
        580, 522, 564, 216, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 560, 181, 172, 199, 560, 181, 172, 384, 560, 181, 78,
        586, 560, 552, 172, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 676, 181, 56, 14, 560, 181, 112, 806, 586, 300, 120,
        618, 560, 184, 172, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
    { 1, 4, 0, 0, {
        8, 218, 1264, 296, 12, 226, 64, 56, 8, 522, 1136, 216,
        1152, 560, 120, 72, 1152, 560, 120, 172, 164, 135, 400, 72,
        568, 135, 279, 72, 568, 135, 219, 72, 791, 135, 56, 72,
        0, 0, 0, 0, 0, 0, 0, 0, 851, 132, 179, 78,
        1034, 135, 84, 72, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 1122, 143, 150, 56, 8, 143, 84, 56,
        164, 132, 954, 78, 1122, 139, 150, 64, 8, 522, 564, 216,
        580, 522, 564, 216, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 560, 274, 172, 292, 560, 274, 172, 586, 560, 552, 172,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        14, 676, 274, 56, 14, 560, 274, 112, 806, 586, 300, 120,
        618, 560, 184, 172, 0, 0, 0, 0, 0, 0, 0, 0,
    } },
};

std::vector<Rect> dumpOf (const oscmodel::FullLayout& L)
{
    std::vector<Rect> v { L.display, L.power, L.panel, L.sideCell, L.subBlend, L.tSelector, L.tSource, L.tSourceStepper, L.tSourceDropdown, L.tKind, L.tSound, L.tPos, L.tOct, L.tStartPhase, L.tRandomPhase, L.tWaveMap,
                          L.routingArea, L.selectorArea, L.top, L.mix };
    for (int b = 0; b < oscmodel::kMaxBlocks; ++b)
        v.push_back (L.cells.block[b]);
    for (int i = 0; i < oscmodel::kMaxItems; ++i)
        v.push_back (L.cells.item[i]);
    v.push_back (L.cells.unisonGear);
    v.push_back (L.cells.unisonCount);
    for (int k = 0; k < 2; ++k)
    {
        v.push_back (L.cells.warpType[k]);
        v.push_back (L.cells.warpAmount[k]);
    }
    return v;
}

void testUnchanged()
{
    for (const Old& o : kOld)
    {
        oscmodel::FullState s;
        s.inst = static_cast<Instance> (o.inst);
        s.kind = static_cast<Kind> (o.kind);
        s.noiseSample = o.noiseSample != 0;
        s.pageTab = s.nativeSelector = s.nativeRouting = s.nativePower = o.native != 0;
        const auto v = dumpOf (oscmodel::layoutFull (kTab, s));
        bool same = v.size() * 4 == 168;
        for (size_t i = 0; same && i < v.size(); ++i)
            same = v[i].x == o.v[i * 4] && v[i].y == o.v[i * 4 + 1] && v[i].w == o.v[i * 4 + 2] && v[i].h == o.v[i * 4 + 3];
        check (same, "layout unchanged: instance " + std::to_string (o.inst) + " kind " + std::to_string (o.kind) + " noise sample " + std::to_string (o.noiseSample) + " native " + std::to_string (o.native));
    }
    // PAN and LEVEL of the Sub and the Noise: bottom right as before
    for (Instance inst : { Instance::Sub, Instance::Noise })
    {
        OscFullView v;
        v.place (kTab);
        v.setPageTab (true);
        v.setNativeInstanceSelector (true);
        v.setNativeRouting (true);
        v.setInstance (inst, Kind::Wavetable);
        check (v.panArea() == Rect { 864, 690, 202, 48 } && v.levelArea() == Rect { 1070, 690, 202, 48 }, "PAN / LEVEL of the Sub and the Noise stay at the bottom right");
        check (! v.hasNativeTune(), "the Sub and the Noise have no tune card");
    }
    // A / B / C that is not a page of a tab: the old PAN / LEVEL place and the old card
    {
        OscFullView v;
        v.place (kTab);
        v.setNativeRouting (true);
        v.setInstance (Instance::A, Kind::Wavetable);
        check (v.panArea() == Rect { 864, 690, 202, 48 } && v.levelArea() == Rect { 1070, 690, 202, 48 }, "A outside a tab page: PAN / LEVEL at the old place");
    }
}

// ---- the page of A / B / C
struct Named { std::string name; Rect r; int zone; };
enum Zone { kHeader, kLeft, kDisplay, kRows, kRight, kAnywhere };   // kAnywhere: no zone check (the power button: its mirror is 64 x 56 at 54, 8, the skin cell is 40 x 40 at 83, 8; unchanged by this layout)
const char* const kZoneName[] = { "header", "left column", "display", "rows", "right column", "tab" };

Rect zoneRect (int z)
{
    namespace a = oscmodel::abcpage;
    switch (z)
    {
        case kHeader: return { 0, 0, 1280, 56 };
        case kLeft: return a::kLeft;
        case kDisplay: return a::kDisplay;
        case kRows: return a::kRows;
        case kRight: return a::kRight;
        default: return { 0, 0, 1280, 628 };
    }
}

std::vector<Named> cellsOf (const OscFullView& v)
{
    const auto& L = v.layout();
    std::vector<Named> c;
    const auto add = [&] (const char* n, const Rect& r, int zone)
    {
        if (! r.empty())
            c.push_back ({ n, { r.x - kTab.x, r.y - kTab.y, r.w, r.h }, zone });
    };
    add ("TYPE", L.tSelector, kHeader);
    add ("SOURCE stepper", L.tSourceStepper, kHeader);
    add ("SOURCE dropdown", L.tSourceDropdown, kHeader);
    add ("ROUTE", L.routingArea, kHeader);
    add ("power", v.powerRect(), kAnywhere);
    add ("display", L.display, kDisplay);
    add ("LEVEL", v.levelArea(), kLeft);
    add ("PAN", v.panArea(), kLeft);
    add ("tune card", v.tuneArea(), kLeft);
    add ("position", L.tPos, kRight);
    namespace a = oscmodel::abcpage;
    if (v.kind() == Kind::Wavetable)
        add ("MAP", L.tWaveMap, kRight);
    add ("TRACK", v.kind() == Kind::Wavetable ? Rect { kTab.x + a::kTrackWt.x, kTab.y + a::kTrackWt.y, a::kTrackWt.w, a::kTrackWt.h }
                                              : Rect { kTab.x + a::kTrackOther.x, kTab.y + a::kTrackOther.y, a::kTrackOther.w, a::kTrackOther.h }, kRight);
    if (v.kind() == Kind::Wavetable || v.kind() == Kind::Sample || v.kind() == Kind::Spectral)
        add ("PHASE", L.tStartPhase, kRows);
    if (v.kind() == Kind::Wavetable || v.kind() == Kind::Multisample)
        add ("RAND", L.tRandomPhase, kRows);
    static const char* const kExtraNames[a::kExtras] = { "ENV", "REGION", "SLICE", "FILTER", "SCAN", "GRAIN", "WINDOW", "OPTIONS", "OVERRIDE", "VEL TRACK", "VOICES", "LEN RAND", "PAN RAND", "LVL RAND", "LOOP" };
    for (int e = 0; e < a::kExtras; ++e)
        add (kExtraNames[e], L.extra[e], e == a::ExOptions ? kHeader : kRight);
    add ("DETAIL", L.cells.unisonGear, kHeader);
    add ("BLEND", v.kind() == Kind::Granular ? Rect {} : L.cells.blend, kRows);
    add ("warp 1 phase", L.cells.warpPhase[0], kRows);
    add ("warp 2 phase", L.cells.warpPhase[1], kRows);
    add ("voices", L.cells.unisonCount, kRows);
    add ("warp 1 type", L.cells.warpType[0], kRows);
    add ("warp 1 amount", L.cells.warpAmount[0], kRows);
    add ("warp 2 type", L.cells.warpType[1], kRows);
    add ("warp 2 amount", L.cells.warpAmount[1], kRows);
    for (int i = 0; i < oscmodel::kMaxItems && L.preset != nullptr && i < L.preset->numItems; ++i)
    {
        const auto slot = L.preset->items[i].slot;
        using S = oscmodel::PanelSlot;
        if (slot == S::Detune || slot == S::Dens || slot == S::Length || slot == S::Offset || slot == S::Dir || slot == S::Pitch || slot == S::WarpMenu)
            add (L.preset->items[i].label, L.cells.item[i], kRows);
    }
    return c;
}

OscFullView pageOf (Instance inst, Kind kind, bool warp1, bool warp2)
{
    OscFullView v;
    v.place (kTab);
    v.setPageTab (true);
    v.setNativeInstanceSelector (true);
    v.setNativeRouting (true);
    v.setNativePower (true);
    v.setInstance (inst, kind);
    v.setWarpApplies (0, warp1);
    v.setWarpApplies (1, warp2);
    return v;
}

void testPage()
{
    namespace a = oscmodel::abcpage;
    int pages = 0;
    for (Instance inst : { Instance::A, Instance::B, Instance::C })
        for (int k = 0; k < 5; ++k)
            for (int w = 0; w < 4; ++w)
            {
                const Kind kind = static_cast<Kind> (k);
                const OscFullView v = pageOf (inst, kind, (w & 1) != 0, (w & 2) != 0);
                const std::string tag = std::string (oscmodel::instanceName (inst)) + " kind " + std::to_string (k) + " warp mask " + std::to_string (w);
                ++pages;
                check (v.displayRect() == Rect { kTab.x + 268, kTab.y + 64, 636, 428 }, tag + ": the display is 636 x 428 at 268, 64");
                check (a::kDisplay.x == a::kLeft.right() + 8 && a::kDisplay.right() + 8 == a::kRight.x && a::kDisplay.y == 64 && a::kDisplay.bottom() + 8 == a::kRows.y, tag + ": the display fills the exact remaining room with 8 px gaps");
                check (v.hasNativeTune(), tag + ": the tune card is there");
                auto cells = cellsOf (v);
                for (const Named& n : cells)
                    check (zoneRect (n.zone).contains (n.r), tag + ": " + n.name + " lies in the " + kZoneName[n.zone] + " zone");
                for (size_t i = 0; i < cells.size(); ++i)
                    for (size_t j = i + 1; j < cells.size(); ++j)
                        check (! cells[i].r.overlaps (cells[j].r), tag + ": " + cells[i].name + " does not overlap " + cells[j].name);
                const auto has = [&] (const char* n) { for (const Named& c : cells) if (c.name == n) return true; return false; };
                check (v.layout().tPos.w == a::kFrame.w && v.layout().tPos.h == a::kFrame.h, tag + ": the position dial is 176 x 64");
                if (kind == Kind::Wavetable)
                {
                    check (has ("MAP") && has ("PHASE") && has ("RAND"), tag + ": MAP, PHASE and RAND");
                    check (has ("warp 1 type") && has ("warp 2 type"), tag + ": both warp slots");
                    check (! v.layout().cells.warpAmount[0].empty() && ! v.layout().cells.warpAmount[1].empty(), tag + ": the amount dials stay on the page (read-only while their warp does not apply)");
                }
            }
    check (pages == 60, "60 pages were checked");

    // the four blocks of the bottom row: 310 x 120 in one row at y 500..620, 8 px gaps
    check (a::blockAt (0) == Rect { 8, 500, 310, 120 } && a::blockAt (1) == Rect { 326, 500, 310, 120 } && a::blockAt (2) == Rect { 644, 500, 310, 120 } && a::blockAt (3) == Rect { 962, 500, 310, 120 }, "table: the four blocks");
    check (a::blockAt (1).x - a::blockAt (0).right() == 8 && a::blockAt (2).x - a::blockAt (1).right() == 8 && a::blockAt (3).x - a::blockAt (2).right() == 8, "table: 8 px gaps between the blocks");
    // the table for the wavetable page of A (UNISON | PHASE | WARP 1 | WARP 2; the places of every cell)
    const OscFullView v = pageOf (Instance::A, Kind::Wavetable, true, true);
    const auto& L = v.layout();
    const auto rel = [] (const Rect& r) { return Rect { r.x - kTab.x, r.y - kTab.y, r.w, r.h }; };
    check (rel (L.display) == Rect { 268, 64, 636, 428 }, "table: display");
    check (rel (v.levelArea()) == Rect { 8, 64, 122, 64 } && rel (v.panArea()) == Rect { 138, 64, 122, 64 } && rel (v.tuneArea()) == Rect { 8, 138, 252, 126 }, "table: LEVEL, PAN, tune card");
    check (rel (L.tPos) == Rect { 1096, 64, 176, 64 } && rel (L.tWaveMap) == Rect { 1096, 136, 128, 48 }, "table: FRAME, MAP");
    check (rel (L.tSourceStepper) == Rect { 359, 8, 489, 40 } && rel (L.tSourceDropdown) == Rect { 856, 8, 83, 40 }
           && rel (L.extra[a::ExOptions]) == Rect { 947, 8, 83, 40 } && rel (L.cells.unisonGear) == Rect { 1038, 8, 76, 40 }
           && rel (L.routingArea) == Rect { 1122, 8, 150, 40 }, "table: header cells including OPTIONS, DETAIL, ROUTE");
    check (rel (L.cells.unisonCount) == Rect { 72, 578, 242, 42 } && rel (L.cells.item[1]) == Rect { 8, 522, 155, 56 } && rel (L.cells.blend) == Rect { 163, 522, 155, 56 }, "table: UNISON voices text, DETUNE and BLEND dials");
    check (rel (L.tStartPhase) == Rect { 326, 532, 155, 56 } && rel (L.tRandomPhase) == Rect { 481, 532, 155, 56 }, "table: PHASE, RAND");
    check (rel (L.cells.warpType[0]) == Rect { 708, 578, 242, 42 } && rel (L.cells.warpAmount[0]) == Rect { 644, 522, 155, 56 } && rel (L.cells.warpPhase[0]) == Rect { 799, 522, 155, 56 }, "table: warp 1");
    check (rel (L.cells.warpType[1]) == Rect { 1026, 578, 242, 42 } && rel (L.cells.warpAmount[1]) == Rect { 962, 522, 155, 56 } && rel (L.cells.warpPhase[1]) == Rect { 1117, 522, 155, 56 }, "table: warp 2");
    const OscFullView off = pageOf (Instance::A, Kind::Wavetable, false, false);
    check (rel (off.layout().cells.warpType[0]) == rel (L.cells.warpType[0]) && rel (off.layout().cells.warpAmount[1]) == rel (L.cells.warpAmount[1]), "table: the warp blocks do not move while no warp applies");
    // the granular blocks: GRAIN (DENS, LENGTH) | RANDOM (OFFSET, DIR) | the WARP type field | PITCH
    const OscFullView g = pageOf (Instance::A, Kind::Granular, true, true);
    const auto& GL = g.layout();
    const auto item = [&] (oscmodel::PanelSlot sl) { return rel (GL.cells.item[g.indexOf (sl)]); };
    check (item (oscmodel::PanelSlot::Dens) == Rect { 8, 532, 155, 56 } && item (oscmodel::PanelSlot::Length) == Rect { 163, 532, 155, 56 }
           && item (oscmodel::PanelSlot::Offset) == Rect { 326, 532, 155, 56 } && item (oscmodel::PanelSlot::Dir) == Rect { 481, 532, 155, 56 }
           && item (oscmodel::PanelSlot::WarpMenu) == Rect { 644, 531, 300, 58 } && item (oscmodel::PanelSlot::Pitch) == Rect { 962, 528, 176, 64 }, "table: granular blocks");
    // the right column of every type (the controls and the page buttons of the removed page)
    const auto ex = [&] (const OscFullView& pv, int e) { return rel (pv.layout().extra[e]); };
    check (ex (g, a::ExGrain) == Rect { 912, 192, 176, 56 } && ex (g, a::ExWindow) == Rect { 1096, 192, 176, 56 } && ex (g, a::ExVoices) == Rect { 912, 256, 176, 48 } && ex (g, a::ExLoop) == Rect { 1096, 256, 176, 56 }
           && ex (g, a::ExLenRand) == Rect { 912, 320, 176, 64 } && ex (g, a::ExPanRand) == Rect { 1096, 320, 176, 64 } && ex (g, a::ExLvlRand) == Rect { 1096, 392, 176, 64 }, "table: granular right column");
    const OscFullView mu = pageOf (Instance::B, Kind::Multisample, true, true), sa = pageOf (Instance::B, Kind::Sample, true, true), sp = pageOf (Instance::C, Kind::Spectral, true, true);
    check (ex (mu, a::ExEnv) == Rect { 912, 192, 176, 56 } && ex (mu, a::ExVelOverride) == Rect { 1096, 192, 176, 56 } && ex (mu, a::ExVelTrack) == Rect { 1096, 256, 176, 48 }, "table: multisample right column");
    check (ex (sa, a::ExRegion) == Rect { 912, 192, 176, 56 } && ex (sa, a::ExSlice) == Rect { 1096, 192, 176, 56 } && ex (sp, a::ExFilter) == Rect { 912, 192, 176, 56 } && ex (sp, a::ExScan) == Rect { 1096, 192, 176, 56 }, "table: sample and spectral right column");
    // the other types: the same four blocks as the wavetable page (UNISON | PHASE or RAND | WARP 1 | WARP 2)
    check (rel (sa.layout().cells.unisonCount) == Rect { 72, 578, 242, 42 } && rel (sa.layout().cells.warpType[0]) == Rect { 708, 578, 242, 42 } && rel (sa.layout().cells.warpType[1]) == Rect { 1026, 578, 242, 42 }, "table: sample blocks");
    check (rel (sa.layout().tStartPhase) == Rect { 326, 532, 155, 56 } && rel (mu.layout().tRandomPhase) == Rect { 326, 532, 155, 56 }, "table: sample PHASE and multisample RAND in block 1");
    const OscFullView& sm = sa;
    // the tune card: PAN / LEVEL / the card are the same on every type
    check (rel (sm.levelArea()) == Rect { 8, 64, 122, 64 } && rel (sm.tuneArea()) == Rect { 8, 138, 252, 126 }, "table: LEVEL and the card on the other types");
}
}

// ---- the MORE page is gone (owner, 2026-11-29): no spec page of that name, and everything it held stands on the main page of its type (a rectangle in the layout of the type), and the OPTIONS table holds no parameter that
// the main page of the same type binds. The keys of the main page per type are those of bindFull / bindPanel / bindExtras (osc_ui.h).
bool condApplies (oscspec::Cond) { return true; }   // OPTIONS: every control (a state of the parameters can hold)
std::vector<std::string> mainKeys (Kind k)
{
    std::vector<std::string> keys { "on", "transpose", "pitch_coarse", "pitch_track", "tune", "type", "unison.blend" };
    switch (k)
    {
        case Kind::Wavetable: for (const char* x : { "frame", "phase", "random_phase", "unison.voices", "unison.detune", "warp.type", "warp.amount", "warp.phase", "warp2.type", "warp2.amount", "warp2.phase" }) keys.push_back (x); break;
        case Kind::Multisample: for (const char* x : { "multi.timbre", "random_phase", "multi.vel_override", "multi.vel_track", "unison.voices", "unison.detune", "warp.type", "warp.amount", "warp.phase", "warp2.type", "warp2.amount", "warp2.phase" }) keys.push_back (x); break;
        case Kind::Sample: for (const char* x : { "sample.scan", "phase", "unison.voices", "unison.detune", "warp.type", "warp.amount", "warp.phase", "warp2.type", "warp2.amount", "warp2.phase" }) keys.push_back (x); break;
        case Kind::Spectral: for (const char* x : { "spec.position", "phase", "unison.voices", "unison.detune", "warp.type", "warp.amount", "warp.phase", "warp2.type", "warp2.amount", "warp2.phase" }) keys.push_back (x); break;
        case Kind::Granular: for (const char* x : { "gran.position", "gran.density", "gran.length", "gran.rand_offset", "gran.rand_dir", "gran.rand_pitch", "warp.type", "unison.voices", "gran.rand_length", "gran.rand_pan", "gran.rand_level", "gran.loop_grains" }) keys.push_back (x); break;
    }
    return keys;
}
// ---- every value text on the page belongs to the control of its dial. The host draws the skin's replacementStrings of a handle instead of its display (skin/TUI.json, Parameter 2979 .. 2997 are the Sub / Noise
// choice and switch handles), so a control that shows a text must stand on a settings slot with none (a BLEND on Parameter 2987 read "Digital Hash"). The skin side is in scripts/tests/test_osc_abc_layout.py.
void testExtraSlots()
{
    namespace n = nativeui::osc;
    namespace a = oscmodel::abcpage;
    static const bool kReplacement[19] = { true, false, false, false, true, true, true, true, true, false, false, false, false, true, true, false, true, true, true };   // slot k = Parameter 2979 + k
    bool used[19] = {};
    for (int e = 0; e < n::kAbcExtras; ++e)
    {
        const int slot = n::abcSettingIndex (n::kAbcExtraBase + e);
        check (slot >= 0 && slot < 19 && ! used[slot], "every extra has its own settings slot");
        if (slot >= 0 && slot < 19)
        {
            used[slot] = true;
            check (! (n::abcExtraShowsText (e) && kReplacement[slot]), "an extra that shows a text is not on a slot with replacement strings: extra " + std::to_string (e));
        }
    }
    // the choice text lines are touch targets of at least 40 px that stay inside their block
    for (int col = 0; col < 4; ++col)
    {
        const Rect b = a::blockAt (col), t = a::choiceOf (b);
        check (t.h >= 40 && b.contains (t), "the choice text of a block is a touch target of at least 40 px inside the block");
    }
    check (a::kTuneOct.h >= 40 && a::kOptions.h >= 40 && a::kDetail.h >= 40, "touch targets in the tune grid and header are at least 40 px high");
}

void testNoMore()
{
    namespace a = oscmodel::abcpage;
    for (const oscspec::Spec& sp : oscspec::kSpecs)
        check (std::string (sp.title) != "MORE", "no detail page is called MORE");
    check (oscspec::specOf (17) == nullptr, "no detail page has the id of the removed page");
    int pairs = 0;
    for (int kk = 0; kk < 5; ++kk)
    {
        const Kind kind = static_cast<Kind> (kk);
        const auto main = mainKeys (kind);
        const oscspec::Spec* sp = oscspec::specOf (oscspec::kOptions);
        for (int i = 0; i < sp->numCtls; ++i)
        {
            const oscspec::Ctl& c = sp->ctls[i];
            if (! condApplies (c.cond))
                continue;
            ++pairs;
            for (const std::string& m : main)
                check (std::string (c.key) != m, std::string ("kind ") + std::to_string (kk) + ": OPTIONS " + c.label + " (" + c.key + ") is also on the main page");
        }
    }
    check (pairs > 80, "the duplicate check looked at the controls of the OPTIONS table for the five types");
    // OPTIONS keeps both controls of transpose_snap: the mask writes bits 0 .. 11, SNAP NOTE bit 12 (osc_ui.h n::Snap), they are not duplicates
    int snap = 0;
    const oscspec::Spec* options = oscspec::specOf (oscspec::kOptions);
    for (int i = 0; i < options->numCtls; ++i)
        snap += std::string (options->ctls[i].key) == "transpose_snap";
    check (snap == 2, "OPTIONS: the NOTES mask and the SNAP NOTE bit both stay");
    // every control and page button of the removed page has a place on the page of every type that had it
    for (Instance inst : { Instance::A, Instance::B, Instance::C })
        for (int kk = 0; kk < 5; ++kk)
        {
            const Kind kind = static_cast<Kind> (kk);
            const OscFullView v = pageOf (inst, kind, true, true);
            const auto& L = v.layout();
            const std::string tag = std::string ("kind ") + std::to_string (kk) + ": ";
            const auto placed = [&] (const Rect& r, const char* what) { check (! r.empty(), tag + what + " has a place on the main page"); };
            placed (L.extra[a::ExOptions], "OPTIONS");
            placed (L.cells.unisonGear, kind == Kind::Granular ? "UNISON" : "DETAIL");
            if (kind != Kind::Granular)
            {
                placed (L.cells.blend, "BLEND");
                placed (L.cells.warpPhase[0], "W1 PHASE");
                placed (L.cells.warpPhase[1], "W2 PHASE");
                placed (L.cells.warpType[1], "WARP 2");
                placed (L.cells.warpAmount[1], "W2 AMOUNT");
                placed (L.cells.unisonCount, "VOICES");
            }
            if (kind == Kind::Sample || kind == Kind::Spectral) placed (L.tStartPhase, "PHASE");
            if (kind == Kind::Multisample) { placed (L.tRandomPhase, "RAND"); placed (L.extra[a::ExEnv], "ENV"); placed (L.extra[a::ExVelOverride], "OVERRIDE"); placed (L.extra[a::ExVelTrack], "VEL TRACK"); }
            if (kind == Kind::Sample) { placed (L.extra[a::ExRegion], "REGION"); placed (L.extra[a::ExSlice], "SLICE"); }
            if (kind == Kind::Spectral) { placed (L.extra[a::ExFilter], "FILTER"); placed (L.extra[a::ExScan], "SCAN"); }
            if (kind == Kind::Granular)
                for (int e : { a::ExGrain, a::ExWindow, a::ExVoices, a::ExLenRand, a::ExPanRand, a::ExLvlRand, a::ExLoop })
                    placed (L.extra[e], "a granular control of the removed page");
        }
}

int main()
{
    testUnchanged();
    testPage();
    testNoMore();
    testExtraSlots();
    if (g_fails == 0)
        std::printf ("PASS  osc_layout_host: all checks\n");
    else
        std::printf ("%d FAILED\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
