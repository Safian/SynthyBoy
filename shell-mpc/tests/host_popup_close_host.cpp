// The request to close the host's list popup (shell-mpc/host_popup_close.h): due on the next step, once, renewed by a later request, readable from other threads.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdio>
#include <string>
#include <thread>

#include "host_popup_close.h"
#include "kit/instance.h"

namespace hp = synthyboy_mpc::hostpopup;

static int g_fails = 0;

static void check (bool ok, const std::string& what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (! ok)
        ++g_fails;
}

int main()
{
    mpckit::ListClose a, b;
    check (! a.pending() && ! a.take(), "no close pending initially");
    a.request();
    check (a.pending() && ! b.take(), "a second instance cannot consume another instance's close");
    check (a.take() && ! a.take(), "take once on the next controller step");

    int x = 0, y = 0;
    hp::tapPoint (1280, 800, 0, x, y);
    check (x > hp::kDrawerWidth && x < 1280 && y == 400, "the tap lies beside the drawer, at mid height");
    int tx = 0, ty = 0;
    hp::tapPoint (800, 1280, 90, tx, ty);
    check (tx == x && ty == y, "a turned panel gives the same upright point");

    a.request();
    a.request();
    check (a.take() && ! a.take(), "two requests before a step are one close");
    a.request();
    a.cancel();
    check (! a.pending() && ! a.take(), "cancel forgets a stale close");
    std::thread t ([&] { a.request(); });
    t.join();
    check (a.take(), "a request from another thread is seen");

    std::printf (g_fails ? "host_popup_close_host: FAILED (%d)\n" : "host_popup_close_host: OK\n", g_fails);
    return g_fails ? 1 : 0;
}
