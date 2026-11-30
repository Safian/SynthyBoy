// SynthyBoy - MPC plugin-drawn layer: the OSCILLATOR DISPLAY. What the picture of the oscillator in the display rectangle is made of, in the language of theme.h: thin lines of light along a
// colour gradient. A wavetable has THREE views, a blend by the two weights of Data (`stackWeight`, `fallWeight`; both 0 = the first): 2D = only the current wave (the ground, the grid, the curve with its
// fill and glow, the unison hairlines around it; no frames of the table at all, so none is computed), STACK = the table's frames (`stack`, Detail::stackFrames of them) stacked
// behind the current wave with a vertical offset and a fade, WATERFALL = a perspective 3D waterfall of the frames (`fall`, Detail::stackFrames3d of them; tokens `wave3d*`; no unison hairlines there so the depth
// layers stay legible), the current position standing in it at its depth (so the highlight moves through the depth as the position moves). A steady view has one weight 1; the animation of a view
// switch (tokens `wave3dSwitchMs`) moves the weights, and the frames of a view are drawn between the 2D place of the current wave (weight 0: collapsed onto it, invisible) and their own place (weight 1),
// their alpha following the weight, the current wave moving from its 2D place to its depth place with the waterfall's weight, the floor rails fading in. Also the min / max picture of a sample, the
// loop range, the grain window, a faint spectrum under the wave. The data comes in a plain struct (Data); nothing here knows an engine. Every curve is a few hundred vertices (back frames are
// decimated above 512 points): the whole picture stays inside the frame budget measured on the device (docs/MPC.md "Observed on the device", D plan trial 17). No allocation in draw (rule 10).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <optional>

#include "core.h"
#include "native_apertures.h"

