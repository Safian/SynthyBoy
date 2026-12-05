# Noise Band Sweep

- **Pack path**: `Noise/noise_band_sweep` (256 frames)
- **Scan**: Frozen white noise with one narrow band (a quarter octave) lifted 30 dB, its centre rising from the 3rd to the 300th harmonic: whistling wind sweeping up.
- **Method**: `spec` -> `noise`; moving parameters: `spec.band_center`: 3 -> 300 (curve p=2.2); post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
