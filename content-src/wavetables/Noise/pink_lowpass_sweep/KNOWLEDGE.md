# Pink Lowpass Sweep

- **Pack path**: `Noise/pink_lowpass_sweep` (256 frames)
- **Scan**: Frozen pink noise through a resonant 4 pole low pass whose cutoff falls from the 300th to the 2nd harmonic (quickly at first): a filter closing on noise.
- **Method**: `spec` -> `noise`; moving parameters: `spec.lp_cut`: 300 -> 2 (curve p=0.35); post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
