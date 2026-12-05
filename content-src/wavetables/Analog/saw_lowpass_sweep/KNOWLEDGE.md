# Saw Lowpass Sweep

- **Pack path**: `Analog/saw_lowpass_sweep` (256 frames)
- **Scan**: A saw through a resonant low pass whose cutoff opens from harmonic 2 to 360.
- **Method**: `spec` -> `classic`; moving parameters: `spec.lp_cut`: 2 -> 360 (curve p=2.5); post: `limit=360`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
