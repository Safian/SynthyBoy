// SynthyBoy - MPC overlay tests: the rotation mapping (round trip, corners on an 800 x 1280 panel, the rotate-copy against the point mapping).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include <cmath>
#include <cstdio>
#include <vector>

#include "../geometry.h"
#include "../overlay_layout.h"
#include "fixtures/test_layout.h"

using namespace synthyboy_mpc::overlay;

static int fails = 0;
static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++fails;
}

static void geometryTests()
{
    const int PW = 800, PH = 1280;
    for (int rot : { 90, 270 })
    {
        bool round = true;
        for (int x = 0; x < 1280 && round; x += 7)
            for (int y = 0; y < 800; y += 5)
            {
                int px, py, x2, y2;
                uiPointToPanel (rot, x, y, PW, PH, px, py);
                panelPointToUi (rot, px, py, PW, PH, x2, y2);
                if (px < 0 || py < 0 || px >= PW || py >= PH || x2 != x || y2 != y) { round = false; break; }
            }
        char name[96];
        std::snprintf (name, sizeof name, "rotation %d: UI -> panel -> UI round trip, every point inside the panel", rot);
        check (round, name);
    }
    // the four corners of the UI on the panel
    int px, py;
    uiPointToPanel (90, 0, 0, PW, PH, px, py);          check (px == 0 && py == 1279, "rot 90: UI top-left (0,0) -> panel (0,1279)");
    uiPointToPanel (90, 1279, 0, PW, PH, px, py);       check (px == 0 && py == 0, "rot 90: UI top-right (1279,0) -> panel (0,0)");
    uiPointToPanel (90, 0, 799, PW, PH, px, py);        check (px == 799 && py == 1279, "rot 90: UI bottom-left (0,799) -> panel (799,1279)");
    uiPointToPanel (90, 1279, 799, PW, PH, px, py);     check (px == 799 && py == 0, "rot 90: UI bottom-right (1279,799) -> panel (799,0)");
    uiPointToPanel (270, 0, 0, PW, PH, px, py);         check (px == 799 && py == 0, "rot 270: UI top-left -> panel (799,0)");
    uiPointToPanel (270, 1279, 0, PW, PH, px, py);      check (px == 799 && py == 1279, "rot 270: UI top-right -> panel (799,1279)");
    uiPointToPanel (270, 0, 799, PW, PH, px, py);       check (px == 0 && py == 0, "rot 270: UI bottom-left -> panel (0,0)");
    uiPointToPanel (270, 1279, 799, PW, PH, px, py);    check (px == 0 && py == 1279, "rot 270: UI bottom-right -> panel (0,1279)");
    // 0 and 180 (a landscape panel: the UI is not turned, or turned half way): the same checks on a 1280 x 800 panel
    {
        const int LW = 1280, LH = 800;
        for (int rot : { 0, 180 })
        {
            bool round = true;
            for (int x = 0; x < 1280 && round; x += 7)
                for (int y = 0; y < 800; y += 5)
                {
                    int qx, qy, x2, y2;
                    uiPointToPanel (rot, x, y, LW, LH, qx, qy);
                    panelPointToUi (rot, qx, qy, LW, LH, x2, y2);
                    if (qx < 0 || qy < 0 || qx >= LW || qy >= LH || x2 != x || y2 != y) { round = false; break; }
                }
            char name[96];
            std::snprintf (name, sizeof name, "rotation %d: round trip on a landscape panel, every point inside it", rot);
            check (round, name);
        }
        int qx, qy;
        uiPointToPanel (0, 0, 0, LW, LH, qx, qy);          check (qx == 0 && qy == 0, "rot 0: UI top-left -> panel (0,0)");
        uiPointToPanel (180, 0, 0, LW, LH, qx, qy);        check (qx == 1279 && qy == 799, "rot 180: UI top-left -> panel (1279,799)");
        uiPointToPanel (180, 1279, 799, LW, LH, qx, qy);   check (qx == 0 && qy == 0, "rot 180: UI bottom-right -> panel (0,0)");
        const Rect u { 100, 50, 300, 120 };
        check (uiRectToPanel (0, u, LW, LH) == u && uiRectToPanel (180, u, LW, LH) == Rect { LW - 400, LH - 170, 300, 120 }, "rot 0 / 180: the rectangle keeps its size (no swap), 180 mirrors it");
        check (! rotationSwapsSides (0) && ! rotationSwapsSides (180) && rotationSwapsSides (90) && rotationSwapsSides (270) && normaliseRotation (45) == 90 && normaliseRotation (180) == 180, "normaliseRotation / rotationSwapsSides");
        for (int rot : { 0, 180 })
        {
            const int w = 37, h = 21;
            std::vector<uint32_t> cv ((size_t) w * h), dst ((size_t) w * h + 16, 0xdeadbeefu);
            for (int i = 0; i < w * h; ++i) cv[(size_t) i] = 0x01000000u + (uint32_t) i;
            const Rect big { 100, 50, w, h };
            const Rect pr = uiRectToPanel (rot, big, LW, LH);
            rotateCanvasInto (rot, cv.data(), w, h, dst.data(), (size_t) pr.w * 4);
            bool ok = true;
            for (int cy = 0; cy < h && ok; ++cy)
                for (int cx = 0; cx < w; ++cx)
                {
                    int ppx, ppy;
                    uiPointToPanel (rot, big.x + cx, big.y + cy, LW, LH, ppx, ppy);
                    if (dst[(size_t) (ppy - pr.y) * pr.w + (ppx - pr.x)] != cv[(size_t) cy * w + cx]) { ok = false; break; }
                }
            char name[96];
            std::snprintf (name, sizeof name, "rotation %d: the rotate copy puts every canvas pixel where the point mapping says", rot);
            check (ok && dst[(size_t) w * h] == 0xdeadbeefu, name);
        }
    }
    // rectangles: the curve area of the skin
    const Rect ui { testlayout::kViews[0].region.x, testlayout::kViews[0].region.y, testlayout::kViews[0].region.w, testlayout::kViews[0].region.h };
    const Rect r90 = uiRectToPanel (90, ui, PW, PH), r270 = uiRectToPanel (270, ui, PW, PH);
    check (r90 == Rect { ui.y, PH - (ui.x + ui.w), ui.h, ui.w }, "rot 90: the curve area as a panel rectangle (w and h swapped)");
    check (r270 == Rect { PW - (ui.y + ui.h), ui.x, ui.h, ui.w }, "rot 270: the curve area as a panel rectangle");
    {
        int a, b, c, d;
        uiPointToPanel (90, ui.x, ui.y, PW, PH, a, b);
        uiPointToPanel (90, ui.x + ui.w - 1, ui.y + ui.h - 1, PW, PH, c, d);
        check (std::min (a, c) == r90.x && std::max (a, c) == r90.x + r90.w - 1 && std::min (b, d) == r90.y && std::max (b, d) == r90.y + r90.h - 1, "rot 90: the rectangle is the bounding box of its two corner points");
        uiPointToPanel (270, ui.x, ui.y, PW, PH, a, b);
        uiPointToPanel (270, ui.x + ui.w - 1, ui.y + ui.h - 1, PW, PH, c, d);
        check (std::min (a, c) == r270.x && std::max (a, c) == r270.x + r270.w - 1 && std::min (b, d) == r270.y && std::max (b, d) == r270.y + r270.h - 1, "rot 270: same");
    }
    // the rotate copy agrees with the point mapping for every pixel
    for (int rot : { 90, 270 })
    {
        const int w = 37, h = 21;
        std::vector<uint32_t> cv ((size_t) w * h), dst ((size_t) w * h + 16, 0xdeadbeefu);
        for (int i = 0; i < w * h; ++i) cv[(size_t) i] = 0x01000000u + (uint32_t) i;
        const Rect big { 100, 50, w, h };
        const Rect pr = uiRectToPanel (rot, big, PW, PH);
        rotateCanvasInto (rot, cv.data(), w, h, dst.data(), (size_t) pr.w * 4);
        bool ok = true;
        for (int cy = 0; cy < h && ok; ++cy)
            for (int cx = 0; cx < w; ++cx)
            {
                int ppx, ppy;
                uiPointToPanel (rot, big.x + cx, big.y + cy, PW, PH, ppx, ppy);
                if (dst[(size_t) (ppy - pr.y) * pr.w + (ppx - pr.x)] != cv[(size_t) cy * w + cx]) { ok = false; break; }
            }
        char name[96];
        std::snprintf (name, sizeof name, "rotation %d: the rotate copy puts every canvas pixel where the point mapping says", rot);
        check (ok, name);
        check (dst[(size_t) w * h] == 0xdeadbeefu, "... and writes nothing beyond the buffer");
    }
}

int main()
{
    geometryTests();
    std::printf (fails ? "geometry_render_host: FAILED (%d)\n" : "geometry_render_host: OK\n", fails);
    return fails ? 1 : 0;
}
