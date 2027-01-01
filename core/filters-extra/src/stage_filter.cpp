// SynthyBoy - core/filters-extra: the filters built from state variable, one pole and ladder stages at the double rate (stage_filter.h).
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "synthyboy/filters/stage_filter.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "filter_lanes.h"
#include "half_band.h"

namespace synthyboy::filters
{
namespace
{
// what runs after the saturation
enum Shape
{
    sSvf, sSvfSvf, sSvfLow, sSvfHigh, sLow, sHigh, sLowHigh, sLadder,
    // these take their frequency coefficients from followCutoff ()
    sPair,     // low pass and high pass side by side (Band Reject)
    sSplit,    // low pass, nothing or high pass over the cutoff range (DJ Mixer)
    sBass,     // the inverted low pass beside the input (Add Bass)
    sFour,     // four trapezoidal one pole stages with a delay free feedback, one step per sample
    sFourFine, // the same with two steps per sample
    sFourTanh, // the same with a saturation of its output, in front of the drive
    sDirt,     // the ladder of sFour with a saturation at the output of every stage
    sTpt,      // a trapezoidal state variable stage
    sTptHigh   // the same behind a high pass at 30 Hz
};

/** The linear shapes have no saturation at their input. */
constexpr bool saturates (int s) noexcept { return s < sFourFine && s != sSplit; }
/** The dry part of the mix leaves the drive out. */
constexpr bool dryBeside (int s) noexcept { return s >= sFour || s == sSplit; }

struct Weights { float l, b, h; };
constexpr Weights kL { 1, 0, 0 }, kB { 0, 1, 0 }, kH { 0, 0, 1 }, kN { 1, 0, 1 }, kP { 1, 1, 1 };

struct Plan
{
    int shape = -1;
    Weights first = kL, second = kL;
    bool resonanceGain = false;   // output gain (1 + 4 r var) / (1 + 4 r)
    bool secondAtVar = false;     // the second stage stands at the frequency of Var, else at the cutoff with the damping 1 + k^2 / 4
    int morph = -1;               // 0 LBH, 1 LPH, 2 LNH, 3 BPN (two stages: the 24 dB types)
    int tap = 1;
    bool eq = false;              // the input plus the stage times an amount from Var
};

Plan planOf (int type) noexcept
{
    using FT = FilterType;
    Plan p;
    auto one = [&] (Weights w, bool gain) { p.shape = sSvf; p.first = w; p.resonanceGain = gain; };
    auto two = [&] (Weights w, bool gain) { p.shape = sSvfSvf; p.first = p.second = w; p.resonanceGain = gain; };
    auto multi = [&] (Weights a, Weights b) { p.shape = sSvfSvf; p.first = a; p.second = b; p.secondAtVar = true; };
    auto morph = [&] (int m) { p.shape = sSvf; p.morph = m; };
    switch (static_cast<FT> (type))
    {
        case FT::MGLow6: p.shape = sLadder; p.tap = 1; break;
        case FT::MGLow12: p.shape = sLadder; p.tap = 2; break;
        case FT::MGLow18: p.shape = sLadder; p.tap = 3; break;
        case FT::MGLow24: p.shape = sLadder; p.tap = 4; break;
        case FT::Low6: p.shape = sLow; break;
        case FT::High6: p.shape = sHigh; break;
        case FT::Low12: one (kL, true); break;
        case FT::High12: one (kH, true); break;
        case FT::Band12: one (kB, true); break;
        case FT::Peak12: one (kP, true); break;
        case FT::Notch12: one (kN, false); break;
        case FT::Low18: one (kL, true); p.shape = sSvfLow; break;
        case FT::High18: one (kH, true); p.shape = sSvfHigh; break;
        case FT::Low24: two (kL, true); break;
        case FT::High24: two (kH, true); break;
        case FT::Band24: two (kB, true); break;
        case FT::Peak24: two (kP, true); break;
        case FT::Notch24: two (kN, false); break;
        case FT::LH: multi (kL, kH); break;
        case FT::LB: multi (kL, kB); break;
        case FT::LP: multi (kL, kP); break;
        case FT::LN: multi (kL, kN); break;
        case FT::HB: multi (kH, kB); break;
        case FT::HP: multi (kH, kP); break;
        case FT::HN: multi (kH, kN); break;
        case FT::BP: multi (kB, kP); break;
        case FT::BN: multi (kB, kN); break;
        case FT::PP: multi (kP, kP); break;
        case FT::PN: multi (kP, kN); break;
        case FT::NN: multi (kN, kN); break;
        case FT::LBH: morph (0); break;
        case FT::LPH: morph (1); break;
        case FT::LNH: morph (2); break;
        case FT::BPN: morph (3); break;
        case FT::LH6: p.shape = sLowHigh; p.secondAtVar = true; break;
        case FT::LBH24: morph (0); p.shape = sSvfSvf; break;
        case FT::LPH24: morph (1); p.shape = sSvfSvf; break;
        case FT::LNH24: morph (2); p.shape = sSvfSvf; break;
        case FT::BPN24: morph (3); p.shape = sSvfSvf; break;
        case FT::LowEQ6: p.shape = sLow; p.eq = true; break;
        case FT::HighEQ6: p.shape = sHigh; p.eq = true; break;
        case FT::LowEQ12: one (kL, false); p.eq = true; break;
        case FT::BandEQ6: case FT::BandEQ12: one (kB, false); p.eq = true; break;
        case FT::HighEQ12: one (kH, false); p.eq = true; break;
        case FT::Bandreject: p.shape = sPair; break;
        case FT::DJMixerXfer: p.shape = sSplit; break;
        case FT::AddBass: p.shape = sBass; break;
        case FT::GermanLP: p.shape = sFour; break;
        case FT::MGLadder: case FT::EMSLadder: p.shape = sFourFine; break;
        case FT::AcidLadder: p.shape = sFourTanh; break;
        case FT::MGDirty: p.shape = sDirt; break;
        case FT::ExpMM: case FT::ExpBPF: p.shape = sTpt; break;
        case FT::NewWsp: p.shape = sTptHigh; break;
        default: break;
    }
    return p;
}

Weights morphWeights (int m, float v) noexcept
{
    const float up = std::min (1.0f, 2.0f * v), down = std::min (1.0f, 2.0f - 2.0f * v), mid = 1.0f - std::fabs (2.0f * v - 1.0f);
    switch (m)
    {
        case 0: return { std::max (0.0f, 1.0f - 2.0f * v), mid, std::max (0.0f, 2.0f * v - 1.0f) };
        case 1: return { down, mid, up };
        case 2: return { down, 0.0f, up };
        default: return { up, down, up };
    }
}

/** The second stage of a 24 dB type has the weights of the first, except the high output of LPH, which falls to -1 over the upper half of Var. */
Weights secondMorphWeights (int m, float v) noexcept
{
    Weights w = morphWeights (m, v);
    if (m == 1 && v > 0.5f)
        w.h = 3.0f - 4.0f * v;
    return w;
}

/** The four stages of a ladder: their frequencies over the cutoff, the feedback at full resonance and the gain at DC. */
struct FourPole
{
    float ratio[4];
    float feedback, gain;
};
constexpr FourPole kMg { { 1.0091f, 1.0091f, 1.0091f, 1.0091f }, 3.968f, 0.8f };
constexpr FourPole kEms { { 0.0522f, 0.7850f, 2.1530f, 3.5777f }, 35.61f, 1.122f };
constexpr FourPole kAcid { { 0.10906f, 0.86302f, 2.08292f, 2.64717f }, 16.895f, -0.9467f };
constexpr FourPole kGerman { { 1.0186f, 1.0186f, 1.0186f, 1.0186f }, 40.0f / 9.0f, 1.0f };

/** The soft limit of the output of the Acid ladder, in front of its drive. */
constexpr float kAcidLimit = 0.9f;
/** The hard cut of the Acid ladder behind its drive, in units of the signal (measured: the same at every drive, volume, resonance and cutoff). */
constexpr float kAcidCeiling = 3.31f;
/** One over the T of the tanh in the stages of the German ladder, in units of the common cubic (measured: T^2 = 0.4, as in the Dirty ladder). */
constexpr float kLadderPerUnit = 1.5811388f;

/** The strength of the three taps behind the two step ladders: kTaps minus kTapsFall times the cutoff (the angle per tick); at the rate of the host the MG and the Acid ladder lose less. */
constexpr float kTaps = 0.95f, kTapsFall = 1.25f, kTapsFallMg = 0.8f, kTapsFallAcid = 1.0f;

constexpr FourPole kDirty { { 1.0f, 1.0f, 1.0f, 1.0f }, 7.765f, 0.9f };

const FourPole& fourPoleOf (int type) noexcept
{
    switch (static_cast<FilterType> (type))
    {
        case FilterType::MGLadder: return kMg;
        case FilterType::EMSLadder: return kEms;
        case FilterType::AcidLadder: return kAcid;
        case FilterType::MGDirty: return kDirty;
        default: return kGerman;
    }
}

/** tan x for 0 .. 1.45. */
float tanOf (float x) noexcept
{
    const float x2 = x * x;
    return x * (945.0f - x2 * (105.0f - x2)) / (945.0f - x2 * (420.0f - 15.0f * x2));
}

/** The damping of the Exp and Wsp types over the resonance, without the part that grows with the cutoff. */
float expDamping (float r) noexcept
{
    static constexpr float k[11] = { 3.032f, 2.402f, 1.953f, 1.610f, 1.334f, 1.098f, 0.888f, 0.688f, 0.486f, 0.265f, 0.0f };
    const float x = r * 10.0f;
    const int i = std::min (static_cast<int> (x), 9);
    const float f = x - static_cast<float> (i);
    // between 0 and 10 % the curve bends too much for a straight line
    return k[i] + (k[i + 1] - k[i]) * f - (i == 0 ? 0.12f * f * (1.0f - f) : 0.0f);
}

/** The Exp and Wsp types cut their driven input hard. One over the level of the cut, in units of the measured output: the same for every cutoff in the Exp types; in the Wsp it falls with the cutoff
    (in steps of 1/20 of the cutoff range; from 0.4 down the line of the measured part goes on). Neither the resonance, Var nor Drive moves it. */
constexpr float kCutUnit = 5.49f;   // a level in front of the filter over the same level in the measured output
constexpr float kWspBend1 = 1.40f / kCutUnit, kWspBend2 = 1.64f / kCutUnit;   // the tanh in front of the first and the second integrator of the Wsp
// the Wsp is not symmetric (even harmonics): the squares and products of its high h, band b and low l pass that its summing point and its two integrators read on top, in units of the measured output
constexpr float kWspHighHigh = 0.129f / kCutUnit, kWspHighBand = 0.068f / kCutUnit, kWspFirst = 0.064f / kCutUnit, kWspSecond = 0.041f / kCutUnit, kWspLowLow = 0.004f / kCutUnit;
constexpr float kExpCut = 1.0f / (0.302f * kCutUnit);
float wspCut (float position) noexcept
{
    static constexpr float k[21] = { 0.588f, 0.674f, 0.773f, 0.886f, 1.016f, 1.166f, 1.337f, 1.533f, 1.758f, 2.016f, 2.309f, 2.648f, 3.041f, 3.487f, 3.968f, 4.464f, 4.921f, 5.285f, 5.482f, 5.525f, 5.525f };
    const float x = std::max (0.0f, position) * 20.0f;
    const int i = std::min (static_cast<int> (x), 19);
    return (k[i] + (k[i + 1] - k[i]) * std::min (x - static_cast<float> (i), 1.0f)) * (1.0f / kCutUnit);
}

/** The Add Bass folds what its low pass gets: x P (x^2), x the output of the common cubic (at most 2 / 3). A fit to the measured curve (at most 1.2 %): 0.248 at 0.40, 0.18 at 0.64. */
constexpr float kBassFold[5] = { 1.003f, -2.934f, 4.021f, -5.166f, 5.078f };

/** The largest damping a state variable stage of this step bears. */
float dampingAt (float k, float g) noexcept { return std::min (k, 2.0f / g - 0.5f * g); }

template <class V, class L> V load (const L& a) noexcept { return V::set (a.v[0], a.v[1]); }
template <class V, class L> void store (L& a, V x) noexcept { a.v[0] = x.get (0); a.v[1] = x.get (1); }
} // namespace

bool StageFilter::covers (int type) noexcept { return planOf (type).shape >= 0; }

void StageFilter::prepare (double sampleRate, bool doubleRate) noexcept
{
    doubled_ = doubleRate && sampleRate < 64000.0;
    stepScale_ = static_cast<float> (3.14159265358979323846 / (sampleRate * (doubled_ ? 4.0 : 2.0)));
    type_ = -1;
    reset();
}

void StageFilter::reset() noexcept
{
    st_ = State {};
    hb_ = HalfBand {};
    snap();
}

void StageFilter::snap() noexcept
{
    std::copy (std::begin (target_), std::end (target_), std::begin (cur_));
    left_ = 0;
}

/** The integrator step of a state variable or one pole stage (2 sin (w / 2)), or of a ladder stage (a polynomial in w), w the angle per step. */
float StageFilter::stepOf (float hz, bool ladder) const noexcept
{
    const float h = stepScale_ * std::max (kStageCutoffMinHz, std::min (hz, kStageCutoffMaxHz));   // w / 2, below 0.51
    if (ladder)
    {
        const float w = 2.0f * h;
        return w * (1.00454f + w * (-0.61081f + w * (0.60068f + w * (-0.48691f + w * (0.2148f - w * 0.03891f)))));   // measured up to w = 1.446
    }
    const float h2 = h * h;
    return 2.0f * h * (1.0f - h2 * (1.0f / 6.0f) * (1.0f - h2 * 0.05f * (1.0f - h2 * (1.0f / 42.0f))));
}

/** The coefficients that follow the cutoff, for the shapes from sPair on. */
void StageFilter::followCutoff (float hz, float feedback, float* c) const noexcept
{
    const float f = std::max (kStageCutoffMinHz, std::min (hz, kStageCutoffMaxHz));
    // 2 sin (w / 2) up to a quarter of the step rate (g = sqrt 2)
    auto step = [&] (float x) noexcept
    {
        const float h = std::min (stepScale_ * x, 0.785398f), h2 = h * h;
        return 2.0f * h * (1.0f - h2 * (1.0f / 6.0f) * (1.0f - h2 * 0.05f * (1.0f - h2 * (1.0f / 42.0f))));
    };
    const float octaves = std::log2 (f / kStageCutoffMinHz);
    const auto t = static_cast<FilterType> (type_);
    switch (shape_)
    {
        case sPair:
            c[cG1] = step (std::max (f * lowRatio_, kStageCutoffMinHz));
            c[cG2] = step (f * highRatio_);
            c[cK1] = dampingAt (feedback, c[cG1]);
            c[cK2] = dampingAt (feedback, c[cG2]);
            break;
        case sSplit:
        {
            const float x = std::min (octaves * (12.0f / 128.0f), 1.0f);
            const float hz2 = x < 0.5f ? 80.0f * std::exp2 (6.9657843f * std::min (x, 0.45f) / 0.45f) : 80.0f * std::exp2 (5.9657843f * (std::max (x, 0.55f) - 0.55f) / 0.45f);
            c[cG1] = step (hz2);
            c[cL1] = x < 0.45f ? 1.0f : 0.0f;
            c[cH1] = x > 0.55f ? 1.0f : 0.0f;
            c[cB1] = 1.0f - c[cL1] - c[cH1];   // the input
            break;
        }
        case sBass: c[cG1] = step (kStageCutoffMinHz * std::exp2 (25.6f / 12.0f + 0.8f * octaves)); break;
        case sFour:
        case sFourFine:
        case sFourTanh:
        case sDirt:
        {
            const FourPole& p = fourPoleOf (type_);
            const bool fine = shape_ == sFourFine;   // the Acid ladder warps the cutoff once and scales the step (measured up to the resonance 100 %)
            const float top = &p == &kGerman ? 0.7762f : &p == &kMg ? 0.2f * kPi : 1.45f;   // the German ladder stops at the step 1, the MG ladder at 0.4 of it (only reached at the rate of the host)
            const float w = std::min (stepScale_ * (shape_ == sFour ? 2.0f : shape_ == sDirt ? 1.6806f : 1.0f) * f, top);
            const float fall = doubled_ || &p == &kEms ? kTapsFall : &p == &kMg ? kTapsFallMg : kTapsFallAcid;
            c[cK2] = 1.0f + 2.0f * std::max (0.0f, kTaps - fall * 2.0f * w);   // of the two step ladders
            float all = 1.0f;
            const int at[4] = { cG1, cG2, cG3, cG4 };
            const bool equal = p.ratio[0] == p.ratio[3];
            for (int i = 0; i < 4; ++i)
            {
                if (i > 0 && equal)
                    c[at[i]] = c[cG1];
                else
                {
                    const float g = ! fine ? tanOf (w) * p.ratio[i] : tanOf (std::min (w * p.ratio[i], 1.45f));
                    c[at[i]] = shape_ == sFour ? g : g / (1.0f + g);
                }
                all *= c[at[i]];
            }
            c[cInv] = 1.0f / (1.0f + feedback * all);
            break;
        }
        default:   // sTpt, sTptHigh: the step is the angle itself, so the top of the range lies lower than the knob says
        {
            const bool wsp = t == FilterType::NewWsp;
            const float bend = 1.0f - resonance_ / 0.6f;
            const float st = wsp ? -1.32f + 0.25f * (1.0f - bend * bend) + 12.21579f * octaves : 7.56f + 11.18070f * octaves;
            float g = 2.0f * stepScale_ * kStageCutoffMinHz * std::exp2 (st * (1.0f / 12.0f));
            if (wsp)
                g = std::min (g, 2.0f * stepScale_ * 12907.0f);   // as a frequency: the same top in a voice and in the effect
            const float k = wsp ? feedback + 0.5f * g : feedback + 0.24f * g;
            c[cG1] = g;
            c[cK1] = k + g;
            c[cInv] = 1.0f / (1.0f + g * (g + k));
            c[cG4] = wsp ? wspCut (octaves * (1.0f / 11.4f)) : kExpCut;
            c[cL2] = 1.0f / c[cG4];
            break;
        }
    }
}

void StageFilter::set (int type, const StageFilterParams& p, int rampSamples) noexcept
{
    // a held filter: the targets are a function of the arguments alone, and the last ramp has arrived
    if (type == type_ && left_ == 0 && ! followed_ && p.cutoffHz[0] == set_.cutoffHz[0] && p.cutoffHz[1] == set_.cutoffHz[1] && p.resonance == set_.resonance && p.var == set_.var
        && p.drive == set_.drive && p.mix == set_.mix && p.clean == set_.clean && p.x == set_.x && p.y == set_.y)
        return;
    set_ = p;
    const Plan plan = planOf (type);
    // the Band EQ 6 is the Band EQ 12 with the damping held at 1
    const float r = type == static_cast<int> (FilterType::BandEQ6) ? 0.0625f : std::max (0.0f, std::min (p.resonance, 1.0f)), v = std::max (0.0f, std::min (p.var, 1.0f));
    const float mix = std::max (0.0f, std::min (p.mix, 1.0f)), unit = 1.0f / (kStageDriveKnee * (p.clean ? kStageCleanScale : 1.0f));
    const bool ladder = plan.shape == sLadder;
    if (type != type_)
    {
        type_ = type;
        shape_ = std::max (0, plan.shape);
        tap_ = plan.tap;
        secondFollowsCutoff_ = plan.shape == sSvfLow || plan.shape == sSvfHigh || (plan.shape == sSvfSvf && ! plan.secondAtVar);
        st_ = State {};
        hb_ = HalfBand {};
        rampSamples = 0;
    }
    const float k = 2.0f - 2.0f * std::sqrt (std::sqrt (r));
    const Weights w1 = plan.morph >= 0 ? morphWeights (plan.morph, v) : plan.first, w2 = plan.morph >= 0 ? secondMorphWeights (plan.morph, v) : plan.second;
    // the second notch of a Multi type is wide unless both are notches
    const bool notch2 = plan.secondAtVar && w2.l == 1.0f && w2.b == 0.0f && w2.h == 1.0f && w1.b + std::fabs (w1.l - w1.h) != 0.0f;
    const float k2 = plan.secondAtVar ? (notch2 ? 2.0f : k) : 1.0f + 0.25f * k * k;
    float amount = 1.0f;   // of the EQ types
    if (plan.eq)
    {
        const float t = 2.0f * v - 1.0f;
        amount = t * t * t * (t > 0.0f ? 8.0f : 1.0f);
    }
    const bool follows = plan.shape >= sPair;
    float drive = stageDriveGain (p.drive);
    float wetGain = amount;
    if (follows)
    {
        resonance_ = r;
        feedback_ = k;
        if (plan.shape == sPair)
        {
            lowRatio_ = std::exp2 (-(0.64f + 63.36f * v) * (1.0f / 12.0f));
            highRatio_ = 1.0f / lowRatio_;
        }
        else if (plan.shape == sSplit)
        {
            feedback_ = 2.0f - 2.0f * std::sqrt (std::sqrt (0.01f + 0.98f * r));
            drive = 1.0f;   // the DJ Mixer has none
        }
        else if (plan.shape == sFour || plan.shape == sFourFine || plan.shape == sFourTanh || plan.shape == sDirt)
        {
            const FourPole& fp = fourPoleOf (type);
            feedback_ = fp.feedback * (plan.shape == sDirt ? r * r * r : r);
            wetGain = plan.shape == sFourFine || plan.shape == sFourTanh ? fp.gain * (1.0f + feedback_) : fp.gain;
        }
        else if (plan.shape == sTpt || plan.shape == sTptHigh)
        {
            feedback_ = expDamping (r) * (plan.shape == sTptHigh ? 0.2595f : 1.0f);
            drive = 1.0f + 3.0f * p.drive;
        }
    }
    // what the resonance does to its own damping: k grows with the square of the band pass state (kStageBandDamping, in units of the signal behind the filter)
    const float bandUnit = saturates (plan.shape) ? unit : 1.0f;
    const float gain = ladder ? 1.0f + 4.0f * r * v : (plan.resonanceGain ? (1.0f + 4.0f * r * v) / (1.0f + 4.0f * r) : 1.0f);
    const float dampingGain = ladder || plan.shape == sSvfLow || plan.shape == sSvfHigh ? 1.0f : gain;   // the gain stands in front of the stage
    // it stands behind the first stage, so the saturation of a second one sees it
    const bool second = plan.shape == sSvfSvf;
    const bool poleFirst = plan.shape == sSvfLow || plan.shape == sSvfHigh;
    const float firstGain = second || poleFirst ? gain : 1.0f;
    const float varStep = plan.secondAtVar ? stepOf (kStageCutoffMinHz * std::exp2 (v * (128.0f / 12.0f)), false) : 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        auto put = [&] (int i, float x) { target_[i].v[c] = x; };
        const float g = stepOf (p.cutoffHz[c], ladder);
        put (cDrive, drive * kStageDriveKnee * (p.clean ? kStageCleanScale : 1.0f));
        put (cN1, kStageBandDamping * dampingGain * dampingGain * bandUnit * bandUnit);
        put (cG1, g);
        put (cK1, ladder ? 4.0f * r : k);
        // the mean of the two steps: half of the weights on the sum of the steps
        put (cL1, 0.5f * w1.l * (poleFirst ? 1.0f : firstGain));
        put (cB1, 0.5f * w1.b * (poleFirst ? 1.0f : firstGain));
        put (cH1, 0.5f * w1.h * (poleFirst ? 1.0f : firstGain));
        put (cG2, plan.secondAtVar ? varStep : g);
        put (cK2, k2);
        put (cL2, 0.5f * (poleFirst ? gain : w2.l));
        put (cB2, 0.5f * w2.b);
        put (cH2, 0.5f * w2.h);
        put (cOut, mix * gain / firstGain * wetGain * unit);
        put (cDry, (plan.eq ? 1.0f : 1.0f - mix) * unit);
        if (plan.shape == sBass)
            put (cN1, 4.0f * target_[cN1].v[c]);   // measured: four times the common one
        if (dryBeside (plan.shape))
            put (cDry, 1.0f - mix);
        if (! saturates (plan.shape) && plan.shape != sDirt)
        {
            put (cDrive, drive);
            put (cOut, mix * gain * wetGain);
        }
        if (follows)
        {
            float f[cCount] = {};
            put (cK1, feedback_);
            followCutoff (p.cutoffHz[c], feedback_, f);
            for (int i : { cG1, cG2, cG3, cG4, cInv, cK2 })
                put (i, f[i]);
            if (plan.shape == sPair || plan.shape >= sTpt)
                put (cK1, f[cK1]);
            if (plan.shape == sSplit)
            {
                put (cL1, f[cL1]);
                put (cB1, f[cB1]);
                put (cH1, f[cH1]);
            }
            if (plan.shape == sDirt)   // above the middle of Var the stages push themselves, up to self oscillation
            {
                const float v2 = v * v, v4 = v2 * v2, v8 = v4 * v4;
                put (cL1, 1.0f + 0.4f * v8 * v8);
            }
            if (plan.shape == sFour)
                put (cOut, target_[cOut].v[c] / kLadderPerUnit);
            if (plan.shape == sFourTanh)
            {
                put (cDrive, 1.0f);
                put (cL1, wetGain / kAcidLimit);
                put (cB1, gain * drive * kAcidLimit / kAcidCeiling);
                put (cOut, mix * kAcidCeiling);
            }
            if (plan.shape == sBass)
                put (cB1, 0.5f * v);
            if (plan.shape >= sTpt)
            {
                const bool band = type == static_cast<int> (FilterType::ExpBPF), wsp = plan.shape == sTptHigh;
                put (cL1, band ? 0.0f : (wsp ? -0.9328f : 0.9088f) * (1.0f - v));
                put (cB1, band ? 0.9088f : 0.0f);
                put (cL2, f[cL2]);
                put (cH1, band ? 0.0f : (wsp ? -0.6750f : 0.9088f) * v);
                if (wsp)
                {
                    const float g = 2.0f * stepScale_ * 30.0f;
                    put (cG2, g);
                    put (cK2, 1.41421356f + g);
                    put (cG3, 1.0f / (1.0f + g * (g + 1.41421356f)));
                }
            }
        }
    }
    bool moves = false;
    for (int i = 0; i < cCount; ++i)
        for (int c = 0; c < 2; ++c)
            moves = moves || cur_[i].v[c] != target_[i].v[c];
    if (rampSamples <= 0 || ! moves)
    {
        snap();
        return;
    }
    left_ = rampSamples;
    const float inv = 1.0f / static_cast<float> (rampSamples);
    for (int i = 0; i < cCount; ++i)
        for (int c = 0; c < 2; ++c)
            inc_[i].v[c] = (target_[i].v[c] - cur_[i].v[c]) * inv;
}

