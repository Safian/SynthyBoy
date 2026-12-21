// Acceptance test of shell-mpc/content_undo_curves.h: the part of the content the MPC's UNDO / REDO of kContentUndoRev restores (the drawn curves
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
// only; a sample, a wavetable or a macro name that changed between two curve edits stays). Built and run by run_content_undo_curves_test.sh.
#include "content_undo_curves.h"
#include "content_undo_ring.h"

#include <cstdio>
#include <type_traits>
#include <vector>

namespace
{
int failures = 0;
void check (bool ok, const char* what, int line)
{
    if (! ok)
    {
        std::printf ("FAIL line %d: %s\n", line, what);
        ++failures;
    }
}
#define CHECK(x) check ((x), #x, __LINE__)

using synthyboy::ContentPoint;
using synthyboy::StateContent;
using synthyboy_mpc::ContentCurves;

static_assert (std::is_same<decltype (synthyboy_mpc::curvesOf (std::declval<const StateContent&>())), ContentCurves>::value, "curvesOf returns ContentCurves by value");
static_assert (std::is_same<decltype (synthyboy_mpc::applyCurves (std::declval<StateContent&>(), std::declval<const ContentCurves&>())), void>::value, "applyCurves returns void");
static_assert (std::is_same<decltype (ContentCurves::lfoShapes), std::vector<synthyboy::ContentLfoShape>>::value, "lfoShapes");
static_assert (std::is_same<decltype (ContentCurves::velocityCurve), std::vector<ContentPoint>>::value, "velocityCurve");
static_assert (std::is_same<decltype (ContentCurves::noteCurve), std::vector<ContentPoint>>::value, "noteCurve");
static_assert (std::is_same<decltype (ContentCurves::filterCurves), std::vector<synthyboy::ContentFilterCurve>>::value, "filterCurves");

// The comparisons of the core (content_state.cpp) pull in the engine's tables: the test compares what it uses itself.
bool samePoints (const std::vector<ContentPoint>& a, const std::vector<ContentPoint>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].power != b[i].power)
            return false;
    return true;
}
bool sameCurves (const StateContent& a, const StateContent& b)
{
    if (a.lfoShapes.size() != b.lfoShapes.size() || a.filterCurves.size() != b.filterCurves.size())
        return false;
    for (size_t i = 0; i < a.lfoShapes.size(); ++i)
        if (a.lfoShapes[i].lfo != b.lfoShapes[i].lfo || a.lfoShapes[i].name != b.lfoShapes[i].name || a.lfoShapes[i].gridX != b.lfoShapes[i].gridX
            || a.lfoShapes[i].gridY != b.lfoShapes[i].gridY || ! samePoints (a.lfoShapes[i].points, b.lfoShapes[i].points))
            return false;
    for (size_t i = 0; i < a.filterCurves.size(); ++i)
    {
        if (a.filterCurves[i].filter != b.filterCurves[i].filter || a.filterCurves[i].points.size() != b.filterCurves[i].points.size())
            return false;
        for (size_t k = 0; k < a.filterCurves[i].points.size(); ++k)
            if (a.filterCurves[i].points[k].x != b.filterCurves[i].points[k].x || a.filterCurves[i].points[k].y != b.filterCurves[i].points[k].y)
                return false;
    }
    return samePoints (a.velocityCurve, b.velocityCurve) && samePoints (a.noteCurve, b.noteCurve);
}
bool sameRest (const StateContent& a, const StateContent& b)
{
    for (int m = 0; m < synthyboy::kNumMacros; ++m)
        if (a.macroNames[m] != b.macroNames[m])
            return false;
    return samePoints (a.shaperA, b.shaperA) && samePoints (a.shaperB, b.shaperB) && a.tuning.present == b.tuning.present && a.tuning.scl == b.tuning.scl
        && a.wavetables.size() == b.wavetables.size() && a.samples.size() == b.samples.size();
}
bool same (const StateContent& a, const StateContent& b) { return sameCurves (a, b) && sameRest (a, b); }

synthyboy::ContentLfoShape shape (int lfo, float y)
{
    synthyboy::ContentLfoShape s;
    s.lfo = lfo;
    s.name = "drawn";
    s.points = { { 0.0f, 0.0f }, { 0.5f, y }, { 1.0f, 0.0f } };
    s.gridX = 8;
    s.gridY = 4;
    return s;
}

/** The state before the edits: curves A, other content A. */
StateContent stateA()
{
    StateContent c;
    c.lfoShapes = { shape (1, 0.25f), shape (3, 0.75f) };
    c.velocityCurve = { { 0.0f, 0.0f }, { 0.3f, 0.6f }, { 1.0f, 1.0f } };
    c.noteCurve = { { 0.0f, 0.1f }, { 1.0f, 0.9f } };
    c.filterCurves = { { "filter1", { { 0.0f, 0.0f }, { 0.5f, 6.0f }, { 1.0f, -3.0f } } } };
    c.shaperA = { { 0.0f, 0.0f }, { 1.0f, 0.5f } };
    c.macroNames[0] = "Cutoff";
    c.tuning.present = true;
    c.tuning.scl = "scale A";
    return c;
}

