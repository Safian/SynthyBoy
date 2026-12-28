// SynthyBoy - MPC overlay tests: the settings slots of the extra controls of the oscillator page. The places of the controls are checked against `abcpage` (osc_model.h) by scripts/tests/test_osc_abc_layout.py.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cstdio>
#include <string>

#include "../osc_ui.h"

using namespace synthyboy_mpc;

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

// Every value text on the page belongs to the control of its dial. The host draws the skin's replacementStrings of a handle instead of its display (skin/TUI.json, the Sub / Noise
// choice and switch handles), so a control that shows a text must stand on a settings slot with none (a BLEND on the noise sound handle read "Digital Hash"). The skin side is in scripts/tests/test_osc_abc_layout.py.
void testExtraSlots()
{
    namespace n = nativeui::osc;
    static const bool kReplacement[19] = { true, false, false, false, true, true, true, true, true, false, false, false, false, true, true, false, true, true, true };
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
}
} // namespace

int main()
{
    testExtraSlots();
    if (g_fails == 0)
        std::printf ("PASS  osc_layout_host: all checks\n");
    else
        std::printf ("%d FAILED\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
