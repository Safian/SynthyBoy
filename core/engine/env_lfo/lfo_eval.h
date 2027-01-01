// SynthyBoy - engine: the value of an LFO shape at a cycle position, exactly as the voice reads it (shared by Voice::lfoValue and the LFO display).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../dsp/util.h"
#include "../matrix/mod_matrix.h"
#include "../voice/voice_content.h"
#include "lfo.h"
#include "synthyboy/env_curve.h"
#include "synthyboy/shapes/shape.h"

namespace synthyboy
{
namespace synth
{
/** The value of a source for a modulated point: every source counts from 0 to 1, an LFO too (m-1281). */
inline float lfoPointSourceValue (const float* src, int choice) noexcept
{
    return src[std::clamp (choice, 0, kNumSourceIds - 1)];
}

/** How far a point with a source moves. */
inline float lfoPointShift (const float* src, const PointMod& m) noexcept
{
    if (m.aux != 0)
        return m.offset + m.amount * lfoPointSourceValue (src, m.aux) * (lfoPointSourceValue (src, m.source) - m.center);
    return m.amount * lfoPointSourceValue (src, m.source) + m.offset;
}

/** A path shape at u (0 .. 1): every segment in the same time, a bent one along a circular arc; the corners that follow a source move by amount * source + offset. */
inline float evaluatePath (const CompiledShape& cs, const float* src, float u) noexcept
{
    const int segments = cs.pathClosed ? cs.num : cs.num - 1;
    if (segments < 1)
        return 0.0f;
    const float at = clamp01 (u) * static_cast<float> (segments);
    const int k = std::min (static_cast<int> (at), segments - 1);
    const float t = at - static_cast<float> (k);
    const CompiledPoint& a = cs.points[static_cast<size_t> (k)];
    const CompiledPoint& b = cs.points[static_cast<size_t> ((k + 1) % cs.num)];
    const auto moved = [src] (float v, const PointMod& m) noexcept { return src != nullptr && m.source != 0 ? clamp01 (v + lfoPointShift (src, m)) : v; };
    const float x0 = moved (a.point.x, a.x), y0 = moved (a.point.y, a.y), x1 = moved (b.point.x, b.x), y1 = moved (b.point.y, b.y);
    const float bend = moved (a.point.curve, a.curve);
    const float dx = x1 - x0, dy = y1 - y0;
    if (std::fabs (bend - 0.5f) <= 1.0e-4f)
        return cs.pathY ? y0 + dy * t : x0 + dx * t;
    const float angle = kPif * (2.0f * bend - 1.0f);
    const float sinHalf = std::sin (0.5f * angle), cosHalf = std::cos (0.5f * angle);
    const float phi = angle * (t - 0.5f);
    const float along = 0.5f * std::sin (phi) / sinHalf, across = 0.5f * (std::cos (phi) - cosHalf) / sinHalf;
    return clamp01 (cs.pathY ? 0.5f * (y0 + y1) + dy * along + dx * across : 0.5f * (x0 + x1) + dx * along - dy * across);
}

/** The custom shape `cs` at u (0 .. 1). `src` holds the source values by source id (the voice's array: 0 .. 1, the LFOs as 0.5 + 0.5 value); a shape without point
    modulation ignores it. `scratch` is the working copy of the points. The points that follow a source move by amount * source + offset (y clamped to 0 .. 1, x between the
    neighbours, the end points keep x; the curve on the scale of its knob, 0 .. 1). */
inline float evaluateCustomShape (const CompiledShape& cs, const float* src, shapes::ShapeData& scratch, float u) noexcept
{
    if (cs.path)
        return evaluatePath (cs, src, u);
    if (!cs.anyMod || src == nullptr)
        return cs.fixed.evaluate (u);
    scratch.numPoints = static_cast<size_t> (cs.num);
    for (int i = 0; i < cs.num; ++i)
    {
        const CompiledPoint& p = cs.points[static_cast<size_t> (i)];
        shapes::Point q = p.point;
        if (p.y.source != 0)
            q.y = clamp01 (q.y + lfoPointShift (src, p.y));
        if (p.x.source != 0 && i > 0 && i + 1 < cs.num)
            q.x = std::clamp (q.x + lfoPointShift (src, p.x), scratch.points[static_cast<size_t> (i - 1)].x, cs.points[static_cast<size_t> (i + 1)].point.x);
        if (p.curve.source != 0)
            q.curve = segmentBendOfKnob (knobOfSegmentBend (q.curve) + lfoPointShift (src, p.curve));
        scratch.points[static_cast<size_t> (i)] = q;
    }
    return scratch.evaluate (u);
}

/** Convert a transport position into the abscissa of the authored shape. */
inline float lfoShapePhase (float u, float swing, int dir) noexcept
{
    u = lfoSwing (u, swing);
    if (dir == 1)
        u = 1.0f - u;
    else if (dir == 2)
        u = 1.0f - std::fabs (2.0f * u - 1.0f);
    return u;
}

inline float lfoEnvelopeHoldPosition (float position, int syncType, const CompiledShape* custom) noexcept
{
    return syncType == 2 && position >= 1.0f && custom != nullptr ? custom->envelopeEndPhase : position;
}

/** First point's y value of a compiled custom shape (before any vertical dx == 0 jump at u = 0). */
inline float evaluateCustomStartY (const CompiledShape& cs, const float* src) noexcept
{
    if (cs.path)
        return evaluatePath (cs, src, 0.0f);
    if (!cs.anyMod || src == nullptr)
        return cs.fixed.numPoints > 0 ? clamp01 (cs.fixed.points[0].y) : 0.0f;
    if (cs.num <= 0)
        return 0.0f;
    const CompiledPoint& p = cs.points[0];
    float y = p.point.y;
    if (p.y.source != 0)
        y += lfoPointShift (src, p.y);
    return clamp01 (y);
}

/** The shape of an LFO at the position u (0 .. 1 after the wrap) as lane value 0 .. 1: swing, direction (0 forward, 1 backward, 2 ping-pong), then the built-in shape or
    the custom one. `wrap` wraps u into the cycle (the free types), otherwise it is clamped to 0 .. 1 (the envelope types). */
inline float lfoShapeAt (int shape, float u, bool wrap, float swing, int dir, const CompiledShape* custom, const float* src, shapes::ShapeData& scratch, uint32_t seed) noexcept
{
    if (wrap)
        u -= ffloor (u);
    else
        u = clamp01 (u);
    u = lfoShapePhase (u, swing, dir);
    if (custom != nullptr)
        return clamp01 (evaluateCustomShape (*custom, src, scratch, u));
    return 0.5f + 0.5f * lfoShape (shape, u, seed);
}
} // namespace synth
} // namespace synthyboy
