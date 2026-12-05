# Saw Harmonic Build

- **Pack path**: `Analog/saw_harmonic_build` (256 frames)
- **Scan**: A saw built up harmonic by harmonic: from the fundamental alone to 300 harmonics, each new one fading in.
- **Method**: `additive`; moving parameters: `additive.count`: 1 -> 300 (curve p=2.2); post: `limit=360`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
