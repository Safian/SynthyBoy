# Triangle Skew

- **Pack path**: `Analog/triangle_skew` (256 frames)
- **Scan**: A triangle whose peak leans from the middle to the start: triangle to a soft saw.
- **Method**: `classic`; moving parameters: `classic.skew`: 0.5 -> 0.03; post: `limit=360`, `level=rms`.
- **Practical note**: Smoothly band-limited and RMS-leveled across frames for click-free wavetable scanning.

See [wavetable-generation.md](../../../../docs/usermanual/wavetable-generation.md) for shared wavetable generation practices.
