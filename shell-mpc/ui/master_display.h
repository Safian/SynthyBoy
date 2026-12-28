// SynthyBoy - MPC plugin-drawn layer: the window of the Master page: the output level of both channels, the voices that sound out of the voices this device plays, the way a glide takes.
// The window itself and the CLIP button in it are native. The places are master_native_layout.h.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "synthyboy/env_curve.h"
#include "core.h"
#include "master_native_layout.h"
#include "theme.h"

namespace synthyboy_mpc { namespace ui {

/** The level bar of one channel: it rises at once and falls like a Type I peak meter (IEC 60268-10: 20 dB in 1.7 s); the tick stays at the highest level for as long as the CLIP light and then falls. */
struct PeakBar
{
    static constexpr float kFloorDb = -60.0f, kFallDbPerMs = 20.0f / 1700.0f;
    static constexpr double kHoldMs = 2000.0;
    float level = kFloorDb, hold = kFloorDb;
    double heldUntil = 0.0;

    static float decibels (float peak) noexcept { return peak > 0.001f ? 20.0f * std::log10 (peak) : kFloorDb; }
    void update (float peak, double nowMs, double elapsedMs) noexcept
    {
        const float fall = static_cast<float> (std::max (0.0, elapsedMs)) * kFallDbPerMs;
        level = std::max ({ decibels (peak), level - fall, kFloorDb });
        if (level >= hold)
        {
            hold = level;
            heldUntil = nowMs + kHoldMs;
        }
        else if (nowMs > heldUntil)
            hold = std::max (level, hold - fall);
    }
};

struct MasterDisplay
{
    static constexpr int kCellsPerRow = 8;
    static constexpr float kLimiterDb = -0.5f;   // the ceiling of the output limiter (core/include/synthyboy/output_stage.h)

    struct State
    {
        int level[2] {}, hold[2] {};   // pixels of the bars
        bool limiter = false;
        int voices = 0, limit = 1, cap = 1;   // sounding, allowed by POLY and the device, played by the device
        bool glides = false, scaled = false;
        float slope = 0.0f;                   // percent
        bool operator== (const State& o) const noexcept
        {
            return level[0] == o.level[0] && level[1] == o.level[1] && hold[0] == o.hold[0] && hold[1] == o.hold[1] && limiter == o.limiter && voices == o.voices && limit == o.limit && cap == o.cap
                && glides == o.glides && scaled == o.scaled && slope == o.slope;
        }
    };

    static int pixels (float db) noexcept { return static_cast<int> (std::lround (std::clamp (1.0f - db / PeakBar::kFloorDb, 0.0f, 1.0f) * static_cast<float> (masterlayout::kLevels.w))); }

    /** `top`: the row of the screen the tab starts at. */
    static void draw (gpu::SceneBuilder& sb, const State& s, int top)
    {
        const auto at = [top] (Rect r) { r.y += top; return r; };
        Pen pen (sb, true);
        drawGround (sb, pen, s, at);
        drawLevels (sb, pen, s, at (masterlayout::kLevels));
        drawVoices (sb, pen, s, at (masterlayout::kVoices));
        drawGlide (sb, pen, s, at (masterlayout::kGlideCurve));
    }

private:
    static constexpr int kBarH = 32, kBarPitch = 38, kCaptionH = 26;

    template <class At>
    static void drawGround (gpu::SceneBuilder& sb, Pen& pen, const State& s, const At& at)
    {
        const auto& T = theme::L();
        const Rect w = at (masterlayout::kWindow), bars = at (masterlayout::kLevels), voices = at (masterlayout::kVoices), glide = at (masterlayout::kGlideCurve);
        const Cell cell (sb, w.inset (4));
        const uint32_t grid = pen.c (T.grid, 255), dim = pen.c (T.textDim, 255);
        const auto down = [&] (int x, int y0, int y1) { pen.line (static_cast<float> (x), static_cast<float> (y0), static_cast<float> (x), static_cast<float> (y1), T.hair, grid); };
        const auto across = [&] (int x0, int x1, int y) { pen.line (static_cast<float> (x0), static_cast<float> (y), static_cast<float> (x1), static_cast<float> (y), T.hair, grid); };
        for (const int db : { -60, -48, -36, -24, -12, -6, 0 })
        {
            const int x = bars.x + pixels (static_cast<float> (db));
            char text[8];
            std::snprintf (text, sizeof text, db != 0 ? "%d" : "0 dB", db);
            down (x, bars.y - 4, bars.bottom() + 6);
            pen.textCentered ({ x - 26, bars.bottom() + 8, 52, 20 }, text, T.fLabel, dim, T.fMin, T.faceSmall);
        }
        for (int c = 0; c < 2; ++c)
            pen.textCentered ({ w.x + 12, bars.y + c * kBarPitch, bars.x - w.x - 18, kBarH }, c == 0 ? "L" : "R", T.fLabel, dim, T.fMin, T.faceLabel);
        across (w.x + 16, w.right() - 16, bars.bottom() + 42);
        const int split = (voices.right() + glide.x) / 2;
        down (split, bars.bottom() + 52, w.bottom() - 10);
        const Rect caption { voices.x, voices.y - kCaptionH - 4, 200, kCaptionH }, glideCaption { glide.x, caption.y, glide.w / 2, kCaptionH };
        pen.textLeft (caption, "VOICES", T.fLabel, dim, T.fMin, T.faceLabel);
        pen.textLeft (glideCaption, "GLIDE", T.fLabel, dim, T.fMin, T.faceLabel);
        const char* note = ! s.glides ? "OFF" : s.scaled ? "PER OCTAVE" : "";
        pen.textRight ({ glide.x + glide.w / 2, caption.y, glide.w / 2, kCaptionH }, note, T.fLabel, dim, T.fMin, T.faceLabel);
        across (glide.x, glide.right(), glide.y);
        across (glide.x, glide.right(), glide.y + glide.h / 2);
        across (glide.x, glide.right(), glide.bottom());
        down (glide.x + glide.w / 2, glide.y, glide.bottom());
        const Rect ends { glide.x, glide.bottom() + 5, glide.w / 2, 18 };
        pen.textLeft (ends, "LAST NOTE", T.fSmall, dim, T.fMin, T.faceSmall);
        pen.textRight ({ ends.right(), ends.y, ends.w, ends.h }, "NEW NOTE", T.fSmall, dim, T.fMin, T.faceSmall);
    }

