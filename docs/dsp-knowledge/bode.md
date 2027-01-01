# Frequency shifter (Bode)

`core/fx-extra-b/bode.cpp`, `bode.h`, all-pass pair in `bode_classic.h`. One path. Measured at 48 kHz.

Order: input + feedback -> blur -> all-pass pair -> carrier -> two bands. The left input makes the band shifted down, the right input the one shifted up.

| Knob | Range, default | Meaning |
|---|---|---|
| Shift x Range | -100 .. 100 %, 0.1 .. 5000 Hz | nominal shift f. The real one is f / (1 + f^1.5 (2.145e-7 - 2.4e-11 f^0.8)): 0.24 % less at 500 Hz, 6.4 % at 5000 Hz (16 points, error at most 0.2 Hz) |
| Output Mix, Width | 0, 100 % | share of the band shifted up in an output: (1 + mix) / 2 -/+ width (1 - |mix|) / 2 (left / right) |
| Swap | off | the bands change places in the outputs; the feedback and the blur keep theirs |
| Feedback | 0 .. 100 % | gain of the loop, exactly the knob; one mono signal that goes to both inputs |
| Balance b | -100 .. 100 % | the feedback is (1 - b) / 2 of the band shifted down + (1 + b) / 2 of the one shifted up, before Output Mix and Width |
| Delay | 0 .. 5000 ms | the loop is 22.96 samples (at 48 kHz) shorter, at least 3 samples; linear interpolation |
| Blur | 0 .. 100 %, 0 | all-pass diffuser, see below; at 0 it is a wire |
| Retrig | off | the carrier starts from phase 0 at a note; off: it runs free, so two renders differ in the beating of the feedback |

Blur: four pairs in series, each an outer all-pass whose delay is followed by an inner all-pass, every coefficient 0.25: ap(x) = (-g + x) / (1 - g x). The delay is max(1.5, T blur^2) samples at 48 kHz, one sample more where its fraction is below a half; the fraction is a first order all-pass. T (outer; inner):

- down: 318.26 207.93 128.26 110.70; 203.33 179.05 164.34 144.53
- up: 254.22 181.88 148.93 107.25; 230.38 197.94 177.90 157.90

The model of the blur is within 0.5 % up to 13 kHz. At rest the blur does not modulate. Its delays move from 0 to their length with one pole of 146 ms, from the first sound on ([m-1286](../measurements/README.md#m-1286)).

Mono Input sums only the input of the shifters; the dry signal stays stereo. Per-block changes to feedback, balance, output mix/width, wet mix, level, delay and shift ramp linearly over each `process` call after the first block, leaving static renders unchanged.