template <class V, int S>
void StageFilter::loop (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    V c[cCount];
    for (int i = 0; i < cCount; ++i)
        c[i] = load<V> (cur_[i]);
    V x1 = load<V> (st_.x1), l1 = load<V> (st_.l1), b1 = load<V> (st_.b1), x2 = load<V> (st_.x2), l2 = load<V> (st_.l2), b2 = load<V> (st_.b2);
    V s[5];
    if constexpr (S == sLadder || S == sFour || S == sFourFine || S == sFourTanh || S == sDirt)
        for (int i = 0; i < 5; ++i)
            s[i] = load<V> (st_.ladder[i]);
    HalfBandUp<V> up;
    HalfBandDown<V> down;
    for (int i = 0; i < 3; ++i) { up.p0[i] = load<V> (hb_.up0[i]); down.p0[i] = load<V> (hb_.down0[i]); }
    for (int i = 0; i < 2; ++i) { up.p1[i] = load<V> (hb_.up1[i]); down.p1[i] = load<V> (hb_.down1[i]); }
    down.previousOdd = load<V> (hb_.previousOdd);
    const V half = V::all (0.5f), third = V::all (1.0f / 3.0f);
    const V d0 = V::all (1.0f / 1.29f), d1 = V::all (0.29f / 1.29f);
    const int tap = tap_;
    const bool doubled = doubled_;

    // What only the coefficients decide, made when they move. The loops below wait for their own last step, so every product of an old state is made beside the chain and the chain itself keeps
    // one multiply and one add per stage (docs/dsp-knowledge/filters.md).
    V ladderIn[4] = { half, half, half, half }, ladderOld = half, ladderHeld = half, limit1 = half, limit2 = half, rest1 = half, rest2 = half;   // rest: the damping of a silent stage
    auto derive = [&]() noexcept
    {
        if constexpr (S == sLadder)
        {
            ladderIn[0] = c[cG1] * d0;
            for (int i = 1; i < 4; ++i)
                ladderIn[i] = ladderIn[i - 1] * ladderIn[0];
            ladderOld = c[cG1] * d1;
            ladderHeld = V::all (1.0f) - c[cG1];
        }
        else if constexpr (S < sLow || (S >= sPair && S <= sBass))
        {
            // the largest damping a stage of the step g bears (as the reference; the last ten-thousandth keeps it from ringing at half the rate)
            auto limit = [] (V g) noexcept { return V::all (1.9998f) / g - V::all (0.50005f) * g; };
            limit1 = limit (c[cG1]);
            limit2 = limit (c[cG2]);
            rest1 = V::smaller (c[cK1], limit1);
            rest2 = V::smaller (c[cK2], limit2);
        }
    };
    derive();
    // the damping of a state variable stage at the band pass state b: k + n b^2, at most `limit`
    auto damping = [&] (V k, V limit, V b) noexcept { return V::smaller (k + c[cN1] * (b * b), limit); };

    // one sample of the double rate
    auto tick = [&] (V x) noexcept -> V
    {
        V dry = x;
        x = x * c[cDrive];
        if constexpr (saturates (S))
        {
            x = V::clampedOne (x);
            x = x - x * x * x * third;
            if constexpr (! dryBeside (S))
                dry = x;
        }
        if constexpr (S == sSvfLow || S == sSvfHigh)
        {
            // the one pole stage stands in front, the other saturates its input as well
            const V la = l2, ha = half * (x2 + x) - la;
            const V lb = la + c[cG2] * ha, hb = x - lb;
            l2 = lb + c[cG2] * hb;
            x2 = x;
            x = V::clampedOne (c[cL2] * (S == sSvfLow ? la + lb : ha + hb));
            x = x - x * x * x * third;
        }
        [[maybe_unused]] const V straight = x;
        if constexpr (S == sBass)
        {
            // the low pass gets the saturated input folded back
            const V q = x * x;
            x = x * (V::all (kBassFold[0]) + q * (V::all (kBassFold[1]) + q * (V::all (kBassFold[2]) + q * (V::all (kBassFold[3]) + q * V::all (kBassFold[4])))));
        }
        const V in0 = half * (x1 + x);
        x1 = x;
        V y;
        if constexpr (S == sLadder)
        {
            V sum = V::all (0.0f);
            for (int j = 0; j < 2; ++j)
            {
                // s += g (d0 w + d1 p - s), w the new and p the last output of the stage in front
                // the four outputs for a silent input first: the input of the step reaches the last stage, and so the feedback of the next step, with one product
                const V h1 = ladderHeld * s[1] + ladderOld * s[0];
                const V h2 = ladderHeld * s[2] + ladderOld * s[1] + ladderIn[0] * h1;
                const V h3 = ladderHeld * s[3] + ladderOld * s[2] + ladderIn[0] * h2;
                const V h4 = ladderHeld * s[4] + ladderOld * s[3] + ladderIn[0] * h3;
                const V w = (j == 0 ? in0 : x) - c[cK1] * s[4];
                s[0] = w;
                s[1] = h1 + ladderIn[0] * w;
                s[2] = h2 + ladderIn[1] * w;
                s[3] = h3 + ladderIn[2] * w;
                s[4] = h4 + ladderIn[3] * w;
                sum = sum + s[tap];
            }
            return c[cOut] * (half * sum) + c[cDry] * dry;
        }
        else if constexpr (S == sFour)
        {
            // The transistor ladder (Huovilainen 2004): y' = w (T tanh (in / T) - T tanh (y / T)) in every stage, the feedback inside the first tanh. The gains tanh (v) / v = (27 + v^2) / (27 + 9 v^2) are taken at
            // the states, that of the input at the solution of the loop with its last gain; then the delay free loop is linear. Everything runs in units of T.
            const V nine = V::all (9.0f), more = V::all (27.0f), one = V::all (1.0f);
            const V g = c[cG1], k = c[cK1];
            V n[5], d[5], over[4];
            auto gain = [&] (int i, V v) noexcept
            {
                const V q = V::smaller (v * v, nine);
                n[i] = more + q;
                d[i] = more + nine * q;
            };
            for (int i = 0; i < 4; ++i)
            {
                gain (i, s[i]);
                over[i] = d[i] + g * n[i];
            }
            const V o01 = over[0] * over[1], o23 = over[2] * over[3], p1 = o01 * o23;
            const V g2 = g * g, g4 = g2 * g2;
            const V bNum = n[2] * (o01 * s[2] + g * n[1] * (over[0] * s[1] + g * n[0] * s[0]));
            const V slopeNum = k * g4 * d[3] * n[0] * n[1] * n[2];
            const V restNum = p1 * (V::all (kLadderPerUnit) * x) - k * d[3] * (o01 * over[2] * s[3] + g * bNum);
            gain (4, s[4]);
            s[4] = restNum * d[4] / (p1 * d[4] + n[4] * slopeNum);
            gain (4, s[4]);
            const V p3 = p1 * d[4] + n[4] * slopeNum;
            const V both = one / (p1 * p3);
            const V all = both * p3;
            const V to01 = all * o23, to23 = all * o01;
            const V inv[4] = { to01 * over[1], to01 * over[0], to23 * over[3], to23 * over[2] };
            V w = n[4] * restNum * (both * p1);
            for (int i = 0; i < 4; ++i)
            {
                const V sum = (s[i] + g * w) * inv[i];
                y = sum * d[i];
                w = sum * n[i];
                s[i] = y + y - s[i];
            }
            return c[cOut] * y + c[cDry] * dry;
        }
        else if constexpr (S == sFourFine || S == sFourTanh || S == sDirt)
        {
            const V one = V::all (1.0f);
            const V r1 = one - c[cG1], r2 = one - c[cG2], r3 = one - c[cG3], r4 = one - c[cG4];
            auto step = [&] (V u) noexcept
            {
                const V part[4] = { r1 * s[0], r2 * s[1], r3 * s[2], r4 * s[3] };
                const V held = part[3] + c[cG4] * (part[2] + c[cG3] * (part[1] + c[cG2] * part[0]));   // the output for a silent input
                V w;
                w = (u - c[cK1] * held) * c[cInv];
                const V g[4] = { c[cG1], c[cG2], c[cG3], c[cG4] };
                for (int m = 0; m < 4; ++m)
                {
                    const V old = s[m];
                    w = g[m] * w + part[m];
                    const V d = w - old;
                    if constexpr (S == sDirt)
                    {
                        // T (x - x^3 / 3) of x = w / T, T^2 = 0.4
                        const V q = V::clampedOne (w * c[cL1] * V::all (1.5811388f));
                        w = (q - q * q * q * third) * V::all (0.63245553f);
                    }
                    s[m] = w + d;
                }
                return w;
            };
            if constexpr (S == sDirt)
                return c[cOut] * step (x) + c[cDry] * dry;
            // two steps; three taps lift the top end by what the trapezoidal stages lose there, the less the higher the cutoff
            const V ya = step (in0), yb = step (x);
            y = c[cK2] * ya - half * (c[cK2] - one) * (s[4] + yb);
            s[4] = yb;
            const V late = l1;
            l1 = y;
            if constexpr (S == sFourTanh)
            {
                // the Pade approximant of fastmath::tanh
                const V q = V::all (4.972f) * V::clampedOne (V::all (1.0f / 4.972f) * c[cL1] * late), q2 = q * q;
                const V over = q * (V::all (135135.0f) + q2 * (V::all (17325.0f) + q2 * (V::all (378.0f) + q2)));
                const V under = V::all (135135.0f) + q2 * (V::all (62370.0f) + q2 * (V::all (3150.0f) + V::all (28.0f) * q2));
                return c[cOut] * V::clampedOne (c[cB1] * (over / under)) + c[cDry] * dry;
            }
            else
                return c[cOut] * late + c[cDry] * dry;
        }
        else if constexpr (S == sTpt || S == sTptHigh)
        {
            auto step = [] (V in, V g, V kg, V inv, V& ic1, V& ic2, V& band, V& low) noexcept   // -> the high pass
            {
                const V high = (in - kg * ic1 - ic2) * inv;
                const V d1b = g * high;
                band = d1b + ic1;
                ic1 = band + d1b;
                const V d2 = g * band;
                low = d2 + ic2;
                ic2 = low + d2;
                return high;
            };
            x = c[cL2] * V::clampedOne (x * c[cG4]);
            V band, low;
            if constexpr (S == sTptHigh)
                x = step (x, c[cG2], c[cK2], c[cG3], b2, l2, band, low);
            V high;
            if constexpr (S == sTptHigh)
            {
                // both integrators read their input through a tanh: its gain tanh (u) / u is taken at the solution of the linear stage, and the delay free loop is solved with it
                const V one = V::all (1.0f), nine = V::all (9.0f), more = V::all (27.0f);
                const V was = b1, linear = (x - c[cK1] * b1 - l1) * c[cInv], u1 = V::all (kWspBend1) * linear, u2 = V::all (kWspBend2) * b1;
                const V q1 = V::smaller (u1 * u1, nine), q2 = V::smaller (u2 * u2, nine);
                const V under1 = more + nine * q1, under2 = more + nine * q2, w = c[cG1] / (under1 * under2);
                const V g1 = (more + q1) * under2 * w, g2 = (more + q2) * under1 * w, kg = c[cK1] - c[cG1] + g2;
                high = (x - kg * b1 - l1) / (one + g1 * kg) + linear * (V::all (kWspHighHigh) * linear + V::all (kWspHighBand) * b1);
                const V d1b = g1 * (high + V::all (kWspFirst) * linear * b1);
                band = d1b + b1;
                b1 = band + d1b;
                const V d2 = g2 * (band + l1 * (V::all (kWspSecond) * was + V::all (kWspLowLow) * l1));
                low = d2 + l1;
                l1 = low + d2;
            }
            else
                high = step (x, c[cG1], c[cK1], c[cInv], b1, l1, band, low);
            return c[cOut] * (c[cL1] * low + c[cB1] * band + c[cH1] * high) + c[cDry] * dry;
        }
        else if constexpr (S == sLow || S == sHigh || S == sLowHigh)
        {
            const V la = l1, ha = in0 - la;
            const V lb = la + c[cG1] * ha, hb = x - lb;
            l1 = lb + c[cG1] * hb;
            y = half * (S == sHigh ? ha + hb : la + lb);
        }
        else
        {
            const V k1 = damping (c[cK1], limit1, b1);
            l1 = l1 + c[cG1] * b1;
            const V h0 = in0 - l1 - k1 * b1;
            V more = (k1 - rest1) * b1;   // the band pass state loses it inside its integrator: the high pass output leaves it out
            b1 = b1 + c[cG1] * h0;
            V l = l1, b = b1;
            l1 = l1 + c[cG1] * b1;
            const V h1 = x - l1 - k1 * b1;
            more = more + (k1 - rest1) * b1;
            b1 = b1 + c[cG1] * h1;
            l = l + l1;
            b = b + b1;
            if constexpr (S == sSplit)
                y = c[cL1] * l1 + c[cB1] * x + c[cH1] * h1;
            else if constexpr (S == sBass)
                y = c[cB1] * straight - V::all (0.7853982f) * (l - l1) - V::all (0.25f) * l1;
            else if constexpr (S == sPair)
            {
                // a second stage at the cutoff has no damping that grows, one at the frequency of Var has it
                const V k2 = secondFollowsCutoff_ ? rest2 : damping (c[cK2], limit2, b2);
                l2 = l2 + c[cG2] * b2;
                const V p0 = in0 - l2 - k2 * b2;
                b2 = b2 + c[cG2] * p0;
                l2 = l2 + c[cG2] * b2;
                const V p1 = x - l2 - k2 * b2;
                b2 = b2 + c[cG2] * p1;
                y = half * (l + p0 + p1);
            }
            else
                y = c[cL1] * l + c[cB1] * b + c[cH1] * (h0 + h1 + more);
        }
        if constexpr (S == sSvfSvf || S == sLowHigh)
        {
            // the second stage saturates its input like the first
            y = V::clampedOne (y);
            y = y - y * y * y * third;
            const V in2 = half * (x2 + y);
            x2 = y;
            if constexpr (S == sSvfSvf)
            {
                // a second stage at the cutoff has no damping that grows, one at the frequency of Var has it
                const V k2 = secondFollowsCutoff_ ? rest2 : damping (c[cK2], limit2, b2);
                l2 = l2 + c[cG2] * b2;
                const V h0 = in2 - l2 - k2 * b2;
                V more = (k2 - rest2) * b2;
                b2 = b2 + c[cG2] * h0;
                V l = l2, b = b2;
                l2 = l2 + c[cG2] * b2;
                const V h1 = y - l2 - k2 * b2;
                more = more + (k2 - rest2) * b2;
                b2 = b2 + c[cG2] * h1;
                l = l + l2;
                b = b + b2;
                y = c[cL2] * l + c[cB2] * b + c[cH2] * (h0 + h1 + more);
            }
            else
            {
                const V la = l2, ha = in2 - la;
                const V lb = la + c[cG2] * ha, hb = y - lb;
                l2 = lb + c[cG2] * hb;
                y = half * (ha + hb);
            }
        }
        return c[cOut] * y + c[cDry] * dry;
    };

    int left = left_;
    V inc[cCount];
    if (left > 0)
        for (int i = 0; i < cCount; ++i)
            inc[i] = load<V> (inc_[i]);
    for (int i = 0; i < n; ++i)
    {
        if (left > 0)
        {
            if (--left == 0)
                for (int j = 0; j < cCount; ++j)
                    c[j] = load<V> (target_[j]);
            else
                for (int j = 0; j < cCount; ++j)
                    c[j] = c[j] + inc[j];
            derive();
        }
        if (cutL != nullptr)
        {
            if constexpr (S >= sPair)
            {
                float a[cCount], b[cCount];
                for (int j = 0; j < cCount; ++j) { a[j] = c[j].get (0); b[j] = c[j].get (1); }
                followCutoff (cutL[i], feedback_, a);
                followCutoff (cutR[i], feedback_, b);
                for (int j = 0; j < cCount; ++j)
                    c[j] = V::set (a[j], b[j]);
            }
            else
            {
                c[cG1] = V::set (stepOf (cutL[i], S == sLadder), stepOf (cutR[i], S == sLadder));
                if (secondFollowsCutoff_)
                    c[cG2] = c[cG1];
            }
            derive();
        }
        const V x = V::sanitized (V::set (inL[i], inR[i]));
        V y;
        if (doubled)
        {
            V even, odd;
            up.step (x, even, odd);
            const V y0 = tick (even), y1 = tick (odd);
            y = down.step (y0, y1);
        }
        else
            y = tick (x);
        outL[i] = y.get (0);
        outR[i] = y.get (1);
    }

    left_ = left;
    followed_ = cutL != nullptr;
    for (int i = 0; i < cCount; ++i)
        store (cur_[i], c[i]);
    auto keep = [] (Lanes& a, V x) noexcept { store (a, V::sanitized (x)); };   // (denormal numbers and a runaway do not stay in the state)
    keep (st_.x1, x1); keep (st_.l1, l1); keep (st_.b1, b1); keep (st_.x2, x2); keep (st_.l2, l2); keep (st_.b2, b2);
    if constexpr (S == sLadder || S == sFour || S == sFourFine || S == sFourTanh || S == sDirt)
        for (int i = 0; i < 5; ++i)
            keep (st_.ladder[i], s[i]);
    for (int i = 0; i < 3; ++i) { keep (hb_.up0[i], up.p0[i]); keep (hb_.down0[i], down.p0[i]); }
    for (int i = 0; i < 2; ++i) { keep (hb_.up1[i], up.p1[i]); keep (hb_.down1[i], down.p1[i]); }
    keep (hb_.previousOdd, down.previousOdd);
}

