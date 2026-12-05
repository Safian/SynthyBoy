# Dispersion Sweep

- **Pack path**: `Spectral/dispersion_sweep` (256 frames)
- **Scan**: A flat 1/n spectrum whose partial phases rotate with n squared: the magnitudes never change, the waveform sweeps from a saw through chirps to noise-like ripples (a phase-only scan).
- **Method**: `additive`; moving parameters: `additive.phase_quad`: 0 -> 0.012; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
