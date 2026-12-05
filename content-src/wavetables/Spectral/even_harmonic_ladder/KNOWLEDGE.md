# Even Harmonic Ladder

- **Pack path**: `Spectral/even_harmonic_ladder` (256 frames)
- **Scan**: The fundamental plus even harmonics only (octave, 4th, 6th ...) up to the 60th: a sine grows an octave-stacked, reedy tone.
- **Method**: `additive`; moving parameters: `additive.count`: 1 -> 60; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
