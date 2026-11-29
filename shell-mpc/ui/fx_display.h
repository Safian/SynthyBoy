// SynthyBoy - MPC plugin-drawn layer: the FX DISPLAY component (FxDisplay): the picture of what an effect does, drawn from the parameters of the selected slot with thin smooth lines:
//   EQ          the frequency response of the bands (low shelf / high pass, peak / notch, second peak / notch, high shelf / low pass) as the engine's equalizer makes it in either law (state variable or
//               cookbook biquads, with the engine's Q of the resonance), with a dot at the centre of each band
//   COMPRESSOR  the transfer curve (the peak level of a steady tone in, out) of the bands (the three bands of the multiband compressor in three colours, the one that is on screen for the others): the
//               upward stage under the lower threshold, the downward stage above the upper one (Limit: the ceiling), the make-up gain and the mix, as the engine's gain computer sets them
//   DELAY       the echoes of a click in time (left above the line, right under it) by the network of the engine's style, with the offsets of the two times, the time axis in milliseconds (a tempo sync is
//               turned into milliseconds by the owner)
//   FX FILTER   the response of the filter (the owner computes it with the engine's own filter, the same as the filter page), a line with a faint fill
//   DISTORTION  the transfer curve of the waveshaper (the type and the drive) over the whole plot, with the grid, the scales, the identity as a reference and the present signal level as a dot
// The other effects (and the splitters, whose page shows the racks of their bands instead: fx_band_board.h) have no display (the editor gives their knobs the room). Same contract as every component (core.h): a state in, no touch.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core.h"
#include "synthyboy/fx_types.h"

namespace synthyboy_mpc { namespace ui {

class FxDisplay : public Component
{
public:
    enum class Kind : uint8_t
    {
        None, Eq, Compressor, Delay, Filter, Distortion,
        Reverb, Chorus, Flanger, Phaser, HyperDim, Utility, Bode, Convolve
    };

    /** One band of the EQ: mode 0 = the band's first mode (low: shelf, mid: peak, high: shelf), 1 = the second (high pass, notch, low pass); `used` false: the band is off (the second mid band). */
    struct EqBand { bool used = true; int mode = 0; float freq = 1000.0f, gainDb = 0.0f, resonance = 30.0f; };
    struct EqState { EqBand low, mid, mid2, high; int law = 0; float sampleRate = 48000.0f; };   // law (eq.law): 0 state variable, 1 cookbook biquads
    struct CompBand { float lowerThr = -40.0f, upperThr = -20.0f, lowerRatio = 0.0f, upperRatio = 0.5f, gainDb = 0.0f; };   // dB, ratios -1 .. +1 and 0 .. 1 (the percent / 100)
    struct CompState { CompBand band[3]; int bands = 0; int activeBand = 1; int mode = 0; float mix = 1.0f; };   // bands: 0 multiband, 1 low only, 2 high only, 3 one band; mode (compressor.limit): 0 Compress, 1 Limit, 2 peak compressor; mix 0 .. 1
    /** style: 0 mono, 1 stereo, 2 ping pong, 3 mid ping pong, 4 tap -> delay; offsetL / offsetR the factors of the two times (delay.offset_left, delay.offset). */
    struct DelayState { float timeMs1 = 300.0f, timeMs2 = 300.0f, feedback = 0.4f; int style = 1; float offsetL = 1.0f, offsetR = 1.0f; };
    struct FilterState { const float* db = nullptr; int n = 0; float cutoffHz = 1000.0f; };   // dB at 20 Hz .. 20 kHz (log axis), the cutoff for the mark
    struct DistState { int type = 0; float driveDb = 0.0f; float mix = 1.0f; float inLevel = -1.0f; };   // inLevel: the present peak level of the signal at the input (0 .. 1 of full scale; < 0: not known)
    struct ReverbState { float predelayMs = 0.0f, decayMs = 1500.0f, dampDb = -1.0f, size = 0.5f, mix = 0.25f; };
    struct ChorusState { int voices = 4; float rateHz = 0.4f, depth = 0.5f, feedback = 0.4f, delay1Ms = 2.0f, delay2Ms = 8.0f, cutoffHz = 260.0f, spread = 1.0f, mix = 0.5f; };
    struct FlangerState { float centerHz = 330.0f, depth = 0.5f, feedback = 0.5f, phaseDeg = 120.0f, mix = 0.5f; };
    struct PhaserState { float centerHz = 2000.0f, depthSt = 24.0f, depth2St = 0.0f, blend = 0.5f, feedback = 0.5f, phaseDeg = 120.0f, mix = 0.5f; };
    struct HyperDimState { int unison = 4; float detune = 0.5f, hyperMix = 0.5f, dimSize = 0.5f, dimMix = 0.0f; };
    struct UtilityState { float width = 1.0f, pan = 0.0f, hpfHz = 20.0f, lpfHz = 20000.0f, monoFreqHz = 120.0f, mix = 1.0f; bool monoBass = false, polL = false, polR = false; };
    struct BodeState { float shift = 0.0f, rangeHz = 100.0f, dir = 1.0f, balance = 0.0f, feedback = 0.0f, mix = 0.5f; };
    struct ConvolveState { float predelayMs = 0.0f, attackMs = 0.0f, decay = 1.0f, size = 0.5f, tone = 0.0f, damp = 0.0f, mix = 0.3f; };

    Kind kind = Kind::None;
    EqState eq;
    CompState comp;
    DelayState delay;
    FilterState filter;
    DistState dist;
    ReverbState reverb;
    ChorusState chorus;
    FlangerState flanger;
    PhaserState phaser;
    HyperDimState hyperDim;
    UtilityState utility;
    BodeState bode;
    ConvolveState convolve;
    char title[24] = {};

    FxDisplay() = default;

    Size minSize() const override { return { 200, 120 }; }

    void setKind (Kind k, const char* name = nullptr)
    {
        kind = k;
        setText (title, sizeof title, name != nullptr ? name : "");
    }
    /** The kind of display an effect type has (None: no display). */
    static Kind kindOfType (int fxType) noexcept
    {
        switch (fxType)
        {
            case synthyboy::kFxTypeEq: return Kind::Eq;
            case synthyboy::kFxTypeCompressor: return Kind::Compressor;
            case synthyboy::kFxTypeDelay: return Kind::Delay;
            case synthyboy::kFxTypeFilter: return Kind::Filter;
            case synthyboy::kFxTypeDistortion: return Kind::Distortion;
            case synthyboy::kFxTypeReverb: return Kind::Reverb;
            case synthyboy::kFxTypeChorus: return Kind::Chorus;
            case synthyboy::kFxTypeFlanger: return Kind::Flanger;
            case synthyboy::kFxTypePhaser: return Kind::Phaser;
            case synthyboy::kFxTypeHyperDimension: return Kind::HyperDim;
            case synthyboy::kFxTypeUtility: return Kind::Utility;
            case synthyboy::kFxTypeBode: return Kind::Bode;
            case synthyboy::kFxTypeConvolve: return Kind::Convolve;
            default: return Kind::None;
        }
    }
    void setKindFromType (int fxType)
    {
        switch (kindOfType (fxType))
        {
            case Kind::Eq: setKind (Kind::Eq, "EQUALIZER"); break;
            case Kind::Compressor: setKind (Kind::Compressor, "COMPRESSOR"); break;
            case Kind::Delay: setKind (Kind::Delay, "ECHOES"); break;
            case Kind::Filter: setKind (Kind::Filter, "FILTER RESPONSE"); break;
            case Kind::Distortion: setKind (Kind::Distortion, "WAVESHAPER"); break;
            case Kind::Reverb: setKind (Kind::Reverb, "REVERB TAIL"); break;
            case Kind::Chorus: setKind (Kind::Chorus, "CHORUS"); break;
            case Kind::Flanger: setKind (Kind::Flanger, "FLANGER"); break;
            case Kind::Phaser: setKind (Kind::Phaser, "PHASER"); break;
            case Kind::HyperDim: setKind (Kind::HyperDim, "HYPER / DIM"); break;
            case Kind::Utility: setKind (Kind::Utility, "UTILITY"); break;
            case Kind::Bode: setKind (Kind::Bode, "BODE SHIFTER"); break;
            case Kind::Convolve: setKind (Kind::Convolve, "CONVOLVE IR"); break;
            default: setKind (Kind::None, ""); break;
        }
    }

