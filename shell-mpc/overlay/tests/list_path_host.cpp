// SynthyBoy - MPC overlay tests: the list path of the controller (controller.h, list_end.h). A list is a panel of the page (skin `nativeListPanel`): while it is open it covers the left marker and
// the instance picture of the page it is open on, the right marker stays. The controller keeps the page and hides its plane while the list is open; a list end (a leaf row, a tap beside the
// drawer, "List Close" written by the host) closes the list the page owns; a tab change under an open list (another right marker, or none) ends it as well.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <atomic>

#include "fakes.h"
#include "fixtures/test_layout.h"
#include "../list_end.h"

using namespace ovt;

namespace
{
/** An instance whose list state the test sets (what the plugin's display thread reports as "Choice List Open") and that counts how often the controller closed the list the page owns. */
class ListInstance final : public FakeInstance
{
public:
    std::atomic<bool> open { false };
    std::atomic<int> ownedCloses { 0 };
    bool nativeChoiceListOpen() const noexcept override { return open.load(); }
    void clearNativeScreenListRequested() noexcept override { ownedCloses.fetch_add (1); }
};

struct Rig
{
    TempDir dir;
    FakePlane plane;
    FakeFrame frame;
    CpuCurveRenderer renderer;
    ListInstance inst;
    SynthyBoyController ctl;
    double now = 0.0;
    int view = -1;

    Rig() : ctl (plane, frame, renderer, dir.paths(), Timing(), 10.0, nullptr, nullptr, &testlayout::pageSet())
    {
        frame.views = testlayout::kViews;
        ctl.attach (&inst);
        view = testlayout::indexOf ("filter1");
        inst.set ("filter1.cutoff", 1000.0f);
        inst.set ("filter1.resonance", 30.0f);
        inst.hasLive = true;
        inst.voices = 1;
    }
    void run (double ms) { const double end = now + ms; while (now < end) { now += 10.0; ctl.tick (now); } }
    /** The page on screen whole: both markers and the instance picture. */
    void wholePage (int v) { frame.setView (v, true, 90); }
    /** The panel over the page: the left marker and the instance picture are covered, the right marker stays. */
    void panelOver (int v)
    {
        frame.setViewMarker (v, 0, false, 90);
        frame.setViewInstance (v, 0, false, 90);
        frame.setViewMarker (v, 1, true, 90);
    }
    unsigned long long ends() const { return synthyboy_mpc::listend::count(); }
};
}

int main()
{
    // ---- open: the panel covers the left marker and the instance picture; the page stays current, the plane is off, nothing ends the list ----
    {
        Rig r;
        r.wholePage (r.view);
        r.run (600);
        check (r.ctl.currentIndex() == r.view && r.plane.planeOn, "the page is on screen with its plane before the list opens");
        const auto before = r.ends();
        r.inst.open = true;
        r.panelOver (r.view);
        r.run (600);
        check (r.ctl.currentIndex() == r.view, "an open list keeps its page (read by the right marker only)");
        check (! r.plane.planeOn, "an open list hides our plane");
        check (r.ends() == before, "an open list over its own page ends nothing");
        check (r.ctl.state().find ("hidden: list open") != std::string::npos, "the state names the open list");

        // ---- a leaf row closes: the plugin ends the list (the display thread reports the gate 0), the panel goes, our plane comes back ----
        r.inst.open = false;
        r.run (100);
        r.wholePage (r.view);
        r.run (800);
        check (r.ctl.currentIndex() == r.view && r.plane.planeOn, "after the list ended and the panel went, the page and its plane are back");
        check (r.ends() == before, "a leaf close is the plugin's own end: the controller adds no list end");
    }

    // ---- a tap beside the drawer ("List Close" written by the host): the page's own list is closed by the controller ----
    {
        Rig r;
        r.wholePage (r.view);
        r.run (600);
        r.inst.open = true;
        r.panelOver (r.view);
        r.run (300);
        const int closesBefore = r.inst.ownedCloses.load();
        synthyboy_mpc::listend::request();   // what the host write of "List Close" does in the plugin
        r.run (100);
        check (r.inst.ownedCloses.load() > closesBefore, "a list end closes the list the page owns (the opener flag is cleared)");
        r.inst.open = false;
        r.wholePage (r.view);
        r.run (800);
        check (r.plane.planeOn, "after the tap beside the drawer the plane is back");
    }

    // ---- a tab change under an open list: another page's right marker, then nothing ----
    {
        Rig r;
        r.wholePage (r.view);
        r.run (600);
        r.inst.open = true;
        r.panelOver (r.view);
        r.run (300);
        const auto before = r.ends();
        const int other = testlayout::indexOf ("lfo2");
        r.frame.setViewMarker (r.view, 1, false, 90);   // the right marker of the page under the panel is gone: the tab changed
        r.frame.setView (other, true, 90);               // another page is whole on screen (the panel is not drawn over it: the host shows its own tab)
        r.run (200);
        check (r.ends() > before, "a tab change under an open list ends the list (list end requested)");
    }
    {
        Rig r;
        r.wholePage (r.view);
        r.run (600);
        r.inst.open = true;
        r.panelOver (r.view);
        r.run (300);
        const auto before = r.ends();
        r.frame.setViewMarker (r.view, 1, false, 90);   // no marker of any page: the page left the screen
        r.run (200);
        check (r.ends() > before, "a page that leaves the screen under an open list ends the list");
    }

    // ---- no false close: the page itself whole on screen while the list is open (the panel not yet drawn) does not end it ----
    {
        Rig r;
        r.wholePage (r.view);
        r.run (600);
        const auto before = r.ends();
        r.inst.open = true;   // the flag is up, the host has not drawn the panel yet: both markers of the same page are still on screen
        r.run (200);
        check (r.ends() == before, "the same page whole on screen while the flag goes up is no tab change");
    }

    std::printf (g_fails ? "list_path_host: FAILED (%d)\n" : "list_path_host: OK\n", g_fails);
    return g_fails ? 1 : 0;
}
