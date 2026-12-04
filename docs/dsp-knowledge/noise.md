# Noise source

## Facts

- **The noise colours do not depend on the engine sample rate (T-022(2), 2026-12-04).** The constants of the nine colours (`noise.type` 0 .. 8) were tuned at 44.1 kHz. They now live in `NoiseColour` (`core/engine-own/dsp/noise_coeff.h`), made by `makeNoiseColour (rate)` in `Voice::prepare` (never per sample), and `noiseSample ()` reads them. At 44.1 kHz the struct holds the old literals, so the output is the same bits: `test: core/tests/test_own_wt_osc_opt.cpp own_noise_colours_at_44k1_are_the_bits_of_the_literal_constants` (ten colour codes x both forms of the white draw against the kept copy `core/tests/ref/noise_colour_before.h`, the random generator state included).
- **The rules of the conversion** (r = 44100 / rate): a pole `a` becomes `a^r` (the same corner frequency) and its input gain keeps the gain at 0 Hz (pink's three poles, brown, atmosphere, the vinyl click decay); a probability per sample becomes `p * r` (Geiger, vinyl click and dust, velvet: the same events per second); a single sample impulse grows by `1 / r` (the same area, so the same spectrum below the old Nyquist); the hold of the digital hash becomes `6 / r` samples with the remainder carried (7350 holds per second at every rate); the tape hiss difference `w (t) - w (t - 1 / 44100 s)` reads the delayed sample linearly between two samples; white noise grows by `sqrt (1 / r)` (the same power per Hz, so the level in the audio band is the same; the sample peak is higher at a higher rate).
- **Spectra:** in the octave bands 62.5 Hz .. 4 kHz every colour is within the scatter of the measurement of its 44.1 kHz spectrum at 48, 88.2 and 96 kHz; the 8 and 16 kHz bands of the filtered colours are lower at the higher rates ([m-100](../measurements/README.md#m-100)), because a one pole filter at 44.1 kHz flattens towards its Nyquist and the same pole at 96 kHz keeps falling there (the higher rate is the closer one to the ideal slope). Pink and brown slopes: [m-101](../measurements/README.md#m-101). `test: own_noise_colours_keep_their_spectrum_at_other_sample_rates`.
- **Event rates and times:** [m-102](../measurements/README.md#m-102). `test: own_noise_colours_keep_their_event_rates_and_times`.
- The per period coefficients of `noise.pitch` and `noise.filter` were rate aware before (`computeNoiseFilterCoeff`, cached by `NoiseCoeffCache`; `test: own_noise_coefficients_cache_equals_computing_them`).

## Consequences

- A preset with the noise source sounds the same at every host rate. Against the code before, a render at a rate other than 44.1 kHz changes: white is 0.37 dB louder at 48 kHz and 3.4 dB at 96 kHz in sample terms (derived: `10 log10 (rate / 44100)`), the corners and event rates no longer scale with the rate. The devices run at 44.1 kHz and keep their bits.

## Open

- `synthyboy_test_output_stage_presets` (label slow, 184 presets at 48 kHz) was not run after this change; presets with a loud noise source move by the amounts above at 48 kHz.
- The tape hiss delay interpolates linearly, which costs up to the 16 kHz band deviation of m-100 at 48 kHz; an all-pass fractional delay would remove it. HYPOTHESIS: not audible.