    static constexpr int kPoints = 192;
    /** The gain in dB of one EQ band at `f` Hz, as the engine's equalizer makes it (core/engine-own/fx/fx_eq.h):
          law 0, STATE VARIABLE: the trapezoidal state variable section, whose response is the analog section (wh s^2 + wb s + wl) / (s^2 + R s + 1) at s = j tan (pi f / fs) / tan (pi fc / fs), with
                 Q = 0.5 + 15.5 r^3 (R = 1 / Q, r the resonance 0 .. 1) and the output weights of the shelves and the bell from the amplitude A = 10^(gain / 20)
          law 1, COOKBOOK: the biquads of the Audio EQ Cookbook with Q = 0.4 + 1.7417 r^3 for a shelf and 0.1 + 18.9053 r^4 for the others.
        bandIndex 0 low (shelf / high pass), 1 mid and 2 mid 2 (peak / notch), 3 high (shelf / low pass). */
    static float bandDb (int bandIndex, const EqBand& b, float f, int law = 0, float fs = 48000.0f) noexcept
    {
        if (! b.used)
            return 0.0f;
        const bool low = bandIndex == 0, high = bandIndex == 3;
        const float r = std::clamp (b.resonance * 0.01f, 0.0f, 1.0f), gainDb = std::clamp (b.gainDb, -24.0f, 24.0f);
        if (law == 0)
        {
            const float q = 0.5f + 15.5f * r * r * r, R = 1.0f / q, A = std::pow (10.0f, gainDb * 0.05f);
            float wl = 1.0f, wb = 0.0f, wh = 0.0f;   // the low pass, band pass and high pass weights of the engine's design
            if ((low || high) && b.mode == 1)
            {
                wl = high ? 1.0f : 0.0f;   // high: low pass; low: high pass
                wh = high ? 0.0f : 1.0f;
            }
            else if (! low && ! high && b.mode == 1)   // notch
                wh = 1.0f;
            else
            {
                const float blend = low ? -1.0f : (high ? 1.0f : 0.0f);   // low shelf, bell, high shelf
                wl = A + (1.0f - A) * std::clamp (blend + 1.0f, 0.0f, 1.0f);
                wh = 1.0f + (A - 1.0f) * std::clamp (blend, 0.0f, 1.0f);
                wb = R * std::sqrt (A) * (1.0f + (std::sqrt (A) - 1.0f) * (1.0f - blend * blend));
            }
            const float g = std::tan (kPi * std::min (std::max (b.freq, 1.0f) / fs, 0.499f));
            const float w = std::tan (kPi * std::min (f / fs, 0.4999f)) / g;   // the frequency of the analog section
            const float nr = wl - wh * w * w, ni = wb * w, dr = 1.0f - w * w, di = R * w;
            return 10.0f * std::log10 (std::max (1.0e-12f, (nr * nr + ni * ni) / std::max (1.0e-12f, dr * dr + di * di)));
        }
        const bool shelf = (low || high) && b.mode == 0;
        const float w0 = 2.0f * kPi * std::clamp (b.freq, 10.0f, fs * 0.499f) / fs, cw = std::cos (w0), sw = std::sin (w0);
        const float q = shelf ? 0.4f + 1.7417f * r * r * r : 0.1f + 18.9053f * r * r * r * r;
        const float a = std::pow (10.0f, gainDb / 40.0f), alpha = sw / (2.0f * std::max (q, 0.05f));
        float b0, b1, b2, a0, a1, a2;
        if (low && b.mode == 0)   // low shelf
        {
            const float s = 2.0f * std::sqrt (a) * alpha;
            b0 = a * ((a + 1.0f) - (a - 1.0f) * cw + s); b1 = 2.0f * a * ((a - 1.0f) - (a + 1.0f) * cw); b2 = a * ((a + 1.0f) - (a - 1.0f) * cw - s);
            a0 = (a + 1.0f) + (a - 1.0f) * cw + s; a1 = -2.0f * ((a - 1.0f) + (a + 1.0f) * cw); a2 = (a + 1.0f) + (a - 1.0f) * cw - s;
        }
        else if (high && b.mode == 0)   // high shelf
        {
            const float s = 2.0f * std::sqrt (a) * alpha;
            b0 = a * ((a + 1.0f) + (a - 1.0f) * cw + s); b1 = -2.0f * a * ((a - 1.0f) + (a + 1.0f) * cw); b2 = a * ((a + 1.0f) + (a - 1.0f) * cw - s);
            a0 = (a + 1.0f) - (a - 1.0f) * cw + s; a1 = 2.0f * ((a - 1.0f) - (a + 1.0f) * cw); a2 = (a + 1.0f) - (a - 1.0f) * cw - s;
        }
        else if (low)   // high pass
        {
            b0 = (1.0f + cw) * 0.5f; b1 = -(1.0f + cw); b2 = b0; a0 = 1.0f + alpha; a1 = -2.0f * cw; a2 = 1.0f - alpha;
        }
        else if (high)   // low pass
        {
            b0 = (1.0f - cw) * 0.5f; b1 = 1.0f - cw; b2 = b0; a0 = 1.0f + alpha; a1 = -2.0f * cw; a2 = 1.0f - alpha;
        }
        else if (b.mode == 0)   // peak
        {
            b0 = 1.0f + alpha * a; b1 = -2.0f * cw; b2 = 1.0f - alpha * a; a0 = 1.0f + alpha / a; a1 = -2.0f * cw; a2 = 1.0f - alpha / a;
        }
        else   // notch
        {
            b0 = 1.0f; b1 = -2.0f * cw; b2 = 1.0f; a0 = 1.0f + alpha; a1 = -2.0f * cw; a2 = 1.0f - alpha;
        }
        const float w = 2.0f * kPi * f / fs, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2.0f * w), s2 = std::sin (2.0f * w);
        const float nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2), dr = a0 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
        return 10.0f * std::log10 (std::max (1.0e-12f, (nr * nr + ni * ni) / std::max (1.0e-12f, dr * dr + di * di)));
    }
    /** One transfer curve of the compressor: the output level in dB for the steady input level x (dB), as the gain computer of the engine sets it (core/engine-own/fx/fx_compressor.h): the upward stage
        lifts a level under the lower threshold by lowerRatio of the distance (a negative ratio pushes it down), the downward stage takes upperRatio of the distance above the upper threshold away (both act
        at once where the thresholds cross), mode 1 (Limit) replaces the downward stage with a ceiling at the upper threshold, then the make-up gain, then the dry / wet mix (linear, like the engine). */
    static float compOut (const CompBand& b, float x, int mode = 0, float mix = 1.0f) noexcept
    {
        const float lowerThr = std::clamp (b.lowerThr, -120.0f, 12.0f), upperThr = std::clamp (b.upperThr, -120.0f, 12.0f);
        float y = x + std::clamp (b.lowerRatio, -1.0f, 1.0f) * std::max (lowerThr - x, 0.0f);
        if (mode == 1)
            y = std::min (y, upperThr);
        else
            y -= std::clamp (b.upperRatio, 0.0f, 1.0f) * std::max (x - upperThr, 0.0f);
        y += b.gainDb;
        mix = std::clamp (mix, 0.0f, 1.0f);
        if (mix >= 1.0f)
            return y;
        const float amp = std::pow (10.0f, x / 20.0f) * (1.0f - mix) + std::pow (10.0f, y / 20.0f) * mix;
        return 20.0f * std::log10 (std::max (amp, 1.0e-9f));
    }
    /** The waveshaper: output for the input x (-1 .. +1) with the gain of the drive. */
    static float shape (int type, float driveDb, float x) noexcept
    {
        const float d = std::pow (10.0f, driveDb / 20.0f), v = d * x;
        switch (type)
        {
            case 1: return std::clamp (v, -1.0f, 1.0f);                                                   // hard clip
            case 2: { const float t = std::fmod (v + 1.0f, 4.0f); const float u = t < 0.0f ? t + 4.0f : t; return u < 2.0f ? u - 1.0f : 3.0f - u; }   // linear fold: a triangle
            case 3: return std::sin (v * 0.5f * kPi);                                                        // sine fold
            case 4: return std::round (std::clamp (v, -1.0f, 1.0f) * 6.0f) / 6.0f;                       // bit crush: steps
            default: return std::tanh (v);                                                                   // soft clip and the others
        }
    }

