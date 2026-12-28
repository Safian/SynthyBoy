# Distortion

One path at every tier: `core/engine/fx/fx_distortion.h`. The dry part and a bypassed module have 7 samples of delay, the delay of the oversampled types. Bit crush and Overdrive run at the host rate and have no delay in the wet part, so a Mix between 0 and 100 combs, as measured. Down sample runs at the host rate too, but its wet part is delayed by the same 7 samples ([m-1275](../measurements/README.md#m-1275)).

## Contract

- z = half of the input in units of the full scale (0.8306 at the module). u = Drive / 100, q = g(u) z.
- Every type except Bit crush, Down sample and Overdrive runs at four times the rate. There is no antiderivative anti-aliasing (it dulled the top octave).
- Mix: m = sin^2(mix pi / 2); output = dry (1 - m^2) + wet m.

| Type | Drive law | Curve |
|---|---|---|
| Soft clip | 1 + 2.948 u^3 | straight to 0.5, then 0.5 + e / (1 + e) |
| Hard clip | 1 + 4 u^3 | clip at 1 |
| Linear fold, Sine fold | 1 + 2129 u^3 | straight to the first turn, then folds whose width grows with the logarithm of the level |
| Tube | k = 1 / (1 - 0.989 u) - 1 | (1 + k) z / (1 + k abs z), clip at 1 |
| Diode 1 | 20.97 + 100 t^3, t = (u - 1/8) / (7/8); below 1/8 a crossfade from the straight line | hyperbola |
| Diode 2 | 21.65 u | sin q + 0.08 (cos q - 1), constant past 2.467 |
| Zero-Square | offset 1.013 u added away from zero | soft clip with exponent 7.55 |
| Asym, Rectify | 1 + 20 u^2 | rational curve per sign; minus abs q, clip at 1 |
| Overdrive | 0.505 in front, 1.32 behind; per stage 0.88 dB + 39 dB u | 1 to 16 equal stages: 32 Hz high pass, compressor 10 : 1 (threshold -1 dB - 34 dB u, attack 9.15 ms, release 233 ms, mean of the louder channel, one gain for both sides: [m-1209](../measurements/README.md#m-1209)), knee at 1 |
| Soft saturation | 1 + 16 u^2 | parabola from half of the ceiling |
| Stomp box | 1 + 7 u | clip at 0.808 |
| Sine shaper | 1 + 32 u^2 + 228 u^4 | sine that turns into slow waves; 12 Hz DC blocker behind it |
| Tape | 1 + 3 u | straight to 0.669, then a folding sine |
| Down sample | hold round (1 + 96 u^2 rate / 48000) samples | always whole samples ([m-1275](../measurements/README.md#m-1275)) |

Diode 2 and Rectify carry DC, as measured. The X-Shaper and Bit crush laws are ours; no measurement covers them.

## Filter

A Chamberlin state variable filter at twice the rate: linear interpolation in front, the mean of two outputs behind. The cutoff knob spans 128 semitones (8.18 Hz to 13.3 kHz).
It is not linear: the input bends as x - 4/27 x^3 (flat from 1.5 times the full scale) in front of the interpolation, and the band state loses 0.5 g band^3 per step. With both terms a hard clipped saw behind the filter
matches within 0.1 to 2 % (4 % at the highest Q and cutoff), against 8 to 70 % for the linear filter.
The response fits the measurement within 0.01 to 0.08 dB (RMS over 60 harmonics) from 0.3 to the top of the cutoff knob.

## Evidence

A slow saw is a linear ramp, so output against input is the curve. It was taken at 14 drives, three levels, and with 18 dB of gain in front. The curve does not change with the note (12 and 36 compared), except for Overdrive and
Sine shaper, whose high passes were fitted to the harmonics. Residuals of the fits (RMS, full scale 1): folds 0.006 and 0.010, Diode 1 0.001, Zero-Square 0.004 outside its jump, Asym 0.001, Diode 2 0.002,
Sine shaper 0.005 to 0.016, except 0.09 at Drive 70 and full level.
