# Oscillator warps

The laws are measured on held notes of the reference instrument (levels, harmonics and the read position over the cycle); `a` is the amount 0 .. 1, `T` the table, `p` the phase in cycles.
There is one law per warp and no switch. Code: `core/engine/osc/warp.h` (phase), `warp_transfer.h` (curves), `wt_osc.h` (render).

## Order
- The wave goes through slot 1, then slot 2. For the phase warps that means the phase goes through slot 2 first and then through slot 1.
- A moving amount runs linearly over the control period, one step per host sample, at every tier and in every form of the render (the poles of the filter warps run between the poles of the two amounts). A warp that was just chosen starts at its own amount. A held amount is set once per period. Cost: [m-1215](../measurements/README.md#m-1215) on the Key 61, [m-1222](../measurements/README.md#m-1222) on the XL, [m-1197](../measurements/README.md#m-1197) on the Mac. `test: core/tests/test_wavetable_ramps.cpp`
- The FM warps move the step of the running phase; every other warp works on its value.

## Phase warps
| Warp | Law |
|---|---|
| Sync | `p (1 + 15 a^3)`, restarted with the cycle; sounds half a host sample before every other warp |
| Bend + / - | per half cycle `y / (1 - y) = c x / (1 - x)`, `c = (1 + 0.8 b) / (1 - 0.8 b)`; `b = -a` for +, `a` for -, `2a - 1` for +/- |
| Asym + / - | two straight lines through (knee, 1/2), knee `0.5 (1 - 0.8 a)` for +, `0.5 (1 + 0.8 a)` for -; +/- goes from + to - |
| Mirror | the cycle there and back, bent the same way with the knee `0.05 + 0.9 a` |
| Flip | the sign is turned from the start of the cycle to `2a`, above one half from `2a - 1` to the end |
| Pulse | `p / (1 - a)`, then the first sample of the frame is held; the frame as it is drawn is read along straight lines at full bandwidth, whatever the note ([m-1276](../measurements/README.md#m-1276), [m-1296](../measurements/README.md#m-1296)) |
| Quantize | the phase in `2 + 1022 (1 - a)^5` steps (not the level) |
| Remap 1 .. 4 | the cycle read 1 .. 4 times, the drawn curve mixed in by `a`; the last part is turned round |
| Odd/Even | `2a` even harmonics + `2 (1 - a)` odd ones |
| PD Self | `p + 0.6 a^2 y`, y the last sample |

The built-in Saw rises from 0 and falls in the middle of the cycle, Square and Pulse start with their high half, all of them at the size they are drawn in: with another start phase every phase warp of the plain Saw came out mirrored ([m-1252](../measurements/README.md#m-1252), [m-1253](../measurements/README.md#m-1253)).

## Curves
The input is the table sample in full scale (`1.0091 T`), `x`.

| Warp | Law |
|---|---|
| Hard Clip | gain `1 + 4 a^3`, clamp |
| Linear / Sine Fold | gain `1 + 2130 a^3`, turns at 1 and then after stretches that grow by 1.081 / 1.25 per turn; straight lines / cosines |
| Rectify | `-min (1, abs (x) (1 + 20 a^2))`; the DC stays |
| Stomp | gain `1 + 7 a` to 0.8, then a straight line to (1, 1) |
| Tape | gain `1 + 3 a` to 2/3, then a parabola that arrives flat at (1, 1) |
| Zero Square, Asym, Soft Clip, Diode 1/2, Sine Shaper | tables (`warp_*_transfer.inc`) |
| Tube, Soft Sat | closed formulas (`tubeTransfer`, `softSatTransfer` in `core/engine/osc/warp_transfer.h`) |
| Filter LPF / HPF | one trapezoidal pole, the same corner for every note |

## Amount
- The amount follows its knob and its modulation through one pole at 15.5 Hz ([m-1207](../measurements/README.md#m-1207)), in both slots (`smoothWarpAmount`). FM and PD smooth their depth `a^4` with it, so they open much faster than the knob value would; Sync is not smoothed ([m-1245](../measurements/README.md#m-1245)). An LFO at 100 Hz moves it by 16 dB less.
- A note starts with the amount its sources give at its first sample: macros and velocity count at once, and so does an envelope without an attack. Measured with Bend, RM, FM, PD and AM ([m-1314](../measurements/README.md#m-1314)). Test: `voice_warp_amount_follows_its_modulation_with_a_delay_and_an_off_source_does_nothing`.

## Warps from another source
- A source that is off: Osc A–C leave the carrier as it is, the sub counts as silence (RM leaves `1 - a` of the level). One at level 0 works.
- **Source weight:** Osc A–C count 1.00316, Osc D (the sub) 0.678 (`kOscModulatorGain`, `kOsc4ModulatorGain`, [m-1293](../measurements/README.md#m-1293)).
- **A source with unison** is heard as one voice: the lowest one, with its own detune and as loud as the oscillator without unison, whatever the number of voices ([m-1294](../measurements/README.md#m-1294), `WtOsc::modulatorLane`).
- **Noise as the source** ([m-1194](../measurements/README.md#m-1194)): read before its level and pan, so it works at level 0, with the weight 0.4213 (`kNoiseModulatorGain`). The amount counts twice
  (`noiseWarpAmount`: `a^2` goes into the laws below; RM scales the noise by the amount instead). `test: voice_noise_modulates_a_warp_whatever_its_level`.
- **FM:** the shift is in Hz and the same for every note: `d = 88200 a^4 m`, a sixteenth of `kFmSampleFrames` ([m-1285](../measurements/README.md#m-1285)). Through zero and Linear add `d`, Exp adds `88200 (e^(a^4 m) - 1)`. Linear stops at 0.08 of the note's own frequency.
  With a sine modulator Exp raises the mean pitch by `D^2 / (4 * 88200)` Hz; Linear raises it through its floor.
- **FM and PD of a sample** ([m-1272](../measurements/README.md#m-1272)): Sample, Multisample and Granular add `1411200 a^4 m` file frames per second to the read head, whatever the key and the rate of the file;
  Exp bends as above. Linear takes the positive half of `m` alone; in a Multisample `0.75 m`, and the head stops where it would run backwards. PD moves the head by `2052 a^4 m` file frames. The modulation
  does not end a sample without a loop: its unmodulated head does.
- **PD:** `p + 8 a^4 (m + 1)` for Osc A–C, `m` without the 1 for the others ([m-1244](../measurements/README.md#m-1244)). It reads the modulator at the carrier's time, as AM and RM do. PD from another source acts after the phase warp of the other slot, whichever slot it is in ([m-1276](../measurements/README.md#m-1276)).
- **AM / RM:** `y (1 + d)` and `y (1 - a + d)`, `d = 2 a m` in slot 1 and `3 a m` in slot 2.
- **Time:** the modulator is read at the time of the carrier, in front of its own output filter, at twice the host rate (`WtOsc::render`, `mono`). Read behind that filter it is several samples
  late, which changes the upper harmonics of AM and PD by decibels.
- The first sample after a call is made for the reader too (`mono[2 n]`): the last step of FM needs it.
- **The other types** ([m-1241](../measurements/README.md#m-1241)): Sample, Granular and Spectral go through the same output filter in time and phase (`classicwt::hostRateOutput`, one all-pass chain and two samples, three for Spectral), so layers add up alike. Multisample has no delay. The sub oscillator goes through it too; its Triangle and Rounded Rect are lopsided ([m-1242](../measurements/README.md#m-1242), `subTriangleCycle`, `roundedRectCycle`). Granular reads one sample of the file ahead.
- **The Sub as a modulator** ([m-1261](../measurements/README.md#m-1261)): the shape with its own gain (`sourceShapeGain`, voice.cpp), in front of LEVEL, the sine 0.23 dB below unit peak, and with its mean: Saw, Triangle and Rounded Rect lie a little below zero, the Pulse far off it ([m-1260](../measurements/README.md#m-1260)). The mean is not heard, but it moves the phase of FM and PD.
- **Pitch groups:** an exact band oscillator builds one cycle for every group of near voices (within 10 % in frequency, at most four), each with the harmonics its highest voice allows. A stack keeps the upper harmonics of its low voices.
- **The Sub is tuned like the other oscillators** (`classicwt::kReferenceA4`).
- **The Sub is read like the wavetables** (`OscTick::exactBand`), so its saw, square and pulse reach as high as theirs.
- **One table read for all:** every [exact-band](antialiasing.md#exact-band-playback) oscillator with a warp or read as a modulator uses the octave tables and the 16 point read of the plain carrier (`OctaveRead`, wt_osc.h): the cycle ends at the largest power of two of harmonics below 20 kHz. Sync divides that limit by its speed; the other warps keep it and Pulse has none ([m-1295](../measurements/README.md#m-1295)).
- **Order:** a modulator is rendered before its reader (`Voice::orderSources`). A warp of amount 0 reads nothing. When oscillators read each other in a circle the voice renders sample by
  sample: the first of the circle hears the others one sample late (PD half a sample), a reader outside the circle hears them in time. Checked with two circles against the reference: level within 0.1 dB, bands below 5 kHz within 1 dB.
  Test: `voice_reader_of_a_warp_circle_hears_its_modulator_in_time`.
- AM and RM of a single voice multiply the two carrier samples of the plain read; no oversampling is needed.

## Output of the oversampled path
A warped oscillator runs at twice the host rate at every tier and applies its curve to the sample as it is: no averaging (ADAA) and no
correction of steps and corners (BLEP, BLAMP). This is how the reference sounds: its aliases have the level this form gives, and four times the rate with averaging and step correction lies 5 to 30 dB
below them ([m-1243](../measurements/README.md#m-1243)). Do not add a cleaner path: deep PD, the folds and high notes then differ audibly.
All lanes are summed with their gains, and the half band pair of the plain oscillator makes the host sample (`classicwt::OversampledOutput`), within 0.1 dB up to 20 kHz and in time with the reference to 0.05 samples.

## Checked
Levels of all warps at 30 / 60 / 100 % at notes 36 and 84: within 0.1 dB at note 36, except Quantize at 100 % (+0.3). Harmonics below 5 kHz within 0.3 dB, except the folds, Sine Shaper and PD Self
(dense spectra, up to 3 dB per harmonic). What is not a harmonic has the level of the reference within 3 dB for most warps. Deep FM (a > 0.4) is chaotic in both: only its level and mean pitch are compared.