    void draw (gpu::SceneBuilder& sb) const override
    {
        if (kind == Kind::None)
            return;
        // The response curves use raw SceneBuilder strokes below, so carry the
        // component's inactive look into those paths through the Pen as well.
        Pen p (sb, enabled_ || inactive_, inactive_);
        Cell cell (sb, rect_);
        const theme::Look& T = theme::L();
        if (kind == Kind::Reverb)
        {
            // Inset dark rounded frame matching reverb-target-design.webp (title is in panel header above).
            p.paintY2 (static_cast<float> (rect_.y), static_cast<float> (rect_.bottom()), T.bg0, T.bg1, 255);
            p.rrect (rect_, T.rControl, p.c (T.bg1, 255));
            p.paintOff();
            p.rrect (rect_, T.rControl, p.c (T.keyline, 255), T.frame);
            const Rect inner { rect_.x + 12, rect_.y + 14, std::max (0, rect_.w - 24), std::max (0, rect_.h - 26) };
            if (inner.w >= 40 && inner.h >= 30)
                drawReverb (p, sb, inner);
            return;
        }
        p.block (rect_, false);
        p.textLeft ({ rect_.x + 12, rect_.y + 3, 260, 16 }, title, T.fLabel - 2.0f, p.c (T.textDim, 255), T.fMin);
        const Rect plot = plotRect();
        const Rect compact { rect_.x + 14, rect_.y + 22, std::max (0, rect_.w - 28), std::max (0, rect_.h - 34) };
        if (plot.w < 40 || plot.h < 30)
            return;
        switch (kind)
        {
            case Kind::Eq: drawEq (p, sb, plot); break;
            case Kind::Compressor: drawCompressor (p, sb, plot); break;
            case Kind::Delay: drawDelay (p, sb, plot); break;
            case Kind::Filter: drawFilter (p, sb, plot); break;
            case Kind::Distortion: drawDistortion (p, sb, plot); break;
            case Kind::Chorus: drawChorus (p, sb, compact); break;
            case Kind::Flanger: drawFlanger (p, sb, plot); break;
            case Kind::Phaser: drawPhaser (p, sb, plot); break;
            case Kind::HyperDim: drawHyperDim (p, sb, compact); break;
            case Kind::Utility: drawUtility (p, sb, plot); break;
            case Kind::Bode: drawBode (p, sb, compact); break;
            case Kind::Convolve: drawConvolve (p, sb, compact); break;
            default: break;
        }
    }

    /** Distortion's input-level marks move independently of its transfer curve. Draw after the page's cache cells. */
    void drawLive (gpu::SceneBuilder& sb) const
    {
        const Rect plot = plotRect();
        if (kind != Kind::Distortion || ! enabled_ || dist.inLevel <= 0.0f || plot.w < 40 || plot.h < 30)
            return;
        Pen p (sb, true, inactive_);
        const uint32_t accent = theme::L().flow[3];
        const float level = std::clamp (dist.inLevel, 0.0f, 1.0f);
        for (float sample : { -level, level })
        {
            const float x = distortionX (plot, sample);
            const float y = distortionY (plot, distortionOutput (sample));
            p.line (x, distortionY (plot, 0.0f), x, y, 1.0f, p.c (accent, 140));
            p.disc (x, y, 4.0f, p.c (accent, 255));
        }
    }

protected:
    void drawBody (Pen&) const override {}

private:
    Rect plotRect() const noexcept
    {
        return { rect_.x + 44, rect_.y + 22, std::max (0, rect_.w - 44 - 16), std::max (0, rect_.h - 22 - 24) };
    }
    static float distortionX (const Rect& p, float value) noexcept
    {
        const float half = static_cast<float> (p.w) * 0.5f;
        return static_cast<float> (p.x) + half + half * value;
    }
    static float distortionY (const Rect& p, float value) noexcept
    {
        const float half = static_cast<float> (p.h) * 0.5f;
        return static_cast<float> (p.y) + half - (half - 2.0f) * value;
    }
    float distortionOutput (float sample) const noexcept
    {
        return std::clamp ((1.0f - dist.mix) * sample + dist.mix * shape (dist.type, dist.driveDb, sample), -1.0f, 1.0f);
    }

    static float xOfHz (float hz, const Rect& r) noexcept { return static_cast<float> (r.x) + std::clamp (std::log10 (hz / 20.0f) / 3.0f, 0.0f, 1.0f) * static_cast<float> (r.w); }

