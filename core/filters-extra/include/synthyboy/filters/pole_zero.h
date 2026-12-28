// SynthyBoy - core/filters-extra: the drawn poles and zeros of the PZ SVF filter and the sections they make.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// A drawing has four graphs, the corners A (0, 0), B (1, 0), C (0, 1) and D (1, 1) of the X / Y pad. A graph has eight sections in series and a gain; a section is a pole pair with a zero
// pair of a kind. Between the corners the radius and the cosine of the angle of the poles, the numerators and the gains are weighted, not the frequencies.
// The laws are in docs/dsp-knowledge/filters.md.
#pragma once

#include <cstdint>

namespace synthyboy::filters
{
enum class PoleZeroKind { highPass = 0, lowPass, off, allPass, bandCut, notch, softNotch, zeros, count };

struct PoleZeroSection
{
    PoleZeroKind kind = PoleZeroKind::off;
    float poleFreq = 0.5f, poleReso = 0.5f, zeroFreq = 0.5f, zeroReso = 0.5f;   // 0 .. 1; 0.5 = the cutoff of the filter and its resonance at 50 %
};

struct PoleZeroGraph
{
    static constexpr int kSections = 8;
    PoleZeroSection section[kSections];
    float gain = 0.5f;   // 0 .. 1, 0.5 = 0 dB
};

struct PoleZeroGraphs
{
    static constexpr int kGraphs = 4;
    PoleZeroGraph graph[kGraphs];
    uint64_t serial = 0;   // tells one drawing from another; 0 = none

    /** Gives the drawing a serial number of its own (after every change). */
    void stamp() noexcept;
};

/** The section as a state variable filter: k = 1 / Q, g = tan (pi f / rate), and the shares of the high, band and low pass in its output. */
struct PoleZeroCoefs
{
    double g = 1.0, k = 2.0, high = 1.0, band = 2.0, low = 1.0;
};

/** The corners of the pad at (x, y), 0 .. 1. */
void poleZeroWeights (float x, float y, float (&weight)[PoleZeroGraphs::kGraphs]) noexcept;
/** The gain of the drawing in front of the output. */
float poleZeroGain (const PoleZeroGraphs& graphs, const float (&weight)[PoleZeroGraphs::kGraphs]) noexcept;
/** Section `index` at the cutoff knob and the resonance knob (0 .. 1) for the rate the sections run at. */
PoleZeroCoefs poleZeroSection (const PoleZeroGraphs& graphs, int index, const float (&weight)[PoleZeroGraphs::kGraphs], double cutoffKnob, double resonance, double rate) noexcept;
/** The response of the whole drawing (gain, not dB) at `hz`; for the displays. */
float poleZeroMagnitude (const PoleZeroGraphs& graphs, float x, float y, float cutoffKnob, float resonance, double rate, float hz) noexcept;
/** The frequency of a pole or a zero at `position` (0 .. 1) for the cutoff knob, in Hz. */
double poleZeroHz (double position, double cutoffKnob) noexcept;
} // namespace synthyboy::filters
