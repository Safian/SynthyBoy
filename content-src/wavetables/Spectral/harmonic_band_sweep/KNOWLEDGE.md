# Harmonic Band Sweep

- **Pack path**: `Spectral/harmonic_band_sweep` (256 frames)
- **Scan**: A 1/n series with one band of harmonics lifted 24 dB, its centre rising from the 1.5th to the 120th partial (accelerating): a swept bandpass written into the cycle.
- **Method**: `additive`; moving parameters: `additive.peak_center`: 1.5 -> 120 (curve p=2.5); post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