    static void drawLevels (gpu::SceneBuilder& sb, Pen& pen, const State& s, const Rect& r)
    {
        const auto& T = theme::L();
        const Cell cell (sb, { r.x, r.y - 4, r.w, r.h + 10 });
        for (int c = 0; c < 2; ++c)
        {
            const int y = r.y + c * kBarPitch;
            pen.rrect ({ r.x, y, r.w, kBarH }, T.rChip, pen.c (T.track, 90));
            if (s.level[c] > 0)
            {
                pen.paintX (static_cast<float> (r.x), static_cast<float> (r.right()), T.flow, 255);
                pen.rrect ({ r.x, y, s.level[c], kBarH }, T.rChip, pen.c (T.text, 255));
                pen.paintOff();
            }
            if (s.hold[c] > 0)
                pen.rect (r.x + std::max (0, s.hold[c] - 3), y, r.x + s.hold[c], y + kBarH, pen.c (T.text, 255));
        }
        if (s.limiter)   // nothing passes this line
        {
            const int x = r.x + pixels (kLimiterDb);
            pen.rect (x - 1, r.y - 4, x + 1, r.bottom() + 6, pen.c (T.flow[0], 255));
        }
    }

    static void drawVoices (gpu::SceneBuilder& sb, Pen& pen, const State& s, const Rect& r)
    {
        const auto& T = theme::L();
        {
            char sounding[8], allowed[12];
            std::snprintf (sounding, sizeof sounding, "%d", s.voices);
            std::snprintf (allowed, sizeof allowed, " / %d", s.limit);
            const Rect box { r.right() - 160, r.y - kCaptionH - 4, 160, kCaptionH };
            const Cell cell (sb, box);
            const int width = static_cast<int> (std::ceil (Pen::textWidth (allowed, T.fItem, T.faceSmall)));
            pen.textRight (box, allowed, T.fItem, pen.c (T.textDim, 255), T.fMin, T.faceSmall);
            pen.textRight ({ box.x, box.y, box.w - width, box.h }, sounding, T.fItem, pen.c (T.text, 255), T.fMin, T.faceItem);
        }
        const Cell cell (sb, r);
        const int rows = (std::max (1, s.cap) + kCellsPerRow - 1) / kCellsPerRow, gap = 10 / std::max (1, rows - 1), height = (r.h - gap * (rows - 1)) / rows;
        const float pitch = static_cast<float> (r.w + 4) / kCellsPerRow;
        for (int i = 0; i < s.cap; ++i)
        {
            const int x = r.x + static_cast<int> (pitch * static_cast<float> (i % kCellsPerRow));
            const Rect box { x, r.y + i / kCellsPerRow * (height + gap), static_cast<int> (pitch) - 4, height };
            if (i < s.voices)
            {
                pen.paintX (static_cast<float> (r.x), static_cast<float> (r.right()), T.flow, 255);
                pen.rrect (box, T.rChip, pen.c (T.text, 255));
                pen.paintOff();
                continue;
            }
            pen.rrect (box, T.rChip, pen.c (T.track, i < s.limit ? 115 : 30));
            pen.rrect (box, T.rChip, pen.c (i < s.limit ? T.keyline : T.track, i < s.limit ? 230 : 90), T.frame);
        }
    }

    /** The pitch between two notes over the time of the glide, by the law of the voice (core/engine/voice/voice.cpp: powerShape of -0.04 times the percent). */
    static void drawGlide (gpu::SceneBuilder& sb, Pen& pen, const State& s, const Rect& r)
    {
        const auto& T = theme::L();
        const Cell cell (sb, r);
        const uint32_t ink = pen.c (s.glides ? T.flow[0] : T.textDim, s.glides ? 255 : 130);
        pen.style (1.0f, true);
        const float x0 = static_cast<float> (r.x), y0 = static_cast<float> (r.bottom()), w = static_cast<float> (r.w), h = static_cast<float> (r.h);
        if (! s.glides)
            pen.line (x0, y0 - h, x0 + w, y0 - h, T.curveHi, ink);   // the new pitch at once
        else
        {
            constexpr int kPoints = 40;
            const float power = -synthyboy::synth::envCurveOfKnob (50.0f - 0.5f * s.slope);
            float x = x0, y = y0;
            for (int i = 1; i <= kPoints; ++i)
            {
                const float t = static_cast<float> (i) / kPoints, shape = std::fabs (power) < 1.0e-4f ? t : std::expm1 (power * t) / std::expm1 (power);
                const float nx = x0 + w * t, ny = y0 - h * shape;
                pen.line (x, y, nx, ny, T.curveHi, ink);
                x = nx;
                y = ny;
            }
        }
        pen.style (1.0f, false);
    }
};

}} // namespace synthyboy_mpc::ui