template <class V>
void StageFilter::run (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    switch (shape_)
    {
        case sSvf: loop<V, sSvf> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sSvfSvf: loop<V, sSvfSvf> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sSvfLow: loop<V, sSvfLow> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sSvfHigh: loop<V, sSvfHigh> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sLow: loop<V, sLow> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sHigh: loop<V, sHigh> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sLowHigh: loop<V, sLowHigh> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sPair: loop<V, sPair> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sSplit: loop<V, sSplit> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sBass: loop<V, sBass> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sFour: loop<V, sFour> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sFourFine: loop<V, sFourFine> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sFourTanh: loop<V, sFourTanh> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sDirt: loop<V, sDirt> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sTpt: loop<V, sTpt> (inL, inR, outL, outR, n, cutL, cutR); break;
        case sTptHigh: loop<V, sTptHigh> (inL, inR, outL, outR, n, cutL, cutR); break;
        default: loop<V, sLadder> (inL, inR, outL, outR, n, cutL, cutR); break;
    }
}

void StageFilter::process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
#if SYNTHYBOY_FILTER_NEON
    run<NeonLanes> (inL, inR, outL, outR, n, cutL, cutR);
#else
    run<ScalarLanes> (inL, inR, outL, outR, n, cutL, cutR);
#endif
}

