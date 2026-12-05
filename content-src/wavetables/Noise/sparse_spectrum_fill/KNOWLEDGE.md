# Sparse Spectrum Fill

- **Pack path**: `Noise/sparse_spectrum_fill` (256 frames)
- **Scan**: A noise spectrum with only 2 % of the harmonics present, filling to 100 %: a few ringing lines, a crackling comb, then full noise.
- **Method**: `noise`; moving parameters: `noise.density`: 0.02 -> 1.1; post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
