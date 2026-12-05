# Odd Harmonic Ladder

- **Pack path**: `Spectral/odd_harmonic_ladder` (256 frames)
- **Scan**: Odd harmonics (1/n) are added one after the other, 1 up to the 60th: a pure sine grows into a hollow square-like tone.
- **Method**: `additive`; moving parameters: `additive.count`: 1 -> 60; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
