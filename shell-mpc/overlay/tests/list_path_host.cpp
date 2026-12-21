// SynthyBoy - MPC overlay tests: the host popup list path of the controller (controller.h, list_surface_popup.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <atomic>
#include <utility>

#include "fakes.h"
#include "fixtures/test_layout.h"
#include "../../host_popup_close.h"
#include "../../list_container.h"

using namespace ovt;

namespace
{
/** An instance whose list state the test sets (what the plugin's display thread reports as "Choice List Open") and that counts how often the controller closed the list the page owns. */
class ListInstance final : public FakeInstance
{
public:
    std::atomic<bool> open { false };
    bool opening = false, closeDue = false;
    bool nativeListInputBlocked() const noexcept override { return opening || FakeInstance::nativeListInputBlocked(); }
    bool takeNativePopupClose() noexcept override { return open && std::exchange (closeDue, false); }
    std::atomic<int> ownedCloses { 0 };
    std::atomic<bool> screenOpen { false };   // a list the page itself owns is open (the opener flag of the instance)
    bool nativeChoiceListOpen() const noexcept override { return open.load(); }
    bool published = false;
    bool nativeScreenListOpen() const noexcept override { return screenOpen.load() || published; }
    void clearNativeScreenListRequested() noexcept override { ownedCloses.fetch_add (1); screenOpen = false; }
};

struct Touch : ITouchInput
{
    int presses = 0, releases = 0;
    void configure (int, int, int) override {}
    int poll (const std::function<void (const TouchEvent&)>&) override { return 0; }
    bool injectTapDown (int, int) override { ++presses; return true; }
    void injectTapUp() override { ++releases; }
};

struct Rig
{
    TempDir dir;
    FakePlane plane;
    FakeFrame frame;
    ListInstance inst;
    Touch touch;
    SynthyBoyController ctl;
    double now = 0.0;
    int view = -1;

    explicit Rig (bool graph = false) : ctl (plane, frame, dir.paths(), Timing(), 10.0, nullptr, &touch, graph ? nullptr : &testlayout::pageSet())
    {
        frame.views = graph ? layout::kViews : testlayout::kViews;
        ctl.attach (&inst);
        view = testlayout::indexOf ("filter1");
        if (graph)
            for (int i = 0; i < layout::kNumViews; ++i)
                if (std::string (layout::kViews[i].name) == "filter1")
                    view = i;
        inst.set ("filter1.on", 1.0f);
        inst.set ("filter1.cutoff", 1000.0f);
        inst.set ("filter1.resonance", 30.0f);
        inst.hasLive = true;
        inst.voices = 1;
    }
    void run (double ms) { const double end = now + ms; while (now < end) { now += 10.0; ctl.tick (now); } }
    /** The page on screen whole: both markers and the instance picture. */
    void wholePage (int v) { frame.setView (v, true, 90); }
};
}

