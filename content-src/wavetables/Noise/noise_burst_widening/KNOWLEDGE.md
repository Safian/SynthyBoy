# Noise Burst Widening

- **Pack path**: `Noise/noise_burst_widening` (256 frames)
- **Scan**: A gaussian burst of noise once per cycle that widens from 6 % to the whole cycle: a click, a puff, a steady noise (the scan is the duty cycle of a noise gate).
- **Method**: `burst`; moving parameters: `burst.width`: 0.06 -> 1.0 (curve p=1.5); post: `limit=320`, `level=rms`.
- **Practical note**: Transient or noise-spectrum table; RMS normalization keeps frame levels even across the scan.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
