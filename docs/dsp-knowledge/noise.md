# Noise source

## Facts

- **Noise coefficients adapt to sample rate.** The constants of the nine colours (`noise.sample` 0 .. 8) were tuned at 44.1 kHz. They live in `NoiseColour` (`core/engine/dsp/noise_coeff.h`), made by `makeNoiseColour (rate)` in `Voice::prepare` (never per sample), and `noiseSample ()` reads them. At 44.1 kHz the struct holds the literals themselves, bit for bit (test: `core/tests/test_wt_osc_opt.cpp` `noise_colour_at_44k1_is_the_literal_constants_and_another_rate_rescales_them`).
- **The rules of the conversion** (r = 44100 / rate): a pole `a` becomes `a^r` (the same corner frequency) and its input gain keeps the gain at 0 Hz (pink's three poles, brown, atmosphere, the vinyl click decay); a probability per sample becomes `p * r` (Geiger, vinyl click and dust, velvet: the same events per second); a single sample impulse grows by `1 / r` (the same area, so the same spectrum below the old Nyquist); the hold of the digital hash becomes `6 / r` samples with the remainder carried (7350 holds per second at every rate); the tape hiss difference `w (t) - w (t - 1 / 44100 s)` reads the delayed sample linearly between two samples; white noise grows by `sqrt (1 / r)` (the same power per Hz, so the level in the audio band is the same; the sample peak is higher at a higher rate).
- **Spectra:** in the octave bands 62.5 Hz .. 4 kHz every colour is within the scatter of the measurement of its 44.1 kHz spectrum at 48, 88.2 and 96 kHz; the 8 and 16 kHz bands of the filtered colours are lower at the higher rates ([m-100](../measurements/README.md#m-100)), because a one pole filter at 44.1 kHz flattens towards its Nyquist and the same pole at 96 kHz keeps falling there (the higher rate is the closer one to the ideal slope). Pink and brown slopes: [m-101](../measurements/README.md#m-101). `test: noise_colours_keep_their_spectrum_at_other_sample_rates`.
- **Event rates and times:** [m-102](../measurements/README.md#m-102). `test: noise_colours_keep_their_event_rates_and_times`.
- The per-period coefficients of `noise.pitch` and `noise.filter` also track rate (`computeNoiseCoeffs`, cached by `NoiseCoeffCache`; `test: noise_coefficients_cache_equals_computing_them`).

- **Color** ([m-1237](../measurements/README.md#m-1237)): a 12 dB Butterworth filter designed at twice the rate, a low pass at `20.09 * 2^(22.2 c)` Hz below the middle, a high pass at `19.82 * 2^(22.228 (c - 0.5))` Hz above it, none at the middle. One section is matched at 0 Hz, the corner and Nyquist (`computeNoiseBiquad`). Its coefficients are made in double: in float the low pass at Color 10 % was up to 49 dB too loud.
- **Geiger:** single clicks of one height and either sign, without a filter. Color c = 0 .. 1 sets their rate, 1.05 (1 + 10 c)^4 per second, and their height, 1 / (9.7 + 12.7 c + 3.5 c^2) (`geigerClicks ()`).
- **Brown** is one pole at 101 Hz.
- **Pan** follows the law of the other oscillators ([m-1210](../measurements/README.md#m-1210), `kPanAway` / `kPanToward`): the far side falls to silence, the near one gains 4.4 dB at 100 %.

## Consequences

- White-noise sample level scales by `10 log10(rate / 44100)` dB. Corner frequencies and event rates stay fixed. The 44.1 kHz device path uses the original constants.

## Open

- The colour measurements do not establish headroom for every preset at 48 kHz. The slow `synthyboy_test_output_stage_presets` covers preset levels.
- The tape hiss delay interpolates linearly, which costs up to the 16 kHz band deviation of m-100 at 48 kHz; an all-pass fractional delay would remove it. HYPOTHESIS: not audible.

## Sample selection

The decoded sample array includes the Noise source after oscillators A–D. The host checks readiness against the array of the requested content kind. Wavetables and multisample instruments have no Noise slot. The `osc_source_label_host` test selects a WAV through the native browser, checks the prepared slot and restores the sample name after switching the generator back and forth.
