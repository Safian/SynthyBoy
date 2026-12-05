# Rumble To Hiss

- **Pack path**: `Noise/rumble_to_hiss` (256 frames)
- **Scan**: A cross fade, level matched, from low rumble (noise below the 14th harmonic) to bright hiss (noise above the 120th): the energy moves from the bottom to the top.
- **Method**: `mix` -> `spec` -> `noise` -> `spec` -> `noise`; moving parameters: `mix.g1`: 1 -> 0; `mix.g2`: 0 -> 1; post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
