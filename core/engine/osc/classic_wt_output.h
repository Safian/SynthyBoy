// SynthyBoy - measured output filter for imported wavetable oscillators.
// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>

#include "../dsp/util.h"

namespace synthyboy::synth::classicwt
{

// The host-rate noise taps use the isolated step fit. The 2x and 4x taps preserve
// its passband phase and additionally reject frequencies that fold when decimated.
// See docs/dsp-knowledge/antialiasing.md.
inline constexpr float kTaps1[] = {
    0.000000000f, -0.001013129f, 0.003992385f, -0.008516380f, 0.013702606f, -0.018059634f,
    0.019684909f, -0.016153949f, 0.005221233f, 0.015062539f, -0.044862657f, 0.082006557f,
    -0.122277542f, 0.159259458f, -0.175551515f, 0.138158830f, 0.004275684f, -0.283393059f,
    0.489441563f, 0.575865128f, 0.153712353f, 0.009444621f, 0.000000000f, 0.000000000f,
};
// The host-rate wavetable taps also fit the measured harmonic magnitudes while
// constraining the onset, upper-band response and DC gain to the step fit.
inline constexpr float kWavetableTaps1[] = {
    0.002155374f, -0.001980637f, 0.002065956f, -0.006135836f, 0.015394469f, -0.021293482f,
    0.019189300f, -0.011788947f, 0.004570727f, 0.010297238f, -0.042090249f, 0.087302081f,
    -0.127269101f, 0.153980146f, -0.166910458f, 0.145025033f, -0.007656195f, -0.293358695f,
    0.495933808f, 0.587690939f, 0.152593222f, 0.000006724f, -0.002384494f, 0.004354979f,
};

// The host-rate wavetable taps of a table read to the exact harmonic count (OscTick::exactBand): the phase of kWavetableTaps1 (the measured onset), the magnitude 1 at every
// frequency (the reference holds 0.00 dB up to 24 kHz, scripts/serum-alias-probe.py --response; kWavetableTaps1 falls to -10 dB at 24 kHz). scripts/serum-fir-refit.py --flat.
inline constexpr float kWavetableTapsBand[] = {
    0.001774395f, -0.002044885f, 0.002194202f, -0.002562191f, 0.002747553f, -0.000370923f,
    -0.006581722f, 0.019163180f, -0.038219442f, 0.066800598f, -0.107381177f, 0.158085544f,
    -0.210247595f, 0.250752027f, -0.260295220f, 0.206392125f, -0.022100051f, -0.310031480f,
    0.507400698f, 0.607518446f, 0.127775821f, 0.012993555f, 0.002075089f, -0.005660356f,
};

inline constexpr float kTaps2[] = {
    0.000548476f, 0.000391435f, -0.001317490f, -0.001362645f, 0.002292056f, 0.003354806f,
    -0.002930245f, -0.006379132f, 0.002760789f, 0.010284515f, -0.001344533f, -0.014770234f,
    -0.001679351f, 0.019481091f, 0.006755259f, -0.023790699f, -0.014233291f, 0.026851801f,
    0.024467591f, -0.027196581f, -0.037212965f, 0.023041694f, 0.051430029f, -0.012589456f,
    -0.065389060f, -0.006246196f, 0.076334439f, 0.037192701f, -0.076054672f, -0.081182549f,
    0.049081146f, 0.128611364f, 0.027112363f, -0.139330712f, -0.159857078f, 0.013096924f,
    0.232225803f, 0.336815209f, 0.295273517f, 0.183436574f, 0.084777711f, 0.030233610f,
    0.008010135f, -0.000282299f, -0.002386708f, -0.000663948f, 0.001271671f, 0.001067135f,
};
inline constexpr float kTaps4[] = {
    0.000033449f, 0.000146927f, 0.000207570f, 0.000090135f, -0.000228380f, -0.000603959f,
    -0.000749883f, -0.000419337f, 0.000387260f, 0.001319671f, 0.001789813f, 0.001305098f,
    -0.000155195f, -0.001981362f, -0.003139380f, -0.002730757f, -0.000594375f, 0.002389097f,
    0.004627741f, 0.004625471f, 0.001921901f, -0.002395051f, -0.006091350f, -0.006893906f,
    -0.003836684f, 0.001903391f, 0.007422949f, 0.009491672f, 0.006410889f, -0.000757394f,
    -0.008458032f, -0.012352646f, -0.009734283f, -0.001262646f, 0.008968672f, 0.015390115f,
    0.013981270f, 0.004578089f, -0.008428738f, -0.018218492f, -0.019120823f, -0.009599895f,
    0.006121664f, 0.020122720f, 0.024802047f, 0.016572534f, -0.001252254f, -0.020120573f,
    -0.030370964f, -0.025638435f, -0.007209445f, 0.016694638f, 0.034635357f, 0.036865582f,
    0.021146091f, -0.006385247f, -0.033667038f, -0.047666755f, -0.041029437f, -0.015157195f,
    0.020001127f, 0.050053746f, 0.062093416f, 0.049990135f, 0.017050098f, -0.026192919f,
    -0.064676997f, -0.085027001f, -0.080051430f, -0.048966719f, 0.000713282f, 0.057671184f,
    0.110051710f, 0.148104362f, 0.166871210f, 0.166091181f, 0.149753620f, 0.123307270f,
    0.093521209f, 0.065771577f, 0.043279149f, 0.027298645f, 0.016968719f, 0.010565031f,
    0.006251926f, 0.002970212f, 0.000269581f, -0.001663804f, -0.002495620f, -0.002158843f,
    -0.000978088f, 0.000431563f, 0.001451732f, 0.001774688f, 0.001437408f, 0.000765738f,
};

// Symmetric reconstruction response in virtual-table sample intervals, 32 knots per
// interval, zero beyond eight samples on each side. Fitted to our periodic impulse
// capture after accounting for the two output phases (serum-init-halfband-fit.py).
inline constexpr float kReadResponse[] = {
    1.121309733f, 1.118970739f, 1.111971843f, 1.100367397f, 1.084247572f, 1.063737098f, 1.038994775f, 1.010211049f,
    0.977606922f, 0.941431496f, 0.901959724f, 0.859489751f, 0.814340413f, 0.766847652f, 0.717362263f, 0.666245650f,
    0.613867156f, 0.560600439f, 0.506820362f, 0.452899388f, 0.399204542f, 0.346093851f, 0.293913642f, 0.242995230f,
    0.193652445f, 0.146179113f, 0.100846727f, 0.057902388f, 0.017566977f, -0.019966218f, -0.054532853f, -0.085998276f,
    -0.114258158f, -0.139238671f, -0.160896557f, -0.179218711f, -0.194221568f, -0.205950200f, -0.214477086f, -0.219900656f,
    -0.222343650f, -0.221951251f, -0.218889118f, -0.213340979f, -0.205506454f, -0.195598511f, -0.183840937f, -0.170465791f,
    -0.155710889f, -0.139817245f, -0.123026441f, -0.105578209f, -0.087708120f, -0.069645128f, -0.051609629f, -0.033811447f,
    -0.016448101f, 0.000296871f, 0.016255315f, 0.031275610f, 0.045223729f, 0.057983925f, 0.069459262f, 0.079571900f,
    0.088263200f, 0.095493598f, 0.101242268f, 0.105506583f, 0.108301388f, 0.109658131f, 0.109623753f, 0.108259595f,
    0.105640053f, 0.101851196f, 0.096989266f, 0.091159132f, 0.084472671f, 0.077047220f, 0.069003950f, 0.060466313f,
    0.051558411f, 0.042403555f, 0.033122807f, 0.023833583f, 0.014648451f, 0.005673976f, -0.002990291f, -0.011252739f,
    -0.019030496f, -0.026250026f, -0.032847679f, -0.038770027f, -0.043974065f, -0.048427324f, -0.052107813f, -0.055003854f,
    -0.057113804f, -0.058445644f, -0.059016479f, -0.058851935f, -0.057985492f, -0.056457755f, -0.054315648f, -0.051611565f,
    -0.048402506f, -0.044749156f, -0.040714986f, -0.036365362f, -0.031766665f, -0.026985434f, -0.022087522f, -0.017137317f,
    -0.012197021f, -0.007325942f, -0.002579925f, 0.001989199f, 0.006334055f, 0.010412141f, 0.014186126f, 0.017624083f,
    0.020699645f, 0.023392086f, 0.025686305f, 0.027572766f, 0.029047367f, 0.030111237f, 0.030770485f, 0.031035895f,
    0.030922572f, 0.030449544f, 0.029639348f, 0.028517597f, 0.027112500f, 0.025454400f, 0.023575281f, 0.021508300f,
    0.019287304f, 0.016946389f, 0.014519457f, 0.012039822f, 0.009539792f, 0.007050340f, 0.004600773f, 0.002218444f,
    -0.000071484f, -0.002246232f, -0.004285578f, -0.006171974f, -0.007890634f, -0.009429569f, -0.010779600f, -0.011934318f,
    -0.012890023f, -0.013645617f, -0.014202496f, -0.014564383f, -0.014737172f, -0.014728723f, -0.014548667f, -0.014208177f,
    -0.013719755f, -0.013097001f, -0.012354377f, -0.011506985f, -0.010570336f, -0.009560135f, -0.008492076f, -0.007381638f,
    -0.006243924f, -0.005093480f, -0.003944155f, -0.002808957f, -0.001699962f, -0.000628192f, 0.000396432f, 0.001365161f,
    0.002270441f, 0.003105951f, 0.003866585f, 0.004548457f, 0.005148852f, 0.005666208f, 0.006100033f, 0.006450866f,
    0.006720183f, 0.006910332f, 0.007024432f, 0.007066289f, 0.007040296f, 0.006951349f, 0.006804728f, 0.006606033f,
    0.006361068f, 0.006075766f, 0.005756095f, 0.005407997f, 0.005037290f, 0.004649632f, 0.004250435f, 0.003844845f,
    0.003437664f, 0.003033349f, 0.002635950f, 0.002249124f, 0.001876081f, 0.001519625f, 0.001182107f, 0.000865472f,
    0.000571233f, 0.000300510f, 0.000054046f, -0.000167779f, -0.000364919f, -0.000537611f, -0.000686395f, -0.000812023f,
    -0.000915475f, -0.000997890f, -0.001060576f, -0.001104928f, -0.001132447f, -0.001144672f, -0.001143200f, -0.001129598f,
    -0.001105450f, -0.001072271f, -0.001031563f, -0.000984709f, -0.000933068f, -0.000877850f, -0.000820225f, -0.000761213f,
    -0.000701748f, -0.000642670f, -0.000584675f, -0.000528364f, -0.000474293f, -0.000422813f, -0.000374285f, -0.000328904f,
    -0.000286888f, -0.000248240f, -0.000213058f, -0.000181226f, -0.000152769f, -0.000127428f, -0.000105209f, -0.000085744f,
    -0.000069073f, -0.000054665f, -0.000042744f, -0.000032494f, -0.000024475f, -0.000017570f, -0.000012048f, -0.000014367f,
};

struct ReadKernel
{
    struct Weights { float c0, c1, c2, c3; };
    Weights phase[32][16] = {};
    constexpr ReadKernel()
    {
        auto knot = [] (int i) constexpr
        {
            i = i < 0 ? -i : i;
            return i < 256 ? kReadResponse[i] : 0.0f;
        };
        for (int p = 0; p < 32; ++p)
            for (int k = 0; k < 16; ++k)
            {
                const int i = p + (7 - k) * 32;
                const float a = knot (i - 1), b = knot (i), c = knot (i + 1), d = knot (i + 2);
                phase[p][k] = { b, 0.5f * (c - a), a - 2.5f * b + 2.0f * c - 0.5f * d, 0.5f * (d - a) + 1.5f * (b - c) };
            }
    }
};
inline constexpr ReadKernel kReadKernel{};

// The octave table occupies evenly spaced samples of the shared full-size FFT cycle.
inline float readOctaveTable (const float* cycle, unsigned fullSize, unsigned size, uint32_t turn) noexcept
{
    const uint64_t position = static_cast<uint64_t> (turn) * size;
    const unsigned cell = static_cast<unsigned> (position >> 32);
    const uint32_t frac = static_cast<uint32_t> (position);
    const auto& weights = kReadKernel.phase[frac >> 27];
    const float u = static_cast<float> (frac & 0x7ffffffu) * (1.0f / 134217728.0f);
    const unsigned stride = fullSize / size;
    unsigned index = (cell - 7u) * stride;
    float sum = 0.0f;
    for (const auto& w : weights)
    {
        sum += cycle[index & (fullSize - 1)] * (((w.c3 * u + w.c2) * u + w.c1) * u + w.c0);
        index += stride;
    }
    return sum;
}

// Reference A4 measured from the phase slope of held notes at two sample rates.
inline constexpr double kReferenceA4 = 440.003102476;
inline double cyclesPerSample (double hz, double sampleRate) noexcept
{
    // The sample interval has float precision, while pitch and phase have more.
    return hz * static_cast<float> (1.0 / sampleRate);
}

// Two host-frame delays followed by the two measured polyphase allpass chains.
// Coefficients fitted to the falling step of a constant table. The assignment
// of the two carrier phases was checked independently on held saw harmonics.
inline constexpr float kPlainHalfband[2][5] = {
    { 0.10559582f, 0.34800497f, 0.60008677f, 0.80074544f, 0.96101092f },
    { 0.02784397f, 0.21835309f, 0.47877255f, 0.70734469f, 0.88350207f },
};
inline constexpr int kHalfbandState = 12;

inline float halfbandSample (float first, float midpoint, float* state) noexcept
{
    for (int i = 0; i < 5; ++i)
    {
        const float even = kPlainHalfband[0][i] * first + state[i];
        state[i] = first - kPlainHalfband[0][i] * even;
        first = even;
        const float odd = kPlainHalfband[1][i] * midpoint + state[5 + i];
        state[5 + i] = midpoint - kPlainHalfband[1][i] * odd;
        midpoint = odd;
    }
    const float out = state[10];
    state[10] = state[11];
    state[11] = 0.5f * (first + midpoint);
    return out;
}

template <unsigned N>
inline float filter (const float* input, const float (&taps)[N]) noexcept
{
    float sum = 0.0f;
    for (unsigned i = 0; i < N; ++i)
        sum += input[i] * taps[i];
    return sum;
}

inline constexpr int kPlainHistory = sizeof (kTaps1) / sizeof (float) - 1;

inline void filterPlain (float* samples, int length, float* history, const float (&taps)[kPlainHistory + 1] = kTaps1) noexcept
{
    float window[kPlainHistory + kControlPeriod];
    std::copy_n (history, kPlainHistory, window);
    std::copy_n (samples, length, window + kPlainHistory);
    for (int i = 0; i < length; ++i)
        samples[i] = filter (window + i, taps);
    std::copy_n (window + length, kPlainHistory, history);
}

} // namespace synthyboy::synth::classicwt
