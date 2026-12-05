# Noise Notch Sweep

- **Pack path**: `Noise/noise_notch_sweep` (256 frames)
- **Scan**: Frozen noise (slightly dark) with a deep notch (34 dB) sweeping from the 4th to the 250th harmonic: the phaser-on-noise sound.
- **Method**: `spec` -> `noise`; moving parameters: `spec.band_center`: 4 -> 250 (curve p=2.0); post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
