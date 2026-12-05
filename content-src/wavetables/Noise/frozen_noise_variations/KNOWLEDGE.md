# Frozen Noise Variations

- **Pack path**: `Noise/frozen_noise_variations` (256 frames)
- **Scan**: Four different frozen noises (seeds 11 to 14) cross faded one into the next: the texture changes character while the colour stays the same.
- **Method**: `mix` -> `noise` -> `noise` -> `noise` -> `noise`; moving parameters: `mix.g1`: keys(2 pts, smooth); `mix.g2`: keys(3 pts, smooth); `mix.g3`: keys(3 pts, smooth); `mix.g4`: keys(2 pts, smooth); post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