/** A later state: every curve differs, and so does the other content (a macro was renamed, a shaper curve and the tuning changed). */
StateContent stateB()
{
    StateContent c;
    c.lfoShapes = { shape (2, 0.5f) };
    c.velocityCurve = {};
    c.noteCurve = { { 0.0f, 0.0f }, { 0.5f, 0.2f }, { 1.0f, 1.0f } };
    c.filterCurves = { { "filter1", { { 0.0f, 1.0f }, { 1.0f, 1.0f } } }, { "filter2", { { 0.0f, -6.0f }, { 1.0f, 6.0f } } } };
    c.shaperA = { { 0.0f, 0.0f }, { 1.0f, 1.0f } };
    c.shaperB = { { 0.0f, 0.2f }, { 1.0f, 0.8f } };
    c.macroNames[0] = "Bright";
    c.macroNames[7] = "Space";
    c.tuning.present = true;
    c.tuning.scl = "scale B";
    return c;
}

void testCurvesOnly()
{
    const StateContent a = stateA();
    const StateContent b = stateB();
    const ContentCurves ca = synthyboy_mpc::curvesOf (a);
    CHECK (ca.lfoShapes.size() == 2 && ca.lfoShapes[1].lfo == 3 && ca.lfoShapes[1].gridX == 8);
    CHECK (ca.velocityCurve.size() == 3 && ca.noteCurve.size() == 2);
    CHECK (ca.filterCurves.size() == 1 && ca.filterCurves[0].filter == "filter1" && ca.filterCurves[0].points.size() == 3);

    // the host's UNDO in state B back to the curves of A: the four curve members are A's, everything else stays B's
    StateContent undone = b;
    synthyboy_mpc::applyCurves (undone, ca);
    StateContent expected = b;
    expected.lfoShapes = a.lfoShapes;
    expected.velocityCurve = a.velocityCurve;
    expected.noteCurve = a.noteCurve;
    expected.filterCurves = a.filterCurves;
    CHECK (same (undone, expected));
    CHECK (sameCurves (undone, a) && sameRest (undone, b));
    CHECK (! same (undone, a));
    CHECK (! same (undone, b));
    CHECK (undone.macroNames[0] == "Bright" && undone.macroNames[7] == "Space");
    CHECK (undone.shaperB.size() == 2 && undone.tuning.scl == "scale B");

    // REDO: the curves of B again gives B back exactly
    synthyboy_mpc::applyCurves (undone, synthyboy_mpc::curvesOf (b));
    CHECK (same (undone, b));

    // applying a state's own curves changes nothing; empty curves clear the four members only
    StateContent unchanged = a;
    synthyboy_mpc::applyCurves (unchanged, ca);
    CHECK (same (unchanged, a));
    StateContent cleared = a;
    synthyboy_mpc::applyCurves (cleared, ContentCurves {});
    CHECK (cleared.lfoShapes.empty() && cleared.velocityCurve.empty() && cleared.noteCurve.empty() && cleared.filterCurves.empty());
    CHECK (cleared.macroNames[0] == "Cutoff" && cleared.shaperA.size() == 2 && cleared.tuning.scl == "scale A");
}

// The ring holds ContentCurves (what the plugin (synthyboy_mpc_content.inc) stores): a rename between two curve edits survives the undo of the second edit.
void testWithRing()
{
    synthyboy_mpc::ContentUndoRing<ContentCurves> ring;
    StateContent content = stateA();
    ring.reset (synthyboy_mpc::curvesOf (content));
    content.macroNames[2] = "Renamed";                         // not a curve edit: no commit
    content.noteCurve = { { 0.0f, 0.5f }, { 1.0f, 0.5f } };    // a curve edit
    ring.seed (synthyboy_mpc::curvesOf (stateA()));
    CHECK (ring.commit (synthyboy_mpc::curvesOf (content)) == 1);
    ContentCurves back;
    CHECK (ring.moveTo (0, back));
    synthyboy_mpc::applyCurves (content, back);
    CHECK (samePoints (content.noteCurve, stateA().noteCurve));
    CHECK (content.macroNames[2] == "Renamed");
    CHECK (ring.moveTo (1, back));
    synthyboy_mpc::applyCurves (content, back);
    CHECK (content.noteCurve.size() == 2 && content.noteCurve[0].y == 0.5f);
    CHECK (content.macroNames[2] == "Renamed");
}
} // namespace

int main()
{
    testCurvesOnly();
    testWithRing();
    if (failures != 0)
    {
        std::printf ("content_undo_curves_host: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf ("content_undo_curves_host: PASS\n");
    return 0;
}
