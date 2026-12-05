# Breath Air Bumps

- **Pack path**: `Noise/breath_air_bumps` (256 frames)
- **Scan**: Noise through two broad resonances (like the chiff and tube of a flute): the lower rises from the 18th to the 60th harmonic, the upper from the 70th to the 190th.
- **Method**: `spec` -> `spec` -> `noise`; moving parameters: `spec.band_center`: 70 -> 190; `spec.band_center`: 18 -> 60; post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
