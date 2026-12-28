// SynthyBoy - MPC plugin-drawn layer: the cents of the tuning in use on the Tuning page: for the twelve notes C .. B the deviation from equal temperament as a bipolar bar with the note and the value.
// The places are master_native_layout.h; the numbers come from the engine's tuning table (overlay/master_ui.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "core.h"
#include "master_native_layout.h"
#include "theme.h"

namespace synthyboy_mpc { namespace ui {

struct TuningDisplay
{
    static constexpr int kNotes = 12, kPitch = 77, kBarX = 8, kBarW = 61, kCaptionH = 16, kAxisY = 48, kBarMax = 28, kNameY = 82, kNameH = 18;
    static constexpr float kPixelsPerCent = 1.6f;

    struct State
    {
        enum Source { Table, NoFile, Unreadable };   // NoFile: USER FILE without a file in the preset (the engine plays 12-TET); Unreadable: no content to read
        Source source = Table;
        int cents[kNotes] {};
        bool mapped[kNotes] {};   // false: the tuning does not map the note (it does not sound)
        bool operator== (const State& o) const noexcept
        {
            return source == o.source && std::equal (cents, cents + kNotes, o.cents) && std::equal (mapped, mapped + kNotes, o.mapped);
        }
    };

    /** `top`: the row of the screen the tab starts at. */
    static void draw (gpu::SceneBuilder& sb, const State& s, int top)
    {
        static constexpr const char* kNames[kNotes] { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        Rect r = masterlayout::kTuningCents;
        r.y += top;
        const auto& T = theme::L();
        Pen pen (sb, true);
        const Cell cell (sb, r);
        const uint32_t dim = pen.c (T.textDim, 255);
        const char* caption = s.source == State::NoFile ? "CENTS FROM EQUAL TEMPERAMENT - NO TUNING FILE IN THE PRESET" : "CENTS FROM EQUAL TEMPERAMENT";
        pen.textLeft ({ r.x, r.y, r.w, kCaptionH }, caption, T.fSmall, dim, T.fMin, T.faceSmall);
        if (s.source == State::Unreadable)
        {
            pen.textCentered ({ r.x, r.y + kAxisY - 14, r.w, 28 }, "USER FILE", T.fLabel, dim, T.fMin, T.faceLabel);
            return;
        }
        const int axis = r.y + kAxisY;
        pen.rect (r.x, axis, r.right(), axis + 1, pen.c (T.keyline, 255));
        for (int i = 0; i < kNotes; ++i)
        {
            const int x = r.x + i * kPitch + kBarX;
            if (s.mapped[i])
            {
                const int h = std::clamp (static_cast<int> (static_cast<float> (std::abs (s.cents[i])) * kPixelsPerCent), 2, kBarMax);
                pen.paintX (static_cast<float> (r.x), static_cast<float> (r.right()), T.flow, 255);
                pen.rrect ({ x, s.cents[i] > 0 ? axis - h : axis, kBarW, h }, T.rChip, pen.c (T.text, 255));
                pen.paintOff();
            }
            char text[16];
            if (! s.mapped[i])
                std::snprintf (text, sizeof text, "%s --", kNames[i]);
            else
                std::snprintf (text, sizeof text, s.cents[i] != 0 ? "%s %+d" : "%s %d", kNames[i], s.cents[i]);
            pen.textCentered ({ r.x + i * kPitch, r.y + kNameY, kPitch, kNameH }, text, T.fSmall, dim, T.fMin, T.faceSmall);
        }
    }
};

}} // namespace synthyboy_mpc::ui
