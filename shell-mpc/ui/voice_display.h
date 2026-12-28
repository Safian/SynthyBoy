// SynthyBoy - MPC plugin-drawn layer: the window of the Voice page: the eight steps of the shown row as bipolar bars with their value and number, the selected step and the steps that sound.
// The window itself is native. The places are voice_native_layout.h.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "core.h"
#include "theme.h"
#include "voice_grid.h"
#include "voice_native_layout.h"

namespace synthyboy_mpc { namespace ui {

struct VoiceDisplay
{
    static constexpr int kSteps = voicegrid::kNumSteps;

    struct State
    {
        int value[kSteps] {};   // the shown row, -100 .. 100
        int row = 0, selected = 0, length = kSteps;
        uint8_t playing = 0;    // one bit per step
        bool enabled = true;
        bool operator== (const State& o) const noexcept
        {
            return std::equal (value, value + kSteps, o.value) && row == o.row && selected == o.selected && length == o.length && playing == o.playing && enabled == o.enabled;
        }
    };

    /** The step whose column holds `x`; a place beside the columns takes the nearest one. */
    static int stepAt (int x) noexcept
    {
        constexpr Rect r = voicelayout::kPlot;
        return std::clamp ((x - r.x) * kSteps / r.w, 0, kSteps - 1);
    }
    /** The value a bar has whose end is at the height `y` of the tab. */
    static int valueAt (int y) noexcept
    {
        constexpr Rect r = voicelayout::kPlot;
        const int half = r.h / 2;
        return std::clamp (static_cast<int> (std::lround (static_cast<float> (r.y + half - y) * 100.0f / static_cast<float> (half))), -100, 100);
    }

    /** `top`: the row of the screen the tab starts at. */
    static void draw (gpu::SceneBuilder& sb, const State& s, int top)
    {
        const auto& T = theme::L();
        Rect w = voicelayout::kWindow, r = voicelayout::kPlot;
        w.y += top;
        r.y += top;
        Pen pen (sb, s.enabled);
        const float pitch = static_cast<float> (r.w) / kSteps;
        {
            const Cell cell (sb, w.inset (4));
            const int half = r.h / 2, zero = r.y + half;
            const auto across = [&] (int y, uint32_t colour) { pen.line (static_cast<float> (r.x), static_cast<float> (y), static_cast<float> (r.right()), static_cast<float> (y), T.hair, colour); };
            for (const int y : { r.y, r.y + half / 2, zero + half / 2, r.bottom() })
                across (y, pen.c (T.grid, 255));
            across (zero, pen.c (T.keyline, 255));
            for (int i = 0; i < kSteps; ++i)
            {
                const int x = r.x + static_cast<int> (pitch * static_cast<float> (i)), width = static_cast<int> (pitch);
                const bool inside = i < s.length;
                if (i == s.selected)
                    pen.rrect ({ x + 2, r.y - 8, width - 4, r.h + 44 }, T.rBlock, pen.c (T.text, 15));
                const int bar = std::max (2, std::abs (s.value[i]) * half / 100);
                pen.paintX (static_cast<float> (w.x), static_cast<float> (w.right()), T.flow, inside ? 242 : 51);
                pen.rrect ({ x + 8, s.value[i] >= 0 ? zero - bar : zero, width - 16, bar }, T.rChip, pen.c (T.text, 255));
                pen.paintOff();
                char text[16];
                voicegrid::formatValue (s.row, static_cast<float> (s.value[i]) * 0.01f, text, sizeof text);
                pen.textCentered ({ x, r.bottom() + 11, width, 20 }, text, T.fItem, inside ? pen.c (T.text, 255) : pen.c (T.textDim, 130), T.fMin, T.faceItem);
                std::snprintf (text, sizeof text, "%d", i + 1);
                pen.textCentered ({ x, r.bottom() + 38, width, 18 }, text, T.fSmall, pen.c (T.textDim, inside ? 255 : 130), T.fMin, T.faceSmall);
            }
        }
        // the marks of the steps that play move: they are drawn over the cached window, so a new step draws only the marks again
        for (int i = 0; i < kSteps; ++i)
            if (s.playing & (1u << i))
                pen.disc (static_cast<float> (r.x + static_cast<int> (pitch * static_cast<float> (i))) + 0.5f * pitch, static_cast<float> (w.y + 14), 5.0f, pen.c (T.flow[0], 255));
    }
};

}} // namespace synthyboy_mpc::ui
