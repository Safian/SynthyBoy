// SynthyBoy - MPC plugin-drawn layer: the UNISON of an oscillator (UnisonDisplay): the pitch (across) and the stereo place (down) of every unison voice, by the law of the engine
// (core/engine/osc/unison_voices.h). Read only. The window is native; the drawing stays inside it.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../../core/engine/osc/unison_voices.h"
#include "core.h"

namespace synthyboy_mpc { namespace ui {

class UnisonDisplay : public Component
{
public:
    static constexpr int kMaxVoices = 16;
    /** The parameters, in the units of docs/params.json. */
    struct Params
    {
        int voices = 1;                                 // oscN.unison.voices 1 .. 16
        int mode = 0;                                   // oscN.unison.mode
        float range = 2.0f, detune = 25.0f;             // oscN.unison.range (semitones), oscN.unison.detune (%)
        float curve = 0.0f;                             // oscN.unison.detune_curve -5 .. 5
        float width = 100.0f, masterWidth = 100.0f;     // oscN.unison.spread (%), the master Stereo Spread (%)
        int stack = 0, repeat = 0;                      // oscN.unison.stack, oscN.unison.stack_repeat
    };
    struct State
    {
        int voices = 0;
        float offset[kMaxVoices] = {};   // semitones
        float pan[kMaxVoices] = {};      // -1 (left) .. 1 (right)
        bool enabled = true;
    };
    State state;

    static void fill (State& s, const Params& p) noexcept
    {
        namespace un = synthyboy::synth::unison;
        const int U = std::clamp (p.voices, 1, kMaxVoices);
        const float detune = un::detuneSemis (p.detune, p.range), width = un::stereoWidth (p.width, p.masterWidth);
        const float side = un::sideBalance (width);
        float draw[kMaxVoices], shape[kMaxVoices], stack[kMaxVoices];
        un::randomDraws (1u, draw, kMaxVoices); // one example of the Random mode: a note draws its own
        un::placeLanes (U, p.curve, p.mode, p.stack, p.repeat, draw, shape, stack);
        for (int u = 0; u < U; ++u)
        {
            s.offset[u] = stack[u] + shape[u] * detune;
            s.pan[u] = 2 * u + 1 == U ? 0.0f : 2 * u < U ? -side : side;
        }
        s.voices = U;
    }

    Size minSize() const override { return { 500, 240 }; }
    /** The pitch axis (across) and the places from left (top) to right (bottom). */
    Rect plot() const noexcept { return { rect_.x + 52, rect_.y + 30, std::max (0, rect_.w - 104), std::max (0, rect_.h - 98) }; }
    /** The semitones at each end of the axis: the first of 4, 8, 12, 24, 48, 96 that holds every voice. */
    int span() const noexcept
    {
        float most = 0.0f;
        for (int i = 0; i < state.voices && i < kMaxVoices; ++i)
            most = std::max (most, std::fabs (state.offset[i]));
        for (const int s : { 4, 8, 12, 24, 48 })
            if (most <= static_cast<float> (s))
                return s;
        return 96;
    }

    void draw (gpu::SceneBuilder& sb) const override
    {
        const theme::Look& T = theme::L();
        Pen pen (sb, enabled_ && state.enabled);
        const Cell cell (sb, rect_);
        const Rect p = plot();
        if (p.w <= 0 || p.h <= 0)
            return;
        const uint32_t grid = pen.c (T.grid, 255), dim = pen.c (T.textDim, 255);
        const int s = span(), mid = p.y + p.h / 2;
        for (int i = -4; i <= 4; ++i)
        {
            const int x = p.x + p.w * (i + 4) / 8;
            pen.line (static_cast<float> (x), static_cast<float> (p.y), static_cast<float> (x), static_cast<float> (p.bottom()), i == 0 ? T.hair * 1.5f : T.hair, grid);
            char label[8];
            std::snprintf (label, sizeof label, i == 0 ? "0" : "%+d", i * s / 4);
            pen.textCentered ({ x - 24, p.bottom() + 16, 48, 18 }, label, T.fLabel, dim, T.fMin, T.faceSmall);
        }
        pen.line (static_cast<float> (p.x), static_cast<float> (mid), static_cast<float> (p.right()), static_cast<float> (mid), T.hair, grid);
        pen.textRight ({ p.right() - 120, p.bottom() + 40, 124, 18 }, "SEMITONES", T.fLabel, dim, T.fMin, T.faceSmall);
        pen.textLeft ({ rect_.x + 20, p.y + 4, 24, 20 }, "L", T.fLabel, dim, T.fMin, T.faceLabel);
        pen.textLeft ({ rect_.x + 20, p.bottom() - 20, 24, 20 }, "R", T.fLabel, dim, T.fMin, T.faceLabel);

        constexpr float kDot = 13.0f;
        const float half = static_cast<float> (p.h) * 0.5f - kDot - 1.0f, x0 = static_cast<float> (p.x), x1 = static_cast<float> (p.right()), centre = x0 + static_cast<float> (p.w / 2);
        const int n = std::min (state.voices, kMaxVoices);
        for (int pass = 0; pass < 2; ++pass)   // every stem under every dot
        {
            pen.paintX (x0, x1, T.flow, pass == 0 ? 150 : 255);
            for (int i = 0; i < n; ++i)
            {
                const float x = centre + std::clamp (state.offset[i] / static_cast<float> (s), -1.0f, 1.0f) * static_cast<float> (p.w) * 0.5f;
                const float y = static_cast<float> (mid) + std::clamp (state.pan[i], -1.0f, 1.0f) * half;
                if (pass == 0)
                    pen.line (x, static_cast<float> (mid), x, y, 2.0f, pen.c (T.text, 255));
                else
                    pen.disc (x, y, kDot, pen.c (T.text, 255));
            }
            pen.paintOff();
        }
    }

protected:
    void drawBody (Pen&) const override {}
};

}} // namespace synthyboy_mpc::ui