/** The popup container: the host's list popup. Both markers and the instance picture are gone while it is open; the page of a list a view owns keeps running; the markers returning end the list. */
static void popupCases()
{
    {
        ListInstance other;
        Rig r;
        const int page = testlayout::indexOf ("play1");
        r.wholePage (page);
        r.run (600);
        r.ctl.attach (&other);
        other.requestScreenListClose();
        r.inst.published = true;
        r.frame.setView (page, false, 90);
        r.run (300);
        check (r.touch.presses == 0 && other.screenListClosePending(), "a hidden instance cannot dismiss the active drawer");
        r.inst.requestScreenListClose();
        r.run (300);
        check (r.touch.presses == 1 && r.touch.releases == 1, "the owner dismisses its own popup once");
        r.inst.requestScreenListClose();
        r.inst.published = false;
        r.wholePage (page);
        r.run (300);
        check (r.touch.presses == 1 && ! r.inst.screenListClosePending(), "a returning page discards stale screen closes");
        r.ctl.detach (&other);
    }
    {
        ListInstance replacement;
        Rig r;
        r.wholePage (r.view);
        r.run (600);
        r.frame.setView (r.view, false, 90);
        r.inst.requestScreenListClose();
        r.run (300);
        check (r.touch.presses == 0, "marker loss alone does not identify a screen list");
        r.ctl.detach (&r.inst);
        r.ctl.attach (&replacement);
        replacement.open = true;
        replacement.closeDue = true;
        replacement.requestScreenListClose();
        r.run (300);
        check (r.touch.presses == 0 && replacement.screenListClosePending() && replacement.closeDue,
               "a reused slot cannot inject a closing tap before identification");
        r.ctl.detach (&replacement);
    }
    {
        Rig r;
        const int page = testlayout::indexOf ("play1");   // a page of the plugin's own UI: only those own lists
        r.wholePage (page);
        r.run (600);
        r.inst.screenOpen = true;
        r.frame.setView (page, false, 90);   // the host popup hides the whole page
        r.run (300);
        check (! r.plane.planeOn, "no plane is drawn over the host popup");
        r.wholePage (page);                  // the popup closed: the markers are back
        r.run (800);
        check (r.inst.ownedCloses.load() > 0, "the markers returning close the list the page owns");
        check (r.ctl.currentIndex() == page && r.plane.planeOn, "after the popup closed the page and its plane are back");
    }
    {
        Rig r;
        r.wholePage (r.view);
        r.run (600);
        r.inst.open = true;                    // a choice list: the controller has nothing to close, the host popup is over the page
        r.frame.setView (r.view, false, 90);
        r.run (300);
        check (r.inst.ownedCloses.load() == 0, "a choice list popup closes nothing on the page");
        r.inst.closeDue = true;
        r.run (300);
        check (r.touch.presses == 1 && r.touch.releases == 1, "an applied leaf injects exactly one close tap on its hidden page");
        r.inst.open = false;
        r.wholePage (r.view);
        r.run (800);
        check (r.ctl.currentIndex() == r.view && r.plane.planeOn, "after a choice list popup the page and its plane are back");
    }
}

static void graphInput()
{
    Rig r (true);
    r.wholePage (r.view);
    r.run (600);
    const auto finger = [&] (TouchEvent::Kind kind, int x) { r.ctl.touchEvent ({kind, x, 300, 0}, r.now); };
    const int writes = r.inst.uiWrites;
    finger (TouchEvent::Down, 300);
    check (r.inst.uiWrites > writes && r.ctl.currentView()->fingerDown(), "Filter graph takes a normal touch");
    const int before = r.inst.uiWrites;
    r.inst.opening = true;
    r.run (30);
    check (! r.ctl.currentView()->fingerDown(), "a pending opener cancels a held Filter drag before markers change");
    finger (TouchEvent::Move, 550);
    r.inst.open = true;
    r.inst.opening = false;
    finger (TouchEvent::Down, 700);
    r.ctl.wheelEvent (700, 300, 1, r.now);
    r.inst.open = false;
    finger (TouchEvent::Move, 840);
    finger (TouchEvent::Up, 840);
    r.inst.screenOpen = true;
    finger (TouchEvent::Down, 750);
    r.ctl.wheelEvent (750, 300, 1, r.now);
    r.inst.screenOpen = false;
    finger (TouchEvent::Up, 750);
    check (r.inst.uiWrites == before, "choice and view drawers suppress touch, including a release after close");
    r.ctl.wheelEvent (700, 300, 1, r.now);
    r.run (1200);
    check (r.dir.read ("status.txt").find ("wheel_taken: 1\n") != std::string::npos, "only the wheel event after close reaches the graph");
    finger (TouchEvent::Down, 750);
    finger (TouchEvent::Up, 750);
    check (r.inst.uiWrites > before, "a fresh gesture after close edits the graph");
}

int main()
{
    graphInput();
    popupCases();
    std::printf (g_fails ? "list_path_host: FAILED (%d)\n" : "list_path_host: OK\n", g_fails);
    return g_fails ? 1 : 0;
}