    /** The vertical grid line with its label, and the frequency axis of a plot. */
    void freqGrid (Pen& p, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        static const struct { float hz; const char* name; } kDecade[3] = { { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } };
        for (const auto& d : kDecade)
        {
            const float x = xOfHz (d.hz, plot);
            p.line (x, static_cast<float> (plot.y), x, static_cast<float> (plot.bottom()), 1.0f, p.c (T.grid, 255));
            p.textCentered ({ static_cast<int> (x) - 24, plot.bottom() + 3, 48, 16 }, d.name, T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
        }
        p.textLeft ({ plot.x, plot.bottom() + 3, 46, 16 }, "20 Hz", T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
        p.textRight ({ plot.right() - 50, plot.bottom() + 3, 50, 16 }, plot.w < 800 ? "20k" : "20 kHz", T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);   // the short name beside the 10k of a narrow plot
    }
    /** A horizontal line of a level scale with its label at the left of the plot. */
    void levelLine (Pen& p, const Rect& plot, float y, const char* label, bool strong) const
    {
        const theme::Look& T = theme::L();
        p.line (static_cast<float> (plot.x), y, static_cast<float> (plot.right()), y, 1.0f, p.c (T.grid, strong ? 255 : 150));
        p.textRight ({ plot.x - 42, static_cast<int> (y) - 8, 38, 16 }, label, T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
    }
    /** A curve of n rows over the plot's width: the line, with a fill to `fillTo` (0: none). */
    static void curveLine (Pen& p, gpu::SceneBuilder& sb, const Rect& plot, const float* rows, int n, uint32_t col, float width, int fillAlpha, float fillTo)
    {
        sb.curve (rows, n, plot.x, plot.w);
        if (fillAlpha > 0)
            sb.fill (fillTo, p.c (col, fillAlpha));
        sb.stroke (width, p.c (col, 255));
    }

    void drawEq (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        freqGrid (p, plot);
        const float range = 24.0f;   // +- 24 dB
        auto yOf = [&] (float db) { return static_cast<float> (plot.y) + (0.5f - std::clamp (db, -range, range) / (2.0f * range)) * static_cast<float> (plot.h); };
        levelLine (p, plot, yOf (12.0f), "+12", false);
        levelLine (p, plot, yOf (0.0f), "0 dB", true);
        levelLine (p, plot, yOf (-12.0f), "-12", false);
        const EqBand* bands[4] = { &eq.low, &eq.mid, &eq.mid2, &eq.high };
        float rows[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, static_cast<float> (i) / static_cast<float> (kPoints - 1));
            float db = 0.0f;
            for (int b = 0; b < 4; ++b)
                db += bandDb (b, *bands[b], f, eq.law, eq.sampleRate);
            rows[i] = yOf (db);
        }
        curveLine (p, sb, plot, rows, kPoints, T.flow[0], 0.8f, 30, yOf (0.0f));
        for (int b = 0; b < 4; ++b)   // the centre of every band that is on: at its gain where the mode has one (shelf, peak), else on the curve (high pass, notch, low pass do not read the gain)
            if (bands[b]->used)
            {
                const float hz = std::clamp (bands[b]->freq, 20.0f, 20000.0f), x = xOfHz (hz, plot);
                float db = bands[b]->gainDb;
                if (bands[b]->mode != 0)
                {
                    db = 0.0f;
                    for (int o = 0; o < 4; ++o)
                        db += bandDb (o, *bands[o], hz, eq.law, eq.sampleRate);
                }
                p.disc (x, yOf (db), 4.0f, p.c (T.flow[b == 3 ? 3 : (b == 0 ? 1 : 2)], 255));
            }
    }

    /** The multiband compressor: one transfer plot per band side by side (LOW, MID, HIGH in their colours), each with its thresholds as dots on its curve and the numbers under its name, filling the block. */
    void drawCompressorBands (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        const float lo = -72.0f, hi = 0.0f;
        static const char* const kName[3] = { "LOW", "MID", "HIGH" };
        const uint32_t kCol[3] = { T.flow[0], T.flow[1], T.flow[3] };
        const int gap = 30, labelH = 22, axisH = 20;
        // the plots use the room the block has: as wide as a third of it allows (the transfer curve is not a square plot: the 1 : 1 line runs from corner to corner) and as high as the block
        const int cellW = (plot.w - 2 * gap) / 3, pw = std::max (60, std::min (cellW - 8, 420)), ph = std::max (40, plot.h - labelH - axisH);
        for (int b = 0; b < 3; ++b)
        {
            const int cx = plot.x + b * (cellW + gap) + (cellW - pw) / 2;
            const Rect sq { cx, plot.y + labelH, pw, ph };
            auto xOf = [&] (float db) { return static_cast<float> (sq.x) + std::clamp ((db - lo) / (hi - lo), 0.0f, 1.0f) * static_cast<float> (sq.w); };
            auto yOf = [&] (float db) { return static_cast<float> (sq.bottom()) - std::clamp ((db - lo) / (hi - lo), 0.0f, 1.0f) * static_cast<float> (sq.h); };
            for (int k = 0; k <= 3; ++k)
            {
                const float db = lo + 18.0f * static_cast<float> (k);
                p.line (xOf (db), static_cast<float> (sq.y), xOf (db), static_cast<float> (sq.bottom()), 1.0f, p.c (T.grid, 255));
                p.line (static_cast<float> (sq.x), yOf (db), static_cast<float> (sq.right()), yOf (db), 1.0f, p.c (T.grid, 255));
                char t[8];
                std::snprintf (t, sizeof t, "%.0f", db);
                p.textCentered ({ static_cast<int> (xOf (db)) - 24, sq.bottom() + 2, 48, 16 }, t, T.fSmall, p.c (T.textFaint, 255), T.fMin);
            }
            p.line (static_cast<float> (sq.x), static_cast<float> (sq.bottom()), static_cast<float> (sq.right()), static_cast<float> (sq.y), 1.0f, p.c (T.textFaint, 120));
            char head[56];
            std::snprintf (head, sizeof head, "%s   %.0f / %.0f dB", kName[b], static_cast<double> (comp.band[b].lowerThr), static_cast<double> (comp.band[b].upperThr));
            p.textLeft ({ sq.x, plot.y + 1, std::max (0, cellW), labelH }, head, T.fLabel - 1.0f, p.c (kCol[b], 255), T.fMin);
            float rows[kPoints];
            for (int i = 0; i < kPoints; ++i)
                rows[i] = yOf (compOut (comp.band[b], lo + (hi - lo) * static_cast<float> (i) / static_cast<float> (kPoints - 1), comp.mode, comp.mix));
            sb.curve (rows, kPoints, sq.x, sq.w);
            sb.stroke (b == comp.activeBand ? 1.0f : 0.8f, p.c (kCol[b], 255));
            p.disc (xOf (comp.band[b].upperThr), yOf (compOut (comp.band[b], comp.band[b].upperThr, comp.mode, comp.mix)), 3.5f, p.c (kCol[b], 255));
            p.disc (xOf (comp.band[b].lowerThr), yOf (compOut (comp.band[b], comp.band[b].lowerThr, comp.mode, comp.mix)), 3.5f, p.c (kCol[b], 255));
        }
    }

    void drawCompressor (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        // a wide strip (the stacked page) has one plot per band; a block that is not much wider than high (the side page) one square plot with the bands in their colours and their numbers beside it
        if (comp.bands == 0 && plot.w >= 3 * 150 && plot.w >= 2 * plot.h)
        {
            drawCompressorBands (p, sb, plot);
            return;
        }
        const theme::Look& T = theme::L();
        const float lo = -72.0f, hi = 0.0f;   // the input axis; the output axis is the same range
        const Rect sq { plot.x + std::max (0, (plot.w - plot.h) / 2), plot.y, std::min (plot.w, plot.h), plot.h };
        auto xOf = [&] (float db) { return static_cast<float> (sq.x) + std::clamp ((db - lo) / (hi - lo), 0.0f, 1.0f) * static_cast<float> (sq.w); };
        auto yOf = [&] (float db) { return static_cast<float> (sq.bottom()) - std::clamp ((db - lo) / (hi - lo), 0.0f, 1.0f) * static_cast<float> (sq.h); };
        for (int k = 0; k <= 3; ++k)   // the grid every 18 dB
        {
            const float db = lo + 18.0f * static_cast<float> (k);
            p.line (xOf (db), static_cast<float> (sq.y), xOf (db), static_cast<float> (sq.bottom()), 1.0f, p.c (T.grid, 255));
            p.line (static_cast<float> (sq.x), yOf (db), static_cast<float> (sq.right()), yOf (db), 1.0f, p.c (T.grid, 255));
            char t[8];
            std::snprintf (t, sizeof t, "%.0f", db);
            p.textCentered ({ static_cast<int> (xOf (db)) - 24, sq.bottom() + 3, 48, 16 }, t, T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
        }
        p.textRight ({ sq.x - 90, sq.y, 86, 16 }, "OUT dB", T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
        p.textLeft ({ sq.right() + 6, sq.bottom() + 3, 60, 16 }, "IN dB", T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
        p.line (static_cast<float> (sq.x), static_cast<float> (sq.bottom()), static_cast<float> (sq.right()), static_cast<float> (sq.y), 1.0f, p.c (T.textFaint, 120));   // 1 : 1
        // the bands: all three of the multiband compressor, the one that is on for the others
        static const char* const kName[3] = { "LOW", "MID", "HIGH" };
        const uint32_t kCol[3] = { T.flow[0], T.flow[1], T.flow[3] };
        // the engine: Low band = two bands (the low one and the mid values for the rest), High band = two bands (the mid values below, the high one above), Single band = the mid values alone
        const bool shown[3] = { comp.bands == 0 || comp.bands == 1, true, comp.bands == 0 || comp.bands == 2 };
        int lx = plot.x + 6;
        // the numbers of the bands at the left of the curve (the room the square leaves)
        if (sq.x - plot.x > 360)
        {
            const int tx = plot.x + 8;
            p.textLeft ({ tx + 130, plot.y + 24, 120, 16 }, "THRESHOLDS", T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
            p.textLeft ({ tx + 260, plot.y + 24, 100, 16 }, "RATIOS", T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
            int row = 0;
            for (int b = 0; b < 3; ++b)
            {
                if (! shown[b])
                    continue;
                char t[48];
                const int y = plot.y + 44 + row * 30;
                p.textLeft ({ tx, y, 120, 26 }, kName[b], T.fLabel, p.c (kCol[b], 255), T.fMin);
                std::snprintf (t, sizeof t, "%.0f / %.0f dB", static_cast<double> (comp.band[b].lowerThr), static_cast<double> (comp.band[b].upperThr));
                p.textLeft ({ tx + 130, y, 130, 26 }, t, T.fLabel, p.c (T.text, 255), T.fMin);
                if (comp.mode == 1)
                    std::snprintf (t, sizeof t, "%+.0f%% / CEIL", static_cast<double> (comp.band[b].lowerRatio * 100.0f));
                else
                    std::snprintf (t, sizeof t, "%+.0f / %.0f%%", static_cast<double> (comp.band[b].lowerRatio * 100.0f), static_cast<double> (comp.band[b].upperRatio * 100.0f));
                p.textLeft ({ tx + 260, y, 110, 26 }, t, T.fLabel, p.c (T.text, 255), T.fMin);
                ++row;
            }
        }
        else if (sq.x - plot.x >= 100)
        {
            // the side page: every band's name and its numbers in the room at the left of the square (thresholds lower / upper; ratios lower / upper, or the ceiling of the limiter)
            const int tx = plot.x - 36, tw = sq.x - tx - 10;
            int y = plot.y + 26;
            for (int b = 0; b < 3; ++b)
            {
                if (! shown[b])
                    continue;
                char t[48];
                p.textLeft ({ tx, y, tw, 20 }, kName[b], T.fLabel, p.c (kCol[b], 255), T.fMin);
                std::snprintf (t, sizeof t, "%.0f / %.0f dB", static_cast<double> (comp.band[b].lowerThr), static_cast<double> (comp.band[b].upperThr));
                p.textLeft ({ tx, y + 20, tw, 18 }, t, T.fSmall + 1.0f, p.c (T.text, 255), T.fMin);
                if (comp.mode == 1)
                    std::snprintf (t, sizeof t, "%+.0f%%  CEILING", static_cast<double> (comp.band[b].lowerRatio * 100.0f));
                else
                    std::snprintf (t, sizeof t, "%+.0f / %.0f%%", static_cast<double> (comp.band[b].lowerRatio * 100.0f), static_cast<double> (comp.band[b].upperRatio * 100.0f));
                p.textLeft ({ tx, y + 38, tw, 18 }, t, T.fSmall + 1.0f, p.c (T.textDim, 255), T.fMin);
                y += 66;
            }
        }
        for (int b = 0; b < 3; ++b)
        {
            if (! shown[b])
                continue;
            float rows[kPoints];
            for (int i = 0; i < kPoints; ++i)
                rows[i] = yOf (compOut (comp.band[b], lo + (hi - lo) * static_cast<float> (i) / static_cast<float> (kPoints - 1), comp.mode, comp.mix));
            sb.curve (rows, kPoints, sq.x, sq.w);
            sb.stroke (b == comp.activeBand ? 1.0f : 0.7f, p.c (kCol[b], 255));
            p.disc (xOf (comp.band[b].upperThr), yOf (compOut (comp.band[b], comp.band[b].upperThr, comp.mode, comp.mix)), 3.5f, p.c (kCol[b], 255));
            p.disc (xOf (comp.band[b].lowerThr), yOf (compOut (comp.band[b], comp.band[b].lowerThr, comp.mode, comp.mix)), 3.5f, p.c (kCol[b], 255));
            if (comp.bands == 0 && sq.x - plot.x < 100)
            {
                p.line (static_cast<float> (lx), static_cast<float> (plot.y + 8), static_cast<float> (lx + 18), static_cast<float> (plot.y + 8), 2.0f, p.c (kCol[b], 255));
                p.textLeft ({ lx + 24, plot.y, 50, 16 }, kName[b], T.fSmall + 1.0f, p.c (T.textDim, 255), T.fMin);
                lx += 80;
            }
        }
    }

public:
    /** One echo of the delay: when (ms), on which side (0 left, 1 right) and how strong (the signed amplitude for a click of 1 on both inputs). */
    struct Echo { float ms = 0.0f; int side = 0; float amp = 0.0f; };
    static constexpr int kMaxEchoes = 48;
    /** The two delay times of the engine (ms): the left / right line of core/engine-own/fx/fx_effects.h Delay (the offsets scale the times, Mono reads the left time on both sides, Mid ping pong adds the
        right time to the left line), clamped like the engine (3 samples at 48 kHz .. 4 s). */
    static void delayLines (const DelayState& d, float& left, float& right) noexcept
    {
        left = d.timeMs1 * d.offsetL;
        right = (d.style == 0 ? d.timeMs1 : d.timeMs2) * d.offsetR;
        if (d.style == 3)
            left += right;
        left = std::clamp (left, 0.0625f, 4000.0f);
        right = std::clamp (right, 0.0625f, 4000.0f);
    }
    /** The echoes of a click on both inputs, up to `spanMs`, by the network of the engine's style (the loop filter and the limiter are left out): Mono / Stereo feed each line back into itself; Ping pong
        writes the right input and the right line into the left line, the left input and the fed back left line into the right line; Mid ping pong writes the mono sum into the right line and the right line
        into the left one; Tap -> delay is a tap of the mono sum (the left line) feeding a delay that repeats itself (the right line), both lines on both outputs. Echoes at the same time on the same side
        add up. Returns the number of echoes (at most kMaxEchoes, in time order; echoes under 2 % of the click are left out). */
    static int delayEchoes (const DelayState& d, float spanMs, Echo* out) noexcept
    {
        float tl = 0.0f, tr = 0.0f;
        delayLines (d, tl, tr);
        const float fb = std::clamp (d.feedback, -1.0f, 1.0f), len[2] = { tl, tr };
        // a pending read of a line: (time it comes out, line, amplitude); a small queue in time order
        struct Ev { float t; int line; float a; };
        Ev q[kMaxEchoes * 2];
        int nq = 0, n = 0;
        auto push = [&] (float t, int line, float a)
        {
            if (std::fabs (a) < 0.02f || t > spanMs || nq >= kMaxEchoes * 2)
                return;
            q[nq++] = { t, line, a };
        };
        auto emit = [&] (float t, int side, float a)
        {
            for (int i = 0; i < n; ++i)
                if (out[i].side == side && std::fabs (out[i].ms - t) < 0.01f)
                {
                    out[i].amp += a;
                    return;
                }
            if (n < kMaxEchoes)
                out[n++] = { t, side, a };
        };
        const float mono = 1.41421356f;   // 0.7071 (left + right) of a click of 1 on both sides
        switch (d.style)
        {
            case 2: push (len[0], 0, 1.0f); push (len[1], 1, 1.0f); break;   // ping pong: the right input into the left line, the left input into the right line
            case 3: push (len[1], 1, mono); break;                           // mid ping pong: the mono sum into the right line
            case 4: push (len[0], 0, mono); break;                           // tap -> delay: the mono sum into the tap
            default: push (len[0], 0, 1.0f); push (len[1], 1, 1.0f); break;  // mono, stereo
        }
        for (int guard = 0; nq > 0 && guard < 4 * kMaxEchoes; ++guard)
        {
            int k = 0;   // the earliest pending read
            for (int i = 1; i < nq; ++i)
                if (q[i].t < q[k].t)
                    k = i;
            const Ev e = q[k];
            q[k] = q[--nq];
            if (d.style == 4)
            {
                emit (e.t, 0, e.a);   // both lines are on both outputs
                emit (e.t, 1, e.a);
                push (e.t + len[1], 1, e.line == 0 ? e.a : fb * e.a);   // the tap feeds the delay, the delay feeds itself
                continue;
            }
            emit (e.t, e.line, e.a);
            if (d.style == 2 || d.style == 3)
                push (e.t + len[1 - e.line], 1 - e.line, e.line == 0 ? fb * e.a : e.a);   // the left line goes back through the feedback into the right line, the right line straight into the left one
            else
                push (e.t + len[e.line], e.line, fb * e.a);
        }
        return n;
    }

private:
    void drawDelay (Pen& p, gpu::SceneBuilder&, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        float t1 = 0.0f, t2 = 0.0f;
        delayLines (delay, t1, t2);
        const float span = std::clamp (std::max (t1, t2) * 6.0f, 600.0f, 8000.0f);
        auto xOf = [&] (float ms) { return static_cast<float> (plot.x) + ms / span * static_cast<float> (plot.w); };
        const float midY = static_cast<float> (plot.y + plot.h / 2), half = static_cast<float> (plot.h) * 0.42f;
        p.line (static_cast<float> (plot.x), midY, static_cast<float> (plot.right()), midY, 1.0f, p.c (T.grid, 255));
        // the time axis: a mark every 1 / 2 / 5 .. s, whatever fits
        const float step = span <= 1200.0f ? 200.0f : (span <= 3000.0f ? 500.0f : (span <= 6000.0f ? 1000.0f : 2000.0f));
        for (float ms = step; ms < span; ms += step)
        {
            const float x = xOf (ms);
            p.line (x, static_cast<float> (plot.y), x, static_cast<float> (plot.bottom()), 1.0f, p.c (T.grid, 150));
            char t[12];
            std::snprintf (t, sizeof t, ms >= 1000.0f ? "%.1f s" : "%.0f ms", ms >= 1000.0f ? ms / 1000.0f : ms);
            p.textCentered ({ static_cast<int> (x) - 30, plot.bottom() + 3, 60, 16 }, t, T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
        }
        p.textLeft ({ plot.x + 4, plot.y + 2, 20, 16 }, "L", T.fSmall + 1.0f, p.c (T.flow[0], 255), T.fMin);
        p.textLeft ({ plot.x + 4, plot.bottom() - 18, 20, 16 }, "R", T.fSmall + 1.0f, p.c (T.flow[3], 255), T.fMin);
        // the dry click at 0 (on both sides), then the echoes of the engine's network (delayEchoes): left up, right down, the height against the click (a sum above it fills the lane)
        p.line (xOf (0.0f), midY - half, xOf (0.0f), midY + half, 2.0f, p.c (T.textDim, 255));
        Echo echoes[kMaxEchoes];
        const int n = delayEchoes (delay, span, echoes);
        float scale = 1.0f;
        for (int i = 0; i < n; ++i)
            scale = std::max (scale, std::fabs (echoes[i].amp));
        for (int i = 0; i < n; ++i)
        {
            const Echo& e = echoes[i];
            if (e.ms >= span || std::fabs (e.amp) < 0.02f)
                continue;
            const float sign = e.side == 0 ? -1.0f : 1.0f;
            const uint32_t col = e.side == 0 ? T.flow[0] : T.flow[3];
            const float x = xOf (e.ms), h = half * std::clamp (std::fabs (e.amp) / scale, 0.08f, 1.0f);
            p.line (x, midY, x, midY + sign * h, 2.0f, p.c (col, 255));
            p.disc (x, midY + sign * h, 3.0f, p.c (col, e.amp < 0.0f ? 150 : 255));   // an echo of a negative feedback comes back inverted: a dimmer dot
        }
    }

    void drawFilter (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        freqGrid (p, plot);
        const float top = 24.0f, bottom = -36.0f;
        auto yOf = [&] (float db) { return static_cast<float> (plot.y) + (top - std::clamp (db, bottom, top)) / (top - bottom) * static_cast<float> (plot.h); };
        levelLine (p, plot, yOf (12.0f), "+12", false);
        levelLine (p, plot, yOf (0.0f), "0 dB", true);
        levelLine (p, plot, yOf (-24.0f), "-24", false);
        if (filter.db != nullptr && filter.n >= 2)
        {
            float rows[gpu::kMaxCurve];
            const int n = std::min (filter.n, static_cast<int> (gpu::kMaxCurve));
            for (int i = 0; i < n; ++i)
                rows[i] = yOf (filter.db[i]);
            curveLine (p, sb, plot, rows, n, T.flow[0], 0.8f, 34, static_cast<float> (plot.bottom()));
        }
        const float cx = xOfHz (filter.cutoffHz, plot);
        p.line (cx, static_cast<float> (plot.y), cx, static_cast<float> (plot.bottom()), 1.0f, p.c (T.flow[1], 200));
    }

    /** The transfer curve of the waveshaper over the whole plot (input -1 .. +1 across, output -1 .. +1 up): a grid every half, the scale on both axes, the identity as the reference, the curve with the drive and
        the mix, and where the signal is just now (the present peak level at the input and its mirror: the two ends of the swing) as a dot on the curve. */
    void drawDistortion (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        auto xOf = [&] (float v) { return distortionX (plot, v); };
        auto yOf = [&] (float v) { return distortionY (plot, v); };
        for (int k = -2; k <= 2; ++k)   // the grid: -1, -0.5, 0, +0.5, +1
        {
            const float v = 0.5f * static_cast<float> (k);
            const uint32_t gc = p.c (T.grid, k == 0 ? 255 : 150);
            p.line (xOf (v), static_cast<float> (plot.y), xOf (v), static_cast<float> (plot.bottom()), 1.0f, gc);
            p.line (static_cast<float> (plot.x), yOf (v), static_cast<float> (plot.right()), yOf (v), 1.0f, gc);
            const char* t = k == -2 ? "-1" : (k == 0 ? "0" : (k == 2 ? "+1" : (k < 0 ? "-.5" : "+.5")));
            p.textCentered ({ static_cast<int> (xOf (v)) - 24, plot.bottom() + 3, 48, 16 }, t, T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
            p.textRight ({ plot.x - 42, static_cast<int> (yOf (v)) - 8, 38, 16 }, t, T.fSmall + 1.0f, p.c (T.textFaint, 255), T.fMin);
        }
        p.textLeft ({ plot.x + 6, plot.y + 2, 60, 16 }, "OUT", T.fSmall + 1.0f, p.c (T.textDim, 255), T.fMin);
        p.textRight ({ plot.right() - 66, plot.bottom() - 18, 60, 16 }, "IN", T.fSmall + 1.0f, p.c (T.textDim, 255), T.fMin);
        // the identity (output = input) as a dashed, faint reference
        {
            const float x0 = xOf (-1.0f), y0 = yOf (-1.0f), x1 = xOf (1.0f), y1 = yOf (1.0f);
            const float len = std::sqrt ((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
            const float dash = 10.0f, gap = 8.0f;
            for (float at = 0.0f; at < len; at += dash + gap)
            {
                const float a = at / len, b = std::min (at + dash, len) / len;
                p.line (x0 + (x1 - x0) * a, y0 + (y1 - y0) * a, x0 + (x1 - x0) * b, y0 + (y1 - y0) * b, 1.0f, p.c (T.textFaint, 170));
            }
        }
        float rows[kPoints], diagonal[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const float x = -1.0f + 2.0f * static_cast<float> (i) / static_cast<float> (kPoints - 1);
            rows[i] = yOf (distortionOutput (x));
            diagonal[i] = yOf (x);
        }
        // the area between the curve and the identity: the difference shows even where the curve is nearly straight
        sb.band (diagonal, rows, kPoints, plot.x, plot.w, p.c (T.flow[0], 46));
        sb.curve (rows, kPoints, plot.x, plot.w);
        sb.stroke (1.6f, p.c (T.flow[0], 255));
    }

    /** Reverb tail visualization matching reverb-target-design.webp: ~28 vertical cyan decay bars sloping exponentially downward,
        shifted right by pre-delay, shaped by decay time, damping rolloff, room size density, and wet mix. */
    void drawReverb (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        const float sizeN = std::clamp (reverb.size, 0.0f, 1.0f);
        const float mixN = std::clamp (reverb.mix, 0.0f, 1.0f);
        const float preFrac = std::clamp (reverb.predelayMs / 600.0f, 0.0f, 0.34f);
        const float decayLog = std::clamp (std::log10 (std::max (reverb.decayMs, 20.0f) / 20.0f) / std::log10 (1500.0f), 0.0f, 1.0f);
        const float dampSteep = 1.0f + std::clamp (-reverb.dampDb / 6.0f, 0.0f, 1.0f) * 1.45f;
        const float tau = (0.14f + 0.92f * decayLog) / dampSteep;
        const int nBars = std::clamp (static_cast<int> (std::lround (20.0f + 14.0f * sizeN)), 18, 34);
        const int startX = plot.x + static_cast<int> (std::lround (preFrac * static_cast<float> (plot.w)));
        const int spanW = std::max (24, plot.right() - startX);
        const float step = static_cast<float> (spanW) / static_cast<float> (nBars);
        const float barW = std::max (2.0f, std::floor (step * 0.56f));
        const float baseY = static_cast<float> (plot.bottom());
        const float maxH = static_cast<float> (plot.h) * (0.28f + 0.68f * mixN);

        // Faint exponential envelope fill behind bars + optional soft backGlow pass (inside Cell).
        float envRows[64];
        const int envN = std::min (64, std::max (16, nBars * 2));
        for (int i = 0; i < envN; ++i)
        {
            const float u = static_cast<float> (i) / static_cast<float> (envN - 1);
            const float env = std::exp (-u / std::max (0.10f, tau));
            envRows[i] = baseY - maxH * env * 0.85f;
        }
        sb.curve (envRows, envN, startX, spanW);
        sb.fillGradient (baseY, static_cast<float> (plot.y), baseY, p.c (T.flow[0], 56), p.c (T.flow[0], 8));

        auto drawBars = [&] (int alphaBoost)
        {
            for (int i = 0; i < nBars; ++i)
            {
                const float u = static_cast<float> (i) / static_cast<float> (std::max (1, nBars - 1));
                const float ripple = 1.0f - 0.14f * static_cast<float> ((i * 7 + 1) % 3) * 0.5f;
                const float amp = std::exp (-u / std::max (0.10f, tau)) * ripple;
                const float h = std::max (2.0f, maxH * amp);
                const float bx = static_cast<float> (startX) + static_cast<float> (i) * step;
                const float topY = baseY - h;
                const int topA = std::min (255, static_cast<int> ((110.0f + 115.0f * amp) * (alphaBoost > 0 ? 1.0f : 0.85f)));
                const int botA = std::min (255, 210 + alphaBoost);
                sb.gradientRect (bx, topY, bx + barW, baseY, p.c (T.flow[0], topA), p.c (T.flow[0], botA));
            }
        };

        if (theme::D().glow && T.backGlow > 0.0f)
        {
            sb.glowBegin (2);
            drawBars (30);
            sb.glowEnd (std::clamp (T.backGlow, 0.2f, 0.8f), 1.4f, p.c (T.flow[0], 255), rect_.x, rect_.y, rect_.right(), rect_.bottom());
        }
        drawBars (0);
    }

    /** Multi-voice delay taps (upper half) and feedback filter passband (lower half). */
    void drawChorus (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        const int midY = plot.y + plot.h / 2;
        const Rect top { plot.x, plot.y, plot.w, std::max (20, midY - plot.y - 6) };
        const Rect bot { plot.x, midY + 4, plot.w, std::max (20, plot.bottom() - (midY + 4)) };
        p.line (static_cast<float> (plot.x), static_cast<float> (midY), static_cast<float> (plot.right()), static_cast<float> (midY), 1.0f, p.c (T.grid, 200));

        const int voices = std::clamp (chorus.voices, 1, 4);
        const float maxMs = 24.0f;
        const float depthMs = 0.5f + 4.5f * std::clamp (chorus.depth, 0.0f, 1.0f);
        const float tapH = static_cast<float> (top.h) * (0.35f + 0.58f * std::clamp (chorus.mix, 0.0f, 1.0f));
        for (int v = 0; v < voices; ++v)
        {
            const float norm = voices == 1 ? 0.0f : (static_cast<float> (v) / static_cast<float> (voices - 1) - 0.5f) * 2.0f;
            const float d1 = std::clamp (chorus.delay1Ms + norm * depthMs, 0.5f, maxMs);
            const float d2 = std::clamp (chorus.delay2Ms - norm * depthMs, 0.5f, maxMs);
            const float x1 = static_cast<float> (top.x) + (d1 / maxMs) * static_cast<float> (top.w - 6);
            const float x2 = static_cast<float> (top.x) + (d2 / maxMs) * static_cast<float> (top.w - 6);
            sb.gradientRect (x1, static_cast<float> (top.bottom()) - tapH, x1 + 4.0f, static_cast<float> (top.bottom()), p.c (T.flow[0], 220), p.c (T.flow[0], 90));
            sb.gradientRect (x2, static_cast<float> (top.bottom()) - tapH * 0.85f, x2 + 4.0f, static_cast<float> (top.bottom()), p.c (T.flow[2], 210), p.c (T.flow[2], 80));
        }

        const float centerLog = std::clamp (std::log10 (std::max (chorus.cutoffHz, 20.0f) / 20.0f) / 3.0f, 0.0f, 1.0f);
        const float bw = 0.08f + 0.34f * std::clamp (chorus.spread, 0.0f, 1.0f);
        float rows[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const float u = static_cast<float> (i) / static_cast<float> (kPoints - 1);
            const float dist = std::fabs (u - centerLog) / bw;
            const float amp = 1.0f / (1.0f + dist * dist * dist * dist);
            rows[i] = static_cast<float> (bot.bottom()) - amp * static_cast<float> (bot.h - 4);
        }
        curveLine (p, sb, bot, rows, kPoints, T.flow[0], 1.2f, 48, static_cast<float> (bot.bottom()));
    }

    /** Comb magnitude response across log frequency driven by center, depth, feedback, phase offset, and mix. */
    void drawFlanger (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        freqGrid (p, plot);
        const float baseY = static_cast<float> (plot.bottom());
        levelLine (p, plot, static_cast<float> (plot.y) + static_cast<float> (plot.h) * 0.5f, "0 dB", true);
        const float fb = std::clamp (flanger.feedback, -0.98f, 0.98f);
        const float mixN = std::clamp (flanger.mix, 0.0f, 1.0f);
        const float tauL = 1.0f / std::max (20.0f, flanger.centerHz * (1.0f + 0.25f * std::clamp (flanger.depth, 0.0f, 1.0f)));
        const float phaseShift = std::cos (flanger.phaseDeg * kPi / 180.0f);
        const float tauR = tauL * (1.0f + 0.14f * std::clamp (flanger.depth, 0.0f, 1.0f) * phaseShift);
        float rowsL[kPoints], rowsR[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, static_cast<float> (i) / static_cast<float> (kPoints - 1));
            auto mag = [&] (float tau)
            {
                const float w = 2.0f * kPi * f * tau;
                const float re = 1.0f + fb * std::cos (w), im = -fb * std::sin (w);
                const float dryWet = (1.0f - mixN) + mixN * std::sqrt (re * re + im * im) * 0.5f;
                return std::clamp (dryWet, 0.05f, 1.25f) / 1.25f;
            };
            rowsL[i] = baseY - mag (tauL) * static_cast<float> (plot.h - 4);
            rowsR[i] = baseY - mag (tauR) * static_cast<float> (plot.h - 4);
        }
        curveLine (p, sb, plot, rowsR, kPoints, T.flow[2], 0.9f, 0, baseY);
        curveLine (p, sb, plot, rowsL, kPoints, T.flow[0], 1.3f, 44, baseY);
    }

    /** Multi-notch allpass response driven by center, depth, depth2, blend, feedback, phase offset, and mix. */
    void drawPhaser (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        freqGrid (p, plot);
        const float baseY = static_cast<float> (plot.bottom());
        levelLine (p, plot, static_cast<float> (plot.y) + static_cast<float> (plot.h) * 0.5f, "0 dB", true);
        const float centerLog = std::clamp (std::log10 (std::max (phaser.centerHz, 20.0f) / 20.0f) / 3.0f, 0.05f, 0.95f);
        const float span = 0.06f + 0.24f * std::clamp (phaser.depthSt / 48.0f, 0.0f, 1.0f);
        const float shift2 = (phaser.depth2St / 48.0f) * 0.14f;
        const float notchQ = 18.0f + 36.0f * std::clamp (phaser.feedback, 0.0f, 1.0f);
        const float depthScale = (0.35f + 0.65f * std::clamp (phaser.blend, 0.0f, 1.0f)) * std::clamp (phaser.mix, 0.0f, 1.0f);
        const float stereoOffset = 0.03f * std::sin (phaser.phaseDeg * kPi / 180.0f);
        float rowsL[kPoints], rowsR[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const float u = static_cast<float> (i) / static_cast<float> (kPoints - 1);
            auto resp = [&] (float cShift)
            {
                float dip = 0.0f;
                for (int n = 0; n < 4; ++n)
                {
                    const float nf = centerLog + cShift + (static_cast<float> (n) - 1.5f) * (span * 0.5f) + (n >= 2 ? shift2 : 0.0f);
                    const float d = (u - nf) * notchQ;
                    dip = std::max (dip, std::exp (-d * d));
                }
                const float level = std::clamp (0.85f - 0.72f * depthScale * dip, 0.06f, 0.95f);
                return baseY - level * static_cast<float> (plot.h - 4);
            };
            rowsL[i] = resp (0.0f);
            rowsR[i] = resp (stereoOffset);
        }
        curveLine (p, sb, plot, rowsR, kPoints, T.flow[2], 0.9f, 0, baseY);
        curveLine (p, sb, plot, rowsL, kPoints, T.flow[0], 1.3f, 44, baseY);
    }

    /** Unison voice detune fan (upper) and Dimension stereo width bars (lower). */
    void drawHyperDim (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        const int midY = plot.y + static_cast<int> (static_cast<float> (plot.h) * 0.60f);
        p.line (static_cast<float> (plot.x), static_cast<float> (midY), static_cast<float> (plot.right()), static_cast<float> (midY), 1.0f, p.c (T.grid, 200));

        const float cx = static_cast<float> (plot.x) + static_cast<float> (plot.w) * 0.5f;
        const int voices = std::clamp (hyperDim.unison + 1, 1, 8);
        const float spread = 0.08f + 0.85f * std::clamp (hyperDim.detune, 0.0f, 1.0f);
        const float halfW = static_cast<float> (plot.w) * 0.44f * spread;
        const float topY = static_cast<float> (plot.y + 8);
        const float h = static_cast<float> (midY - plot.y - 14) * (0.35f + 0.65f * std::clamp (hyperDim.hyperMix, 0.0f, 1.0f));
        for (int v = 0; v < voices; ++v)
        {
            const float norm = voices == 1 ? 0.0f : (static_cast<float> (v) / static_cast<float> (voices - 1) - 0.5f) * 2.0f;
            const float x = cx + norm * halfW;
            const float vh = h * (1.0f - 0.25f * std::fabs (norm));
            const uint32_t col = v == voices / 2 ? T.flow[0] : T.flow[1];
            sb.gradientRect (x - 2.0f, static_cast<float> (midY) - vh, x + 2.0f, static_cast<float> (midY), p.c (col, 230), p.c (col, 90));
            p.disc (x, std::max (topY, static_cast<float> (midY) - vh), 2.5f, p.c (col, 255));
        }

        const Rect dimR { plot.x, midY + 10, plot.w, std::max (20, plot.bottom() - (midY + 10)) };
        const float dimSpan = static_cast<float> (dimR.w) * 0.45f * (0.15f + 0.85f * std::clamp (hyperDim.dimSize, 0.0f, 1.0f));
        const int dimAlpha = static_cast<int> (70.0f + 175.0f * std::clamp (hyperDim.dimMix, 0.0f, 1.0f));
        const float barY = static_cast<float> (dimR.y + dimR.h / 2);
        for (int s = 0; s < 3; ++s)
        {
            const float f = static_cast<float> (s + 1) / 3.0f;
            const float bh = static_cast<float> (dimR.h) * (0.28f - 0.06f * static_cast<float> (s));
            const float lx = cx - dimSpan * f, rx = cx + dimSpan * f;
            p.line (lx, barY - bh, lx, barY + bh, 3.0f, p.c (T.flow[2], dimAlpha));
            p.line (rx, barY - bh, rx, barY + bh, 3.0f, p.c (T.flow[3], dimAlpha));
        }
        p.line (cx - dimSpan, barY, cx + dimSpan, barY, 1.5f, p.c (T.flow[2], dimAlpha));
    }

    /** HPF/LPF passband + Mono Bass zone (upper) and stereo width/pan vector bar (lower). */
    void drawUtility (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        const int splitY = plot.y + static_cast<int> (static_cast<float> (plot.h) * 0.68f);
        const Rect eqR { plot.x, plot.y, plot.w, std::max (24, splitY - plot.y - 6) };
        freqGrid (p, eqR);
        const float baseY = static_cast<float> (eqR.bottom());
        levelLine (p, eqR, static_cast<float> (eqR.y) + static_cast<float> (eqR.h) * 0.35f, "0 dB", true);

        if (utility.monoBass)
        {
            const float mx = xOfHz (std::clamp (utility.monoFreqHz, 20.0f, 500.0f), eqR);
            sb.gradientRect (static_cast<float> (eqR.x), static_cast<float> (eqR.y), mx, baseY, p.c (T.flow[1], 45), p.c (T.flow[1], 16));
            p.line (mx, static_cast<float> (eqR.y), mx, baseY, 1.5f, p.c (T.flow[1], 210));
        }
        float rows[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const float f = 20.0f * std::pow (1000.0f, static_cast<float> (i) / static_cast<float> (kPoints - 1));
            const float hp = utility.hpfHz > 22.0f ? 1.0f / std::sqrt (1.0f + std::pow (utility.hpfHz / f, 4.0f)) : 1.0f;
            const float lp = utility.lpfHz < 19500.0f ? 1.0f / std::sqrt (1.0f + std::pow (f / utility.lpfHz, 4.0f)) : 1.0f;
            const float mag = (1.0f - utility.mix) + utility.mix * hp * lp;
            rows[i] = baseY - std::clamp (mag, 0.04f, 1.0f) * static_cast<float> (eqR.h) * 0.65f;
        }
        curveLine (p, sb, eqR, rows, kPoints, T.flow[0], 1.2f, 40, baseY);

        const int barY = splitY + 18 + std::max (0, (plot.bottom() - (splitY + 18)) / 2);
        const float panX = static_cast<float> (plot.x) + (0.5f + 0.35f * std::clamp (utility.pan, -1.0f, 1.0f)) * static_cast<float> (plot.w);
        const float halfSpan = static_cast<float> (plot.w) * 0.24f * std::clamp (utility.width, 0.0f, 2.0f);
        p.line (static_cast<float> (plot.x), static_cast<float> (barY), static_cast<float> (plot.right()), static_cast<float> (barY), 1.5f, p.c (T.grid, 220));
        p.line (std::max (static_cast<float> (plot.x), panX - halfSpan), static_cast<float> (barY),
                std::min (static_cast<float> (plot.right()), panX + halfSpan), static_cast<float> (barY), 4.0f, p.c (T.flow[0], 235));
        p.disc (panX, static_cast<float> (barY), 4.5f, p.c (utility.polL || utility.polR ? T.negative : T.flow[3], 255));
    }

    /** Spectral harmonic shift lines driven by shift, range, dir, balance, feedback, and mix. */
    void drawBode (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        const float baseY = static_cast<float> (plot.bottom() - 8);
        const float maxH = static_cast<float> (plot.h - 24);
        p.line (static_cast<float> (plot.x), baseY, static_cast<float> (plot.right()), baseY, 1.0f, p.c (T.grid, 220));

        const float shiftPx = (bode.shift * std::clamp (bode.rangeHz / 5000.0f, 0.05f, 1.0f)) * bode.dir * static_cast<float> (plot.w) * 0.28f;
        const float upperW = std::clamp (0.5f + 0.5f * bode.balance, 0.1f, 1.0f);
        const float lowerW = std::clamp (0.5f - 0.5f * bode.balance, 0.1f, 1.0f);
        const float mixN = std::clamp (bode.mix, 0.0f, 1.0f);
        static constexpr int kHarmonics = 9;
        for (int h = 1; h <= kHarmonics; ++h)
        {
            const float x0 = static_cast<float> (plot.x) + (static_cast<float> (h) / static_cast<float> (kHarmonics + 1)) * static_cast<float> (plot.w);
            const float amp = 1.0f / std::pow (static_cast<float> (h), 0.55f);
            p.line (x0, baseY, x0, baseY - maxH * amp * 0.65f, 1.5f, p.c (T.textFaint, 130));

            const float xu = std::clamp (x0 + shiftPx, static_cast<float> (plot.x + 4), static_cast<float> (plot.right() - 4));
            const float xl = std::clamp (x0 - shiftPx * 0.7f, static_cast<float> (plot.x + 4), static_cast<float> (plot.right() - 4));
            const float hu = maxH * amp * upperW * (0.3f + 0.7f * mixN);
            const float hl = maxH * amp * lowerW * (0.3f + 0.7f * mixN);
            sb.gradientRect (xu - 2.0f, baseY - hu, xu + 2.0f, baseY, p.c (T.flow[0], 235), p.c (T.flow[0], 90));
            sb.gradientRect (xl - 1.5f, baseY - hl, xl + 1.5f, baseY, p.c (T.flow[2], 190), p.c (T.flow[2], 70));
            if (bode.feedback > 0.05f)
            {
                const float xf = std::clamp (xu + shiftPx * 0.65f, static_cast<float> (plot.x + 4), static_cast<float> (plot.right() - 4));
                p.line (xf, baseY, xf, baseY - hu * std::clamp (bode.feedback, 0.0f, 0.9f), 1.5f, p.c (T.flow[1], 160));
            }
        }
    }

    /** IR envelope curve shaped by predelay, attack, decay, size, tone, damp, and mix. */
    void drawConvolve (Pen& p, gpu::SceneBuilder& sb, const Rect& plot) const
    {
        const theme::Look& T = theme::L();
        const float baseY = static_cast<float> (plot.bottom() - 8);
        p.line (static_cast<float> (plot.x), baseY, static_cast<float> (plot.right()), baseY, 1.0f, p.c (T.grid, 220));

        const float preFrac = std::clamp (convolve.predelayMs / 1000.0f, 0.0f, 0.30f);
        const float atkFrac = std::clamp (convolve.attackMs / 2500.0f, 0.02f, 0.40f);
        const float lenScale = std::clamp ((0.30f + 0.70f * convolve.size) * (0.25f + 0.75f * convolve.decay), 0.15f, 1.0f);
        const float dampSlope = 1.0f + std::clamp (convolve.damp, 0.0f, 1.0f) * 1.4f - std::clamp (convolve.tone, -1.0f, 1.0f) * 0.3f;
        const float maxH = static_cast<float> (plot.h - 18) * (0.28f + 0.70f * std::clamp (convolve.mix, 0.0f, 1.0f));
        float rows[kPoints];
        for (int i = 0; i < kPoints; ++i)
        {
            const float u = static_cast<float> (i) / static_cast<float> (kPoints - 1);
            float env = 0.0f;
            if (u >= preFrac)
            {
                const float t = (u - preFrac) / std::max (0.10f, lenScale);
                const float atk = std::clamp ((u - preFrac) / atkFrac, 0.0f, 1.0f);
                env = atk * std::exp (-t * 3.2f * std::max (0.4f, dampSlope));
            }
            rows[i] = baseY - maxH * std::clamp (env, 0.0f, 1.0f);
        }
        curveLine (p, sb, plot, rows, kPoints, T.flow[0], 1.3f, 52, baseY);
        for (int b = 0; b < 18; ++b)
        {
            const int idx = std::min (kPoints - 1, b * (kPoints / 18));
            const float x = static_cast<float> (plot.x) + (static_cast<float> (idx) / static_cast<float> (kPoints - 1)) * static_cast<float> (plot.w);
            p.line (x, baseY, x, rows[idx], 1.5f, p.c (T.flow[1], 140));
        }
    }
};

}} // namespace synthyboy_mpc::ui
