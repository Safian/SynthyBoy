# Noise To Sine

- **Pack path**: `Noise/noise_to_sine` (256 frames)
- **Scan**: A level matched cross fade from frozen noise to a pure sine: a breath that condenses into a tone.
- **Method**: `mix` -> `noise` -> `additive`; moving parameters: `mix.g1`: 1 -> 0; `mix.g2`: 0 -> 1; post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
