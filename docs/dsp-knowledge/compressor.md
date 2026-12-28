# Compressor

One path at every tier: `core/engine/fx/fx_compressor.h`; what the knobs mean is in `core/include/synthyboy/compressor_law.h`, which the display uses too.

## Knobs

| Knob | Range, default | Meaning |
|---|---|---|
| Threshold t | 0 .. 100 %, 50 | see the laws below; the same knob moves all bands |
| Ratio R | 1 .. 64, 4 | dB of reduction per dB above the threshold: exactly 1 - 1/R. The top (64) is Limit: one band becomes the look-ahead limiter, three bands reduce by 1 dB per dB |
| Makeup m | 1 .. 31, 1 | gain 1 + 31/30 (m - 1); at Limit 1 + 2.1 (m - 1) |
| Attack, Release | 0.1 .. 1000 ms, 90.1 | time constants below |
| Multiband | off | three bands |
| Upward | 0 .. 100 %, 0 | upward compression of all bands, dB per dB below the lower threshold |
| Band Gain | -24 .. 24 dB, 0 | |
| Band Threshold | 0 .. 200 %, 100 | offset of the threshold of the band |
| Band Deadband | 3 .. 24 dB; 7, 11.6, 5.3 | distance from the threshold down to the lower one |
| Band Ratio | 0 .. 100 %, 100 | share of the downward reduction |
| Band Upward | 0 .. 100 %, 100 | upward slope = Upward (2 band - 1): below 50 % the band expands |
| Align Dry | on | three bands: the dry part of the mix passes the crossovers too (the limiter always delays its dry part); off: the untouched input, which notches the mix at both crossovers (24 dB at 50 %) |
| Crossovers | 128.3 Hz, 2500 Hz | fourth order; the right filters copy the left ones |

## Laws (measured, static gain per band)

- One band: ceiling = 3.43 (1 - t)^3 + 3.44e-6 (amplitude), the compressor sits 0.40 dB below it. The gain follows the instantaneous stereo peak in dB through one smoother: attack constant 0.492 Attack, release constant 0.949 Release. A hard ceiling of 3.3244 stands behind the makeup, in the wet signal before the mix and the DC blocker (measured with makeup 24 .. 30 at three notes).
- Three bands: a hard ceiling of 6.65, twice that of one band, in the wet signal ([m-1277](../measurements/README.md#m-1277)).
- Three bands: threshold (dB of band power) = {6.28, 7.52, 7.42} - t^2 ({130.7, 121.2, 142.0} - 96 (offset - 1)). 19 positions of t between 0.2 and 1; the earlier piecewise line was up to 4 dB off at t = 0.2 .. 0.3.
- The reduction of a band ends at 40 dB; the upward gain at 63 (36 dB).
- The detector of a band averages the power over 5 ms at every Attack; its peak falls linearly in dB.
- Ratio 50 : 1 still has the makeup law of the compressor, 70 : 1 has the one of Limit.

## Detector start

The detectors of the three bands start at zero, with or without an upward slope. A first note has its upward gain at once: the 5 ms average of the power adds an overshoot that is gone after 15 ms, and the start of the wet signal hides most of it. A start at the lower threshold held the gain back until the Release had run down (up to 25 dB too quiet for 0.2 s with a Release of 111 ms). Both agree within 0.3 dB in every millisecond at 1 kHz, 0.8 dB in the lowest band ([m-1251](../measurements/README.md#m-1251)).

## Limiter

Look-ahead 0.99 ms + 0.005 x Attack, always reported to the host; release constant 0.27 Release; the same hard ceiling behind the makeup as the compressor of one band.

## Cost

Not measured since the change; the budget table keeps the m-158 figures (three bands 4.2 %, limiter 3.7 %, one band 2.6 % of a Key 61 block) as an upper estimate.
