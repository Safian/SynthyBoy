# Spectral Tilt Sweep

- **Pack path**: `Spectral/spectral_tilt_sweep` (256 frames)
- **Scan**: The harmonic roll-off steepens from 0.3 (buzzy) to 2.6 (almost a sine): the brightness control as a table.
- **Method**: `additive`; moving parameters: `additive.rolloff`: 0.3 -> 2.6; post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
