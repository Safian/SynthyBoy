// SynthyBoy - the PZ SVF editor by touch: add, move, change the kind, delete, the graphs, the gain, and what APPLY and DELETE offer.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "../pole_zero_editor.h"

#include <cstdio>

namespace
{
int failures = 0;
#define CHECK(x) do { if (! (x)) { std::printf ("FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (false)

void touch (synthyboy_mpc::ui::PoleZeroEditor& e, int x, int y, int toX, int toY)
{
    e.touchDown (x, y, 0.0);
    if (toX != x || toY != y)
        e.touchMove (toX, toY);
    e.touchUp (toX, toY);
    e.refresh();
}
} // namespace

int main()
{
    synthyboy_mpc::ui::PoleZeroEditor e;
    e.place ({ 0, 0, 1280, 628 });
    e.showFilter (1, nullptr);
    const auto r = e.canvas.plot();
    const auto section = [&] (int graph) { return e.canvas.drawing().graphs[static_cast<size_t> (graph)].sections[0]; };
    CHECK (! e.apply.enabled() && ! e.remove.enabled());

    const int x = r.x + r.w / 2, y = r.y + r.h / 2;
    touch (e, x, y, x, y);                       // an empty place: a new point
    CHECK (section (0).kind == 5 && std::fabs (section (0).poleFreq - 0.5f) < 0.01f && e.apply.enabled() && e.remove.enabled());
    touch (e, x, y, x, y);                       // the chosen point again: the next kind
    CHECK (section (0).kind == 6);
    touch (e, x, y, x + r.w / 4, r.y);           // a drag moves it and keeps the kind
    CHECK (section (0).kind == 6 && std::fabs (section (0).poleFreq - 0.75f) < 0.01f && section (0).poleReso == 1.0f);

    const auto tab = e.canvas.graphTab (3);
    touch (e, tab.x + 20, tab.y + 20, tab.x + 20, tab.y + 20);
    CHECK (e.canvas.graph() == 3 && ! e.remove.enabled() && section (3).kind == 2);
    touch (e, r.x, y, r.x, r.y);                 // the gain at the left edge
    CHECK (e.canvas.drawing().graphs[3].gain == 1.0f && e.canvas.drawing().graphs[0].gain == 0.5f);

    e.canvas.load (nullptr);
    e.refresh();
    CHECK (! e.apply.enabled());
    std::printf (failures == 0 ? "pole_zero_editor_host: PASS\n" : "pole_zero_editor_host: %d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