void StageFilter::processReference (const float* inL, const float* inR, float* outL, float* outR, int n, const float* cutL, const float* cutR) noexcept
{
    run<ScalarLanes> (inL, inR, outL, outR, n, cutL, cutR);
}

void RoundTrip::process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
{
#if SYNTHYBOY_FILTER_NEON
    using V = NeonLanes;
#else
    using V = ScalarLanes;
#endif
    HalfBandUp<V> up;
    HalfBandDown<V> down;
    for (int i = 0; i < 3; ++i) { up.p0[i] = V::set (up0_[i][0], up0_[i][1]); down.p0[i] = V::set (down0_[i][0], down0_[i][1]); }
    for (int i = 0; i < 2; ++i) { up.p1[i] = V::set (up1_[i][0], up1_[i][1]); down.p1[i] = V::set (down1_[i][0], down1_[i][1]); }
    down.previousOdd = V::set (previousOdd_[0], previousOdd_[1]);
    for (int i = 0; i < n; ++i)
    {
        V even, odd;
        up.step (V::set (inL[i], inR[i]), even, odd);
        const V y = down.step (even, odd);
        outL[i] = y.get (0);
        outR[i] = y.get (1);
    }
    auto keep = [] (float* a, V x) noexcept { x = V::sanitized (x); a[0] = x.get (0); a[1] = x.get (1); };
    for (int i = 0; i < 3; ++i) { keep (up0_[i], up.p0[i]); keep (down0_[i], down.p0[i]); }
    for (int i = 0; i < 2; ++i) { keep (up1_[i], up.p1[i]); keep (down1_[i], down.p1[i]); }
    keep (previousOdd_, down.previousOdd);
}
} // namespace synthyboy::filters
