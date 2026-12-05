# Sine To Square Shaper

- **Pack path**: `Digital/sine_to_square_shaper` (256 frames)
- **Scan**: A sine pushed through a power-law shaper, the exponent falling 1.0 to 0.06: sine, rounded square, hard square.
- **Method**: `shape` -> `classic`; moving parameters: `shape.power`: 1.0 -> 0.06 (curve p=1.5); post: `limit=300`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