namespace synthyboy_mpc { namespace ui { namespace display {

constexpr int kMaxStack = 32, kMaxSpectrum = 64, kMaxPoints = 1024;

struct Data
{
    enum class Kind : uint8_t { None, Wave, MinMax, Spectrum, Message, Noise } kind = Kind::None;
    // Wave: `cycle` = n samples (-1 .. 1, one period). MinMax: `cycle` = the lower row, `cycleMax` = the upper row (same scale, +- 1 at most). Spectrum: `cycle` = dB values (-120 .. +60).
    const float* cycle = nullptr;
    const float* cycleMax = nullptr;
    int n = 0;
    // the wavetable: numStack (STACK view) and numFall (WATERFALL view, below) frames of the table at the fixed positions i / (num - 1), `pos` = the current position 0 .. 1 (the frames near it light up, so
    // moving the position makes the highlight run through the stack / across the depth of the waterfall)
    const float* stack[kMaxStack] = {};
    int numStack = 0;
    float pos = 0.0f;
    // unison: the voices, the detune and the blend (0 .. 1)
    int voices = 1;
    float detune = 0.0f, blend = 0.0f;
    // sample / granular
    bool loopOn = false;
    float loopStart = 0.0f, loopEnd = 1.0f;
    bool grain = false;
    float grainPos = 0.0f, grainSize = 0.0f;
    float playhead = -1.0f;          // 0 .. 1 over the sample, < 0 = not playing / not known
    // the live read-outs of the engine (all optional, < 0 / 0 = none): the read heads of the newest voices over the file (sample, multisample, the scan of a granular cloud), the grains that sound (position
    // over the file and how far each has run), the phases of the sub oscillator's voices on the wave (0 .. 1), the read head of a sample noise
    static constexpr int kMaxHeads = 8, kMaxGrains = 32;
    float heads[kMaxHeads] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    int numGrainsLive = 0;
    float liveGrainPos[kMaxGrains] = {}, liveGrainLife[kMaxGrains] = {};
    float phases[kMaxHeads] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    float noiseHead = -1.0f;
    // the faint spectrum under a wave (magnitudes 0 .. 1)
    const float* spectrum = nullptr;
    int numSpectrum = 0;
    uint32_t colour = 0x2ee6f0;      // the instance colour (0xRRGGBB)
    const char* message = "";
    // Noise: the picture of the noise colour (0 white .. 8 atmosphere, the order of the engine's noise sources); `dim`: the source is switched off (the picture stays, faint; every kind: a veil over the
    // picture and a small OFF tag in its corner)
    int noiseColour = 0;
    bool dim = false;
    // the weights of the two frame views (0 .. 1; both 0 = 2D, the current wave alone): a steady view has one weight 1, the animation of a view switch moves them (see draw)
    float stackWeight = 0.0f, fallWeight = 0.0f;
    const float* fall[kMaxStack] = {};   // the frames of the waterfall (WATERFALL view: Detail::stackFrames3d of them, `stack` holds the STACK view's Detail::stackFrames)
    int numFall = 0;
    // The plot area (the compact view of the Play page: playrows::plotRect, below the header band that holds the buttons): when it is not empty the picture (grid, curves, fills, the live read-outs) is drawn inside it, edge to edge,
    // and nothing of it lies in the band; empty = the whole display rectangle with its inner margin (the pages of the tabs).
    Rect area;
    const std::array<Rect, 2>* nativeHeader = nullptr;
};

/** The four gradient stops of a line of the instance colour: a light start, the colour, a step towards the end colour of the look, the end. */
inline void stopsOf (uint32_t c, uint32_t out[4]) noexcept
{
    const theme::Look& T = theme::L();
    out[0] = theme::mix (c, 0xffffff, 0.45f);
    out[1] = c;
    out[2] = theme::mix (c, T.flow[3], 0.55f);
    out[3] = T.flow[3];
}


/** How many samples the display leaves out at each end of a cycle: a band limited saw or square is exactly at its jump (the middle of it) in the first sample, and rings before and after it, which is the
    shape of the band limit, not of the wave. */
inline int cycleCrop (int n) noexcept { return std::max (2, n / 128); }

/** The cycle of a wave as the display shows it: the shape of the wave, not the ringing of its band limit. A band limited saw or square has an overshoot (Gibbs) of about a tenth of the jump at every
    edge, a few samples wide, and its first sample sits in the middle of the jump; drawn as it is, that sticks out at both ends of the plot. The first and the last cycleCrop (n) samples are left out, the
    rest is smoothed with a short Hann window (about 2 % of the width; the end samples are repeated outward, so the ends keep their value) and kept inside +-1. Returns the number of points written
    (n - 2 * cycleCrop (n)); `dst` may not be `src`. */
inline int smoothCycle (const float* src, float* dst, int n) noexcept
{
    const int c = cycleCrop (n), m = n - 2 * c;
    if (m < 4)
    {
        for (int i = 0; i < n; ++i)
            dst[i] = std::min (1.0f, std::max (-1.0f, src[i]));
        return n;
    }
    constexpr int kMaxHalf = 12;
    const int h = std::min (kMaxHalf, std::max (2, n / 96));
    float w[2 * kMaxHalf + 1], sum = 0.0f;
    for (int j = -h; j <= h; ++j)
    {
        w[j + h] = 0.5f + 0.5f * std::cos (kPi * static_cast<float> (j) / static_cast<float> (h + 1));
        sum += w[j + h];
    }
    for (int i = 0; i < m; ++i)
    {
        float acc = 0.0f;
        for (int j = -h; j <= h; ++j)
            acc += w[j + h] * src[c + std::min (m - 1, std::max (0, i + j))];
        dst[i] = std::min (1.0f, std::max (-1.0f, acc / sum));
    }
    return m;
}

/** Do the frames of the stack really differ from the current one? A single cycle table (a saw, a sine) has the same frame everywhere: a stack of identical copies is no information. true when the mean
    square difference of any frame to `cycle` is above 0.004 (a tenth of the amplitude). */
inline bool framesDiffer (const float* cycle, const float* const* stack, int numStack, int n) noexcept
{
    for (int k = 0; k < numStack; ++k)
    {
        if (stack[k] == nullptr || n < 1)
            continue;
        double acc = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double d = static_cast<double> (stack[k][i]) - static_cast<double> (cycle[i]);
            acc += d * d;
        }
        if (acc / n > 0.004)
            return true;
    }
    return false;
}

/** The look of a noise colour as a jagged line (n values -1 .. 1): white = a random value per point, pink = the same softened, brown = a random walk, Geiger = a quiet floor with single spikes, tape hiss =
    small and fast, vinyl clicks = a floor with decaying clicks, digital hash = random steps, velvet = sparse impulses of both signs, atmosphere = slow undulation with a little grain. Deterministic (the same
    picture every time, so it can sit in a cached cell). */
inline void noiseShape (int colour, float* out, int n) noexcept
{
    uint32_t seed = 0x9e3779b9u + static_cast<uint32_t> (colour) * 7919u;
    auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return static_cast<float> ((seed >> 8) & 0xffffu) / 32768.0f - 1.0f; };
    float y = 0.0f, click = 0.0f, hold = 0.0f;
    int left = 0;
    for (int i = 0; i < n; ++i)
    {
        const float r = rnd();
        float v = 0.0f;
        switch (colour)
        {
            case 0: v = 0.8f * r; break;
            case 1: y = 0.72f * y + 0.55f * r; v = y; break;
            case 2: y = 0.97f * y + 0.14f * r; v = y * 2.2f; break;
            case 3: click *= 0.55f; if (std::fabs (rnd()) > 0.93f) click = (rnd() > 0.0f ? 1.0f : -1.0f) * (0.5f + 0.5f * std::fabs (r)); v = 0.04f * r + click; break;
            case 4: v = 0.22f * r; break;
            case 5: click *= 0.8f; if (std::fabs (rnd()) > 0.965f) click = (r > 0.0f ? 0.95f : -0.95f); v = 0.05f * r + click; break;
            case 6: if (left <= 0) { hold = r * 0.85f; left = 2 + static_cast<int> (std::fabs (rnd()) * 6.0f); } --left; v = hold; break;
            case 7: v = std::fabs (rnd()) > 0.955f ? (r > 0.0f ? 0.9f : -0.9f) : 0.0f; break;
            default: { const float t = static_cast<float> (i) / static_cast<float> (std::max (1, n - 1)); v = 0.45f * std::sin (6.2832f * 1.3f * t) + 0.28f * std::sin (6.2832f * 3.1f * t + 1.0f) + 0.05f * r; break; }
        }
        out[i] = std::min (1.0f, std::max (-1.0f, v));
    }
}

namespace detail
{
inline uint32_t a (uint32_t rgb, int alpha) noexcept { return (rgb << 8) | static_cast<uint32_t> (std::min (255, std::max (0, alpha))); }
inline void paintLine (gpu::SceneBuilder& sb, float x0, float x1, const uint32_t st[4], int alpha)
{
    sb.paintX (x0, x1, a (st[0], alpha), a (st[1], alpha), a (st[2], alpha), a (st[3], alpha));
}
/** One crisp line along a curve that was just added with sb.curve (the colour gradient along x, anti-aliased, no light around it). */
inline void glowLine (gpu::SceneBuilder& sb, float x0, float x1, const uint32_t st[4], float half, int alpha, bool = true)
{
    paintLine (sb, x0, x1, st, 255);
    sb.style (1.0f, false);
    sb.stroke (half, static_cast<uint32_t> (alpha));
}
}

/** The rectangle the picture is drawn in: the plot area of the compact view (Data::area) or the display rectangle with its inner margin of 8 px. */
inline Rect plotOf (const Rect& r, const Data& d) noexcept { return d.area.empty() ? r.inset (8) : d.area; }
/** The height the amplitude of a wave is scaled by (42 percent of it each way): the display's height, or the height of the plot area plus the margin the display has (the wave has the same size at the same room). */
inline int refHeight (const Rect& r, const Data& d) noexcept { return d.area.empty() ? r.h : d.area.h + 16; }

/** Which part of the picture draw () emits: both, the ground cell alone, or the rest (the afterglow and the data) alone. A hot display (its data changes every picture) emits its ground cell among the cells of the page
    and its data later, with the live parts (after every cell), so that the groups of the cell plan are the same hot and settled (see ui/lfo_display.h Part). */
enum class Part { All, Ground, Data };

/** Draws the picture inside `r` (the display rectangle): the block (the ground: a gradient, the keyline, the grid) as a cached cell of its own, then the data (the curves, the fills, the light). `cached`: the data
    is one cached cell too (it is drawn again only when the data changes; the live read-outs come after it, drawLive); false: the data is drawn with the picture every time (a display whose data changes every
    picture, a knob dragged along a wavetable: nothing gains by caching it, and it would draw the layers under it again each time). */
inline void draw (gpu::SceneBuilder& sb, const Rect& r, const Data& d, bool cached = true, Part part = Part::All)
{
    namespace dt = detail;
    const theme::Look& T = theme::L();
    if (r.w < 60 || r.h < 40)
        return;
    const auto rgb = [&d] (uint32_t colour) {
        return d.dim ? Pen::inactiveGrey ((colour << 8) | 255u) >> 8 : colour;
    };
    const Rect in = plotOf (r, d);
    const float pad = d.area.empty() ? 6.0f : 0.0f;   // the plot area has its own padding
    const float x0 = static_cast<float> (in.x), x1 = static_cast<float> (in.right());
    const float top = static_cast<float> (in.y) + pad, bottom = static_cast<float> (in.bottom()) - pad, mid = 0.5f * (top + bottom), amp = 0.5f * (bottom - top);
    uint32_t st[4];
    stopsOf (d.colour, st);
    if (d.dim)
        for (auto& stop : st) stop = rgb (stop);
    const int ix = in.x, iw = in.w;
    const bool wave = d.kind == Data::Kind::Wave, minmax = d.kind == Data::Kind::MinMax, spec = d.kind == Data::Kind::Spectrum;
    if (d.kind == Data::Kind::None)
        return;
    if (part != Part::Data)
    {
    // ---- the block under the picture: a vertical gradient, the keyline
    auto block = [&]
    {
        sb.paintY (static_cast<float> (r.y), static_cast<float> (r.bottom()), dt::a (rgb (T.panel0), 255), dt::a (rgb (T.panel0), 255), dt::a (rgb (T.panel1), 255), dt::a (rgb (T.panel1), 255));
        sb.rrect (static_cast<float> (r.x), static_cast<float> (r.y), static_cast<float> (r.right()), static_cast<float> (r.bottom()), T.rBlock, 0xffffffffu);
        sb.paintOff();
        sb.rrect (static_cast<float> (r.x), static_cast<float> (r.y), static_cast<float> (r.right()), static_cast<float> (r.bottom()), T.rBlock, dt::a (rgb (T.keyline), 255), T.frame);
    };
    if (d.nativeHeader != nullptr)
        paintAroundNativeCells (sb, r, *d.nativeHeader, [&]
        {
            Pen pen (sb, true);
            drawNativeGraphFrame (pen, r);
        });
    Cell ground (sb, r);
    if (d.nativeHeader == nullptr)
        block();
    // ---- the grid: a centre line and quarters, hairlines
    if (wave || minmax || d.kind == Data::Kind::Noise)
    {
        sb.line (x0, mid, x1, mid, T.hair, dt::a (rgb (T.grid), 255));
        const uint32_t gridCol = dt::a (rgb (theme::mix (T.grid, T.keyline, 0.5f)), 255);
        for (int q = 1; q < 4; ++q)
        {
            const float x = x0 + (x1 - x0) * static_cast<float> (q) * 0.25f;
            sb.line (x, top, x, bottom, T.hair, gridCol);
        }
    }
    }
    if (part == Part::Ground)
        return;
    // ---- the afterglow: the previous picture of this rectangle, faded, under the new one (the GPU's feedback; the CPU reference does not draw it)
    if (T.afterglow > 0.0f && theme::D().afterglow && (d.kind == Data::Kind::Wave || d.kind == Data::Kind::MinMax))
        sb.feedback (static_cast<float> (r.x + 1), static_cast<float> (r.y + 1), static_cast<float> (r.right() - 1), static_cast<float> (r.bottom() - 1), T.afterglow);
    std::optional<Cell> dataCell;
    if (cached && ! (T.afterglow > 0.0f && theme::D().afterglow))
        dataCell.emplace (sb, r);
    float rows[kMaxPoints], rows2[kMaxPoints];
    const int n = std::min (d.n, static_cast<int> (kMaxPoints));
    // (no spectrum fill along the bottom: it read as a stray patch at the bottom-left of the display; the wave alone, the zero line and the grid)
    if (wave && n >= 2)
    {
        float mainRows[kMaxPoints], smoothed[kMaxPoints];
        const int m = smoothCycle (d.cycle, mainRows, n);   // the points of the picture: the cycle without its two edges, smoothed
        float peak = 0.001f;
        for (int i = 0; i < m; ++i)
            peak = std::max (peak, std::fabs (mainRows[i]));

        // Scale wave so that from its own peak it spans at least 80 % of display height
        const float targetAmp = static_cast<float> (refHeight (r, d)) * 0.42f;
        const float waveScale = targetAmp / peak;

        // The frames of the table, only when they differ from the current one (a single cycle table has none to show). The picture is a blend of the three views by the weights of Data (stackWeight,
        // fallWeight; 2D is neither): a steady view has one weight 1, the animation of a view switch moves them. 2D = the current wave alone (no frames, nothing computed for them). STACK = the frames of
        // the table stacked behind the current wave with a vertical offset and a fade, same x range. WATERFALL = a perspective waterfall shrinking and rising into the back, the current wave standing in
        // it at its depth (no unison hairlines there, so the layers stay legible). While a weight is between 0 and 1 the frames of that view are drawn between the 2D place of the current wave (weight 0:
        // collapsed onto it, invisible) and their own place (weight 1), and their alpha follows the weight; the current wave itself moves from its 2D place to its depth place with the waterfall's weight.
        const float wS = std::clamp (d.stackWeight, 0.0f, 1.0f), wF = std::clamp (d.fallWeight, 0.0f, 1.0f);
        const int nStack = std::min (d.numStack, static_cast<int> (kMaxStack)), nFall = std::min (d.numFall, static_cast<int> (kMaxStack));
        const bool stackOn = wS > 0.0f && nStack >= 2 && framesDiffer (d.cycle, d.stack, nStack, n);
        const bool fallOn = wF > 0.0f && nFall >= 2 && framesDiffer (d.cycle, d.fall, nFall, n);
        const float kS = stackOn ? wS : 0.0f, kF = fallOn ? wF : 0.0f;
        const auto lr = [] (float a, float b, float t) { return a * (1.0f - t) + b * t; };   // exact at t = 0 and t = 1
        constexpr int kMaxLit = 2 * kMaxStack;
        int litFirst[kMaxLit], litPts[kMaxLit], litX[kMaxLit], litW[kMaxLit], numLit = 0;
        float litAmount[kMaxLit];
        const auto addLit = [&] (int first, int points, int x, int w, float amount)
        {
            if (first >= 0 && numLit < kMaxLit)
            {
                litFirst[numLit] = first; litPts[numLit] = points; litX[numLit] = x; litW[numLit] = w; litAmount[numLit] = amount;
                ++numLit;
            }
        };
        int mainFirst = -1;
        const float pos = std::clamp (d.pos, 0.0f, 1.0f);

        // The curves are CLIPPED at the frame, not flattened at the plot area: a row is only bounded to a margin around the frame (a frame of a table may be many times taller than the current wave),
        // and everything below is scissored to the inside of the frame. A curve that leaves the frame at the top or at the bottom is cut there, and the fill between it and its baseline runs to the
        // frame edge exactly where the curve leaves (the same at the top as at the bottom). Flattening the rows at the plot edge moved the curve and its fill away from the frame, and the fill of a
        // curve that was bounded at the top ended at the plot's top row instead of the frame's.
        constexpr float kRowMargin = 32.0f;
        const float rowLo = static_cast<float> (r.y) - kRowMargin, rowHi = static_cast<float> (r.bottom()) + kRowMargin;
        const auto rowOf = [rowLo, rowHi] (float row) { return std::clamp (row, rowLo, rowHi); };
        std::optional<gpu::ScopedClip> frameClip;
        {
            const Rect inner = r.inset (1);
            frameClip.emplace (sb, static_cast<float> (inner.x), static_cast<float> (inner.y), static_cast<float> (inner.right()), static_cast<float> (inner.bottom()));
        }

        // the waterfall's geometry (only when it is shown) and the place of the current wave: its 2D place (full width, centred) moved to its depth place by the waterfall's weight
        const float plotHeight = bottom - top;
        float baseline = 0.0f, waveScale3d = 0.0f;
        int stride = 1, pts = m;
        float mainY = mid, mainAmp = waveScale;
        int mainX = ix, mainW = iw;
        if (fallOn)
        {
            float peak3d = peak;
            for (int i = 0; i < nFall; ++i)
            {
                if (d.fall[i] == nullptr)
                    continue;
                for (int j = 0; j < n; ++j)
                    peak3d = std::max (peak3d, std::fabs (d.fall[i][j]));
            }
            const float availH = std::max (0.06f * plotHeight, plotHeight - 2.0f * T.hair);   // proportional to the plot; the guard is a fraction of it
            const float maxAmp = std::max (0.03f * plotHeight, (availH - T.wave3dDepthY * plotHeight) / (1.0f + T.wave3dShrink));
            baseline = bottom - 1.0f - maxAmp;
            waveScale3d = maxAmp / peak3d;
            // Decimate back frames only if m > 512 so 24 frames always stay far below kMaxVertices
            stride = m > 512 ? (m + 255) / 256 : 1;
            pts = stride > 1 ? (m + stride - 1) / stride : m;
            const float zPos = 1.0f - pos;
            const float sPos = 1.0f - zPos * (1.0f - T.wave3dShrink);
            const int mx3 = static_cast<int> (std::lround (static_cast<float> (ix) + zPos * T.wave3dDepthX * static_cast<float> (iw)));
            const int mw3 = std::max (2, std::min (ix + iw - mx3, static_cast<int> (std::lround (static_cast<float> (iw) * sPos))));
            mainX = static_cast<int> (std::lround (lr (static_cast<float> (ix), static_cast<float> (mx3), kF)));
            mainW = static_cast<int> (std::lround (lr (static_cast<float> (iw), static_cast<float> (mw3), kF)));
            mainY = lr (mid, baseline - zPos * T.wave3dDepthY * plotHeight, kF);
            mainAmp = lr (waveScale, waveScale3d * sPos, kF);
        }
        const float mainX0 = static_cast<float> (mainX), mainX1 = static_cast<float> (mainX + mainW);
        const float mainBoost = 0.15f * std::min (1.0f, kS + kF);   // the current wave is a little thicker when frames stand around it

        // the current wave: the bipolar fill to its zero line, and the crisp line
        const auto drawMain = [&]
        {
            for (int j = 0; j < m; ++j)
                rows[j] = rowOf (mainY - mainRows[j] * mainAmp);
            mainFirst = sb.curve (rows, m, mainX, mainW);
            sb.fill (mainY, dt::a (rgb (d.colour), static_cast<int> (std::lround (lr (50.0f, static_cast<float> (std::min (255, T.wave3dFillAlpha * 3 / 2)), kF)))));
            dt::glowLine (sb, mainX0, mainX1, st, T.curve * 0.5f + mainBoost, 255, false);
            // No vertical line at either edge: a cycle is drawn from its first to its last sample, and the jump from the last sample back to the first is the wrap of the loop, not part of the curve
            // (a line joining them was a closing edge down to the far end of the wave, and flashed at the left edge when the first sample rose above the last). A real discontinuity of the wave
            // (a saw or a square inside the cycle) is a steep part of the polyline and is stroked with it.
        };

        if (stackOn)
        {
            const int N = nStack;
            const float dys = static_cast<float> (in.h) * 0.026f;
            for (int i = 0; i < N; ++i)     // from the back (the first frame) to the front
            {
                if (d.stack[i] == nullptr)
                    continue;
                const float depth = static_cast<float> (N - 1 - i) / static_cast<float> (N - 1);       // 1 = the far one
                const float pct = static_cast<float> (i) / static_cast<float> (N - 1);
                const float lit = std::max (0.0f, 1.0f - std::fabs (pct - d.pos) * static_cast<float> (N - 1));
                const float yOff = -depth * dys * static_cast<float> (N - 1) * 0.5f - 0.006f * plotHeight;
                smoothCycle (d.stack[i], smoothed, n);
                const float fy = lr (mid, mid + yOff, kS), famp = lr (waveScale, waveScale * 0.90f, kS);   // from the 2D place of the current wave (collapsed, weight 0) to the frame's own
                const int fx = ix, fw = iw;                                                                  // the stack frames cover the same x range as the current wave in 2D
                const float fx0 = x0, fx1 = x1;
                for (int j = 0; j < m; ++j)
                    rows[j] = rowOf (fy - smoothed[j] * famp);   // a frame of the table that is taller than the main cycle runs out of the frame and is clipped there
                const int fr = sb.curve (rows, m, fx, fw);
                if (lit > 0.05f)
                    addLit (fr, m, fx, fw, lit * kS);
                const int alpha = static_cast<int> ((40.0f + 70.0f * (1.0f - depth) + 110.0f * lit) * kS);
                const uint32_t dc = rgb (theme::mix (T.flow[0], T.flow[3], depth));                       // the far frames are the end colour of the look, the near ones the start
                const uint32_t ds[4] = { dc, dc, dc, dc }, lit4[4] = { st[0], st[1], st[2], st[3] };
                if (lit > 0.01f)
                    dt::glowLine (sb, fx0, fx1, lit > 0.5f ? lit4 : ds, T.curveBack * 0.5f + 0.5f * lit * T.curve, alpha, false);
                else
                {
                    dt::paintLine (sb, fx0, fx1, ds, 255);
                    sb.style (1.0f, false);
                    sb.stroke (T.curveBack * 0.5f, static_cast<uint32_t> (alpha));
                }
            }
            sb.paintOff();
            sb.style (1.0f, false);
        }
        // the unison voices: hairlines only as a thin spread around the current wave over the same x range (rule V1 of review-osc-ui-2), off at UNISON 1; they fade out as the waterfall comes in
        if (d.voices > 1 && kF < 1.0f)
        {
            const int v = std::min (std::min (d.voices, 7) - 1, theme::D().unisonHairs);
            const int alpha = static_cast<int> ((30.0f + 90.0f * d.blend) * (1.0f - kF));
            for (int k = 1; k <= v; ++k)
            {
                const float side = (k % 2 == 1 ? 1.0f : -1.0f) * static_cast<float> ((k + 1) / 2) / static_cast<float> ((v + 1) / 2);
                const float yOff = side * (0.005f + 0.015f * d.detune) * plotHeight;   // a fraction of the plot's height, so the spread scales with the display
                for (int j = 0; j < m; ++j)
                    rows[j] = rowOf (mainY + yOff - mainRows[j] * mainAmp);
                sb.curve (rows, m, mainX, mainW);
                dt::paintLine (sb, mainX0, mainX1, st, 255);
                sb.style (1.0f, false);
                sb.stroke (T.curveBack * 0.40f, static_cast<uint32_t> (alpha));
            }
            sb.paintOff();
        }
        bool mainDrawn = false;
        if (fallOn)
        {
            // Perspective side rails on the floor from front corners to back corners (they fade in with the waterfall)
            const float xBackL = static_cast<float> (ix) + T.wave3dDepthX * static_cast<float> (iw);
            const float wBack = static_cast<float> (iw) * T.wave3dShrink;
            const float yBack = baseline - T.wave3dDepthY * plotHeight;
            const uint32_t railCol = dt::a (rgb (T.grid), static_cast<int> (std::lround (255.0f * kF)));
            sb.line (x0, baseline, xBackL, yBack, T.hair, railCol);
            sb.line (x1, baseline, xBackL + wBack, yBack, T.hair, railCol);

            const int N = nFall;
            for (int i = 0; i < N; ++i)     // from the back (i = 0) to the front (i = N - 1)
            {
                const float pct = static_cast<float> (i) / static_cast<float> (N - 1);
                if (! mainDrawn && pos < pct)
                {
                    drawMain();
                    mainDrawn = true;
                }
                if (d.fall[i] == nullptr)
                    continue;
                const float z = static_cast<float> (N - 1 - i) / static_cast<float> (N - 1);   // 1 = back, 0 = front
                const float s = 1.0f - z * (1.0f - T.wave3dShrink);
                const int fx3 = static_cast<int> (std::lround (static_cast<float> (ix) + z * T.wave3dDepthX * static_cast<float> (iw)));
                const int fw3 = std::max (2, std::min (ix + iw - fx3, static_cast<int> (std::lround (static_cast<float> (iw) * s))));
                const int fx = static_cast<int> (std::lround (lr (static_cast<float> (ix), static_cast<float> (fx3), kF)));   // from the 2D place of the current wave (collapsed, weight 0) to the frame's depth place
                const int fw = static_cast<int> (std::lround (lr (static_cast<float> (iw), static_cast<float> (fw3), kF)));
                const float fx0 = static_cast<float> (fx), fx1 = static_cast<float> (fx + fw);
                const float y0p = lr (mid, baseline - z * T.wave3dDepthY * plotHeight, kF);
                const float famp = lr (waveScale, waveScale3d * s, kF);
                const float lit = std::max (0.0f, 1.0f - std::fabs (pct - pos) * static_cast<float> (N - 1));
                smoothCycle (d.fall[i], smoothed, n);
                for (int j = 0; j < pts; ++j)
                {
                    const int sj = std::min (m - 1, j * stride);
                    rows[j] = rowOf (y0p - smoothed[sj] * famp);
                }
                const int fr = sb.curve (rows, pts, fx, fw);
                const uint32_t frameCol = rgb (theme::mix (d.colour, T.flow[3], z));
                const int fillAlpha = static_cast<int> (std::lround (static_cast<float> (T.wave3dFillAlpha + z * static_cast<float> (T.wave3dFillAlphaBack - T.wave3dFillAlpha)) * kF));
                const int lineAlpha = static_cast<int> (std::lround (static_cast<float> (std::min (255, static_cast<int> (std::lround (static_cast<float> (T.wave3dLineAlpha) + z * static_cast<float> (T.wave3dLineAlphaBack - T.wave3dLineAlpha) + 55.0f * lit)))) * kF));
                sb.fill (y0p, dt::a (frameCol, fillAlpha));
                if (lit > 0.05f)
                    addLit (fr, pts, fx, fw, lit * kF);
                if (lit > 0.01f)
                {
                    const uint32_t ls[4] = { theme::mix (frameCol, st[0], lit), theme::mix (frameCol, st[1], lit), theme::mix (frameCol, st[2], lit), theme::mix (frameCol, st[3], lit) };
                    dt::glowLine (sb, fx0, fx1, ls, T.curveBack * 0.5f + 0.5f * lit * T.curve, lineAlpha, false);
                }
                else
                {
                    const uint32_t ds[4] = { frameCol, frameCol, frameCol, frameCol };
                    dt::paintLine (sb, fx0, fx1, ds, 255);
                    sb.style (1.0f, false);
                    sb.stroke (T.curveBack * 0.5f, static_cast<uint32_t> (lineAlpha));
                }
            }
            sb.paintOff();
            sb.style (1.0f, false);
        }
        if (! mainDrawn)
            drawMain();
        sb.paintOff();
        frameClip.reset();   // the light below is bounded by the display rectangle itself
        // the light: the main curve and the lit frames drawn into the bloom layer (a quarter of the size), blurred, added over the picture inside the display: one cheap pass for all the lines
        if (T.backGlow > 0.0f && theme::D().glow && mainFirst >= 0)
        {
            sb.glowBegin (4);
            dt::paintLine (sb, x0, x1, st, 255);
            sb.style (1.0f, false);
            for (int i = 0; i < numLit; ++i)
            {
                sb.curveAt (litFirst[i], litPts[i], litX[i], litW[i]);
                sb.stroke (T.curve * 0.5f + 2.0f, static_cast<uint32_t> (120.0f * litAmount[i]));
            }
            sb.curveAt (mainFirst, m, mainX, mainW);
            sb.stroke (T.curve * 0.5f + 2.4f, 170);
            sb.paintOff();
            sb.glowEnd (T.backGlow, 1.4f, 0xffffffffu, r.x, r.y, r.right(), r.bottom());
        }
        sb.style (1.0f, false);
    }
    else if (d.kind == Data::Kind::Noise)
    {
        constexpr int kNoisePoints = 256;
        float nv[kNoisePoints];
        noiseShape (d.noiseColour, nv, kNoisePoints);
        for (int i = 0; i < kNoisePoints; ++i)
            rows[i] = mid - nv[i] * amp * 0.8f;
        sb.curve (rows, kNoisePoints, ix, iw);
        const int a = d.dim ? 70 : 255;
        dt::glowLine (sb, x0, x1, st, T.curve * 0.5f, a, false);
        sb.paintOff();
        sb.style (1.0f, false);
    }
    else if (minmax && n >= 2 && d.cycleMax != nullptr)
    {
        float peak = 0.05f;
        for (int i = 0; i < n; ++i)
            peak = std::max ({ peak, std::fabs (d.cycle[i]), std::fabs (d.cycleMax[i]) });
        for (int i = 0; i < n; ++i)
        {
            rows[i] = mid - d.cycleMax[i] / peak * amp * 0.92f;
            rows2[i] = mid - d.cycle[i] / peak * amp * 0.92f;
        }
        const bool granular = d.grain && d.grainSize > 0.0f;
        const int bandAlpha = granular ? 70 : 175;
        const uint32_t bs[4] = { st[1], st[1], st[2], st[3] };   // the colour itself, not its light start
        sb.paintX (x0, x1, dt::a (bs[0], bandAlpha), dt::a (bs[1], bandAlpha), dt::a (bs[2], bandAlpha), dt::a (bs[3], bandAlpha));
        sb.band (rows, rows2, n, ix, iw, 255);
        sb.paintOff();
        sb.curve (rows, n, ix, iw);
        dt::glowLine (sb, x0, x1, st, T.curveBack * 0.5f + 0.2f, granular ? 90 : 255);
        sb.curve (rows2, n, ix, iw);
        dt::glowLine (sb, x0, x1, st, T.curveBack * 0.5f + 0.2f, granular ? 90 : 255);
        sb.paintOff();
        sb.style (1.0f, false);
        if (granular)
        {
            // the grains: the part of the sample under the window lights up
            const int c0 = std::max (0, static_cast<int> (d.grainPos * static_cast<float> (n - 1))), c1 = std::min (n - 1, static_cast<int> ((d.grainPos + d.grainSize) * static_cast<float> (n - 1)));
            if (c1 - c0 >= 2)
            {
                const float wx0 = x0 + static_cast<float> (c0) / static_cast<float> (n - 1) * static_cast<float> (iw - 1);
                const int wn = c1 - c0 + 1;
                sb.paintX (wx0, x1, dt::a (bs[0], 235), dt::a (bs[1], 235), dt::a (bs[2], 235), dt::a (bs[3], 235));
                sb.band (rows + c0, rows2 + c0, wn, static_cast<int> (wx0), static_cast<int> (static_cast<float> (c1 - c0) / static_cast<float> (n - 1) * static_cast<float> (iw - 1)) + 1, 255);
                sb.paintOff();
            }
        }
        if (d.loopOn)
        {
            const float xs = x0 + d.loopStart * static_cast<float> (iw - 1), xe = x0 + d.loopEnd * static_cast<float> (iw - 1);
            sb.rect (xs, top, std::max (xs, xe), bottom, dt::a (rgb (T.q), 16));
            for (float x : { xs, xe })
            {
                sb.line (x, top, x, bottom, 1.5f, dt::a (rgb (T.q), 255));
            }
        }
        if (d.grain && d.grainSize > 0.0f)
        {
            const float gx = x0 + d.grainPos * static_cast<float> (iw - 1), gw = std::max (6.0f, d.grainSize * static_cast<float> (iw - 1));
            const Rect g { static_cast<int> (gx), static_cast<int> (top), static_cast<int> (gw), static_cast<int> (bottom - top) };
            sb.style (1.0f, false);
            sb.rrect (static_cast<float> (g.x), static_cast<float> (g.y), static_cast<float> (g.right()), static_cast<float> (g.bottom()), T.rChip, dt::a (rgb (T.flow[2]), 255), 1.4f);
        }
    }
    else if (spec && n >= 2)
    {
        for (int i = 0; i < n; ++i)
            rows[i] = bottom - std::min (1.0f, std::max (0.0f, (d.cycle[i] + 120.0f) / 180.0f)) * (bottom - top);
        sb.curve (rows, n, ix, iw);
        sb.fillGradient (bottom, top, bottom, dt::a (rgb (d.colour), 80), dt::a (rgb (d.colour), 0));
        dt::glowLine (sb, x0, x1, st, T.curve * 0.5f, 255);
        sb.paintOff();
        sb.style (1.0f, false);
    }
    else if (d.kind == Data::Kind::Message && d.message[0] != '\0')
    {
        const float size = 28.0f;
        sb.text (x0 + 0.5f * (static_cast<float> (iw) - sdf::textWidth (d.message, size)), sdf::baselineForCentre (0.5f * (top + bottom), size), size, d.message, dt::a (rgb (T.textDim), 255));
    }
    sb.style (1.0f, false);
    sb.paintOff();
    if (d.dim && d.nativeHeader == nullptr && d.kind != Data::Kind::Noise && d.kind != Data::Kind::Message)   // a switched off source: the picture of its current content under a dark veil and a small OFF tag (the noise dims itself)
    {
        const auto veil = [&] (Rect area)
        {
            sb.rect (static_cast<float> (area.x), static_cast<float> (area.y),
                     static_cast<float> (area.right()), static_cast<float> (area.bottom()), dt::a (rgb (T.panel0), 165));
        };
        veil (r.inset (2));
        const float size = 20.0f;
        sb.text (static_cast<float> (r.x + 84), sdf::baselineForCentre (static_cast<float> (r.y) + (d.area.empty() ? 32.0f : 36.0f), size), size, "OFF", dt::a (rgb (T.textDim), 255));   // right of the power button in the top left corner of the display (4 px + 64 px; with a plot area: the middle of the header band)
    }
}

/** The live read-outs of the engine over the picture (not cached: they move): the grains that sound (where each reads and how far it has run: the brightness follows the window), a line per read head (the newest
    voice the brightest), the phases of the sub oscillator's voices as dots on the wave, the read head of a sample noise. Same rectangle and data as `draw`. */
inline void drawLive (gpu::SceneBuilder& sb, const Rect& r, const Data& d)
{
    namespace dt = detail;
    const theme::Look& T = theme::L();
    if (r.w < 60 || r.h < 40 || d.kind == Data::Kind::None)
        return;
    const Rect in = plotOf (r, d);
    const float pad = d.area.empty() ? 6.0f : 0.0f;
    const float x0 = static_cast<float> (in.x), x1 = static_cast<float> (in.right());
    const float top = static_cast<float> (in.y) + pad, bottom = static_cast<float> (in.bottom()) - pad, mid = 0.5f * (top + bottom);
    const int iw = in.w;
    const int n = std::min (d.n, static_cast<int> (kMaxPoints));
    const bool minmax = d.kind == Data::Kind::MinMax;
    sb.style (1.0f, false);
    sb.paintOff();
    if (d.kind == Data::Kind::Wave && n >= 2)
    {
        // the picture of the cycle is the smoothed one without its edges (draw): the dots sit on that line
        float sm[kMaxPoints];
        const int m = smoothCycle (d.cycle, sm, n), c = m == n ? 0 : cycleCrop (n);
        float livePeak = 0.001f;
        for (int i = 0; i < m; ++i)
            livePeak = std::max (livePeak, std::fabs (sm[i]));
        const float liveWaveScale = (static_cast<float> (refHeight (r, d)) * 0.42f) / livePeak;
        for (int v = 0; v < Data::kMaxHeads; ++v)
            if (d.phases[v] >= 0.0f)
            {
                const float ph = std::min (1.0f, d.phases[v]);
                const float fi = std::min (static_cast<float> (m - 1), std::max (0.0f, ph * static_cast<float> (n - 1) - static_cast<float> (c)));
                const int i0 = std::min (m - 2, static_cast<int> (fi));
                const float f = fi - static_cast<float> (i0);
                const float py = mid - (sm[i0] + (sm[i0 + 1] - sm[i0]) * f) * liveWaveScale, pxx = x0 + fi / static_cast<float> (m - 1) * static_cast<float> (iw - 1);
                sb.disc (pxx, py, v == 0 ? 3.6f : 2.6f, dt::a (d.colour, v == 0 ? 255 : 160));
                sb.disc (pxx, py, v == 0 ? 1.8f : 1.2f, dt::a (0xffffff, v == 0 ? 255 : 200));
            }
    }
    if (minmax)
    {
        for (int g = 0; g < std::min (d.numGrainsLive, static_cast<int> (Data::kMaxGrains)); ++g)
        {
            const float life = std::min (1.0f, std::max (0.0f, d.liveGrainLife[g]));
            const float env = std::sin (kPi * life);
            const float gx = x0 + std::min (1.0f, std::max (0.0f, d.liveGrainPos[g])) * static_cast<float> (iw - 1), hh = (bottom - top) * (0.16f + 0.30f * env);
            sb.style (1.0f, true);
            sb.line (gx, mid - hh, gx, mid + hh, 2.0f, dt::a (T.flow[2], static_cast<int> (70.0f + 185.0f * env)));
        }
        sb.style (1.0f, false);
        for (int v = 0; v < Data::kMaxHeads; ++v)
        {
            if (d.heads[v] < 0.0f)
                continue;
            const float px = x0 + std::min (1.0f, d.heads[v]) * static_cast<float> (iw - 1);
            sb.line (px, top, px, bottom, v == 0 ? 1.6f : 1.1f, dt::a (0xffffff, v == 0 ? 255 : 150 - 12 * v));
        }
        if (d.playhead >= 0.0f)
        {
            const float px = x0 + d.playhead * static_cast<float> (iw - 1);
            sb.line (px, top, px, bottom, 1.4f, dt::a (0xffffff, 255));
        }
    }
    if (d.kind == Data::Kind::Message && d.noiseHead >= 0.0f)   // a noise whose source is a sample: its read head along a thin line
    {
        const float size = 28.0f, ly = mid + 0.5f * size + 14.0f, hx = x0 + std::min (1.0f, d.noiseHead) * static_cast<float> (iw - 1);
        sb.style (1.0f, true);
        sb.line (x0, ly, x1, ly, 1.0f, dt::a (T.grid, 255));
        sb.disc (hx, ly, 3.4f, dt::a (d.colour, 255));
    }
    sb.style (1.0f, false);
    sb.paintOff();
}

/** A module panel (the compact view's envelope and LFO): a block with the title, the curve of the module as a line of light along its two colours (ENV orange to red, LFO green to cyan) over
    a faint area, the grid as hairlines, and the running dot (envelope) or cursor (LFO). `v` = n values 0 .. 1 (1 = the top of the plot), `dot` = the position 0 .. 1 of the running point
    along the curve (< 0: no data). `plot` is the rectangle of the curve inside the block. */
struct Module
{
    Rect rect, plot;
    bool env = true, highlighted = false;
    const char* title = "";
    const float* v = nullptr;
    int n = 0;
    float dot = -1.0f;
};
inline void drawModule (gpu::SceneBuilder& sb, const Module& m)
{
    namespace dt = detail;
    const theme::Look& T = theme::L();
    Cell cell (sb, m.rect);   // the block and the curve: cached, drawn again when the curve or the title changes (the running point is drawn after it, drawModuleLive)
    const uint32_t c0 = m.env ? T.env[0] : T.lfo[0], c1 = m.env ? T.env[1] : T.lfo[1];
    const float x0 = static_cast<float> (m.rect.x), y0 = static_cast<float> (m.rect.y), x1 = static_cast<float> (m.rect.right()), y1 = static_cast<float> (m.rect.bottom());
    sb.paintY (y0, y1, dt::a (T.panel0, 255), dt::a (T.panel0, 255), dt::a (T.panel1, 255), dt::a (T.panel1, 255));
    sb.rrect (x0, y0, x1, y1, T.rBlock, 0xffffffffu);
    sb.paintOff();
    sb.rrect (x0, y0, x1, y1, T.rBlock, dt::a (m.highlighted ? c0 : T.keyline, 255), m.highlighted ? 1.8f : T.frame);
    sb.text (x0 + 16.0f, y0 + 30.0f, T.fValue, m.title, dt::a (m.highlighted ? T.text : T.textDim, 255));
    const float px = static_cast<float> (m.plot.x), pxe = static_cast<float> (m.plot.right()), pt = static_cast<float> (m.plot.y), pb = static_cast<float> (m.plot.bottom());
    const float zero = m.env ? pb : 0.5f * (pt + pb);
    sb.line (px, zero, pxe, zero, T.hair, dt::a (T.grid, 255));
    for (int q = 1; q < 4; ++q)
    {
        const float gx = px + (pxe - px) * static_cast<float> (q) * 0.25f;
        sb.line (gx, pt, gx, pb, T.hair, dt::a (T.grid, 150));
    }
    if (m.v == nullptr || m.n < 2)
        return;
    const int n = std::min (m.n, static_cast<int> (kMaxPoints));
    float rows[kMaxPoints];
    for (int i = 0; i < n; ++i)
        rows[i] = std::min (pb + 40.0f, std::max (pt - 40.0f, pb - std::min (1.2f, std::max (-0.2f, m.v[i])) * (pb - pt)));
    const int first = sb.curve (rows, n, m.plot.x, m.plot.w);
    sb.fillGradient (zero, pt, zero, dt::a (c0, 70), dt::a (c0, 0));
    const uint32_t cs[4] = { dt::a (c0, 255), dt::a (theme::mix (c0, c1, 0.33f), 255), dt::a (theme::mix (c0, c1, 0.66f), 255), dt::a (c1, 255) };
    sb.paintX (px, pxe, cs[0], cs[1], cs[2], cs[3]);
    sb.style (1.0f, false);
    sb.stroke (T.curve * 0.5f + 0.15f, 255);
    sb.paintOff();
    if (T.backGlow > 0.0f && theme::D().glow && first >= 0)
    {
        sb.glowBegin (4);
        sb.paintX (px, pxe, cs[0], cs[1], cs[2], cs[3]);
        sb.curveAt (first, n, m.plot.x, m.plot.w);
        sb.stroke (T.curve * 0.5f + 2.4f, 170);
        sb.paintOff();
        sb.glowEnd (T.backGlow, 1.4f, 0xffffffffu, m.plot.x - 6, m.plot.y - 6, m.plot.right() + 6, m.plot.bottom() + 6);
    }
}

/** The running point of the envelope / the cursor of the LFO over the panel (not cached: it moves). */
inline void drawModuleLive (gpu::SceneBuilder& sb, const Module& m)
{
    namespace dt = detail;
    const theme::Look& T = theme::L();
    if (m.v == nullptr || m.n < 2 || m.dot < 0.0f)
        return;
    const uint32_t c1 = m.env ? T.env[1] : T.lfo[1];
    const float px = static_cast<float> (m.plot.x), pxe = static_cast<float> (m.plot.right()), pt = static_cast<float> (m.plot.y), pb = static_cast<float> (m.plot.bottom());
    const int n = std::min (m.n, static_cast<int> (kMaxPoints));
    auto row = [&] (int i) { return std::min (pb + 40.0f, std::max (pt - 40.0f, pb - std::min (1.2f, std::max (-0.2f, m.v[i])) * (pb - pt))); };
    const float dx = px + std::min (1.0f, m.dot) * (pxe - px - 1.0f) + 0.5f, pos = std::min (1.0f, m.dot) * static_cast<float> (n - 1);
    const int i = std::min (static_cast<int> (pos), n - 2);
    const float dy = row (i) + (row (i + 1) - row (i)) * (pos - static_cast<float> (i));
    sb.style (1.0f, false);
    sb.paintOff();
    if (! m.env)
        sb.line (dx, pt, dx, pb, 1.2f, dt::a (0xffffff, 90));
    sb.disc (dx, dy, 3.4f, dt::a (c1, 255));
    sb.disc (dx, dy, 1.8f, 0xffffffffu);
}

}}} // namespace synthyboy_mpc::ui::display
