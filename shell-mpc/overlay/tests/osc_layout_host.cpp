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
    std::vector<Rect> v { L.display, L.power, L.panel, L.more, L.subBlend, L.tSelector, L.tSource, L.tSourceStepper, L.tSourceDropdown, L.tKind, L.tSound, L.tPos, L.tOct, L.tStartPhase, L.tRandomPhase, L.tWaveMap,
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
    add ("power", v.powerRect(), kAnywhere);
    add ("display", L.display, kDisplay);
    add ("LEVEL", v.levelArea(), kLeft);
    add ("PAN", v.panArea(), kLeft);
    add ("tune card", v.tuneArea(), kLeft);
    add ("position", L.tPos, kRight);
    if (L.preset != nullptr && L.preset == &oscmodel::presets::kWavetableFull && v.kind() == Kind::Wavetable)   // MAP, PHASE and RAND: the wavetable type only
    {
        add ("MAP", L.tWaveMap, kRight);
        add ("PHASE", L.tStartPhase, kRows);
        add ("RAND", L.tRandomPhase, kRows);
    }
    add ("MORE", L.more, kRight);
    add ("DETAIL", L.cells.unisonGear, kRight);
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
                check (v.displayRect() == Rect { kTab.x + 256, kTab.y + 72, 640, 236 }, tag + ": the display is 640 x 236 at 256, 72");
                check (v.displayRect().w == 640, tag + ": the display is 640 wide");
                check (v.hasNativeTune(), tag + ": the tune card is there");
                auto cells = cellsOf (v);
                for (const Named& n : cells)
                    check (zoneRect (n.zone).contains (n.r), tag + ": " + n.name + " lies in the " + kZoneName[n.zone] + " zone");
                for (size_t i = 0; i < cells.size(); ++i)
                    for (size_t j = i + 1; j < cells.size(); ++j)
                        check (! cells[i].r.overlaps (cells[j].r), tag + ": " + cells[i].name + " does not overlap " + cells[j].name);
                const auto has = [&] (const char* n) { for (const Named& c : cells) if (c.name == n) return true; return false; };
                if (kind == Kind::Wavetable)
                {
                    check (v.layout().tPos.w == a::kFrame.w && has ("MAP") && has ("PHASE") && has ("RAND"), tag + ": FRAME (146 px), MAP, PHASE and RAND");
                    check (has ("warp 1 type") && has ("warp 2 type"), tag + ": both warp slots");
                    check (! v.layout().cells.warpAmount[0].empty() && ! v.layout().cells.warpAmount[1].empty(), tag + ": the amount dials stay on the page (read-only while their warp does not apply)");
                }
                else
                    check (v.layout().tPos.w == a::kScan.w, tag + ": the position control is 278 px wide");
            }
    check (pages == 60, "60 pages were checked");

    // the four blocks of the grid: 316 wide, one grid of two columns and two rows, 8 px gaps
    check (a::blockAt (0, 0) == Rect { 256, 320, 316, 84 } && a::blockAt (1, 0) == Rect { 580, 320, 316, 84 } && a::blockAt (0, 1) == Rect { 256, 412, 316, 84 } && a::blockAt (1, 1) == Rect { 580, 412, 316, 84 }, "table: the four blocks");
    check (a::blockAt (1, 0).x - a::blockAt (0, 0).right() == 8 && a::blockAt (0, 1).y - a::blockAt (0, 0).bottom() == 8, "table: 8 px gaps between the blocks");
    // the table for the wavetable page of A (UNISON | PHASE / WARP 1 | WARP 2; the places of every cell)
    const OscFullView v = pageOf (Instance::A, Kind::Wavetable, true, true);
    const auto& L = v.layout();
    const auto rel = [] (const Rect& r) { return Rect { r.x - kTab.x, r.y - kTab.y, r.w, r.h }; };
    check (rel (L.display) == Rect { 256, 72, 640, 236 }, "table: display");
    check (rel (v.levelArea()) == Rect { 8, 72, 202, 48 } && rel (v.panArea()) == Rect { 8, 128, 202, 48 } && rel (v.tuneArea()) == Rect { 8, 184, 232, 154 }, "table: LEVEL, PAN, tune card");
    check (rel (L.tPos) == Rect { 912, 72, 146, 48 } && rel (L.tWaveMap) == Rect { 912, 128, 128, 48 }, "table: FRAME, MAP");
    check (rel (L.more) == Rect { 912, 572, 125, 48 } && rel (L.cells.unisonGear) == Rect { 1045, 564, 181, 56 }, "table: MORE, DETAIL");
    check (rel (L.cells.unisonCount) == Rect { 304, 378, 264, 26 } && rel (L.cells.item[1]) == Rect { 256, 338, 316, 40 }, "table: UNISON voices text, DETUNE dial");
    check (rel (L.tStartPhase) == Rect { 580, 338, 158, 52 } && rel (L.tRandomPhase) == Rect { 738, 338, 158, 52 }, "table: PHASE, RAND");
    check (rel (L.cells.warpType[0]) == Rect { 304, 470, 264, 26 } && rel (L.cells.warpAmount[0]) == Rect { 256, 430, 316, 40 }, "table: warp 1");
    check (rel (L.cells.warpType[1]) == Rect { 628, 470, 264, 26 } && rel (L.cells.warpAmount[1]) == Rect { 580, 430, 316, 40 }, "table: warp 2");
    const OscFullView off = pageOf (Instance::A, Kind::Wavetable, false, false);
    check (rel (off.layout().cells.warpType[0]) == rel (L.cells.warpType[0]) && rel (off.layout().cells.warpAmount[1]) == rel (L.cells.warpAmount[1]), "table: the warp blocks do not move while no warp applies");
    // the granular blocks: GRAIN (DENS, LENGTH) | RANDOM (OFFSET, DIR) / the WARP type field | PITCH
    const OscFullView g = pageOf (Instance::A, Kind::Granular, true, true);
    const auto& GL = g.layout();
    const auto item = [&] (oscmodel::PanelSlot sl) { return rel (GL.cells.item[g.indexOf (sl)]); };
    check (item (oscmodel::PanelSlot::Dens) == Rect { 256, 338, 158, 52 } && item (oscmodel::PanelSlot::Length) == Rect { 414, 338, 158, 52 }
           && item (oscmodel::PanelSlot::Offset) == Rect { 580, 338, 158, 52 } && item (oscmodel::PanelSlot::Dir) == Rect { 738, 338, 158, 52 }
           && item (oscmodel::PanelSlot::WarpMenu) == Rect { 256, 412, 300, 58 } && item (oscmodel::PanelSlot::Pitch) == Rect { 580, 412, 184, 58 }, "table: granular blocks");
    // the other types: UNISON | WARP 1
    const OscFullView sm = pageOf (Instance::B, Kind::Sample, true, false);
    check (rel (sm.layout().cells.warpType[0]) == Rect { 628, 378, 264, 26 } && rel (sm.layout().cells.warpAmount[0]) == Rect { 580, 338, 316, 40 }, "table: sample warp 1 in the second column of the first row");
    check (rel (sm.layout().cells.unisonCount) == Rect { 304, 378, 264, 26 }, "table: sample UNISON in the first column of the first row");
    // the tune card: PAN / LEVEL / the card are the same on every type
    check (rel (sm.levelArea()) == Rect { 8, 72, 202, 48 } && rel (sm.tuneArea()) == Rect { 8, 184, 232, 154 }, "table: LEVEL and the card on the other types");
}
}

