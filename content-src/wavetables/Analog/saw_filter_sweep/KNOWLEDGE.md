# Saw Filter Sweep

- **Pack path**: `Analog/saw_filter_sweep` (256 frames)
- **Scan**: A saw through a resonant 4 pole low pass: the cutoff opens from the 2nd to the 150th harmonic (slow start, fast end), resonance peak riding on it.
- **Method**: `spec` -> `classic`; moving parameters: `spec.lp_cut`: 1.5 -> 150 (curve p=3.0); post: `limit=400`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
