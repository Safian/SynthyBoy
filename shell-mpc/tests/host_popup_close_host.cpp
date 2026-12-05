// The request to close the host's list popup (shell-mpc/host_popup_close.h): due after 120 ms, once, dropped after 2000 ms, renewed by a later request, readable from other threads.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdio>
#include <string>
#include <thread>

#include "host_popup_close.h"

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
    check (! hp::pending() && ! hp::takeDue (1000000), "no request: nothing pending, nothing due");

    hp::requestClose (1000);
    check (hp::pending(), "a request is pending after requestClose");
    check (! hp::takeDue (1000), "not due at once");
    check (! hp::takeDue (1000 + hp::kDelayMs - 1), "not due one millisecond early");
    check (hp::pending(), "an early look does not take the request");
    check (hp::takeDue (1000 + hp::kDelayMs), "due after 120 ms");
    check (! hp::pending() && ! hp::takeDue (1000 + hp::kDelayMs + 1), "taken once: not due a second time");

    hp::requestClose (5000);
    check (hp::takeDue (5000 + hp::kExpireMs), "still taken at exactly 2000 ms");
    hp::requestClose (5000);
    check (! hp::takeDue (5000 + hp::kExpireMs + 1), "older than 2000 ms: dropped silently");
    check (! hp::pending(), "the expired request is gone");

    hp::requestClose (9000);
    hp::requestClose (9100);   // a second leaf row before the first was taken: the delay restarts
    check (! hp::takeDue (9000 + hp::kDelayMs), "a later request restarts the delay");
    check (hp::takeDue (9100 + hp::kDelayMs), "and is due 120 ms after the later one");

    hp::requestClose (20000);
    check (! hp::takeDue (19000), "a clock that went back: not due");
    hp::cancel();
    check (! hp::pending() && ! hp::takeDue (30000), "cancel forgets the request (our page is on screen)");

    // from another thread (the display thread applies the row, the overlay thread takes it)
    std::thread t ([] { hp::requestClose (40000); });
    t.join();
    check (hp::takeDue (40000 + hp::kDelayMs), "a request from another thread is seen");

    // the steady clock form
    hp::requestClose();
    check (hp::pending() && ! hp::takeDue (hp::steadyMs()), "requestClose () stamps the steady clock: not due at once");
    check (hp::takeDue (hp::steadyMs() + hp::kDelayMs + 5), "and is due 120 ms later");

    std::printf (g_fails ? "host_popup_close_host: FAILED (%d)\n" : "host_popup_close_host: OK\n", g_fails);
    return g_fails ? 1 : 0;
}