// ---- the MORE and OPTIONS tables hold no parameter that the main page of the same type binds (owner, 2026-11-29: one parameter, one place). The keys of the main page per type are those of bindFull / bindPanel (osc_ui.h):
// the header power, the pitch card (OCT, SEM, CRS, TRACK, FIN), the position control, the preset of the type; the page of A / B / C shows WARP 2 for the wavetable type only (`warpSingle`).
bool condApplies (oscspec::Cond c, Kind k)
{
    using C = oscspec::Cond;
    switch (c)
    {
        case C::KWave: return k == Kind::Wavetable;
        case C::KMulti: return k == Kind::Multisample;
        case C::KSample: return k == Kind::Sample;
        case C::KSpec: return k == Kind::Spectral;
        case C::KGran: return k == Kind::Granular;
        case C::NotGran: return k != Kind::Granular;
        case C::MultiSampleSpec: case C::Warp2AmtOn: return k == Kind::Multisample || k == Kind::Sample || k == Kind::Spectral;
        case C::PhaseKinds: return k == Kind::Sample || k == Kind::Spectral;
        case C::RandKinds: return k == Kind::Multisample;
        default: return true;   // a state of the parameters (the warps, the loop, ...): it can hold
    }
}
std::vector<std::string> mainKeys (Kind k)
{
    std::vector<std::string> keys { "on", "transpose", "pitch_coarse", "pitch_track", "tune", "type" };
    switch (k)
    {
        case Kind::Wavetable: for (const char* x : { "frame", "phase", "random_phase", "unison.voices", "unison.detune", "warp.type", "warp.amount", "warp2.type", "warp2.amount" }) keys.push_back (x); break;
        case Kind::Multisample: for (const char* x : { "multi.timbre", "unison.voices", "unison.detune", "warp.type", "warp.amount" }) keys.push_back (x); break;
        case Kind::Sample: for (const char* x : { "sample.scan", "unison.voices", "unison.detune", "warp.type", "warp.amount" }) keys.push_back (x); break;
        case Kind::Spectral: for (const char* x : { "spec.position", "unison.voices", "unison.detune", "warp.type", "warp.amount" }) keys.push_back (x); break;
        case Kind::Granular: for (const char* x : { "gran.position", "gran.density", "gran.length", "gran.rand_offset", "gran.rand_dir", "gran.rand_pitch", "warp.type" }) keys.push_back (x); break;
    }
    return keys;
}
void testNoDuplicates()
{
    int pairs = 0;
    for (int kk = 0; kk < 5; ++kk)
    {
        const Kind kind = static_cast<Kind> (kk);
        const auto main = mainKeys (kind);
        for (int page : { oscspec::kMore, oscspec::kOptions })
        {
            const oscspec::Spec* sp = oscspec::specOf (page);
            for (int i = 0; sp != nullptr && i < sp->numCtls; ++i)
            {
                const oscspec::Ctl& c = sp->ctls[i];
                if (c.kind == oscspec::K::Page || ! condApplies (c.cond, kind))
                    continue;
                std::string key = c.key;
                if (key == "transpose_sem")
                    key = "transpose";
                ++pairs;
                for (const std::string& m : main)
                    check (key != m, std::string ("kind ") + std::to_string (kk) + ": " + (page == oscspec::kMore ? "MORE " : "OPTIONS ") + c.label + " (" + c.key + ") is also on the main page");
            }
        }
    }
    check (pairs > 100, "the duplicate check looked at the controls of both tables for the five types");
    // the OPTIONS page keeps both controls of transpose_snap: the mask writes bits 0 .. 11, SNAP NOTE bit 12 (osc_ui.h n::Snap), they are not duplicates
    int snap = 0;
    const oscspec::Spec* options = oscspec::specOf (oscspec::kOptions);
    for (int i = 0; i < options->numCtls; ++i)
        snap += std::string (options->ctls[i].key) == "transpose_snap";
    check (snap == 2, "OPTIONS: the NOTES mask and the SNAP NOTE bit both stay");
}

int main()
{
    testUnchanged();
    testPage();
    testNoDuplicates();
    if (g_fails == 0)
        std::printf ("PASS  osc_layout_host: all checks\n");
    else
        std::printf ("%d FAILED\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
